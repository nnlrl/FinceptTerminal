#pragma once

#include "trading/TradingTypes.h"

#include <QString>
#include <QVector>

#include <array>

namespace fincept::screens::crypto::chart_logic {

inline constexpr std::array<const char*, 6> kTimeframeLabels = {"1m", "5m", "15m", "1h", "4h", "1d"};

inline const char* timeframe_label(int index) {
    return (index >= 0 && index < static_cast<int>(kTimeframeLabels.size())) ? kTimeframeLabels[static_cast<size_t>(index)]
                                                                              : "";
}

inline bool chart_request_is_current(const QString& selected_symbol,
                                     const QString& selected_exchange,
                                     const QString& current_timeframe,
                                     const QString& request_symbol,
                                     const QString& request_exchange,
                                     const QString& request_timeframe) {
    return selected_symbol == request_symbol && selected_exchange == request_exchange &&
           current_timeframe == request_timeframe;
}

// A symbol/timeframe equality check alone is insufficient for A→B→A: the
// first A response has the same visible selection as the latest A request.
// The UI assigns a monotonically increasing generation to every new request,
// so only the response belonging to the current generation may update chart
// history.
inline bool chart_response_is_current(quint64 response_generation,
                                      quint64 current_generation,
                                      const QString& selected_symbol,
                                      const QString& selected_exchange,
                                      const QString& current_timeframe,
                                      const QString& request_symbol,
                                      const QString& request_exchange,
                                      const QString& request_timeframe) {
    return response_generation == current_generation &&
           chart_request_is_current(selected_symbol, selected_exchange, current_timeframe, request_symbol,
                                    request_exchange, request_timeframe);
}

// DataHub may already have queued a callback when a subscription is removed.
// Capturing the subscription generation lets every callback reject that late
// message even if its owner has not reached deleteLater() yet.
inline bool ws_message_is_current(quint64 message_generation, quint64 current_generation) {
    return message_generation == current_generation;
}

inline bool valid_candle(const trading::Candle& c) {
    return c.timestamp > 0 && c.open > 0.0 && c.high > 0.0 && c.low > 0.0 && c.close > 0.0 && c.low <= c.high &&
           c.open <= c.high && c.close <= c.high;
}

inline qint64 kline_timestamp_seconds(const trading::Candle& c) {
    return c.timestamp / 1000;
}

struct LiveUpdatePlan {
    QVector<trading::Candle> accepted;
    bool rebuild = false;
};

// Merge one coalesced live batch into the last history snapshot. Existing bars
// can only be replaced when they are the forming bar. Older bars are ignored so
// a delayed exchange packet cannot move the chart backwards in time.
inline LiveUpdatePlan merge_live_candles(QVector<trading::Candle>& current,
                                         const QVector<trading::Candle>& incoming,
                                         int hard_limit = 240,
                                         int retained = 120) {
    LiveUpdatePlan plan;
    plan.accepted.reserve(incoming.size());
    for (const auto& candle : incoming) {
        if (!valid_candle(candle))
            continue;
        if (current.isEmpty() || candle.timestamp > current.last().timestamp) {
            current.append(candle);
            plan.accepted.append(candle);
        } else if (candle.timestamp == current.last().timestamp) {
            current.last() = candle;
            plan.accepted.append(candle);
        }
    }

    if (hard_limit > 0 && retained > 0 && current.size() > hard_limit) {
        const int keep = qMin(retained, current.size());
        current.remove(0, current.size() - keep);
        plan.rebuild = true;
    }
    return plan;
}

} // namespace fincept::screens::crypto::chart_logic
