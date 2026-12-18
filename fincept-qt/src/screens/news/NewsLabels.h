#pragma once

#include <QCoreApplication>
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

} // namespace fincept::screens::news_labels
