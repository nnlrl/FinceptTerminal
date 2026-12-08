#pragma once

#include "no_auth/placeholder/PlaceholderData.h"

namespace fincept::no_auth::data_sources {

enum class CoinGeckoDataset { Global, Trending };
enum class CoinGeckoAccess { PreferDemo, RequireDemo };
inline constexpr char kCoinGeckoDemoCredential[] = "COINGECKO_DEMO_API_KEY";

QJsonDocument coingecko_overview_envelope(CoinGeckoDataset dataset, const QJsonDocument& response);
placeholder::LiveFn coingecko_overview_provider(CoinGeckoDataset dataset, CoinGeckoAccess access);

} // namespace fincept::no_auth::data_sources
