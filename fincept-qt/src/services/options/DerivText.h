#pragma once

#include <QCoreApplication>
#include <QStringList>

#include <string>

namespace fincept::services::options::deriv_text {

inline QString timestamp_format() {
    return QCoreApplication::translate("DerivText", "d MMM HH:mm");
}
inline QString short_date_format() {
    return QCoreApplication::translate("DerivText", "d MMM yy");
}
inline QString date_format() {
    return QCoreApplication::translate("DerivText", "d MMM yyyy");
}
inline QString month_format() {
    return QCoreApplication::translate("DerivText", "MMM yyyy");
}
inline QString day_format() {
    return QCoreApplication::translate("DerivText", "d MMM");
}

// The engines and the quote script return English descriptions alongside their
// machine-readable results. Only translate these known descriptions for display.
// Never pass user-defined strategy names, symbols, logs or arbitrary data here.
inline QString label(const QString& raw) {
    static constexpr const char* labels[] = {
        // Pricing and calibration diagnostics
        QT_TRANSLATE_NOOP("DerivText", "Payment frequency must be one of 1, 2, 3, 4, 6 or 12 per year"),
        QT_TRANSLATE_NOOP("DerivText", "Yield is too low to discount cash flows (YTM <= -100% per year)"),
        QT_TRANSLATE_NOOP("DerivText", "Settlement must be before maturity"),
        QT_TRANSLATE_NOOP("DerivText", "Coupon schedule too long - check the dates"),
        QT_TRANSLATE_NOOP("DerivText", "Invalid coupon schedule"),
        QT_TRANSLATE_NOOP("DerivText", "Bond price underflows to zero at this yield - check the maturity date"),
        QT_TRANSLATE_NOOP("DerivText", "Bond price underflows to zero within the -5% to 100% yield search - "
                                       "check the maturity date"),
        QT_TRANSLATE_NOOP("DerivText", "Could not converge on YTM - the clean price is outside what any yield "
                                       "between -5% and 100% can produce for this bond"),
        QT_TRANSLATE_NOOP("DerivText", "Spot and strike must be positive"),
        QT_TRANSLATE_NOOP("DerivText", "Time to expiry must be positive"),
        QT_TRANSLATE_NOOP("DerivText", "Volatility must be positive"),
        QT_TRANSLATE_NOOP("DerivText", "Notional must be positive"),
        QT_TRANSLATE_NOOP("DerivText", "Maturity must be after effective date"),
        QT_TRANSLATE_NOOP("DerivText", "Payment schedule too long - check the dates"),
        QT_TRANSLATE_NOOP("DerivText", "Discount factors overflow at this rate and tenor - check the dates"),
        QT_TRANSLATE_NOOP("DerivText", "Maturity must be after valuation date"),
        QT_TRANSLATE_NOOP("DerivText", "LGD must be positive (recovery < 100%)"),
        QT_TRANSLATE_NOOP("DerivText", "Spread and coupon must not be negative"),
        QT_TRANSLATE_NOOP("DerivText", "Premium schedule too long - check the dates"),
        QT_TRANSLATE_NOOP("DerivText", "Could not calibrate a hazard rate to this spread and recovery"),
        QT_TRANSLATE_NOOP("DerivText", "The swap has no payments: check the expiry and the tenor."),
        QT_TRANSLATE_NOOP("DerivText", "Black-76 needs a positive forward swap rate and strike; use the "
                                       "Bachelier (normal) model."),
        QT_TRANSLATE_NOOP("DerivText", "Enter a positive market price."),
        QT_TRANSLATE_NOOP("DerivText", "The bond has no cash flows left or no curve is loaded."),
        QT_TRANSLATE_NOOP("DerivText", "No spread over the curve reprices this price: check the price, the "
                                       "coupon and the maturity."),
        QT_TRANSLATE_NOOP("DerivText", "Spot and the time to delivery must be positive."),
        QT_TRANSLATE_NOOP("DerivText", "The income is worth more than the spot price: check the amounts."),
        QT_TRANSLATE_NOOP("DerivText", "the expiry has no time left"),
        QT_TRANSLATE_NOOP("DerivText", "fewer than 5 usable quotes"),
        QT_TRANSLATE_NOOP("DerivText", "the quotes cover too narrow a strike range"),
        QT_TRANSLATE_NOOP("DerivText", "the fit did not converge"),
        // Strategy templates and margin descriptions
        QT_TRANSLATE_NOOP("DerivText", "choose an expiry first"),
        QT_TRANSLATE_NOOP("DerivText", "this strategy needs a later expiry than the one chosen"),
        QT_TRANSLATE_NOOP("DerivText", "no strikes are listed for that expiry"),
        QT_TRANSLATE_NOOP("DerivText", "not enough strikes listed for this width - use a smaller width"),
        QT_TRANSLATE_NOOP("DerivText", "no usable quote for one of the legs - pick another expiry or width"),
        QT_TRANSLATE_NOOP("DerivText", "defined risk: maximum loss at expiry"),
        QT_TRANSLATE_NOOP("DerivText", "covered by the stock; long options paid in full"),
        QT_TRANSLATE_NOOP("DerivText", "uncovered short options: 15 % / 10 % rule"),
        QT_TRANSLATE_NOOP("DerivText", "uncovered short options: 20 % / 10 % rule"),
        QT_TRANSLATE_NOOP("DerivText", "stock at 50 % (Reg-T initial)"),
        QT_TRANSLATE_NOOP("DerivText", "Bullish, limited risk"),
        QT_TRANSLATE_NOOP("DerivText", "Bearish, limited risk"),
        QT_TRANSLATE_NOOP("DerivText", "Moderately bullish"),
        QT_TRANSLATE_NOOP("DerivText", "Moderately bearish"),
        QT_TRANSLATE_NOOP("DerivText", "Neutral to bullish"),
        QT_TRANSLATE_NOOP("DerivText", "Neutral to bearish"),
        QT_TRANSLATE_NOOP("DerivText", "Big move either way"),
        QT_TRANSLATE_NOOP("DerivText", "Range-bound, unlimited risk"),
        QT_TRANSLATE_NOOP("DerivText", "Big move either way, cheaper"),
        QT_TRANSLATE_NOOP("DerivText", "Pinned near the middle strike"),
        QT_TRANSLATE_NOOP("DerivText", "Pinned near the money, defined risk"),
        QT_TRANSLATE_NOOP("DerivText", "Range-bound, defined risk"),
        QT_TRANSLATE_NOOP("DerivText", "Neutral near term, vol up"),
        QT_TRANSLATE_NOOP("DerivText", "Mildly bullish over time"),
        QT_TRANSLATE_NOOP("DerivText", "Mildly bullish, risk above"),
        QT_TRANSLATE_NOOP("DerivText", "Mildly bearish, risk below"),
        QT_TRANSLATE_NOOP("DerivText", "Own the stock, capped both ways"),
        QT_TRANSLATE_NOOP("DerivText", "Own the stock, earn premium"),
        QT_TRANSLATE_NOOP("DerivText", "Own the stock, insured"),
        QT_TRANSLATE_NOOP("DerivText", "Willing to buy lower"),
        // Scenario presets
        QT_TRANSLATE_NOOP("DerivText", "Spot -20%"),
        QT_TRANSLATE_NOOP("DerivText", "Spot -10%"),
        QT_TRANSLATE_NOOP("DerivText", "Spot +10%"),
        QT_TRANSLATE_NOOP("DerivText", "Spot +20%"),
        QT_TRANSLATE_NOOP("DerivText", "Vol crush -10 pts"),
        QT_TRANSLATE_NOOP("DerivText", "Vol spike +10 pts"),
        QT_TRANSLATE_NOOP("DerivText", "Rates +100 bp"),
        QT_TRANSLATE_NOOP("DerivText", "Rates -100 bp"),
        QT_TRANSLATE_NOOP("DerivText", "One week of decay"),
        QT_TRANSLATE_NOOP("DerivText", "Crash: -20% and +25 vol pts"),
        QT_TRANSLATE_NOOP("DerivText", "Rally: +10% and -5 vol pts"),
        // Quote sources and contract units
        QT_TRANSLATE_NOOP("DerivText", "Cboe delayed quotes"),
        QT_TRANSLATE_NOOP("DerivText", "Yahoo Finance (delayed)"),
        QT_TRANSLATE_NOOP("DerivText", "U.S. Treasury daily par yield curve (CMT)"),
        QT_TRANSLATE_NOOP("DerivText", "USD per barrel"),
        QT_TRANSLATE_NOOP("DerivText", "USD per MMBtu"),
        QT_TRANSLATE_NOOP("DerivText", "USD per gallon"),
        QT_TRANSLATE_NOOP("DerivText", "USD per troy ounce"),
        QT_TRANSLATE_NOOP("DerivText", "USD per pound"),
        QT_TRANSLATE_NOOP("DerivText", "US cents per bushel"),
        QT_TRANSLATE_NOOP("DerivText", "index points"),
        QT_TRANSLATE_NOOP("DerivText", "points of par"),
        QT_TRANSLATE_NOOP("DerivText", "USD per EUR"),
        QT_TRANSLATE_NOOP("DerivText", "USD per JPY"),
        QT_TRANSLATE_NOOP("DerivText", "USD per BTC"),
        QT_TRANSLATE_NOOP("DerivText", "The option chain reply could not be read."),
        QT_TRANSLATE_NOOP("DerivText", "The option chain reply has no contract columns."),
        QT_TRANSLATE_NOOP("DerivText", "The Treasury curve reply could not be read."),
        QT_TRANSLATE_NOOP("DerivText", "The Treasury curve reply has too few points."),
        QT_TRANSLATE_NOOP("DerivText", "The futures curve reply could not be read."),
        QT_TRANSLATE_NOOP("DerivText", "Cboe returned an unreadable reply."),
        QT_TRANSLATE_NOOP("DerivText", "The Yahoo Finance library is not installed."),
        QT_TRANSLATE_NOOP("DerivText", "Yahoo Finance quotes are delayed; bid and ask are often zero outside "
                                       "market hours."),
        QT_TRANSLATE_NOOP("DerivText", "Cboe delayed quotes were unavailable."),
    };
    for (const char* source : labels) {
        if (raw == QLatin1String(source))
            return QCoreApplication::translate("DerivText", source);
    }
    return raw;
}

inline QString message(const QString& raw) {
    // The automatic feed can concatenate a Cboe error with a Yahoo fallback error.
    const auto yahoo = raw.indexOf(QStringLiteral(". Yahoo Finance "));
    if (yahoo >= 0 && raw.startsWith(QStringLiteral("Cboe ")))
        return message(raw.left(yahoo + 1)) + QLatin1Char(' ') + message(raw.mid(yahoo + 2));

    static constexpr const char* formats[] = {
        QT_TRANSLATE_NOOP("DerivText", "year %1 is out of range"),
        QT_TRANSLATE_NOOP("DerivText", "No current option contracts were found for %1."),
        QT_TRANSLATE_NOOP("DerivText", "No contract months could be priced for %1."),
        QT_TRANSLATE_NOOP("DerivText", "No US-listed options for %1. Options are available for US-listed "
                                       "stocks, ETFs and indices."),
        QT_TRANSLATE_NOOP("DerivText", "No listed options found for %1. Options are available for US-listed "
                                       "stocks, ETFs and indices."),
        QT_TRANSLATE_NOOP("DerivText", "'%1' is not a symbol Cboe lists."),
        QT_TRANSLATE_NOOP("DerivText", "Cboe delayed quotes could not be reached (%1)."),
        QT_TRANSLATE_NOOP("DerivText", "Cboe delayed quotes answered HTTP %1."),
        QT_TRANSLATE_NOOP("DerivText", "Cboe lists no options for %1 (HTTP %2)."),
        QT_TRANSLATE_NOOP("DerivText", "Cboe lists no options for %1."),
        QT_TRANSLATE_NOOP("DerivText", "Cboe lists no current options for %1."),
        QT_TRANSLATE_NOOP("DerivText", "Yahoo Finance could not be reached (%1)."),
        QT_TRANSLATE_NOOP("DerivText", "Yahoo Finance lists no options for %1."),
        QT_TRANSLATE_NOOP("DerivText", "Yahoo Finance returned no option quotes for %1."),
        QT_TRANSLATE_NOOP("DerivText", "Yahoo Finance returned no prices for %1 contract months."),
        QT_TRANSLATE_NOOP("DerivText", "Left out %1 contracts with non-standard roots (%2)."),
        QT_TRANSLATE_NOOP("DerivText", "Merged %1 contracts listed under two roots (AM / PM settlement); kept "
                                       "the one with more open interest."),
        QT_TRANSLATE_NOOP("DerivText", "Dropped %1 contracts that had already expired at the quote time."),
    };
    for (const char* source : formats) {
        const QString pattern = QString::fromLatin1(source);
        const auto first = pattern.indexOf(QStringLiteral("%1"));
        if (!raw.startsWith(pattern.left(first)))
            continue;
        const auto second = pattern.indexOf(QStringLiteral("%2"));
        const auto suffix = pattern.mid((second < 0 ? first : second) + 2);
        if (!raw.endsWith(suffix) || raw.size() <= first + suffix.size())
            continue;
        const QString value = raw.mid(first, raw.size() - first - suffix.size());
        const QString text = QCoreApplication::translate("DerivText", source);
        if (second < 0)
            return text.arg(value);
        const auto separator = pattern.mid(first + 2, second - first - 2);
        const auto split = value.indexOf(separator);
        if (split > 0)
            return text.arg(value.left(split), value.mid(split + separator.size()));
    }
    return label(raw);
}

inline QString notes(QStringList items) {
    for (auto& note : items)
        note = message(note);
    return items.join(QLatin1Char(' '));
}

inline QString margin(const std::string& method) {
    const QString raw = QString::fromStdString(method);
    const QString suffix = QStringLiteral("; stock at 50 % (Reg-T initial)");
    if (!raw.endsWith(suffix))
        return label(raw);
    return label(raw.chopped(suffix.size())) + QStringLiteral("; ") + label(suffix.mid(2));
}

} // namespace fincept::services::options::deriv_text
