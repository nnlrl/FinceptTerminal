#pragma once

#include <QCoreApplication>
#include <QString>

namespace fincept::screens {

// Translate only known deployment codes. CSV, raw log messages and order values
// retain the engine's original text.
inline QString deployment_label(const QString& code) {
    return code.isEmpty() ? code : QCoreApplication::translate("AlgoDeployment", code.toUtf8().constData());
}

} // namespace fincept::screens
