// Native spot check in an isolated FINCEPT_DATA_DIR, 800/1280 px and 12/18 pt:
// compare IMF and FRED preset IDs, change the calendar impact filter, check the
// Treasury type and auction dates, then toggle single/compare in DBnomics.
// Repeat offline with an empty cache and a cached result, then restart in English.
#include "screens/economics/panels/EconPageModel.h"
#include "screens/economics/panels/EconomicsPresets.h"

#include <QTranslator>
#include <QtTest>

using namespace fincept::screens;

class MacroLanguage : public QObject {
    Q_OBJECT
    QTranslator zh_;

  private slots:
    void initTestCase() {
        QVERIFY(zh_.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh_));
    }

    void calendar_table() {
        const QStringList fields{"date", "time", "currency", "impact_label", "event", "forecast", "previous", "custom"};
        const QJsonArray rows{QJsonObject{{"date", "2026-11-02"},
                                          {"time", "08:30"},
                                          {"currency", "USD"},
                                          {"impact_label", "High"},
                                          {"event", "CPI (YoY)"},
                                          {"forecast", "-1.25%"},
                                          {"previous", 0},
                                          {"custom", "High"}}};
        const QStringList headers{"日期", "时间", "币种", "影响程度", "事件", "预测值", "前值", "custom"};
        const QStringList cells{"2026-11-02", "08:30", "USD", "高", "CPI (YoY)", "-1.25%", "0", "High"};
        econ_table::EconPageModel model;
        model.set_table(rows, fields, {});
        model.set_page(0, 1);
        QTableView view;
        view.setModel(&model);
        for (int points : {11, 16}) {
            for (int width : {650, 1240}) {
                view.resize(width, 220);
                auto font = view.font();
                font.setPointSize(points);
                view.setFont(font);
                view.show();
                qApp->processEvents();
                econ_table::fit_page_columns(&view, &model, 360);
                for (int c = 0; c < fields.size(); ++c) {
                    QCOMPARE(model.headerData(c, Qt::Horizontal, Qt::DisplayRole).toString(), headers[c]);
                    QCOMPARE(model.text(0, c), cells[c]);
                    QVERIFY(view.columnWidth(c) >= view.fontMetrics().horizontalAdvance(headers[c]));
                }
            }
        }
        QCOMPARE(model.rows(), rows);
        QCOMPARE(model.columns(), fields);
        QVERIFY(qApp->removeTranslator(&zh_));
        model.reformat();
        QCOMPARE(model.text(0, 3), QStringLiteral("High"));
        QCOMPARE(model.headerData(3, Qt::Horizontal, Qt::DisplayRole).toString(), QStringLiteral("impact_label"));
        QVERIFY(qApp->installTranslator(&zh_));
    }

    void periods_and_units() {
        const auto& presets = fred_presets();
        const auto gdp =
            std::find_if(presets.begin(), presets.end(), [](const auto& p) { return p.series_id == "GDPC1"; });
        QVERIFY(gdp != presets.end());
        QCOMPARE(econ_labels::preset(gdp->label), QStringLiteral("实际 GDP (GDPC1)"));
        QCOMPARE(econ_labels::metadata("Quarterly"), QStringLiteral("季度"));
        QCOMPARE(econ_labels::metadata("Billions of Dollars"), QStringLiteral("十亿美元"));
        QCOMPARE(econ_labels::metadata("USD/kg"), QStringLiteral("USD/kg"));
        QCOMPARE(econ_labels::ipo_status("Withdrawn"), QStringLiteral("已撤回"));
        QCOMPARE(econ_labels::ipo_status("X1"), QStringLiteral("X1"));
        QCOMPARE(econ_labels::treasury_type("Note"), QStringLiteral("中期国债"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::GovDataTreasuryPanel", "Notes"),
                 QStringLiteral("中期国债"));
        const char* calendar = "fincept::screens::CalendarPanel";
        QCOMPARE(QCoreApplication::translate(calendar, "%1-for-%2").arg("1", "30"), QStringLiteral("30 股变 1 股"));
        QCOMPARE(QCoreApplication::translate(calendar, "Page %1 of %2 · %n event(s)", nullptr, 35).arg(1).arg(2),
                 QStringLiteral("第 1 页，共 2 页 · 35 个事件"));
        const char* db = "fincept::screens::DBnomicsDataTable";
        QCOMPARE(QCoreApplication::translate(db, "OBSERVATION DATA — LATEST %1 OF %2 PERIODS").arg(50).arg(124),
                 QStringLiteral("观测数据 — 最近 50 期，共 124 期"));
    }

    void query_feedback() {
        const char* panel = "fincept::screens::EconPanelBase";
        QCOMPARE(QCoreApplication::translate(panel, "No data for these inputs"), QStringLiteral("所选条件下没有数据"));
        QCOMPARE(QCoreApplication::translate(panel, "Not available from this source"),
                 QStringLiteral("此数据源不提供该数据"));
        QCOMPARE(QCoreApplication::translate(panel, "The source is not reachable"), QStringLiteral("无法连接到数据源"));
        QCOMPARE(QCoreApplication::translate("PublicMacro", "The macro source returned unreadable data."),
                 QStringLiteral("宏观数据源返回的数据无法解析。"));
    }
};

QTEST_MAIN(MacroLanguage)
#include "tst_macro_language.moc"
