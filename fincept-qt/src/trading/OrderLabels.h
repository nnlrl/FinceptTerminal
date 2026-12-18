#pragma once

#include <QCoreApplication>
#include <QString>

namespace fincept::trading::order_labels {

// For display only. Broker fields (including unknown spellings) stay intact.
inline QString side(const QString& raw) {
    const auto key = raw.trimmed().toUpper().replace(' ', '_').replace('-', '_');
    if (key == "BUY")
        return QCoreApplication::translate("EquityOrderLabels", "BUY");
    if (key == "SELL")
        return QCoreApplication::translate("EquityOrderLabels", "SELL");
    if (key == "LONG")
        return QCoreApplication::translate("EquityOrderLabels", "LONG");
    if (key == "SHORT")
        return QCoreApplication::translate("EquityOrderLabels", "SHORT");
    if (key == "SELL_SHORT")
        return QCoreApplication::translate("EquityOrderLabels", "SELL SHORT");
    if (key == "BUY_TO_COVER")
        return QCoreApplication::translate("EquityOrderLabels", "BUY TO COVER");
    return raw;
}

inline QString type(const QString& raw) {
    const auto key = raw.trimmed().toUpper().replace(' ', '_').replace('-', '_');
    if (key == "MARKET" || key == "MKT")
        return QCoreApplication::translate("EquityOrderLabels", "MARKET");
    if (key == "LIMIT" || key == "LMT")
        return QCoreApplication::translate("EquityOrderLabels", "LIMIT");
    if (key == "STOP_LOSS" || key == "STOP" || key == "SL_M")
        return QCoreApplication::translate("EquityOrderLabels", "STOP LOSS");
    if (key == "STOP_LOSS_LIMIT" || key == "STOP_LIMIT" || key == "SL_L")
        return QCoreApplication::translate("EquityOrderLabels", "STOP LOSS LIMIT");
    return raw;
}

inline QString mode(const QString& raw) {
    const auto key = raw.trimmed().toUpper().replace(' ', '_').replace('-', '_');
    if (key == "PAPER")
        return QCoreApplication::translate("EquityOrderLabels", "PAPER");
    if (key == "LIVE")
        return QCoreApplication::translate("EquityOrderLabels", "LIVE");
    return raw;
}

inline QString status(const QString& raw) {
    const auto key = raw.trimmed().toUpper().replace(' ', '_').replace('-', '_');
    if (key == "PARTIALLY_FILLED" || key == "PARTIAL" || key == "PART_FILLED")
        return QCoreApplication::translate("EquityOrderLabels", "PARTIALLY FILLED");
    if (key == "OPEN" || key == "WORKING")
        return QCoreApplication::translate("EquityOrderLabels", "OPEN");
    if (key == "NEW")
        return QCoreApplication::translate("EquityOrderLabels", "NEW");
    if (key == "PENDING_NEW")
        return QCoreApplication::translate("EquityOrderLabels", "PENDING NEW");
    if (key == "PENDING")
        return QCoreApplication::translate("EquityOrderLabels", "PENDING");
    if (key == "TRANSIT")
        return QCoreApplication::translate("EquityOrderLabels", "TRANSIT");
    if (key == "PENDING_CANCEL" || key == "CANCEL_PENDING")
        return QCoreApplication::translate("EquityOrderLabels", "PENDING CANCEL");
    if (key == "PENDING_REPLACE" || key == "MODIFY_PENDING")
        return QCoreApplication::translate("EquityOrderLabels", "PENDING REPLACE");
    if (key == "ACCEPTED")
        return QCoreApplication::translate("EquityOrderLabels", "ACCEPTED");
    if (key == "ACCEPTED_FOR_BIDDING")
        return QCoreApplication::translate("EquityOrderLabels", "ACCEPTED FOR BIDDING");
    if (key == "TRIGGER_PENDING")
        return QCoreApplication::translate("EquityOrderLabels", "TRIGGER PENDING");
    if (key == "CALCULATED")
        return QCoreApplication::translate("EquityOrderLabels", "CALCULATED");
    if (key == "FILLED" || key == "COMPLETE" || key == "COMPLETED" || key == "TRADED" || key == "EXECUTED")
        return QCoreApplication::translate("EquityOrderLabels", "FILLED");
    if (key == "CANCELLED" || key == "CANCELED")
        return QCoreApplication::translate("EquityOrderLabels", "CANCELLED");
    if (key == "REJECTED")
        return QCoreApplication::translate("EquityOrderLabels", "REJECTED");
    if (key == "EXPIRED")
        return QCoreApplication::translate("EquityOrderLabels", "EXPIRED");
    if (key == "CLOSED")
        return QCoreApplication::translate("EquityOrderLabels", "CLOSED");
    if (key == "REPLACED" || key == "MODIFIED")
        return QCoreApplication::translate("EquityOrderLabels", "REPLACED");
    if (key == "DONE_FOR_DAY")
        return QCoreApplication::translate("EquityOrderLabels", "DONE FOR DAY");
    if (key == "STOPPED")
        return QCoreApplication::translate("EquityOrderLabels", "STOPPED");
    if (key == "SUSPENDED")
        return QCoreApplication::translate("EquityOrderLabels", "SUSPENDED");
    if (key == "HELD")
        return QCoreApplication::translate("EquityOrderLabels", "HELD");
    if (key == "VALIDATION_PENDING")
        return QCoreApplication::translate("EquityOrderLabels", "VALIDATION PENDING");
    if (key == "AMO_REQ_RECEIVED")
        return QCoreApplication::translate("EquityOrderLabels", "AMO REQ RECEIVED");
    if (key == "OPEN_PENDING")
        return QCoreApplication::translate("EquityOrderLabels", "OPEN PENDING");
    if (key == "MODIFY_VALIDATION_PENDING")
        return QCoreApplication::translate("EquityOrderLabels", "MODIFY VALIDATION PENDING");
    return raw;
}

} // namespace fincept::trading::order_labels
