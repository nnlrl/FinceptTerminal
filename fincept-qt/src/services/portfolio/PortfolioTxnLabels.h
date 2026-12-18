#pragma once

#include "screens/portfolio/PortfolioTypes.h"

#include <QCoreApplication>

namespace fincept::portfolio::txn {

// Never put a translated label into the ledger, filters or exports.
inline QString label(const QString& t) {
    if (t == kBuy)
        return QCoreApplication::translate("fincept::screens::PortfolioTxnPanel", "BUY");
    if (t == kSell)
        return QCoreApplication::translate("fincept::screens::PortfolioTxnPanel", "SELL");
    if (t == kDividend)
        return QCoreApplication::translate("fincept::screens::PortfolioTxnPanel", "DIVIDEND");
    if (t == kSplit)
        return QCoreApplication::translate("fincept::screens::PortfolioTxnPanel", "SPLIT");
    if (t == kDeposit)
        return QCoreApplication::translate("fincept::screens::PortfolioTxnPanel", "DEPOSIT");
    if (t == kWithdrawal)
        return QCoreApplication::translate("fincept::screens::PortfolioTxnPanel", "WITHDRAWAL");
    if (t == kFee)
        return QCoreApplication::translate("fincept::screens::PortfolioTxnPanel", "FEE");
    if (t == kTax)
        return QCoreApplication::translate("fincept::screens::PortfolioTxnPanel", "TAX");
    if (t == kInterest)
        return QCoreApplication::translate("fincept::screens::PortfolioTxnPanel", "INTEREST");
    return t;
}

} // namespace fincept::portfolio::txn
