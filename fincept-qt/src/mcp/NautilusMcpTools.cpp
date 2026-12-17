#include "mcp/NautilusMcpTools.h"

#include "config/NautilusDataCredentials.h"
#include "core/logging/Logger.h"
#include "mcp/AsyncDispatch.h"
#include "mcp/McpProvider.h"

#include <QDeadlineTimer>
#include <QJsonDocument>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>

namespace fincept::mcp {

namespace {

constexpr char kNautilusMcpTag[] = "NautilusMcp";
constexpr int kDescribeTimeoutMs = 5000;
// The existing Claude Code / Codex chat harness gives an MCP call 300 seconds.
constexpr int kCallTimeoutMs = 290000;
constexpr int kCancelPollMs = 100;
// Covers the launcher's bounded Docker create and cleanup commands.
constexpr int kSandboxTerminationGraceMs = 10000;
constexpr qint64 kDescribeOutputBytes = 256 * 1024;
constexpr qint64 kCallOutputBytes = 16 * 1024 * 1024;

python::PythonRunner::RunOptions cli_options(QByteArray input, int timeout_ms, qint64 max_output_bytes) {
    python::PythonRunner::RunOptions options;
    options.expect_json = false; // Parse the whole stdout document, including nonzero exit envelopes.
    options.stdin_data = std::move(input);
    options.timeout_ms = timeout_ms;
    options.credential_allowlist = QStringList{};
    options.max_output_bytes = max_output_bytes;
    return options;
}

bool valid_schema(const QJsonObject& schema) {
    if (schema.value("type") != QStringLiteral("object") || !schema.value("properties").isObject())
        return false;
    const QJsonObject properties = schema.value("properties").toObject();
    for (auto it = properties.constBegin(); it != properties.constEnd(); ++it) {
        if (!it.value().isObject() && !it.value().isBool())
            return false;
    }
    const auto additional = schema.value("additionalProperties");
    if (!additional.isUndefined() && !additional.isBool() && !additional.isObject())
        return false;
    if (!schema.contains("required"))
        return true;
    if (!schema.value("required").isArray())
        return false;
    QSet<QString> required;
    for (const auto& value : schema.value("required").toArray()) {
        const QString name = value.toString();
        if (!value.isString() || !properties.contains(name) || required.contains(name))
            return false;
        required.insert(name);
    }
    return true;
}

ToolResult decode_call_result(const python::PythonResult& result) {
    if (result.exit_code < 0)
        return ToolResult::fail(QStringLiteral("Nautilus CLI process did not complete."));
    const auto document = QJsonDocument::fromJson(result.output.toUtf8());
    if (!document.isObject())
        return ToolResult::fail(QStringLiteral("Nautilus CLI returned an invalid JSON response."));
    const auto output = document.object();
    if (result.success && result.exit_code == 0)
        return ToolResult::ok_data(output);
    const QString code = output.value("code").toString();
    const QString error = output.value("error").toString();
    if ((result.exit_code == 1 || result.exit_code == 2) && !error.isEmpty() && !code.isEmpty()) {
        // Retain the CLI's code and message in the MCP error text.
        const QString detail = QString::fromUtf8(document.toJson(QJsonDocument::Compact));
        const QString text = result.exit_code == 2 ? detail : QStringLiteral("Nautilus internal error: ") + detail;
        return ToolResult::fail(text);
    }
    return ToolResult::fail(QStringLiteral("Nautilus CLI exited unexpectedly (status %1).").arg(result.exit_code));
}

} // namespace

NautilusMcpTools::NautilusMcpTools(McpProvider& provider, Ready ready, Runner run, QObject* parent,
                                   RefreshSchwab refresh_schwab, DefaultSource default_source)
    : QObject(parent), provider_(provider), ready_(std::move(ready)), run_(std::move(run)),
      refresh_schwab_(std::move(refresh_schwab)), default_source_(std::move(default_source)) {}

void NautilusMcpTools::discover(bool refresh) {
    if (refresh) {
        if (discovery_cancel_)
            discovery_cancel_->store(true);
        discovery_cancel_.reset();
        for (const QString& name : registered_)
            provider_.unregister_tool(name);
        registered_.clear();
        discovered_ = false;
    }
    if (discovered_ || discovery_cancel_)
        return;
    if (!ready_()) {
        if (!reported_unavailable_) {
            LOG_INFO(kNautilusMcpTag, "Nautilus MCP tools unavailable: Python environment is not ready.");
            reported_unavailable_ = true;
        }
        return;
    }
    reported_unavailable_ = false;

    auto options = cli_options(QByteArrayLiteral("{}"), kDescribeTimeoutMs, kDescribeOutputBytes);
    const auto cancel = std::make_shared<std::atomic<bool>>(false);
    discovery_cancel_ = cancel;
    options.cancel_token = cancel;
    run_(QStringLiteral("describe"), options, [self = QPointer(this), cancel](python::PythonResult result) {
        if (!self || cancel->load())
            return;
        self->discovery_cancel_.reset();
        self->accept_catalogue(std::move(result));
    });
}

void NautilusMcpTools::accept_catalogue(python::PythonResult result) {
    if (!result.success || result.exit_code != 0) {
        LOG_WARN(kNautilusMcpTag, QStringLiteral("Nautilus MCP discovery failed (exit %1).").arg(result.exit_code));
        return;
    }
    const auto catalogue = QJsonDocument::fromJson(result.output.toUtf8()).object().value("commands");
    if (!catalogue.isArray()) {
        LOG_WARN(kNautilusMcpTag, "Nautilus MCP discovery did not return a command array.");
        return;
    }

    static const QRegularExpression valid_name(QStringLiteral("\\A[a-zA-Z0-9_-]{1,50}\\z"));
    std::vector<ToolDef> tools;
    QSet<QString> names;
    QStringList published;
    for (const auto& value : catalogue.toArray()) {
        const auto entry = value.toObject();
        const QString name = entry.value("name").toString();
        const QString description = entry.value("description").toString();
        const QString exposure = entry.value("exposure").toString();
        const auto schema = entry.value("inputSchema").toObject();
        if (!valid_name.match(name).hasMatch() || names.contains(name) || description.trimmed().isEmpty() ||
            (exposure != QStringLiteral("local") && exposure != QStringLiteral("mcp")) || !valid_schema(schema) ||
            (exposure == QStringLiteral("mcp") && name == QStringLiteral("describe"))) {
            LOG_WARN(kNautilusMcpTag, "Nautilus MCP discovery returned an invalid command definition.");
            return;
        }
        names.insert(name);
        if (exposure != QStringLiteral("mcp"))
            continue;

        ToolDef tool;
        tool.name = name;
        tool.description = description;
        tool.category = QStringLiteral("analytics");
        tool.input_schema.delegated_json = schema;
        tool.default_timeout_ms = kCallTimeoutMs;
        tool.async_handler = [owner = QPointer(this), name](const QJsonObject& args, ToolContext ctx,
                                                           std::shared_ptr<QPromise<ToolResult>> promise) {
            AsyncDispatch::callback_to_promise(owner, ctx, std::move(promise), [owner, name, args, ctx](auto resolve) {
                if (!owner) {
                    resolve(ToolResult::fail(QStringLiteral("Nautilus MCP tools are unavailable.")));
                    return;
                }
                owner->call_cli(name, args, ctx, std::move(resolve));
            });
        };
        published.append(name);
        tools.push_back(std::move(tool));
    }

    if (!provider_.register_tools_if_new(std::move(tools))) {
        LOG_WARN(kNautilusMcpTag, "Nautilus MCP discovery conflicts with a registered tool.");
        return;
    }
    registered_ = std::move(published);
    discovered_ = true;
    LOG_INFO(kNautilusMcpTag, QStringLiteral("Registered %1 Nautilus MCP tools.").arg(registered_.size()));
}

void NautilusMcpTools::call_cli(const QString& command, const QJsonObject& args, const ToolContext& context,
                               std::function<void(ToolResult)> done) {
    if (context.cancelled()) {
        done(ToolResult::fail(QStringLiteral("Nautilus call was cancelled.")));
        return;
    }
    if (!registered_.contains(command) || !ready_()) {
        done(ToolResult::fail(QStringLiteral("Nautilus MCP tools are unavailable.")));
        return;
    }

    QJsonObject resolved = args;
    const bool ingest = command == QStringLiteral("ingest_data");
    const bool uses_data = command == QStringLiteral("run_backtest") || command == QStringLiteral("validate_strategy");
    if (default_source_) {
        if (ingest && !resolved.contains("source")) {
            const QString source = default_source_();
            if (!source.isEmpty())
                resolved.insert("source", source);
        } else if (uses_data && resolved.value("data").isObject()) {
            auto data = resolved.value("data").toObject();
            if (!data.contains("source")) {
                const QString source = default_source_();
                if (!source.isEmpty()) {
                    data.insert("source", source);
                    resolved.insert("data", data);
                }
            }
        }
    }
    auto options = cli_options(QJsonDocument(resolved).toJson(QJsonDocument::Compact),
                               std::min(context.timeout_ms, kCallTimeoutMs), kCallOutputBytes);
    const bool list = command == QStringLiteral("list_datasets");
    if (command == QStringLiteral("run_backtest"))
        options.termination_grace_ms = kSandboxTerminationGraceMs;
    const bool schwab = ingest && resolved.value("source") == QStringLiteral("schwab");
    if (list || (ingest && resolved.value("source") == QStringLiteral("alpaca")))
        options.credential_allowlist = nautilus_data::alpaca_credentials();
    if (list || schwab)
        options.credential_allowlist->append(QLatin1String(nautilus_data::kSchwabStatus));
    if (schwab)
        options.credential_allowlist->append(QLatin1String(nautilus_data::kSchwabAccessToken));
    const auto cancel = std::make_shared<std::atomic<bool>>(false);
    options.cancel_token = cancel;
    auto* poll = new QTimer(this);
    connect(poll, &QTimer::timeout, poll, [poll, cancel, context]() {
        if (context.cancelled()) {
            cancel->store(true);
            poll->stop();
        }
    });
    poll->start(kCancelPollMs);
    auto finish = [poll = QPointer(poll), done = std::move(done)](ToolResult result) {
        if (poll) {
            poll->stop();
            poll->deleteLater();
        }
        done(std::move(result));
    };
    const QDeadlineTimer deadline(options.timeout_ms);
    run_(command, options,
         [self = QPointer(this), schwab, command, options, deadline, finish](python::PythonResult result) {
        const auto response = QJsonDocument::fromJson(result.output.toUtf8()).object();
        if (!self || !schwab || !self->refresh_schwab_ || result.exit_code != 2 ||
            response.value("code") != QStringLiteral("schwab_refresh_required") ||
            options.cancel_token->load() || deadline.hasExpired()) {
            finish(decode_call_result(result));
            return;
        }
        // The CLI asks for refresh only after finding an uncached interval.
        self->refresh_schwab_([self, command, options, deadline, finish](const QString& code, const QString& message) {
            if (!self || options.cancel_token->load() || deadline.hasExpired()) {
                finish(ToolResult::fail(QStringLiteral("Nautilus Schwab request did not complete.")));
                return;
            }
            if (!code.isEmpty()) {
                const QJsonObject error{{"code", code}, {"error", message}};
                finish(ToolResult::fail(QString::fromUtf8(QJsonDocument(error).toJson(QJsonDocument::Compact))));
                return;
            }
            auto retry = options;
            retry.timeout_ms = static_cast<int>(qMax<qint64>(1, deadline.remainingTime()));
            self->run_(command, retry, [finish](python::PythonResult retried) {
                finish(decode_call_result(retried));
            });
        });
    });
}

} // namespace fincept::mcp
