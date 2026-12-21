// Run offscreen with the real Simplified Chinese catalog and bundled UI font.
// In the terminal also open Alternative Investments, switch to English and back,
// then load an equity symbol in Pricer. Verify the current counts and a single IV
// suffix after both quotes arrive, including when the chain was already cached.
#include "screens/agent_config/AgentLabels.h"
#include "screens/maritime/MaritimeCompletions.h"
#include "services/geopolitics/GeopoliticsTypes.h"

#include <QAbstractItemView>
#include <QLineEdit>

#include <QApplication>
#include <QFontDatabase>
#include <QLabel>
#include <QTextLayout>
#include <QTranslator>
#include <QtTest>

class TestZhRendering : public QObject {
    Q_OBJECT

    QTranslator zh_;

  private slots:
    void initTestCase() {
        QVERIFY(zh_.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh_));
    }

    void only_builtin_agent_labels_follow_the_ui_language() {
        namespace labels = fincept::screens::agent_labels;
        fincept::services::AgentInfo agent;
        agent.id = "currency_strategist";
        agent.provider = "local";
        agent.name = "Currency & FX Strategist";
        agent.category = "hedgeFundAgents";
        agent.description = QStringLiteral("Analyzes FX pairs through rate differentials, carry, flow, and intervention "
                                           "risk. Consumes rate paths from the central-bank analyst — does not produce them.");
        agent.config["instructions"] = "You are an FX strategist.";
        const auto original = agent;
        QCOMPARE(labels::member(agent), QStringLiteral("外汇策略师 [对冲基金]"));
        QCOMPARE(labels::selector(agent), QStringLiteral("[对冲基金] 外汇策略师"));
        QVERIFY(labels::description(agent).contains(QStringLiteral("干预风险")));
        QCOMPARE(agent.name, original.name);
        QCOMPARE(agent.description, original.description);
        QCOMPARE(agent.config, original.config);
        QVERIFY(qApp->removeTranslator(&zh_));
        const auto english = labels::name(agent);
        const auto description = labels::description(agent);
        QVERIFY(qApp->installTranslator(&zh_));
        QCOMPARE(english, original.name);
        QCOMPARE(description, original.description);
        QCOMPARE(labels::name(agent), QStringLiteral("外汇策略师"));
        agent.provider = "custom";
        QCOMPARE(labels::name(agent), original.name);
        QCOMPARE(labels::description(agent), original.description);
        QCOMPARE(labels::category(agent), original.category);
    }

    void same_name_maritime_suggestions_retain_the_selected_coordinates() {
        using namespace fincept::services::maritime;
        using namespace fincept::screens::maritime_completion;
        QStandardItemModel model;
        QCompleter chooser(&model);
        chooser.setCompletionMode(QCompleter::UnfilteredPopupCompletion);
        QLineEdit edit;
        edit.setCompleter(&chooser);
        edit.show();
        edit.setFocus();
        QTRY_VERIFY(edit.hasFocus());
        edit.setText("B");
        GeoPlace selected;
        on_pick<GeoPlace>(&chooser, &edit, [&](const auto& place) { selected = place; });
        populate<GeoPlace>(model, {{"Bay", "bay", 1, 2, 0, 2, 1, 3}, {"Bay", "bay", 41, -72, 40, 42, -73, -71}});
        chooser.complete();
        auto* popup = chooser.popup();
        auto second = chooser.completionModel()->index(1, 0);
        QVERIFY(second.data() != second.siblingAtRow(0).data());
        popup->setCurrentIndex(second);
        QTest::keyClick(popup, Qt::Key_Return);
        QCOMPARE(edit.text(), "Bay");
        QCOMPARE(selected.min_lat, 40.);
        QCOMPARE(selected.max_lat, 42.);
        QCOMPARE(selected.min_lng, -73.);
        QCOMPARE(selected.max_lng, -71.);

        PortRecord port;
        on_pick<PortRecord>(&chooser, &edit, [&](const auto& value) { port = value; });
        populate<PortRecord>(model, {{"Bay", "US", "USBAY", 1, 2}, {"Bay", "CA", "CABAY", 49, -123}});
        chooser.complete();
        second = chooser.completionModel()->index(1, 0);
        QVERIFY(second.data().toString().contains("CABAY"));
        popup->setCurrentIndex(second);
        QTest::keyClick(popup, Qt::Key_Return);
        QCOMPARE(edit.text(), "Bay");
        QCOMPARE(port.locode, "CABAY");
        QCOMPARE(port.latitude, 49.);
        QCOMPARE(port.longitude, -123.);
    }

    void paper_confirmation_and_feed_controls_preserve_values() {
        const auto prompt = QCoreApplication::translate("fincept::screens::common::PaperBlotterPanel",
                                                        "Close all %1 open paper position(s) at market?");
        QCOMPARE(prompt.arg(3), QStringLiteral("确认按市价平掉模拟账户中的全部 3 笔持仓吗？"));
        QCOMPARE(QCoreApplication::translate("fincept::feeds::FeedConfigDialog", "Auto"), QStringLiteral("自动"));
        QCOMPARE(QCoreApplication::translate("fincept::feeds::FloatingFeedWindow", "Feed — %1").arg("Market Wire"),
                 QStringLiteral("订阅源 — Market Wire"));
        QCOMPARE(QCoreApplication::translate("fincept::ui::SymbolChip", "Broadcast to %1  (%2)").arg("Desk", "A"),
                 QStringLiteral("广播至 Desk（A）"));
    }

    void data_freshness_and_update_messages_preserve_units_and_paths() {
        const auto context = "fincept::services::fincept_data::FinceptDataService";
        const auto age = QCoreApplication::translate(context, "%n min", nullptr, 12);
        QCOMPARE(age, QStringLiteral("12 分钟"));
        QCOMPARE(QCoreApplication::translate(context, "%1 old").arg(age), QStringLiteral("距今 12 分钟"));
        for (auto installer : {"fincept::services::updater::PackageInstaller",
                               "fincept::services::updater::MacBundleInstaller"}) {
            const auto missing = QCoreApplication::translate(installer, "The downloaded update could not be found:\n%1");
            QCOMPARE(missing.arg("/tmp/Release"), QStringLiteral("找不到已下载的更新包：\n/tmp/Release"));
        }
        QCOMPARE(QCoreApplication::translate("fincept::services::updater::WindowsIfwInstaller",
                                             "Checking the installer's signature…"),
                 QStringLiteral("正在验证安装程序的签名…"));
    }

    void catalog_counts_are_not_hard_coded() {
        const auto subtitle = QCoreApplication::translate(
            "fincept::screens::AltInvestmentsScreen", "%1 ANALYZERS  ·  %2 ASSET CLASSES  ·  MULTI-ASSET ANALYTICS");
        QCOMPARE(subtitle.arg(23).arg(10), QStringLiteral("23 个分析器  ·  10 个资产类别  ·  多资产分析"));
        QCOMPARE(subtitle.arg(7).arg(3), QStringLiteral("7 个分析器  ·  3 个资产类别  ·  多资产分析"));
    }

    void pricer_preserves_market_values_and_source() {
        const auto iv = QCoreApplication::translate("fincept::screens::deriv::DerivPricerPage",
                                                    "IV %1 from the %2 smile (%3)");
        const auto text = iv.arg("25.12%", "2027-06-18", "Cboe");
        QVERIFY(text.contains(QStringLiteral("隐含波动率")));
        QVERIFY(text.contains("25.12%"));
        QVERIFY(text.contains("2027-06-18"));
        QVERIFY(text.contains("Cboe"));
    }

    // In the signed-in UI, use offline fixtures at 1440x960 and 1024x768 with default and larger text.
    // Sort place and port results before selecting a row. Verify the map still shows its original
    // coordinates. Filter by event category, toggle the legend, switch language and verify selection,
    // missing-coordinate messages and offline imagery fallback. Both pages stay hidden in no-auth.
    void map_labels_preserve_geographical_names_and_counts() {
        const auto port = QCoreApplication::translate("fincept::ui::WorldMapWidget", "Port: %1");
        QCOMPARE(port.arg("Port Klang"), QStringLiteral("港口：Port Klang"));
        QCOMPARE(QCoreApplication::translate("fincept::ui::WorldMapWidget", "%n item(s) here — click to zoom in",
                                              "", 12),
                 QStringLiteral("此处有 12 项，点击放大"));
        QCOMPARE(QCoreApplication::translate("fincept::ui::WorldMapWidget", "NIGHT LIGHTS"),
                 QStringLiteral("夜间灯光"));
    }

    void vessel_details_preserve_name_imo_coordinates_and_failure_reason() {
        const auto context = "fincept::screens::MaritimeScreen";
        QCOMPARE(QCoreApplication::translate(context, "HISTORY: %1 · IMO %2 (%3 positions)")
                     .arg("Ocean Star", "9344745", "52"),
                 QStringLiteral("航迹：Ocean Star · IMO 9344745（52 个定位点）"));
        QCOMPARE(QCoreApplication::translate(context, "Position: %1, %2  ·  %3").arg("-35.01", "18.02", "UTC"),
                 QStringLiteral("位置：-35.01, 18.02  ·  UTC"));
        QCOMPARE(QCoreApplication::translate(context, "Vessel search failed: %1").arg("HTTP 429"),
                 QStringLiteral("船舶搜索失败：HTTP 429"));
    }

    void event_legend_and_filter_keep_category_identity() {
        const QString id = QStringLiteral("armed_conflict_unclassified");
        const auto color = fincept::services::geo::category_color(id);
        QCOMPARE(fincept::services::geo::pretty_category(id), QStringLiteral("武装冲突（未分类）"));
        QCOMPARE(fincept::services::geo::pretty_category("new_api_id"), QStringLiteral("New Api Id"));
        QVERIFY(qApp->removeTranslator(&zh_));
        QCOMPARE(fincept::services::geo::pretty_category(id), QStringLiteral("Armed Conflict (Unclassified)"));
        QCOMPARE(fincept::services::geo::category_color(id), color);
        QVERIFY(qApp->installTranslator(&zh_));
    }

    void trade_report_distinguishes_creation_and_diversion() {
        QCOMPARE(QCoreApplication::translate("GeoTradeField", "Trade creation"), QStringLiteral("贸易创造"));
        QCOMPARE(QCoreApplication::translate("GeoTradeField", "Trade diversion"), QStringLiteral("贸易转移"));
    }

    void mixed_script_label_uses_fallback_glyphs() {
        if (QFontDatabase::families(QFontDatabase::SimplifiedChinese).isEmpty())
            QSKIP("A Simplified Chinese system font is required to check fallback glyphs");
        const int id = QFontDatabase::addApplicationFont(QFINDTESTDATA("../resources/fonts/JetBrainsMono-Regular.ttf"));
        QVERIFY(id >= 0);
        QFont font(QFontDatabase::applicationFontFamilies(id).first());
        for (int px : {9, 14, 24}) {
            font.setPixelSize(px);
            QLabel label(QStringLiteral("沪深 300（IV） · AAPL −1.25%  ¥ € $ £ Δ Γ Θ ν ρ Ω"));
            label.setFont(font);
            label.setWordWrap(true);
            label.setFixedWidth(280);
            label.adjustSize();
            QVERIFY(!label.grab().isNull());

            // Inspect the shaped glyphs: the primary font alone cannot cover Han.
            QTextLayout layout(label.text(), label.font());
            layout.beginLayout();
            for (auto line = layout.createLine(); line.isValid(); line = layout.createLine())
                line.setLineWidth(label.width());
            layout.endLayout();
            const auto runs = layout.glyphRuns();
            QVERIFY(!runs.isEmpty());
            for (const auto& run : runs)
                QVERIFY2(!run.glyphIndexes().contains(0), qPrintable(run.rawFont().familyName()));
        }
    }
};

QTEST_MAIN(TestZhRendering)
#include "tst_zh_rendering.moc"
