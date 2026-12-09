#include "no_auth/data_sources/providers/CboeVixSettlement.h"

#include <QFile>
#include <QJsonArray>
#include <QtTest>

using fincept::no_auth::data_sources::parse_cboe_vix_settlement;

class TestCboeVixSettlement : public QObject {
    Q_OBJECT
  private slots:
    void recorded_curve() {
        QFile csv(QFINDTESTDATA("data/volatility/vix-20261203.csv"));
        QVERIFY(csv.open(QIODevice::ReadOnly));
        const auto result = parse_cboe_vix_settlement(csv.readAll(), QDate(2026, 12, 3));
        QVERIFY(result.is_ok());
        const auto data = result.value();
        QCOMPARE(data.value("settlement_date").toString(), QStringLiteral("2026-12-03"));
        const auto contracts = data.value("contracts").toArray();
        QCOMPARE(contracts.size(), 14); // VX only, excluding VXM and other products.
        const auto week = contracts.at(0).toObject();
        QCOMPARE(week.value("symbol").toString(), QStringLiteral("VX49/Z6"));
        QCOMPARE(week.value("days_to_expiration").toInt(), 6);
        QVERIFY(week.value("weekly").toBool());
        const auto front = contracts.at(1).toObject();
        QCOMPARE(front.value("symbol").toString(), QStringLiteral("VX/Z6"));
        QCOMPARE(front.value("days_to_expiration").toInt(), 13);
        QVERIFY(!front.value("weekly").toBool());
        QCOMPARE(front.value("settlement").toDouble(), 19.0638);
        QCOMPARE(data.value("structure").toString(), QStringLiteral("contango"));
        QVERIFY(qAbs(data.value("front_to_second_month_pct").toDouble() - 4.47235) < 0.0001);
    }

    void recorded_no_settlement() {
        QFile csv(QFINDTESTDATA("data/volatility/vix-20261205.csv"));
        QVERIFY(csv.open(QIODevice::ReadOnly));
        const auto result = parse_cboe_vix_settlement(csv.readAll(), QDate(2026, 12, 5));
        QVERIFY(result.is_ok());
        QVERIFY(result.value().isEmpty());
    }

    void sorts_monthly_contracts_and_reports_backwardation() {
        const auto result = parse_cboe_vix_settlement(
            "Product,Symbol,Expiration Date,Price\n"
            "VX,VX/F7,2027-01-20,20\n"
            "VX,VX49/Z6,2026-12-09,50\n"
            "VX,VX/Z6,2026-12-16,25\n", QDate(2026, 12, 3));
        QVERIFY(result.is_ok());
        const auto data = result.value();
        QCOMPARE(data.value("structure").toString(), QStringLiteral("backwardation"));
        QCOMPARE(data.value("front_to_second_month_pct").toDouble(), -20.0);
    }

    void rejects_non_csv_response_and_invalid_active_vx_price() {
        const QDate date(2026, 12, 3);
        QVERIFY(parse_cboe_vix_settlement("<html>blocked</html>", date).is_err());
        QVERIFY(parse_cboe_vix_settlement("Product,Symbol,Expiration Date,Price\nVX,VX/Z6,2026-12-16,N/A\n", date)
                    .is_err());
    }
};

QTEST_GUILESS_MAIN(TestCboeVixSettlement)
#include "tst_cboe_vix_settlement.moc"
