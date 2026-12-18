#pragma once
// Only fixed section names, states and provider enums. Never pass an entity name or a ticker.
#include <QCoreApplication>
#include <QSet>
#include <QStringList>

namespace fincept::relmap {

inline QString map_label(const QString& text) {
    static const QSet<QString> labels = {
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "profile"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "holders"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "insiders"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "management"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "analysts"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "calendar"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "peers"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "correlation"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "fund"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "subsidiaries"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "supply_chain"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "institutional holders"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "fund holders"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "insider transactions"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "analyst targets"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "recommendations"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "upgrades"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "ok"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "empty"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "timeout"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "skipped"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "error"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "unavailable"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "not_applicable"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "loading"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "unknown"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "issuer"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "buy"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "sell"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "other"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "option"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "gift"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Stock Gift"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "grant"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "hold"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "strong_buy"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "strong_sell"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "strongBuy"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "strongSell"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "UNDERVALUED"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "OVERVALUED"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "POTENTIALLY UNDERVALUED"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "POTENTIALLY OVERVALUED"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "FAIRLY VALUED"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "INSUFFICIENT DATA"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "N/A — no comparable peer set"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "cryptocurrency"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "currency"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "index"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "future"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Technology"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Energy"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Real Estate"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Utilities"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Healthcare"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Financial Services"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Communication Services"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Industrials"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Basic Materials"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Consumer Cyclical"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Consumer Defensive"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Yahoo lists no officers for this company"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Yahoo lists no holders for this company"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Yahoo lists no insiders for this company"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "No analyst coverage on Yahoo Finance"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Yahoo lists no upcoming earnings or dividend dates"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Yahoo found no comparable companies"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Nothing to compare this instrument with"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Yahoo returned no price history to compare"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Yahoo lists no holdings for this fund"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Customers and suppliers are not available from free sources"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "Yahoo Finance has no earnings or dividend calendar for funds"),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "The relationship data could not be read (invalid reply)."),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "The relationship data could not be loaded."),
        QT_TRANSLATE_NOOP("RelationshipMapLabels", "No symbol to analyse."),
    };
    return labels.contains(text) ? QCoreApplication::translate("RelationshipMapLabels", text.toUtf8().constData()) : text;
}

inline QString section_list(QStringList ids) {
    for (QString& id : ids)
        id = map_label(id);
    return ids.join(QStringLiteral(", "));
}

} // namespace fincept::relmap
