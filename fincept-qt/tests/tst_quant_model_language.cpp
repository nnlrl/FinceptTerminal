#include "screens/ai_quant_lab/QuantModelLabels.h"

#include <QComboBox>
#include <QTest>
#include <QTranslator>

class QuantModelLanguageTest : public QObject {
    Q_OBJECT
  private slots:
    void creation_status_is_distinct_from_the_timestamp() {
        QTranslator zh;
        QVERIFY(zh.load(FINCEPT_ZH_QM));
        QVERIFY(QCoreApplication::installTranslator(&zh));
        const char* panel = "fincept::screens::QuantModulePanel";
        QCOMPARE(QCoreApplication::translate(panel, "CREATED", "creation status"), "已创建");
        QCOMPARE(QCoreApplication::translate(panel, "Created"), "创建时间");
        QCOMPARE(QCoreApplication::translate(panel, "CREATED"), "创建时间");
        QCoreApplication::removeTranslator(&zh);
        QCOMPARE(QCoreApplication::translate(panel, "CREATED", "creation status"), "CREATED");
    }

    void training_feedback_keeps_market_and_error_details() {
        QTranslator zh;
        QVERIFY(zh.load(FINCEPT_ZH_QM));
        QVERIFY(QCoreApplication::installTranslator(&zh));
        auto label = [](const char* text) {
            return QCoreApplication::translate("fincept::screens::QuantModulePanel", text);
        };
        QCOMPARE(label("Training failed — see the training log."), "训练失败，请查看训练日志。");
        QCOMPARE(label("The model could not be saved: %1").arg("EACCES: model_A.zip"),
                 "模型保存失败：EACCES: model_A.zip");
        QCOMPARE(label("Evaluated %1 on %2 — agent %3 vs buy & hold %4").arg("PPO", "SPY", "-3.25%", "+1.25%"),
                 "PPO 在 SPY 上的评估结果：智能体收益率 -3.25%，买入并持有收益率 +1.25%");
        QCOMPARE(label("step %1 / %2 · reward %3 · loss %4").arg("25", "100", "-0.375", "0.1200"),
                 "步数 25 / 100 · 奖励 -0.375 · 损失 0.1200");
        auto task = [](const char* text) {
            return QCoreApplication::translate("fincept::services::quant::AIQuantLabService", text).arg("Q-42");
        };
        QCOMPARE(task("Task %1 stopped"), "任务 Q-42 已停止");
        QCOMPARE(task("Task '%1' is not running (%2)").arg(QCoreApplication::translate("QuantLabLabels", "stopped")),
                 "任务“Q-42”未运行（已停止）");
        QCOMPARE(task("Task %1 resumed from its last checkpoint"), "任务 Q-42 已从上一个检查点恢复");
        QCoreApplication::removeTranslator(&zh);
        QCOMPARE(label("TRAIN RL AGENT"), "TRAIN RL AGENT");
    }

    void options_keep_their_script_values_when_translated() {
        using namespace fincept::screens::quant_models;
        QTranslator zh;
        QVERIFY(zh.load(FINCEPT_ZH_QM));
        QVERIFY(QCoreApplication::installTranslator(&zh));
        QComboBox choice;
        add_options(&choice, {"regression", "classification", "stacking", "random", "max_drawdown",
                              "trading_strategy", "vendor-key"});
        const QStringList ids = {"regression", "classification", "stacking", "random", "max_drawdown",
                                 "trading_strategy", "vendor-key"};
        const QStringList labels = {"回归", "分类", "堆叠", "随机", "最大回撤", "交易策略", "vendor-key"};
        for (int i = 0; i < ids.size(); ++i) {
            choice.setCurrentIndex(i);
            QCOMPARE(choice.currentText(), labels[i]);
            QCOMPARE(choice.currentData().toString(), ids[i]);
        }
        QCOMPARE(label("train"), "训练");
        QCOMPARE(label("majority class of the training window"), "训练集多数类");
        QCOMPARE(label("PPO"), "PPO");
        QCOMPARE(label("vendor-key"), "vendor-key");
        QCoreApplication::removeTranslator(&zh);
        QComboBox english;
        add_options(&english, {"classification"});
        QCOMPARE(english.currentText(), "classification");
        QCOMPARE(english.currentData().toString(), "classification");
    }
};

QTEST_MAIN(QuantModelLanguageTest)
#include "tst_quant_model_language.moc"
