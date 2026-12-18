#pragma once
// Surface Analytics — data types for 35 financial surface visualizations
// Equity derivatives, fixed income, FX, credit, commodities, risk, macro

#include <QtCore/qttranslation.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace fincept::surface {

// ============================================================================
// Chart type enum — all 35 surfaces
// ============================================================================
enum class ChartType {
    // Equity Derivatives (7)
    Volatility,
    DeltaSurface,
    GammaSurface,
    VegaSurface,
    ThetaSurface,
    SkewSurface,
    LocalVolSurface,
    // Fixed Income (7)
    YieldCurve,
    SwaptionVol,
    CapFloorVol,
    BondSpread,
    OISBasis,
    RealYield,
    ForwardRate,
    // FX (3)
    FXVol,
    FXForwardPoints,
    CrossCurrencyBasis,
    // Credit (3)
    CDSSpread,
    CreditTransition,
    RecoveryRate,
    // Commodities (4)
    CommodityForward,
    CommodityVol,
    CrackSpread,
    ContangoBackwardation,
    // Risk & Portfolio (9)
    Correlation,
    PCA,
    VaR,
    StressTestPnL,
    FactorExposure,
    LiquidityHeatmap,
    Drawdown,
    BetaSurface,
    ImpliedDividend,
    // Macro (2)
    InflationExpectations,
    MonetaryPolicyPath,
};

inline const char* chart_type_name(ChartType t) {
    switch (t) {
        case ChartType::Volatility:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "VOL SURFACE");
        case ChartType::DeltaSurface:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "DELTA");
        case ChartType::GammaSurface:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "GAMMA");
        case ChartType::VegaSurface:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "VEGA");
        case ChartType::ThetaSurface:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "THETA");
        case ChartType::SkewSurface:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "SKEW");
        case ChartType::LocalVolSurface:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "LOCAL VOL");
        case ChartType::YieldCurve:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "YIELD CURVE");
        case ChartType::SwaptionVol:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "SWAPTION VOL");
        case ChartType::CapFloorVol:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "CAP/FLOOR");
        case ChartType::BondSpread:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "BOND SPREAD");
        case ChartType::OISBasis:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "OIS BASIS");
        case ChartType::RealYield:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "REAL YIELD");
        case ChartType::ForwardRate:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "FWD RATE");
        case ChartType::FXVol:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "FX VOL");
        case ChartType::FXForwardPoints:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "FX FORWARD");
        case ChartType::CrossCurrencyBasis:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "XCCY BASIS");
        case ChartType::CDSSpread:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "CDS SPREAD");
        case ChartType::CreditTransition:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "TRANSITION");
        case ChartType::RecoveryRate:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "RECOVERY");
        case ChartType::CommodityForward:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "CMDTY FWD");
        case ChartType::CommodityVol:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "CMDTY VOL");
        case ChartType::CrackSpread:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "CRACK/CRUSH");
        case ChartType::ContangoBackwardation:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "CONTANGO");
        case ChartType::Correlation:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "CORRELATION");
        case ChartType::PCA:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "PCA");
        case ChartType::VaR:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "VAR");
        case ChartType::StressTestPnL:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "STRESS TEST");
        case ChartType::FactorExposure:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "FACTOR EXP");
        case ChartType::LiquidityHeatmap:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "LIQUIDITY");
        case ChartType::Drawdown:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "DRAWDOWN");
        case ChartType::BetaSurface:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "BETA");
        case ChartType::ImpliedDividend:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "IMPL DIV");
        case ChartType::InflationExpectations:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "INFLATION");
        case ChartType::MonetaryPolicyPath:
            return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "RATE PATH");
    }
    return QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "UNKNOWN");
}

struct SurfaceCategory {
    const char* name;
    std::vector<ChartType> types;
};

inline std::vector<SurfaceCategory> get_surface_categories() {
    return {
        {QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "EQUITY DERIV"),
         {ChartType::Volatility, ChartType::DeltaSurface, ChartType::GammaSurface, ChartType::VegaSurface,
          ChartType::ThetaSurface, ChartType::SkewSurface, ChartType::LocalVolSurface}},
        {QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "FIXED INCOME"),
         {ChartType::YieldCurve, ChartType::SwaptionVol, ChartType::CapFloorVol, ChartType::BondSpread,
          ChartType::OISBasis, ChartType::RealYield, ChartType::ForwardRate}},
        {QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "FX"), {ChartType::FXVol, ChartType::FXForwardPoints, ChartType::CrossCurrencyBasis}},
        {QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "CREDIT"), {ChartType::CDSSpread, ChartType::CreditTransition, ChartType::RecoveryRate}},
        {QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "COMMODITIES"),
         {ChartType::CommodityForward, ChartType::CommodityVol, ChartType::CrackSpread,
          ChartType::ContangoBackwardation}},
        {QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "RISK"),
         {ChartType::Correlation, ChartType::PCA, ChartType::VaR, ChartType::StressTestPnL, ChartType::FactorExposure,
          ChartType::LiquidityHeatmap, ChartType::Drawdown, ChartType::BetaSurface, ChartType::ImpliedDividend}},
        {QT_TRANSLATE_NOOP("fincept::surface::SurfaceAnalyticsScreen", "MACRO"), {ChartType::InflationExpectations, ChartType::MonetaryPolicyPath}},
    };
}

