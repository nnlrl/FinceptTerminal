#include "no_auth/Hidden.h"

#include "app/DockStateFilter.h"

#include <algorithm>

namespace fincept::no_auth::detail {

bool is_hidden_entry(QStringView id) {
    // Search aliases and archived panel instances share their target's policy.
    if (id.startsWith(u"screen:") || id.startsWith(u"action:"))
        id = id.mid(7);
    else if (id.startsWith(u"docs."))
        id = id.mid(5);
    if (const auto duplicate = id.indexOf(u"#dup"); duplicate >= 0)
        id = id.left(duplicate);

    constexpr QStringView hidden[] = {
        // Screens and actions.
        u"profile",
        u"support",
        u"chat_mode",
        u"quantlib",
        u"geopolitics",
        u"maritime",
        u"billing.plans",
        u"frame.toggle_chat_mode",
        u"help.enterprise",
        u"terminal.lock_now",
        // Legacy entries outside the registries, and the Security & PIN search row.
        u"quantlib_suite",
        u"settings.cloud_sync",
        u"settings.security",
        u"toolbar.account",
        u"shell.logout",
        u"news.analyze",
        // Dashboard widget types and Fincept Macro datasets.
        u"maritime_vessels",
        u"geopolitics_events",
        u"macro.wgb.sovereign-cds",
        u"macro.wgb.bond-spreads",
        u"macro.wgb.credit-ratings",
        u"macro.wgb.yield-forecast",
    };
    if (std::ranges::find(hidden, id) != std::end(hidden))
        return true;

    // Seeded subcommands use <screen>.<section>; keep all modules covered.
    if (const auto section = id.indexOf(u'.'); section >= 0)
        return std::ranges::find(hidden, id.left(section)) != std::end(hidden);
    return false;
}

QByteArray filter_hidden_panels(const QByteArray& state) {
    return dock_state::without_widgets(state, [](const QString& name) { return is_hidden_entry(name); });
}

} // namespace fincept::no_auth::detail
