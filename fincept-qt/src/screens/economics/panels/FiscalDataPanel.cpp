// src/screens/economics/panels/FiscalDataPanel.cpp
// US Treasury FiscalData — debt to penny, interest rates, interest expense, exchange rates.
// Script: fiscal_data.py  |  No API key required.
//
// Response shape: { data:[{record_date, <value cols>}] }
#include "screens/economics/panels/FiscalDataPanel.h"

#include "core/logging/Logger.h"
#include "services/economics/EconomicsService.h"

#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>

namespace fincept::screens {
namespace {

static constexpr const char* kFiscalDataScript = "fiscal_data.py";
static constexpr const char* kFiscalDataSourceId = "fiscal_data";
static constexpr const char* kFiscalDataColor = "#0EA5E9"; // Treasury blue
} // namespace

struct FiscalSeries {
    QString label;
    QString command;
    QStringList args;
};

static const QList<FiscalSeries> kFiscalDataSeries = {
    {QT_TRANSLATE_NOOP("EconPreset", "Debt to the Penny"), "debt-to-penny", {"--all"}},
    {QT_TRANSLATE_NOOP("EconPreset", "Avg Interest Rates"), "avg-interest-rates", {"--all"}},
    {QT_TRANSLATE_NOOP("EconPreset", "Interest Expense"), "interest-expense", {"--all"}},
    {QT_TRANSLATE_NOOP("EconPreset", "US Treasury Exchange Rates"), "exchange-rates", {"--limit=250"}},
    {QT_TRANSLATE_NOOP("EconPreset", "Record-Setting Auction Debt"), "record-debt", {}},
};

FiscalDataPanel::FiscalDataPanel(QWidget* parent) : EconPanelBase(kFiscalDataSourceId, kFiscalDataColor, parent) {
    build_base_ui(this);
    connect(&services::EconomicsService::instance(), &services::EconomicsService::result_ready, this,
            &FiscalDataPanel::on_result);
}

void FiscalDataPanel::activate() {
    // The results pane shows the remembered result or loads the selection on show.
}

void FiscalDataPanel::build_controls(QHBoxLayout* thl) {
    dataset_lbl_ = new QLabel(tr("DATASET"));
    dataset_lbl_->setObjectName(QStringLiteral("econCtrlLabel"));

    series_combo_ = new QComboBox;
    for (const auto& s : kFiscalDataSeries)
        add_preset(series_combo_, s.label, s.command);
    series_combo_->setMinimumHeight(26);
    series_combo_->setMinimumWidth(240);

    thl->addWidget(dataset_lbl_);
    thl->addWidget(series_combo_);
}

void FiscalDataPanel::on_fetch() {
    const int idx = series_combo_->currentIndex();
    const auto& series = kFiscalDataSeries[idx];

    show_loading(tr("Fetching FiscalData: %1…").arg(econ_labels::preset(series.label)));

    // EconomicsService::execute() prepends `command` to the argv — pass only
    // the extra flags here.
    execute_query(kFiscalDataSourceId, kFiscalDataScript, series.command, series.args,
                  "fiscal_" + QString(series.command).replace('-', '_'));
}

void FiscalDataPanel::on_result(const QString& request_id, const services::EconomicsResult& result) {
    if (result.source_id != kFiscalDataSourceId)
        return;
    if (!request_id.startsWith("fiscal_"))
        return;
    if (!result.success) {
        show_error(result.error);
        return;
    }

    const QString inline_err = result.data["error"].toString();
    if (!inline_err.isEmpty()) {
        show_error(inline_err);
        return;
    }

    // Response: { data:[{record_date, ...}] }
    QJsonArray rows = result.data["data"].toArray();

    if (rows.isEmpty()) {
        show_empty(tr("No data returned"));
        return;
    }

    const int idx = series_combo_->currentIndex();
    const QString title =
        "FiscalData: " + (idx >= 0 && idx < kFiscalDataSeries.size() ? econ_labels::preset(kFiscalDataSeries[idx].label)
                                                                     : request_id.mid(7));

    // Keep rate units independent of the translated series title.
    if (request_id == QStringLiteral("fiscal_avg_interest_rates")) {
        SeriesMeta meta;
        meta.percent = 1;
        set_series_meta(meta);
    }
    display(rows, title);
    LOG_DEBUG("FiscalDataPanel", QString("Displayed %1 rows: %2").arg(rows.size()).arg(title));
}

// ── i18n ──────────────────────────────────────────────────────────────────────

void FiscalDataPanel::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange)
        retranslateUi();
    EconPanelBase::changeEvent(event);
}

void FiscalDataPanel::retranslateUi() {
    if (dataset_lbl_)
        dataset_lbl_->setText(tr("DATASET"));
    EconPanelBase::retranslateUi();
}

} // namespace fincept::screens
