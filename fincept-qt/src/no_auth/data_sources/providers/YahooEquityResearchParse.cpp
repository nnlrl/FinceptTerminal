#include "no_auth/data_sources/providers/YahooEquityResearch.h"
#include "services/options/OptionModels.h"
#include "services/options/OptionPricing.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QTimeZone>
#include <QUrlQuery>

#include <algorithm>
#include <cmath>

namespace fincept::no_auth::data_sources {
namespace {

constexpr double kFallbackRate = 0.04; // Used only when no Treasury zero curve is available.
constexpr double kSecondsPerYear = 365.0 * 24 * 60 * 60;

double positive(const QJsonValue& value) {
    const double number = value.toDouble();
    return std::isfinite(number) && number > 0 ? number : 0;
}

int query_int(const QUrlQuery& query, const QString& name, int minimum, int maximum, int fallback) {
    bool ok = false;
    const int value = query.queryItemValue(name).toInt(&ok);
    return ok ? std::clamp(value, minimum, maximum) : fallback;
}

QList<QJsonObject> filter_strikes(const QJsonArray& json, double spot, int around) {
    QList<QJsonObject> contracts;
    QList<double> strikes;
    for (const auto value : json) {
        auto row = value.toObject();
        const double strike = positive(row.value("strike"));
        if (strike > 0) {
            strikes.append(strike);
            contracts.append(std::move(row));
        }
    }
    std::sort(contracts.begin(), contracts.end(), [](const QJsonObject& a, const QJsonObject& b) {
        const double ka = a.value("strike").toDouble();
        const double kb = b.value("strike").toDouble();
        if (ka != kb)
            return ka < kb;
        return a.value("type").toString() < b.value("type").toString();
    });
    if (around <= 0 || spot <= 0 || strikes.isEmpty())
        return contracts;

    std::sort(strikes.begin(), strikes.end());
    strikes.erase(std::unique(strikes.begin(), strikes.end()), strikes.end());
    const auto nearest =
        std::min_element(strikes.cbegin(), strikes.cend(),
                         [spot](double a, double b) { return std::abs(a - spot) < std::abs(b - spot); }) -
        strikes.cbegin();
    const double low = strikes[std::max<qsizetype>(0, nearest - around)];
    const double high = strikes[std::min(nearest + around, strikes.size() - 1)];
    contracts.removeIf([low, high](const QJsonObject& row) {
        const double strike = row.value("strike").toDouble();
        return strike < low || strike > high;
    });
    return contracts;
}

bool enrich_option(QJsonObject& row, double spot, int dte, double years, double rate, double dividend) {
    const bool call = row.value("type").toString() == QLatin1String("call");
    const double strike = row.value("strike").toDouble();
    const double bid = positive(row.value("bid"));
    const double ask = positive(row.value("ask"));
    const double mid = bid > 0 && ask >= bid ? bid + (ask - bid) / 2 : 0;
    row.insert("mid", mid > 0 ? QJsonValue(mid) : QJsonValue::Null);
    row.insert("dte", dte >= 0 ? QJsonValue(dte) : QJsonValue::Null);
    row.insert("in_the_money", spot > 0 ? QJsonValue(call ? spot > strike : spot < strike) : QJsonValue::Null);
    if (bid == 0)
        row.insert("bid", QJsonValue::Null);
    if (ask == 0)
        row.insert("ask", QJsonValue::Null);

    // Yahoo's floor value for no usable IV is near 0.00001.
    const double feed_iv = positive(row.value("iv"));
    double sigma = feed_iv > 1e-4 ? feed_iv : 0;
    if (spot > 0 && years > 0 && mid > 0) {
        const auto solved =
            services::options::pricing::bsm_implied_vol(mid, spot, strike, years, rate, dividend, call);
        if (solved.status == services::options::pricing::IvStatus::Ok && solved.sigma > 1e-3 && solved.sigma < 10)
            sigma = solved.sigma;
    }
    row.insert("iv", sigma > 0 ? QJsonValue(sigma) : QJsonValue::Null);
    if (spot <= 0 || years <= 0 || sigma <= 0)
        return false;
    const auto greeks = services::options::models::bsm_full(call, spot, strike, years, rate, dividend, sigma);
    if (!greeks.valid)
        return false;
    row.insert("delta", greeks.delta);
    row.insert("gamma", greeks.gamma);
    row.insert("theta", greeks.theta / 365.0);
    row.insert("vega", greeks.vega / 100.0);
    row.insert("rho", greeks.rho / 100.0);
    row.insert("theo", greeks.price);
    return true;
}

void enrich_chain(QJsonObject& data, QJsonObject& meta, const QUrlQuery& query, const QDateTime& fetched_at,
                  const services::options::rates::ZeroCurve& curve) {
    const QJsonObject underlying = data.value("underlying").toObject();
    const QString quote_time = underlying.value("last_trade_time").toString();
    const QDateTime quoted_at = QDateTime::fromString(quote_time, Qt::ISODate);
    const double spot = positive(underlying.value("price"));
    const QDate expiration = QDate::fromString(data.value("expiration").toString(), Qt::ISODate);
    const QTimeZone new_york("America/New_York");
    const QTimeZone market_zone = new_york.isValid() ? new_york : QTimeZone::fromSecondsAheadOfUtc(-18000);
    const QDate current_date = fetched_at.toTimeZone(market_zone).date();
    const int dte = expiration.isValid() ? static_cast<int>(current_date.daysTo(expiration)) : -1;
    const QDateTime expiration_close(expiration, QTime(16, 0), market_zone);
    // Pair delayed market prices with their underlying quote timestamp as in Derivatives.
    const QDateTime valuation = quoted_at.isValid() ? quoted_at : fetched_at;
    const double years = dte >= 0 ? valuation.secsTo(expiration_close) / kSecondsPerYear : 0;
    const double rate = curve.empty() ? kFallbackRate : curve.rate_at(years);
    const double dividend = positive(data.take("trailing_dividend_yield"));
    const int around = query_int(query, "strikes_around_atm", 0, 100, 0);
    auto contracts = filter_strikes(data.value("contracts").toArray(), spot, around);
    bool greeks_available = false;
    for (auto& row : contracts)
        greeks_available = enrich_option(row, spot, dte, years, rate, dividend) || greeks_available;

    const int page = query_int(query, "page", 1, 1000, 1);
    const int size = query_int(query, "page_size", 1, 500, 500);
    const int total = static_cast<int>(contracts.size());
    const int start = (page - 1) * size;
    const int end = std::min(start + size, total);
    QJsonArray page_contracts;
    for (int i = start; i < end; ++i)
        page_contracts.append(contracts[i]);
    data.insert("contracts", page_contracts);
    data.insert("greeks_available", greeks_available);
    if (quoted_at.isValid()) {
        meta.insert("source_time", quote_time);
        meta.insert("source_timezone", "UTC");
    }
    meta.insert("delayed_minutes", data.take("delayed_minutes"));
    meta.insert("pagination", QJsonObject{{"page", page},
                                          {"page_size", size},
                                          {"total", total},
                                          {"total_pages", (total + size - 1) / size},
                                          {"has_more", end < total}});
}

} // namespace

QJsonDocument yahoo_equity_envelope(const QJsonDocument& response, const QString& dataset, const QString& request_key,
                                    const QDateTime& fetched_at, const services::options::rates::ZeroCurve& curve) {
    const auto result = response.object();
    if (!result.value("success").toBool() || !result.value("data").isObject()) {
        const QString message = result.value("error").toString(result.value("message").toString());
        return placeholder::request_error(
            message.isEmpty()
                ? QCoreApplication::translate("DataSources", "Yahoo Finance returned an invalid response.")
                : message);
    }

    auto data = result.value("data").toObject();
    QJsonObject meta{{"as_of", fetched_at.toUTC().toString(Qt::ISODate)}};
    if (dataset == QLatin1String("options"))
        enrich_chain(data, meta, QUrlQuery(QUrl(request_key)), fetched_at, curve);
    return QJsonDocument(QJsonObject{{"success", true}, {"data", data}, {"meta", meta}});
}

} // namespace fincept::no_auth::data_sources
