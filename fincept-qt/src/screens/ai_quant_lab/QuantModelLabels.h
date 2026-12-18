#pragma once

#include <QComboBox>
#include <QCoreApplication>
#include <QStringList>

namespace fincept::screens::quant_models {

inline QString label(const QString& key) {
    // Only documented enums and result headings. Never translate arbitrary model output.
    static constexpr const char* names[] = {
        QT_TRANSLATE_NOOP("QuantModelLabels", "regression"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "classification"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "stacking"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "voting"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "random"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "grid"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "sharpe"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "max_drawdown"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "win_rate"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "calmar_ratio"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "ic"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "general"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "research"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "trading_strategy"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "portfolio_management"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "risk_assessment"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "GLOBAL"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "gradient_boosting"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "ensemble"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "train"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "evaluate"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "list_models"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "create_model"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "predict"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "performance"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "run_selection"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "create_ensemble"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "tune_hyperparameters"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "get_results"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "accuracy"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "r2"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "majority class of the training window"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "training-window mean return"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "train_model"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "select_features_by_ic"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "evaluate_expression"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "moving_average"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "bollinger_bands"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "stochastic_oscillator"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "signal"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "histogram"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "upper"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "middle"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "lower"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "returns"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "log_returns"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "momentum"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "volatility"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "drawdown"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "efficient_frontier"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "Hierarchical Risk Parity"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "Minimum Variance"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "Maximum Sharpe Ratio"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "hierarchical_risk_parity"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "minimum_variance"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "maximum_sharpe"),
        QT_TRANSLATE_NOOP("QuantModelLabels", "black_litterman"),
    };
    for (const auto* name : names) {
        if (key == QLatin1String(name))
            return QCoreApplication::translate("QuantModelLabels", name);
    }
    return key;
}

inline QString heading(const QString& key) {
    const QString text = label(key);
    return text == key ? key.toUpper().replace('_', ' ') : text;
}

inline void add_options(QComboBox* combo, const QStringList& keys) {
    // Previously saved selections stored the raw key as the visible text.
    combo->setProperty("inputMemoryLegacyTextIsData", true);
    for (const auto& key : keys)
        combo->addItem(label(key), key);
}

} // namespace fincept::screens::quant_models
