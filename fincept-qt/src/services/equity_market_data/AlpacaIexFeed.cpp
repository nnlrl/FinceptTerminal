#include "services/equity_market_data/AlpacaIexFeed.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QTimeZone>
#include <QUrlQuery>

#include <cmath>

namespace fincept::services::equity {
namespace {

qint64 iex_timestamp(const QJsonObject& tick) {
    // RFC 3339 on this feed is UTC and may carry nine fractional digits;
    // the DataHub envelope uses integer milliseconds.
    const QDateTime when = QDateTime::fromString(tick.value("t").toString(), Qt::ISODateWithMs);
    return when.isValid() ? when.toMSecsSinceEpoch() : 0;
}

QString iex_trade_id(const QJsonObject& object, const char* field, qint64 timestamp) {
    const auto id = object.value(QLatin1String(field)).toInteger(-1);
    if (id < 0 || timestamp <= 0)
        return {};
    // Alpaca identifies a print by venue and id within a symbol's session.
    // The event timestamp changes on correction, so only use the session date.
    static const QTimeZone new_york("America/New_York");
    const auto session = QDateTime::fromMSecsSinceEpoch(timestamp, new_york).date();
    return QStringLiteral("%1:%2:%3").arg(object.value("x").toString(), session.toString(Qt::ISODate)).arg(id);
}

trading::TradeData iex_trade(const QString& symbol, const QJsonObject& object) {
    trading::TradeData trade;
    trade.symbol = symbol;
    trade.source = "alpaca-iex";
    trade.timestamp = iex_timestamp(object);
    trade.price = object.value("p").toDouble();
    trade.amount = object.value("s").toDouble();
    trade.cost = trade.price * trade.amount;
    trade.id = iex_trade_id(object, "i", trade.timestamp);
    // IEX reports prints without aggressor side.
    return trade;
}

bool valid_iex_trade(const trading::TradeData& trade) {
    return trade.timestamp > 0 && trade.price > 0 && trade.amount > 0 &&
           std::isfinite(trade.price) && std::isfinite(trade.amount);
}

trading::TradeData iex_trade_update(const QString& symbol, const QJsonObject& object, bool correction) {
    trading::TradeData trade;
    trade.symbol = symbol;
    trade.source = "alpaca-iex";
    trade.timestamp = iex_timestamp(object);
    trade.replaces_id = iex_trade_id(object, correction ? "oi" : "i", trade.timestamp);
    if (correction) {
        trade.id = iex_trade_id(object, "ci", trade.timestamp);
        trade.price = object.value("cp").toDouble();
        trade.amount = object.value("cs").toDouble();
        trade.cost = trade.price * trade.amount;
    }
    return trade;
}

trading::OrderBookData iex_quote(const QString& symbol, const QJsonObject& object) {
    trading::OrderBookData book;
    book.symbol = symbol;
    book.source = "alpaca-iex";
    book.size_unit = "round_lots";
    book.depth = 1;
    const double bid = object.value("bp").toDouble();
    const double ask = object.value("ap").toDouble();
    const double bid_lots = object.value("bs").toDouble();
    const double ask_lots = object.value("as").toDouble();
    if (bid > 0 && bid_lots > 0) {
        book.bids.append({bid, bid_lots});
        book.best_bid = bid;
    }
    if (ask > 0 && ask_lots > 0) {
        book.asks.append({ask, ask_lots});
        book.best_ask = ask;
    }
    if (book.best_bid > 0 && book.best_ask > 0) {
        book.spread = book.best_ask - book.best_bid;
        book.spread_pct = book.spread / book.best_bid * 100;
    }
    return book;
}

} // namespace

AlpacaIexFeed::AlpacaIexFeed(CredentialReader credentials, QUrl stream, QUrl data, QObject* parent)
    : QObject(parent), credentials_(std::move(credentials)), stream_url_(std::move(stream)),
      data_url_(std::move(data)) {
    reconnect_.setSingleShot(true);
    handshake_.setSingleShot(true);
    connect(&reconnect_, &QTimer::timeout, this, &AlpacaIexFeed::start);
#ifdef HAS_QT_WEBSOCKETS
    connect(&socket_, &QWebSocket::textMessageReceived, this, &AlpacaIexFeed::handle_message);
    connect(&socket_, &QWebSocket::disconnected, this, [this] {
        handshake_.stop();
        authenticated_ = false;
        stream_key_id_.clear();
        active_credentials_ = {};
        sent_trades_.clear();
        sent_quotes_.clear();
        if (!watching() || rejected_)
            return;
        emit stream_error(tr("IEX stream disconnected. Reconnecting…"));
        retry_later();
    });
    connect(&socket_, &QWebSocket::errorOccurred, this, [this] {
        if (!watching() || rejected_)
            return;
        emit stream_error(tr("IEX stream connection failed. Reconnecting…"));
        retry_later();
    });
    connect(&handshake_, &QTimer::timeout, this, [this] {
        emit stream_error(tr("IEX stream authentication timed out. Reconnecting…"));
        socket_.abort();
        retry_later();
    });
#endif
}

AlpacaIexFeed::~AlpacaIexFeed() {
#ifdef HAS_QT_WEBSOCKETS
    socket_.disconnect(this);
    socket_.abort();
#endif
}

void AlpacaIexFeed::set_symbols(QSet<QString> trades, QSet<QString> quotes, bool restart) {
    trades_ = std::move(trades);
    quotes_ = std::move(quotes);
    if (!watching()) {
        reconnect_.stop();
        handshake_.stop();
        broker_paused_ = false;
        rejected_ = false;
#ifdef HAS_QT_WEBSOCKETS
        socket_.abort();
#endif
        return;
    }
    if (restart)
        retry();
    else if (authenticated_)
        sync_subscriptions();
    else if (!reconnect_.isActive())
        start();
}

void AlpacaIexFeed::set_broker_key_ids(QSet<QString> key_ids) {
    if (broker_key_ids_ == key_ids)
        return;
    broker_key_ids_ = std::move(key_ids);
    if (broker_paused_ || (!stream_key_id_.isEmpty() && broker_key_ids_.contains(stream_key_id_)))
        retry();
}

void AlpacaIexFeed::retry() {
    if (!watching())
        return;
    reconnect_.stop();
    handshake_.stop();
#ifdef HAS_QT_WEBSOCKETS
    if (socket_.state() != QAbstractSocket::UnconnectedState) {
        // Suppress the disconnect callback's backoff for a user retry.
        rejected_ = true;
        socket_.abort();
    }
#endif
    authenticated_ = false;
    stream_key_id_.clear();
    sent_trades_.clear();
    sent_quotes_.clear();
    rejected_ = false;
    retry_ms_ = 1'000;
    start();
}

void AlpacaIexFeed::start() {
#ifdef HAS_QT_WEBSOCKETS
    if (socket_.state() != QAbstractSocket::UnconnectedState)
        return;
#endif
    if (!watching() || rejected_)
        return;
    broker_paused_ = false;
    auto credentials = credentials_();
    if (credentials.is_err()) {
        emit stream_error(QString::fromStdString(credentials.error()));
        return;
    }
#ifdef HAS_QT_WEBSOCKETS
    if (broker_key_ids_.contains(credentials.value().key)) {
        broker_paused_ = true;
        emit stream_error(tr("Alpaca broker market data is active with this key. Close the broker connection to resume IEX."));
        return;
    }
    stream_key_id_ = credentials.value().key;
    active_credentials_ = std::move(credentials.value());
    socket_.open(stream_url_);
    handshake_.start(10'000);
#else
    emit stream_error(tr("IEX live data requires Qt WebSockets."));
#endif
}

void AlpacaIexFeed::retry_later() {
    if (!watching() || rejected_ || reconnect_.isActive())
        return;
    reconnect_.start(retry_ms_);
    retry_ms_ = qMin(retry_ms_ * 2, 30'000);
}

void AlpacaIexFeed::sync_subscriptions() {
#ifdef HAS_QT_WEBSOCKETS
    auto send = [this](const char* action, const QSet<QString>& trades, const QSet<QString>& quotes) {
        if (trades.isEmpty() && quotes.isEmpty())
            return;
        const QJsonObject request{{"action", QLatin1String(action)},
                                  {"trades", QJsonArray::fromStringList(trades.values())},
                                  {"quotes", QJsonArray::fromStringList(quotes.values())}};
        socket_.sendTextMessage(QString::fromUtf8(QJsonDocument(request).toJson(QJsonDocument::Compact)));
    };
    send("unsubscribe", sent_trades_ - trades_, sent_quotes_ - quotes_);
    send("subscribe", trades_ - sent_trades_, quotes_ - sent_quotes_);
    sent_trades_ = trades_;
    sent_quotes_ = quotes_;
#endif
}

void AlpacaIexFeed::handle_message(const QString& message) {
#ifdef HAS_QT_WEBSOCKETS
    QHash<QString, QVector<trading::TradeData>> batches;
    for (const auto& val : QJsonDocument::fromJson(message.toUtf8()).array()) {
        const auto event = val.toObject();
        const auto type = event.value("T").toString();
        if (type == "success" && event.value("msg").toString() == "connected") {
            const QJsonObject auth{{"action", "auth"}, {"key", active_credentials_.key},
                                   {"secret", active_credentials_.secret}};
            socket_.sendTextMessage(QString::fromUtf8(QJsonDocument(auth).toJson(QJsonDocument::Compact)));
            active_credentials_ = {};
        } else if (type == "success" && event.value("msg").toString() == "authenticated") {
            handshake_.stop();
            authenticated_ = true;
            retry_ms_ = 1'000;
            sync_subscriptions();
        } else if (type == "error") {
            const int code = event.value("code").toInt();
            // Provider messages are deliberately excluded from logs and UI.
            emit stream_error(tr("Alpaca IEX rejected the stream (code %1). Check credentials and access, then retry.")
                                  .arg(code));
            rejected_ = code != 406 && code != 407;
            if (rejected_)
                reconnect_.stop();
            handshake_.stop();
            socket_.abort();
            return;
        } else if (authenticated_) {
            const auto symbol = event.value("S").toString();
            if (type == "t" && trades_.contains(symbol)) {
                const auto trade = iex_trade(symbol, event);
                if (valid_iex_trade(trade))
                    batches[symbol].append(trade);
            } else if ((type == "c" || type == "x") && trades_.contains(symbol)) {
                const bool correction = type == "c";
                const auto action = event.value("a").toString();
                const auto update = iex_trade_update(symbol, event, correction);
                if (!update.replaces_id.isEmpty() &&
                    (correction ? (!update.id.isEmpty() && valid_iex_trade(update)) : (action == "C" || action == "E")))
                    batches[symbol].append(update);
            } else if (type == "q" && quotes_.contains(symbol) && iex_timestamp(event) > 0) {
                emit quote_received(symbol, iex_quote(symbol, event));
            }
        }
    }
    for (auto it = batches.cbegin(); it != batches.cend(); ++it)
        emit trades_received(it.key(), it.value());
#else
    Q_UNUSED(message);
#endif
}

void AlpacaIexFeed::history(const QString& symbol, const QDateTime& start, const QDateTime& end,
                           int limit, const QString& page_token, QObject* context, HistoryReply reply) {
    const auto creds = credentials_();
    if (creds.is_err()) {
        reply({}, {}, QString::fromStdString(creds.error()));
        return;
    }
    auto url = data_url_;
    url.setPath(QStringLiteral("/v2/stocks/%1/trades").arg(symbol));
    QUrlQuery query;
    query.addQueryItem("feed", "iex");
    query.addQueryItem("start", start.toUTC().toString(Qt::ISODate));
    query.addQueryItem("end", end.toUTC().toString(Qt::ISODate));
    query.addQueryItem("sort", "desc");
    query.addQueryItem("limit", QString::number(qBound(1, limit, 1000)));
    if (!page_token.isEmpty())
        query.addQueryItem("page_token", QString::fromLatin1(QUrl::toPercentEncoding(page_token)));
    url.setQuery(query);
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setRawHeader("APCA-API-KEY-ID", creds.value().key.toUtf8());
    request.setRawHeader("APCA-API-SECRET-KEY", creds.value().secret.toUtf8());
    request.setTransferTimeout(15'000);
    auto* response = http_.get(request);
    connect(response, &QNetworkReply::finished, response, &QObject::deleteLater);
    connect(context, &QObject::destroyed, response, &QNetworkReply::abort);
    connect(response, &QNetworkReply::finished, context, [response, reply = std::move(reply), symbol] {
        const int code = response->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (response->error() != QNetworkReply::NoError || code != 200) {
            reply({}, {}, code > 0 ? tr("IEX history request failed (HTTP %1).").arg(code)
                               : tr("IEX history request failed. Check your connection and retry."));
            return;
        }
        const auto object = QJsonDocument::fromJson(response->readAll()).object();
        const auto ticks = object.value("trades");
        if (!ticks.isArray() && !ticks.isNull()) {
            reply({}, {}, tr("Invalid IEX history response."));
            return;
        }
        QVector<trading::TradeData> trades;
        for (const auto& item : ticks.toArray()) {
            const auto row = item.toObject();
            const auto update = row.value("u").toString();
            if (update == "canceled" || update == "incorrect")
                continue;
            const auto trade = iex_trade(symbol, row);
            if (valid_iex_trade(trade))
                trades.append(trade);
        }
        reply(std::move(trades), object.value("next_page_token").toString(), {});
    });
}

} // namespace fincept::services::equity
