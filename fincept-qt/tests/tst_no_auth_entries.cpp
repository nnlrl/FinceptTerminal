#include "app/DockStateFilter.h"
#include "core/command/CommandRegistry.h"
#include "core/command/CommandSeed.h"
#include "no_auth/Hidden.h"

#include <QtTest>

using fincept::command::CommandRegistry;
using fincept::no_auth::kNoAuth;

class NoAuthEntriesTest : public QObject {
    Q_OBJECT

  private slots:
    void saved_agent_run_obeys_command_search_visibility() {
        CommandRegistry commands;
        QVERIFY(!commands.register_provider("saved", [](const QString&, quint64, auto sink) {
            sink({
                {.id = "saved.agentrun.archive", .title = "Archived run", .group = "saved", .screen_id = "chat_mode"},
                {.id = "saved.note.archive", .title = "Archived note", .group = "saved", .screen_id = "notes"},
            }, true);
        }).isEmpty());
        QStringList ids;
        bool delivered = false;
        QVERIFY(commands.query_providers("archive", this, [&](quint64, const QString&, const QString&,
                                                             const auto& rows, bool final) {
            for (const auto& row : rows)
                ids.append(row.id);
            delivered = final;
        }) != 0);
        QTRY_VERIFY(delivered);
        QCOMPARE(ids.contains("saved.agentrun.archive"), !kNoAuth);
        QVERIFY(ids.contains("saved.note.archive"));
    }

    void archived_layout_omits_hidden_instances() {
        const QByteArray xml = R"(<?xml version="1.0"?><Area Current="quantlib#dup2"><Widget Name="quantlib#dup2"/><Widget Name="profile"/><Widget Name="markets"/></Area>)";
        const QStringList expected = kNoAuth ? QStringList{"markets"} : QStringList{"quantlib#dup2", "profile", "markets"};
        for (const auto& state : {xml, qCompress(xml)}) {
            const auto filtered = fincept::no_auth::without_hidden_panels(state);
            QCOMPARE(fincept::dock_state::widget_names(filtered), expected);
            if (kNoAuth) {
                const auto restored = state == xml ? filtered : qUncompress(filtered);
                QVERIFY(restored.contains("Current=\"\""));
            } else {
                QCOMPARE(filtered, state);
            }
        }
    }

    void command_search_omits_account_and_action_proxies() {
        CommandRegistry commands;
        commands.register_items(fincept::command::seed::all());
        for (const QString& id : QStringList{"screen:profile", "screen:support", "screen:chat_mode",
                                             "intent.report_problem", "shell.logout", "settings.cloud_sync", "settings.security"})
            QCOMPARE(commands.contains(id), !kNoAuth);

        for (const QString& id : QStringList{"billing.plans", "frame.toggle_chat_mode", "terminal.lock_now",
                                             "toolbar.account", "help.enterprise"}) {
            QCOMPARE(commands.register_item({.id = "action:" + id, .title = id, .group = "action"}), !kNoAuth);
            QCOMPARE(commands.register_item({.id = "shortcut:" + id, .title = id, .group = "action",
                                            .args = {{"action_id", id}}}), !kNoAuth);
        }
        QVERIFY(commands.contains("settings.profiles"));
        QVERIFY(commands.contains("screen:ai_chat"));
    }

    void command_search_hides_maritime_and_geopolitics_in_no_auth() {
        CommandRegistry commands;
        commands.register_items(fincept::command::seed::all());
        for (const QString& id : QStringList{"screen:maritime", "maritime.vessel", "docs.maritime",
                                             "screen:geopolitics", "geopolitics.monitor", "docs.geopolitics"})
            QCOMPARE(commands.contains(id), !kNoAuth);
        QVERIFY(commands.contains("screen:relationship_map"));
        QVERIFY(commands.contains("economics.fincept"));
    }

    void archived_workspace_drops_maritime_and_geopolitics() {
        const QByteArray state = R"(<Area><Widget Name="maritime#dup2"/><Widget Name="geopolitics"/><Widget Name="relationship_map"/></Area>)";
        const QStringList expected = kNoAuth ? QStringList{"relationship_map"}
                                             : QStringList{"maritime#dup2", "geopolitics", "relationship_map"};
        QCOMPARE(fincept::dock_state::widget_names(fincept::no_auth::without_hidden_panels(qCompress(state))),
                 expected);
    }

    void dashboard_and_macro_entries_use_the_shared_policy() {
        CommandRegistry commands;
        for (const QString& id : QStringList{"maritime_vessels", "geopolitics_events", "macro.wgb.sovereign-cds", "macro.wgb.credit-ratings",
                                             "macro.wgb.bond-spreads", "macro.wgb.yield-forecast"})
            QCOMPARE(commands.register_item({.id = id, .title = id, .group = "data"}), !kNoAuth);

        for (const QString& id : QStringList{"macro.wgb.country-detail", "macro.wgb.inverted-yields",
                                             "macro.wgb.central-bank-rates"})
            QVERIFY(commands.register_item({.id = id, .title = id, .group = "data"}));
    }

    void command_search_omits_quantlib_and_its_sections() {
        const QStringList modules{
            "core", "analysis", "curves", "economics", "instruments", "ml",
            "models", "numerical", "physics", "portfolio", "pricing", "regulatory",
            "risk", "scheduling", "solver", "statistics", "stochastic", "volatility",
        };
        CommandRegistry commands;
        commands.register_items(fincept::command::seed::all());
        QCOMPARE(commands.contains("screen:quantlib"), !kNoAuth);
        QCOMPARE(commands.contains("docs.quantlib"), !kNoAuth);
        for (const QString& module : modules)
            QCOMPARE(commands.contains("quantlib." + module), !kNoAuth);
        QVERIFY(commands.contains("screen:ai_quant_lab"));
    }
};

QTEST_GUILESS_MAIN(NoAuthEntriesTest)
#include "tst_no_auth_entries.moc"
