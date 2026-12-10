#pragma once

#include "services/equity_market_data/ChinaTradeArchiveSession.h"

#include <QDateTime>
#include <QObject>
#include <QQueue>
#include <QStringList>
#include <QTimer>

#include <functional>
#include <optional>

class QGuiApplication;
class QThreadPool;

namespace fincept::services::equity {

enum class ChinaArchiveDay { Closed, UnknownCalendar, AwaitingClose, Ended };
QDate china_archive_today(const QDateTime& now);
ChinaArchiveDay china_archive_day(QDate date, const QDateTime& now);

class ChinaTradeArchiveScheduler : public QObject {
    Q_OBJECT
  public:
    using Fetch = std::function<void(const QString& symbol, QDate date, ChinaArchiveCompletion)>;
    using WatchlistSymbols = std::function<Result<QStringList>()>;
    using Clock = std::function<QDateTime()>;

    ChinaTradeArchiveScheduler(WatchlistSymbols watchlist_symbols, Fetch fetch, QObject* parent = nullptr,
                               Clock clock = QDateTime::currentDateTimeUtc);
    void start();
    void stop();
    /// Re-evaluate the current exchange date, including after the application resumes.
    void check();

  private:
    struct PendingSave {
        QString symbol;
        VerifiedChinaTradeSession session;
    };
    void save_verified_session(const QDateTime& now);

    const WatchlistSymbols watchlist_symbols_;
    const Fetch fetch_;
    const Clock clock_;
    QTimer timer_;
    QDate queued_date_;
    QDate pruned_date_;
    QQueue<QString> remaining_symbols_;
    QQueue<QString> retry_symbols_;
    QDateTime next_prune_attempt_;
    QDateTime next_request_;
    std::optional<PendingSave> pending_save_;
    quint64 generation_ = 0;
    bool pending_ = false;
    bool retrying_ = false;
};

/// Start the archive with the local equity watchlists and public market feed.
void start_china_trade_archive(QGuiApplication& app);
/// Cancel queued reads and join archive workers before the database closes.
void stop_china_trade_archive();
QThreadPool& china_archive_read_pool();

} // namespace fincept::services::equity
