#pragma once

#include <QCoreApplication>
#include <QHash>
#include <QString>

namespace fincept::screens::news_labels {

// Only translate the known display vocabulary. Topic names, saved filters
// and custom feed values remain the original keys.
inline QString category(const QString& key) {
    if (key == QLatin1String("MARKETS"))
        return QCoreApplication::translate("NewsLabels", "MARKETS");
    if (key == QLatin1String("EARNINGS"))
        return QCoreApplication::translate("NewsLabels", "EARNINGS");
    if (key == QLatin1String("ECONOMIC"))
        return QCoreApplication::translate("NewsLabels", "ECONOMIC");
    if (key == QLatin1String("REGULATORY"))
        return QCoreApplication::translate("NewsLabels", "REGULATORY");
    if (key == QLatin1String("TECH"))
        return QCoreApplication::translate("NewsLabels", "TECH");
    if (key == QLatin1String("ENERGY"))
        return QCoreApplication::translate("NewsLabels", "ENERGY");
    if (key == QLatin1String("CRYPTO"))
        return QCoreApplication::translate("NewsLabels", "CRYPTO");
    if (key == QLatin1String("GEOPOLITICS"))
        return QCoreApplication::translate("NewsLabels", "GEOPOLITICS");
    if (key == QLatin1String("DEFENSE"))
        return QCoreApplication::translate("NewsLabels", "DEFENSE");
    return key;
}

inline QString region(const QString& key) {
    if (key == QLatin1String("GLOBAL"))
        return QCoreApplication::translate("NewsLabels", "GLOBAL");
    if (key == QLatin1String("US"))
        return QCoreApplication::translate("NewsLabels", "US");
    if (key == QLatin1String("UK"))
        return QCoreApplication::translate("NewsLabels", "UK");
    if (key == QLatin1String("EU"))
        return QCoreApplication::translate("NewsLabels", "EU");
    if (key == QLatin1String("EUROPE"))
        return QCoreApplication::translate("NewsLabels", "EUROPE");
    if (key == QLatin1String("ASIA"))
        return QCoreApplication::translate("NewsLabels", "ASIA");
    if (key == QLatin1String("ASIA-PAC"))
        return QCoreApplication::translate("NewsLabels", "ASIA-PAC");
    if (key == QLatin1String("CHINA"))
        return QCoreApplication::translate("NewsLabels", "CHINA");
    if (key == QLatin1String("JAPAN"))
        return QCoreApplication::translate("NewsLabels", "JAPAN");
    if (key == QLatin1String("KOREA"))
        return QCoreApplication::translate("NewsLabels", "KOREA");
    if (key == QLatin1String("INDIA"))
        return QCoreApplication::translate("NewsLabels", "INDIA");
    if (key == QLatin1String("SEA"))
        return QCoreApplication::translate("NewsLabels", "SEA");
    if (key == QLatin1String("ANZ"))
        return QCoreApplication::translate("NewsLabels", "ANZ");
    if (key == QLatin1String("LATAM"))
        return QCoreApplication::translate("NewsLabels", "LATAM");
    if (key == QLatin1String("MENA"))
        return QCoreApplication::translate("NewsLabels", "MENA");
    if (key == QLatin1String("AFRICA"))
        return QCoreApplication::translate("NewsLabels", "AFRICA");
    if (key == QLatin1String("CIS"))
        return QCoreApplication::translate("NewsLabels", "CIS");
    if (key == QLatin1String("ME"))
        return QCoreApplication::translate("NewsLabels", "ME");
    return key;
}

/// Category pill code (NewsCommandBar) -> article category. The INTEL drawer
/// emits full category names, so the filter accepts either form.
inline const QHash<QString, QString>& news_category_codes() {
    static const QHash<QString, QString> codes = {
        {"MKT", "MARKETS"}, {"EARN", "EARNINGS"}, {"ECO", "ECONOMIC"},    {"REG", "REGULATORY"}, {"TECH", "TECH"},
        {"NRG", "ENERGY"},  {"CRPT", "CRYPTO"},   {"GEO", "GEOPOLITICS"}, {"DEF", "DEFENSE"},
    };
    return codes;
}

inline QString pill(const QString& code) {
    if (code == QLatin1String("ALL"))
        return QCoreApplication::translate("NewsLabels", "ALL");
    const QString full = news_category_codes().value(code, code);
    const QString label = category(full);
    return label == full ? code : label;
}

inline QString time_range(const QString& code) {
    if (code.endsWith(QLatin1Char('H')))
        return QCoreApplication::translate("NewsLabels", "%1H").arg(code.chopped(1));
    if (code.endsWith(QLatin1Char('D')))
        return QCoreApplication::translate("NewsLabels", "%1D").arg(code.chopped(1));
    return code;
}

inline QString coverage(const QString& key) {
    if (key == QLatin1String("FULL"))
        return QCoreApplication::translate("NewsLabels", "FULL");
    if (key == QLatin1String("FINANCE"))
        return QCoreApplication::translate("NewsLabels", "FINANCE");
    if (key == QLatin1String("CRYPTO"))
        return QCoreApplication::translate("NewsLabels", "CRYPTO");
    if (key == QLatin1String("MACRO"))
        return QCoreApplication::translate("NewsLabels", "MACRO");
    return key;
}

inline QString priority(const QString& key) {
    if (key == QLatin1String("FLASH"))
        return QCoreApplication::translate("NewsLabels", "FLASH");
    if (key == QLatin1String("URGENT"))
        return QCoreApplication::translate("NewsLabels", "URGENT");
    if (key == QLatin1String("BREAKING"))
        return QCoreApplication::translate("NewsLabels", "BREAKING");
    if (key == QLatin1String("ROUTINE"))
        return QCoreApplication::translate("NewsLabels", "ROUTINE");
    return key;
}

inline QString sentiment(const QString& key) {
    if (key == QLatin1String("BULLISH"))
        return QCoreApplication::translate("NewsLabels", "BULLISH");
    if (key == QLatin1String("BEARISH"))
        return QCoreApplication::translate("NewsLabels", "BEARISH");
    if (key == QLatin1String("NEUTRAL"))
        return QCoreApplication::translate("NewsLabels", "NEUTRAL");
    return key;
}

inline QString level(const QString& key) {
    if (key == QLatin1String("CRITICAL"))
        return QCoreApplication::translate("NewsLabels", "CRITICAL");
    if (key == QLatin1String("HIGH"))
        return QCoreApplication::translate("NewsLabels", "HIGH");
    if (key == QLatin1String("MEDIUM"))
        return QCoreApplication::translate("NewsLabels", "MEDIUM");
    if (key == QLatin1String("MODERATE"))
        return QCoreApplication::translate("NewsLabels", "MODERATE");
    if (key == QLatin1String("LOW"))
        return QCoreApplication::translate("NewsLabels", "LOW");
    if (key == QLatin1String("INFO"))
        return QCoreApplication::translate("NewsLabels", "INFO");
    if (key == QLatin1String("WARNING"))
        return QCoreApplication::translate("NewsLabels", "WARNING");
    if (key == QLatin1String("NONE"))
        return QCoreApplication::translate("NewsLabels", "NONE");
    return key;
}

inline QString event(const QString& key) {
    if (key == QLatin1String("RATES"))
        return QCoreApplication::translate("NewsLabels", "RATES");
    if (key == QLatin1String("EARNINGS"))
        return QCoreApplication::translate("NewsLabels", "EARNINGS");
    if (key == QLatin1String("M&A"))
        return QCoreApplication::translate("NewsLabels", "M&A");
    if (key == QLatin1String("RATING"))
        return QCoreApplication::translate("NewsLabels", "RATING");
    if (key == QLatin1String("MACRO"))
        return QCoreApplication::translate("NewsLabels", "MACRO");
    if (key == QLatin1String("POLICY"))
        return QCoreApplication::translate("NewsLabels", "POLICY");
    if (key == QLatin1String("CORPORATE"))
        return QCoreApplication::translate("NewsLabels", "CORPORATE");
    if (key == QLatin1String("LEGAL"))
        return QCoreApplication::translate("NewsLabels", "LEGAL");
    return key;
}

inline QString threat(const QString& key) {
    if (key == QLatin1String("conflict"))
        return QCoreApplication::translate("NewsLabels", "conflict");
    if (key == QLatin1String("market"))
        return QCoreApplication::translate("NewsLabels", "market");
    if (key == QLatin1String("cyber"))
        return QCoreApplication::translate("NewsLabels", "cyber");
    if (key == QLatin1String("regulatory"))
        return QCoreApplication::translate("NewsLabels", "regulatory");
    if (key == QLatin1String("natural"))
        return QCoreApplication::translate("NewsLabels", "natural");
    if (key == QLatin1String("general"))
        return QCoreApplication::translate("NewsLabels", "general");
    return key;
}

// Feed health is persisted in the original language. Translate only the
// diagnostics owned by our fetcher; retain third-party errors verbatim.
inline QString feed_error(const QString& key) {
    if (key == QLatin1String("timed out"))
        return QCoreApplication::translate("NewsLabels", "timed out");
    if (key == QLatin1String("no items"))
        return QCoreApplication::translate("NewsLabels", "no items");
    if (key == QLatin1String("returned a web page, not a feed"))
        return QCoreApplication::translate("NewsLabels", "returned a web page, not a feed");
    return key;
}

} // namespace fincept::screens::news_labels
