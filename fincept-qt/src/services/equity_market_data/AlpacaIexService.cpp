#include "services/equity_market_data/AlpacaIexService.h"

#include "datahub/DataHub.h"
#include "storage/secure/SecureStorage.h"
#if defined(FINCEPT_NO_AUTH) && FINCEPT_NO_AUTH
#include "no_auth/data_sources/DataSources.h"
#endif

#include <QRegularExpression>

namespace fincept::services::equity {
namespace {

const QString kIexTrades = QStringLiteral("ws:alpaca-iex:trades:");
const QString kIexBook = QStringLiteral("ws:alpaca-iex:orderbook:");
constexpr int kBasicSymbolLimit = 30;

IexCredentials read_iex_credentials() {
    auto& storage = SecureStorage::instance();
    const auto key = storage.read(QLatin1String(kAlpacaDataKey));
    const auto secret = storage.read(QLatin1String(kAlpacaDataSecret));
    if (key.failed() || secret.failed())
        return {{}, {}, AlpacaIexService::tr("Could not read Alpaca market data credentials.")};
    if (!key.found() || !secret.found() || key.value.trimmed().isEmpty() || secret.value.trimmed().isEmpty())
        return {{}, {}, AlpacaIexService::tr("Missing Alpaca key. Add the ID and secret in Settings › Credentials.")};
    return {key.value.trimmed(), secret.value.trimmed(), {}};
}

QString iex_selection_error(bool trades) {
#if defined(FINCEPT_NO_AUTH) && FINCEPT_NO_AUTH
    using namespace no_auth::data_sources;
    const QLatin1String id(trades ? "equity.trades" : "equity.orderbook");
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
    Q_UNUSED(trades);
#endif
    return {};
}

} // namespace

QString iex_symbol(const QString& ticker) {
    auto symbol = ticker.trimmed().toUpper();
    // The public instrument catalogue uses Yahoo's BRK-B form.
    symbol.replace('-', '.');
    static const QRegularExpression valid(QStringLiteral("^[A-Z][A-Z0-9]{0,9}(?:\\.[A-Z0-9]{1,3})?$"));
    return valid.match(symbol).hasMatch() ? symbol : QString();
}

QString iex_topic(bool trades, const QString& symbol) {
    return (trades ? kIexTrades : kIexBook) + symbol;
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

AlpacaIexService::AlpacaIexService() : feed_(read_iex_credentials) {
    auto& hub = datahub::DataHub::instance();
    hub.set_policy_pattern(kIexTrades + '*', {.push_only = true, .drop_on_idle = true});
    hub.set_policy_pattern(kIexBook + '*', {.push_only = true, .coalesce_within_ms = 100, .drop_on_idle = true});
    connect(&hub, &datahub::DataHub::topic_active, this, [this](const QString& topic) {
        if (is_iex_topic(topic)) {
            active_topics_.append(topic);
            resubscribe();
        }
    });
    connect(&hub, &datahub::DataHub::topic_idle, this, [this](const QString& topic) {
        if (active_topics_.removeOne(topic))
            resubscribe();
    });
    connect(&feed_, &AlpacaIexFeed::trades_received, this, [this, &hub](const QString& symbol, const auto& trades) {
        const auto topic = iex_topic(true, symbol);
        if (admitted_topics_.contains(topic))
            hub.publish(topic, QVariant::fromValue(trades));
    });
    connect(&feed_, &AlpacaIexFeed::quote_received, this, [this, &hub](const QString& symbol, const auto& quote) {
        const auto topic = iex_topic(false, symbol);
        if (admitted_topics_.contains(topic))
            hub.publish(topic, QVariant::fromValue(quote));
    });
    connect(&feed_, &AlpacaIexFeed::stream_error, this, &AlpacaIexService::on_stream_error);

    connect(&selection_timer_, &QTimer::timeout, this, [this] {
        const auto generation = SecureStorage::instance().generation();
        if (credential_generation_ != generation) {
            credential_generation_ = generation;
            retry();
        }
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

bool AlpacaIexService::is_iex_topic(const QString& topic) const {
    return topic.startsWith(kIexTrades) || topic.startsWith(kIexBook);
}

void AlpacaIexService::resubscribe() {
    auto& hub = datahub::DataHub::instance();
    const QString trades_error = iex_selection_error(true);
    const QString book_error = iex_selection_error(false);
    // The oldest active symbols keep their slots. Quotes and trades share the
    // same allowance when both channels are subscribed for one symbol.
    QSet<QString> symbols;
    QSet<QString> trades;
    QSet<QString> quotes;
    admitted_topics_.clear();
    for (const auto& topic : active_topics_) {
        const bool tape = topic.startsWith(kIexTrades);
        const QString& prefix = tape ? kIexTrades : kIexBook;
        const QString symbol = topic.mid(prefix.size());
        const QString& selection = tape ? trades_error : book_error;
        if (!selection.isEmpty()) {
            hub.publish_error(topic, selection);
        } else if (symbol.isEmpty() || iex_symbol(symbol) != symbol) {
            hub.publish_error(topic, tr("Choose a U.S. stock symbol."));
        } else if (!symbols.contains(symbol) && symbols.size() >= kBasicSymbolLimit) {
            hub.publish_error(topic, tr("Alpaca Basic allows 30 streaming symbols. Close another IEX tile to free a slot."));
        } else {
            symbols.insert(symbol);
            (tape ? trades : quotes).insert(symbol);
            admitted_topics_.insert(topic);
        }
    }
    feed_.set_symbols(std::move(trades), std::move(quotes));
    if (active_topics_.isEmpty()) {
        selection_timer_.stop();
    } else if (!selection_timer_.isActive()) {
        credential_generation_ = SecureStorage::instance().generation();
        selection_timer_.start(1'000);
    }
}

void AlpacaIexService::on_stream_error(const QString& error) {
    auto& hub = datahub::DataHub::instance();
    for (const auto& topic : admitted_topics_) {
        hub.retire_topic(topic);
        hub.publish_error(topic, error);
    }
}

void AlpacaIexService::retry() {
    feed_.retry();
}

void AlpacaIexService::history(const QString& symbol, const QDateTime& start, const QDateTime& end, int limit,
                              const QString& page_token, QObject* owner, AlpacaIexFeed::HistoryReply reply) {
    const auto selection = iex_selection_error(true);
    if (!selection.isEmpty()) {
        reply({}, {}, selection);
        return;
    }
    feed_.history(symbol, start, end, limit, page_token, owner, std::move(reply));
}

} // namespace fincept::services::equity
