#include "no_auth/data_sources/providers/EconomicCalendar.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QHash>
#include <QLocale>
#include <QRegularExpression>
#include <QTimeZone>
#include <QUrlQuery>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace fincept::no_auth::data_sources {
namespace {

using FeedResult = Result<EconomicCalendarFeed>;

QString field(const QJsonObject& item, const char* name) {
    const auto v = item.value(QLatin1String(name));
    if (v.isDouble())
        return QString::number(v.toDouble(), 'g', 15);
    return v.toString().trimmed();
}

QJsonValue reading(const QString& value) {
    if (value.isEmpty() || value == QLatin1String("-") || value == QStringLiteral("—") ||
        value == QLatin1String("&nbsp;") || value == QLatin1String("N/A"))
        return QJsonValue(QJsonValue::Null);
    return value;
}

struct Magnitude {
    double number;
    bool percent;
};

std::optional<Magnitude> magnitude(QString text) {
    static const QRegularExpression pattern(
        QStringLiteral(R"(^([+-]?(?:\d+(?:\.\d+)?|\.\d+))\s*([%KMBT]?)$)"));
    text.remove(QLatin1Char(','));
    text.replace(QChar(0x2212), QLatin1Char('-'));
    const auto match = pattern.match(text.trimmed());
    if (!match.hasMatch())
        return std::nullopt;

    bool ok = false;
    double value = match.captured(1).toDouble(&ok);
    const QString unit = match.captured(2);
    const int exponent = QStringLiteral("KMBT").indexOf(unit);
    if (!unit.isEmpty() && exponent >= 0)
        value *= std::pow(1000.0, exponent + 1);
    if (!ok || !std::isfinite(value))
        return std::nullopt;
    return Magnitude{value, unit == QLatin1String("%")};
}

QString surprise_direction(const QString& actual, const QString& forecast) {
    const auto a = magnitude(actual);
    const auto f = magnitude(forecast);
    if (!a || !f || a->percent != f->percent)
        return {};
    if (qFuzzyCompare(a->number, f->number))
        return QStringLiteral("neutral");
    return a->number > f->number ? QStringLiteral("positive") : QStringLiteral("negative");
}

struct Release {
    QString title;
    QString country;
    QString region;
    QDate day;
    QDateTime time;
    QString time_note;
    QString period;
    QString actual;
    QString forecast;
    QString consensus;
    QString previous;
    QString revised_from;
    QString unit;
    QJsonValue importance{QJsonValue::Null};
};

QJsonObject display_row(const Release& r) {
    const auto utc = r.time.toUTC();
    auto display = [&r](const QString& value) {
        const auto result = reading(value);
        if (result.isNull() || r.unit.isEmpty() || value.endsWith(r.unit))
            return result;
        return QJsonValue(value + QLatin1Char(' ') + r.unit);
    };
    auto numeric = [](const QString& value) -> QJsonValue {
        const auto parsed = magnitude(value);
        return parsed ? QJsonValue(parsed->number) : QJsonValue(QJsonValue::Null);
    };
    return {{"event", r.title},
            {"country", r.country},
            {"region", r.region},
            {"calendar_day", r.day.toString(Qt::ISODate)},
            {"date", (utc.isValid() ? utc.date() : r.day).toString(Qt::ISODate)},
            {"time", utc.isValid() ? utc.time().toString(QStringLiteral("HH:mm")) : r.time_note},
            {"datetime", utc.toString(Qt::ISODate)},
            {"reference_period", r.period},
            {"period", r.period},
            {"actual", display(r.actual)},
            {"forecast", display(r.forecast)},
            {"consensus", display(r.consensus)},
            {"previous", display(r.previous)},
            {"prior", display(r.previous)},
            {"revised_from", display(r.revised_from)},
            {"actual_numeric", numeric(r.actual)},
            {"forecast_numeric", numeric(r.forecast.isEmpty() ? r.consensus : r.forecast)},
            {"prior_numeric", numeric(r.previous)},
            {"revised_from_numeric", numeric(r.revised_from)},
            {"importance", r.importance},
            {"sentiment", surprise_direction(r.actual, r.forecast.isEmpty() ? r.consensus : r.forecast)}};
}

QString nasdaq_country(QString name) {
    const QString folded = name.toCaseFolded();
    if (folded == QLatin1String("euro zone") || folded == QLatin1String("eurozone"))
        return QStringLiteral("EU");
    static const auto codes = [] {
        QHash<QString, QString> found;
        for (int n = 1; n <= QLocale::LastTerritory; ++n) {
            const auto territory = static_cast<QLocale::Territory>(n);
            const QString code = QLocale::territoryToCode(territory);
            if (code.size() == 2)
                found.insert(QLocale::territoryToString(territory).toCaseFolded(), code);
        }
        return found;
    }();
    return codes.value(folded, std::move(name));
}

int query_number(const QUrlQuery& query, const char* key, int fallback, int maximum) {
    bool ok = false;
    const int parsed = query.queryItemValue(QLatin1String(key)).toInt(&ok);
    return ok ? std::clamp(parsed, 1, maximum) : fallback;
}

} // namespace

