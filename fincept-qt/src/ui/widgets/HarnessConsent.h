#pragma once

#include <QString>

#include <functional>

class QWidget;

namespace fincept::ui {

/// The one-time terminal-AI consent dialog for a harness: it names the vendor
/// that will receive the data and what is sent. Asynchronous (window-modal);
/// `done(true)` after the user agreed — the consent is then stored and, with
/// `enable_default`, "Use for terminal AI" is switched on. GUI thread.
void request_harness_terminal_consent(QWidget* parent, const QString& harness_id, bool enable_default,
                                      std::function<void(bool agreed)> done = {});

/// Show that dialog whenever HarnessRegistry::terminal_consent_requested fires
/// (e.g. the Agent Workbench's "Use for terminal AI" checkbox). Idempotent.
void install_harness_consent_handler();

} // namespace fincept::ui
