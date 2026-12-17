#pragma once

#include "core/result/Result.h"
#include "trading/TradingTypes.h"

#include <QDate>
#include <QSet>
#include <QVector>

#include <optional>

namespace fincept::storage {

/// Local snapshots of verified Shanghai and Shenzhen A-share split trades in exchange time.
class ChinaTradeArchive {
  public:
    using Trades = QVector<trading::TradeData>;

    static Result<void> save(const QString& symbol, QDate date, const Trades& trades);
    /// An empty snapshot is a verified zero-trade session. No snapshot is a gap.
    static Result<std::optional<Trades>> load(const QString& symbol, QDate date);
    static Result<QSet<QDate>> dates(const QString& symbol, QDate first, QDate last);
    static Result<bool> contains(const QString& symbol, QDate date);
    static Result<void> prune_before(QDate first_retained_date);
};

} // namespace fincept::storage
