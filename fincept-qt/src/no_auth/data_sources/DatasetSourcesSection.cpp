#include "no_auth/data_sources/DatasetSourcesSection.h"

#include "no_auth/data_sources/DataSources.h"
#include "screens/settings/SettingsStyles.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QEvent>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QGroupBox>
#include <QLabel>
#include <QMap>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace fincept::screens {
namespace {

namespace sources = no_auth::data_sources;

QString catalog_text(const QString& label) {
    return QCoreApplication::translate("DatasetCatalog", label.toUtf8().constData());
}

QString status_text(sources::Status status) {
    switch (status) {
    case sources::Status::Available:
        return QCoreApplication::translate("DatasetSourcesSection", "Available");
    case sources::Status::MissingKey:
        return QCoreApplication::translate("DatasetSourcesSection", "Missing API key");
    case sources::Status::Unavailable:
        return QCoreApplication::translate("DatasetSourcesSection", "Unavailable");
    case sources::Status::CredentialReadError:
        return QCoreApplication::translate("DatasetSourcesSection", "Credential read error");
    }
    return {};
}

} // namespace

DatasetSourcesSection::DatasetSourcesSection(QWidget* parent) : QWidget(parent) {
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* page = new QWidget(scroll);
    root_ = new QVBoxLayout(page);
    root_->setContentsMargins(24, 24, 24, 24);
    auto* heading = new QLabel(tr("DATASET SOURCES"), page);
    heading->setStyleSheet(settings_styles::section_title_ss());
    root_->addWidget(heading);
    scroll->setWidget(page);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(scroll);
}

void DatasetSourcesSection::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    delete content_;
    content_ = new QLabel(tr("Loading data sources…"), this);
    root_->addWidget(content_);
    const auto generation = ++load_generation_;
    auto* watcher = new QFutureWatcher<sources::CatalogState>(this);
    connect(watcher, &QFutureWatcher<sources::CatalogState>::finished, this, [this, watcher, generation]() {
        if (generation == load_generation_)
            show_catalog(watcher->result());
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run([]() { return sources::read_catalog_state(sources::catalog()); }));
}

bool DatasetSourcesSection::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::Resize || event->type() == QEvent::Show || event->type() == QEvent::FontChange) {
        if (auto* label = qobject_cast<QLabel*>(watched); label && label->width() > 0)
            label->setMinimumHeight(label->heightForWidth(label->width()));
    }
    return QWidget::eventFilter(watched, event);
}

void DatasetSourcesSection::show_catalog(const sources::CatalogState& state) {
    delete content_;
    content_ = new QWidget(this);
    root_->addWidget(content_);
    auto* groups = new QVBoxLayout(content_);
    groups->setContentsMargins(0, 0, 0, 0);
    QMap<QString, QFormLayout*> forms;

    const auto& catalog = sources::catalog();
    for (qsizetype i = 0; i < catalog.size(); ++i) {
        const auto& dataset = catalog.at(i);
        const auto& saved = state.datasets.at(i);
        auto* form = forms.value(dataset.group);
        if (!form) {
            auto* group = new QGroupBox(catalog_text(dataset.group), content_);
            form = new QFormLayout(group);
            form->setRowWrapPolicy(QFormLayout::WrapLongRows);
            forms.insert(dataset.group, form);
            groups->addWidget(group);
        }

        auto* row = new QWidget(content_);
        auto* column = new QVBoxLayout(row);
        column->setContentsMargins(0, 0, 0, 0);
        auto* combo = new QComboBox(row);
        auto* reason = new QLabel(row);
        reason->setTextFormat(Qt::PlainText);
        reason->setWordWrap(true);
        reason->installEventFilter(this);
        auto* credentials = new QPushButton(tr("Open Credentials"), row);
        column->addWidget(combo);
        column->addWidget(reason);
        column->addWidget(credentials, 0, Qt::AlignLeft);
        form->addRow(tr("%1 (%2)").arg(catalog_text(dataset.name), catalog_text(dataset.market_name)), row);

        for (qsizetype j = 0; j < dataset.sources.size(); ++j) {
            const auto& source = dataset.sources.at(j);
            const auto& status = saved.statuses.at(j);
            combo->addItem(tr("%1 — %2").arg(catalog_text(source.name), status_text(status.status)), source.id);
            combo->setItemData(combo->count() - 1, status.reason, Qt::ToolTipRole);
        }
        combo->setCurrentIndex(combo->findData(saved.selection));
        const auto show_detail = [reason, credentials, candidates = &dataset.sources, statuses = saved.statuses](int index) {
            const auto& source = candidates->at(index);
            const auto& status = statuses.at(index);
            reason->setText(status.reason);
            reason->setToolTip(status.reason.toHtmlEscaped());
            if (reason->isVisible())
                reason->setMinimumHeight(reason->heightForWidth(reason->width()));
            reason->setVisible(!status.reason.isEmpty());
            credentials->setProperty("credentialKey", source.credential);
            credentials->setVisible(!source.credential.isEmpty());
        };
        if (combo->currentIndex() >= 0)
            show_detail(combo->currentIndex());
        else {
            reason->hide();
            credentials->hide();
        }
        if (!state.selections_read) {
            combo->setEnabled(false);
            reason->setText(tr("Could not read the saved source selection. Reopen this page to retry."));
            reason->show();
        }
        connect(credentials, &QPushButton::clicked, this, [this, credentials]() {
            emit credentials_requested(credentials->property("credentialKey").toString());
        });
        connect(combo, &QComboBox::currentIndexChanged, this,
                [combo, reason, show_detail, dataset = &dataset, committed = combo->currentIndex()](int index) mutable {
                    if (index < 0)
                        return;
                    if (sources::select_source(*dataset, combo->itemData(index).toString()).is_err()) {
                        QSignalBlocker block(combo);
                        combo->setCurrentIndex(committed);
                        reason->setText(tr("Could not save the source selection. Try again."));
                        reason->show();
                        return;
                    }
                    committed = index;
                    show_detail(index);
                });
    }
    groups->addStretch();
}

} // namespace fincept::screens
