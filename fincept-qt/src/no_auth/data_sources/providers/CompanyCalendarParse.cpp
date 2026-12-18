#include "no_auth/data_sources/providers/CompanyCalendar.h"

#include <QCoreApplication>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QUrlQuery>

#include <algorithm>
#include <cmath>

namespace fincept::no_auth::data_sources {
namespace {

using CompanyRows = Result<QJsonArray>;
const QJsonValue company_missing(QJsonValue::Null);

QString company_text(const QJsonObject& row, const char* key) {
    return row.value(QLatin1String(key)).toString().trimmed();
}

QJsonValue company_number(const QJsonValue& value) {
    if (value.isDouble())
        return value;
    QString text = value.toString().trimmed();
    const bool accounting = text.startsWith(QLatin1Char('(')) && text.endsWith(QLatin1Char(')'));
    if (accounting)
        text = text.mid(1, text.size() - 2);
    text.remove(QLatin1Char(','));
    text.remove(QLatin1Char('$'));
    bool ok = false;
    const double parsed = text.toDouble(&ok);
    return ok && std::isfinite(parsed) ? QJsonValue(accounting ? -parsed : parsed) : company_missing;
}

QJsonObject company_earnings_amounts(const QJsonValue& estimate, const QJsonValue& actual) {
    const auto forecast = company_number(estimate);
    const auto reported = company_number(actual);
    QJsonValue surprise = company_missing;
    if (forecast.isDouble() && reported.isDouble() && forecast.toDouble() != 0.0) {
        // The calendar model and renderer use percentage points.
        const double percent = 100.0 * (reported.toDouble() - forecast.toDouble()) / std::abs(forecast.toDouble());
        if (std::isfinite(percent))
            surprise = percent;
    }
    return {{"eps_estimate", forecast}, {"eps_actual", reported}, {"eps_surprise_pct", surprise}};
}

bool company_rows_valid(const QJsonValue& rows) {
    return rows.isArray() || rows.isNull();
}

QString company_iso_date(const QString& text) {
    auto date = QDate::fromString(text.left(10), Qt::ISODate);
    if (!date.isValid())
        date = QDate::fromString(text, QStringLiteral("M/d/yyyy"));
    return date.toString(Qt::ISODate);
}

QJsonObject company_earnings_identity(const QString& day, const QString& symbol, const QString& company,
                                      const QString& event, const QString& timing, const QJsonValue& cap) {
    return {{"date", day}, {"symbol", symbol}, {"company", company}, {"event", event},
            {"timing", timing}, {"market_cap", company_number(cap)}};
}

void company_append_earnings(QJsonArray& rows, QJsonObject row, const QJsonValue& estimate, const QJsonValue& actual) {
    const auto amounts = company_earnings_amounts(estimate, actual);
    for (auto it = amounts.begin(); it != amounts.end(); ++it)
        row.insert(it.key(), it.value());
    rows.append(row);
}

} // namespace

Result<QJsonArray> parse_nasdaq_earnings(const QJsonDocument& document) {
    const auto payload = document.object().value("data").toObject();
    const auto day = QLocale::c().toDate(company_text(payload, "asOf"), QStringLiteral("ddd, MMM d, yyyy"));
    const auto feed = payload.value("rows");
    if (!day.isValid() || !company_rows_valid(feed))
        return CompanyRows::err(
            QCoreApplication::translate("DataSources", "Unexpected Nasdaq earnings response.").toStdString());
    QJsonArray rows;
    for (const auto& entry : feed.toArray()) {
        const auto item = entry.toObject();
        const auto symbol = company_text(item, "symbol");
        if (symbol.isEmpty())
            continue;
        const auto hour = company_text(item, "time");
        const auto timing = hour == QLatin1String("time-pre-market")     ? QStringLiteral("BMO")
                            : hour == QLatin1String("time-after-hours") ? QStringLiteral("AMC")
                                                                       : QStringLiteral("TNS");
        company_append_earnings(rows,
                                company_earnings_identity(day.toString(Qt::ISODate), symbol, company_text(item, "name"),
                                                          company_text(item, "fiscalQuarterEnding"), timing,
                                                          item.value("marketCap")),
                                item.value("epsForecast"), item.value("eps"));
    }
    return CompanyRows::ok(std::move(rows));
}

Result<QJsonArray> parse_finnhub_earnings(const QJsonDocument& document) {
    const auto feed = document.object().value("earningsCalendar");
    if (!feed.isArray())
        return CompanyRows::err(
            QCoreApplication::translate("DataSources", "Unexpected Finnhub earnings response.").toStdString());
    QJsonArray rows;
    for (const auto& entry : feed.toArray()) {
        const auto item = entry.toObject();
        const auto day = company_iso_date(company_text(item, "date"));
        const auto symbol = company_text(item, "symbol");
        if (day.isEmpty() || symbol.isEmpty())
            continue;
        const auto hour = company_text(item, "hour");
        const auto timing = hour == QLatin1String("bmo")   ? QStringLiteral("BMO")
                            : hour == QLatin1String("amc") ? QStringLiteral("AMC")
                            : hour == QLatin1String("dmh") ? QStringLiteral("TAS")
                                                           : QStringLiteral("TNS");
        const auto quarter = item.value("quarter").toInt();
        const auto year = item.value("year").toInt();
        const auto period = quarter >= 1 && quarter <= 4 && year > 0
                                ? QStringLiteral("Q%1 %2").arg(quarter).arg(year)
                                : QString{};
        company_append_earnings(rows, company_earnings_identity(day, symbol, {}, period, timing, company_missing),
                                item.value("epsEstimate"), item.value("epsActual"));
    }
    return CompanyRows::ok(std::move(rows));
}

Result<QJsonArray> parse_china_earnings(const QJsonDocument& document) {
    const auto root = document.object();
    if (root.value("code").toInt(-1) == 9201 && root.value("result").isNull())
        return CompanyRows::ok({});
    const auto feed = root.value("result").toObject().value("data");
    if (!root.value("success").toBool() || !feed.isArray())
        return CompanyRows::err(
            QCoreApplication::translate("DataSources", "Unexpected Eastmoney earnings disclosure response.")
                .toStdString());
    QJsonArray rows;
    for (const auto& entry : feed.toArray()) {
        const auto item = entry.toObject();
        auto symbol = company_text(item, "SECUCODE");
        if (symbol.isEmpty())
            symbol = company_text(item, "SECURITY_CODE");
        QString day;
        for (const char* field : {"ACTUAL_PUBLISH_DATE", "APPOINT_PUBLISH_DATE", "THIRD_CHANGE_DATE",
                                  "SECOND_CHANGE_DATE", "FIRST_CHANGE_DATE", "FIRST_APPOINT_DATE"}) {
            day = company_iso_date(company_text(item, field));
            if (!day.isEmpty())
                break;
        }
        if (day.isEmpty() || symbol.isEmpty())
            continue;
        company_append_earnings(rows,
                                company_earnings_identity(day, symbol, company_text(item, "SECURITY_NAME_ABBR"),
                                                          company_text(item, "REPORT_TYPE_NAME"), {}, company_missing),
                                company_missing, company_missing);
    }
    return CompanyRows::ok(std::move(rows));
}

Result<QJsonArray> parse_nasdaq_ipos(const QJsonDocument& document) {
    const auto payload = document.object().value("data").toObject();
    struct Stage {
        const char* key;
        const char* name;
        const char* date;
    };
    constexpr Stage stages[]{{"priced", "Priced", "pricedDate"}, {"upcoming", "Expected", "expectedPriceDate"},
                             {"filed", "Filed", "filedDate"}, {"withdrawn", "Withdrawn", "withdrawDate"}};
    static const QRegularExpression range_separator(QStringLiteral("\\s*[-–—]\\s*"));
    QJsonArray rows;
    for (const auto& stage : stages) {
        const QLatin1String kind(stage.key);
        auto branch = payload.value(kind).toObject();
        if (kind == QLatin1String("upcoming"))
            branch = branch.value("upcomingTable").toObject();
        const auto feed = branch.value("rows");
        if (!company_rows_valid(feed))
            return CompanyRows::err(
                QCoreApplication::translate("DataSources", "Unexpected Nasdaq IPO response.").toStdString());
        for (const auto& entry : feed.toArray()) {
            const auto item = entry.toObject();
            const auto day = company_iso_date(company_text(item, stage.date));
            const auto company = company_text(item, "companyName");
            if (day.isEmpty() || company.isEmpty())
                continue;

            QJsonValue offer = company_missing;
            QJsonValue from = company_missing;
            QJsonValue to = company_missing;
            const auto price = item.value("proposedSharePrice");
            if (kind == QLatin1String("priced")) {
                offer = company_number(price);
            } else {
                const auto parts = price.toString().split(range_separator);
                if (parts.size() == 1) {
                    from = to = company_number(price);
                } else if (parts.size() == 2) {
                    const auto low = company_number(parts.first());
                    const auto high = company_number(parts.last());
                    if (low.isDouble() && high.isDouble() && low.toDouble() <= high.toDouble()) {
                        from = low;
                        to = high;
                    }
                }
            }

            rows.append(QJsonObject{{"date", day}, {"symbol", company_text(item, "proposedTickerSymbol")},
                                    {"company", company}, {"exchange", company_text(item, "proposedExchange")},
                                    {"deal_type", QString::fromLatin1(stage.name)}, {"currency", "USD"},
                                    {"filing_date", company_iso_date(company_text(item, "filedDate"))},
                                    {"amended_date", company_iso_date(company_text(item, "amendedDate"))},
                                    {"price_from", from}, {"price_to", to}, {"offer_price", offer},
                                    {"shares", company_number(item.value("sharesOffered"))}});
        }
    }
    return CompanyRows::ok(std::move(rows));
}

Result<QJsonArray> parse_nasdaq_splits(const QJsonDocument& document) {
    const auto feed = document.object().value("data").toObject().value("rows");
    if (!company_rows_valid(feed))
        return CompanyRows::err(
            QCoreApplication::translate("DataSources", "Unexpected Nasdaq splits response.").toStdString());
    QJsonArray rows;
    for (const auto& entry : feed.toArray()) {
        const auto item = entry.toObject();
        const auto symbol = company_text(item, "symbol");
        const auto date = company_iso_date(company_text(item, "executionDate"));
        if (symbol.isEmpty() || date.isEmpty())
            continue;
        const auto ratio = company_text(item, "ratio").split(QLatin1Char(':'));
        QJsonValue old_shares = company_missing;
        QJsonValue new_shares = company_missing;
        if (ratio.size() == 2) {
            const auto next = company_number(ratio.first());
            const auto previous = company_number(ratio.last());
            if (next.toDouble() > 0 && previous.toDouble() > 0) {
                old_shares = previous;
                new_shares = next;
            }
        }
        rows.append(QJsonObject{{"effective_date", date}, {"payable_date", company_missing}, {"symbol", symbol},
                                {"company", company_text(item, "name")}, {"new_shares", new_shares},
                                {"old_shares", old_shares}, {"optionable", company_missing}});
    }
    return CompanyRows::ok(std::move(rows));
}

QJsonDocument company_calendar_envelope(services::fincept_data::CalendarKind kind, const QJsonArray& rows,
                                        const QString& key, QDate start, QDate end) {
    using services::fincept_data::CalendarKind;
    const QUrlQuery query{QUrl(key)};
    const auto filter = query.queryItemValue("symbol").trimmed().toUpper();
    const bool china = query.queryItemValue("market") == QLatin1String("cn");
    const auto date_key = kind == CalendarKind::Splits ? QLatin1String("effective_date") : QLatin1String("date");
    QList<QJsonObject> eligible;
    QSet<QByteArray> seen;
    for (const auto& value : rows) {
        const auto row = value.toObject();
        const auto date = QDate::fromString(row.value(date_key).toString(), Qt::ISODate);
        if (!date.isValid() || date < start || date > end)
            continue;
        const auto symbol = company_text(row, "symbol").toUpper();
        if (!filter.isEmpty() && filter != symbol && (!china || filter != symbol.section(QLatin1Char('.'), 0, 0)))
            continue;
        const auto identity = QJsonDocument(row).toJson(QJsonDocument::Compact);
        if (!seen.contains(identity)) {
            seen.insert(identity);
            eligible.append(row);
        }
    }
    const bool by_cap = kind == CalendarKind::Earnings && query.queryItemValue("sort") == QLatin1String("market_cap");
    std::sort(eligible.begin(), eligible.end(), [by_cap, date_key](const QJsonObject& a, const QJsonObject& b) {
        if (by_cap) {
            const auto cap_a = a.value("market_cap").toDouble(-1);
            const auto cap_b = b.value("market_cap").toDouble(-1);
            if (cap_a != cap_b)
                return cap_a > cap_b;
        }
        const auto date_a = a.value(date_key).toString();
        const auto date_b = b.value(date_key).toString();
        if (date_a != date_b)
            return date_a < date_b;
        const auto symbol_a = company_text(a, "symbol");
        const auto symbol_b = company_text(b, "symbol");
        return symbol_a != symbol_b ? symbol_a < symbol_b : company_text(a, "company") < company_text(b, "company");
    });
    const auto page = std::clamp(query.queryItemValue("page").toInt(), 1, 500);
    const auto page_size = query.hasQueryItem("page_size") ? std::clamp(query.queryItemValue("page_size").toInt(), 1, 100)
                                                         : 50;
    const auto offset = (page - 1) * page_size;
    const int total = eligible.size();
    QJsonArray events;
    for (int i = offset; i < std::min(offset + page_size, total); ++i)
        events.append(eligible.at(i));
    const QJsonObject pagination{{"page", page}, {"page_size", page_size}, {"total", total},
                                 {"total_pages", std::max(1, (total + page_size - 1) / page_size)},
                                 {"has_more", offset + page_size < total}};
    return QJsonDocument(QJsonObject{
        {"success", true},
        {"data", QJsonObject{{"events", events}, {"total_count", total}, {"symbol", filter},
                             {"start_date", start.toString(Qt::ISODate)}, {"end_date", end.toString(Qt::ISODate)}}},
        {"meta", QJsonObject{{"pagination", pagination}}}});
}

} // namespace fincept::no_auth::data_sources
