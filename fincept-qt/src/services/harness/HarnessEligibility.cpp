// HarnessEligibility.cpp — the terminal-AI eligibility rule (see the header). QtCore only.

#include "services/harness/HarnessEligibility.h"

#include "no_auth/Config.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

namespace fincept::harness {

namespace harness_eligibility_detail {

QString he_time(qint64 ms) {
    return QDateTime::fromMSecsSinceEpoch(ms).toString(QStringLiteral("HH:mm"));
}

/// "ANTHROPIC_API_KEY" or "ANTHROPIC_API_KEY or ANTHROPIC_AUTH_TOKEN".
QString he_vars(const QStringList& vars) {
    if (vars.isEmpty())
        return QCoreApplication::translate("HarnessEligibility", "an API key");
    if (vars.size() == 1)
        return vars.constFirst();
    return vars.mid(0, vars.size() - 1).join(QStringLiteral(", ")) +
           QCoreApplication::translate("HarnessEligibility", " or ") + vars.constLast();
}

} // namespace harness_eligibility_detail

using namespace harness_eligibility_detail;

QString terminal_state_id(TerminalState s) {
    switch (s) {
        case TerminalState::Ready:
            return QStringLiteral("ready");
        case TerminalState::EligibleNotEnabled:
            return QStringLiteral("not_enabled");
        case TerminalState::ConsentNeeded:
            return QStringLiteral("consent_needed");
        case TerminalState::NotInstalled:
            return QStringLiteral("not_installed");
        case TerminalState::Detecting:
            return QStringLiteral("detecting");
        case TerminalState::ChatUnsupported:
            return QStringLiteral("chat_unsupported");
        case TerminalState::ReadOnlyUnverified:
            return QStringLiteral("read_only_unverified");
        case TerminalState::SignedOut:
            return QStringLiteral("signed_out");
        case TerminalState::SubscriptionOnly:
            return QStringLiteral("workbench_only");
        case TerminalState::KeyStripped:
            return QStringLiteral("key_stripped");
        case TerminalState::CoolingDown:
            return QStringLiteral("cooling_down");
    }
    return QStringLiteral("unknown");
}

QStringList key_vars_reaching_child(const HarnessDescriptor& d, const QStringList& system_names, bool subscription_only) {
    QStringList out;
    if (subscription_only && !d.api_key_only)
        return out; // the policy strips every API-key variable of this harness
    for (const QString& v : d.terminal_key_env_vars) {
        for (const QString& n : system_names) {
#ifdef Q_OS_WIN
            const bool same = n.compare(v, Qt::CaseInsensitive) == 0;
#else
            const bool same = n == v;
#endif
            if (same) {
                out << v;
                break;
            }
        }
    }
    return out;
}

TerminalEligibility terminal_eligibility(const TerminalEligibilityInput& in) {
    TerminalEligibility e;
    const HarnessDescriptor& d = in.descriptor;
    const HarnessStatus& st = in.status;
    const QString name = d.display_name.isEmpty() ? d.id : d.display_name;
    const QString vendor = d.vendor.isEmpty() ? name : d.vendor;
    e.docs_url = d.api_key_docs_url.isEmpty() ? d.auth_docs_url : d.api_key_docs_url;

    // ── What the adapter can do on this OS ──
    if (!d.caps.chat) {
        e.label = QCoreApplication::translate("HarnessEligibility", "Workbench only");
        if (!d.caps.enforced_read_only) {
            e.state = TerminalState::ReadOnlyUnverified;
            e.reason = QCoreApplication::translate(
                           "HarnessEligibility",
                           "%1's read-only mode cannot be verified on this system without running it, so "
                           "terminal AI does not use it here. It stays available in the Agent Workbench.")
                           .arg(name);
        } else {
            e.state = TerminalState::ChatUnsupported;
            e.reason =
                d.beta
                    ? QCoreApplication::translate(
                          "HarnessEligibility",
                          "%1 support is in BETA: terminal AI uses it once its read-only mode has "
                          "been verified. It stays available in the Agent Workbench.")
                          .arg(name)
                    : QCoreApplication::translate("HarnessEligibility",
                                                  "%1 cannot answer terminal AI yet. It stays available in the Agent "
                                                  "Workbench.")
                          .arg(name);
        }
        e.docs_url.clear();
        return e;
    }
    if (!st.installed()) {
        const bool detecting = st.detecting || !st.detection_complete;
        e.state = detecting ? TerminalState::Detecting : TerminalState::NotInstalled;
        if (!detecting && st.host_blocked) {
            // Flatpak without the host-command permission: the CLI could not even
            // be looked for — say that, and how to allow it again.
            e.label = QCoreApplication::translate("HarnessEligibility", "No access to your system");
            e.reason = st.detect_error;
            e.docs_url.clear();
            return e;
        }
        e.label = detecting ? QCoreApplication::translate("HarnessEligibility", "Detecting…")
                            : QCoreApplication::translate("HarnessEligibility", "Not installed");
        e.reason =
            detecting
                ? QCoreApplication::translate("HarnessEligibility", "Looking for %1 on this computer.").arg(name)
                : QCoreApplication::translate("HarnessEligibility", "%1 is not installed on this computer.").arg(name);
        e.docs_url = d.install_url;
        return e;
    }

    // ── Authentication under the effective launch policy ──
    const AuthStatus& a = st.auth;
    QString basis;
    if (a.state == AuthState::SignedIn && a.method == QLatin1String("api_key"))
        basis = QStringLiteral("api_key");
    else if (a.state != AuthState::SignedOut && a.method == QLatin1String("cloud"))
        basis = QStringLiteral("cloud");
    else if (!in.key_vars_in_child.isEmpty())
        basis = QStringLiteral("env_key");
    else if (no_auth::kNoAuth && (in.subscription_env_present ||
                                  (a.state == AuthState::SignedIn && a.method == QLatin1String("subscription"))))
        basis = QStringLiteral("subscription");

    if (basis.isEmpty()) {
        e.label = QCoreApplication::translate("HarnessEligibility", "Workbench only");
        if (a.state == AuthState::SignedOut && in.key_vars_in_system.isEmpty()) {
            e.state = TerminalState::SignedOut;
            e.label = QCoreApplication::translate("HarnessEligibility", "Signed out");
            e.reason = QCoreApplication::translate(
                           "HarnessEligibility",
                           "%1 is not signed in. Terminal AI needs it to authenticate with an API key: set "
                           "%2 in your environment, or sign it in with an API key.")
                           .arg(name, he_vars(d.terminal_key_env_vars));
            if constexpr (no_auth::kNoAuth)
                e.reason =
                    QCoreApplication::translate("HarnessEligibility",
                                                "%1 is not signed in. Sign it in with a subscription or an API key.")
                        .arg(name);
        } else if (!in.key_vars_in_system.isEmpty()) {
            e.state = TerminalState::KeyStripped;
            e.reason = QCoreApplication::translate(
                           "HarnessEligibility",
                           "An API key for %1 is set (%2), but your “subscription only” setting removes it "
                           "from its runs. Terminal AI needs the key — change that setting in Settings › "
                           "AI Agents. %1 stays available in the Agent Workbench.")
                           .arg(name, in.key_vars_in_system.join(QStringLiteral(", ")));
            if constexpr (no_auth::kNoAuth)
                e.reason = QCoreApplication::translate(
                               "HarnessEligibility",
                               "The launch policy removes the API key for %1. Sign in with a subscription "
                               "or change the launch policy in Settings › AI Agents.")
                               .arg(name);
        } else {
            e.state = TerminalState::SubscriptionOnly;
            const QString how =
                a.method == QLatin1String("subscription")
                    ? QCoreApplication::translate("HarnessEligibility", "%1 is signed in with a personal %2 plan.")
                          .arg(name, a.plan.isEmpty() ? vendor : a.plan)
                    : QCoreApplication::translate("HarnessEligibility", "%1 is not signed in with an API key.")
                          .arg(name);
            e.reason = how + QLatin1Char(' ') +
                       QCoreApplication::translate(
                           "HarnessEligibility",
                           "%1 does not allow other apps to route requests through a personal sign-in, so "
                           "terminal AI needs an API key: set %2 in your environment (or sign %3 in with "
                           "an API key). It stays available in the Agent Workbench.")
                           .arg(vendor, he_vars(d.terminal_key_env_vars), name);
            if constexpr (no_auth::kNoAuth)
                e.reason =
                    QCoreApplication::translate("HarnessEligibility",
                                                "%1 has no verified subscription or API-key sign-in. Check its sign-in "
                                                "in Settings › AI Agents.")
                        .arg(name);
        }
        return e;
    }

    e.eligible = true;
    e.basis = basis;
    // A cloud login (Bedrock / Vertex / Foundry) or a gateway token involves no
    // Anthropic API key, so the CLI's own "which key" report is not checked.
    bool api_key_var = basis == QLatin1String("api_key");
    for (const QString& v : in.key_vars_in_child)
        api_key_var = api_key_var || v.endsWith(QLatin1String("_API_KEY"));
    e.require_api_key_source = api_key_var && basis != QLatin1String("cloud") &&
                               basis != QLatin1String("subscription");

    // ── Temporarily unavailable ──
    const qint64 until = qMax(st.cooldown_until_ms, in.refused_until_ms);
    if (until > in.now_ms) {
        e.state = TerminalState::CoolingDown;
        const bool rate = st.cooldown_until_ms > in.now_ms;
        e.label = rate ? QCoreApplication::translate("HarnessEligibility", "Rate limited until %1").arg(he_time(until))
                       : QCoreApplication::translate("HarnessEligibility", "Paused until %1").arg(he_time(until));
        e.reason =
            rate ? QCoreApplication::translate("HarnessEligibility",
                                               "%1 reported a rate limit; terminal AI uses the next model until %2.")
                       .arg(name, he_time(until))
                 : QCoreApplication::translate(
                       "HarnessEligibility",
                       "%1 did not use its API key on the last call; terminal AI uses the next model "
                       "until %2.")
                       .arg(name, he_time(until));
        e.eligible = false;
        return e;
    }

    // ── The user's consent and default switch (owner decision 2) ──
    if (!in.consent) {
        e.state = TerminalState::ConsentNeeded;
        e.label = QCoreApplication::translate("HarnessEligibility", "Needs your OK");
        e.reason = QCoreApplication::translate(
                       "HarnessEligibility",
                       "Confirm once that terminal AI may send your messages — and what its tools read in "
                       "the terminal — to %1.")
                       .arg(vendor);
        return e;
    }
    e.usable = true;
    if (!in.enabled_for_terminal) {
        e.state = TerminalState::EligibleNotEnabled;
        e.label = QCoreApplication::translate("HarnessEligibility", "Ready · not default");
        if constexpr (no_auth::kNoAuth)
            e.reason = QCoreApplication::translate("HarnessEligibility",
                                                   "Select this agent for terminal AI to start using it.");
        else
            e.reason = QCoreApplication::translate(
                "HarnessEligibility",
                "Used where you choose it. Switch on “Use for terminal AI” to make it the default.");
        return e;
    }
    e.state = TerminalState::Ready;
    e.usable_by_default = true;
    e.label = QCoreApplication::translate("HarnessEligibility", "Ready");
    if (basis == QLatin1String("subscription"))
        e.reason =
            QCoreApplication::translate("HarnessEligibility", "%1 answers terminal AI with your %2 subscription.")
                .arg(name, vendor);
    else if (basis == QLatin1String("cloud"))
        e.reason =
            QCoreApplication::translate("HarnessEligibility", "%1 answers terminal AI with your cloud provider's key.")
                .arg(name);
    else
        e.reason = QCoreApplication::translate("HarnessEligibility", "%1 answers terminal AI with your %2 API key.")
                       .arg(name, vendor);
    return e;
}

QString subscription_session_refusal(const QString& harness_id, const QString& line) {
    if (harness_id != QLatin1String("claude") || !line.contains(QLatin1String("apiKeySource")))
        return {};
    QJsonParseError pe{};
    const QJsonDocument doc = QJsonDocument::fromJson(line.trimmed().toUtf8(), &pe);
    if (!doc.isObject())
        return {};
    const QJsonObject o = doc.object();
    if (o.value(QStringLiteral("type")).toString() != QLatin1String("system") ||
        o.value(QStringLiteral("subtype")).toString() != QLatin1String("init"))
        return {};
    const QString source = o.value(QStringLiteral("apiKeySource")).toString().trimmed().toLower();
    if (source != QLatin1String("none"))
        return {};
    return QCoreApplication::translate(
        "HarnessEligibility",
        "Claude Code started without an API key (it is using a personal sign-in), so it may not "
        "answer terminal AI. Set ANTHROPIC_API_KEY for it, or keep using it in the Agent Workbench.");
}

} // namespace fincept::harness
