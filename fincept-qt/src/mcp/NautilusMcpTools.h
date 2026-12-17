#pragma once

#include "python/PythonRunner.h"

#include <QObject>
#include <QStringList>

namespace fincept::mcp {

class McpProvider;
struct ToolContext;
struct ToolResult;

/// Discovers and relays the bundled Nautilus CLI over its JSON process boundary.
/// Construct and run discovery on the GUI thread; provider calls may come from any thread.
class NautilusMcpTools final : public QObject {
    Q_OBJECT

  public:
    using Ready = std::function<bool()>;
    using DefaultSource = std::function<QString()>;
    using Runner = std::function<void(const QString& command, const python::PythonRunner::RunOptions& options,
                                      python::PythonRunner::Callback done)>;

    using RefreshSchwab = std::function<void(std::function<void(QString code, QString message)>)>;

    NautilusMcpTools(McpProvider& provider, Ready ready, Runner run, QObject* parent = nullptr,
                     RefreshSchwab refresh_schwab = {}, DefaultSource default_source = {});

    /// Retry after provisioning, or after a failed discovery when the server starts.
    void discover(bool refresh = false);

  private:
    void accept_catalogue(python::PythonResult result);
    void call_cli(const QString& command, const QJsonObject& args, const ToolContext& context,
                  std::function<void(ToolResult)> done);

    McpProvider& provider_;
    Ready ready_;
    Runner run_;
    RefreshSchwab refresh_schwab_;
    DefaultSource default_source_;
    QStringList registered_;
    bool discovered_ = false;
    bool reported_unavailable_ = false;
    std::shared_ptr<std::atomic<bool>> discovery_cancel_;
};

} // namespace fincept::mcp
