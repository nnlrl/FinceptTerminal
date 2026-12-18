// src/screens/economics/panels/EconomicsPresets.h
// Shared FRED preset list — single source of truth for FredPanel and the
// MarketDataNodes "FRED Economic Data" workflow node.
#pragma once

#include <QCoreApplication>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

namespace fincept::screens {

struct FredPreset {
    QString label;     // human-readable, e.g. "Real GDP (GDPC1)"
    QString series_id; // FRED series id, e.g. "GDPC1"
};

inline const QVector<FredPreset>& fred_presets() {
    static const QVector<FredPreset> kPresets = {
        {QT_TRANSLATE_NOOP("EconPreset", "-- Custom series ID --"), ""},
        {QT_TRANSLATE_NOOP("EconPreset", "Real GDP (GDPC1)"), "GDPC1"},
        {QT_TRANSLATE_NOOP("EconPreset", "Nominal GDP (GDP)"), "GDP"},
        {QT_TRANSLATE_NOOP("EconPreset", "CPI All Items (CPIAUCSL)"), "CPIAUCSL"},
        {QT_TRANSLATE_NOOP("EconPreset", "Core CPI (CPILFESL)"), "CPILFESL"},
        {QT_TRANSLATE_NOOP("EconPreset", "Unemployment Rate (UNRATE)"), "UNRATE"},
        {QT_TRANSLATE_NOOP("EconPreset", "Federal Funds Rate (FEDFUNDS)"), "FEDFUNDS"},
        {QT_TRANSLATE_NOOP("EconPreset", "10-Year Treasury Yield (DGS10)"), "DGS10"},
        {QT_TRANSLATE_NOOP("EconPreset", "2-Year Treasury Yield (DGS2)"), "DGS2"},
        {QT_TRANSLATE_NOOP("EconPreset", "30-Year Mortgage Rate (MORTGAGE30US)"), "MORTGAGE30US"},
        {QT_TRANSLATE_NOOP("EconPreset", "M2 Money Supply (M2SL)"), "M2SL"},
        {QT_TRANSLATE_NOOP("EconPreset", "Personal Savings Rate (PSAVERT)"), "PSAVERT"},
        {QT_TRANSLATE_NOOP("EconPreset", "Industrial Production (INDPRO)"), "INDPRO"},
        {QT_TRANSLATE_NOOP("EconPreset", "Retail Sales (RSXFS)"), "RSXFS"},
        {QT_TRANSLATE_NOOP("EconPreset", "Housing Starts (HOUST)"), "HOUST"},
        {QT_TRANSLATE_NOOP("EconPreset", "Trade Balance (BOPGSTB)"), "BOPGSTB"},
        {QT_TRANSLATE_NOOP("EconPreset", "VIX Volatility Index (VIXCLS)"), "VIXCLS"},
        {QT_TRANSLATE_NOOP("EconPreset", "S&P 500 (SP500)"), "SP500"},
    };
    return kPresets;
}

// Series IDs only — for use as a workflow-node dropdown where users pick a code.
inline QStringList fred_preset_series_ids() {
    QStringList ids;
    for (const auto& p : fred_presets()) {
        if (!p.series_id.isEmpty())
            ids.append(p.series_id);
    }
    return ids;
}

} // namespace fincept::screens
