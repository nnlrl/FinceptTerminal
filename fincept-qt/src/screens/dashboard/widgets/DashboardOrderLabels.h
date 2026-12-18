#pragma once

#include <QCoreApplication>
#include <QString>

namespace fincept::screens::widgets::order_labels {

// Only localize known display values. The broker payload and cancellation id stay intact.
inline QString side(const QString& raw) {
    const auto key = raw.trimmed().toUpper();
    if (key == "BUY")
        return QCoreApplication::translate("DashboardOrderLabels", "Buy");
    if (key == "SELL")
        return QCoreApplication::translate("DashboardOrderLabels", "Sell");
    if (key == "SELL_SHORT")
        return QCoreApplication::translate("DashboardOrderLabels", "Sell short");
    if (key == "BUY_TO_COVER")
        return QCoreApplication::translate("DashboardOrderLabels", "Buy to cover");
    return raw;
}

inline QString status(const QString& raw) {
    const auto key = raw.trimmed().toLower().replace(' ', '_');
    if (key == "partially_filled" || key == "partial")
        return QCoreApplication::translate("DashboardOrderLabels", "Partially filled");
    if (key == "open" || key == "working")
        return QCoreApplication::translate("DashboardOrderLabels", "Working");
    if (key == "new")
        return QCoreApplication::translate("DashboardOrderLabels", "New");
    if (key == "pending_new")
        return QCoreApplication::translate("DashboardOrderLabels", "Pending new");
    if (key == "pending")
        return QCoreApplication::translate("DashboardOrderLabels", "Pending");
    if (key == "pending_cancel" || key == "cancel_pending")
        return QCoreApplication::translate("DashboardOrderLabels", "Pending cancellation");
    if (key == "pending_replace" || key == "modify_pending")
        return QCoreApplication::translate("DashboardOrderLabels", "Pending replacement");
    if (key == "accepted")
        return QCoreApplication::translate("DashboardOrderLabels", "Accepted");
    if (key == "accepted_for_bidding")
        return QCoreApplication::translate("DashboardOrderLabels", "Accepted for bidding");
    if (key == "trigger_pending")
        return QCoreApplication::translate("DashboardOrderLabels", "Awaiting trigger");
    if (key == "calculated")
        return QCoreApplication::translate("DashboardOrderLabels", "Calculated");
    return raw;
}

} // namespace fincept::screens::widgets::order_labels
