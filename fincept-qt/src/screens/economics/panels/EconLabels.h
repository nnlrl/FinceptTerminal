#pragma once

#include <QCoreApplication>
#include <QHash>
#include <QString>

namespace fincept::screens::econ_labels {

// Only recognised keys and enumerated labels have a display translation. Keep
// the original spelling for unknown fields, sorting, chart IDs and export.
inline QString field(const QString& raw) {
    static const QHash<QString, const char*> labels = {
        {QStringLiteral("ticker"), QT_TRANSLATE_NOOP("EconField", "ticker")},
        {QStringLiteral("provider"), QT_TRANSLATE_NOOP("EconField", "provider")},
        {QStringLiteral("as_of"), QT_TRANSLATE_NOOP("EconField", "as_of")},
        {QStringLiteral("change_pct"), QT_TRANSLATE_NOOP("EconField", "change_pct")},
        {QStringLiteral("change_bp"), QT_TRANSLATE_NOOP("EconField", "change_bp")},
        {QStringLiteral("comm_net"), QT_TRANSLATE_NOOP("EconField", "comm_net")},
        {QStringLiteral("noncomm_net"), QT_TRANSLATE_NOOP("EconField", "noncomm_net")},
        {QStringLiteral("oi_trend"), QT_TRANSLATE_NOOP("EconField", "oi_trend")},
        {QStringLiteral("comm_bias"), QT_TRANSLATE_NOOP("EconField", "comm_bias")},
        {QStringLiteral("noncomm_bias"), QT_TRANSLATE_NOOP("EconField", "noncomm_bias")},
        {QStringLiteral("date"), QT_TRANSLATE_NOOP("EconField", "date")},
        {QStringLiteral("time"), QT_TRANSLATE_NOOP("EconField", "time")},
        {QStringLiteral("currency"), QT_TRANSLATE_NOOP("EconField", "currency")},
        {QStringLiteral("impact_label"), QT_TRANSLATE_NOOP("EconField", "impact_label")},
        {QStringLiteral("impact"), QT_TRANSLATE_NOOP("EconField", "impact")},
        {QStringLiteral("event"), QT_TRANSLATE_NOOP("EconField", "event")},
        {QStringLiteral("forecast"), QT_TRANSLATE_NOOP("EconField", "forecast")},
        {QStringLiteral("previous"), QT_TRANSLATE_NOOP("EconField", "previous")},
        {QStringLiteral("actual"), QT_TRANSLATE_NOOP("EconField", "actual")},
        {QStringLiteral("datetime"), QT_TRANSLATE_NOOP("EconField", "datetime")},
        {QStringLiteral("period"), QT_TRANSLATE_NOOP("EconField", "period")},
        {QStringLiteral("time_period"), QT_TRANSLATE_NOOP("EconField", "time_period")},
        {QStringLiteral("obs_date"), QT_TRANSLATE_NOOP("EconField", "obs_date")},
        {QStringLiteral("observation_date"), QT_TRANSLATE_NOOP("EconField", "observation_date")},
        {QStringLiteral("record_date"), QT_TRANSLATE_NOOP("EconField", "record_date")},
        {QStringLiteral("ref_date"), QT_TRANSLATE_NOOP("EconField", "ref_date")},
        {QStringLiteral("report_date"), QT_TRANSLATE_NOOP("EconField", "report_date")},
        {QStringLiteral("year"), QT_TRANSLATE_NOOP("EconField", "year")},
        {QStringLiteral("month"), QT_TRANSLATE_NOOP("EconField", "month")},
        {QStringLiteral("week"), QT_TRANSLATE_NOOP("EconField", "week")},
        {QStringLiteral("value"), QT_TRANSLATE_NOOP("EconField", "value")},
        {QStringLiteral("obs_value"), QT_TRANSLATE_NOOP("EconField", "obs_value")},
        {QStringLiteral("rate"), QT_TRANSLATE_NOOP("EconField", "rate")},
        {QStringLiteral("amount"), QT_TRANSLATE_NOOP("EconField", "amount")},
        {QStringLiteral("series"), QT_TRANSLATE_NOOP("EconField", "series")},
        {QStringLiteral("series_id"), QT_TRANSLATE_NOOP("EconField", "series_id")},
        {QStringLiteral("country"), QT_TRANSLATE_NOOP("EconField", "country")},
        {QStringLiteral("country_code"), QT_TRANSLATE_NOOP("EconField", "country_code")},
        {QStringLiteral("indicator"), QT_TRANSLATE_NOOP("EconField", "indicator")},
        {QStringLiteral("category"), QT_TRANSLATE_NOOP("EconField", "category")},
        {QStringLiteral("frequency"), QT_TRANSLATE_NOOP("EconField", "frequency")},
        {QStringLiteral("unit"), QT_TRANSLATE_NOOP("EconField", "unit")},
        {QStringLiteral("units"), QT_TRANSLATE_NOOP("EconField", "units")},
        {QStringLiteral("change"), QT_TRANSLATE_NOOP("EconField", "change")},
        {QStringLiteral("pct_change"), QT_TRANSLATE_NOOP("EconField", "pct_change")},
        {QStringLiteral("yoy"), QT_TRANSLATE_NOOP("EconField", "yoy")},
        {QStringLiteral("mom"), QT_TRANSLATE_NOOP("EconField", "mom")},
        {QStringLiteral("qoq"), QT_TRANSLATE_NOOP("EconField", "qoq")},
        {QStringLiteral("status"), QT_TRANSLATE_NOOP("EconField", "status")},
        {QStringLiteral("source"), QT_TRANSLATE_NOOP("EconField", "source")},
        {QStringLiteral("region"), QT_TRANSLATE_NOOP("EconField", "region")},
        {QStringLiteral("market"), QT_TRANSLATE_NOOP("EconField", "market")},
        {QStringLiteral("symbol"), QT_TRANSLATE_NOOP("EconField", "symbol")},
        {QStringLiteral("price"), QT_TRANSLATE_NOOP("EconField", "price")},
        {QStringLiteral("yield"), QT_TRANSLATE_NOOP("EconField", "yield")},
        {QStringLiteral("maturity"), QT_TRANSLATE_NOOP("EconField", "maturity")},
        {QStringLiteral("volume"), QT_TRANSLATE_NOOP("EconField", "volume")},
        {QStringLiteral("open_interest"), QT_TRANSLATE_NOOP("EconField", "open_interest")},
        {QStringLiteral("noncommercial_long"), QT_TRANSLATE_NOOP("EconField", "noncommercial_long")},
        {QStringLiteral("noncommercial_short"), QT_TRANSLATE_NOOP("EconField", "noncommercial_short")},
        {QStringLiteral("commercial_long"), QT_TRANSLATE_NOOP("EconField", "commercial_long")},
        {QStringLiteral("commercial_short"), QT_TRANSLATE_NOOP("EconField", "commercial_short")},
        {QStringLiteral("noncommercial_net"), QT_TRANSLATE_NOOP("EconField", "noncommercial_net")},
        {QStringLiteral("commercial_net"), QT_TRANSLATE_NOOP("EconField", "commercial_net")},
        {QStringLiteral("net"), QT_TRANSLATE_NOOP("EconField", "net")},
        {QStringLiteral("description"), QT_TRANSLATE_NOOP("EconField", "description")},
        {QStringLiteral("name"), QT_TRANSLATE_NOOP("EconField", "name")},
        {QStringLiteral("revision"), QT_TRANSLATE_NOOP("EconField", "revision")},
        {QStringLiteral("projection"), QT_TRANSLATE_NOOP("EconField", "projection")},
        {QStringLiteral("estimate"), QT_TRANSLATE_NOOP("EconField", "estimate")},
    };
    const char* label = labels.value(raw.toLower());
    if (!label)
        return raw;
    const auto translated = QCoreApplication::translate("EconField", label);
    return translated == QLatin1String(label) ? raw : translated;
}

inline QString metadata(const QString& raw) {
    static const QHash<QString, const char*> labels = {
        {QStringLiteral("current usd"), QT_TRANSLATE_NOOP("EconMetadata", "Current USD")},
        {QStringLiteral("% yoy"), QT_TRANSLATE_NOOP("EconMetadata", "% YoY")},
        {QStringLiteral("% of labour force"), QT_TRANSLATE_NOOP("EconMetadata", "% of labour force")},
        {QStringLiteral("people"), QT_TRANSLATE_NOOP("EconMetadata", "People")},
        {QStringLiteral("barrels per ounce"), QT_TRANSLATE_NOOP("EconMetadata", "barrels per ounce")},
        {QStringLiteral("index points"), QT_TRANSLATE_NOOP("EconMetadata", "index points")},
        {QStringLiteral("% change"), QT_TRANSLATE_NOOP("EconMetadata", "% change")},
        {QStringLiteral("$ per capita"), QT_TRANSLATE_NOOP("EconMetadata", "$ per capita")},
        {QStringLiteral("daily"), QT_TRANSLATE_NOOP("EconMetadata", "Daily")},
        {QStringLiteral("weekly"), QT_TRANSLATE_NOOP("EconMetadata", "Weekly")},
        {QStringLiteral("monthly"), QT_TRANSLATE_NOOP("EconMetadata", "Monthly")},
        {QStringLiteral("quarterly"), QT_TRANSLATE_NOOP("EconMetadata", "Quarterly")},
        {QStringLiteral("semiannual"), QT_TRANSLATE_NOOP("EconMetadata", "Semiannual")},
        {QStringLiteral("annual"), QT_TRANSLATE_NOOP("EconMetadata", "Annual")},
        {QStringLiteral("yearly"), QT_TRANSLATE_NOOP("EconMetadata", "Yearly")},
        {QStringLiteral("seasonally adjusted"), QT_TRANSLATE_NOOP("EconMetadata", "Seasonally Adjusted")},
        {QStringLiteral("not seasonally adjusted"), QT_TRANSLATE_NOOP("EconMetadata", "Not Seasonally Adjusted")},
        {QStringLiteral("seasonally adjusted annual rate"),
         QT_TRANSLATE_NOOP("EconMetadata", "Seasonally Adjusted Annual Rate")},
        {QStringLiteral("percent"), QT_TRANSLATE_NOOP("EconMetadata", "Percent")},
        {QStringLiteral("percentage points"), QT_TRANSLATE_NOOP("EconMetadata", "Percentage points")},
        {QStringLiteral("basis points"), QT_TRANSLATE_NOOP("EconMetadata", "Basis points")},
        {QStringLiteral("billions of dollars"), QT_TRANSLATE_NOOP("EconMetadata", "Billions of Dollars")},
        {QStringLiteral("millions of dollars"), QT_TRANSLATE_NOOP("EconMetadata", "Millions of Dollars")},
        {QStringLiteral("billions $"), QT_TRANSLATE_NOOP("EconMetadata", "Billions $")},
        {QStringLiteral("million us dollar"), QT_TRANSLATE_NOOP("EconMetadata", "Million US dollar")},
        {QStringLiteral("usd billions"), QT_TRANSLATE_NOOP("EconMetadata", "USD billions")},
        {QStringLiteral("millions"), QT_TRANSLATE_NOOP("EconMetadata", "millions")},
        {QStringLiteral("intl $ billions"), QT_TRANSLATE_NOOP("EconMetadata", "intl $ billions")},
        {QStringLiteral("intl $"), QT_TRANSLATE_NOOP("EconMetadata", "intl $")},
        {QStringLiteral("percent change"), QT_TRANSLATE_NOOP("EconMetadata", "Percent Change")},
        {QStringLiteral("index"), QT_TRANSLATE_NOOP("EconMetadata", "Index")},
        {QStringLiteral("ratio"), QT_TRANSLATE_NOOP("EconMetadata", "Ratio")},
        {QStringLiteral("persons"), QT_TRANSLATE_NOOP("EconMetadata", "Persons")},
        {QStringLiteral("thousands of persons"), QT_TRANSLATE_NOOP("EconMetadata", "Thousands of Persons")},
        {QStringLiteral("contracts"), QT_TRANSLATE_NOOP("EconMetadata", "Contracts")},
    };
    const char* label = labels.value(raw.toLower());
    if (!label)
        return raw;
    const auto translated = QCoreApplication::translate("EconMetadata", label);
    return translated == QLatin1String(label) ? raw : translated;
}

inline QString impact(const QString& raw) {
    static const QHash<QString, const char*> labels = {
        {QStringLiteral("high"), QT_TRANSLATE_NOOP("EconImpact", "High")},
        {QStringLiteral("medium"), QT_TRANSLATE_NOOP("EconImpact", "Medium")},
        {QStringLiteral("low"), QT_TRANSLATE_NOOP("EconImpact", "Low")},
        {QStringLiteral("holiday"), QT_TRANSLATE_NOOP("EconImpact", "Holiday")},
        {QStringLiteral("non-economic"), QT_TRANSLATE_NOOP("EconImpact", "Non-Economic")},
    };
    const char* label = labels.value(raw.toLower());
    return label ? QCoreApplication::translate("EconImpact", label) : raw;
}

inline QString preset(const QString& label) {
    return QCoreApplication::translate("EconPreset", label.toUtf8().constData());
}

inline QString market(const QString& raw) {
    static const char* const labels[] = {
        QT_TRANSLATE_NOOP("EconMarket", "Normal (Upward Sloping)"),
        QT_TRANSLATE_NOOP("EconMarket", "Inverted (Downward Sloping)"),
        QT_TRANSLATE_NOOP("EconMarket", "Flat"),
        QT_TRANSLATE_NOOP("EconMarket", "Humped"),
        QT_TRANSLATE_NOOP("EconMarket", "U-Shaped"),
        QT_TRANSLATE_NOOP("EconMarket", "Low Fear (Complacency)"),
        QT_TRANSLATE_NOOP("EconMarket", "Normal"),
        QT_TRANSLATE_NOOP("EconMarket", "Elevated Fear"),
        QT_TRANSLATE_NOOP("EconMarket", "Extreme Fear"),
        QT_TRANSLATE_NOOP("EconMarket", "Potential recession signal - markets expect rate cuts"),
        QT_TRANSLATE_NOOP("EconMarket", "Near-term uncertainty with longer-term stability expected"),
        QT_TRANSLATE_NOOP(
            "EconMarket",
            "Short end above the belly - markets price near-term rate cuts, with term premium lifting the long end"),
        QT_TRANSLATE_NOOP("EconMarket", "Uncertain outlook - possible transition period"),
        QT_TRANSLATE_NOOP("EconMarket", "Steep curve - strong growth / reflation expectations or a large term premium"),
        QT_TRANSLATE_NOOP("EconMarket", "Upward sloping - normal term premium, typical of an expansion"),
        QT_TRANSLATE_NOOP("EconMarket", "increasing"),
        QT_TRANSLATE_NOOP("EconMarket", "decreasing"),
        QT_TRANSLATE_NOOP("EconMarket", "bullish"),
        QT_TRANSLATE_NOOP("EconMarket", "bearish"),
        QT_TRANSLATE_NOOP("EconMarket", "neutral"),
    };
    for (const char* label : labels) {
        if (raw == QLatin1String(label))
            return QCoreApplication::translate("EconMarket", label);
    }
    return raw;
}

inline QString indicator(const QString& raw) {
    static const char* const labels[] = {
        QT_TRANSLATE_NOOP("EconIndicator", "Nominal GDP"),
        QT_TRANSLATE_NOOP("EconIndicator", "Real GDP Growth"),
        QT_TRANSLATE_NOOP("EconIndicator", "Consumer Price Inflation"),
        QT_TRANSLATE_NOOP("EconIndicator", "Unemployment (ILO Estimate)"),
        QT_TRANSLATE_NOOP("EconIndicator", "Population"),
        QT_TRANSLATE_NOOP("EconIndicator", "GDP Growth (Year to Date)"),
        QT_TRANSLATE_NOOP("EconIndicator", "Manufacturing PMI"),
        QT_TRANSLATE_NOOP("EconIndicator", "National Accounts"),
        QT_TRANSLATE_NOOP("EconIndicator", "Prices"),
        QT_TRANSLATE_NOOP("EconIndicator", "Labour"),
        QT_TRANSLATE_NOOP("EconIndicator", "Industry"),
        QT_TRANSLATE_NOOP("EconIndicator", "Inflation"),
        QT_TRANSLATE_NOOP("EconIndicator", "Employment"),
        QT_TRANSLATE_NOOP("EconIndicator", "Trade"),
        QT_TRANSLATE_NOOP("EconIndicator", "GDP"),
        QT_TRANSLATE_NOOP("EconIndicator", "Holiday"),
    };
    for (const char* label : labels) {
        if (raw == QLatin1String(label))
            return QCoreApplication::translate("EconIndicator", label);
    }
    return raw;
}

inline QString region(const QString& raw) {
    static const char* const labels[] = {
        QT_TRANSLATE_NOOP("EconRegion", "United States"), QT_TRANSLATE_NOOP("EconRegion", "China"),
        QT_TRANSLATE_NOOP("EconRegion", "Euro Area"),     QT_TRANSLATE_NOOP("EconRegion", "Euro area"),
        QT_TRANSLATE_NOOP("EconRegion", "Japan"),         QT_TRANSLATE_NOOP("EconRegion", "United Kingdom"),
        QT_TRANSLATE_NOOP("EconRegion", "Switzerland"),   QT_TRANSLATE_NOOP("EconRegion", "Germany"),
        QT_TRANSLATE_NOOP("EconRegion", "Australia"),     QT_TRANSLATE_NOOP("EconRegion", "New Zealand"),
        QT_TRANSLATE_NOOP("EconRegion", "Canada"),        QT_TRANSLATE_NOOP("EconRegion", "France"),
        QT_TRANSLATE_NOOP("EconRegion", "Italy"),         QT_TRANSLATE_NOOP("EconRegion", "Spain"),
        QT_TRANSLATE_NOOP("EconRegion", "India"),         QT_TRANSLATE_NOOP("EconRegion", "Brazil"),
        QT_TRANSLATE_NOOP("EconRegion", "South Korea"),   QT_TRANSLATE_NOOP("EconRegion", "Hong Kong"),
    };
    for (const char* label : labels) {
        if (raw == QLatin1String(label))
            return QCoreApplication::translate("EconRegion", label);
    }
    return raw;
}

inline QString ipo_status(const QString& raw) {
    static const char* const labels[] = {
        QT_TRANSLATE_NOOP("CalendarStatus", "Expected"),  QT_TRANSLATE_NOOP("CalendarStatus", "Priced"),
        QT_TRANSLATE_NOOP("CalendarStatus", "Filed"),     QT_TRANSLATE_NOOP("CalendarStatus", "Amended"),
        QT_TRANSLATE_NOOP("CalendarStatus", "Withdrawn"),
    };
    for (const char* label : labels) {
        if (raw == QLatin1String(label))
            return QCoreApplication::translate("CalendarStatus", label);
    }
    return raw;
}

inline QString treasury_type(const QString& raw) {
    static const char* const labels[] = {
        QT_TRANSLATE_NOOP("TreasuryType", "Bill"),
        QT_TRANSLATE_NOOP("TreasuryType", "Note"),
        QT_TRANSLATE_NOOP("TreasuryType", "Bond"),
        QT_TRANSLATE_NOOP("TreasuryType", "Bills"),
        QT_TRANSLATE_NOOP("TreasuryType", "Notes"),
        QT_TRANSLATE_NOOP("TreasuryType", "Bonds"),
        QT_TRANSLATE_NOOP("TreasuryType", "Floating Rate Note"),
        QT_TRANSLATE_NOOP("TreasuryType", "Inflation-Protected Securities"),
    };
    for (const char* label : labels) {
        if (raw == QLatin1String(label))
            return QCoreApplication::translate("TreasuryType", label);
    }
    return raw;
}

} // namespace fincept::screens::econ_labels
