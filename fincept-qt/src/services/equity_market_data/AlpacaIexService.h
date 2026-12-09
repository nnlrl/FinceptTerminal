#pragma once

#include "services/equity_market_data/AlpacaIexFeed.h"

namespace fincept::services::equity {

QString iex_symbol(const QString& ticker);
QString iex_topic(bool trades, const QString& symbol);
QString iex_trade_label();
QString iex_book_label();

/// Connects the shared IEX socket to the DataHub subscriber lifecycle.
class AlpacaIexService : public QObject {
    Q_OBJECT
  public:
    static AlpacaIexService& instance();

    void retry();
    void history(const QString& symbol, const QDateTime& start, const QDateTime& end, int limit,
                 const QString& page_token, QObject* owner, AlpacaIexFeed::HistoryReply reply);

  private:
    AlpacaIexService();
    void resubscribe();
    void on_stream_error(const QString& error);
    bool is_iex_topic(const QString& topic) const;

    AlpacaIexFeed feed_;
    QTimer selection_timer_;
    QStringList active_topics_;
    QSet<QString> admitted_topics_;
    quint64 credential_generation_ = 0;
};

} // namespace fincept::services::equity
