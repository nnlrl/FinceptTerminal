#pragma once

#include "services/equity_market_data/ChinaTradeArchiveScheduler.h"

#include <QNetworkAccessManager>

namespace fincept::services::equity {

/// One dated TongDaXin request/response exchange. The response includes its wire header.
using ChinaArchiveExchange = std::function<Result<QByteArray>(const QByteArray&)>;
Result<VerifiedChinaTradeSession> verify_china_trade_session(const QString& symbol, QDate date,
                                                            const QByteArray& daily_bar,
                                                            const ChinaArchiveExchange& exchange);

class ChinaTradeArchiveFeed : public QObject {
  public:
    using QObject::QObject;
    void request(const QString& symbol, QDate date, ChinaTradeArchiveScheduler::Completion completion);

  private:
    QNetworkAccessManager network_;
};

} // namespace fincept::services::equity
