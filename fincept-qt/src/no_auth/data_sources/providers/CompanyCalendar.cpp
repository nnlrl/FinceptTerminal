#include "no_auth/data_sources/providers/CompanyCalendar.h"

#include "network/http/HttpClient.h"
#include "services/fincept_data/FinceptDataParse.h"
#include "storage/secure/SecureStorage.h"

#include <QCoreApplication>
#include <QSharedPointer>
#include <QUrlQuery>

#include <utility>

namespace fincept::no_auth::data_sources {
namespace {

using services::fincept_data::CalendarKind;
using CompanyRowsParser = Result<QJsonArray> (*)(const QJsonDocument&);

const HttpClient::Headers company_public_headers{{"X-API-Key", ""}, {"X-Session-Token", ""}};
const HttpClient::Headers company_nasdaq_headers{
    {"X-API-Key", ""},
    {"X-Session-Token", ""},
    {"Accept", "application/json, text/plain, */*"},
    {"User-Agent", "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) "
                   "Chrome/131.0.0.0 Safari/537.36"},
    {"Origin", "https://www.nasdaq.com"},
    {"Referer", "https://www.nasdaq.com/"},
};

struct CompanyCalendarRequest {
    CalendarKind kind;
    QString key;
    QDate start;
    QDate end;
    const QObject* context;
    placeholder::Reply reply;
    QJsonArray rows;
    int pending = 0;

    void finish(Result<QJsonArray> result) {
        if (!reply)
            return;
        if (result.is_err()) {
            fail(QString::fromStdString(result.error()));
            return;
        }
        for (const auto& row : result.value())
            rows.append(row);
        if (--pending == 0) {
            auto callback = std::exchange(reply, {});
            callback(company_calendar_envelope(kind, rows, key, start, end));
        }
    }

