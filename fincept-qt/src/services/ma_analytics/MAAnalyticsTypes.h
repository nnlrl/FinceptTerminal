// src/services/ma_analytics/MAAnalyticsTypes.h
#pragma once
#include <QColor>
#include <QCoreApplication>
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace fincept::services::ma {

// ── Module definitions ──────────────────────────────────────────────────────

enum class ModuleId { Valuation, Merger, Deals, Startup, Fairness, Industry, Advanced, Comparison };

struct ModuleInfo {
    ModuleId id;
    QString key; // string key for switch/map
    QString label;
    QString short_label;
    QString category; // CORE, SPECIALIZED, ANALYTICS
    // Identity colour, written for the dark theme: draw it through
    // ui::colors::legible() (text, lines) or ui::colors::tint() (fills).
    QColor color;
};

inline QVector<ModuleInfo> all_modules() {
    return {
        {ModuleId::Valuation, "valuation", QCoreApplication::translate("MAAnalytics", "Valuation Toolkit"),
         QCoreApplication::translate("MAAnalytics", "VAL"), QCoreApplication::translate("MAAnalytics", "CORE"),
         QColor("#FF6B35")},
        {ModuleId::Merger, "merger", QCoreApplication::translate("MAAnalytics", "Merger Analysis"),
         QCoreApplication::translate("MAAnalytics", "MRG"), QCoreApplication::translate("MAAnalytics", "CORE"),
         QColor("#00E5FF")},
        {ModuleId::Deals, "deals", QCoreApplication::translate("MAAnalytics", "Deal Database"),
         QCoreApplication::translate("MAAnalytics", "DDB"), QCoreApplication::translate("MAAnalytics", "CORE"),
         QColor("#0088FF")},
        {ModuleId::Startup, "startup", QCoreApplication::translate("MAAnalytics", "Startup Valuation"),
         QCoreApplication::translate("MAAnalytics", "STV"), QCoreApplication::translate("MAAnalytics", "SPECIALIZED"),
         QColor("#9D4EDD")},
        // Key "fairness" kept (saved state, cache keys); shown as a valuation range check, not a fairness opinion.
        {ModuleId::Fairness, "fairness", QCoreApplication::translate("MAAnalytics", "Valuation Range Check"),
         QCoreApplication::translate("MAAnalytics", "VRC"), QCoreApplication::translate("MAAnalytics", "SPECIALIZED"),
         QColor("#00D66F")},
        {ModuleId::Industry, "industry", QCoreApplication::translate("MAAnalytics", "Industry Metrics"),
         QCoreApplication::translate("MAAnalytics", "IND"), QCoreApplication::translate("MAAnalytics", "SPECIALIZED"),
         QColor("#FFC400")},
        {ModuleId::Advanced, "advanced", QCoreApplication::translate("MAAnalytics", "Advanced Analytics"),
         QCoreApplication::translate("MAAnalytics", "ADV"), QCoreApplication::translate("MAAnalytics", "ANALYTICS"),
         QColor("#FF3B8E")},
        {ModuleId::Comparison, "comparison", QCoreApplication::translate("MAAnalytics", "Deal Comparison"),
         QCoreApplication::translate("MAAnalytics", "CMP"), QCoreApplication::translate("MAAnalytics", "ANALYTICS"),
         QColor("#00BCD4")},
    };
}

inline QStringList module_capabilities(ModuleId id) {
    switch (id) {
        case ModuleId::Valuation:
            return {
                QCoreApplication::translate("MAAnalytics",
                                            "Start from a ticker (market data + latest statements, sources shown)"),
                QCoreApplication::translate("MAAnalytics", "DCF with visible drivers + WACC x growth sensitivity grid"),
                QCoreApplication::translate(
                    "MAAnalytics", "LBO Modeling (Returns, Model, Debt Schedule, entry x exit IRR / MOIC grid)"),
                QCoreApplication::translate("MAAnalytics", "Trading Comparables (peer suggestion)"),
                QCoreApplication::translate("MAAnalytics", "Precedent Transactions (editable deal grid)"),
                QCoreApplication::translate("MAAnalytics", "Football field from your own runs")};
        case ModuleId::Merger:
            return {
                QCoreApplication::translate("MAAnalytics",
                                            "Accretion / Dilution: EPS bridge, 3 years, breakeven synergies"),
                QCoreApplication::translate("MAAnalytics",
                                            "Premium x synergies and premium x cash-mix sensitivity grids"),
                QCoreApplication::translate("MAAnalytics", "Revenue & Cost Synergies"),
                QCoreApplication::translate("MAAnalytics", "Deal Structure (Payment, Earnout, Exchange, Collar, CVR)"),
                QCoreApplication::translate("MAAnalytics", "Pro Forma Financials")};
        case ModuleId::Deals:
            return {QCoreApplication::translate("MAAnalytics", "Deal Database: add, edit, verify, CSV export"),
                    QCoreApplication::translate("MAAnalytics", "SEC Filing Scanner (EDGAR, progress + cancel)"),
                    QCoreApplication::translate("MAAnalytics",
                                                "Deal extraction from filings (marked UNVERIFIED until checked)"),
                    QCoreApplication::translate("MAAnalytics", "Confidence Scoring")};
        case ModuleId::Startup:
            return {QCoreApplication::translate("MAAnalytics", "Berkus Method"),
                    QCoreApplication::translate("MAAnalytics", "Scorecard Method"),
                    QCoreApplication::translate("MAAnalytics", "VC Method"),
                    QCoreApplication::translate("MAAnalytics", "First Chicago Method"),
                    QCoreApplication::translate("MAAnalytics", "Risk Factor Summation"),
                    QCoreApplication::translate("MAAnalytics", "Comprehensive (All Methods)")};
        case ModuleId::Fairness:
            return {QCoreApplication::translate("MAAnalytics",
                                                "Offer vs each method's valuation range (not a fairness opinion)"),
                    QCoreApplication::translate("MAAnalytics", "Premium Analysis (reference prices from market data)"),
                    QCoreApplication::translate("MAAnalytics", "Process Quality Assessment")};
        case ModuleId::Industry:
            return {QCoreApplication::translate("MAAnalytics", "Technology (SaaS, Marketplace, Semi)"),
                    QCoreApplication::translate("MAAnalytics", "Healthcare (Pharma, Biotech, Devices)"),
                    QCoreApplication::translate("MAAnalytics", "Financial Services (Banking, Insurance, AM)")};
        case ModuleId::Advanced:
            return {QCoreApplication::translate("MAAnalytics", "Monte Carlo Simulation (1K-100K runs)"),
                    QCoreApplication::translate("MAAnalytics", "Regression Analysis (OLS, Multiple)")};
        case ModuleId::Comparison:
            return {QCoreApplication::translate("MAAnalytics",
                                                "One editable deal grid (paste, CSV import, verified deals)"),
                    QCoreApplication::translate("MAAnalytics", "Side-by-Side Deal Comparison"),
                    QCoreApplication::translate("MAAnalytics", "Deal Rankings"),
                    QCoreApplication::translate("MAAnalytics", "Premium Benchmarking"),
                    QCoreApplication::translate("MAAnalytics", "Payment Structure Analysis"),
                    QCoreApplication::translate("MAAnalytics", "Industry Analysis")};
    }
    return {};
}

} // namespace fincept::services::ma
