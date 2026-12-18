#pragma once
// Crypto Trading types — UI state, enums, constants
// Kept separate from trading engine types to avoid coupling.

#include "ui/market/MarketTypes.h"
#include "ui/theme/Theme.h"
#include "ui/theme/ThemeManager.h"

#include <QColor>
#include <QCoreApplication>
#include <QFontMetrics>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QTableWidget>
#include <QVector>

#include <algorithm>
#include <cmath>

namespace fincept::screens::crypto {

using ui::market::OBLevel;
using ui::market::OB_MAX_DISPLAY_LEVELS;
using ui::market::ObViewMode;
using ui::market::TickSnapshot;
using ui::market::TradeEntry;
using ui::market::format_size;
using ui::market::pair_price;
using ui::market::pair_price_diff;
using ui::market::pair_price_edit_text;
using ui::market::pair_price_fmt;
using ui::market::pair_price_with_unit;
using ui::market::pair_quote_ccy;
using ui::market::pair_settle_ccy;

// Display only. Never derive order parameters or mark-to-market direction from these labels.
inline QString order_label(const QString& raw) {
    const QString key = raw.toUpper().replace(QLatin1Char('_'), QLatin1Char('-'));
    if (key == QLatin1String("BUY"))
        return QCoreApplication::translate("CryptoTrading", "BUY");
    if (key == QLatin1String("SELL"))
        return QCoreApplication::translate("CryptoTrading", "SELL");
    if (key == QLatin1String("LONG"))
        return QCoreApplication::translate("CryptoTrading", "LONG");
    if (key == QLatin1String("SHORT"))
        return QCoreApplication::translate("CryptoTrading", "SHORT");
    if (key == QLatin1String("LIMIT"))
        return QCoreApplication::translate("CryptoTrading", "LIMIT");
    if (key == QLatin1String("MARKET"))
        return QCoreApplication::translate("CryptoTrading", "MARKET");
    if (key == QLatin1String("STOP"))
        return QCoreApplication::translate("CryptoTrading", "STOP");
    if (key == QLatin1String("STOP-LIMIT"))
        return QCoreApplication::translate("CryptoTrading", "STOP-LIMIT");
    if (key == QLatin1String("PENDING"))
        return QCoreApplication::translate("CryptoTrading", "PENDING");
    if (key == QLatin1String("PARTIAL") || key == QLatin1String("PARTIALLY-FILLED"))
        return QCoreApplication::translate("CryptoTrading", "PARTIAL");
    if (key == QLatin1String("FILLED"))
        return QCoreApplication::translate("CryptoTrading", "FILLED");
    if (key == QLatin1String("REJECTED"))
        return QCoreApplication::translate("CryptoTrading", "REJECTED");
    if (key == QLatin1String("CANCELLED"))
        return QCoreApplication::translate("CryptoTrading", "CANCELLED");
    if (key == QLatin1String("CANCELED"))
        return QCoreApplication::translate("CryptoTrading", "CANCELED");
    if (key == QLatin1String("EXPIRED"))
        return QCoreApplication::translate("CryptoTrading", "EXPIRED");
    if (key == QLatin1String("OPEN"))
        return QCoreApplication::translate("CryptoTrading", "OPEN");
    if (key == QLatin1String("CLOSED"))
        return QCoreApplication::translate("CryptoTrading", "CLOSED");
    if (key == QLatin1String("CROSS"))
        return QCoreApplication::translate("CryptoTrading", "CROSS");
    if (key == QLatin1String("ISOLATED"))
        return QCoreApplication::translate("CryptoTrading", "ISOLATED");
    return raw;
}

// Market info data (funding rate, OI, fees)
struct MarketInfoData {
    QString symbol; // the market these figures are for (prices / OI value in its quote asset)
    double funding_rate = 0.0;
    double mark_price = 0.0;
    double index_price = 0.0;
    double open_interest = 0.0;
    double open_interest_value = 0.0;
    double maker_fee = 0.0;
    double taker_fee = 0.0;
    int64_t next_funding_time = 0;
    bool has_data = false;
};

// ── The market the selected pair resolves to ─────────────────────────────────
//
// What the exchange daemon's ONE resolver (exchange_client.resolve_market, also
// used by the live stream and the order path) said about the selected pair on
// the selected exchange, plus what the ticket may send there. Filled from a
// fetch_markets {"symbol": X} reply; the ticket, the confirm dialog and the
// order all use `symbol` — never the pair as typed.
struct ResolvedMarket {
    QString exchange;
    QString requested;         // the pair the screen selected
    QString symbol;            // the market shown / traded (empty: none)
    QString match;             // "exact" | "substituted" | "missing"
    bool tradable = false;     // only an exact, active market can be traded
    QString reason;            // why it is substituted / missing / not tradable
    QStringList alternatives;  // nearest markets the user can choose instead
    QString kind;              // spot | swap | future | option
    QString base, quote, settle;
    bool linear = false;
    bool inverse = false;
    double contract_size = 0.0;
    double min_base = 0.0;     // exchange minimum in base coins (0 = none / unknown)
    double min_cost = 0.0;
    bool stale = false;        // market list older than a day, exchange unreachable
    bool loaded = false;       // a reply arrived
    // What the ticket may send (LIVE). A false flag comes with its reason.
    bool orders = false;
    QString orders_reason;
    bool stop = false;
    QString stop_reason;
    bool stop_limit = false;
    QString stop_limit_reason;
    bool sl_tp = false;
    QStringList sl_tp_types;
    QString sl_tp_reason;
    bool reduce_only = false;
    bool leverage = false;
    bool margin_mode = false;
    bool margin_per_order = false;
    QString margin_scope;      // "account" (e.g. Bybit) | "market"

