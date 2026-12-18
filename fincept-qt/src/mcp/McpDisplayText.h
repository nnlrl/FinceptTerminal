#pragma once

#include <QCoreApplication>

namespace fincept::mcp {

// Display only. Never substitute these summaries into MCP tool schemas or external descriptions.
inline QString tool_summary(const QString& name) {
    if (name == QLatin1String("ui_overview"))
        return QCoreApplication::translate("McpToolSummary",
                                           "List windows, panels, dialogs and current terminal state.");
    if (name == QLatin1String("ui_open"))
        return QCoreApplication::translate("McpToolSummary", "Open a screen or list available screens.");
    if (name == QLatin1String("ui_snapshot"))
        return QCoreApplication::translate("McpToolSummary", "Inspect visible elements and control references.");
    if (name == QLatin1String("ui_act"))
        return QCoreApplication::translate("McpToolSummary", "Click, type, select or operate other controls.");
    if (name == QLatin1String("ui_read"))
        return QCoreApplication::translate("McpToolSummary",
                                           "Read tables, chart series, text and other element data in pages.");
    if (name == QLatin1String("ui_wait"))
        return QCoreApplication::translate("McpToolSummary", "Wait for a change in text, state or loading progress.");
    if (name == QLatin1String("ui_screenshot"))
        return QCoreApplication::translate("McpToolSummary", "Capture a window or element with secret fields masked.");
    if (name == QLatin1String("ui_workspace"))
        return QCoreApplication::translate("McpToolSummary", "Arrange panels and windows and manage saved layouts.");
    if (name == QLatin1String("ui_invoke"))
        return QCoreApplication::translate("McpToolSummary", "Run a terminal command on a panel or window.");
    if (name == QLatin1String("python"))
        return QCoreApplication::translate("McpToolSummary", "Run bundled Python analysis scripts.");
    if (name == QLatin1String("report"))
        return QCoreApplication::translate("McpToolSummary", "Create and edit reports.");
    return {};
}

} // namespace fincept::mcp
