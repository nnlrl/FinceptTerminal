#include "no_auth/data_sources/DataSources.h"
#include "no_auth/data_sources/providers/CompanyCalendar.h"
#include "no_auth/data_sources/providers/EconomicCalendar.h"
#include "no_auth/data_sources/providers/CboeVixSettlement.h"
#include "no_auth/data_sources/providers/CoinGeckoOverview.h"
#include "no_auth/data_sources/providers/YahooEquityResearch.h"

#include "services/economics/PublicMacro.h"
#include "services/equity_market_data/AlpacaIexFeed.h"
#include "services/rates/PublicYieldCurves.h"

namespace fincept::no_auth::data_sources {

using services::macro::public_macro_provider;
using CurveSource = services::rates::Source;
using services::rates::yield_curve_provider;

const QList<Dataset>& catalog() {
    static const QList<Dataset> entries{
        // NNL-162 — Yield curves
        {"rates.treasury", "Dashboard · Yield curves", "Treasury yield curve", "us", "US", "us-treasury",
         {{"us-treasury", "U.S. Treasury", {}, {}, yield_curve_provider(CurveSource::Treasury)},
          {"fred", "FRED", "FRED_API_KEY", {}, yield_curve_provider(CurveSource::Fred)}}},
        {"rates.euro_curve", "Dashboard · Yield curves", "Euro area yield curve", "eu", "Euro area", "ecb",
         {{"ecb", "ECB Data Portal", {}, {}, yield_curve_provider(CurveSource::Ecb)}}},
        {"rates.china_curve", "Dashboard · Yield curves", "China government yield curve", "cn", "China A-shares",
         "akshare", {{"akshare", "ChinaBond", {}, {}, yield_curve_provider(CurveSource::ChinaBond)}}},

        // NNL-163 — VIX
        {"volatility.vix_futures", "Dashboard · Volatility", "VIX futures", "us", "US", "cboe-settlement",
         {{"cboe-settlement", "Cboe VIX futures settlements", {}, {}, fetch_cboe_vix_settlement},
          {"cboe-cdn", "Cboe CDN", {}, "The endpoint blocks public requests (Cloudflare).", {}}}},

        // NNL-164 — Crypto
        {"crypto.global", "Dashboard · Crypto", "Global crypto market", "global", "Global", "coingecko",
         {{"coingecko", "CoinGecko public API", {}, {},
           coingecko_overview_provider(CoinGeckoDataset::Global, CoinGeckoAccess::PreferDemo)},
          {"coingecko-demo", "CoinGecko Demo API", kCoinGeckoDemoCredential, {},
           coingecko_overview_provider(CoinGeckoDataset::Global, CoinGeckoAccess::RequireDemo)}}},
        {"crypto.trending", "Dashboard · Crypto", "Trending cryptocurrencies", "global", "Global", "coingecko",
         {{"coingecko", "CoinGecko public API", {}, {},
           coingecko_overview_provider(CoinGeckoDataset::Trending, CoinGeckoAccess::PreferDemo)},
          {"coingecko-demo", "CoinGecko Demo API", kCoinGeckoDemoCredential, {},
           coingecko_overview_provider(CoinGeckoDataset::Trending, CoinGeckoAccess::RequireDemo)}}},

        // NNL-165 — Economic calendars
        {"calendar.economic", "Calendars · Dashboard", "Economic calendar", "us", "US / global", "forex-factory",
         {{"forex-factory", "Forex Factory", {}, {}, fetch_forex_factory_calendar},
          {"nasdaq", "Nasdaq economic events", {}, {}, fetch_nasdaq_economic_calendar}}},
        {"calendar.economic", "Calendars · Dashboard", "Economic calendar", "cn", "China A-shares", "akshare",
         {{"akshare", "WallstreetCN China macro calendar", {}, {}, fetch_china_economic_calendar}}},
        {"macro.upcoming-events", "Macro", "Upcoming economic events", "us", "US / global", "forex-factory",
         {{"forex-factory", "Forex Factory", {}, {}, fetch_forex_factory_calendar},
          {"nasdaq", "Nasdaq economic events", {}, {}, fetch_nasdaq_economic_calendar}}},
        {"macro.upcoming-events", "Macro", "Upcoming economic events", "cn", "China A-shares", "akshare",
         {{"akshare", "WallstreetCN China macro calendar", {}, {}, fetch_china_economic_calendar}}},

        // NNL-166 — Company calendars
        {"calendar.earnings", "Calendars · Dashboard", "Earnings calendar", "us", "US", "nasdaq",
         {{"nasdaq", "Nasdaq earnings calendar", {}, {}, fetch_nasdaq_earnings},
          {"finnhub", "Finnhub", "FINNHUB_API_KEY", {}, fetch_finnhub_earnings}}},
        {"calendar.earnings", "Calendars · Dashboard", "Earnings calendar", "cn", "China A-shares", "akshare",
         {{"akshare", "Eastmoney disclosures (AKShare)", {}, {}, fetch_china_earnings}}},
        {"calendar.ipos", "Calendars", "IPO calendar", "us", "US", "nasdaq",
         {{"nasdaq", "Nasdaq IPO calendar", {}, {}, fetch_nasdaq_ipos}}},
        {"calendar.splits", "Calendars", "Stock split calendar", "us", "US", "nasdaq",
         {{"nasdaq", "Nasdaq splits calendar", {}, {}, fetch_nasdaq_splits}}},

        // NNL-167 — Equity Research
        {"analyst.overview", "Equity Research", "Analyst overview", "us", "US", "yahoo",
         {{"yahoo", "Yahoo Finance via yfinance", {}, {}, fetch_yahoo_analyst}}},
        {"options.chain", "Equity Research", "Options chain", "us", "US", "yahoo",
         {{"yahoo", "Yahoo Finance via yfinance", {}, {}, fetch_yahoo_options},
          {"cboe-cdn", "Cboe delayed quotes", {}, "The endpoint blocks public requests (Cloudflare).", {}}}},
        {"ownership.overview", "Equity Research", "Ownership overview", "us", "US", "yahoo",
         {{"yahoo", "Yahoo Finance via yfinance", {}, {}, fetch_yahoo_ownership},
          {"sec-edgar", "SEC EDGAR", {}, "Requires a contact User-Agent and a holdings adapter.", {}}}},

        // NNL-170 — U.S. equity prints and top of book
        {"equity.trades", "Equity Trading · Dashboard", "Trades", "us", "US", "alpaca-iex",
         {{"alpaca-iex", "Alpaca IEX trade-by-trade", services::equity::kAlpacaDataKey, {}, {},
           services::equity::kAlpacaDataSecret, true}}},
        {"equity.orderbook", "Equity Trading · Dashboard", "Top of book", "us", "US", "alpaca-iex",
         {{"alpaca-iex", "Alpaca IEX top of book (1 level)", services::equity::kAlpacaDataKey, {}, {},
           services::equity::kAlpacaDataSecret, true}}},

        // NNL-171 — China A-share split trades and five-level snapshots
        {"equity.trades", "Equity Trading · Dashboard", "Split trades", "cn", "China A-shares", "eastmoney",
         {{"eastmoney", "Eastmoney split trades (5 s polling)", {}, {}, {}, {}, true}}},
        {"equity.orderbook", "Equity Trading · Dashboard", "Five-level snapshot", "cn", "China A-shares", "tencent",
         {{"tencent", "Tencent five-level snapshot (3 s polling)", {}, {}, {}, {}, true}}},

        // NNL-168 — Macro
        {"macro.ceic.indicators", "Macro", "Economic indicators", "us", "US", "world-bank",
         {{"world-bank", "World Bank", {}, {}, public_macro_provider(QStringLiteral("world-bank"))},
          {"imf-datamapper", "IMF DataMapper", {}, "The endpoint returned HTTP 403.", {}}}},
        {"macro.ceic.indicators", "Macro", "Economic indicators", "cn", "China A-shares", "akshare",
         {{"akshare", "China macro indicators via AKShare", {}, {}, public_macro_provider(QStringLiteral("akshare"))}}},
        {"macro.ceic.series", "Macro", "Indicator history", "us", "US", "world-bank",
         {{"world-bank", "World Bank", {}, {}, public_macro_provider(QStringLiteral("world-bank"))},
          {"imf-datamapper", "IMF DataMapper", {}, "The endpoint returned HTTP 403.", {}}}},
        {"macro.ceic.series", "Macro", "Indicator history", "cn", "China A-shares", "akshare",
         {{"akshare", "China macro indicators via AKShare", {}, {}, public_macro_provider(QStringLiteral("akshare"))}}},
        {"macro.ceic.series.countries", "Macro", "Countries with indicator history", "global", "US and China", "world-bank",
         {{"world-bank", "World Bank", {}, {}, public_macro_provider(QStringLiteral("world-bank"))},
          {"imf-datamapper", "IMF DataMapper", {}, "The endpoint returned HTTP 403.", {}}}},
        {"macro.ceic.series.indicators", "Macro", "Indicators with history", "us", "US", "world-bank",
         {{"world-bank", "World Bank", {}, {}, public_macro_provider(QStringLiteral("world-bank"))},
          {"imf-datamapper", "IMF DataMapper", {}, "The endpoint returned HTTP 403.", {}}}},
        {"macro.ceic.series.indicators", "Macro", "Indicators with history", "cn", "China A-shares", "akshare",
         {{"akshare", "China macro indicators via AKShare", {}, {}, public_macro_provider(QStringLiteral("akshare"))}}},
        {"macro.wgb.central-bank-rates", "Macro", "Central bank policy rates", "global", "US, China and euro area", "bis",
         {{"bis", "BIS policy rates", {}, {}, public_macro_provider(QStringLiteral("bis"))}}},
        {"macro.wgb.country-detail", "Macro", "Country rates and yields", "us", "US", "bis-treasury",
         {{"bis-treasury", "BIS and U.S. Treasury", {}, {}, public_macro_provider(QStringLiteral("us"))}}},
        {"macro.wgb.country-detail", "Macro", "Country rates and yields", "cn", "China A-shares", "bis-chinabond",
         {{"bis-chinabond", "BIS and ChinaBond", {}, {}, public_macro_provider(QStringLiteral("cn"))}}},
        {"macro.wgb.country-detail", "Macro", "Country rates and yields", "eu", "Euro area", "bis-ecb",
         {{"bis-ecb", "BIS and ECB", {}, {}, public_macro_provider(QStringLiteral("eu"))}}},
        {"macro.wgb.inverted-yields", "Macro", "Inverted yield curves", "us", "US", "fred",
         {{"fred", "FRED", "FRED_API_KEY", {}, public_macro_provider(QStringLiteral("us"))}}},
        {"macro.wgb.inverted-yields", "Macro", "Inverted yield curves", "eu", "Euro area", "ecb",
         {{"ecb", "ECB Data Portal", {}, {}, public_macro_provider(QStringLiteral("eu"))}}},
    };
    return entries;
}

} // namespace fincept::no_auth::data_sources
