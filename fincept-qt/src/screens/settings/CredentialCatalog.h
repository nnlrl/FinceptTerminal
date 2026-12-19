#pragma once
// Provider rows map to the existing individual storage keys. Never persist a composite secret.
#include "config/NautilusDataCredentials.h"
#include "no_auth/data_sources/providers/CoinGeckoOverview.h"

#include <QCoreApplication>
#include <QMap>
#include <QStringList>

namespace fincept::screens::credential_catalog {

struct Field {
    QString key;
    const char* label = "API Key";
    const char* previous_name = nullptr;
};

struct Provider {
    const char* category;
    const char* name;
    const char* description;
    QList<Field> fields;
};

inline QString text(const char* source) {
    return QCoreApplication::translate("CredentialCatalog", source);
}

inline const QList<Provider>& providers() {
    static const auto entries = [] {
        QList<Provider> rows;
        const char* group = nullptr;

        group = QT_TRANSLATE_NOOP("CredentialCatalog", "Market data");
        rows.append({group, "Alpha Vantage",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Stock, forex and technical indicator queries"),
                     {{"ALPHA_VANTAGE_API_KEY"}}});
        rows.append({group, "Polygon.io",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Historical US stock, option and FX prices"),
                     {{"POLYGON_API_KEY"}}});
        rows.append({group, "Databento",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Trades, order books and historical futures prices"),
                     {{"DATABENTO_API_KEY"}}});
        rows.append({group, "Alpaca Market Data",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Live US trades and IEX best bid and offer"),
                     {{services::equity::kAlpacaDataKey, "Key ID", "Alpaca Market Data Key ID"},
                      {services::equity::kAlpacaDataSecret, "Secret", "Alpaca Market Data Secret"}}});
        rows.append({group, "Finnhub",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "US earnings calendar and company fundamentals"),
                     {{"FINNHUB_API_KEY", "API Key", "Finnhub API Key"}}});
        rows.append({group, "Tiingo",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Historical and adjusted stock prices"),
                     {{"TIINGO_API_KEY", "API Key", "Tiingo API Key"}}});

        group = QT_TRANSLATE_NOOP("CredentialCatalog", "Nautilus backtesting");
        rows.append({group, "Alpaca Paper",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Paper account history. Uses market data credentials "
                                                            "when neither field is configured."),
                     {{nautilus_data::kAlpacaKey, "Key", "Nautilus Alpaca Paper Data Key"},
                      {nautilus_data::kAlpacaSecret, "Secret", "Nautilus Alpaca Paper Data Secret"}}});
        rows.append({group, "Schwab",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Historical prices and OAuth app authorization"),
                     {{nautilus_data::kSchwabKey, "App Key", "Nautilus Schwab App Key"},
                      {nautilus_data::kSchwabSecret, "App Secret", "Nautilus Schwab App Secret"}}});

        group = QT_TRANSLATE_NOOP("CredentialCatalog", "Macroeconomics");
        rows.append({group, "FRED",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "US Treasury yields, curve inversions and economic series"),
                     {{"FRED_API_KEY", "API Key", "FRED (Federal Reserve)"}}});
        rows.append({group, "BEA",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "US national accounts and GDP"),
                     {{"BEA_API_KEY"}}});
        rows.append({group, "BLS",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "US employment, wages and consumer prices"),
                     {{"BLS_API_KEY"}}});
        rows.append({group, "Trading Economics",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Economic indicators and calendars by country"),
                     {{"TRADING_ECONOMICS_API_KEY"}}});
        rows.append({group, "Census",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "US population, housing and economic census"),
                     {{"CENSUS_API_KEY"}}});
        rows.append({group, "HUD",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "US housing and rent statistics"),
                     {{"HUD_API_KEY"}}});
        rows.append({group, "Numbeo",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Cost of living and housing prices by city"),
                     {{"NUMBEO_API_KEY"}}});
        rows.append({group, "UNDP HDRO",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Human development indices and statistics"),
                     {{"UNDP_API_KEY"}}});
        rows.append({group, "e-Stat",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Official statistics for Japan"),
                     {{"ESTAT_APP_ID", "App ID"}}});
        rows.append({group, "Open Exchange Rates",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Currency rates and historical conversions"),
                     {{"OPENEXCHANGERATES_API_KEY"}}});

        group = QT_TRANSLATE_NOOP("CredentialCatalog", "Crypto assets");
