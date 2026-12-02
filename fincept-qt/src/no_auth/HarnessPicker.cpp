#include "no_auth/HarnessPicker.h"

#include "core/agent/AgentRiskMarkers.h"
#include "services/harness/HarnessEligibility.h"
#include "services/harness/HarnessRegistry.h"
#include "services/harness/IHarnessAdapter.h"
#include "ui/widgets/HarnessConsent.h"

#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QLabel>
#include <QPointer>
#include <QProcessEnvironment>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QVBoxLayout>

namespace fincept::no_auth {

namespace {

harness::TerminalEligibility picker_eligibility(const harness::HarnessRegistry& registry,
                                                const harness::HarnessDescriptor& descriptor,
                                                const QStringList& environment_names) {
    return harness::terminal_eligibility(
        registry.terminal_eligibility_input(descriptor, environment_names, QDateTime::currentMSecsSinceEpoch()));
}

} // namespace

HarnessPicker::HarnessPicker(QWidget* parent) : QWidget(parent), choice_(new QComboBox(this)) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(choice_);
    choice_->setProperty(core::agent::kAgentRiskProperty, "account");
    choice_->setSizeAdjustPolicy(QComboBox::AdjustToContents);

    auto& registry = harness::HarnessRegistry::instance();
    connect(&registry, &harness::HarnessRegistry::status_changed, this, &HarnessPicker::refresh);
    connect(&registry, &harness::HarnessRegistry::defaults_changed, this, &HarnessPicker::refresh);
    connect(choice_, &QComboBox::activated, this, [this](int index) { select(choice_->itemData(index).toString()); });
    refresh();
}

void HarnessPicker::open_dialog(QWidget* parent) {
    auto* dialog = new QDialog(parent);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(tr("Choose local agent"));
    auto* layout = new QVBoxLayout(dialog);
    auto* prompt = new QLabel(tr("Choose an installed agent to answer for terminal AI."), dialog);
    prompt->setWordWrap(true);
    layout->addWidget(prompt);
    layout->addWidget(new HarnessPicker(dialog));
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog->open();
    harness::HarnessRegistry::instance().revalidate();
}

void HarnessPicker::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange)
        refresh();
    QWidget::changeEvent(event);
}

void HarnessPicker::refresh() {
    const QSignalBlocker block(choice_);
    auto& registry = harness::HarnessRegistry::instance();
    const QStringList environment_names = QProcessEnvironment::systemEnvironment().keys();
    const QString selected = registry.default_harness();
    const QStringList installed = registry.installed_ids();

    choice_->clear();
    choice_->setAccessibleName(tr("Local agent for terminal AI"));
    choice_->setToolTip(installed.isEmpty() ? tr("No local agents detected yet.") : QString());
    choice_->addItem(tr("Do not use"), QString());
    for (const QString& id : installed) {
        const auto& descriptor = registry.adapter(id)->descriptor();
        const auto eligibility = picker_eligibility(registry, descriptor, environment_names);
        const QString label = eligibility.eligible ? descriptor.display_name
                                                   : tr("%1 — %2").arg(descriptor.display_name, eligibility.label);
        choice_->addItem(label, id);
        auto* item = static_cast<QStandardItemModel*>(choice_->model())->item(choice_->count() - 1);
        item->setEnabled(eligibility.eligible);
        item->setToolTip(eligibility.reason);
        if (id == selected && registry.enabled_for_terminal(id))
            choice_->setCurrentIndex(choice_->count() - 1);
    }
    choice_->setEnabled(!consent_pending_);
}

void HarnessPicker::select(const QString& id) {
    if (consent_pending_)
        return;
    auto& registry = harness::HarnessRegistry::instance();
    if (id.isEmpty()) {
        registry.set_default_harness({});
        return;
    }

    const auto* adapter = registry.adapter(id);
    const QStringList environment_names = QProcessEnvironment::systemEnvironment().keys();
    if (!adapter || !picker_eligibility(registry, adapter->descriptor(), environment_names).eligible) {
        refresh();
        return;
    }
    consent_pending_ = true;
    refresh();
    ui::request_harness_terminal_consent(this, id, true, [self = QPointer<HarnessPicker>(this), id](bool agreed) {
        if (!self)
            return;
        self->consent_pending_ = false;
        auto& registry = harness::HarnessRegistry::instance();
        const auto* adapter = registry.adapter(id);
        if (agreed && adapter &&
            picker_eligibility(registry, adapter->descriptor(), QProcessEnvironment::systemEnvironment().keys())
                .eligible)
            registry.set_default_harness(id);
        self->refresh();
    });
}

} // namespace fincept::no_auth
