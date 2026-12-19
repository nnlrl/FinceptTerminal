#include "no_auth/data_sources/DatasetSourcesSection.h"

#include "screens/settings/CompactSettingsList.h"

#include <QFutureWatcher>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QtConcurrentRun>

namespace fincept::screens {
namespace {

namespace sources = no_auth::data_sources;
using sources::Status;

QString catalog_text(const QString& label) {
    return QCoreApplication::translate("DatasetCatalog", label.toUtf8().constData());
}

QString description(const sources::Dataset& dataset) {
    static const QHash<QString, const char*> notes{
        {"rates.treasury", QT_TRANSLATE_NOOP("DatasetCatalog", "Daily Treasury yields by maturity")},
        {"rates.euro_curve", QT_TRANSLATE_NOOP("DatasetCatalog", "AAA euro area government bond spot rates")},
        {"rates.china_curve", QT_TRANSLATE_NOOP("DatasetCatalog", "Chinese government bond yields by maturity")},
        {"volatility.vix_futures", QT_TRANSLATE_NOOP("DatasetCatalog", "Volatility futures settlements by expiry")},
        {"crypto.global", QT_TRANSLATE_NOOP("DatasetCatalog", "Market cap, 24-hour volume and coin dominance")},
        {"crypto.trending", QT_TRANSLATE_NOOP("DatasetCatalog", "Cryptocurrencies ranked by search activity")},
        {"calendar.economic", QT_TRANSLATE_NOOP("DatasetCatalog", "Release dates and forecasts for economic data")},
        {"macro.upcoming-events", QT_TRANSLATE_NOOP("DatasetCatalog", "Upcoming economic releases and events")},
        {"calendar.earnings", QT_TRANSLATE_NOOP("DatasetCatalog", "Scheduled earnings announcements")},
        {"calendar.ipos", QT_TRANSLATE_NOOP("DatasetCatalog", "IPO dates and listing progress")},
        {"calendar.splits", QT_TRANSLATE_NOOP("DatasetCatalog", "Stock split ratios and effective dates")},
        {"analyst.overview", QT_TRANSLATE_NOOP("DatasetCatalog", "Analyst ratings and price targets")},
        {"options.chain", QT_TRANSLATE_NOOP("DatasetCatalog", "Option quotes by expiry and strike")},
        {"ownership.overview", QT_TRANSLATE_NOOP("DatasetCatalog", "Institutional and major shareholder positions")},
        {"equity.trades.us", QT_TRANSLATE_NOOP("DatasetCatalog", "Live trade prices and sizes on IEX")},
        {"equity.trades.cn", QT_TRANSLATE_NOOP("DatasetCatalog", "Recent trades polled every five seconds")},
        {"equity.orderbook.us", QT_TRANSLATE_NOOP("DatasetCatalog", "Best bid, offer and size on IEX")},
        {"equity.orderbook.cn", QT_TRANSLATE_NOOP("DatasetCatalog", "Five price levels polled every three seconds")},
        {"macro.ceic.indicators", QT_TRANSLATE_NOOP("DatasetCatalog", "Available macroeconomic indicators")},
        {"macro.ceic.series", QT_TRANSLATE_NOOP("DatasetCatalog", "Historical values for a selected indicator")},
        {"macro.ceic.series.countries", QT_TRANSLATE_NOOP("DatasetCatalog", "Economies with historical data")},
        {"macro.ceic.series.indicators", QT_TRANSLATE_NOOP("DatasetCatalog", "Indicators with historical time series")},
        {"macro.wgb.central-bank-rates", QT_TRANSLATE_NOOP("DatasetCatalog", "Compare central bank policy rates")},
        {"macro.wgb.country-detail", QT_TRANSLATE_NOOP("DatasetCatalog", "Policy rates and government bond yields")},
        {"macro.wgb.inverted-yields", QT_TRANSLATE_NOOP("DatasetCatalog", "Spreads between long and short maturities")},
    };
    const auto* note = notes.value(dataset.id + '.' + dataset.market, notes.value(dataset.id));
    return note ? QCoreApplication::translate("DatasetCatalog", note) : dataset.id;
}

QString status_text(Status status) {
    switch (status) {
    case Status::Available:
        return QCoreApplication::translate("DatasetSourcesSection", "Available");
    case Status::MissingKey:
        return QCoreApplication::translate("DatasetSourcesSection", "Missing API key");
    case Status::Unavailable:
        return QCoreApplication::translate("DatasetSourcesSection", "Unavailable");
    case Status::CredentialReadError:
        return QCoreApplication::translate("DatasetSourcesSection", "Credential read error");
    }
    return {};
}

} // namespace

DatasetSourcesSection::DatasetSourcesSection(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(18, 16, 18, 12);
    root->setSpacing(10);
    auto* heading = new QHBoxLayout;
    auto* title = new QLabel(tr("DATASET SOURCES"));
    title->setStyleSheet(settings_styles::section_title_ss());
    heading->addWidget(title);
    summary_ = new QLabel;
    summary_->setWordWrap(true);
    summary_->setStyleSheet(settings_styles::label_ss());
    summary_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    heading->addWidget(summary_, 1);
    root->addLayout(heading);
    auto* info = new QLabel(tr("Changes apply to the next request. Datasets with one source are read-only."));
    info->setWordWrap(true);
    info->setStyleSheet(settings_styles::label_ss());
    root->addWidget(info);
    list_ = new CompactSettingsList(tr("Search datasets, markets or providers…"),
        {status_text(Status::Available), status_text(Status::MissingKey), status_text(Status::Unavailable),
         status_text(Status::CredentialReadError)}, this);
    root->addWidget(list_, 1);
}

void DatasetSourcesSection::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    summary_->setText(tr("Loading data sources…"));
    list_->setEnabled(false);
    list_->set_loading(true);
    const auto generation = ++load_generation_;
    auto* watcher = new QFutureWatcher<sources::CatalogState>(this);
    connect(watcher, &QFutureWatcher<sources::CatalogState>::finished, this, [this, watcher, generation] {
        watcher->deleteLater();
        if (generation != load_generation_)
            return;
        state_ = watcher->result();
        for (int i = 0; i < state_.datasets.size(); ++i) {
            if (i == editors_.size())
                add_dataset(i);
            const auto& saved = state_.datasets.at(i);
            auto* combo = editors_.at(i).source;
            const QSignalBlocker block(combo);
            combo->setCurrentIndex(combo->findData(saved.selection));
            combo->setEnabled(state_.selections_read && combo->count() > 1);
            display_selection(i);
        }
        update_summary();
        list_->setEnabled(true);
        list_->set_loading(false);
    });
    watcher->setFuture(QtConcurrent::run([] { return sources::read_catalog_state(sources::catalog()); }));
}