// ============================================================================
// Data structs for all 35 surfaces
// ============================================================================
struct VolatilitySurfaceData {
    std::vector<float> strikes;
    std::vector<int> expirations;
    std::vector<std::vector<float>> z;
    std::string underlying;
    float spot_price = 0;
};

struct GreeksSurfaceData {
    std::vector<float> strikes;
    std::vector<int> expirations;
    std::vector<std::vector<float>> z;
    std::string underlying;
    float spot_price = 0;
    std::string greek_name;
};

struct SkewSurfaceData {
    std::vector<int> expirations;
    std::vector<float> deltas;
    std::vector<std::vector<float>> z;
    std::string underlying;
};

struct LocalVolData {
    std::vector<float> strikes;
    std::vector<int> expirations;
    std::vector<std::vector<float>> z;
    std::string underlying;
    float spot_price = 0;
};

struct YieldCurveData {
    std::vector<int> time_points;
    std::vector<int> maturities;
    std::vector<std::vector<float>> z;
    /// Optional row labels (e.g. settlement dates, newest first) — set for fetched data.
    std::vector<std::string> time_labels;
};

struct SwaptionVolData {
    std::vector<int> option_expiries;
    std::vector<int> swap_tenors;
    std::vector<std::vector<float>> z;
};

struct CapFloorVolData {
    std::vector<float> strikes;
    std::vector<int> maturities;
    std::vector<std::vector<float>> z;
};

struct BondSpreadData {
    std::vector<std::string> ratings;
    std::vector<int> maturities;
    std::vector<std::vector<float>> z;
};

struct OISBasisData {
    std::vector<int> tenors;
    std::vector<int> time_points;
    std::vector<std::vector<float>> z;
};

struct RealYieldData {
    std::vector<int> maturities;
    std::vector<int> time_points;
    std::vector<std::vector<float>> z;
};

struct ForwardRateData {
    std::vector<int> start_tenors;
    std::vector<int> forward_periods;
    std::vector<std::vector<float>> z;
};

struct FXVolData {
    std::vector<float> deltas;
    std::vector<int> tenors;
    std::vector<std::vector<float>> z;
    std::string pair;
};

struct FXForwardPointsData {
    std::vector<std::string> pairs;
    std::vector<int> tenors;
    std::vector<std::vector<float>> z;
    /// Optional tenor labels. Fetched futures data counts deferred contracts ("C+1"), not months,
    /// so its tenors must not be rendered as "1M".
    std::vector<std::string> tenor_labels;
};

struct CrossCurrencyBasisData {
    std::vector<std::string> pairs;
    std::vector<int> tenors;
    std::vector<std::vector<float>> z;
};

struct CDSSpreadData {
    std::vector<std::string> entities;
    std::vector<int> tenors;
    std::vector<std::vector<float>> z;
};

struct CreditTransitionData {
    std::vector<std::string> ratings;
    std::vector<std::string> to_ratings;
    std::vector<std::vector<float>> z;
};

struct RecoveryRateData {
    std::vector<std::string> sectors;
    std::vector<std::string> seniorities;
    std::vector<std::vector<float>> z;
};

struct CommodityForwardData {
    std::vector<std::string> commodities;
    std::vector<int> contract_months;
    std::vector<std::vector<float>> z;
};

struct CommodityVolData {
    std::vector<float> strikes;
    std::vector<int> expirations;
    std::vector<std::vector<float>> z;
    std::string commodity;
};

struct CrackSpreadData {
    std::vector<std::string> spread_types;
    std::vector<int> contract_months;
    std::vector<std::vector<float>> z;
};

struct ContangoData {
    std::vector<std::string> commodities;
    std::vector<int> contract_months;
    std::vector<std::vector<float>> z;
};

struct CorrelationMatrixData {
    std::vector<std::string> assets;
    std::vector<std::vector<float>> z;
    int window = 30;
};

struct PCAData {
    std::vector<std::string> factors;
    std::vector<std::string> assets;
    std::vector<std::vector<float>> z;
    std::vector<float> variance_explained;
};

struct VaRData {
    std::vector<float> confidence_levels;
    std::vector<int> horizons;
    std::vector<std::vector<float>> z;
};

struct StressTestData {
    std::vector<std::string> scenarios;
    std::vector<std::string> portfolios;
    std::vector<std::vector<float>> z;
};

struct FactorExposureData {
    std::vector<std::string> factors;
    std::vector<std::string> assets;
    std::vector<std::vector<float>> z;
};

struct LiquidityData {
    std::vector<float> strikes;
    std::vector<int> expirations;
    std::vector<std::vector<float>> z;
    std::string underlying;
};

struct DrawdownData {
    std::vector<std::string> assets;
    std::vector<int> windows;
    std::vector<std::vector<float>> z;
};

struct BetaData {
    std::vector<std::string> assets;
    std::vector<int> horizons;
    std::vector<std::vector<float>> z;
};

struct ImpliedDividendData {
    std::vector<float> strikes;
    std::vector<int> expirations;
    std::vector<std::vector<float>> z;
    std::string underlying;
};

struct InflationExpData {
    std::vector<int> horizons;
    std::vector<int> time_points;
    std::vector<std::vector<float>> z;
};

struct MonetaryPolicyData {
    std::vector<std::string> central_banks;
    std::vector<int> meetings_ahead;
    std::vector<std::vector<float>> z;
    /// Optional column labels. Fetched futures data steps by contract month ("Oct 26"), not by
    /// policy meeting — when set, columns are months.
    std::vector<std::string> step_labels;
};

} // namespace fincept::surface