FeedResult parse_forex_factory_calendar(const QJsonDocument& response) {
    if (!response.isArray() || response.array().isEmpty())
        return FeedResult::err(
            QCoreApplication::translate("DataSources", "Unexpected Forex Factory calendar response.").toStdString());

    static const QHash<QString, QString> currencies{{"AUD", "AU"}, {"CAD", "CA"}, {"CHF", "CH"},
                                                     {"CNY", "CN"}, {"EUR", "EU"}, {"GBP", "GB"},
                                                     {"JPY", "JP"}, {"NZD", "NZ"}, {"USD", "US"}};
    static const QHash<QString, int> levels{{"Holiday", 0}, {"Low", 1}, {"Medium", 2}, {"High", 3}};
    EconomicCalendarFeed result;
    for (const auto& value : response.array()) {
        const auto item = value.toObject();
        const QString date = field(item, "date");
        const QDate day = QDate::fromString(date.left(10), Qt::ISODate);
        const QDateTime time = QDateTime::fromString(date, Qt::ISODate);
        const QString currency = field(item, "country");
        const QString title = field(item, "title");
        if (!day.isValid() || !time.isValid() || title.isEmpty() || currency.isEmpty())
            continue;
        if (!result.first.isValid() || day < result.first)
            result.first = day;
        const QString country = currencies.value(currency, currency);
        const QString region = country == QLatin1String("EU")
                                   ? QStringLiteral("Euro area")
                                   : QLocale::territoryToString(QLocale::codeToTerritory(country));
        const QString impact = field(item, "impact");
        const bool holiday = impact == QLatin1String("Holiday");
        result.events.append(display_row(
            {title, country, region, day, holiday ? QDateTime{} : time,
             holiday ? QStringLiteral("All Day") : QString(), {}, {}, field(item, "forecast"), {},
             field(item, "previous"), {}, {},
             levels.contains(impact) ? QJsonValue(levels.value(impact)) : QJsonValue(QJsonValue::Null)}));
    }
    if (result.events.isEmpty())
        return FeedResult::err(
            QCoreApplication::translate("DataSources", "Forex Factory returned no readable events.").toStdString());
    // Forex Factory's published week runs Sunday through Saturday in US Eastern time.
    result.first = result.first.addDays(-(result.first.dayOfWeek() % 7));
    result.last = result.first.addDays(6);
    return FeedResult::ok(std::move(result));
}

FeedResult parse_nasdaq_economic_calendar(const QJsonDocument& response, QDate day) {
    const auto root = response.object();
    const auto status = root.value("status").toObject();
    if (status.value("rCode").toInt() != 200)
        return FeedResult::err(
            QCoreApplication::translate("DataSources", "Unexpected Nasdaq economic calendar response.").toStdString());

    EconomicCalendarFeed result{day, day, {}};
    const auto data = root.value("data");
    // Nasdaq reports no releases on some days as a business status with null data.
    if (data.isNull()) {
        const auto messages = status.value("bCodeMessage").toArray();
        if (messages.size() == 1 && messages.first().toObject().value("code").toInt() == 1002)
            return FeedResult::ok(std::move(result));
    }
    const auto rows = data.toObject().value("rows");
    if (!rows.isArray() && !rows.isNull())
        return FeedResult::err(
            QCoreApplication::translate("DataSources", "Unexpected Nasdaq economic calendar response.").toStdString());

    const auto source_zone = QTimeZone::fromSecondsAheadOfUtc(-5 * 3600);
    for (const auto& value : rows.toArray()) {
        const auto item = value.toObject();
        const QString region = field(item, "country");
        const QString title = field(item, "eventName");
        if (title.isEmpty() || region.isEmpty())
            continue;
        // The wire clock stays at UTC-05:00 through US daylight saving time.
        const QString time_text = field(item, "gmt");
        const QTime clock = QTime::fromString(time_text, QStringLiteral("HH:mm"));
        result.events.append(display_row(
            {title, nasdaq_country(region), region, day, clock.isValid() ? QDateTime(day, clock, source_zone) : QDateTime{},
             clock.isValid() ? QString() : time_text, {}, field(item, "actual"), {}, field(item, "consensus"),
             field(item, "previous"), {}, {}}));
    }
    if (result.events.isEmpty() && !rows.toArray().isEmpty())
        return FeedResult::err(
            QCoreApplication::translate("DataSources", "Nasdaq returned no readable economic events.").toStdString());
    return FeedResult::ok(std::move(result));
}

