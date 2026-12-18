#pragma once

#include "config/AlpacaMarketDataCredentials.h"
#include "storage/secure/SecretRead.h"

#include <QProcessEnvironment>
#include <QStringList>

namespace fincept::nautilus_data {

inline constexpr char kDefaultSourceSetting[] = "nautilus_default_source";
inline constexpr char kDefaultSource[] = "yfinance";

inline constexpr char kAlpacaKey[] = "FINCEPT_NAUTILUS_ALPACA_KEY";
inline constexpr char kAlpacaSecret[] = "FINCEPT_NAUTILUS_ALPACA_SECRET";

inline constexpr char kSchwabKey[] = "FINCEPT_NAUTILUS_SCHWAB_KEY";
inline constexpr char kSchwabSecret[] = "FINCEPT_NAUTILUS_SCHWAB_SECRET";
inline constexpr char kSchwabAccessToken[] = "FINCEPT_NAUTILUS_SCHWAB_ACCESS_TOKEN";
inline constexpr char kSchwabStatus[] = "FINCEPT_NAUTILUS_SCHWAB_STATUS";

inline QStringList alpaca_credentials() {
    return {QLatin1String(kAlpacaKey), QLatin1String(kAlpacaSecret)};
}

// Only pass an entire pair. A partial override or a storage read failure
// must not select a different account. The source sees the canonical names.
template <typename ReadSecret>
void add_alpaca_credentials(QProcessEnvironment& env, ReadSecret read) {
    const auto key_name = QLatin1String(kAlpacaKey);
    const auto secret_name = QLatin1String(kAlpacaSecret);
    auto key = read(key_name);
    auto secret = read(secret_name);
    if (key.is_not_found() && secret.is_not_found()) {
        key = read(QLatin1String(services::equity::kAlpacaDataKey));
        secret = read(QLatin1String(services::equity::kAlpacaDataSecret));
    }
    if (key.found() && secret.found() && !key.value.trimmed().isEmpty() && !secret.value.trimmed().isEmpty()) {
        env.insert(key_name, key.value);
        env.insert(secret_name, secret.value);
    }
}

} // namespace fincept::nautilus_data
