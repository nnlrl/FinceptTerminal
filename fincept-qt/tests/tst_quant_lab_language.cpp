#include "screens/ai_quant_lab/QuantLabLabels.h"
#include "services/ai_quant_lab/AIQuantLabTypes.h"

#include <QTest>
#include <QTranslator>

class QuantLabLanguageTest : public QObject {
    Q_OBJECT
  private slots:
    void localized_feedback_keeps_raw_values() {
        QTranslator zh;
        QVERIFY(zh.load(FINCEPT_ZH_QM));
        QVERIFY(QCoreApplication::installTranslator(&zh));
        auto text = [](const char* source) {
            return QCoreApplication::translate("fincept::screens::QuantModulePanel", source);
        };
        QCOMPARE(text("LOAD SYNTHETIC SAMPLE"), "加载合成样本");
        QCOMPARE(text("'%1' is not a valid pair. Use BASE/QUOTE form, e.g. BTC/USDT.").arg("BTC-USDT"),
                 "“BTC-USDT”不是有效交易对。请使用基础币/计价币格式，例如 BTC/USDT。");
        QCOMPARE(text("%1 failed:\n\n%2").arg("Q-3", "raw_log DQN -0.375"), "Q-3 失败：\n\nraw_log DQN -0.375");
    }

    void choices_keep_their_api_values_and_unknown_status() {
        using namespace fincept::screens::quant_lab;
        QTranslator zh;
        QVERIFY(zh.load(FINCEPT_ZH_QM));
        QVERIFY(QCoreApplication::installTranslator(&zh));
        QComboBox choice;
        add_options(&choice, {"sell", "put", "pearson", "ic_weight", "log_linear", "3mo", "new-ID"});
        const QStringList labels = {"卖出", "看跌", "皮尔逊", "IC 加权", "对数线性", "3 个月", "new-ID"};
        const QStringList ids = {"sell", "put", "pearson", "ic_weight", "log_linear", "3mo", "new-ID"};
        for (int i = 0; i < ids.size(); ++i) {
            choice.setCurrentIndex(i);
            QCOMPARE(choice.currentText(), labels[i]);
            QCOMPARE(choice.currentData().toString(), ids[i]);
        }
        QCOMPARE(label("stopped"), "已停止");
        QCOMPARE(label("BUY"), "买压");
        QCOMPARE(label("STRONG SPREAD — NON-MONOTONE"), "多空收益差大，非单调");
        QCOMPARE(QCoreApplication::translate("fincept::ui::pro", "Technical rating"), "技术评级");
        QCOMPARE(QCoreApplication::translate("ResultView", "Series"), "序列");
        QCOMPARE(label("NewStatus-v2"), "NewStatus-v2");
        QCoreApplication::removeTranslator(&zh);
        QCOMPARE(label("stopped"), "stopped");
    }

    void navigation_preserves_module_identity() {
        QTranslator zh;
        QVERIFY(zh.load(FINCEPT_ZH_QM));
        QVERIFY(QCoreApplication::installTranslator(&zh));
        const auto modules = fincept::services::quant::all_quant_modules();
        QSet<QString> ids;
        for (const auto& module : modules) {
            ids.insert(module.id);
            QVERIFY2(module.display_description() != module.description, qPrintable(module.id));
            if (module.id == "hft") {
                QCOMPARE(module.display_label(), "高频交易");
                QCOMPARE(module.display_category(), "高级分析");
                QCOMPARE(module.script, "ai_quant_lab/qlib_high_frequency.py");
            }
        }
        QCOMPARE(ids.size(), 23);
        QVERIFY(ids.contains("hft"));
        QCoreApplication::removeTranslator(&zh);
        for (const auto& module : modules)
            QCOMPARE(module.display_label(), module.label);
    }
};

QTEST_MAIN(QuantLabLanguageTest)
#include "tst_quant_lab_language.moc"