FeedResult parse_china_economic_calendar(const QJsonDocument& response, QDate start, QDate end) {
    const auto root = response.object();
    const auto items = root.value("data").toObject().value("items");
    if (root.value("code").toInt() != 20000 || !items.isArray())
        return FeedResult::err(
            QCoreApplication::translate("DataSources", "Unexpected WallstreetCN economic calendar response.")
                .toStdString());

    EconomicCalendarFeed result{start, end, {}};
    const QTimeZone shanghai("Asia/Shanghai");
    for (const auto& value : items.toArray()) {
        const auto item = value.toObject();
        if (field(item, "country_id") != QLatin1String("CH") && field(item, "country") != QStringLiteral("中国"))
            continue;
        const QString title = field(item, "title");
        const qint64 epoch = item.value("public_date").toInteger();
        if (title.isEmpty() || epoch <= 0)
            continue;
        const auto time = QDateTime::fromSecsSinceEpoch(epoch, shanghai);
        const int importance = item.value("importance").toInt();
        const QString previous = field(item, "previous");
        const QString revised = field(item, "revised");
        const bool has_revision = !reading(revised).isNull();
        result.events.append(display_row(
            {title, QStringLiteral("CN"), QStringLiteral("中国"), time.date(), time, {}, field(item, "period"),
             field(item, "actual"), field(item, "forecast"), {}, has_revision ? revised : previous,
             has_revision ? previous : QString(), field(item, "unit"),
             importance > 0 ? QJsonValue(std::min(importance, 3)) : QJsonValue(QJsonValue::Null)}));
    }
    return FeedResult::ok(std::move(result));
}

QJsonDocument economic_calendar_envelope(const QList<EconomicCalendarFeed>& feeds, const QString& request_key,
                                         QDate start, QDate end) {
    QDate first;
    QDate last;
    QList<QJsonObject> eligible;
    const QUrl parsed_url(request_key);
    const QUrlQuery query(parsed_url);
    const QString country = query.queryItemValue(QStringLiteral("country")).trimmed();
    const auto importance_text = query.queryItemValue(QStringLiteral("importance"));
    const bool filter_importance = !importance_text.isEmpty();
    const int importance = importance_text.toInt();
    for (const auto& feed : feeds) {
        if (!first.isValid() || feed.first < first)
            first = feed.first;
        if (!last.isValid() || feed.last > last)
            last = feed.last;
        for (const auto& item : feed.events) {
            auto row = item.toObject();
            const QDate day = QDate::fromString(row.take("calendar_day").toString(), Qt::ISODate);
            if (day < std::max(start, feed.first) || day > std::min(end, feed.last))
                continue;
            if (!country.isEmpty() && row.value("country").toString().compare(country, Qt::CaseInsensitive) != 0 &&
                row.value("region").toString().compare(country, Qt::CaseInsensitive) != 0)
                continue;
            if (filter_importance && row.value("importance").toInt(-1) != importance)
                continue;
            eligible.append(std::move(row));
        }
    }
    if (!first.isValid() || start > last || end < first)
        return placeholder::unavailable(
            QCoreApplication::translate("DataSources", "The selected source only covers %1 to %2.")
                .arg(first.toString(Qt::ISODate), last.toString(Qt::ISODate)));

    std::stable_sort(eligible.begin(), eligible.end(), [](const QJsonObject& a, const QJsonObject& b) {
        auto time_key = [](const QJsonObject& row) {
            const QString instant = row.value("datetime").toString();
            return instant.isEmpty() ? row.value("date").toString() : instant;
        };
        return time_key(a) < time_key(b);
    });
    const bool paged = query.hasQueryItem(QStringLiteral("page_size"));
    const int page = query_number(query, "page", 1, 500);
    const int count = paged ? query_number(query, "page_size", 50, 100) : query_number(query, "limit", 200, 500);
    const int total = static_cast<int>(eligible.size());
    const int offset = (page - 1) * count;
    QJsonArray rows;
    for (int i = offset; i < std::min(offset + count, total); ++i)
        rows.append(eligible.at(i));
    QJsonObject meta;
    if (paged) {
        meta.insert("pagination", QJsonObject{{"page", page}, {"page_size", count}, {"total", total},
                                              {"total_pages", std::max(1, (total + count - 1) / count)},
                                              {"has_more", offset + count < total}});
    }
    return QJsonDocument(QJsonObject{
        {"success", true},
        {"data", QJsonObject{{"start_date", std::max(start, first).toString(Qt::ISODate)},
                              {"end_date", std::min(end, last).toString(Qt::ISODate)},
                              {"events", rows}, {"total_count", total}}},
        {"meta", meta}});
}

} // namespace fincept::no_auth::data_sources
