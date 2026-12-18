#include "config/NautilusDataCredentials.h"
#include "mcp/McpProvider.h"
#include "mcp/NautilusMcpTools.h"
#include "mcp/TerminalMcpBridge.h"

#include <QJsonDocument>
#include <QtTest/QTest>

using namespace fincept::mcp;
using fincept::python::PythonResult;

// No terminal bridge or UI is running in this test process.
bool TerminalMcpBridge::is_destructive_allowed() {
    return false;
}

namespace {

QJsonObject object(const QByteArray& json) {
    return QJsonDocument::fromJson(json).object();
}

PythonResult reply(QString output, int code = 0) {
    return {code == 0, std::move(output), {}, code};
}

} // namespace

class TestNautilusMcp : public QObject {
    Q_OBJECT

  private slots:
    void discovery_and_call_preserve_the_cli_contract() {
        auto& provider = McpProvider::instance();
        const QJsonObject input_schema = object(R"({
            "type":"object", "properties":{
                "config":{"type":"object","properties":{"count":{"type":"integer","default":10}}},
                "name":{"type":"string","default":"fixture"}
            }, "required":[], "additionalProperties":false
        })");
        const QJsonObject input = object(R"({"config":{},"extra":[true,null,{"name":"测试"}]})");
        const QJsonObject output = object(R"({"metrics":{"fills":4},"equity":[1.25,2.5],"extra":null})");
        const QString name = QStringLiteral("new_nautilus_command");
        NautilusMcpTools tools(provider, [] { return true; },
                               [&](const QString& command, const auto& options, auto done) {
            QVERIFY(!options.expect_json);
            QVERIFY(options.credential_allowlist.has_value());
            QVERIFY(options.credential_allowlist->isEmpty());
            if (command == QStringLiteral("describe")) {
                QCOMPARE(options.stdin_data, QByteArray("{}"));
                const QJsonObject exposed{{"name", name}, {"description", "New command."},
                                          {"inputSchema", input_schema}, {"exposure", "mcp"}};
                const QJsonObject local{{"name", "local_only"}, {"description", "Private command."},
                                        {"inputSchema", input_schema}, {"exposure", "local"}};
                const QJsonObject catalog{{"commands", QJsonArray{exposed, local}}};
                done(reply(QString::fromUtf8(QJsonDocument(catalog).toJson())));
                return;
            }
            QCOMPARE(command, name);
            QCOMPARE(object(options.stdin_data), input);
            done(reply(QString::fromUtf8(QJsonDocument(output).toJson())));
        });
        tools.discover();
        QTRY_VERIFY(provider.has_tool(name));
        QVERIFY(!provider.has_tool(QStringLiteral("local_only")));
        QCOMPARE(provider.find_tool(name)->input_schema, input_schema);
        const auto future = provider.call_tool_async(name, input);
        QTRY_VERIFY(future.isFinished());
        QVERIFY(future.result().success);
        QCOMPARE(future.result().data, QJsonValue(output));
    }

    void alpaca_market_data_credentials_are_reused_as_an_indivisible_pair() {
        using namespace fincept;
        using namespace fincept::nautilus_data;

        const QString key = QLatin1String(kAlpacaKey);
        const QString secret = QLatin1String(kAlpacaSecret);
        const QString market_key = QLatin1String(services::equity::kAlpacaDataKey);
        const QString market_secret = QLatin1String(services::equity::kAlpacaDataSecret);
        QHash<QString, SecretRead> stored{
            {market_key, SecretRead::found_value(QStringLiteral("market-key"))},
            {market_secret, SecretRead::found_value(QStringLiteral("market-secret"))},
        };
        QStringList reads;
        const auto read = [&](const QString& name) {
            reads.append(name);
            return stored.value(name);
        };
        QProcessEnvironment env;
        add_alpaca_credentials(env, read);
        QCOMPARE(env.value(key), QStringLiteral("market-key"));
        QCOMPARE(env.value(secret), QStringLiteral("market-secret"));
        QVERIFY(!env.contains(market_key));
        QVERIFY(!env.contains(market_secret));
        QCOMPARE(reads, (QStringList{key, secret, market_key, market_secret}));

        stored.insert(key, SecretRead::found_value(QStringLiteral("override-key")));
        env.clear();
        reads.clear();
        add_alpaca_credentials(env, read);
        QVERIFY(env.isEmpty());
        QCOMPARE(reads, (QStringList{key, secret}));

        stored.insert(secret, SecretRead::found_value(QStringLiteral("override-secret")));
        add_alpaca_credentials(env, read);
        QCOMPARE(env.value(key), QStringLiteral("override-key"));
        QCOMPARE(env.value(secret), QStringLiteral("override-secret"));

        stored.remove(key);
        stored.insert(secret, SecretRead::failure(SecretRead::Error::Io));
        env.clear();
        add_alpaca_credentials(env, read);
        QVERIFY(env.isEmpty());
    }

    void historical_credentials_are_scoped_and_schwab_refresh_is_lazy() {
        int refreshes = 0;
        bool fail_next_schwab = false;
        QString default_source = QStringLiteral("schwab");
        QJsonObject launched;
        auto& provider = McpProvider::instance();
        NautilusMcpTools tools(provider, [] { return true; },
                               [&](const QString& command, const auto& options, auto done) {
            QVERIFY(options.credential_allowlist.has_value());
            if (command == QStringLiteral("describe")) {
                QVERIFY(options.credential_allowlist->isEmpty());
                done(reply(QStringLiteral(R"({"commands":[
                    {"name":"list_datasets","description":"List.","inputSchema":{"type":"object","properties":{}},"exposure":"mcp"},
                    {"name":"ingest_data","description":"Ingest.","inputSchema":{"type":"object","properties":{}},"exposure":"mcp"},
                    {"name":"run_backtest","description":"Run.","inputSchema":{"type":"object","properties":{}},"exposure":"mcp"}
                ]})")));
                return;
            }
            launched = object(options.stdin_data);
            const bool needs_alpaca = command == QStringLiteral("list_datasets") ||
                (command == QStringLiteral("ingest_data") &&
                 object(options.stdin_data).value("source") == QStringLiteral("alpaca"));
            auto allowed = needs_alpaca ? fincept::nautilus_data::alpaca_credentials() : QStringList{};
            const bool needs_schwab = command == QStringLiteral("ingest_data") &&
                object(options.stdin_data).value("source") == QStringLiteral("schwab");
            if (needs_schwab || command == QStringLiteral("list_datasets"))
                allowed << QLatin1String(fincept::nautilus_data::kSchwabStatus);
            if (needs_schwab)
                allowed << QLatin1String(fincept::nautilus_data::kSchwabAccessToken);
            QCOMPARE(*options.credential_allowlist, allowed);
            if (needs_schwab && fail_next_schwab) {
                fail_next_schwab = false;
                done(reply(QStringLiteral(R"({"error":"Access expired.","code":"schwab_refresh_required"})"), 2));
                return;
            }
            done(reply(QStringLiteral("{}")));
        }, nullptr, [&](auto done) {
            ++refreshes;
            done({}, {});
        }, [&] { return default_source; });
        tools.discover();
        QTRY_VERIFY(provider.has_tool(QStringLiteral("list_datasets")));
        for (const auto& [command, input] : QList<QPair<QString, QJsonObject>>{
                 {"list_datasets", {}},
                 {"ingest_data", {{"source", "alpaca"}}},
                 {"ingest_data", {{"source", "schwab"}}},
                 {"run_backtest", {{"data", QJsonObject{{"source", "alpaca"}}}}},
             }) {
            const auto call = provider.call_tool_async(command, input);
            QTRY_VERIFY(call.isFinished());
            QVERIFY(call.result().success);
        }
        QCOMPARE(refreshes, 0);
        fail_next_schwab = true;
        const auto call = provider.call_tool_async(QStringLiteral("ingest_data"), {});
        QTRY_VERIFY(call.isFinished());
        QVERIFY(call.result().success);
        QCOMPARE(launched.value("source").toString(), QStringLiteral("schwab"));
        QCOMPARE(refreshes, 1);

        default_source = QStringLiteral("alpaca");
        const auto run = provider.call_tool_async(QStringLiteral("run_backtest"),
                                                  {{"data", QJsonObject{{"snapshot_id", "fixture"}}}});
        QTRY_VERIFY(run.isFinished());
        QVERIFY(run.result().success);
        QCOMPARE(launched.value("data").toObject().value("source").toString(), QStringLiteral("alpaca"));
        QCOMPARE(refreshes, 1);

        default_source = QStringLiteral("yfinance");
        const auto daily = provider.call_tool_async(QStringLiteral("ingest_data"), {});
        QTRY_VERIFY(daily.isFinished());
        QVERIFY(daily.result().success);
        QCOMPARE(launched.value("source").toString(), QStringLiteral("yfinance"));

        default_source.clear();
        const auto required = provider.call_tool_async(QStringLiteral("ingest_data"), {});
        QTRY_VERIFY(required.isFinished());
        QVERIFY(required.result().success);
        QVERIFY(launched.contains("source"));
        QVERIFY(launched.value("source").toString().isEmpty());
        QCOMPARE(refreshes, 1);
    }

    void missing_runtime_and_invalid_discovery_leave_existing_tools_available() {
        auto& provider = McpProvider::instance();
        ToolDef existing;
        existing.name = QStringLiteral("existing_tool");
        existing.handler = [](const QJsonObject&) { return ToolResult::ok(QStringLiteral("existing")); };
        provider.register_tool(existing);

        bool ready = false;
        int calls = 0;
        const QString fresh = QStringLiteral(
            R"({"name":"fresh_tool","description":"New.","inputSchema":{"type":"object","properties":{}},"exposure":"mcp"})");
        auto catalog = [&fresh](QString second) {
            return QStringLiteral(R"({"commands":[%1,%2]})").arg(fresh, second);
        };
        QString description;
        int exit = 0;
        NautilusMcpTools tools(provider, [&ready] { return ready; },
                               [&](const QString& command, const auto&, auto done) {
            QCOMPARE(command, QStringLiteral("describe"));
            ++calls;
            done(reply(description, exit));
        });

        tools.discover();
        QCOMPARE(calls, 0);
        QCOMPARE(provider.tool_count(), std::size_t{1});

        ready = true;
        for (const QString& invalid : {
                 QStringLiteral("not JSON"),
                 catalog(QStringLiteral(R"({"name":"broken"})")),
                 catalog(fresh),
                 catalog(QString(fresh).replace("fresh_tool", "existing_tool")),
                 catalog(QString(fresh).replace("fresh_tool", "describe")),
                 catalog(QString(fresh).replace("fresh_tool", "invalid/path")),
             }) {
            description = invalid;
            tools.discover();
            QCOMPARE(provider.tool_count(), std::size_t{1});
        }

        description = QStringLiteral(R"({"commands":[%1]})").arg(fresh);
        exit = 1;
        tools.discover();
        QCOMPARE(provider.tool_count(), std::size_t{1});

        exit = 0;
        tools.discover();
        QTRY_VERIFY(provider.has_tool(QStringLiteral("fresh_tool")));
        ready = false;
        tools.discover(true);
        QCOMPARE(provider.tool_count(), std::size_t{1});
        QVERIFY(provider.has_tool(QStringLiteral("existing_tool")));
    }

    void cli_errors_retain_the_user_and_internal_classifications() {
        auto& provider = McpProvider::instance();
        const QString name = QStringLiteral("report_fixture");
        PythonResult result;
        NautilusMcpTools tools(provider, [] { return true; },
                               [&](const QString& command, const auto& options, auto done) {
            QCOMPARE(options.stdin_data, QByteArray("{}"));
            if (command == QStringLiteral("describe")) {
                done(reply(QStringLiteral(R"({"commands":[{"name":"report_fixture","description":"Report.",
                           "inputSchema":{"type":"object","properties":{}},"exposure":"mcp"}]})")));
            } else {
                QCOMPARE(command, name);
                done(result);
            }
        });
        tools.discover();
        QTRY_VERIFY(provider.has_tool(name));

        result = reply(QStringLiteral(R"({"error":"Missing run.","code":"run_not_found"})"), 2);
        const auto user = provider.call_tool_async(name, {});
        QTRY_VERIFY(user.isFinished());
        QVERIFY(!user.result().success);
        QCOMPARE(object(user.result().error.toUtf8()), object(result.output.toUtf8()));

        result = reply(QStringLiteral(R"({"error":"Nautilus failed.","code":"internal_error"})"), 1);
        const auto internal = provider.call_tool_async(name, {});
        QTRY_VERIFY(internal.isFinished());
        QVERIFY(!internal.result().success);
        QVERIFY(internal.result().error.contains(QStringLiteral("Nautilus internal error")));
        QVERIFY(internal.result().error.contains(QStringLiteral("internal_error")));
        QVERIFY(internal.result().error.contains(QStringLiteral("Nautilus failed.")));

        result = reply(QStringLiteral(R"(stray stdout
{"result":"invalid"})"));
        const auto malformed = provider.call_tool_async(name, {});
        QTRY_VERIFY(malformed.isFinished());
        QVERIFY(!malformed.result().success);
        QVERIFY(malformed.result().error.contains(QStringLiteral("invalid JSON")));

        result = {};
        const auto failed_to_launch = provider.call_tool_async(name, {});
        QTRY_VERIFY(failed_to_launch.isFinished());
        QVERIFY(!failed_to_launch.result().success);
        QVERIFY(failed_to_launch.result().error.contains(QStringLiteral("did not complete")));
    }

    void cancellation_reaches_the_underlying_process() {
        auto& provider = McpProvider::instance();
        const QString name = QStringLiteral("long_backtest");
        std::shared_ptr<std::atomic<bool>> process_cancel;
        fincept::python::PythonRunner::Callback complete;
        NautilusMcpTools tools(provider, [] { return true; },
                               [&](const QString& command, const auto& options, auto done) {
            if (command == QStringLiteral("describe")) {
                done(reply(QStringLiteral(R"({"commands":[{"name":"long_backtest","description":"Backtest.",
                           "inputSchema":{"type":"object","properties":{}},"exposure":"mcp"}]})")));
            } else {
                QCOMPARE(command, name);
                process_cancel = options.cancel_token;
                complete = std::move(done);
            }
        });
        tools.discover();
        QTRY_VERIFY(provider.has_tool(name));

        bool cancelled = false;
        ToolContext context;
        context.is_cancelled = [&cancelled] { return cancelled; };
        const auto call = provider.call_tool_async(name, {}, context);
        QTRY_VERIFY(process_cancel);
        QVERIFY(!process_cancel->load());
        cancelled = true;
        QTRY_VERIFY(process_cancel->load());
        QTRY_VERIFY(call.isFinished());
        QVERIFY(!call.result().success);
        complete({});
    }

    void cleanup() {
        McpProvider::instance().clear();
    }
};

QTEST_GUILESS_MAIN(TestNautilusMcp)
#include "tst_nautilus_mcp.moc"