    bool valid() const { return !symbol.isEmpty(); }
    bool is_contract() const { return kind == QLatin1String("swap") || kind == QLatin1String("future"); }

    /// "BTC/USDT:USDT — perpetual swap, linear, settles USDT, 1 contract = 0.01 BTC"
    QString describe() const {
        if (symbol.isEmpty())
            return QCoreApplication::translate("CryptoTrading", "no market");
        QString kind_txt = kind;
        if (kind == QLatin1String("spot"))
            kind_txt = QCoreApplication::translate("CryptoTrading", "spot");
        else if (kind == QLatin1String("swap"))
            kind_txt = QCoreApplication::translate("CryptoTrading", "perpetual swap");
        else if (kind == QLatin1String("future"))
            kind_txt = QCoreApplication::translate("CryptoTrading", "dated future");
        else if (kind == QLatin1String("option"))
            kind_txt = QCoreApplication::translate("CryptoTrading", "option");
        QStringList parts{kind_txt};
        if (is_contract()) {
            parts << (inverse ? QCoreApplication::translate("CryptoTrading", "inverse (coin-margined)")
                              : QCoreApplication::translate("CryptoTrading", "linear"));
            if (!settle.isEmpty())
                parts << QCoreApplication::translate("CryptoTrading", "settles %1").arg(settle);
            if (contract_size > 0.0)
                parts << QCoreApplication::translate("CryptoTrading", "1 contract = %1 %2")
                             .arg(QString::number(contract_size, 'g', 12), inverse ? quote : base);
        }
        return symbol + QStringLiteral(" — ") + parts.join(QStringLiteral(", "));
    }
};

/// Parse a fetch_markets {"symbol": X} reply (see exchange_daemon._handle_fetch_markets).
inline ResolvedMarket parse_resolved_market(const QJsonObject& reply, const QString& exchange,
                                            const QString& requested) {
    ResolvedMarket r;
    r.exchange = exchange;
    r.requested = requested;
    if (reply.contains(QStringLiteral("error")))
        return r; // not loaded: the call failed
    r.loaded = true;
    const QJsonObject res = reply.value(QStringLiteral("resolution")).toObject();
    r.match = res.value(QStringLiteral("match")).toString(QStringLiteral("missing"));
    r.reason = res.value(QStringLiteral("reason")).toString();
    for (const auto& v : res.value(QStringLiteral("alternatives")).toArray())
        r.alternatives << v.toString();
    const QJsonArray rows = reply.value(QStringLiteral("markets")).toArray();
    if (rows.isEmpty())
        return r;
    const QJsonObject row = rows.first().toObject();
    const QJsonObject m = row.value(QStringLiteral("market")).toObject();
    const QJsonObject caps = row.value(QStringLiteral("capabilities")).toObject();
    r.symbol = row.value(QStringLiteral("symbol")).toString();
    r.tradable = row.value(QStringLiteral("tradable")).toBool(false);
    r.kind = m.value(QStringLiteral("kind")).toString();
    r.base = m.value(QStringLiteral("base")).toString();
    r.quote = m.value(QStringLiteral("quote")).toString();
    r.settle = m.value(QStringLiteral("settle")).toString();
    r.linear = m.value(QStringLiteral("linear")).toBool(false);
    r.inverse = m.value(QStringLiteral("inverse")).toBool(false);
    r.contract_size = m.value(QStringLiteral("contract_size")).toDouble();
    r.min_base = row.value(QStringLiteral("minBaseAmount")).toDouble();
    r.min_cost = row.value(QStringLiteral("minCost")).toDouble();
    r.stale = row.value(QStringLiteral("markets_stale")).toBool(false);
    r.orders = caps.value(QStringLiteral("orders")).toBool(false);
    r.orders_reason = caps.value(QStringLiteral("orders_reason")).toString();
    r.stop = caps.value(QStringLiteral("stop")).toBool(false);
    r.stop_reason = caps.value(QStringLiteral("stop_reason")).toString();
    r.stop_limit = caps.value(QStringLiteral("stop_limit")).toBool(false);
    r.stop_limit_reason = caps.value(QStringLiteral("stop_limit_reason")).toString();
    r.sl_tp = caps.value(QStringLiteral("sl_tp")).toBool(false);
    for (const auto& v : caps.value(QStringLiteral("sl_tp_types")).toArray())
        r.sl_tp_types << v.toString();
    r.sl_tp_reason = caps.value(QStringLiteral("sl_tp_reason")).toString();
    r.reduce_only = caps.value(QStringLiteral("reduce_only")).toBool(false);
    r.leverage = caps.value(QStringLiteral("leverage")).toBool(false);
    r.margin_mode = caps.value(QStringLiteral("margin_mode")).toBool(false);
    r.margin_per_order = caps.value(QStringLiteral("margin_mode_per_order")).toBool(false);
    r.margin_scope = caps.value(QStringLiteral("margin_mode_scope")).toString();
    return r;
}

/// Outcome of an account-changing daemon reply (order, cancel, leverage, margin
/// mode): "accepted"; "rejected" — surely nothing was done (refused before it
/// was sent, or a definitive exchange rejection); "unknown" — it may have
/// happened: never re-send, look it up. The daemon labels its replies
/// ("outcome"); a reply it did not label (time-out in the app, encode error,
/// anything unexpected) is unknown unless its code proves nothing was sent.
inline QString account_change_outcome(const QJsonObject& r) {
    const QString outcome = r.value(QStringLiteral("outcome")).toString();
    if (!r.contains(QStringLiteral("error")))
        return outcome == QLatin1String("accepted") ? outcome : QStringLiteral("unknown");
    if (outcome == QLatin1String("rejected") || outcome == QLatin1String("unknown"))
        return outcome;
    static const QStringList kNotSent = {QStringLiteral("DAEMON_NOT_READY"), QStringLiteral("EXPIRED"),
                                         QStringLiteral("INVALID_ARGS"),     QStringLiteral("ORDER_REFUSED"),
                                         QStringLiteral("INVALID_METHOD"),   QStringLiteral("PARSE_ERROR")};
    return kNotSent.contains(r.value(QStringLiteral("code")).toString()) ? QStringLiteral("rejected")
                                                                         : QStringLiteral("unknown");
}

// Bottom panel tab
enum class BottomTab { Positions, Orders, Trades, MarketInfo, Stats, TimeSales, DepthChart };

// Trading mode
enum class TradingMode { Paper, Live };

// ── Constants ────────────────────────────────────────────────────────────────
inline constexpr int OHLCV_FETCH_COUNT = 200;
inline constexpr double DEFAULT_PAPER_BALANCE = 100000.0;
inline constexpr float TICKER_POLL_INTERVAL = 3.0f;
inline constexpr float ORDERBOOK_POLL_INTERVAL = 3.0f;
inline constexpr float WATCHLIST_POLL_INTERVAL = 15.0f;
inline constexpr float PORTFOLIO_REFRESH_INTERVAL = 1.5f;
inline constexpr float MARKET_INFO_INTERVAL = 30.0f;
inline constexpr int MAX_CANDLE_BUFFER = 500;
inline constexpr int MAX_TRADES = 200;

inline constexpr int TRADES_POLL_INTERVAL_MS = 5000;
inline constexpr int CLOCK_UPDATE_MS = 1000;

// Design System Colors — live from ThemeManager
inline QColor COLOR_BUY() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().positive);
}
inline QColor COLOR_SELL() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().negative);
}
inline QColor COLOR_DIM() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().text_secondary);
}
inline QColor COLOR_ACCENT() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().accent);
}

