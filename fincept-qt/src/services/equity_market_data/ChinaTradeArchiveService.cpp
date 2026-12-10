#include "services/equity_market_data/ChinaTradeArchiveScheduler.h"

#include "core/market/MarketSessions.h"
#include "services/equity_market_data/ChinaEquityFeed.h"
#include "storage/repositories/WatchlistRepository.h"

#include <QGuiApplication>
#include <QPointer>
#include <QThread>
#include <QThreadPool>

namespace fincept::services::equity {

namespace {

QPointer<QThread> archive_thread;

Result<QStringList> china_watchlist_symbols() {
    auto& watchlists = WatchlistRepository::instance();
    const auto lists = watchlists.list_all();
    if (lists.is_err())
        return Result<QStringList>::err(lists.error());

    QStringList symbols;
    for (const auto& list : lists.value()) {
        const auto stocks = watchlists.get_stocks(list.id);
        if (stocks.is_err())
            return Result<QStringList>::err(stocks.error());
        for (const auto& stock : stocks.value()) {
            auto symbol = china_equity_symbol(stock.symbol);
            if (symbol.isEmpty() && stock.exchange.trimmed().compare(QStringLiteral("CN"), Qt::CaseInsensitive) != 0) {
                const auto* venue = core::market::venue_by_code(stock.exchange.trimmed());
                if (venue && (venue->id == "SSE" || venue->id == "SZSE"))
                    symbol = china_equity_symbol(venue->id + ':' + stock.symbol.trimmed());
            }
            if (!symbol.isEmpty())
                symbols.append(std::move(symbol));
        }
    }
    return Result<QStringList>::ok(std::move(symbols));
}

} // namespace

QThreadPool& china_archive_read_pool() {
    static QThreadPool pool;
    return pool;
}

void start_china_trade_archive(QGuiApplication& app) {
    if (archive_thread)
        return;
    auto* thread = new QThread(&app);
    thread->setObjectName(QStringLiteral("ChinaTradeArchive"));
    archive_thread = thread;
    QObject::connect(thread, &QThread::started, thread, [&app, thread] {
        // Construct the timer and network manager on the archive thread.
        // Repository calls then use Database's SQLite connection for this thread.
        auto* feed = new ChinaEquityFeed;
        auto* scheduler = new ChinaTradeArchiveScheduler(
            china_watchlist_symbols,
            [feed](const QString& symbol, QDate date, auto completion) {
                feed->request_full_session(symbol, date, [completion = std::move(completion)](auto response) {
                    using Session = Result<VerifiedChinaTradeSession>;
                    if (response.is_err()) {
                        completion(Session::err(response.error()));
                        return;
                    }
                    auto& session = response.value();
                    completion(Session::ok({session.session_date, std::move(session.trades)}));
                });
            });
        feed->setParent(scheduler);
        QObject::connect(thread, &QThread::finished, scheduler, &ChinaTradeArchiveScheduler::stop);
        QObject::connect(thread, &QThread::finished, scheduler, &QObject::deleteLater);
        QObject::connect(&app, &QGuiApplication::applicationStateChanged, scheduler, [scheduler](Qt::ApplicationState state) {
            if (state == Qt::ApplicationActive)
                scheduler->check();
        });
        // Run the first scan from the event loop, so an immediate quit can skip it.
        QTimer::singleShot(0, scheduler, &ChinaTradeArchiveScheduler::start);
    }, Qt::DirectConnection);
    thread->start();
}

void stop_china_trade_archive() {
    auto& reads = china_archive_read_pool();
    reads.clear();
    if (archive_thread) {
        archive_thread->quit();
        archive_thread->wait();
    }
    reads.waitForDone();
}

} // namespace fincept::services::equity
