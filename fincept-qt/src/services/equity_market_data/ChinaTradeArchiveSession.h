#pragma once

#include "core/result/Result.h"
#include "trading/TradingTypes.h"

#include <QDate>
#include <QVector>

#include <functional>

namespace fincept::services::equity {

/// The feed adapter may return this only after verifying date and full coverage.
struct VerifiedChinaTradeSession {
    QDate date;
    QVector<trading::TradeData> trades;
};

using ChinaArchiveCompletion = std::function<void(Result<VerifiedChinaTradeSession>)>;

} // namespace fincept::services::equity
