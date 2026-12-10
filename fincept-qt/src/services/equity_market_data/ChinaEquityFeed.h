#pragma once

#include "core/result/Result.h"
#include "trading/TradingTypes.h"

#include <QDateTime>
#include <QNetworkAccessManager>
#include <QTime>

#include <functional>

namespace fincept::core::instrument {
struct Instrument;
}

namespace fincept::services::equity {

enum class ChinaEquityChannel { Trades, Book };

/// Canonical Shanghai/Shenzhen A-share symbol (e.g. 600519.SS or 000001.SZ).
QString china_equity_symbol(const QString& input);
QString china_equity_symbol(const core::instrument::Instrument& instrument);
QString china_equity_topic(ChinaEquityChannel channel, const QString& symbol);
QString china_equity_label(ChinaEquityChannel channel);

struct CnTradeSnapshot {
    QVector<trading::TradeData> trades;
    QVector<QTime> exchange_times;
};

struct CnFullSession {
    QDate session_date;
    QVector<trading::TradeData> trades;
};

struct CnBookSnapshot {
    trading::OrderBookData book;
    QDateTime exchange_timestamp;
};

Result<CnTradeSnapshot> parse_eastmoney_trades(const QByteArray& response, const QString& symbol);
Result<CnBookSnapshot> parse_tencent_book(const QByteArray& response, const QString& symbol);

/// The public session decision used by both live polling channels and their displays.
bool china_equity_session_open(const QString& symbol, const QDateTime& now);
QString china_equity_session_status(const QString& symbol, const QDateTime& now);

/// Eastmoney rows carry exchange clock times only. This live projection
/// rejects a stale window before adding an inferred date for display.
Result<QVector<trading::TradeData>> china_live_trades(CnTradeSnapshot snapshot, const QDateTime& now);
Result<trading::OrderBookData> china_live_book(CnBookSnapshot snapshot, const QDateTime& now);

class ChinaEquityFeed : public QObject {
  public:
    using TradesReply = std::function<void(Result<CnTradeSnapshot>)>;
    using FullSessionReply = std::function<void(Result<CnFullSession>)>;
    using BookReply = std::function<void(Result<CnBookSnapshot>)>;

    explicit ChinaEquityFeed(QObject* parent = nullptr);
    QNetworkReply* request_recent_trades(const QString& symbol, TradesReply callback);
    /// Request a full, source-dated session. Reports an error asynchronously
    /// when the provider cannot establish both the date and coverage.
    QNetworkReply* request_full_session(const QString& symbol, QDate expected_date, FullSessionReply callback);
    QNetworkReply* request_order_book(const QString& symbol, BookReply callback);

  private:
    using BytesReply = std::function<void(Result<QByteArray>)>;
    QNetworkReply* request(const QUrl& url, const QByteArray& referer, BytesReply callback);

    QNetworkAccessManager network_;
};

} // namespace fincept::services::equity
