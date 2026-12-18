#pragma once

#include <QCoreApplication>
#include <QString>

namespace fincept::screens::alpha_arena {

// Only for venue/arena enums. Never apply to model text or raw audit entries.
inline QString arena_label(const QString& code) {
    return code.isEmpty() ? code : QCoreApplication::translate("ArenaStatus", code.toUtf8().constData());
}

} // namespace fincept::screens::alpha_arena
