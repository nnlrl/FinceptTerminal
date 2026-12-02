#include "ui/widgets/HarnessConsent.h"

#include "core/logging/Logger.h"
#include "no_auth/Config.h"
#include "services/harness/HarnessRegistry.h"
#include "services/harness/IHarnessAdapter.h"
#include "ui/widgets/MnemonicText.h"

#include <QApplication>
#include <QMessageBox>
#include <QPushButton>
#include <QSet>

namespace fincept::ui {
namespace {

QString harness_consent_tr(const char* text) {
    return QCoreApplication::translate("fincept::ui::ModelBadge", text);
}

QSet<QString>& open_harness_consents() {
    static QSet<QString> open;
    return open;
}

} // namespace

void request_harness_terminal_consent(QWidget* parent, const QString& harness_id, bool enable_default,
                                      std::function<void(bool agreed)> done) {
    auto& reg = harness::HarnessRegistry::instance();
    const harness::IHarnessAdapter* a = reg.adapter(harness_id);
    if (!a) {
        if (done)
            done(false);
        return;
    }
    if (reg.terminal_consent(harness_id)) {
        if (enable_default)
            reg.set_enabled_for_terminal(harness_id, true);
        if (done)
            done(true);
        return;
    }
    if (open_harness_consents().contains(harness_id)) {
        if (done)
            done(false); // already being asked
        return;
    }
    const harness::HarnessDescriptor& d = a->descriptor();
    const QString vendor = d.vendor.isEmpty() ? d.display_name : d.vendor;
    QWidget* host = parent ? parent->window() : QApplication::activeWindow();
    auto* box = new QMessageBox(host);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setIcon(QMessageBox::Question);
    box->setWindowTitle(harness_consent_tr("Use %1 for terminal AI?").arg(d.display_name));
    box->setText(harness_consent_tr("Terminal AI answered by %1 sends your data to %2.").arg(d.display_name, vendor));
    if constexpr (no_auth::kNoAuth) {
        box->setInformativeText(
            harness_consent_tr("Your conversation and data the agent reads through terminal tools, such as "
                               "watchlists, portfolio and order details, go to %1. The agent uses your configured "
                               "subscription or API sign-in and launch policy. API use may be billed by %1.\n\n"
                               "You can withdraw this any time in Settings › LLM Configuration › Terminal AI.")
                .arg(vendor));
    } else {
        box->setInformativeText(
            harness_consent_tr(
                "Your messages, the conversation so far and whatever %1 reads through the terminal's tools — "
                "the screens, tables, watchlists, portfolio and order details you have open — go to %2 and are "
                "billed to your %2 API key. Fincept does not receive them.\n\n"
                "Terminal AI uses %1 only while it signs in with an API key, never with a personal "
                "subscription. Features that send your financial data (Chat Mode tasks, Alpha Arena) still "
                "need their own switch.\n\n"
                "You can withdraw this any time in Settings › LLM Configuration › Terminal AI.")
                .arg(d.display_name, vendor));
    }
    QPushButton* allow = box->addButton(literal_ampersands(harness_consent_tr("Allow — send to %1").arg(vendor)),
                                        QMessageBox::AcceptRole);
    QPushButton* cancel = box->addButton(QMessageBox::Cancel);
    box->setDefaultButton(cancel);
    box->setEscapeButton(cancel);
    box->setWindowModality(host ? Qt::WindowModal : Qt::ApplicationModal);
    open_harness_consents().insert(harness_id);
    QObject::connect(box, &QMessageBox::finished, box, [box, allow, harness_id, enable_default, done](int) {
        open_harness_consents().remove(harness_id);
        const bool agreed = box->clickedButton() == allow;
        if (agreed)
            harness::HarnessRegistry::instance().grant_terminal_consent(harness_id, enable_default);
        LOG_INFO("ModelBadge", QStringLiteral("Terminal AI consent for %1: %2")
                                   .arg(harness_id, agreed ? QStringLiteral("given") : QStringLiteral("declined")));
        if (done)
            done(agreed);
    });
    box->open();
}

void install_harness_consent_handler() {
    static bool installed = false;
    if (installed || !qApp)
        return;
    installed = true;
    QObject::connect(&harness::HarnessRegistry::instance(), &harness::HarnessRegistry::terminal_consent_requested, qApp,
                     [](const QString& id) {
                         request_harness_terminal_consent(QApplication::activeWindow(), id, /*enable_default=*/true);
                     });
}

} // namespace fincept::ui
