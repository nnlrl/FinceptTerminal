#pragma once

#include <QStringList>

namespace fincept::nautilus_data {

inline constexpr char kAlpacaKey[] = "FINCEPT_NAUTILUS_ALPACA_KEY";
inline constexpr char kAlpacaSecret[] = "FINCEPT_NAUTILUS_ALPACA_SECRET";

inline QStringList alpaca_credentials() {
    return {QLatin1String(kAlpacaKey), QLatin1String(kAlpacaSecret)};
}

} // namespace fincept::nautilus_data
