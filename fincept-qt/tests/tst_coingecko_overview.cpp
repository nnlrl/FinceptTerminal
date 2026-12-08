#include "no_auth/data_sources/providers/CoinGeckoOverview.h"
#include "services/fincept_data/FinceptDataParse.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QtTest>

using namespace fincept::no_auth::data_sources;
using fincept::services::fincept_data::parse_envelope;

// Recorded December 6, 2026 from /api/v3/global and /api/v3/search/trending.
// The trending fixture keeps the response order and fields consumed by Dashboard.
class TestCoinGeckoOverview : public QObject {
    Q_OBJECT

  private slots:
    void recorded_global_market_reaches_dashboard() {
        QFile file(QFINDTESTDATA("data/coingecko/global-20261206.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto response = QJsonDocument::fromJson(file.readAll());
        const auto result = parse_envelope(coingecko_overview_envelope(CoinGeckoDataset::Global, response));
        QVERIFY(result.ok());
        QCOMPARE(result.data.value("total_market_cap_usd").toDouble(), 1676521128604.0579);
        QCOMPARE(result.data.value("total_volume_usd").toDouble(), 135964392320.47296);
        QCOMPARE(result.data.value("market_cap_change_percentage_24h_usd").toDouble(), -1.211155685648551);
        const auto dominance = result.data.value("market_cap_percentage").toObject();
        QCOMPARE(dominance.value("btc").toDouble(), 54.384828745140936);
        QCOMPARE(dominance.value("eth").toDouble(), 10.2893972940895);
        QCOMPARE(result.meta.as_of.toString(Qt::ISODate), QStringLiteral("2026-12-06T12:28:46Z"));
    }

    void recorded_trending_coins_reach_dashboard_in_provider_order() {
        QFile file(QFINDTESTDATA("data/coingecko/trending-20261206.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto response = QJsonDocument::fromJson(file.readAll());
        const auto result = parse_envelope(coingecko_overview_envelope(CoinGeckoDataset::Trending, response));
        QVERIFY(result.ok());
        const auto coins = result.data.value("coins").toArray();
        QCOMPARE(coins.size(), 15);
        const auto first = coins.at(0).toObject();
        QCOMPARE(first.value("name").toString(), QStringLiteral("Starknet"));
        QCOMPARE(first.value("symbol").toString(), QStringLiteral("STRK"));
        QCOMPARE(first.value("market_cap_rank").toInt(), 88);
        QCOMPARE(coins.at(1).toObject().value("symbol").toString(), QStringLiteral("BTC"));
        QVERIFY(!result.meta.as_of.isValid());
    }
};

QTEST_GUILESS_MAIN(TestCoinGeckoOverview)
#include "tst_coingecko_overview.moc"
