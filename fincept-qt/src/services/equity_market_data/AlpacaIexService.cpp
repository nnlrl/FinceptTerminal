#include "services/equity_market_data/AlpacaIexService.h"

#include "core/instrument/Instrument.h"
#include "datahub/DataHub.h"
#include "datahub/DataHubMetaTypes.h"
#include "storage/secure/SecureStorage.h"
#if defined(FINCEPT_NO_AUTH) && FINCEPT_NO_AUTH
#include "no_auth/data_sources/DataSources.h"
#endif

#include <QPointer>
#include <QRegularExpression>

#include <memory>
#include <optional>

namespace fincept::services::equity {
namespace {

const QString kIexTrades = QStringLiteral("ws:alpaca-iex:trades:");
const QString kIexBook = QStringLiteral("ws:alpaca-iex:orderbook:");
constexpr int kBasicSymbolLimit = 30;

Result<IexCredentials> read_iex_credentials() {
    auto& storage = SecureStorage::instance();
    const auto key = storage.read(QLatin1String(kAlpacaDataKey));
    const auto secret = storage.read(QLatin1String(kAlpacaDataSecret));
    if (key.failed() || secret.failed())
        return Result<IexCredentials>::err(AlpacaIexService::tr("Could not read Alpaca market data credentials.").toStdString());
    if (!key.found() || !secret.found() || key.value.trimmed().isEmpty() || secret.value.trimmed().isEmpty())
        return Result<IexCredentials>::err(
            AlpacaIexService::tr("Missing Alpaca key. Add the ID and secret in Settings › Credentials.").toStdString());
    return Result<IexCredentials>::ok({key.value.trimmed(), secret.value.trimmed()});
}

QString iex_selection_error(IexChannel channel) {
#if defined(FINCEPT_NO_AUTH) && FINCEPT_NO_AUTH
    using namespace no_auth::data_sources;
    const QLatin1String id(channel == IexChannel::Trades ? "equity.trades" : "equity.orderbook");
    for (const auto& dataset : catalog()) {
        if (dataset.id != id || dataset.market != "us")
            continue;
        const auto selection = selected_source(dataset);
        if (selection.is_err())
            return AlpacaIexService::tr("Could not read the selected market data source.");
        if (selection.value() != "alpaca-iex")
            return AlpacaIexService::tr("Alpaca IEX is unavailable for the selected data source.");
        break;
    }
#else
    Q_UNUSED(channel);
#endif
    return {};
}

const QString& topic_prefix(IexChannel channel) {
    return channel == IexChannel::Trades ? kIexTrades : kIexBook;
}

std::optional<IexChannel> topic_channel(const QString& topic) {
    for (const auto channel : {IexChannel::Trades, IexChannel::Book})
        if (topic.startsWith(topic_prefix(channel)))
            return channel;
    return std::nullopt;
}

} // namespace

QString iex_symbol(const QString& ticker) {
    auto symbol = ticker.trimmed().toUpper();
    // The public instrument catalogue uses Yahoo's BRK-B form.
    symbol.replace('-', '.');
    static const QRegularExpression valid(QStringLiteral("^[A-Z][A-Z0-9]{0,9}(?:\\.[A-Z0-9]{1,3})?$"));
    return valid.match(symbol).hasMatch() ? symbol : QString();
}

QString iex_symbol(const core::instrument::Instrument& instrument) {
    using core::instrument::AssetClass;
    const bool us = instrument.country == "US" || instrument.id.startsWith("US:");
    const bool listed = instrument.asset_class == AssetClass::Equity || instrument.asset_class == AssetClass::Etf ||
                        instrument.asset_class == AssetClass::Unknown;
    return us && listed ? iex_symbol(instrument.symbol) : QString();
}

QString iex_topic(IexChannel channel, const QString& symbol) {
    return topic_prefix(channel) + symbol;
}

QString iex_trade_label() {
    return AlpacaIexService::tr("IEX trade-by-trade");
}

QString iex_book_label() {
    return AlpacaIexService::tr("IEX top of book · 1 level · size in round lots");
}

AlpacaIexService& AlpacaIexService::instance() {
    static AlpacaIexService service;
    return service;
}

class AlpacaIexService::Worker : public QObject {
  public:
    std::unique_ptr<AlpacaIexFeed> feed;
};

AlpacaIexService::AlpacaIexService() {
    feed_thread_.setObjectName("Alpaca IEX");
    connect(&credential_watch_timer_, &QTimer::timeout, this, [this] {
        const auto generation = SecureStorage::instance().generation();
        if (credential_generation_ != generation) {
            credential_generation_ = generation;
            retry();
        }
    });
}

AlpacaIexService::~AlpacaIexService() {
    shutdown();
}

void AlpacaIexService::ensure_registered_with_hub() {
    if (registered_)
        return;
    registered_ = true;
    auto& hub = datahub::DataHub::instance();
    for (const auto channel : {IexChannel::Trades, IexChannel::Book}) {
        hub.set_policy_pattern(topic_prefix(channel) + '*',
                               {.push_only = true, .coalesce_within_ms = channel == IexChannel::Book ? 100 : 0,
                                .drop_on_idle = true});
    }
    connect(&hub, &datahub::DataHub::topic_active, this, [this](const QString& topic) {
        if (topic_channel(topic) && !active_topics_.contains(topic)) {
            active_topics_.append(topic);
            resubscribe();
        }
    });
    connect(&hub, &datahub::DataHub::topic_idle, this, [this](const QString& topic) {
        if (active_topics_.removeOne(topic))
            resubscribe();
    });
#if defined(FINCEPT_NO_AUTH) && FINCEPT_NO_AUTH
    connect(&no_auth::data_sources::SourceSelections::instance(),
            &no_auth::data_sources::SourceSelections::changed, this,
            [this](const QString& dataset, const QString& market) {
                if (market == "us" && (dataset == "equity.trades" || dataset == "equity.orderbook"))
                    resubscribe();
            });
#endif
}

void AlpacaIexService::ensure_worker() {
    if (worker_)
        return;
    worker_ = new Worker;
    worker_->moveToThread(&feed_thread_);
    connect(&feed_thread_, &QThread::started, worker_, [this, worker = worker_] {
        // Construct the socket, network manager and their timers on their owning thread.
        worker->feed = std::make_unique<AlpacaIexFeed>(read_iex_credentials);
        connect(worker->feed.get(), &AlpacaIexFeed::trades_received, this,
                [this](const QString& symbol, const QVector<trading::TradeData>& trades) {
                    const auto topic = iex_topic(IexChannel::Trades, symbol);
                    if (broker_owners_.isEmpty() && admitted_topics_.contains(topic))
                        datahub::DataHub::instance().publish(topic, QVariant::fromValue(trades));
                });
        connect(worker->feed.get(), &AlpacaIexFeed::quote_received, this,
                [this](const QString& symbol, const trading::OrderBookData& quote) {
                    const auto topic = iex_topic(IexChannel::Book, symbol);
                    if (broker_owners_.isEmpty() && admitted_topics_.contains(topic))
                        datahub::DataHub::instance().publish(topic, QVariant::fromValue(quote));
                });
        connect(worker->feed.get(), &AlpacaIexFeed::stream_error, this, &AlpacaIexService::on_stream_error);
    });
    connect(&feed_thread_, &QThread::finished, worker_, &QObject::deleteLater);
    feed_thread_.start();
}

void AlpacaIexService::shutdown() {
    shutting_down_ = true;
    credential_watch_timer_.stop();
    if (!worker_)
        return;
    feed_thread_.quit();
    feed_thread_.wait();
    worker_ = nullptr;
}

void AlpacaIexService::resubscribe(bool restart) {
    if (shutting_down_)
        return;
    const auto generation = ++demand_generation_;
    // Keep the running channels live while the worker resolves a change in
    // demand. A print's correction can arrive during this handoff.
    const QSet<QString> active(active_topics_.cbegin(), active_topics_.cend());
    admitted_topics_.intersect(active);
    if (active_topics_.isEmpty()) {
        credential_watch_timer_.stop();
        if (worker_)
            QMetaObject::invokeMethod(worker_, [worker = worker_] { worker->feed->set_symbols({}, {}); },
                                      Qt::QueuedConnection);
        return;
    }
    if (!credential_watch_timer_.isActive()) {
        credential_generation_ = SecureStorage::instance().generation();
        credential_watch_timer_.start(1'000);
    }

    ensure_worker();
    QMetaObject::invokeMethod(worker_, [this, worker = worker_, generation, topics = active_topics_,
                                        broker_reserved = !broker_owners_.isEmpty(), restart] {
        const auto trades_error = iex_selection_error(IexChannel::Trades);
        const auto book_error = iex_selection_error(IexChannel::Book);
        QString broker_error;
        if (broker_reserved) {
            const auto credentials = read_iex_credentials();
            broker_error = credentials.is_err()
                ? QString::fromStdString(credentials.error())
                : tr("Alpaca broker market data is active. Close the Alpaca broker connection to resume this IEX stream.");
        }
        // The oldest active symbols keep their slots. Trades and quotes for
        // the same symbol count as one symbol under the Basic allowance.
        QSet<QString> symbols;
        QSet<QString> trades;
        QSet<QString> quotes;
        QSet<QString> admitted;
        QHash<QString, QString> errors;
        for (const auto& topic : topics) {
            const auto channel = topic_channel(topic);
            if (!channel)
                continue;
            const bool tape = *channel == IexChannel::Trades;
            const auto symbol = topic.mid(topic_prefix(*channel).size());
            const auto& selection = tape ? trades_error : book_error;
            if (!selection.isEmpty()) {
                errors.insert(topic, selection);
            } else if (symbol.isEmpty() || iex_symbol(symbol) != symbol) {
                errors.insert(topic, tr("Choose a U.S. stock symbol."));
            } else if (broker_reserved) {
                errors.insert(topic, broker_error);
            } else if (!symbols.contains(symbol) && symbols.size() >= kBasicSymbolLimit) {
                errors.insert(topic, tr("Alpaca Basic allows 30 streaming symbols. Close another IEX tile to free a slot."));
            } else {
                symbols.insert(symbol);
                (tape ? trades : quotes).insert(symbol);
                admitted.insert(topic);
            }
        }
        QMetaObject::invokeMethod(this, [this, generation, admitted = std::move(admitted), errors = std::move(errors)] {
            if (shutting_down_ || generation != demand_generation_)
                return;
            admitted_topics_ = admitted;
            auto& hub = datahub::DataHub::instance();
            for (auto it = errors.cbegin(); it != errors.cend(); ++it) {
                hub.retire_topic(it.key());
                hub.publish_error(it.key(), it.value());
            }
        }, Qt::QueuedConnection);
        worker->feed->set_symbols(std::move(trades), std::move(quotes), restart);
    }, Qt::QueuedConnection);
}

void AlpacaIexService::on_stream_error(const QString& error) {
    if (!broker_owners_.isEmpty() || shutting_down_)
        return;
    auto& hub = datahub::DataHub::instance();
    for (const auto& topic : admitted_topics_) {
        hub.retire_topic(topic);
        hub.publish_error(topic, error);
    }
}

void AlpacaIexService::reserve_broker_stream(QObject* broker, std::function<void()> ready) {
    if (shutting_down_)
        return;
    if (!broker_owners_.contains(broker)) {
        broker_owners_.insert(broker);
        connect(broker, &QObject::destroyed, this, [this](QObject* owner) {
            broker_owners_.remove(owner);
            if (broker_owners_.isEmpty())
                resubscribe();
        });
        resubscribe();
    }
    if (!worker_) {
        ready();
        return;
    }
    // The worker's queue releases the standalone socket before the broker
    // begins its usual market-hours check and subsequent socket handshake.
    QMetaObject::invokeMethod(worker_, [this, worker = worker_, broker = QPointer<QObject>(broker),
                                        ready = std::move(ready)] {
        worker->feed->set_symbols({}, {});
        QMetaObject::invokeMethod(this, [this, broker, ready] {
            if (broker && !shutting_down_)
                ready();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void AlpacaIexService::retry() {
    resubscribe(true);
}

void AlpacaIexService::history(const QString& symbol, const QDateTime& start, const QDateTime& end, int limit,
                              const QString& page_token, QObject* owner, AlpacaIexFeed::HistoryReply reply) {
    if (shutting_down_)
        return;
    ensure_worker();
    auto deliver = [this, owner = QPointer<QObject>(owner), reply = std::move(reply)](
                       QVector<trading::TradeData> trades, QString next_page, QString error) {
        QMetaObject::invokeMethod(this, [this, owner, reply, trades = std::move(trades),
                                         next_page = std::move(next_page), error = std::move(error)]() mutable {
            if (owner && !shutting_down_)
                reply(std::move(trades), std::move(next_page), std::move(error));
        }, Qt::QueuedConnection);
    };
    QMetaObject::invokeMethod(worker_, [worker = worker_, symbol, start, end, limit, page_token,
                                        deliver = std::move(deliver)]() mutable {
        const auto selection = iex_selection_error(IexChannel::Trades);
        if (!selection.isEmpty()) {
            deliver({}, {}, selection);
            return;
        }
        worker->feed->history(symbol, start, end, limit, page_token, worker, std::move(deliver));
    }, Qt::QueuedConnection);
}

} // namespace fincept::services::equity
