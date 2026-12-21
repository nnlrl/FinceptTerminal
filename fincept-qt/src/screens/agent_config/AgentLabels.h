#pragma once

#include "services/agents/AgentTypes.h"

#include <QCoreApplication>

namespace fincept::screens::agent_labels {

// The discovery catalog supplies English metadata. Only translate it at the
// presentation boundary: the editor, team payloads and saved configs use raw AgentInfo.
inline QString text(const QString& source) {
    if (source.isEmpty())
        return {};
    return QCoreApplication::translate("BuiltinAgent", source.toUtf8().constData());
}

inline QString name(const services::AgentInfo& agent) {
    return agent.provider == QLatin1String("local") ? text(agent.name) : agent.name;
}

inline QString description(const services::AgentInfo& agent) {
    return agent.provider == QLatin1String("local") ? text(agent.description) : agent.description;
}

inline QString category(const services::AgentInfo& agent) {
    return agent.provider == QLatin1String("local") ? text(agent.category) : agent.category;
}

inline QString member(const services::AgentInfo& agent) {
    return QStringLiteral("%1 [%2]").arg(name(agent), category(agent));
}

inline QString selector(const services::AgentInfo& agent) {
    return QStringLiteral("[%1] %2").arg(category(agent), name(agent));
}

} // namespace fincept::screens::agent_labels
