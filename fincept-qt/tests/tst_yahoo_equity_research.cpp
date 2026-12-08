#include "no_auth/data_sources/providers/YahooEquityResearch.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QtTest/QtTest>

using fincept::no_auth::data_sources::yahoo_equity_envelope;

class TestYahooEquityResearch : public QObject {
    Q_OBJECT

  private slots:
    void derives_option_fields_and_paginates_strike_pairs() {
        // One year to 16:00 New York on expiration. The at-the-money call with
        // 20% IV and 4% risk-free rate costs 9.925053717274434 (BSM reference).
        const auto data = QJsonDocument::fromJson(R"({
            "success": true,
            "data": {
                "expiration":"2027-12-06",
                "underlying":{"price":100,"last_trade_time":"2026-12-06T21:00:00Z"},
                "contracts":[
                    {"contract":"outside","strike":120,"type":"call"},
                    {"contract":"at-put","strike":100,"type":"put","bid":0,"ask":1},
                    {"contract":"at-call","strike":100,"type":"call","bid":9.8,"ask":10.050107434548868},
                    {"contract":"near-put","strike":105,"type":"put"},
                    {"contract":"below-call","strike":95,"type":"call"},
                    {"contract":"below-put","strike":95,"type":"put"},
                    {"contract":"near-call","strike":105,"type":"call"},
                    {"contract":"outside-low","strike":90,"type":"put"}
                ]
            }
        })");
        const auto now = QDateTime::fromString("2026-12-06T21:00:00Z", Qt::ISODate);
        const QString key = "/data/options/TEST/chain?strikes_around_atm=1&page_size=2&page=";
        const auto answer = yahoo_equity_envelope(data, "options", key + "2", now).object();
        QVERIFY(answer.value("success").toBool());
        const auto meta = answer.value("meta").toObject();
        QCOMPARE(meta.value("source_time").toString(), QStringLiteral("2026-12-06T21:00:00Z"));
        const auto pagination = meta.value("pagination").toObject();
        QCOMPARE(pagination.value("total").toInt(), 6);
        QCOMPARE(pagination.value("total_pages").toInt(), 3);
        QVERIFY(pagination.value("has_more").toBool());
        const auto payload = answer.value("data").toObject();
        QVERIFY(payload.value("greeks_available").toBool());
        const auto contracts = payload.value("contracts").toArray();
        QCOMPARE(contracts.size(), 2);
        const auto call = contracts[0].toObject();
        const auto put = contracts[1].toObject();
        QCOMPARE(call.value("contract").toString(), QStringLiteral("at-call"));
        QCOMPARE(call.value("dte").toInt(), 365);
        QCOMPARE(call.value("in_the_money").toBool(true), false);
        QVERIFY(qAbs(call.value("mid").toDouble() - 9.925053717274434) < 1e-10);
        QVERIFY(qAbs(call.value("iv").toDouble() - 0.20) < 1e-10);
        QVERIFY(qAbs(call.value("delta").toDouble() - 0.6179114222) < 1e-9);
        QVERIFY(qAbs(call.value("gamma").toDouble() - 0.0190693908) < 1e-9);
        QVERIFY(qAbs(call.value("theta").toDouble() - (-0.0161329361)) < 1e-9);
        QVERIFY(qAbs(call.value("vega").toDouble() - 0.3813878155) < 1e-9);
        QVERIFY(qAbs(call.value("rho").toDouble() - 0.5186608850) < 1e-9);
        QCOMPARE(put.value("contract").toString(), QStringLiteral("at-put"));
        QVERIFY(put.value("mid").isNull());
        QVERIFY(put.value("iv").isNull());

        const auto last = yahoo_equity_envelope(data, "options", key + "3", now).object();
        const auto last_contracts = last.value("data").toObject().value("contracts").toArray();
        QCOMPARE(last_contracts[1].toObject().value("in_the_money").toBool(), true);
        QVERIFY(!last.value("meta").toObject().value("pagination").toObject().value("has_more").toBool());
    }

    void option_uses_treasury_zero_rate_at_its_maturity() {
        const auto response = QJsonDocument::fromJson(R"({
            "success":true,"data":{"expiration":"2027-12-06",
                "underlying":{"price":100,"last_trade_time":"2026-12-06T21:00:00Z"},
                "contracts":[{"contract":"test","strike":100,"type":"call","iv":0.20}]}
        })");
        const auto now = QDateTime::fromString("2026-12-06T21:00:00Z", Qt::ISODate);
        const fincept::services::options::rates::ZeroCurve curve{{0.5, 1.5}, {0.01, 0.05}};
        const auto answer = yahoo_equity_envelope(response, "options", {}, now, curve).object();
        const auto call = answer.value("data").toObject().value("contracts").toArray().first().toObject();
        // The interpolated 3% continuous annual rate gives a BSM call price of 9.413403383853016.
        QVERIFY(qAbs(call.value("theo").toDouble() - 9.413403383853016) < 1e-9);
    }

    void preserves_upstream_failure_and_missing_quote() {
        const auto now = QDateTime::fromString("2026-12-06T21:00:00Z", Qt::ISODate);
        const auto rejected = QJsonDocument::fromJson(R"({"success":false,"message":"rate limited"})");
        const auto error = yahoo_equity_envelope(rejected, "analyst", {}, now).object();
        QCOMPARE(error.value("code").toString(), QStringLiteral("source_error"));
        QCOMPARE(error.value("message").toString(), QStringLiteral("rate limited"));

        const auto data = QJsonDocument::fromJson(R"({
            "success":true,"data":{"expiration":"2026-12-07","contracts":[
                 {"contract":"test","strike":100,"type":"call","bid":3,"ask":2,"iv":0.00001}
            ]}
        })");
        const auto answer = yahoo_equity_envelope(data, "options", {}, now).object().value("data").toObject();
        const auto quote = answer.value("contracts").toArray().first().toObject();
        QVERIFY(!answer.value("greeks_available").toBool());
        QVERIFY(quote.value("in_the_money").isNull());
        QVERIFY(quote.value("mid").isNull());
        QVERIFY(quote.value("iv").isNull());
        QCOMPARE(quote.value("dte").toInt(), 1);
    }
};

QTEST_GUILESS_MAIN(TestYahooEquityResearch)
#include "tst_yahoo_equity_research.moc"
