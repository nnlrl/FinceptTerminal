#include "core/i18n/DiagnosticText.h"
#include "no_auth/data_sources/providers/EconomicCalendar.h"

#include "network/http/HttpClient.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QSharedPointer>
#include <QTimeZone>
#include <QUrlQuery>

#include <algorithm>
#include <optional>
#include <utility>

namespace fincept::no_auth::data_sources {
namespace {

struct Window {
    QDate start;
    QDate end;
};

std::optional<Window> window(const QString& key, const QTimeZone& zone) {
    const QUrlQuery query{QUrl(key)};
    const auto today = QDateTime::currentDateTimeUtc().toTimeZone(zone).date();
    const auto parse = [&query](const char* field, QDate fallback) {
        const QLatin1String name(field);
        return query.hasQueryItem(name) ? QDate::fromString(query.queryItemValue(name), Qt::ISODate) : fallback;
    };
    const QDate start = parse("start_date", today);
    const QDate end = parse("end_date", start.addDays(7));
    if (!start.isValid() || !end.isValid() || start > end || start.daysTo(end) > 60)
        return std::nullopt;
    return Window{start, end};
}

using ParseReply = std::function<Result<EconomicCalendarFeed>(const QJsonDocument&)>;
using FeedReply = std::function<void(const Result<EconomicCalendarFeed>&)>;

Result<EconomicCalendarFeed> parse_or_error(const Result<QJsonDocument>& response,
                                            const QString& provider, const ParseReply& parse) {
    if (response.is_ok())
        return parse(response.value());
    return Result<EconomicCalendarFeed>::err(QCoreApplication::translate("DataSources", "%1 request failed: %2")
                                                 .arg(provider, fincept::i18n::diagnostic_text(QString::fromStdString(response.error())))
                                                 .toStdString());
}

struct ForexCache {
    QElapsedTimer age;
    std::optional<EconomicCalendarFeed> feed;
    QList<FeedReply> waiting;
};

struct CalendarRequest {
    QString key;
    Window window;
    placeholder::Reply reply;
    QList<EconomicCalendarFeed> feeds;
    int pending = 0;

    void finish(Result<EconomicCalendarFeed> result) {
        if (!reply)
            return;
        if (result.is_err()) {
            auto callback = std::exchange(reply, {});
            callback(placeholder::request_error(QString::fromStdString(result.error())));
            return;
        }
        feeds.append(std::move(result.value()));
        if (--pending == 0) {
            auto callback = std::exchange(reply, {});
            callback(economic_calendar_envelope(feeds, key, window.start, window.end));
        }
    }
};

QJsonDocument bad_window() {
    return placeholder::request_error(
        QCoreApplication::translate("DataSources", "Choose a valid range of at most 60 days between start and end."));
}

} // namespace

void fetch_forex_factory_calendar(const QString& key, const QObject* /* context */, placeholder::Reply reply) {
    const auto days = window(key, QTimeZone("America/New_York"));
    if (!days) {
        reply(bad_window());
        return;
    }
    // Every consumer reads the same weekly document. Coalesce concurrent loads and use the
    // same 15-minute freshness interval as the standalone economic_calendar.py connector.
    static ForexCache cache;
    auto deliver = [key, days, reply = std::move(reply)](const Result<EconomicCalendarFeed>& result) {
        if (result.is_err())
            reply(placeholder::request_error(QString::fromStdString(result.error())));
        else
            reply(economic_calendar_envelope({result.value()}, key, days->start, days->end));
    };
    if (cache.feed && cache.age.isValid() && cache.age.elapsed() < 15 * 60 * 1000) {
        deliver(Result<EconomicCalendarFeed>::ok(*cache.feed));
        return;
    }
    cache.waiting.append(std::move(deliver));
    if (cache.waiting.size() != 1)
        return;
    HttpClient::instance().get(
        QStringLiteral("https://nfs.faireconomy.media/ff_calendar_thisweek.json"),
        [](const Result<QJsonDocument>& response) {
            const auto result = parse_or_error(response, QStringLiteral("Forex Factory"), parse_forex_factory_calendar);
            if (result.is_ok()) {
                cache.feed = result.value();
                cache.age.start();
            }
            for (const auto& callback : std::exchange(cache.waiting, {}))
                callback(result);
        },
        nullptr);
}

void fetch_nasdaq_economic_calendar(const QString& key, const QObject* context, placeholder::Reply reply) {
    const auto days = window(key, QTimeZone("America/New_York"));
    if (!days) {
        reply(bad_window());
        return;
    }
    auto batch = QSharedPointer<CalendarRequest>::create(
        CalendarRequest{key, *days, std::move(reply), {}, static_cast<int>(days->start.daysTo(days->end)) + 1});
    const HttpClient::Headers headers{{"Accept", "application/json, text/plain, */*"},
                                     {"User-Agent", "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) "
                                                    "AppleWebKit/537.36 (KHTML, like Gecko) "
                                                    "Chrome/131.0.0.0 Safari/537.36"},
                                     {"Origin", "https://www.nasdaq.com"},
                                     {"Referer", "https://www.nasdaq.com/"}};
    for (QDate day = days->start; day <= days->end; day = day.addDays(1)) {
        // The site's API selects the prior calendar day for a date-only parameter.
        // Its asOf field reports the request day, even when fetching historical dates.
        const auto url = QStringLiteral("https://api.nasdaq.com/api/calendar/economicevents?date=%1")
                             .arg(day.addDays(1).toString(Qt::ISODate));
        HttpClient::instance().get(
            url, [batch, day](const Result<QJsonDocument>& response) {
                batch->finish(parse_or_error(response, QStringLiteral("Nasdaq"), [day](const QJsonDocument& doc) {
                    return parse_nasdaq_economic_calendar(doc, day);
                }));
            },
            context, headers);
    }
}

void fetch_china_economic_calendar(const QString& key, const QObject* context, placeholder::Reply reply) {
    const QTimeZone shanghai("Asia/Shanghai");
    const auto days = window(key, shanghai);
    if (!days) {
        reply(bad_window());
        return;
    }
    // Same upstream and window convention as AKShare's macro_info_ws / macro_calendar_ws.
    // Read at most one week per response to keep the global feed's row count bounded.
    const int weeks = static_cast<int>(days->start.daysTo(days->end)) / 7 + 1;
    auto batch = QSharedPointer<CalendarRequest>::create(CalendarRequest{key, *days, std::move(reply), {}, weeks});
    for (QDate start = days->start; start <= days->end; start = start.addDays(7)) {
        const QDate end = std::min(start.addDays(6), days->end);
        const auto url = QStringLiteral("https://api-one-wscn.awtmt.com/apiv1/finance/macrodatas?start=%1&end=%2")
                             .arg(start.startOfDay(shanghai).toSecsSinceEpoch())
                             .arg(end.addDays(1).startOfDay(shanghai).toSecsSinceEpoch() - 1);
        HttpClient::instance().get_large(
            url, [batch, start, end](const Result<QJsonDocument>& response) {
                batch->finish(parse_or_error(response, QStringLiteral("WallstreetCN"),
                                             [start, end](const QJsonDocument& doc) {
                                                 return parse_china_economic_calendar(doc, start, end);
                                             }));
            },
            context);
    }
}

} // namespace fincept::no_auth::data_sources
