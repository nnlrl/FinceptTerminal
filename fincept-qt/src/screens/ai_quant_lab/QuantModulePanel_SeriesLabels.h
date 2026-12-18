// Fixed labels from the statistics, forecasting and factor service contracts.
// User data (symbols, series names, expressions and notes) is never used as a translation key.
#pragma once

#include <QComboBox>
#include <QCoreApplication>

namespace fincept::screens::quant_series {

inline QString label(const QString& key) {
    static constexpr const char* labels[] = {
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "CALCULATE IC"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "CALCULATE RISK METRICS"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "GENERATE EVALUATION REPORT"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "COMBINE FACTORS"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "PORTFOLIO METRICS"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "COVARIANCE MATRIX"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "MEAN VARIANCE OPTIMIZE"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "MEAN CVAR OPTIMIZE"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "EFFICIENT FRONTIER"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "EXP DECAY PROBABILITIES"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "FORECAST"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "ANOMALY DETECTION"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "SEASONALITY"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "DECOMPOSE"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "METRICS"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "CONFIDENCE INTERVALS"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "STATIONARITY"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "PROBABILISTIC FORECAST"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "QUANTILE FORECAST"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "DISTRIBUTION FIT"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "EVALUATE FORECAST"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "SEASONAL NAIVE"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "STATIONARITY TESTS"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "ACF PACF"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "GRANGER CAUSALITY"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "DESCRIPTIVE"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "COINTEGRATION"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "ROLLING OLS"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "REGIME SWITCHING"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "true"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "false"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "c"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "ct"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "ctt"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "n"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "prices"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "returns"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "6mo"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "1y"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "2y"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "3y"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "5y"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "10y"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "max"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "min_variance"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "max_sharpe"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "target_return"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "min_cvar"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "linear"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "ridge"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "lasso"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "elasticnet"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "knn"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "naive"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "drift"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "holt_winters"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "arima"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "zscore"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "iqr"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "isolation_forest"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "residual"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "bootstrap"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "STATIONARY"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "NON-STATIONARY"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "DIFFERENCE-STATIONARY (trend present)"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "TREND-STATIONARY (no unit root rejected)"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "no autocorrelation"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "positive autocorrelation"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "negative autocorrelation"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "ascending variance"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "ascending mean"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "correlation"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "covariance"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "mean"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "std"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "volatility"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "variance"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "skewness"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "skew"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "kurtosis"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "excess kurtosis"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Excellent"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Good"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Fair"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Poor"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Very Poor"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "equal_weight"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "ic_weight"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "max_ic"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "custom"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "TopK Dropout"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Enhanced Indexing"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Weight-Based Strategy"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Risk Parity"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Mean-Variance Optimization"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "daily"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "weekly"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "monthly"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Long-only portfolios"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Stock selection"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Momentum strategies"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Index enhancement"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Low tracking error"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Institutional mandates"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Custom weighting"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Risk parity"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Flexible allocation"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Diversified portfolios"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Risk-balanced allocation"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Multi-asset"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Classical portfolio theory"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Risk-return optimization"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Academic research"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Equal risk contribution from each asset"),
        QT_TRANSLATE_NOOP("QuantSeriesLabels", "Markowitz mean-variance optimal portfolio"),
    };
    for (const auto* text : labels)
        if (key == QLatin1String(text))
            return QCoreApplication::translate("QuantSeriesLabels", text);
    return key;
}

inline QString command_title(const QString& command) {
    return label(command.toUpper().replace('_', ' '));
}

inline void add_options(QComboBox* combo, const QStringList& keys) {
    combo->setProperty("inputMemoryLegacyTextIsData", true);
    for (const auto& key : keys)
        combo->addItem(label(key), key);
}

} // namespace fincept::screens::quant_series
