#pragma once

#include <QStringList>

namespace fincept::nautilus_data {

inline constexpr char kDefaultSourceSetting[] = "nautilus_default_source";

inline constexpr char kAlpacaKey[] = "FINCEPT_NAUTILUS_ALPACA_KEY";
inline constexpr char kAlpacaSecret[] = "FINCEPT_NAUTILUS_ALPACA_SECRET";

inline constexpr char kSchwabKey[] = "FINCEPT_NAUTILUS_SCHWAB_KEY";
inline constexpr char kSchwabSecret[] = "FINCEPT_NAUTILUS_SCHWAB_SECRET";
inline constexpr char kSchwabAccessToken[] = "FINCEPT_NAUTILUS_SCHWAB_ACCESS_TOKEN";
inline constexpr char kSchwabStatus[] = "FINCEPT_NAUTILUS_SCHWAB_STATUS";

inline QStringList alpaca_credentials() {
    return {QLatin1String(kAlpacaKey), QLatin1String(kAlpacaSecret)};
}

} // namespace fincept::nautilus_data
