#include "screens/crypto_trading/CryptoChartPanelLogic.h"

#include <QtTest>

using fincept::screens::crypto::chart_logic::kline_timestamp_seconds;
using fincept::screens::crypto::chart_logic::kTimeframeLabels;
using fincept::screens::crypto::chart_logic::chart_request_is_current;
using fincept::screens::crypto::chart_logic::chart_response_is_current;
using fincept::screens::crypto::chart_logic::merge_live_candles;
using fincept::screens::crypto::chart_logic::timeframe_label;
using fincept::screens::crypto::chart_logic::valid_candle;
using fincept::screens::crypto::chart_logic::ws_message_is_current;
using fincept::trading::Candle;

namespace {

Candle candle(qint64 timestamp, double close) {
    return {timestamp, close - 1.0, close + 2.0, close - 2.0, close, 10.0};
}

} // namespace

class CryptoChartPanelLogicTest : public QObject {
    Q_OBJECT

  private slots:
    void validates_ohlcv_shape() {
        QVERIFY(valid_candle(candle(1'700'000'000'000, 100.0)));

        auto bad_time = candle(0, 100.0);
        QVERIFY(!valid_candle(bad_time));

        auto bad_low = candle(1'700'000'000'000, 100.0);
        bad_low.low = bad_low.high + 1.0;
        QVERIFY(!valid_candle(bad_low));

        auto bad_open = candle(1'700'000'000'000, 100.0);
        bad_open.open = bad_open.high + 1.0;
        QVERIFY(!valid_candle(bad_open));
    }

    void converts_crypto_milliseconds_to_kline_seconds() {
        QCOMPARE(kline_timestamp_seconds(candle(1'700'000'123'456, 100.0)), qint64(1'700'000'123));
    }

    void preserves_crypto_timeframe_cycle() {
        const QStringList expected = {QStringLiteral("1m"), QStringLiteral("5m"), QStringLiteral("15m"),
                                      QStringLiteral("1h"), QStringLiteral("4h"), QStringLiteral("1d")};
        QCOMPARE(static_cast<int>(kTimeframeLabels.size()), expected.size());
        for (int i = 0; i < expected.size(); ++i)
            QCOMPARE(QString::fromLatin1(timeframe_label(i)), expected[i]);
        QCOMPARE(QString::fromLatin1(timeframe_label(-1)), QString());
        QCOMPARE(QString::fromLatin1(timeframe_label(expected.size())), QString());
    }

    void rejects_stale_history_responses_after_fast_switch() {
        QVERIFY(chart_request_is_current(QStringLiteral("BTC/USDT"), QStringLiteral("kraken"), QStringLiteral("1h"),
                                         QStringLiteral("BTC/USDT"), QStringLiteral("kraken"), QStringLiteral("1h")));
        QVERIFY(!chart_request_is_current(QStringLiteral("BTC/USDT"), QStringLiteral("kraken"), QStringLiteral("5m"),
                                          QStringLiteral("BTC/USDT"), QStringLiteral("kraken"), QStringLiteral("1h")));
        QVERIFY(!chart_request_is_current(QStringLiteral("ETH/USDT"), QStringLiteral("kraken"), QStringLiteral("1h"),
                                          QStringLiteral("BTC/USDT"), QStringLiteral("kraken"), QStringLiteral("1h")));
        QVERIFY(!chart_request_is_current(QStringLiteral("BTC/USDT"), QStringLiteral("bybit"), QStringLiteral("1h"),
                                          QStringLiteral("BTC/USDT"), QStringLiteral("kraken"), QStringLiteral("1h")));
    }

    void rejects_first_a_response_after_a_b_a_switch() {
        const auto selected_symbol = QStringLiteral("BTC/USDT");
        const auto selected_exchange = QStringLiteral("kraken");
        const auto selected_timeframe = QStringLiteral("1h");

        // A(gen 1) starts, B(gen 2) is requested, then A(gen 3) is requested
        // again while the single-flight worker is still busy. The first A is
        // visually current but must still be discarded by generation.
        QVERIFY(!chart_response_is_current(1, 3, selected_symbol, selected_exchange, selected_timeframe,
                                           selected_symbol, selected_exchange, selected_timeframe));
        QVERIFY(!chart_response_is_current(2, 3, selected_symbol, selected_exchange, selected_timeframe,
                                           selected_symbol, selected_exchange, QStringLiteral("5m")));
        QVERIFY(chart_response_is_current(3, 3, selected_symbol, selected_exchange, selected_timeframe,
                                         selected_symbol, selected_exchange, selected_timeframe));
    }

    void rejects_delayed_ws_message_from_old_subscription() {
        QVERIFY(!ws_message_is_current(7, 8));
        QVERIFY(ws_message_is_current(8, 8));
    }

    void updates_forming_bar_and_appends_new_bar() {
        QVector<Candle> current{candle(1'000, 100.0)};
        const Candle updated = candle(1'000, 101.0);
        const Candle next = candle(2'000, 102.0);

        const auto plan = merge_live_candles(current, {updated, next});

        QCOMPARE(current.size(), 2);
        QCOMPARE(current[0].close, 101.0);
        QCOMPARE(current[1].timestamp, qint64(2'000));
        QCOMPARE(plan.accepted.size(), 2);
        QVERIFY(!plan.rebuild);
    }

    void ignores_delayed_older_bar() {
        QVector<Candle> current{candle(1'000, 100.0), candle(2'000, 102.0)};
        const auto plan = merge_live_candles(current, {candle(1'000, 99.0)});

        QCOMPARE(current.size(), 2);
        QCOMPARE(current[0].close, 100.0);
        QCOMPARE(current[1].close, 102.0);
        QVERIFY(plan.accepted.isEmpty());
    }

    void trims_long_live_buffer_and_requests_rebuild() {
        QVector<Candle> current;
        for (qint64 i = 1; i <= 240; ++i)
            current.append(candle(i * 1'000, static_cast<double>(i)));

        const auto plan = merge_live_candles(current, {candle(241'000, 241.0)});

        QCOMPARE(current.size(), 120);
        QCOMPARE(current.first().timestamp, qint64(122'000));
        QCOMPARE(current.last().timestamp, qint64(241'000));
        QVERIFY(plan.rebuild);
    }
};

QTEST_MAIN(CryptoChartPanelLogicTest)
#include "tst_crypto_chart_panel_logic.moc"