inline QColor BG_BASE() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().bg_base);
}
inline QColor BG_SURFACE() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().bg_surface);
}
inline QColor BG_RAISED() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().bg_raised);
}
inline QColor BG_HOVER() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().bg_hover);
}

inline QColor BORDER_DIM() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().border_dim);
}
inline QColor BORDER_MED() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().border_med);
}
inline QColor BORDER_BRIGHT() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().border_bright);
}

inline QColor TEXT_PRIMARY() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().text_primary);
}
inline QColor TEXT_SECONDARY() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().text_secondary);
}
inline QColor TEXT_TERTIARY() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().text_tertiary);
}
inline QColor TEXT_DIM() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().text_dim);
}

inline QColor COLOR_WARNING() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().warning);
}
inline QColor COLOR_INFO() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().info);
}
inline QColor COLOR_CYAN() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().cyan);
}

inline QColor ROW_ALT() {
    return QColor(fincept::ui::ThemeManager::instance().tokens().row_alt);
}

// ── Appearance helpers for the tables ────────────────────────────────────────

/// Row height for a table whose text is `font_offset` px from the user's base
/// font size: `min_px` at the default size, growing with larger fonts.
inline int table_row_height(int font_offset, int min_px) {
    return std::max(min_px, QFontMetrics(fincept::ui::fonts::font(font_offset)).height() + 8);
}

