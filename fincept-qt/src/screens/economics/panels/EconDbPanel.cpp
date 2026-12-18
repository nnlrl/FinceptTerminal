// src/screens/economics/panels/EconDbPanel.cpp
// EconDB macroeconomic indicators panel. econdb.com currently blocks anonymous API access
// (HTTP 403 behind a browser challenge); the panel says so instead of failing per query.
//
// Response shape:
//   { indicator, country, transform, observation_count,
//     metadata: { description, frequency, country, ticker, dataset },
//     observations: [ {date:"YYYY-MM-DD", value:float}, ... ] }
#include "screens/economics/panels/EconDbPanel.h"

#include "core/logging/Logger.h"
#include "services/economics/EconomicsService.h"

#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>

namespace fincept::screens {
namespace {

static constexpr const char* kEconDbScript = "econdb_data.py";
static constexpr const char* kEconDbSourceId = "econdb";
static constexpr const char* kEconDbColor = "#059669"; // green
} // namespace

static const QList<QPair<QString, QString>> kEconDbIndicators = {
    {QT_TRANSLATE_NOOP("EconPreset", "GDP (Nominal)"), "gdp"},
    {QT_TRANSLATE_NOOP("EconPreset", "Real GDP"), "rgdp"},
    {QT_TRANSLATE_NOOP("EconPreset", "CPI Inflation"), "cpi"},
    {QT_TRANSLATE_NOOP("EconPreset", "PPI Inflation"), "ppi"},
    {QT_TRANSLATE_NOOP("EconPreset", "Core Inflation"), "core"},
    {QT_TRANSLATE_NOOP("EconPreset", "Unemployment Rate"), "urate"},
    {QT_TRANSLATE_NOOP("EconPreset", "Employment"), "emp"},
    {QT_TRANSLATE_NOOP("EconPreset", "Industrial Production"), "ip"},
    {QT_TRANSLATE_NOOP("EconPreset", "Retail Sales"), "reta"},
    {QT_TRANSLATE_NOOP("EconPreset", "Consumer Confidence"), "conf"},
    {QT_TRANSLATE_NOOP("EconPreset", "Policy Interest Rate"), "polir"},
    {QT_TRANSLATE_NOOP("EconPreset", "10-Year Yield"), "y10yd"},
    {QT_TRANSLATE_NOOP("EconPreset", "3-Month Yield"), "m3yd"},
    {QT_TRANSLATE_NOOP("EconPreset", "Government Debt (% GDP)"), "gdebt"},
    {QT_TRANSLATE_NOOP("EconPreset", "Current Account (% GDP)"), "ca"},
    {QT_TRANSLATE_NOOP("EconPreset", "Trade Balance"), "tb"},
    {QT_TRANSLATE_NOOP("EconPreset", "Population"), "pop"},
    {QT_TRANSLATE_NOOP("EconPreset", "Consumer Prices"), "prc"},
    {QT_TRANSLATE_NOOP("EconPreset", "Gross Fixed Capital Fmn"), "gfcf"},
    {QT_TRANSLATE_NOOP("EconPreset", "Exports"), "exp"},
    {QT_TRANSLATE_NOOP("EconPreset", "Imports"), "imp"},
};

// 49 countries available in EconDB (ISO2 codes)
static const QList<QPair<QString, QString>> kEconDbCountries = {
    {QT_TRANSLATE_NOOP("EconPreset", "United States"), "US"},  {QT_TRANSLATE_NOOP("EconPreset", "China"), "CN"},
    {QT_TRANSLATE_NOOP("EconPreset", "Germany"), "DE"},        {QT_TRANSLATE_NOOP("EconPreset", "Japan"), "JP"},
    {QT_TRANSLATE_NOOP("EconPreset", "United Kingdom"), "GB"}, {QT_TRANSLATE_NOOP("EconPreset", "France"), "FR"},
    {QT_TRANSLATE_NOOP("EconPreset", "India"), "IN"},          {QT_TRANSLATE_NOOP("EconPreset", "Brazil"), "BR"},
    {QT_TRANSLATE_NOOP("EconPreset", "Canada"), "CA"},         {QT_TRANSLATE_NOOP("EconPreset", "South Korea"), "KR"},
    {QT_TRANSLATE_NOOP("EconPreset", "Australia"), "AU"},      {QT_TRANSLATE_NOOP("EconPreset", "Russia"), "RU"},
    {QT_TRANSLATE_NOOP("EconPreset", "Mexico"), "MX"},         {QT_TRANSLATE_NOOP("EconPreset", "Spain"), "ES"},
    {QT_TRANSLATE_NOOP("EconPreset", "Italy"), "IT"},          {QT_TRANSLATE_NOOP("EconPreset", "Netherlands"), "NL"},
    {QT_TRANSLATE_NOOP("EconPreset", "Switzerland"), "CH"},    {QT_TRANSLATE_NOOP("EconPreset", "Turkey"), "TR"},
    {QT_TRANSLATE_NOOP("EconPreset", "Poland"), "PL"},         {QT_TRANSLATE_NOOP("EconPreset", "Sweden"), "SE"},
    {QT_TRANSLATE_NOOP("EconPreset", "Belgium"), "BE"},        {QT_TRANSLATE_NOOP("EconPreset", "Argentina"), "AR"},
    {QT_TRANSLATE_NOOP("EconPreset", "Austria"), "AT"},        {QT_TRANSLATE_NOOP("EconPreset", "Bangladesh"), "BD"},
    {QT_TRANSLATE_NOOP("EconPreset", "Chile"), "CL"},          {QT_TRANSLATE_NOOP("EconPreset", "Colombia"), "CO"},
    {QT_TRANSLATE_NOOP("EconPreset", "Czech Republic"), "CZ"}, {QT_TRANSLATE_NOOP("EconPreset", "Denmark"), "DK"},
    {QT_TRANSLATE_NOOP("EconPreset", "Egypt"), "EG"},          {QT_TRANSLATE_NOOP("EconPreset", "Finland"), "FI"},
    {QT_TRANSLATE_NOOP("EconPreset", "Greece"), "GR"},         {QT_TRANSLATE_NOOP("EconPreset", "Hong Kong"), "HK"},
    {QT_TRANSLATE_NOOP("EconPreset", "Hungary"), "HU"},        {QT_TRANSLATE_NOOP("EconPreset", "Indonesia"), "ID"},
    {QT_TRANSLATE_NOOP("EconPreset", "Israel"), "IL"},         {QT_TRANSLATE_NOOP("EconPreset", "Malaysia"), "MY"},
    {QT_TRANSLATE_NOOP("EconPreset", "Nigeria"), "NG"},        {QT_TRANSLATE_NOOP("EconPreset", "Norway"), "NO"},
    {QT_TRANSLATE_NOOP("EconPreset", "Pakistan"), "PK"},       {QT_TRANSLATE_NOOP("EconPreset", "Peru"), "PE"},
    {QT_TRANSLATE_NOOP("EconPreset", "Philippines"), "PH"},    {QT_TRANSLATE_NOOP("EconPreset", "Portugal"), "PT"},
    {QT_TRANSLATE_NOOP("EconPreset", "Romania"), "RO"},        {QT_TRANSLATE_NOOP("EconPreset", "Saudi Arabia"), "SA"},
    {QT_TRANSLATE_NOOP("EconPreset", "Singapore"), "SG"},      {QT_TRANSLATE_NOOP("EconPreset", "South Africa"), "ZA"},
    {QT_TRANSLATE_NOOP("EconPreset", "Taiwan"), "TW"},         {QT_TRANSLATE_NOOP("EconPreset", "Thailand"), "TH"},
    {QT_TRANSLATE_NOOP("EconPreset", "Ukraine"), "UA"},        {QT_TRANSLATE_NOOP("EconPreset", "Vietnam"), "VN"},
};

EconDbPanel::EconDbPanel(QWidget* parent) : EconPanelBase(kEconDbSourceId, kEconDbColor, parent) {
    build_base_ui(this);
    connect(&services::EconomicsService::instance(), &services::EconomicsService::result_ready, this,
            &EconDbPanel::on_result);
    // Second action of the preview: the same indicators, key-free, on the DBnomics screen.
    if (auto* pv = load_pane() ? load_pane()->preview() : nullptr) {
        connect(pv, &ui::EmptyState::secondary_clicked, this, []() {
            ui::open_setup_link(ui::SetupLink{QStringLiteral("dbnomics"), QString(), QString()});
        });
    }
}

void EconDbPanel::activate() {
    // econdb.com answers every anonymous API call with HTTP 403 behind a browser (Cloudflare)
    // challenge. The panel stays (FETCH tries the source again) but never runs by itself: its
    // designed preview says why and offers the same indicators on DBnomics.
}

EconPanelBase::LoadPolicy EconDbPanel::load_policy() const {
    LoadPolicy p;
    p.manual = true;
    p.preview_title = tr("EconDB is refusing anonymous requests");
    p.preview_message = tr("econdb.com now blocks API calls without a browser session (HTTP 403). The same "
                           "GDP, inflation, unemployment and trade indicators are available key-free on the "
                           "DBnomics screen.");
    p.preview_run = tr("TRY ECONDB AGAIN");
    p.preview_note = tr("Source currently unavailable");
    p.preview_secondary = tr("OPEN DBNOMICS");
    return p;
}

void EconDbPanel::build_controls(QHBoxLayout* thl) {
    auto lbl = [](const QString& t) {
        auto* l = new QLabel(t);
        l->setObjectName(QStringLiteral("econCtrlLabel"));
        return l;
    };

    indicator_combo_ = new QComboBox;
    for (const auto& p : kEconDbIndicators)
        add_preset(indicator_combo_, p.first, p.second);
    indicator_combo_->setMinimumHeight(26);
    indicator_combo_->setMinimumWidth(180);

    country_combo_ = new QComboBox;
    for (const auto& c : kEconDbCountries)
        add_preset(country_combo_, c.first, c.second);
    country_combo_->setMinimumHeight(26);
    country_combo_->setMinimumWidth(130);

    thl->addWidget(indicator_lbl_ = lbl(tr("INDICATOR")));
    thl->addWidget(indicator_combo_);
    thl->addWidget(country_lbl_ = lbl(tr("COUNTRY")));
    thl->addWidget(country_combo_);
}

void EconDbPanel::on_fetch() {
    const QString indicator = indicator_combo_->currentData().toString();
    const QString country = country_combo_->currentData().toString();

    show_loading(tr("Fetching EconDB: %1 — %2…").arg(indicator_combo_->currentText(), country_combo_->currentText()));

    execute_query(kEconDbSourceId, kEconDbScript, "indicator", {indicator, country},
                  "econdb_" + indicator + "_" + country);
}

void EconDbPanel::on_result(const QString& request_id, const services::EconomicsResult& result) {
    if (result.source_id != kEconDbSourceId)
        return;
    if (!request_id.startsWith("econdb_"))
        return;
    if (!result.success) {
        // The script reports econdb.com's HTTP 403 as code not_supported: the "not available from this
        // source" page (not a fault to retry at once, not a missing key).
        if (result.error_code == QLatin1String("not_supported") ||
            result.error.contains(QLatin1String("source unavailable")) || result.error.contains(QLatin1String("403")))
            show_error(QStringLiteral("[not_supported] ") +
                       tr("econdb.com blocks anonymous API access (HTTP 403). Use the DBnomics screen for the same "
                          "indicators."));
        else
            show_error(result.error);
        return;
    }

    // Primary shape: {observations:[{date,value}], metadata:{description,...}}
    QJsonArray obs = result.data["observations"].toArray();

    // Fallback: service may wrap as {data:[...]}
    if (obs.isEmpty())
        obs = result.data["data"].toArray();

    if (obs.isEmpty()) {
        show_empty(tr("No observations returned"));
        return;
    }

    // Build descriptive title from metadata
    const QJsonObject md = result.data["metadata"].toObject();
    const QString desc = md["description"].toString();
    const QString freq = md["frequency"].toString();
    const QString title = desc.isEmpty() ? "EconDB: " + request_id.mid(7)
                                         : "EconDB: " + desc + (freq.isEmpty() ? "" : " (" + freq + ")");

    SeriesMeta series_meta;
    series_meta.frequency = freq;
    series_meta.note = md["ticker"].toString();
    const QString transform = result.data["transform"].toString();
    if (!transform.isEmpty())
        series_meta.note += (series_meta.note.isEmpty() ? QString() : QStringLiteral(" · ")) +
                            tr("transform: %1").arg(transform);
    set_series_meta(series_meta);
    display(obs, title);
    LOG_DEBUG("EconDbPanel", QString("Displayed %1 observations: %2").arg(obs.size()).arg(title));
}

// ── i18n ──────────────────────────────────────────────────────────────────────

void EconDbPanel::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange)
        retranslateUi();
    EconPanelBase::changeEvent(event);
}

void EconDbPanel::retranslateUi() {
    if (indicator_lbl_)
        indicator_lbl_->setText(tr("INDICATOR"));
    if (country_lbl_)
        country_lbl_->setText(tr("COUNTRY"));
    EconPanelBase::retranslateUi();
}

} // namespace fincept::screens
