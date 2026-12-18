// In an isolated profile, repeat in light/dark, normal/narrow windows and 12/18 px:
// Apply Focus, add a candle tile, configure AAPL, move it, remove a different tile,
// save as "研究 AAPL", restart and reopen. Verify the order, group and symbol.
// Check empty search, context menu, unavailable feeds and a chart's units and legend.
#include "screens/dashboard/widgets/DashboardOrderLabels.h"
#include "ui/workspace/LayoutSaveAsDialog.h"

#include <QApplication>
#include <QTranslator>
#include <QtTest>

class TestDashboardLanguage : public QObject {
    Q_OBJECT

  private slots:
    void chart_menu_and_working_orders() {
        QTranslator zh;
        QVERIFY(zh.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh));
        QCOMPARE(QCoreApplication::translate("fincept::ui::IndicatorPicker", "Pivot Points"),
                 QStringLiteral("枢轴点"));
        namespace labels = fincept::screens::widgets::order_labels;
        QCOMPARE(labels::status("partially_filled"), QStringLiteral("部分成交"));
        QCOMPARE(labels::status("PENDING_CANCEL"), QStringLiteral("撤单中"));
        QCOMPARE(labels::side("sell"), QStringLiteral("卖出"));
        QCOMPARE(labels::status("Broker:Mixed"), QStringLiteral("Broker:Mixed"));
        QVERIFY(qApp->removeTranslator(&zh));
    }

    void chart_and_table_labels() {
        QTranslator zh;
        QVERIFY(zh.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh));
        QCOMPARE(QCoreApplication::translate("fincept::ui::CandleChart", "Close"), QStringLiteral("收盘"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::widgets::PortfolioRiskWidget", "VOL"),
                 QStringLiteral("波动率"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::widgets::QuoteGrid", "VOL"), QStringLiteral("成交量"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::widgets::QuickTradeWidget", "SELL"),
                 QStringLiteral("卖出"));
        QVERIFY(qApp->removeTranslator(&zh));
    }

    void template_tile_count_and_automation() {
        QTranslator zh;
        QVERIFY(zh.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh));
        const auto summary = QCoreApplication::translate(
            "fincept::screens::TemplatePicker", "%n tile(s) · compact density · fills the width at every window size",
            nullptr, 17);
        QVERIFY(summary.contains(QStringLiteral("17 个组件")));
        const auto trades = QCoreApplication::translate("fincept::screens::widgets::AutomationRunsWidget",
                                                        "Trades: %1 · Win rate: %2%");
        QCOMPARE(trades.arg("10", "60.0"), QStringLiteral("交易次数：10 · 胜率：60.0%"));
        QVERIFY(qApp->removeTranslator(&zh));
    }

    void layout_names_and_errors() {
        QTranslator zh;
        QVERIFY(zh.load(QStringLiteral(FINCEPT_ZH_QM)));
        fincept::ui::LayoutSaveAsDialog dialog(nullptr, "研究 AAPL");
        QVERIFY(qApp->installTranslator(&zh));
        QTRY_COMPARE(dialog.windowTitle(), QStringLiteral("布局另存为"));
        QCOMPARE(dialog.name(), QStringLiteral("研究 AAPL"));
        const auto error = QCoreApplication::translate("fincept::screens::DashboardScreen",
                                                       "Could not write %1: %2");
        QCOMPARE(error.arg("研究 AAPL.json", "EIO"), QStringLiteral("无法写入 研究 AAPL.json：EIO"));
        QVERIFY(qApp->removeTranslator(&zh));
        QTRY_COMPARE(dialog.windowTitle(), QStringLiteral("Save Layout As"));
        QCOMPARE(dialog.name(), QStringLiteral("研究 AAPL"));
    }
};

QTEST_MAIN(TestDashboardLanguage)
#include "tst_dashboard_language.moc"
