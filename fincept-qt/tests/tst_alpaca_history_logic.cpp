#include "trading/brokers/alpaca/AlpacaHistoryLogic.h"

#include <QtTest>

using fincept::trading::BrokerCandle;

class AlpacaHistoryLogicTest : public QObject {
    Q_OBJECT
  private slots:
    void bounded_history_requests_newest_page() {
        QCOMPARE(QByteArray(fincept::trading::alpaca_history::kHistorySort), QByteArray("desc"));
    }

    void response_is_normalized_for_chart_append() {
        QVector<BrokerCandle> candles;
        for (const qint64 ts : {300LL, 100LL, 200LL}) {
            BrokerCandle candle;
            candle.timestamp = ts;
            candles.append(candle);
        }

        fincept::trading::alpaca_history::normalize_chronological(candles);

        QCOMPARE(candles.size(), 3);
        QCOMPARE(candles[0].timestamp, 100LL);
        QCOMPARE(candles[1].timestamp, 200LL);
        QCOMPARE(candles[2].timestamp, 300LL);
    }
};

QTEST_MAIN(AlpacaHistoryLogicTest)
#include "tst_alpaca_history_logic.moc"
