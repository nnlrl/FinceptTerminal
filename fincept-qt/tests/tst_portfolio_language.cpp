// In an isolated profile, open the same saved portfolio in en and zh_CN, light/dark,
// narrow/normal windows and 12/18 px. Inspect Performance rolling labels and dates,
// Attribution, Risk, Sectors, heatmap hover, Monitor (no broker, stale, refreshed)
// and FFN missing vs zero statistics. Keep symbols, amounts and user names unchanged.
#include "screens/portfolio/PortfolioFormat.h"
#include "screens/portfolio/PortfolioStress.h"
#include "services/portfolio/PortfolioPerformance.h"

#include <QTranslator>
#include <QtTest>

using namespace fincept::portfolio;

class TestPortfolioLanguage : public QObject {
    Q_OBJECT

  private slots:
    void missing_history_and_flat_returns() {
        QTranslator zh;
        QVERIFY(zh.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh));
        PerfInputs in;
        in.window = PerfWindow::Y1;
        for (int i = 0; i <= 5; ++i) {
            PortfolioSnapshot s;
            s.snapshot_date = QDate(2025, 1, 6).addDays(i == 5 ? 7 : i).toString(Qt::ISODate);
            s.total_value = 100;
            in.snapshots.append(s);
        }
        ComputedMetrics m;
        compute_realised_metrics(in, m);
        QVERIFY(!m.sharpe);
        namespace pfmt = fincept::screens::pfmt;
        QCOMPARE(pfmt::opt_num(m.sharpe), QStringLiteral("—"));
        QCOMPARE(pfmt::opt_num(0.0), QStringLiteral("0.00"));
        QCOMPARE(pfmt::opt_pct(m.max_drawdown, 1), QStringLiteral("0.0%"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::PortfolioMonitorScreen", "POSITIONS"),
                 QStringLiteral("头寸"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::PortfolioMonitorScreen", "HOLDINGS"),
                 QStringLiteral("持仓"));
        namespace stress = fincept::screens::portfolio_stress;
        auto scenario = stress::preset_scenarios().first();
        QCOMPARE(stress::scenario_name(scenario), QStringLiteral("2008 年金融危机"));
        scenario.custom_name = "Personal 2008";
        QCOMPARE(stress::scenario_name(scenario), QStringLiteral("Personal 2008"));
        QVERIFY(m.max_drawdown && *m.max_drawdown == 0.0);
        QVERIFY(m.total_return && *m.total_return == 0.0);
        QVERIFY(m.notes.join(" ").contains(QStringLiteral("历史数据始于 2025-01-06")));
        QCOMPARE(QCoreApplication::translate("fincept::screens::PerformanceRiskView", "Rolling Sharpe (%1 obs)")
                     .arg(63), QStringLiteral("滚动夏普比率（63 期）"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::PortfolioHeatmap", "Not shown (not valued): %1")
                     .arg("AAPL"), QStringLiteral("未显示（尚未估值）：AAPL"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::PortfolioMonitorScreen",
                                              "Loading live %1 from %n broker account(s)…", nullptr, 2)
                     .arg("头寸"), QStringLiteral("正在从 2 个券商账户加载实盘头寸…"));
        QVERIFY(qApp->removeTranslator(&zh));
    }

    void performance_and_windows() {
        QTranslator zh;
        QVERIFY(zh.load(QStringLiteral(FINCEPT_ZH_QM)));
        PerfInputs in;
        const QDate start(2025, 1, 6);
        for (int i = 0; i <= 20; ++i) {
            PortfolioSnapshot s;
            s.snapshot_date = start.addDays(i / 5 * 7 + i % 5).toString(Qt::ISODate);
            s.total_value = i == 1 ? 110 : 100;
            in.snapshots.append(s);
        }
        ComputedMetrics en, cn;
        compute_realised_metrics(in, en);
        QVERIFY(qApp->installTranslator(&zh));
        compute_realised_metrics(in, cn);
        QCOMPARE(cn.perf_start, QStringLiteral("2025-01-06"));
        QCOMPARE(cn.perf_end, QStringLiteral("2025-02-03"));
        QVERIFY(cn.sharpe && cn.total_return && cn.max_drawdown);
        QCOMPARE(cn.sharpe, en.sharpe);
        QVERIFY(std::abs(*cn.sharpe - 0.232) < 0.01);
        QVERIFY(std::abs(*cn.total_return) < 1e-9);
        QVERIFY(std::abs(*cn.max_drawdown + 100.0 / 11) < 1e-9);
        QCOMPARE(QCoreApplication::translate("fincept::screens::PerformanceRiskView", "SHARPE"),
                 QStringLiteral("夏普比率"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::PortfolioStatsRibbon", "SHARPE"),
                 QStringLiteral("夏普比率"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::PortfolioFFNView", "SHARPE"),
                 QStringLiteral("夏普比率"));
        QVERIFY(qApp->removeTranslator(&zh));
    }
};

QTEST_GUILESS_MAIN(TestPortfolioLanguage)
#include "tst_portfolio_language.moc"
