#pragma once

#include "no_auth/Config.h"

#include <QByteArray>
#include <QStringView>

namespace fincept::no_auth {

namespace detail {
bool is_hidden_entry(QStringView id);
QByteArray filter_hidden_panels(const QByteArray& state);
}

/// Screen, action, widget type, dataset, or legacy entry id. Always false in the regular build.
inline bool is_hidden(QStringView id) {
    if constexpr (kNoAuth)
        return detail::is_hidden_entry(id);
    return false;
}

/// Remove archived dock panels before handing the saved state to ADS.
inline QByteArray without_hidden_panels(const QByteArray& state) {
    if constexpr (kNoAuth)
        return detail::filter_hidden_panels(state);
    return state;
}

} // namespace fincept::no_auth
