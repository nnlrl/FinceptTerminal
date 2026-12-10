#pragma once

#include "ui/formatting/NumberFormat.h"

#include <QDateTime>
#include <QTimeZone>
#include <QVector>

#include <cmath>

namespace fincept::ui::market {

// ── Price / size formatting ──────────────────────────────────────────────────
//
// A pair's price is in its QUOTE asset: BTC/USDT in USDT, ETH/BTC in BTC,
// BTC/EUR in EUR, a perpetual "BTC/USDT:USDT" in USDT. USDT is not USD: a
// stablecoin is its own currency. Every number goes through the app's one
// formatter (ui/formatting), so the user's number locale, grouping, symbol
// style and negative style apply. The formatter scales the decimals to the
// magnitude and the quote asset (a BTC- or ETH-quoted price keeps more digits),
// so a sub-cent pair never collapses to "0.00" — crypto spans ~11 orders of
// magnitude of unit price (BTC near 1e5, PEPE near 1e-8).


/// The quote asset of a pair: "BTC/USDT" -> "USDT", "BTC/USDT:USDT" -> "USDT",
/// "ETH/BTC" -> "BTC", "BTC-EUR" -> "EUR". Empty when the text names no quote.
inline QString pair_quote_ccy(const QString& pair) {
    QString s = pair.trimmed();
    const qsizetype colon = s.indexOf(QLatin1Char(':'));
    if (colon >= 0)
        s.truncate(colon); // a contract's ":SETTLE[-expiry…]" is not part of the quote
    qsizetype sep = s.lastIndexOf(QLatin1Char('/'));
    if (sep < 0)
        sep = s.lastIndexOf(QLatin1Char('-'));
    if (sep <= 0 || sep + 1 >= s.size())
        return {};
    return s.mid(sep + 1).toUpper();
}

/// The asset a contract settles (and reports P&L) in: "BTC/USDT:USDT" -> "USDT",
/// "BTC/USD:BTC" -> "BTC" (inverse), "BTC/USDT:USDT-250328" -> "USDT". A spot
/// pair has no settle suffix: its quote asset.
inline QString pair_settle_ccy(const QString& pair) {
    const qsizetype colon = pair.indexOf(QLatin1Char(':'));
    if (colon < 0)
        return pair_quote_ccy(pair);
    const QString settle = pair.mid(colon + 1).section(QLatin1Char('-'), 0, 0).trimmed().toUpper();
    return settle.isEmpty() ? pair_quote_ccy(pair) : settle;
}

/// How prices of `pair` are formatted: in its quote asset.
inline fincept::ui::formatting::InstrumentFmt pair_price_fmt(const QString& pair) {
    return fincept::ui::formatting::instrument_for_symbol(pair.section(QLatin1Char(':'), 0, 0), pair_quote_ccy(pair));
}

/// A price of `pair` without its unit, for a column / book / axis whose header
/// or row names the pair: "95,012.50", "0.03512", "0.00001234".
inline QString pair_price(double v, const QString& pair) {
    return fincept::ui::formatting::price(v, pair_price_fmt(pair));
}

/// A price of `pair` with its quote asset placed per the user's settings:
/// "$95,012.50" (BTC/USD), "95,012.50 USDT" / "USDT 95,012.50", "€87,410.00".
inline QString pair_price_with_unit(double v, const QString& pair) {
    return fincept::ui::formatting::price_with_symbol(v, pair_price_fmt(pair));
}

/// A price difference (spread) in the decimals the pair's price `ref_price` uses.
inline QString pair_price_diff(double diff, double ref_price, const QString& pair) {
    return fincept::ui::formatting::number(diff, fincept::ui::formatting::price_decimals(ref_price, pair_price_fmt(pair)));
}

/// Text for an editable price box: C locale ('.', no grouping) because the
/// ticket parses it back with toDouble(); decimals as the formatter shows them.
inline QString pair_price_edit_text(double v, const QString& pair) {
    return QString::number(v, 'f', fincept::ui::formatting::price_decimals(v, pair_price_fmt(pair)));
}

/// Order/position size in base units (a quantity, not money), trailing zeros
/// trimmed. Large sizes (meme-coin lots run to billions of units) don't need
/// many decimals; small ones do.
inline QString format_size(double v) {
    const double a = std::fabs(v);
    return fincept::ui::formatting::quantity(v, a >= 1e6 ? 2 : (a >= 1.0 ? 4 : 8));
}

// Order book level (UI-ready, with cumulative for depth bars)
struct OBLevel {
    double price = 0.0;
    double amount = 0.0;
    double cumulative = 0.0;
};

// Order book view mode
enum class ObViewMode { Book, Volume, Imbalance, Signals };

// Tick snapshot for order book analytics
struct TickSnapshot {
    int64_t timestamp = 0;
    double best_bid = 0.0;
    double best_ask = 0.0;
    double bid_qty[3] = {};
    double ask_qty[3] = {};
    double imbalance = 0.0;
    double rise_ratio_60 = 0.0;
};

// Trade entry for Time & Sales feed
struct TradeEntry {
    QString id;
    QString side; // "buy" | "sell"
    double price = 0.0;
    double amount = 0.0;
    int64_t timestamp = 0;
    QTime exchange_time{};

    QTime display_time(const QTimeZone& zone = QTimeZone::LocalTime) const {
        return exchange_time.isValid() ? exchange_time : QDateTime::fromMSecsSinceEpoch(timestamp, zone).time();
    }
};

inline constexpr int OB_MAX_DISPLAY_LEVELS = 12;
inline constexpr double OB_IMBALANCE_BUY_THRESHOLD = 0.30;
inline constexpr double OB_IMBALANCE_SELL_THRESHOLD = -0.30;
inline constexpr int OB_MAX_TICK_HISTORY = 3600;
inline constexpr int OB_TICK_CAPTURE_MS = 1000;
inline constexpr int MAX_TIME_SALES_TRADES = 200;

/// Amend a print already visible on a newest-first tape. An empty replacement
/// id removes it. Corrections keep the original execution time and position.
inline bool amend_trade(QVector<TradeEntry>& trades, const QString& original_id, const TradeEntry& replacement) {
    for (auto it = trades.begin(); it != trades.end(); ++it) {
        if (it->id != original_id)
            continue;
        if (replacement.id.isEmpty()) {
            trades.erase(it);
        } else {
            const auto timestamp = it->timestamp;
            *it = replacement;
            it->timestamp = timestamp;
        }
        return true;
    }
    return false;
}

} // namespace fincept::ui::market
