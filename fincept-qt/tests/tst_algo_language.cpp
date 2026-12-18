#include "algo_engine/fno/FnoStrategyPreview.h"
#include "screens/alpha_arena/ArenaLabels.h"
#include "screens/trade_viz/TradeVizScreen.h"
#include "services/workflow/ExpressionEngine.h"
#include "ui/widgets/algo/FnoLegRuleEditor.h"
#include "ui/widgets/algo/RuleTableEditor.h"

#include <QApplication>
#include <QComboBox>
#include <QJsonDocument>
#include <QTranslator>
#include <QtTest>

using fincept::ui::algo::RuleTableEditor;

class TestAlgoLanguage : public QObject {
    Q_OBJECT
    QTranslator zh_;

  private slots:
    void initTestCase() {
        QVERIFY(zh_.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh_));
    }

    void save_and_reopen_entry_rule() {
        RuleTableEditor editor(RuleTableEditor::Kind::Entry);
        editor.add_rule();
        const auto saved = QJsonDocument(editor.conditions()).toJson();
        const auto rule = editor.conditions().first().toObject();
        QCOMPARE(rule["operator"].toString(), QStringLiteral("crosses_above"));
        QCOMPARE(rule["params"].toObject()["period"].toInt(), 20);
        QCOMPARE(rule["compare_params"].toObject()["period"].toInt(), 50);

        RuleTableEditor reopened(RuleTableEditor::Kind::Entry);
        reopened.set_conditions(QJsonDocument::fromJson(saved).array(), editor.combined_logic());
        QCOMPARE(reopened.sentence(), QStringLiteral("入场条件：SMA(20) 上穿 SMA(50)"));
        QCOMPARE(reopened.combined_logic(), QStringLiteral("AND"));
        QCOMPARE(QJsonDocument(reopened.conditions()).toJson(), saved);
        QVERIFY(!reopened.has_blocking_issue());
    }

    void option_legs_round_trip_without_localizing_codes() {
        using namespace fincept::algo::fno;
        fincept::ui::algo::FnoLegRuleEditor editor;
        AlgoFnoLeg leg;
        leg.kind = "PE";
        leg.side = "SELL";
        leg.lots = 3;
        leg.strike_mode = "ATM_OFFSET";
        leg.strike_value = -2;
        const auto saved = fno_legs_to_json({leg});
        editor.set_legs(fno_legs_from_json(saved));
        QStringList displayed;
        for (auto* combo : editor.findChildren<QComboBox*>())
            displayed << combo->currentText();
        QVERIFY(displayed.contains("卖出"));
        QVERIFY(displayed.contains("平值偏移"));
        QCOMPARE(fno_legs_to_json(editor.legs()), saved);

        fincept::services::options::OptionChain chain;
        chain.underlying = "DEMO";
        chain.atm_strike = 105;
        for (int strike : {95, 100, 105}) {
            fincept::services::options::OptionChainRow row;
            row.strike = strike;
            row.pe_token = strike + 1000;
            row.pe_symbol = QString("DEMO%1PE").arg(strike);
            row.pe_quote.ltp = 1.25;
            row.lot_size = 50;
            chain.rows.append(row);
        }
        const auto preview = build_preview_strategy(editor.legs(), chain);
        QCOMPARE(preview.legs.size(), 1);
        QCOMPARE(preview.legs.first().symbol, QStringLiteral("DEMO95PE"));
        QCOMPARE(preview.legs.first().instrument_token, 1095);
        QCOMPARE(preview.legs.first().lots, -3);
        QCOMPARE(preview.legs.first().entry_price, 1.25);
    }

    void option_labels_fit_the_table_data() {
        QTest::addColumn<int>("width");
        QTest::addColumn<int>("pixels");
        QTest::newRow("narrow") << 510 << 13;
        QTest::newRow("large") << 920 << 18;
    }

    void option_labels_fit_the_table() {
        QFETCH(int, width);
        QFETCH(int, pixels);
        fincept::ui::algo::FnoLegRuleEditor editor;
        editor.setStyleSheet(editor.styleSheet() + QString("QComboBox { font-size: %1px; }").arg(pixels));
        fincept::algo::fno::AlgoFnoLeg leg;
        leg.side = "BUY";
        leg.kind = "CE";
        leg.strike_mode = "ABSOLUTE";
        editor.set_legs({leg});
        editor.resize(width, 180);
        editor.show();
        QApplication::processEvents();
        QVERIFY(!editor.grab().isNull());
        int count = 0;
        for (auto* combo : editor.findChildren<QComboBox*>()) {
            ++count;
            QVERIFY2(combo->width() >= combo->fontMetrics().horizontalAdvance(combo->currentText()) + 20,
                     qPrintable(combo->currentText()));
        }
        QCOMPARE(count, 3);
    }

    void conditions_preserve_expressions_and_report_invalid_syntax() {
        using namespace fincept::workflow;
        const QString condition = "={{$input.close > 120 && $input.symbol == 'AAPL'}}";
        const QJsonObject params{{"condition", condition}, {"mode", "paper"}};
        const auto reopened = QJsonDocument::fromJson(QJsonDocument(params).toJson()).object();
        QCOMPARE(reopened, params);
        QVERIFY(ExpressionEngine::evaluate_condition(reopened["condition"].toString(),
                                                     QJsonObject{{"close", 121.5}, {"symbol", "AAPL"}}));
        const auto error = ExpressionEngine::condition_syntax_error("price * 1.05 > target");
        QVERIFY(error.contains("无法计算"));
        QVERIFY(error.contains("price * 1.05 > target"));
        QCOMPARE(QCoreApplication::translate("fincept::workflow::NodeEditorScreen", "Workflow not ready"),
                 QStringLiteral("工作流验证未通过"));
        QCOMPARE(QCoreApplication::translate("fincept::workflow::ExecutionResultsPanel", "failed: %1").arg("ERR-17"),
                 QStringLiteral("运行失败：ERR-17"));
    }

    void arena_state_and_trade_flow_units() {
        QCOMPARE(fincept::screens::alpha_arena::arena_label("running"), QStringLiteral("运行中"));
        QCOMPARE(fincept::screens::alpha_arena::arena_label("halted_circuit"), QStringLiteral("熔断暂停"));
        QCOMPARE(fincept::screens::alpha_arena::arena_label("unknown_venue_code"),
                 QStringLiteral("unknown_venue_code"));
        const fincept::screens::TradePartner row{"Mexico", "MEX", 437898.0, 345098.0};
        QCOMPARE(QCoreApplication::translate("TradeReporter", row.name.toUtf8().constData()), QStringLiteral("墨西哥"));
        QCOMPARE(QCoreApplication::translate("TradeFlowChordWidget", "Imports ($B)"),
                 QStringLiteral("进口额（十亿美元）"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::TradeVizScreen", "Balance ($M)"),
                 QStringLiteral("差额（百万美元）"));
        QCOMPARE(row.total(), 782996.0);
        QCOMPARE(row.balance(), -92800.0);
        QCOMPARE(row.code, QStringLiteral("MEX"));
    }
};

QTEST_MAIN(TestAlgoLanguage)
#include "tst_algo_language.moc"
