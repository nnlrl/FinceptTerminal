#pragma once

#include <QCoreApplication>

namespace fincept::ui::market_labels {

// Display-only lookups for the built-in screener_data.py fields catalogue. Keep the
// original Yahoo names for queries, CSV exports, sorting and unknown classifications.
inline QString classification(const QString& value) {
    return value.isEmpty() ? value : QCoreApplication::translate("MarketClassification", value.toUtf8().constData());
}

inline QString catalog(const QString& value) {
    return value.isEmpty() ? value : QCoreApplication::translate("ScreenerCatalog", value.toUtf8().constData());
}

// Only present errors composed by MarketDataService here. Retry classification
// and logs still consume the original reason, including unknown provider text.
inline QString quote_error(const QString& raw, const QString& symbol = {}) {
    if (raw == "Yahoo Finance is rate limiting requests (too many requests) - retrying automatically in a minute")
        return QCoreApplication::translate("MarketDataService",
                                           "Yahoo Finance is rate limiting requests (too many requests) - "
                                           "retrying automatically in a minute");
    if (raw == "Market data refresh failed")
        return QCoreApplication::translate("MarketDataService", "Market data refresh failed");
    if (raw == "Quote fetch failed")
        return QCoreApplication::translate("MarketDataService", "Quote fetch failed");
    if (!symbol.isEmpty()) {
        if (raw ==
            symbol + ": symbol not found on Yahoo Finance (it may be delisted, or need an exchange suffix such as .NS)")
            return QCoreApplication::translate("MarketDataService",
                                               "%1: symbol not found on Yahoo Finance (it may be delisted, or need an "
                                               "exchange suffix such as .NS)")
                .arg(symbol);
        if (raw == "Could not reach Yahoo Finance for " + symbol + " (network error)")
            return QCoreApplication::translate("MarketDataService",
                                               "Could not reach Yahoo Finance for %1 (network error)")
                .arg(symbol);
        if (raw == "No quote returned for " + symbol + " by Yahoo Finance")
            return QCoreApplication::translate("MarketDataService", "No quote returned for %1 by Yahoo Finance")
                .arg(symbol);
    }
    return raw;
}

} // namespace fincept::ui::market_labels
