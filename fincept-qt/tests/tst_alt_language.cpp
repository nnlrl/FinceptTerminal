// Terminal check: visit all ten categories at 1440x960 and 1024x768 with normal and enlarged text.
// Change a method, then language. Check the selected analyzer, rating, currency and values survive.
// Clear the monthly-return grid, run, then restore the sample and retry. Verify the error clears.
#include "screens/alt_investments/AltResultLabels.h"
#include <QComboBox>
#include <QTranslator>
#include <QtTest>

namespace alt = fincept::screens::alt;

class TestAltLanguage : public QObject {
    Q_OBJECT
    QTranslator zh_;

  private slots:
    void initTestCase() {
        QVERIFY(zh_.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh_));
    }

    void cash_flow_paste_preserves_codes_and_respects_fee_support() {
        for (bool allow_fee : {false, true}) {
            QCOMPARE(alt::cash_flow_kind("出资缴款", allow_fee), "call");
            QCOMPARE(alt::cash_flow_kind("分配", allow_fee), "distribution");
            QCOMPARE(alt::cash_flow_kind("净值（NAV）", allow_fee), "nav");
            QCOMPARE(alt::cash_flow_kind("Paid-in ", allow_fee), "call");
        }
        QVERIFY(alt::cash_flow_kind("费用", false).isEmpty());
        QCOMPARE(alt::cash_flow_kind("费用", true), "fee");
        QCOMPARE(alt::cash_flow_kind("Management fee", true), "fee");
    }

    void analyzer_directory_and_workbenches() {
        QCOMPARE(QCoreApplication::translate("AltInvestmentsScreen", "Bonds & Fixed Income"),
                 QStringLiteral("债券与固定收益"));
        QCOMPARE(QCoreApplication::translate("AltInvestmentsScreen", "COUPON RATE (%)"), QStringLiteral("票面利率 (%)"));
        QCOMPARE(QCoreApplication::translate("AltAllocation", "Listed -20%, 25% of unfunded called"),
                 QStringLiteral("上市资产下跌 20%，催缴未出资额的 25%"));
        QCOMPARE(QCoreApplication::translate("AltDueDiligence", "Open"), QStringLiteral("待处理"));
    }

    void high_yield_result_and_retry_message() {
        QCOMPARE(alt::metric_label("yield_to_maturity"), QStringLiteral("到期收益率"));
        QCOMPARE(alt::analyzer_text("Wide"), QStringLiteral("偏宽"));
        const auto message = QCoreApplication::translate(
            "fincept::screens::AltInvestmentsScreen",
            "Enter at least 12 monthly returns, oldest first - %1 usable rows were entered.");
        QCOMPARE(message.arg(3), QStringLiteral("请按时间先后输入至少 12 个月的收益率，当前有 3 行有效数据。"));
    }

    void display_keeps_the_raw_response_and_unknown_fields() {
        const QJsonObject raw{{"yield_to_maturity", 0.09743589743589744}, {"spread_basis_points", 574.3589743589744},
                              {"credit_rating", "BB+"}, {"spread_assessment", "Wide"}, {"name", "Wide"},
                              {"scenarios", QJsonArray{QJsonObject{{"outcome", "Capped"}, {"index_return", -0.12}}}}};
        const auto shown = alt::display_metrics(raw);
        QCOMPARE(shown.value("spread_assessment").toString(), QStringLiteral("偏宽"));
        QCOMPARE(raw.value("spread_assessment").toString(), QStringLiteral("Wide"));
        for (const auto* key : {"credit_rating", "name", "yield_to_maturity", "spread_basis_points"})
            QCOMPARE(shown.value(key), raw.value(key));
        const auto scenario = shown.value("scenarios").toArray().first().toObject();
        QCOMPARE(scenario.value("outcome").toString(), QStringLiteral("触及上限"));
        QCOMPARE(scenario.value("index_return").toDouble(), -0.12);
        QVERIFY(alt::metric_label("vendor_specific").isEmpty());
        QCOMPARE(alt::analyzer_text("New status 100%"), QStringLiteral("New status 100%"));
        QCOMPARE(alt::analyzer_text("Hit cap - received 5.5% vs 12.0% index gain (capped)"),
                 QStringLiteral("触及上限，指数上涨 12.0%，实际记入 5.5%"));
        QVERIFY(qApp->removeTranslator(&zh_));
        QCOMPARE(alt::display_metrics(raw), raw);
        QVERIFY(alt::metric_label("yield_to_maturity").isEmpty());
        QVERIFY(qApp->installTranslator(&zh_));
    }

    void narrow_choice_retains_its_code_and_exposes_the_whole_label() {
        for (int px : {12, 20}) {
            QComboBox box;
            auto font = box.font();
            font.setPixelSize(px);
            box.setFont(font);
            box.setFixedWidth(100);
            alt::fill_choices(&box, {"stocks", "reits", "municipal_bonds"}, "reits");
            QCOMPARE(box.currentData().toString(), QStringLiteral("reits"));
            QCOMPARE(box.currentText(), QStringLiteral("房地产投资信托（REIT）"));
            QCOMPARE(box.toolTip(), box.currentText());
            QVERIFY(!box.grab().isNull());
            box.setCurrentIndex(2);
            QCOMPARE(box.currentData().toString(), QStringLiteral("municipal_bonds"));
            QCOMPARE(box.toolTip(), QStringLiteral("市政债券"));
        }
    }

    void currency_and_rate_labels() {
        const QString rent = QCoreApplication::translate("AltInvestmentsScreen", "GROSS RENT ($/yr)");
        QCOMPARE(rent, QStringLiteral("年租金总额 ($)"));
        QCOMPARE(alt::analyzer_text("Enter at least 6 monthly returns (one per month)."),
                 QStringLiteral("请至少输入 6 个月的收益率，每月一条。"));
    }
};

QTEST_MAIN(TestAltLanguage)
#include "tst_alt_language.moc"
