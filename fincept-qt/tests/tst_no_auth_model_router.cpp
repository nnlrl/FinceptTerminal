#include "services/llm/ModelRouter.h"

#include <QtTest>

using namespace fincept::ai_chat;

class TestNoAuthModelRouter : public QObject {
    Q_OBJECT
  private slots:
    void unconfigured_chat_has_no_route();
    void legacy_fincept_profiles_are_skipped();
    void only_the_consented_default_harness_can_answer_data();
    void only_the_consented_default_harness_can_answer();
};

void TestNoAuthModelRouter::unconfigured_chat_has_no_route() {
    QVERIFY(ModelRouter::resolve_with({}, QString::fromLatin1(kFeatureAiChat)).chain.isEmpty());
}

void TestNoAuthModelRouter::legacy_fincept_profiles_are_skipped() {
    const QString feature = QString::fromLatin1(kFeatureAiChat);
    RouterState state;
    RouterProfile fincept;
    fincept.id = QStringLiteral("legacy-fincept");
    fincept.provider = QStringLiteral("Fincept");
    fincept.name = QStringLiteral("Legacy profile");
    fincept.is_default = true;
    state.profiles.insert(fincept.id, fincept);
    state.assignments.insert(ModelRouter::assignment_key(feature, {}), fincept.id);
    state.active_row = {true, QStringLiteral("openai"), QStringLiteral("gpt-5"), true, true};

    const RouteResult route = ModelRouter::resolve_with(state, feature);
    QCOMPARE(route.chain.size(), 1);
    QCOMPARE(route.chain.constFirst().provider_id(), QStringLiteral("openai"));
    QCOMPARE(route.skipped.size(), 2);
    for (const SkippedChoice& skipped : route.skipped)
        QVERIFY(skipped.reason.contains(QStringLiteral("Fincept")));
}

void TestNoAuthModelRouter::only_the_consented_default_harness_can_answer_data() {
    QTest::addColumn<QString>("selected");
    QTest::addColumn<bool>("consent");
    QTest::addColumn<bool>("explicit_profile");
    QTest::addColumn<bool>("can_answer");

    QTest::newRow("no selection, prior opt-in") << QString() << true << false << false;
    QTest::newRow("no selection, historical profile") << QString() << true << true << false;
    QTest::newRow("different selection, historical profile") << QStringLiteral("codex") << true << true << false;
    QTest::newRow("selected without consent") << QStringLiteral("claude") << false << false << false;
    QTest::newRow("selected profile without consent") << QStringLiteral("claude") << false << true << false;
    QTest::newRow("selected and consented") << QStringLiteral("claude") << true << false << true;
    QTest::newRow("selected and consented profile") << QStringLiteral("claude") << true << true << true;
}

void TestNoAuthModelRouter::only_the_consented_default_harness_can_answer() {
    QFETCH(QString, selected);
    QFETCH(bool, consent);
    QFETCH(bool, explicit_profile);
    QFETCH(bool, can_answer);

    const QString feature = QString::fromLatin1(kFeatureAiChat);
    RouterState state;
    state.default_harness = selected;
    RouterHarness harness;
    harness.id = QStringLiteral("claude");
    harness.display_name = QStringLiteral("Claude Code");
    harness.enabled_for_terminal = true;
    harness.eligibility.usable = consent;
    harness.eligibility.usable_by_default = consent;
    harness.eligibility.state = consent ? fincept::harness::TerminalState::Ready
                                        : fincept::harness::TerminalState::ConsentNeeded;
    state.harnesses.append(harness);

    const QString context = QStringLiteral("saved-chat");
    if (explicit_profile) {
        RouterProfile profile;
        profile.id = QStringLiteral("old-claude");
        profile.provider = QStringLiteral("harness:claude");
        profile.model = QStringLiteral("sonnet");
        state.profiles.insert(profile.id, profile);
        state.assignments.insert(ModelRouter::assignment_key(feature, context), profile.id);
    }
    const RouteResult route = ModelRouter::resolve_with(state, feature, context);
    QCOMPARE(!route.chain.isEmpty(), can_answer);
    if (can_answer) {
        QCOMPARE(route.chain.constFirst().provider_id(), QStringLiteral("harness:claude"));
        QCOMPARE(route.chain.constFirst().reason, explicit_profile ? QStringLiteral("explicit")
                                                                    : QStringLiteral("harness_default"));
    }
}

QTEST_GUILESS_MAIN(TestNoAuthModelRouter)
#include "tst_no_auth_model_router.moc"