/// QTableWidgetItem brushes keep the colour they were given — the central
/// re-style pass only reaches stylesheets. Call on ThemeManager::theme_changed:
/// every item foreground / background that is a colour token of either preset
/// (at any alpha) becomes the same token of the active preset; any other
/// colour is left as it is.
inline void retheme_items(QTableWidget* table) {
    if (!table)
        return;
    using Field = const char* fincept::ui::ThemeTokens::*;
    using fincept::ui::ThemeTokens;
    static constexpr Field kFields[] = {
        &ThemeTokens::bg_base,        &ThemeTokens::bg_surface,    &ThemeTokens::bg_raised,
        &ThemeTokens::bg_hover,       &ThemeTokens::border_dim,    &ThemeTokens::border_med,
        &ThemeTokens::border_bright,  &ThemeTokens::text_primary,  &ThemeTokens::text_secondary,
        &ThemeTokens::text_tertiary,  &ThemeTokens::text_dim,      &ThemeTokens::accent,
        &ThemeTokens::accent_dim,     &ThemeTokens::text_on_accent, &ThemeTokens::icon_dim,
        &ThemeTokens::icon_hover,     &ThemeTokens::positive,      &ThemeTokens::positive_dim,
        &ThemeTokens::negative,       &ThemeTokens::negative_dim,  &ThemeTokens::warning,
        &ThemeTokens::info,           &ThemeTokens::cyan,          &ThemeTokens::accent_bg,
        &ThemeTokens::positive_bg,    &ThemeTokens::negative_bg,   &ThemeTokens::row_alt,
    };
    const ThemeTokens& active = fincept::ui::ThemeManager::instance().tokens();
    QHash<QRgb, QColor> map;
    for (const ThemeTokens* preset : {&fincept::ui::THEME_OBSIDIAN, &fincept::ui::THEME_DAYLIGHT}) {
        for (Field f : kFields) {
            const QRgb key = QColor(preset->*f).rgb() & 0x00ffffffu;
            if (!map.contains(key))
                map.insert(key, QColor(active.*f));
        }
    }
    const auto remap = [&map](const QBrush& brush, QColor& out) {
        if (brush.style() == Qt::NoBrush)
            return false;
        const auto it = map.constFind(brush.color().rgb() & 0x00ffffffu);
        if (it == map.constEnd())
            return false;
        out = *it;
        out.setAlpha(brush.color().alpha());
        return out != brush.color();
    };
    const bool sorting = table->isSortingEnabled(); // rows must not move while items change
    if (sorting)
        table->setSortingEnabled(false);
    for (int r = 0; r < table->rowCount(); ++r) {
        for (int c = 0; c < table->columnCount(); ++c) {
            QTableWidgetItem* item = table->item(r, c);
            if (!item)
                continue;
            QColor color;
            if (remap(item->foreground(), color))
                item->setForeground(color);
            if (remap(item->background(), color))
                item->setBackground(color);
        }
    }
    if (sorting)
        table->setSortingEnabled(true);
}

} // namespace fincept::screens::crypto
