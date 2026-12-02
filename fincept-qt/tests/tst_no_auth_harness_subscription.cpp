#include "services/harness/HarnessChatRun.h"
#include "services/harness/HarnessEligibility.h"
#include "services/harness/HarnessLaunch.h"
#include "services/harness/adapters/ClaudeAdapter.h"
#include "services/llm/ModelRouter.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <cstdio>

using namespace fincept::ai_chat;
using namespace fincept::harness;

namespace {

constexpr auto kReplay = "FINCEPT_TEST_SUBSCRIPTION_REPLAY";

TerminalEligibilityInput subscription_input(const ClaudeAdapter& adapter) {
    TerminalEligibilityInput input;
    input.descriptor = adapter.descriptor();
    input.status.installation = Installation{};
    input.status.auth.state = AuthState::SignedIn;
    input.status.auth.method = QStringLiteral("subscription");
    return input;
}

} // namespace

class TestNoAuthHarnessSubscription : public QObject {
    Q_OBJECT

  private slots:
    void subscription_can_answer_only_when_selected_and_consented();
    void effective_api_key_keeps_its_existing_basis();
    void subscription_answers_without_an_api_key();
    void explicit_oauth_token_reaches_terminal_child();
};

void TestNoAuthHarnessSubscription::subscription_can_answer_only_when_selected_and_consented() {
    const ClaudeAdapter adapter;
    auto input = subscription_input(adapter);
    const QString id = input.descriptor.id;
    const QString feature = QString::fromLatin1(kFeatureAiChat);
    RouterState state;
    RouterHarness harness;
    harness.id = id;
    state.harnesses.append(harness);
    auto route = [&] {
        state.harnesses[0].eligibility = terminal_eligibility(input);
        return ModelRouter::resolve_with(state, feature).chain;
    };

    QCOMPARE(terminal_eligibility(input).state, TerminalState::ConsentNeeded);
    QVERIFY(route().isEmpty());
    state.default_harness = id;
    input.enabled_for_terminal = true;
    QVERIFY(route().isEmpty());
    input.enabled_for_terminal = false;
    input.consent = true;
    QVERIFY(route().isEmpty());
    input.enabled_for_terminal = true;
    const auto chain = route();
    QCOMPARE(chain.size(), 1);
    QCOMPARE(chain.constFirst().provider_id(), QStringLiteral("harness:claude"));
    QVERIFY(!chain.constFirst().require_api_key_source);
    state.default_harness.clear();
    QVERIFY(route().isEmpty());
}

void TestNoAuthHarnessSubscription::effective_api_key_keeps_its_existing_basis() {
    const ClaudeAdapter adapter;
    auto input = subscription_input(adapter);
    input.key_vars_in_system = {QStringLiteral("ANTHROPIC_API_KEY")};
    input.key_vars_in_child = key_vars_reaching_child(input.descriptor, input.key_vars_in_system, false);
    auto eligibility = terminal_eligibility(input);
    QCOMPARE(eligibility.basis, QStringLiteral("env_key"));
    QVERIFY(eligibility.require_api_key_source);

    input.key_vars_in_child = key_vars_reaching_child(input.descriptor, input.key_vars_in_system, true);
    eligibility = terminal_eligibility(input);
    QCOMPARE(eligibility.basis, QStringLiteral("subscription"));
    QVERIFY(!eligibility.require_api_key_source);

    input.status.auth.state = AuthState::SignedOut;
    QVERIFY(!terminal_eligibility(input).eligible);
}

void TestNoAuthHarnessSubscription::explicit_oauth_token_reaches_terminal_child() {
    const ClaudeAdapter adapter;
    const QString token = QStringLiteral("CLAUDE_CODE_OAUTH_TOKEN");
    auto input = subscription_input(adapter);
    input.status.auth.method = QStringLiteral("env");
    input.subscription_env_present = true;
    const auto eligibility = terminal_eligibility(input);
    QCOMPARE(eligibility.basis, QStringLiteral("subscription"));
    QVERIFY(!eligibility.require_api_key_source);

    RunSpec spec;
    spec.chat = true;
    spec.prompt = QStringLiteral("fixture");
    const Installation installation{.path = QStringLiteral("/fixture/claude"), .version = QStringLiteral("2.1.325")};
    const auto plan = adapter.build_command(spec, installation);
    QVERIFY2(plan.error.isEmpty(), qPrintable(plan.error));
    QProcessEnvironment base;
    base.insert(token, QStringLiteral("synthetic-test-token"));
    const auto child = child_environment(installation, {.unset = plan.env_unset, .base = base});
    QVERIFY(child.contains(token));
}

void TestNoAuthHarnessSubscription::subscription_answers_without_an_api_key() {
    const ClaudeAdapter adapter;
    auto input = subscription_input(adapter);
    input.enabled_for_terminal = true;
    input.consent = true;

    const auto eligible = terminal_eligibility(input);
    const QString id = input.descriptor.id;
    RouterState state;
    state.default_harness = id;
    RouterHarness harness;
    harness.id = id;
    harness.eligibility = eligible;
    state.harnesses.append(harness);
    const auto chain = ModelRouter::resolve_with(state, QString::fromLatin1(kFeatureAiChat)).chain;
    QCOMPARE(eligible.basis, QStringLiteral("subscription"));
    QCOMPARE(chain.size(), 1);
    QCOMPARE(chain.constFirst().provider_id(), QStringLiteral("harness:claude"));

    QTemporaryDir scratch;
    QVERIFY(scratch.isValid());
    const QString fixture = QFINDTESTDATA("data/harness/claude/chat_subscription_session.jsonl");
    QVERIFY(!fixture.isEmpty());
    HarnessChatEnvironment env;
    env.adapter = &adapter;
    env.installation.path = QCoreApplication::applicationFilePath();
    env.installation.version = QStringLiteral("2.1.325");
    env.scratch_root = scratch.path();
    env.environment = [fixture](const LaunchPlan& plan) {
        QProcessEnvironment child;
        child.insert(QString::fromLatin1(kReplay), fixture);
        for (auto it = plan.env_set.cbegin(); it != plan.env_set.cend(); ++it)
            child.insert(it.key(), it.value());
        return child;
    };
    if (chain.constFirst().require_api_key_source)
        env.line_guard = [id](const QString& line) { return subscription_session_refusal(id, line); };
    HarnessChatRequest req;
    req.harness_id = id;
    req.feature = QString::fromLatin1(kFeatureAiChat);
    req.user_message = QStringLiteral("Hello fixture");
    const auto response = run_harness_chat(env, req, {});
    QVERIFY2(response.success, qPrintable(response.error));
    QCOMPARE(response.content, QStringLiteral("This must never reach the user."));
    QVERIFY(!response.subscription_detected);
}

int main(int argc, char** argv) {
    const QString replay = qEnvironmentVariable(kReplay);
    if (!replay.isEmpty()) {
        if (qEnvironmentVariableIsSet("ANTHROPIC_API_KEY") || qEnvironmentVariableIsSet("ANTHROPIC_AUTH_TOKEN"))
            return 2;
        QFile fixture(replay);
        if (!fixture.open(QIODevice::ReadOnly))
            return 3;
        const QByteArray output = fixture.readAll();
        return std::fwrite(output.constData(), 1, output.size(), stdout) == static_cast<size_t>(output.size()) ? 0 : 4;
    }
    QCoreApplication app(argc, argv);
    TestNoAuthHarnessSubscription test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_no_auth_harness_subscription.moc"
