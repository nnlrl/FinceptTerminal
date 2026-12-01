#include "no_auth/HarnessPicker.h"

#include "services/harness/HarnessEligibility.h"
#include "services/harness/HarnessRegistry.h"
#include "services/harness/IHarnessAdapter.h"

#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QLabel>
#include <QMessageBox>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QVBoxLayout>

namespace fincept::no_auth {

namespace {

harness::TerminalEligibility picker_eligibility(const harness::HarnessRegistry& registry,
                                                const harness::HarnessDescriptor& descriptor,
                                                const QStringList& environment_names) {
    const QString& id = descriptor.id;
    harness::TerminalEligibilityInput input;
    input.descriptor = descriptor;
    input.status = registry.status(id);
    input.key_vars_in_system = harness::key_vars_reaching_child(descriptor, environment_names, false);
    input.key_vars_in_child = harness::key_vars_reaching_child(
        descriptor, environment_names,
        registry.env_policy(id) == QLatin1String(harness::HarnessRegistry::kEnvPolicySubscriptionOnly));
    input.enabled_for_terminal = registry.enabled_for_terminal(id);
    input.consent = registry.terminal_consent(id);
    input.now_ms = QDateTime::currentMSecsSinceEpoch();
    return harness::terminal_eligibility(input);
}

} // namespace

HarnessPicker::HarnessPicker(QWidget* parent) : QWidget(parent), choice_(new QComboBox(this)) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(choice_);
    choice_->setProperty("fincept_agent_risk", "account");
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
    if (registry.terminal_consent(id)) {
        if (!registry.enabled_for_terminal(id))
            registry.set_enabled_for_terminal(id, true);
        registry.set_default_harness(id);
        return;
    }

    consent_pending_ = true;
    refresh();
    const auto& descriptor = adapter->descriptor();
    auto* dialog = new QMessageBox(QMessageBox::Question, tr("Use %1 for terminal AI?").arg(descriptor.display_name),
                                   tr("%1 sends your chat and any data read through terminal tools to %2.")
                                       .arg(descriptor.display_name, descriptor.vendor),
                                   QMessageBox::Yes | QMessageBox::Cancel, this);
    dialog->setTextFormat(Qt::PlainText);
    dialog->setInformativeText(tr("This can include your conversation, open screens, watchlists, portfolio and order "
                                  "details. The agent uses the sign-in and launch policy you configured, and its "
                                  "provider may bill for API use. You can withdraw consent in Settings › LLM Config "
                                  "› Terminal AI."));
    dialog->button(QMessageBox::Yes)->setText(tr("Allow"));
    dialog->setDefaultButton(QMessageBox::Cancel);
    dialog->setEscapeButton(QMessageBox::Cancel);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QMessageBox::finished, this, [this, id](int result) {
        consent_pending_ = false;
        auto& registry = harness::HarnessRegistry::instance();
        const auto* adapter = registry.adapter(id);
        if (result == QMessageBox::Yes && adapter &&
            picker_eligibility(registry, adapter->descriptor(), QProcessEnvironment::systemEnvironment().keys())
                .eligible) {
            registry.grant_terminal_consent(id);
            registry.set_default_harness(id);
        }
        refresh();
    });
    dialog->open();
}

} // namespace fincept::no_auth