    void fail(const QString& why) {
        auto callback = std::exchange(reply, {});
        callback(placeholder::request_error(why));
    }
};

using CompanyBatch = QSharedPointer<CompanyCalendarRequest>;

CompanyBatch company_calendar_request(CalendarKind kind, const QString& key, const QObject* context,
                                      placeholder::Reply reply) {
    const QUrlQuery query{QUrl(key)};
    const auto start = QDate::fromString(query.queryItemValue("start_date"), Qt::ISODate);
    const auto end = QDate::fromString(query.queryItemValue("end_date"), Qt::ISODate);
    const auto days = services::fincept_data::calendar_max_days(kind, !query.queryItemValue("symbol").isEmpty());
    if (!start.isValid() || !end.isValid() || start > end || start.daysTo(end) > days) {
        reply(placeholder::request_error(
            QCoreApplication::translate("DataSources", "Choose a valid calendar range of at most %1 days.").arg(days)));
        return {};
    }
    return CompanyBatch::create(CompanyCalendarRequest{kind, key, start, end, context, std::move(reply), {}, 0});
}

void company_fetch_json(const CompanyBatch& batch, const QString& url, const HttpClient::Headers& headers,
                       CompanyRowsParser parse) {
    ++batch->pending;
    HttpClient::instance().get_large(
        url,
        [batch, parse](const Result<QJsonDocument>& response) {
            if (response.is_ok())
                batch->finish(parse(response.value()));
            else
                batch->finish(Result<QJsonArray>::err(response.error()));
        },
        batch->context, headers);
}

void company_fetch_eastmoney_page(const CompanyBatch& batch, const QString& filter, int page) {
    QUrl url(QStringLiteral("https://datacenter-web.eastmoney.com/api/data/v1/get"));
    QUrlQuery query;
    // The same report and A-share filter as AKShare stock_yysj_em, narrowed on the server to the event dates.
    query.addQueryItem("reportName", "RPT_PUBLIC_BS_APPOIN");
    query.addQueryItem("columns", "ALL");
    query.addQueryItem("sortColumns", "FIRST_APPOINT_DATE,SECURITY_CODE");
    query.addQueryItem("sortTypes", "1,1");
    query.addQueryItem("pageSize", "500");
    query.addQueryItem("pageNumber", QString::number(page));
    query.addQueryItem("filter", filter);
    url.setQuery(query);
    ++batch->pending;
    HttpClient::instance().get_large(
        url.toString(QUrl::FullyEncoded),
        [batch, filter, page](const Result<QJsonDocument>& response) {
            if (!batch->reply)
                return;
            if (response.is_err()) {
                batch->finish(Result<QJsonArray>::err(response.error()));
                return;
            }
            auto rows = parse_china_earnings(response.value());
            if (rows.is_ok() && page == 1) {
                const int pages = response.value().object().value("result").toObject().value("pages").toInt();
                for (int next = 2; next <= pages; ++next)
                    company_fetch_eastmoney_page(batch, filter, next);
            }
            batch->finish(std::move(rows));
        },
        batch->context, company_public_headers);
}

} // namespace

void fetch_nasdaq_earnings(const QString& key, const QObject* context, placeholder::Reply reply) {
    const auto batch = company_calendar_request(CalendarKind::Earnings, key, context, std::move(reply));
    if (!batch)
        return;
    for (auto day = batch->start; day <= batch->end; day = day.addDays(1)) {
        company_fetch_json(batch,
                           QStringLiteral("https://api.nasdaq.com/api/calendar/earnings?date=%1")
                               .arg(day.toString(Qt::ISODate)),
                           company_nasdaq_headers, parse_nasdaq_earnings);
    }
}

void fetch_finnhub_earnings(const QString& key, const QObject* context, placeholder::Reply reply) {
    const auto batch = company_calendar_request(CalendarKind::Earnings, key, context, std::move(reply));
    if (!batch)
        return;
    const auto token = SecureStorage::instance().read(QStringLiteral("FINNHUB_API_KEY"));
    if (!token.found() || token.value.trimmed().isEmpty()) {
        batch->fail(
            QCoreApplication::translate("DataSources", "Could not read FINNHUB_API_KEY from Settings › Credentials."));
        return;
    }
    const auto url = QStringLiteral("https://finnhub.io/api/v1/calendar/earnings?from=%1&to=%2")
                         .arg(batch->start.toString(Qt::ISODate), batch->end.toString(Qt::ISODate));
    auto headers = company_public_headers;
    headers.insert("X-Finnhub-Token", token.value.trimmed().toUtf8());
    // Remove any upstream error body from this keyed call's user-facing response.
    ++batch->pending;
    HttpClient::instance().get_raw(
        url,
        [batch](const Result<QByteArray>& response) {
            if (response.is_err()) {
                const auto status = HttpClient::response_status();
                batch->fail(
                    status > 0
                        ? QCoreApplication::translate("DataSources", "Finnhub earnings request failed (HTTP %1).")
                              .arg(status)
                        : QCoreApplication::translate("DataSources", "Could not reach the Finnhub earnings service."));
                return;
            }
            batch->finish(parse_finnhub_earnings(QJsonDocument::fromJson(response.value())));
        },
        context, headers);
}

void fetch_china_earnings(const QString& key, const QObject* context, placeholder::Reply reply) {
    const auto batch = company_calendar_request(CalendarKind::Earnings, key, context, std::move(reply));
    if (!batch)
        return;
    // Annual reports can be disclosed through April; the earlier quarter can overlap the current one.
    const auto earliest = batch->start.addMonths(-5);
    QDate quarter_month(earliest.year(), 3 * ((earliest.month() - 1) / 3 + 1), 1);
    for (auto month = quarter_month; month <= batch->end; month = month.addMonths(3)) {
        const auto quarter = month.addMonths(1).addDays(-1);
        if (quarter > batch->end)
            break;
        for (const auto& field : {QStringLiteral("ACTUAL_PUBLISH_DATE"), QStringLiteral("APPOINT_PUBLISH_DATE")}) {
            const auto filter = QStringLiteral("(SECURITY_TYPE_CODE in (\"058001001\",\"058001008\"))"
                                               "(TRADE_MARKET_CODE!=\"069001017\")(REPORT_DATE='%1')"
                                               "(%2>='%3')(%2<'%4')")
                                    .arg(quarter.toString(Qt::ISODate), field, batch->start.toString(Qt::ISODate),
                                         batch->end.addDays(1).toString(Qt::ISODate));
            company_fetch_eastmoney_page(batch, filter, 1);
        }
    }
}

void fetch_nasdaq_ipos(const QString& key, const QObject* context, placeholder::Reply reply) {
    const auto batch = company_calendar_request(CalendarKind::Ipos, key, context, std::move(reply));
    if (!batch)
        return;
    for (QDate month(batch->start.year(), batch->start.month(), 1); month <= batch->end; month = month.addMonths(1)) {
        company_fetch_json(batch,
                           QStringLiteral("https://api.nasdaq.com/api/ipo/calendar?date=%1")
                               .arg(month.toString(QStringLiteral("yyyy-MM"))),
                           company_nasdaq_headers, parse_nasdaq_ipos);
    }
}

void fetch_nasdaq_splits(const QString& key, const QObject* context, placeholder::Reply reply) {
    const auto batch = company_calendar_request(CalendarKind::Splits, key, context, std::move(reply));
    if (!batch)
        return;
    company_fetch_json(batch,
                       QStringLiteral("https://api.nasdaq.com/api/calendar/splits?date=%1")
                           .arg(batch->start.toString(Qt::ISODate)),
                       company_nasdaq_headers, parse_nasdaq_splits);
    // Nasdaq limits historical answers. Request a second recent slice for long ranges.
    if (batch->start.daysTo(batch->end) > 60)
        company_fetch_json(batch,
                           QStringLiteral("https://api.nasdaq.com/api/calendar/splits?date=%1")
                               .arg(batch->end.addDays(-30).toString(Qt::ISODate)),
                           company_nasdaq_headers, parse_nasdaq_splits);
}

} // namespace fincept::no_auth::data_sources
