#pragma once

#include "services/equity_market_data/AlpacaIexFeed.h"

#include <QHash>
#include <QThread>

namespace fincept::core::instrument {
struct Instrument;
}

namespace fincept::services::equity {

enum class IexChannel { Trades, Book };

QString iex_symbol(const QString& ticker);
QString iex_symbol(const core::instrument::Instrument& instrument);
QString iex_topic(IexChannel channel, const QString& symbol);
QString iex_trade_label();
QString iex_book_label();

/// Connects the shared IEX socket to the DataHub subscriber lifecycle.
class AlpacaIexService : public QObject {
    Q_OBJECT
  public:
    static AlpacaIexService& instance();

    /// Register topic policies and demand listeners before screens subscribe.
    void ensure_registered_with_hub();
    void shutdown();
    void retry();
    /// Reserve the broker's key ID before connecting. `ready` runs after the
    /// worker has released a matching standalone socket, if one exists.
    void reserve_broker_stream(QObject* broker, const QString& key_id, std::function<void()> ready);
    void release_broker_stream(QObject* broker);
    void history(const QString& symbol, const QDateTime& start, const QDateTime& end, int limit,
                 const QString& page_token, QObject* owner, AlpacaIexFeed::HistoryReply reply);

  private:
    class Worker;
    AlpacaIexService();
    ~AlpacaIexService() override;
    void ensure_worker();
    void resubscribe(bool restart = false);
    void on_stream_error(const QString& error);
    void sync_broker_keys(std::function<void()> ready = {});

    struct BrokerReservation {
        QString key_id;
        QMetaObject::Connection on_destroyed;
    };

    QThread feed_thread_;
    Worker* worker_ = nullptr;
    QTimer credential_watch_timer_;
    QStringList active_topics_;
    QSet<QString> admitted_topics_;
    QHash<QObject*, BrokerReservation> broker_reservations_;
    quint64 credential_generation_ = 0;
    quint64 demand_generation_ = 0;
    bool registered_ = false;
    bool shutting_down_ = false;
};

} // namespace fincept::services::equity
