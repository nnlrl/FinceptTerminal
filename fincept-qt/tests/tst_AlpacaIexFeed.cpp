#include "services/equity_market_data/AlpacaIexFeed.h"
#include "ui/market/MarketTypes.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>
#include <QWebSocketServer>

using fincept::Result;
using fincept::services::equity::AlpacaIexFeed;
using fincept::services::equity::IexCredentials;

class AlpacaIexFeedTest : public QObject {
    Q_OBJECT
  private slots:
    void live_trade_and_one_level_quote_use_the_documented_envelope() {
        QWebSocketServer server("Alpaca test", QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QSignalSpy connections(&server, &QWebSocketServer::newConnection);
        AlpacaIexFeed feed([] { return Result<IexCredentials>::ok({"fixture-id", "fixture-secret"}); }, server.serverUrl());
        QSignalSpy trades(&feed, &AlpacaIexFeed::trades_received);
        QSignalSpy quotes(&feed, &AlpacaIexFeed::quote_received);
        feed.set_symbols({"AAPL"}, {"AAPL"});
        QTRY_COMPARE(connections.size(), 1);
        auto* socket = server.nextPendingConnection();
        QSignalSpy outgoing(socket, &QWebSocket::textMessageReceived);
        socket->sendTextMessage(R"([{"T":"success","msg":"connected"}])");
        QTRY_COMPARE(outgoing.size(), 1);
        const auto auth = QJsonDocument::fromJson(outgoing.first().first().toString().toUtf8()).object();
        QCOMPARE(auth.value("action").toString(), "auth");
        QCOMPARE(auth.value("key").toString(), "fixture-id");
        socket->sendTextMessage(R"([{"T":"success","msg":"authenticated"}])");
        QTRY_COMPARE(outgoing.size(), 2);
        const auto subscription = QJsonDocument::fromJson(outgoing.last().first().toString().toUtf8()).object();
        QCOMPARE(subscription.value("action").toString(), "subscribe");
        QCOMPARE(subscription.value("trades").toArray().first().toString(), "AAPL");
        QCOMPARE(subscription.value("quotes").toArray().first().toString(), "AAPL");
        socket->sendTextMessage(R"([
            {"T":"t","S":"AAPL","i":41,"x":"V","p":189.21,"s":13,"t":"2026-12-08T15:30:15.123456789Z"},
            {"T":"t","S":"MSFT","i":42,"x":"V","p":405.2,"s":8,"t":"2026-12-08T15:30:15.2Z"},
            {"T":"q","S":"AAPL","bp":189.18,"bs":2,"ap":189.27,"as":5,"t":"2026-12-08T15:30:15.124Z"}])");
        QTRY_COMPARE(trades.size(), 1);
        QTRY_COMPARE(quotes.size(), 1);
        const auto prints = trades.first().at(1).value<QVector<fincept::trading::TradeData>>();
        QCOMPARE(prints.size(), 1);
        QCOMPARE(prints.first().symbol, "AAPL");
        QCOMPARE(prints.first().source, "alpaca-iex");
        QCOMPARE(prints.first().timestamp, 1796743815123LL);
        QCOMPARE(prints.first().amount, 13.0);
        QVERIFY(prints.first().side.isEmpty());
        const auto quote = quotes.first().at(1).value<fincept::trading::OrderBookData>();
        QCOMPARE(quote.source, "alpaca-iex");
        QCOMPARE(quote.depth, 1);
        QCOMPARE(quote.size_unit, "round_lots");
        QCOMPARE(quote.bids.size(), 1);
        QCOMPARE(quote.asks.size(), 1);
        QCOMPARE(quote.bids.first().second, 2.0);
        QCOMPARE(quote.asks.first().second, 5.0);
        socket->sendTextMessage(R"([
            {"T":"c","S":"AAPL","oi":41,"ci":43,"x":"V","op":189.21,"os":13,"cp":189.24,"cs":12,
             "t":"2026-12-08T15:30:16.123Z"},
            {"T":"x","S":"AAPL","i":43,"x":"V","p":189.24,"s":12,"a":"C","t":"2026-12-08T15:30:17.123Z"}])");
        QTRY_COMPARE_WITH_TIMEOUT(trades.size(), 2, 1000);
        const auto mutations = trades.last().at(1).value<QVector<fincept::trading::TradeData>>();
        QCOMPARE(mutations.size(), 2);
        QCOMPARE(mutations[0].replaces_id, prints[0].id);
        QVERIFY(mutations[0].id != prints[0].id);
        QCOMPARE(mutations[0].price, 189.24);
        QCOMPARE(mutations[0].amount, 12.0);
        QVERIFY(mutations[1].id.isEmpty());
        QCOMPARE(mutations[1].replaces_id, mutations[0].id);
        using fincept::ui::market::TradeEntry;
        using fincept::ui::market::amend_trade;
        const auto to_entry = [](const auto& print) -> TradeEntry {
            return {print.id, print.side, print.price, print.amount, print.timestamp};
        };
        QVector<TradeEntry> tape{to_entry(prints[0])};
        QVERIFY(amend_trade(tape, mutations[0].replaces_id, to_entry(mutations[0])));
        QCOMPARE(tape.size(), 1);
        QCOMPARE(tape[0].price, 189.24);
        QCOMPARE(tape[0].timestamp, prints[0].timestamp);
        QVERIFY(amend_trade(tape, mutations[1].replaces_id, to_entry(mutations[1])));
        QVERIFY(tape.isEmpty());
        QVERIFY(!amend_trade(tape, mutations[0].replaces_id, to_entry(mutations[0])));
        feed.set_symbols({"MSFT"}, {"AAPL"});
        QTRY_COMPARE(outgoing.size(), 4);
        const auto unsubscribe = QJsonDocument::fromJson(outgoing.at(2).first().toString().toUtf8()).object();
        QCOMPARE(unsubscribe.value("action").toString(), "unsubscribe");
        QCOMPARE(unsubscribe.value("trades").toArray().first().toString(), "AAPL");
        QVERIFY(unsubscribe.value("quotes").toArray().isEmpty());
        socket->deleteLater();
    }

    void only_matching_broker_key_pauses_standalone_stream() {
        QWebSocketServer server("Alpaca test", QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QSignalSpy connections(&server, &QWebSocketServer::newConnection);
        AlpacaIexFeed feed([] { return Result<IexCredentials>::ok({"market-key", "fixture-secret"}); },
                           server.serverUrl());
        QSignalSpy errors(&feed, &AlpacaIexFeed::stream_error);

        feed.set_broker_key_ids({"market-key"});
        feed.set_symbols({"AAPL"}, {});
        QCOMPARE(errors.size(), 1);
        QCOMPARE(connections.size(), 0);
        errors.clear();

        feed.set_broker_key_ids({"different-broker-key"});
        QTRY_COMPARE(connections.size(), 1);
        auto* socket = server.nextPendingConnection();
        QSignalSpy disconnected(socket, &QWebSocket::disconnected);
        QSignalSpy outgoing(socket, &QWebSocket::textMessageReceived);
        QSignalSpy trades(&feed, &AlpacaIexFeed::trades_received);
        socket->sendTextMessage(R"([{"T":"success","msg":"connected"}])");
        QTRY_COMPARE(outgoing.size(), 1);
        socket->sendTextMessage(R"([{"T":"success","msg":"authenticated"}])");
        QTRY_COMPARE(outgoing.size(), 2);

        feed.set_broker_key_ids({"another-broker-key"});
        socket->sendTextMessage(R"([{"T":"t","S":"AAPL","i":41,"x":"V","p":189.21,"s":13,"t":"2026-12-08T15:30:15.123Z"}])");
        QTRY_COMPARE(trades.size(), 1);
        QCOMPARE(disconnected.size(), 0);
        QCOMPARE(errors.size(), 0);

        feed.set_broker_key_ids({"market-key", "another-broker-key"});
        QTRY_COMPARE_WITH_TIMEOUT(disconnected.size(), 1, 1000);
        QCOMPARE(errors.size(), 1);
        QVERIFY(errors.last().first().toString().contains("Alpaca broker market data is active"));
        QCOMPARE(connections.size(), 1);
        socket->deleteLater();

        feed.set_broker_key_ids({"another-broker-key"});
        QTRY_COMPARE(connections.size(), 2);
        server.nextPendingConnection()->deleteLater();
    }

    void historical_session_requests_iex_and_preserves_trade_order() {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const QUrl endpoint(QString("http://127.0.0.1:%1").arg(server.serverPort()));
        AlpacaIexFeed feed([] { return Result<IexCredentials>::ok({"fixture-id", "fixture-secret"}); }, QUrl(), endpoint);
        QByteArray request_bytes;
        connect(&server, &QTcpServer::newConnection, this, [&] {
            auto* socket = server.nextPendingConnection();
            const auto answer = [&, socket] {
                request_bytes += socket->readAll();
                if (!request_bytes.contains("\r\n\r\n"))
                    return;
                const QByteArray payload = R"({"symbol":"AAPL","trades":[
                    {"i":12,"x":"V","p":189.27,"s":10,"t":"2026-12-08T16:02:01.100Z"},
                    {"i":11,"x":"V","p":189.26,"s":75,"t":"2026-12-08T16:01:01.991Z"}],"next_page_token":"older-token=="})";
                socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " +
                              QByteArray::number(payload.size()) + "\r\n\r\n" + payload);
                socket->disconnectFromHost();
            };
            connect(socket, &QTcpSocket::readyRead, this, answer);
            answer();
        });
        feed.set_broker_key_ids({"fixture-id"});
        QVector<fincept::trading::TradeData> prints;
        QString failure;
        QString next_page;
        bool finished = false;
        feed.history("AAPL", QDateTime::fromString("2026-12-08T05:00:00Z", Qt::ISODate),
                     QDateTime::fromString("2026-12-09T05:00:00Z", Qt::ISODate), 80, "previous+token==", this,
                     [&](auto trades, auto token, auto error) {
                         prints = trades;
                         failure = error;
                         next_page = token;
                         finished = true;
                     });
        QTRY_VERIFY(finished);
        QVERIFY(failure.isEmpty());
        QVERIFY(request_bytes.startsWith("GET /v2/stocks/AAPL/trades?feed=iex"));
        QVERIFY(request_bytes.contains("sort=desc&limit=80&page_token=previous%2Btoken%3D%3D"));
        QCOMPARE(next_page, "older-token==");
        QVERIFY(request_bytes.toLower().contains("apca-api-key-id: fixture-id"));
        QCOMPARE(prints.size(), 2);
        QCOMPARE(prints.first().price, 189.27);
        QCOMPARE(prints.last().amount, 75.0);
        QCOMPARE(prints.first().source, "alpaca-iex");
    }

    void missing_credentials_publish_error_without_connecting() {
        QWebSocketServer server("Alpaca test", QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QSignalSpy connections(&server, &QWebSocketServer::newConnection);
        AlpacaIexFeed feed([] { return Result<IexCredentials>::err("Missing Alpaca key"); }, server.serverUrl());
        QSignalSpy errors(&feed, &AlpacaIexFeed::stream_error);
        feed.set_symbols({"AAPL"}, {"AAPL"});
        QCOMPARE(errors.size(), 1);
        QCOMPARE(errors.first().first().toString(), "Missing Alpaca key");
        QCOMPARE(connections.size(), 0);
    }
};

QTEST_GUILESS_MAIN(AlpacaIexFeedTest)
#include "tst_AlpacaIexFeed.moc"
