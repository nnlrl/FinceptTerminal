// Manually verify at 1440x960 and 1024x768 with default and larger fonts in both builds.
// Open AAPL, inspect Overview, Analysis, Analyst, Technicals, Options, Ownership, Peers,
// Sentiment and Valuation. Check period selection, chart legends, metric abbreviations,
// raw firm names and headlines, empty data and retries. Run both DCF methods and compare
// the same inputs, currencies, units, market quote and per-share outputs after restart.
#include "screens/equity_research/EquityResearchFormat.h"
#include "services/equity/EquityValuationModels.h"
#include "services/equity/TechnicalIndicators.h"

#include <QTranslator>
#include <QtTest>

namespace val = fincept::services::equity::valuation;

class TestEquityLanguage : public QObject {
    Q_OBJECT

  private slots:
    void dcf_validates_in_chinese_without_changing_cash_flows() {
        val::DcfInputs in;
        in.fcf = 100e6;
        in.shares = 10e6;
        in.discount = 0.10;
        in.years = 1;
        const auto english = val::dcf(in);
        QVERIFY(english.ok);
        QCOMPARE(english.per_share, 100.0); // Flat perpetuity, 100M / 10% / 10M shares.

        QTranslator zh;
        QVERIFY(zh.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh));
        const auto chinese = val::dcf(in);
        QCOMPARE(chinese.per_share, english.per_share);
        QCOMPARE(chinese.present_value, english.present_value);
        in.terminal_growth = in.discount;
        QCOMPARE(val::dcf(in).error, QStringLiteral("折现率必须高于永续增长率。"));
        QVERIFY(qApp->removeTranslator(&zh));
        QCOMPARE(val::dcf(in).error, QStringLiteral("The discount rate must exceed terminal growth."));
    }

    void sector_and_recommendation_names_are_display_only() {
        namespace fmt = fincept::screens::equity_fmt;
        QTranslator zh;
        QVERIFY(zh.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh));
        QCOMPARE(fmt::recommendation("strong_buy").text, QStringLiteral("强烈买入"));
        QCOMPARE(fmt::recommendation("strong_buy").tone, 1);
        QCOMPARE(fmt::recommendation("underperform").tone, -1);
        QCOMPARE(fmt::classification("Technology"), QStringLiteral("科技"));
        QCOMPARE(fmt::classification("Consumer Electronics"), QStringLiteral("消费电子"));
        QCOMPARE(fmt::classification("Unlisted Industry"), QStringLiteral("Unlisted Industry"));
        QVERIFY(qApp->removeTranslator(&zh));
        QCOMPARE(fmt::classification("Technology"), QStringLiteral("Technology"));
        QCOMPARE(fmt::recommendation("strong_buy").text, QStringLiteral("STRONG BUY"));
    }

    void missing_indicator_columns_keep_their_field_keys() {
        namespace tech = fincept::services::equity::technicals;
        QTranslator zh;
        QVERIFY(zh.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh));
        const QJsonArray bars{QJsonObject{{"close", 123.45}}};
        const auto obv = tech::compute_single(bars, "OBV", 14);
        QVERIFY(!obv.ok);
        QCOMPARE(obv.error, QStringLiteral("计算 OBV 需要价格数据中的 volume 列"));
        QCOMPARE(tech::compute_single(bars, "SMA", 14).error, QStringLiteral("SMA(14) 至少需要 14 根 K 线，当前仅有 1 根"));
        QVERIFY(qApp->removeTranslator(&zh));
        QCOMPARE(tech::compute_single(bars, "OBV", 14).error,
                 QStringLiteral("OBV needs a volume column in the price data"));
    }

    void research_tabs_and_dynamic_labels_use_the_display_context() {
        QTranslator zh;
        QVERIFY(zh.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh));

        QCOMPARE(QCoreApplication::translate("fincept::screens::EquityResearchScreen", "Valuation"),
                 QStringLiteral("估值"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::EquityValuationTab", "TERMINAL GROWTH"),
                 QStringLiteral("永续增长率"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::EquityAnalystTab", "PRICE TARGETS"),
                 QStringLiteral("目标价"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::EquityAnalysisTab", "%n analyst(s)", nullptr, 7),
                 QStringLiteral("7 位分析师"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::EquityOptionsTab", "Call IV"),
                 QStringLiteral("看涨期权 IV"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::EquityOwnershipTab", "%1 · %2 sh").arg("3", "150"),
                 QStringLiteral("3 · 150 股"));
        QCOMPARE(QCoreApplication::translate("EquityPeersTab", "CURRENT"), QStringLiteral("流动比率"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::EquityTechnicalsTab", "SELL"),
                 QStringLiteral("卖出"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::EquitySentimentTab", "BULLISH"),
                 QStringLiteral("看涨"));
        QCOMPARE(QCoreApplication::translate("EquityResearchFormat", "Quoted in %1 (1/%2 %3)").arg("GBp", "100", "GBP"),
                 QStringLiteral("报价币种 GBp（1/100 GBP）"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::EquityOverviewTab", "Dividend %1 · ex-date %2")
                     .arg("$0.25", "2026-05-11"),
                 QStringLiteral("股息 $0.25 · 除息日 2026-05-11"));
    }
};

QTEST_GUILESS_MAIN(TestEquityLanguage)
#include "tst_equity_language.moc"
