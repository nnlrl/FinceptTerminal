#pragma once

#include "services/equity_market_data/ChinaEquityFeed.h"

#include <QHash>
#include <QPointer>
#include <QTimer>

namespace fincept::services::equity {

class ChinaEquityService : public QObject {
    Q_OBJECT
  public:
    static ChinaEquityService& instance();
    void ensure_registered_with_hub();
    void shutdown();
    void retry(const QString& topic);

  private:
    struct Poll {
        ChinaEquityChannel channel;
        QString symbol;
        QString selection_error;
        QPointer<QNetworkReply> in_flight;
        qint64 next_ms = 0;
        quint64 generation = 0;
        int failures = 0;
        QString pause_reason;
    };

    ChinaEquityService();
    void tick();
    void refresh(const QString& topic, const QDateTime& now);
    void cancel(Poll& poll);
    void finish(const QString& topic, quint64 generation, const QVariant& value, const QString& error);

    ChinaEquityFeed feed_;
    QHash<QString, Poll> active_;
    QTimer timer_;
    quint64 generation_ = 0;
    bool registered_ = false;
    bool stopped_ = false;
};

} // namespace fincept::services::equity
