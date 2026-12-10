#pragma once

#include "core/result/Result.h"
#include "trading/TradingTypes.h"

#include <QDateTime>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QUrl>

#include <functional>

#ifdef HAS_QT_WEBSOCKETS
#include <QWebSocket>
#endif

namespace fincept::services::equity {

inline constexpr char kAlpacaDataKey[] = "APCA_API_KEY_ID";
inline constexpr char kAlpacaDataSecret[] = "APCA_API_SECRET_KEY";

struct IexCredentials {
    QString key;
    QString secret;
};

/// Read-only IEX market-data transport. Its endpoint and credentials do not use
/// the active brokerage account, and the class cannot submit orders.
class AlpacaIexFeed : public QObject {
    Q_OBJECT
  public:
    using CredentialReader = std::function<Result<IexCredentials>()>;
    using HistoryReply = std::function<void(QVector<trading::TradeData>, QString next_page, QString error)>;

    explicit AlpacaIexFeed(CredentialReader credentials,
                           QUrl stream = QUrl("wss://stream.data.alpaca.markets/v2/iex"),
                           QUrl data = QUrl("https://data.alpaca.markets"), QObject* parent = nullptr);

    ~AlpacaIexFeed() override;

    void set_symbols(QSet<QString> trades, QSet<QString> quotes, bool restart = false);
    void retry();
    void set_broker_key_ids(QSet<QString> key_ids);
    void history(const QString& symbol, const QDateTime& start, const QDateTime& end,
                 int limit, const QString& page_token, QObject* context, HistoryReply reply);

  signals:
    void stream_error(const QString& error);
    void trades_received(const QString& symbol, const QVector<trading::TradeData>& trades);
    void quote_received(const QString& symbol, const trading::OrderBookData& quote);

  private:
    void start();
    void sync_subscriptions();
    void handle_message(const QString& message);
    void retry_later();
    bool watching() const { return !trades_.isEmpty() || !quotes_.isEmpty(); }

    CredentialReader credentials_;
    QUrl stream_url_;
    QUrl data_url_;
    QNetworkAccessManager http_;
#ifdef HAS_QT_WEBSOCKETS
    QWebSocket socket_;
#endif
    QTimer reconnect_;
    QTimer handshake_;
    QSet<QString> trades_;
    QSet<QString> quotes_;
    QSet<QString> sent_trades_;
    QSet<QString> sent_quotes_;
    QSet<QString> broker_key_ids_;
    QString stream_key_id_;
    IexCredentials active_credentials_;
    bool broker_paused_ = false;
    bool authenticated_ = false;
    bool rejected_ = false;
    int retry_ms_ = 1'000;
};

} // namespace fincept::services::equity
