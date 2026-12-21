#pragma once

#include "trading/TradingTypes.h"

#include <algorithm>

namespace fincept::trading::alpaca_history {

// The chart asks for a bounded page. Descending order makes that page contain
// the newest bars when the requested date window has more rows than the limit.
inline constexpr char kHistorySort[] = "desc";

// Alpaca returns bars in the requested order. Restore chronological order before
// handing them to chart consumers, which append live bars to the end.
inline void normalize_chronological(QVector<BrokerCandle>& candles) {
    std::sort(candles.begin(), candles.end(), [](const BrokerCandle& lhs, const BrokerCandle& rhs) {
        return lhs.timestamp < rhs.timestamp;
    });
}

} // namespace fincept::trading::alpaca_history
