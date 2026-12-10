#include "services/equity_market_data/ChinaEquityService.h"

#include "datahub/DataHub.h"
#include "datahub/DataHubMetaTypes.h"
#if defined(FINCEPT_NO_AUTH) && FINCEPT_NO_AUTH
#include "no_auth/data_sources/DataSources.h"
#endif

#include <QCoreApplication>
#include <QNetworkReply>

namespace fincept::services::equity {
namespace {

int interval_ms(ChinaEquityChannel channel) {
    return channel == ChinaEquityChannel::Trades ? 5000 : 3000;
}

QString selection_error(ChinaEquityChannel channel) {
#if defined(FINCEPT_NO_AUTH) && FINCEPT_NO_AUTH
    using namespace no_auth::data_sources;
    const auto message = [](const char* text) { return QCoreApplication::translate("ChinaEquityService", text); };
    const QLatin1String id(channel == ChinaEquityChannel::Trades ? "equity.trades" : "equity.orderbook");
    const QLatin1String source_id(channel == ChinaEquityChannel::Trades ? "eastmoney" : "tencent");
    for (const auto& dataset : catalog()) {
        if (dataset.id != id || dataset.market != "cn")
            continue;
        const auto selection = selected_source(dataset);
        if (selection.is_err())
            return message("Unable to read the selected A-share data source.");
        for (const auto& source : dataset.sources) {
            if (source.id != selection.value())
                continue;
            const auto status = source_status(source);
            if (status.status != Status::Available)
                return message("Unavailable: %1").arg(status.reason);
            if (source.id == source_id)
                return {};
            break;
        }
        return message("Unavailable: the selected source has no live A-share adapter.");
    }
#else
    Q_UNUSED(channel);
#endif
    return {};
}

} // namespace

ChinaEquityService& ChinaEquityService::instance() {
    static ChinaEquityService service;
    return service;
}

ChinaEquityService::ChinaEquityService() {
    timer_.setInterval(1000);
    connect(&timer_, &QTimer::timeout, this, &ChinaEquityService::tick);
}

void ChinaEquityService::ensure_registered_with_hub() {
    if (registered_)
        return;
    registered_ = true;
    auto& hub = datahub::DataHub::instance();
    for (const auto channel : {ChinaEquityChannel::Trades, ChinaEquityChannel::Book})
        hub.set_policy_pattern(china_equity_topic(channel, "*"), {.push_only = true, .drop_on_idle = true});

    connect(&hub, &datahub::DataHub::topic_active, this, [this](const QString& topic) {
        if (stopped_)
            return;
        for (const auto channel : {ChinaEquityChannel::Trades, ChinaEquityChannel::Book}) {
            const auto prefix = china_equity_topic(channel, {});
            if (!topic.startsWith(prefix))
                continue;
            const auto symbol = topic.sliced(prefix.size());
            if (china_equity_symbol(symbol).isEmpty() || china_equity_symbol(symbol) != symbol)
                return;
            active_.insert(topic, Poll{.channel = channel, .symbol = symbol, .selection_error = selection_error(channel), .in_flight = {}});
            if (!timer_.isActive())
                timer_.start();
            break;
        }
    });
    connect(&hub, &datahub::DataHub::topic_idle, this, [this](const QString& topic) {
        auto it = active_.find(topic);
        if (it == active_.end())
            return;
        auto poll = it.value();
        active_.erase(it);
        cancel(poll);
        if (active_.isEmpty())
            timer_.stop();
    });
#if defined(FINCEPT_NO_AUTH) && FINCEPT_NO_AUTH
    connect(&no_auth::data_sources::SourceSelections::instance(), &no_auth::data_sources::SourceSelections::changed,
            this, [this](const QString& dataset, const QString& market) {
        if (market != "cn")
            return;
        for (const auto& topic : active_.keys()) {
            const auto channel = active_.value(topic).channel;
            if ((channel == ChinaEquityChannel::Trades && dataset == "equity.trades") ||
                (channel == ChinaEquityChannel::Book && dataset == "equity.orderbook")) {
                auto it = active_.find(topic);
                if (it == active_.end())
                    continue;
                cancel(it.value());
                it->selection_error = selection_error(channel);
                retry(topic);
            }
        }
    });
#endif
}

void ChinaEquityService::shutdown() {
    stopped_ = true;
    timer_.stop();
    auto pending = std::move(active_);
    active_.clear();
    for (auto& poll : pending)
        cancel(poll);
}

void ChinaEquityService::cancel(Poll& poll) {
    poll.generation = ++generation_;
    const auto reply = poll.in_flight;
    poll.in_flight.clear();
    if (reply && reply->isRunning())
        reply->abort();
}

void ChinaEquityService::retry(const QString& topic) {
    if (auto it = active_.find(topic); it != active_.end()) {
        it->failures = 0;
        it->selection_error = selection_error(it->channel);
        if (!it->in_flight)
            it->next_ms = 0;
        it->pause_reason.clear();
    }
}

void ChinaEquityService::tick() {
    const auto now = QDateTime::currentDateTimeUtc();
    for (const auto& topic : active_.keys())
        refresh(topic, now);
}

void ChinaEquityService::refresh(const QString& topic, const QDateTime& now) {
    auto poll = active_.find(topic);
    if (poll == active_.end())
        return;
    const auto pause = poll->selection_error.isEmpty() ? china_equity_session_status(poll->symbol, now)
                                                        : poll->selection_error;
    if (!pause.isEmpty()) {
        const bool changed = poll->pause_reason != pause;
        if (poll->in_flight)
            cancel(poll.value());
        poll->pause_reason = pause;
        poll->next_ms = 0;
        poll->failures = 0;
        if (changed)
            datahub::DataHub::instance().publish_error(topic, pause);
        return;
    }
    if (poll->in_flight || now.toMSecsSinceEpoch() < poll->next_ms)
        return;
    poll->pause_reason.clear();
    poll->next_ms = now.toMSecsSinceEpoch() + interval_ms(poll->channel);
    const auto generation = poll->generation = ++generation_;
    const auto complete = [this, topic, generation](auto result) {
        if (result.is_err()) {
            finish(topic, generation, {}, QString::fromStdString(result.error()));
            return;
        }
        finish(topic, generation, QVariant::fromValue(result.value()), {});
    };
    if (poll->channel == ChinaEquityChannel::Trades) {
        poll->in_flight = feed_.request_recent_trades(poll->symbol, [complete](auto result) {
            if (result.is_ok())
                complete(china_live_trades(std::move(result.value()), QDateTime::currentDateTimeUtc()));
            else
                complete(Result<QVector<trading::TradeData>>::err(result.error()));
        });
    } else {
        poll->in_flight = feed_.request_order_book(poll->symbol, [complete](auto result) {
            if (result.is_ok())
                complete(china_live_book(std::move(result.value()), QDateTime::currentDateTimeUtc()));
            else
                complete(Result<trading::OrderBookData>::err(result.error()));
        });
    }
}

void ChinaEquityService::finish(const QString& topic, quint64 generation, const QVariant& value, const QString& error) {
    auto poll = active_.find(topic);
    if (poll == active_.end() || poll->generation != generation)
        return;
    poll->in_flight.clear();
    if (!china_equity_session_open(poll->symbol, QDateTime::currentDateTimeUtc()) ||
        !poll->selection_error.isEmpty())
        return;
    auto& hub = datahub::DataHub::instance();
    if (error.isEmpty()) {
        poll->failures = 0;
        hub.publish(topic, value, std::chrono::milliseconds(interval_ms(poll->channel) * 2));
    } else {
        poll->failures = qMin(poll->failures + 1, 4);
        poll->next_ms = QDateTime::currentMSecsSinceEpoch() + interval_ms(poll->channel) * (1 << (poll->failures - 1));
        hub.publish_error(topic, error);
    }
}

} // namespace fincept::services::equity