#if defined(FINCEPT_NO_AUTH) && FINCEPT_NO_AUTH
        rows.append({group, "CoinGecko Demo",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Dashboard crypto market totals and trending coins"),
                     {{no_auth::data_sources::kCoinGeckoDemoCredential}}});
#endif
        rows.append({group, "CoinGecko Pro",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Professional crypto data API, separate from the Demo key"),
                     {{"COINGECKO_API_KEY"}}});
        rows.append({group, "Binance",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Binance account and authenticated exchange requests"),
                     {{"BINANCE_API_KEY", "API Key", "Binance API Key"},
                      {"BINANCE_SECRET_KEY", "Secret", "Binance Secret Key"}}});
        rows.append({group, "Kraken",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Kraken account and authenticated exchange requests"),
                     {{"KRAKEN_API_KEY", "API Key", "Kraken API Key"},
                      {"KRAKEN_SECRET_KEY", "Secret", "Kraken Secret Key"}}});
        rows.append({group, "Polymarket",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Prediction market account and order requests"),
                     {{"POLYMARKET_API_KEY", "API Key", "Polymarket API Key"},
                      {"POLYMARKET_SECRET", "Secret", "Polymarket Secret"},
                      {"POLYMARKET_PASSPHRASE", "Passphrase", "Polymarket Passphrase"},
                      {"POLYMARKET_WALLET", QT_TRANSLATE_NOOP("CredentialCatalog", "Wallet address"),
                       "Polymarket Wallet Address"}}});
        rows.append({group, "CoinMarketCap",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Crypto prices, market capitalization and rankings"),
                     {{"CMC_API_KEY"}}});
        rows.append({group, "CoinCap",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Crypto quotes and historical prices"),
                     {{"COINCAP_API_KEY"}}});
        rows.append({group, "CoinGlass",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Open interest, funding rates and liquidations"),
                     {{"COINGLASS_API_KEY"}}});
        rows.append({group, "CryptoCompare",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Crypto quotes across exchanges"),
                     {{"CRYPTOCOMPARE_API_KEY"}}});
        rows.append({group, "Glassnode",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "On-chain activity and address metrics"),
                     {{"GLASSNODE_API_KEY"}}});
        rows.append({group, "Messari",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Crypto research and market metrics"),
                     {{"MESSARI_API_KEY"}}});

        group = QT_TRANSLATE_NOOP("CredentialCatalog", "Financial data and research");
        rows.append({group, "Quandl",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Financial and economic time series"),
                     {{"QUANDL_API_KEY"}}});
        rows.append({group, "CFTC",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "US commodity futures position reports"),
                     {{"CFTC_APP_TOKEN", "Token"}}});
        rows.append({group, "EODHD",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Daily prices and corporate actions across exchanges"),
                     {{"EODHD_API_KEY"}}});
        rows.append({group, "FMP",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Financial statements, valuations and ratios"),
                     {{"FMP_API_KEY"}}});
        rows.append({group, "Intrinio",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Company fundamentals and market data"),
                     {{"INTRINIO_API_KEY"}}});
        rows.append({group, "Marketstack",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Exchange quotes and historical prices"),
                     {{"MARKETSTACK_API_KEY"}}});
        rows.append({group, "Metals DEV",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Precious and industrial metal prices"),
                     {{"METALS_DEV_API_KEY"}}});
        rows.append({group, "Nasdaq",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Nasdaq market data"),
                     {{"NASDAQ_API_KEY"}}});
        rows.append({group, "Nasdaq Data Link",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Financial and alternative datasets"),
                     {{"NASDAQ_DATA_LINK_API_KEY"}}});
        rows.append({group, "OpenBB",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Investment research and market data"),
                     {{"OPENBB_API_KEY"}}});
        rows.append({group, "OpenFIGI",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Map security identifiers to FIGIs"),
                     {{"OPENFIGI_API_KEY"}}});
        rows.append({group, "Quiver",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Congressional trading and alternative market data"),
                     {{"QUIVER_API_KEY"}}});
        rows.append({group, "SimFin",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Company financial statements"),
                     {{"SIMFIN_API_KEY"}}});
        rows.append({group, "Twelve Data",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Securities, FX and technical indicators"),
                     {{"TWELVE_DATA_API_KEY"}}});

        group = QT_TRANSLATE_NOOP("CredentialCatalog", "News and public affairs");
        rows.append({group, "NewsAPI",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Search news by keyword and publisher"),
                     {{"NEWSAPI_KEY"}}});
        rows.append({group, "ACLED",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Conflict and social events by region"),
                     {{"ACLED_EMAIL", QT_TRANSLATE_NOOP("CredentialCatalog", "Email")},
                      {"ACLED_PASSWORD", QT_TRANSLATE_NOOP("CredentialCatalog", "Password")}}});
        rows.append({group, "Congress.gov",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "US bills and legislative records"),
                     {{"CONGRESS_GOV_API_KEY"}}});
        rows.append({group, "Govinfo",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "US government publications and documents"),
                     {{"GOVINFO_API_KEY"}}});
        rows.append({group, "OpenSecrets",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "US campaign finance and lobbying data"),
                     {{"OPENSECRETS_API_KEY"}}});
        rows.append({group, "ReliefWeb",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Humanitarian crises and disaster reports"),
                     {{"RELIEFWEB_APP_ID", QT_TRANSLATE_NOOP("CredentialCatalog", "Approved app name")}}});
        rows.append({group, "They Vote For You",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Parliamentary records and voting history"),
                     {{"TWFY_API_KEY"}}});

        group = QT_TRANSLATE_NOOP("CredentialCatalog", "Trade and logistics");
        rows.append({group, "Aisstream",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Live vessel positions and movements"),
                     {{"AISSTREAM_API_KEY"}}});
        rows.append({group, "Comtrade",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Merchandise import and export statistics"),
                     {{"COMTRADE_API_KEY"}}});
        rows.append({group, "Global Trade Alert",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Trade policy changes and interventions"),
                     {{"GTA_API_KEY"}}});
        rows.append({group, "MarineTraffic",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Vessel positions and port activity"),
                     {{"MARINETRAFFIC_API_KEY"}}});
        rows.append({group, "UN Comtrade",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "UN bilateral merchandise trade statistics"),
                     {{"UN_COMTRADE_API_KEY"}}});
        rows.append({group, "WTO",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "World trade and tariff data"),
                     {{"WTO_API_KEY"}}});

        group = QT_TRANSLATE_NOOP("CredentialCatalog", "Energy and environment");
        rows.append({group, "Climate Watch",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Greenhouse gas emissions and climate commitments"),
                     {{"CLIMATE_WATCH_API_KEY"}}});
        rows.append({group, "Copernicus",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "European climate and Earth observation data"),
                     {{"COPERNICUS_API_KEY"}}});
        rows.append({group, "EIA",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "US energy production, inventories and prices"),
                     {{"EIA_API_KEY"}}});
        rows.append({group, "EMBER",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Power generation mix and emissions by country"),
                     {{"EMBER_API_KEY"}}});
        rows.append({group, "ENTSO-E",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "European power demand, generation and prices"),
                     {{"ENTSOE_API_KEY"}}});
        rows.append({group, "Global Forest Watch",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Global changes in forest cover"),
                     {{"GFW_API_KEY"}}});
        rows.append({group, "Global Fishing Watch",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Worldwide fishing activity at sea"),
                     {{"GLOBAL_FISHING_WATCH_API_KEY"}}});
        rows.append({group, "N2YO",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Satellite orbits and positions"),
                     {{"N2YO_API_KEY"}}});
        rows.append({group, "NOAA CDO",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Historical weather station observations"),
                     {{"NOAA_CDO_TOKEN", "Token"}}});
        rows.append({group, "OpenAQ",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Air pollutant concentrations by location"),
                     {{"OPENAQ_API_KEY"}}});
        rows.append({group, "Sentinel Hub",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Satellite imagery and land observations"),
                     {{"SENTINELHUB_CLIENT_ID", "Client ID"}, {"SENTINELHUB_CLIENT_SECRET", "Client Secret"}}});
        rows.append({group, "USDA ERS",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "US agricultural economics"),
                     {{"USDA_ERS_API_KEY"}}});
        rows.append({group, "USDA FAS",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Global agricultural trade and supply"),
                     {{"USDA_FAS_API_KEY"}}});
        rows.append({group, "USDA NASS",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "US crop production and agricultural census"),
                     {{"USDA_NASS_API_KEY"}}});
        rows.append({group, "WAQI",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Air quality indices by city"),
                     {{"WAQI_TOKEN", "Token"}}});

        group = QT_TRANSLATE_NOOP("CredentialCatalog", "Government and companies");
        rows.append({group, "openAFRICA",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "African open datasets"),
                     {{"AFRICA_API_KEY"}}});
        rows.append({group, "data.gov.au",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Australian government open data"),
                     {{"AUS_DATA_API_KEY"}}});
        rows.append({group, "Open Government Canada",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Canadian government open data"),
                     {{"CANADA_GOV_API_KEY"}}});
        rows.append({group, "Datagovsg",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Singapore government open data"),
                     {{"DATAGOVSG_API_KEY"}}});
        rows.append({group, "data.gov.uk",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "UK government open data"),
                     {{"DATAGOVUK_API_KEY"}}});
        rows.append({group, "API Entreprise",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "French company registration records"),
                     {{"ENTREPRISE_API_KEY"}}});
        rows.append({group, "GovData.de",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "German federal and regional open data"),
                     {{"GOVDATA_API_KEY"}}});
        rows.append({group, "OpenCorporates",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Global company registration and corporate records"),
                     {{"OC_API_KEY"}}});
        rows.append({group, "opendata.swiss",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Swiss government open data"),
                     {{"SWISS_GOV_API_KEY"}}});

        group = QT_TRANSLATE_NOOP("CredentialCatalog", "Research and open data");
        rows.append({group, "Crossref",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Contact email for DOI and publication metadata requests"),
                     {{"CROSSREF_EMAIL", QT_TRANSLATE_NOOP("CredentialCatalog", "Email")}}});
        rows.append({group, "Data World",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Shared datasets and projects"),
                     {{"DATA_WORLD_TOKEN", "Token"}}});
        rows.append({group, "GitHub",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Repositories and open source activity"),
                     {{"GITHUB_TOKEN", "Token"}}});
        rows.append({group, "Harvard Dataverse",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Research data from Harvard Dataverse"),
                     {{"HARVARD_DATAVERSE_TOKEN", "Token"}}});
        rows.append({group, "Kaggle",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Public datasets and competition data"),
                     {{"KAGGLE_USERNAME", QT_TRANSLATE_NOOP("CredentialCatalog", "Username")}, {"KAGGLE_KEY"}}});
        rows.append({group, "Semantic Scholar",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Research papers, authors and citations"),
                     {{"SEMANTIC_SCHOLAR_API_KEY"}}});
        rows.append({group, "Zenodo",
                     QT_TRANSLATE_NOOP("CredentialCatalog", "Open research outputs and datasets"),
                     {{"ZENODO_ACCESS_TOKEN", "Token"}}});

        // Keep new generated connectors discoverable until they have a curated category.
        QMap<QString, const char*> connectors{
#define FINCEPT_KEYED_CRED(KEY, NAME) {KEY, NAME},
#include "config/KeyedConnectorCredentials.inc"
#undef FINCEPT_KEYED_CRED
        };
        for (auto& row : rows)
            for (auto& field : row.fields)
                if (const auto* name = connectors.take(field.key))
                    field.previous_name = name;
        for (auto it = connectors.cbegin(); it != connectors.cend(); ++it)
            rows.append({QT_TRANSLATE_NOOP("CredentialCatalog", "Other connectors"), it.value(),
                         QT_TRANSLATE_NOOP("CredentialCatalog", "Data connector access"), {{it.key()}}});
        return rows;
    }();
    return entries;
}

} // namespace fincept::screens::credential_catalog
