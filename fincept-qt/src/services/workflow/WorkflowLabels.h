#pragma once

#include <QCoreApplication>
#include <QString>

namespace fincept::workflow {

// Only registry metadata belongs here. Node names, expressions, port IDs, parameter
// values and raw outputs are persisted and evaluated in their original form.
inline QString node_label(const QString& text) {
    if (text.isEmpty())
        return {};
    return QCoreApplication::translate("WorkflowNode", text.toUtf8().constData());
}

inline QString node_category_label(const QString& category) {
    const QString prefix = QStringLiteral("Data Source: ");
    return category.startsWith(prefix) ? node_label(prefix) + category.mid(prefix.size()) : node_label(category);
}

} // namespace fincept::workflow
