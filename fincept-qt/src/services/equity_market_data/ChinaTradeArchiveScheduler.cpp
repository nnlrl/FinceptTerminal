#include "services/equity_market_data/ChinaTradeArchiveScheduler.h"

#include "core/logging/Logger.h"
#include "core/market/MarketSessions.h"
#include "storage/ChinaTradeArchive.h"

#include <QPointer>
#include <QThread>

namespace fincept::services::equity {

namespace {

using storage::ChinaTradeArchive;
namespace market = core::market;

const market::Venue& china_archive_venue() {
    // The two supported stock venues, SSE and SZSE, share the Shanghai calendar and close.
    return *market::venue_by_code(QStringLiteral("SSE"));
}

constexpr int kArchiveRequestIntervalSeconds = 2;
// Fixed-price trading can last until 15:30. Leave time for the final
// quote, and give every failed symbol one later publication attempt.
constexpr int kArchivePublicationDelaySeconds = 31 * 60;
constexpr int kArchiveRetryAfterCloseSeconds = 75 * 60;
constexpr int kArchiveStorageRetrySeconds = 60;

} // namespace

QDate china_archive_today(const QDateTime& now) {
    return market::trading_date(china_archive_venue(), now);
}

ChinaArchiveDay china_archive_day(QDate date, const QDateTime& now) {
    const auto& venue = china_archive_venue();
    const auto close = market::session_close_utc(venue, date);
    if (!close.isValid())
        return ChinaArchiveDay::Closed;
    if (market::holiday_coverage(venue, date.year()) != market::HolidayCoverage::Full)
        return ChinaArchiveDay::UnknownCalendar;
    return now < close.addSecs(kArchivePublicationDelaySeconds) ? ChinaArchiveDay::AwaitingClose
                                                               : ChinaArchiveDay::Ended;
}

ChinaTradeArchiveScheduler::ChinaTradeArchiveScheduler(WatchlistSymbols watchlist_symbols, Fetch fetch,
                                                       QObject* parent, Clock clock)
    : QObject(parent), watchlist_symbols_(std::move(watchlist_symbols)), fetch_(std::move(fetch)),
      clock_(std::move(clock)) {
    timer_.setInterval(1000);
    connect(&timer_, &QTimer::timeout, this, &ChinaTradeArchiveScheduler::check);
}

void ChinaTradeArchiveScheduler::start() {
    if (timer_.isActive())
        return;
    timer_.start();
    check();
}

void ChinaTradeArchiveScheduler::stop() {
    timer_.stop();
    ++generation_;
    pending_ = false;
    pending_save_.reset();
    next_request_ = {};
    remaining_symbols_.clear();
    retry_symbols_.clear();
    retrying_ = false;
    queued_date_ = {};
}

void ChinaTradeArchiveScheduler::check() {
    if (!timer_.isActive() || QThread::currentThread()->isInterruptionRequested())
        return;
    const auto now = clock_();
    const auto date = china_archive_today(now);
    if (!date.isValid())
        return;
    if (pending_save_ && pending_save_->session.date != date) {
        pending_save_.reset();
        next_request_ = {};
    }
    if (pruned_date_ != date && (!next_prune_attempt_.isValid() || now >= next_prune_attempt_)) {
        const auto pruned = ChinaTradeArchive::prune_before(date.addYears(-1));
        if (pruned.is_ok()) {
            pruned_date_ = date;
        } else {
            next_prune_attempt_ = now.addSecs(kArchiveStorageRetrySeconds);
            LOG_WARN("ChinaTradeArchive", QString::fromStdString(pruned.error()));
        }
    }

    if (pending_ || china_archive_day(date, now) != ChinaArchiveDay::Ended ||
        (next_request_.isValid() && now < next_request_)) {
        return;
    }

    if (pending_save_) {
        save_verified_session(now);
        return;
    }

    if (queued_date_ != date) {
        remaining_symbols_.clear();
        retry_symbols_.clear();
        retrying_ = false;
        auto symbols = watchlist_symbols_();
        if (symbols.is_err()) {
            next_request_ = now.addSecs(kArchiveStorageRetrySeconds);
            LOG_WARN("ChinaTradeArchive", QString::fromStdString(symbols.error()));
            return;
        }
        queued_date_ = date;
        symbols.value().removeDuplicates();
        for (const auto& symbol : symbols.value())
            remaining_symbols_.enqueue(symbol);
    }

    if (remaining_symbols_.isEmpty() && !retry_symbols_.isEmpty()) {
        const auto close = market::session_close_utc(china_archive_venue(), date);
        if (now < close.addSecs(kArchiveRetryAfterCloseSeconds))
            return;
        retrying_ = true;
        remaining_symbols_.swap(retry_symbols_);
    }

    while (!remaining_symbols_.isEmpty()) {
        const auto archived = ChinaTradeArchive::contains(remaining_symbols_.head(), date);
        if (archived.is_err()) {
            next_request_ = now.addSecs(kArchiveStorageRetrySeconds);
            LOG_WARN("ChinaTradeArchive", QString::fromStdString(archived.error()));
            return;
        }
        const auto symbol = remaining_symbols_.dequeue();
        if (archived.value())
            continue;

        const auto request_generation = generation_;
        pending_ = true;
        fetch_(symbol, date, [self = QPointer(this), request_generation, symbol, date](auto response) {
            if (!self || request_generation != self->generation_ ||
                QThread::currentThread()->isInterruptionRequested())
                return;
            self->pending_ = false;
            const auto completed = self->clock_();
            self->next_request_ = completed.addSecs(kArchiveRequestIntervalSeconds);
            if (china_archive_today(completed) != date)
                return;
            if (response.is_err() || response.value().date != date) {
                const auto reason = response.is_err() ? QString::fromStdString(response.error())
                                                      : QStringLiteral("Provider returned another session date");
                if (!self->retrying_)
                    self->retry_symbols_.enqueue(symbol);
                LOG_DEBUG("ChinaTradeArchive", QStringLiteral("%1 %2: %3").arg(symbol, date.toString(Qt::ISODate), reason));
                return;
            }
            self->pending_save_.emplace(PendingSave{symbol, std::move(response.value())});
            self->save_verified_session(completed);
        });
        return;
    }
}

void ChinaTradeArchiveScheduler::save_verified_session(const QDateTime& now) {
    if (QThread::currentThread()->isInterruptionRequested())
        return;
    const auto& [symbol, session] = *pending_save_;
    const auto saved = ChinaTradeArchive::save(symbol, session.date, session.trades);
    if (saved.is_ok()) {
        pending_save_.reset();
    } else {
        // The verified tape stays in memory while storage is unavailable.
        next_request_ = now.addSecs(kArchiveStorageRetrySeconds);
        LOG_WARN("ChinaTradeArchive", QString::fromStdString(saved.error()));
    }
}

} // namespace fincept::services::equity