void DatasetSourcesSection::add_dataset(int index) {
    const auto& dataset = sources::catalog().at(index);
    const auto title = QStringLiteral("%1  ·  %2").arg(catalog_text(dataset.name), catalog_text(dataset.market_name));
    QStringList keywords{dataset.id, dataset.name, dataset.market_name};
    auto* combo = new SettingsSourceCombo;
    combo->setAccessibleName(title);
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo->setMinimumContentsLength(8);
    combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    for (const auto& source : dataset.sources) {
        keywords << source.id << source.name << catalog_text(source.name) << source.credential
                 << source.additional_credential;
        combo->addItem(catalog_text(source.name), source.id);
    }
    auto& row = list_->add_row(catalog_text(dataset.group), catalog_text(dataset.name), description(dataset),
                               keywords.join(' '), catalog_text(dataset.market_name));
    row.editor->addWidget(combo, 1);
    auto* credentials = new QPushButton(tr("Open Credentials"));
    row.editor->addWidget(credentials);
    editors_.append({combo, row.description, credentials});
    connect(credentials, &QPushButton::clicked, this, [this, credentials] {
        emit credentials_requested(credentials->property("credentialKey").toString());
    });
    connect(combo, &QComboBox::currentIndexChanged, this, [this, index, combo](int selected) {
        if (selected < 0)
            return;
        auto& saved = state_.datasets[index];
        const auto id = combo->itemData(selected).toString();
        if (sources::select_source(sources::catalog().at(index), id).is_err()) {
            const QSignalBlocker block(combo);
            combo->setCurrentIndex(combo->findData(saved.selection));
            QMessageBox::warning(this, tr("DATASET SOURCES"), tr("Could not save the source selection. Try again."));
            return;
        }
        saved.selection = id;
        display_selection(index);
        update_summary();
        list_->refresh();
    });
}

void DatasetSourcesSection::display_selection(int index) {
    const auto& dataset = sources::catalog().at(index);
    const auto& editor = editors_.at(index);
    const auto& saved = state_.datasets.at(index);
    const int current = editor.source->currentIndex();
    if (current < 0)
        return;
    for (int i = 0; i < dataset.sources.size(); ++i) {
        const auto& status = saved.statuses.at(i);
        auto name = catalog_text(dataset.sources.at(i).name);
        if (i != current)
            name += QStringLiteral(" — ") + status_text(status.status);
        editor.source->setItemText(i, name);
        editor.source->setItemData(i, status.reason, Qt::ToolTipRole);
    }
    const auto& source = dataset.sources.at(current);
    const auto& status = saved.statuses.at(current);
    const auto color = status.status == Status::Available ? ui::colors::SUCCESS()
                     : status.status == Status::MissingKey ? ui::colors::WARNING() : ui::colors::DANGER();
    list_->set_status(index, static_cast<int>(status.status), color);
    editor.source->setToolTip(catalog_text(source.name));
    editor.note->setText(status.reason.isEmpty() ? description(dataset) : status.reason);
    editor.credentials->setProperty("credentialKey", source.credential);
    editor.credentials->setVisible(!source.credential.isEmpty());
}

void DatasetSourcesSection::update_summary() {
    if (!state_.selections_read) {
        summary_->setText(tr("Could not read the saved source selection. Reopen this page to retry."));
        return;
    }
    QMap<Status, int> counts;
    for (int i = 0; i < editors_.size(); ++i) {
        const int selected = editors_.at(i).source->currentIndex();
        if (selected >= 0)
            ++counts[state_.datasets.at(i).statuses.at(selected).status];
    }
    QStringList parts{tr("Total %1").arg(editors_.size())};
    for (auto it = counts.cbegin(); it != counts.cend(); ++it)
        parts << status_text(it.key()) + ' ' + QString::number(it.value());
    summary_->setText(parts.join(QStringLiteral("    ")));
}

} // namespace fincept::screens
