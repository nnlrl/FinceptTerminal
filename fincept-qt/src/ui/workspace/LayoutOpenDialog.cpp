#include "ui/workspace/LayoutOpenDialog.h"

#include "core/layout/LayoutCatalog.h"
#include "core/layout/LayoutTemplates.h"
#include "core/profile/ProfilePaths.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QIcon>
#include <QListWidget>
#include <QListWidgetItem>
#include <QSize>
#include <QVBoxLayout>

namespace fincept::ui {

LayoutOpenDialog::LayoutOpenDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("Open Layout"));
    setMinimumSize(560, 400);

    auto* vl = new QVBoxLayout(this);
    list_ = new QListWidget;
    vl->addWidget(list_, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Open | QDialogButtonBox::Cancel, this);
    vl->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
        if (auto* item = list_->currentItem()) {
            selected_id_ = LayoutId::from_string(item->data(Qt::UserRole).toString());
            accept();
        }
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(list_, &QListWidget::itemDoubleClicked, this, [buttons](QListWidgetItem*) { emit buttons->accepted(); });

    populate();
}

void LayoutOpenDialog::populate() {
    auto r = LayoutCatalog::instance().list_layouts();
    if (r.is_err())
        return;

    // Phase L5: thumbnail icons next to each name.
    list_->setIconSize(QSize(64, 36));
    const QString layouts_dir = ProfilePaths::layouts_dir();
    for (const auto& e : r.value()) {
        const QString updated = QDateTime::fromSecsSinceEpoch(e.updated_at_unix).toString("yyyy-MM-dd HH:mm");
        auto* item = new QListWidgetItem;
        item->setData(Qt::UserRole + 1, QStringList{e.name, e.kind, updated});
        item->setData(Qt::UserRole, e.id.to_string());
        if (!e.thumbnail_path.isEmpty()) {
            const QString abs = layouts_dir + "/" + e.thumbnail_path;
            if (QFileInfo::exists(abs))
                item->setIcon(QIcon(abs));
        }
        list_->addItem(item);
    }
    retranslateUi();
    if (list_->count() > 0)
        list_->setCurrentRow(0);
}

void LayoutOpenDialog::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange)
        retranslateUi();
    QDialog::changeEvent(event);
}

void LayoutOpenDialog::retranslateUi() {
    setWindowTitle(tr("Open Layout"));
    const auto personas = layout::LayoutTemplates::personas();
    for (int i = 0; i < list_->count(); ++i) {
        auto* item = list_->item(i);
        const auto data = item->data(Qt::UserRole + 1).toStringList();
        QString name = data.at(0);
        QString kind = data.at(1);
        if (kind == "builtin") {
            kind = tr("Built-in");
            for (const auto& persona : personas) {
                if (persona.display_name == name)
                    name = QCoreApplication::translate("LaunchpadTemplates", name.toUtf8().constData());
            }
        } else if (kind == "user") {
            kind = tr("Custom");
        } else if (kind == "auto") {
            kind = tr("Autosave");
        }
        item->setText(QString("%1   [%2]   %3").arg(name, kind, data.at(2)));
    }
}

} // namespace fincept::ui
