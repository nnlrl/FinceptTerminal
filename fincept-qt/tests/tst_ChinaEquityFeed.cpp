#include "services/equity_market_data/ChinaEquityFeed.h"

#include <QTest>
#include <QTranslator>
#include <QTimeZone>

using namespace fincept::services::equity;

class ChinaEquityFeedTest : public QObject {
    Q_OBJECT
  private slots:
    void localized_market_depth_and_trade_granularity() {
        QTranslator translator;
        QVERIFY(translator.load(FINCEPT_ZH_QM));
        QVERIFY(QCoreApplication::installTranslator(&translator));
        const auto trades = china_equity_label(ChinaEquityChannel::Trades);
        QVERIFY(trades.contains("分笔成交"));
        QVERIFY(trades.contains("5 秒"));
        QVERIFY(trades.contains("上海时间"));
        QVERIFY(trades.contains("手"));
        const auto book = china_equity_label(ChinaEquityChannel::Book);
        QVERIFY(book.contains("五档盘口"));
        QVERIFY(book.contains("3 秒"));
        QVERIFY(book.contains("手"));
        QVERIFY(china_equity_session_status("830799.BJ", {}).contains("北交所"));
        QVERIFY(QString::fromStdString(parse_eastmoney_trades("{}", "000001.SZ").error()).contains("分笔成交"));
        QCoreApplication::removeTranslator(&translator);
        QVERIFY(china_equity_label(ChinaEquityChannel::Trades).contains("Split trades"));
    }

    void shenzhen_tencent_snapshot() {
        constexpr auto response = R"(v_sz000001="51~Name~000001~12.09~12.08~12.05~1126803~556444~570358~12.08~923~12.07~3151~12.06~1664~12.05~2154~12.04~1522~12.09~4382~12.10~3163~12.11~5008~12.12~9148~12.13~5806~~20261210160600";)";
        const auto result = parse_tencent_book(response, "000001.SZ");
        QVERIFY(result.is_ok());
        const auto& snapshot = result.value();
        QCOMPARE(snapshot.book.depth, 5);
        QCOMPARE(snapshot.book.bids.size(), 5);
        QCOMPARE(snapshot.book.asks.size(), 5);
        QCOMPARE(snapshot.book.bids[0].first, 12.08);
        QCOMPARE(snapshot.book.asks[0].first, 12.09);
        QCOMPARE(snapshot.book.bids[0].second, 923.0);
        QCOMPARE(snapshot.book.size_unit, "lots");
        QVERIFY(china_live_book(snapshot, snapshot.exchange_timestamp.addSecs(3)).is_ok());
        QVERIFY(china_live_book(snapshot, snapshot.exchange_timestamp.addDays(1)).is_err());
        QVERIFY(parse_tencent_book(response, "600519.SS").is_err());
        QVERIFY(parse_tencent_book("v_sz000001=\"51~Name~000001\";", "000001.SZ").is_err());
    }

    void active_session_only() {
        const QTimeZone sh("Asia/Shanghai");
        for (const auto symbol : {"600519.SS", "000001.SZ"}) {
            QVERIFY(china_equity_session_open(symbol, QDateTime(QDate(2026, 12, 10), QTime(9, 30), sh)));
            QVERIFY(china_equity_session_open(symbol, QDateTime(QDate(2026, 12, 10), QTime(13, 0), sh)));
            QVERIFY(!china_equity_session_open(symbol, QDateTime(QDate(2026, 12, 10), QTime(9, 25), sh)));
            QVERIFY(!china_equity_session_open(symbol, QDateTime(QDate(2026, 12, 10), QTime(12, 0), sh)));
            QVERIFY(!china_equity_session_open(symbol, QDateTime(QDate(2026, 12, 10), QTime(15, 0), sh)));
            QVERIFY(!china_equity_session_open(symbol, QDateTime(QDate(2026, 12, 12), QTime(10, 0), sh)));
            QVERIFY(!china_equity_session_open(symbol, QDateTime(QDate(2026, 10, 1), QTime(10, 0), sh)));
        }
    }

    void china_equity_routing() {
        QCOMPARE(china_equity_symbol(" sh.600519 "), "600519.SS");
        QCOMPARE(china_equity_symbol("SZSE:000001"), "000001.SZ");
        QCOMPARE(china_equity_symbol("688981.SH"), "688981.SS");
        QVERIFY(china_equity_symbol("000001.SS").isEmpty());
        QVERIFY(china_equity_symbol("830799.BJ").isEmpty());
        QVERIFY(china_equity_symbol("AAPL").isEmpty());
        QVERIFY(china_equity_symbol("000001").isEmpty());
    }

    void production_endpoints() {
        if (!qEnvironmentVariableIsSet("FINCEPT_PROBE_CN_FEED"))
            QSKIP("Opt-in network connectivity check");
        ChinaEquityFeed feed;
        bool eastmoney_done = false;
        bool tencent_done = false;
        bool eastmoney_ok = false;
        bool tencent_ok = false;
        feed.request_recent_trades("000001.SZ", [&](auto result) {
            eastmoney_done = true;
            eastmoney_ok = result.is_ok() && !result.value().trades.isEmpty();
            if (eastmoney_ok)
                qInfo() << "Eastmoney rows" << result.value().trades.size()
                        << result.value().trades.first().exchange_time << result.value().trades.last().exchange_time;
            else if (result.is_err())
                qWarning() << "Eastmoney:" << result.error().c_str();
        });
        feed.request_order_book("000001.SZ", [&](auto result) {
            tencent_done = true;
            tencent_ok = result.is_ok() && result.value().book.bids.size() == 5 && result.value().book.asks.size() == 5;
            if (result.is_ok())
                qInfo() << "Tencent" << result.value().exchange_timestamp << result.value().book.bids.size()
                        << result.value().book.asks.size();
            else
                qWarning() << "Tencent:" << result.error().c_str();
        });
        QTRY_VERIFY_WITH_TIMEOUT(eastmoney_done && tencent_done, 8000);
        QVERIFY(eastmoney_ok);
        QVERIFY(tencent_ok);
    }

    void eastmoney_snapshot() {
        const auto result = parse_eastmoney_trades(
            R"({"rc":0,"data":{"code":"000001","market":0,"details":["10:12:02,12.08,6312,15,2","10:12:02,12.08,6312,15,2"]}})",
            "000001.SZ");
        QVERIFY(result.is_ok());
        QCOMPARE(result.value().trades.size(), 2);
        QCOMPARE(result.value().trades[0].lots, 6312.0);
        QCOMPARE(result.value().trades[0].side, "buy");
        QVERIFY(!result.value().observed_at.isValid());
        const QDateTime now(QDate(2026, 12, 10), QTime(10, 12, 5), QTimeZone("Asia/Shanghai"));
        const auto observed_at = now.toUTC();
        const auto live = china_live_trades(result.value(), observed_at);
        QVERIFY(live.is_ok());
        QCOMPARE(live.value().trades.size(), 2);
        QCOMPARE(live.value().trades.last().exchange_time, QTime(10, 12, 2));
        QCOMPARE(live.value().observed_at, observed_at);
        QVERIFY(china_live_trades(result.value(), now.addSecs(120)).is_ok());
        QVERIFY(china_live_trades(result.value(), now.addSecs(3 * 3600)).is_ok());
        QVERIFY(china_live_trades(result.value(), now.addSecs(-120)).is_err());
    }
};

QTEST_GUILESS_MAIN(ChinaEquityFeedTest)
#include "tst_ChinaEquityFeed.moc"
