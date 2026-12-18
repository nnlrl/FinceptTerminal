// Offline checks with the real catalog. For a visual check, use isolated FINCEPT_DATA_DIR profiles,
// 1440x960 and 1024x768 windows at default and enlarged font sizes, both light and dark themes.
// Choose a fixture CLI, decline then allow data sharing, and confirm the model and effort after restart.
// In MCP Servers, add a local test stdio server, decline auto-start, start it, inspect its tool list
// and raw logs, then stop it. Repeat with an invalid executable and check the failure message.
// In AI Agents check the loopback server before and after starting it. Do not enable auto mode.
#include "mcp/McpMarketplace.h"
#include "services/agent_tasks/TaskRunTypes.h"
#include "services/llm/ModelRouter.h"

#include <QTranslator>
#include <QtTest>

class TestAgentLanguage : public QObject {
    Q_OBJECT
    QTranslator zh_;

  private slots:
    void initTestCase() {
        QVERIFY(zh_.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh_));
    }

    void route_explains_missing_key_without_altering_model_or_profile() {
        using namespace fincept::ai_chat;
        RouterState state;
        RouterProfile profile;
        profile.name = "Desk-A";
        profile.id = "primary";
        profile.provider = "openai";
        profile.key_required = true;
        profile.is_default = true;
        profile.model = "test-model";
        state.profiles.insert(profile.id, profile);
        const auto route = ModelRouter::resolve_with(state, kFeatureAiChat);
        QVERIFY(!route.skipped.isEmpty());
        QVERIFY(route.skipped.first().what.contains("Desk-A"));
        QCOMPARE(route.skipped.first().reason, QStringLiteral("缺少 API 密钥"));
        state.profiles[profile.id].has_key = true;
        const auto configured = ModelRouter::resolve_with(state, kFeatureAiChat);
        QVERIFY(!configured.chain.isEmpty());
        QCOMPARE(configured.chain.first().provider_id(), profile.provider);
        QCOMPARE(configured.chain.first().model, profile.model);
        QCOMPARE(configured.chain.first().reason, QStringLiteral("profile"));
    }

    void approval_status_is_distinct_from_failure() {
        using namespace fincept::agent_tasks;
        QCOMPARE(run_status_label(RunStatus::WaitingApproval), QStringLiteral("等待批准"));
        QCOMPARE(run_status_id(RunStatus::WaitingApproval), QStringLiteral("waiting_approval"));
        QCOMPARE(run_status_label(RunStatus::Failed), QStringLiteral("已失败"));
        QCOMPARE(step_status_label(StepStatus::Skipped), QStringLiteral("已跳过"));
    }

    void translated_marketplace_keeps_the_server_command_and_description() {
        const auto& entry = fincept::mcp::marketplace_catalog().first();
        QCOMPARE(entry.name, QStringLiteral("Fetch"));
        const QString display = entry.display_description();
        QVERIFY(display.contains(QStringLiteral("网页")));
        QVERIFY(entry.description.startsWith("HTTP fetch"));
        QCOMPARE(entry.command, QStringLiteral("uvx"));
        QCOMPARE(entry.args, QStringList{"mcp-server-fetch"});
    }

    void mcp_confirmation_includes_the_exact_command() {
        const auto command = QStringLiteral("fixture --model demo-v1 --mode read-only");
        const auto prompt = QCoreApplication::translate(
            "fincept::screens::McpServersScreen",
            "This runs a program on your machine and exposes its tools to the assistant, which can then call "
            "them without asking again.\n\nCommand:\n%1");
        QVERIFY(prompt.contains(QStringLiteral("无需再次确认")));
        QVERIFY(prompt.arg(command).endsWith(command));
    }
};

QTEST_GUILESS_MAIN(TestAgentLanguage)
#include "tst_agent_language.moc"
