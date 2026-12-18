// src/screens/equity_research/EquityResearchFormat.h
//
// Number / currency formatting shared by the Equity Research tabs — a thin layer over
// the app's one formatter (ui/formatting/NumberFormat.h), so a market cap, a margin or a
// per-share price reads the same on every tab and follows the user's number locale and
// compact-number scheme (K/M/B or lakh/crore). Missing values render as "—", never as 0,
// "nan" or "inf".
//
// Listing: what a listing is QUOTED in vs what it REPORTS in. London prices are in pence
// (GBp), Johannesburg in cents (ZAc), Tel Aviv in agorot (ILA); Vodafone trades in GBp and
// reports in EUR; an ADR trades in USD and reports in TWD. Every comparison of a price with
// a statement-derived per-share figure goes through Listing: minor units are converted to
// the major unit first, and a different reporting currency is converted at the spot rate
// (FxRateService) — or not compared at all when no rate is known.
#pragma once

#include "services/equity/EquityResearchModels.h"
#include "services/markets/FxRateService.h"
#include "ui/formatting/NumberFormat.h"

#include <QCoreApplication>
#include <QString>

#include <cmath>
#include <limits>
#include <optional>

namespace fincept::screens::equity_fmt {

namespace uf = fincept::ui::formatting;

inline QString dash() {
    return uf::placeholder();
}

inline bool missing(double v) {
    return !std::isfinite(v);
}

/// Display symbol of a currency code ("$", "€", "p" for pence). Prefer money() / price(),
/// which place the symbol per locale and handle suffix symbols.
inline QString currency_symbol(const QString& code) {
    return code.isEmpty() ? QString() : uf::currency_symbol(code);
}

/// Abbreviated number in the user's scheme: 1.23T / 456.78B / 12.30M (or lakh / crore).
inline QString large(double v, int decimals = -1) {
    return missing(v) ? dash() : uf::compact(v, uf::Compact::FromSettings, QString(), decimals);
}

/// Grouped fixed-point number in the user's locale (1,234,567.89 / 1.234.567,89).
inline QString grouped(double v, int decimals = 2) {
    return missing(v) ? dash() : uf::number(v, decimals);
}

/// A fraction as a percentage: 0.1234 → "12.34%"; `signed_` adds "+" to positives.
inline QString pct(double fraction, int decimals = 2, bool signed_ = false) {
    return missing(fraction) ? dash() : uf::fraction_pct(fraction, decimals, signed_);
}

/// Percentage points: "+0.35 pp".
inline QString pp(double points, int decimals = 1) {
    return missing(points) ? dash() : uf::pp(points, decimals, true);
}

/// A multiple: "12.3x"; "—" for missing / non-positive values (a negative P/E is "no
/// earnings", not "cheap").
inline QString multiple(double v, int decimals = 1) {
    return (missing(v) || v <= 0.0) ? dash() : uf::ratio(v, decimals);
}

/// A per-share price in its own currency as quoted: "$182.40", "116.95p", "¥3,418",
/// "₹1,339.70". `decimals` = -1 picks them from the currency and magnitude.
inline QString price(double v, const QString& currency_code, int decimals = -1) {
    if (missing(v))
        return dash();
    uf::InstrumentFmt f;
    f.currency = currency_code;
    f.decimals = decimals;
    return uf::price_with_symbol(v, f);
}

/// An amount of money, abbreviated: "$3.95T", "€6.40B", "₹1.81 L Cr". Minor-unit codes
/// are taken as their major currency (market caps are reported in pounds, not pence).
inline QString money(double v, const QString& currency_code) {
    if (missing(v))
        return dash();
    const QString ccy = currency_code.isEmpty() ? QString() : uf::major_currency(currency_code);
    return uf::money(v, ccy, uf::Compact::FromSettings);
}

/// money() with a "+" on positives.
inline QString signed_money(double v, const QString& currency_code) {
    if (missing(v))
        return dash();
    const QString ccy = currency_code.isEmpty() ? QString() : uf::major_currency(currency_code);
    return uf::signed_money(v, ccy, uf::Compact::FromSettings);
}

/// What a listing is quoted in vs what its statements are reported in.
struct Listing {
    QString quote;     ///< trading currency as quoted ("GBp", "USD"); may be empty
    QString reporting; ///< statements currency ("EUR"); empty = same as the quote's major

    QString quote_major() const { return quote.isEmpty() ? QString() : uf::major_currency(quote); }
    QString reporting_major() const {
        return reporting.isEmpty() ? quote_major() : uf::major_currency(reporting);
    }
    /// Quoted in a minor unit (pence, cents, agorot).
    bool minor_quote() const { return !quote.isEmpty() && uf::minor_unit_divisor(quote) > 1; }
    /// Quote and statements share a major currency (GBp vs GBP counts as the same).
    bool same_currency() const { return reporting_major().isEmpty() || reporting_major() == quote_major(); }
    /// A quoted price in the major unit: 116.95 GBp → 1.1695 (GBP).
    double to_major(double quoted) const { return quote.isEmpty() ? quoted : uf::to_major_units(quoted, quote); }
    /// A quoted price (pence) → the reporting currency, at the spot rate when the
    /// currencies differ. NaN when no rate is known yet.
    double quote_to_reporting(double quoted) const {
        if (missing(quoted))
            return quoted;
        const double major = to_major(quoted);
        if (same_currency())
            return major;
        const auto r = services::FxRateService::instance().rate(quote_major(), reporting_major());
        return r ? major * *r : std::numeric_limits<double>::quiet_NaN();
    }
    /// An amount in the reporting currency → quoted units (pence for GBp). NaN without a rate.
    double reporting_to_quote(double amount) const {
        if (missing(amount))
            return amount;
        double major = amount;
        if (!same_currency()) {
            const auto r = services::FxRateService::instance().rate(reporting_major(), quote_major());
            if (!r)
                return std::numeric_limits<double>::quiet_NaN();
            major = amount * *r;
        }
        return quote.isEmpty() ? major : major * uf::minor_unit_divisor(quote);
    }
    /// Spot rate reporting → quote major, when the currencies differ (nullopt when same or unknown).
    std::optional<double> fx_reporting_to_quote() const {
        if (same_currency())
            return std::nullopt;
        return services::FxRateService::instance().rate(reporting_major(), quote_major());
    }
    /// Subscribe the FX legs this listing needs (FxRateService::rates_changed follows).
    void ensure_fx() const {
        if (!same_currency() && !quote_major().isEmpty())
            services::FxRateService::instance().ensure({{reporting_major(), quote_major()}});
    }
    /// "Quoted in GBp (pence) · reports in EUR" — empty when nothing is known.
    QString describe() const {
        if (quote.isEmpty())
            return {};
        QString q = minor_quote()
                        ? QCoreApplication::translate("EquityResearchFormat", "Quoted in %1 (1/%2 %3)")
                              .arg(quote)
                              .arg(uf::minor_unit_divisor(quote))
                              .arg(quote_major())
                        : QCoreApplication::translate("EquityResearchFormat", "Quoted in %1").arg(quote);
        if (!reporting.isEmpty())
            q += QStringLiteral(" · ") +
                 QCoreApplication::translate("EquityResearchFormat", "reports in %1").arg(reporting_major());
        return q;
    }
};

inline Listing listing_of(const services::equity::StockInfo& info) {
    return Listing{info.currency, info.financial_currency};
}

/// Display only. Sector norms and valuation models need Yahoo's original classification.
inline QString classification(const QString& value) {
    static const char* const labels[] = {
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Technology"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Communication Services"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Consumer Cyclical"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Consumer Defensive"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Healthcare"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Industrials"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Basic Materials"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Energy"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Utilities"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Real Estate"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Financial Services"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Consumer Electronics"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Software - Application"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Software - Infrastructure"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Information Technology Services"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Semiconductors"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Semiconductor Equipment & Materials"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Computer Hardware"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Electronic Components"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Electronics & Computer Distribution"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Communication Equipment"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Scientific & Technical Instruments"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Solar"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Internet Content & Information"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Telecom Services"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Advertising Agencies"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Broadcasting"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Entertainment"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Publishing"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Electronic Gaming & Multimedia"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Internet Retail"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Auto Manufacturers"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Auto Parts"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Auto & Truck Dealerships"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Apparel Manufacturers"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Apparel Retail"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Department Stores"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Footwear & Accessories"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Furnishings, Fixtures & Appliances"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Gambling"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Home Improvement Retail"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Leisure"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Lodging"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Luxury Goods"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Packaging & Containers"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Personal Services"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Recreational Vehicles"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Residential Construction"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Resorts & Casinos"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Restaurants"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Specialty Retail"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Travel Services"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Beverages - Brewers"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Beverages - Non-Alcoholic"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Beverages - Wineries & Distilleries"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Confectioners"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Discount Stores"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Education & Training Services"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Farm Products"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Food Distribution"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Grocery Stores"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Household & Personal Products"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Packaged Foods"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Tobacco"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Biotechnology"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Diagnostics & Research"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Drug Manufacturers - General"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Drug Manufacturers - Specialty & Generic"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Health Information Services"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Healthcare Plans"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Medical Care Facilities"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Medical Devices"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Medical Distribution"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Medical Instruments & Supplies"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Pharmaceutical Retailers"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Aerospace & Defense"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Airlines"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Airports & Air Services"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Building Products & Equipment"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Business Equipment & Supplies"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Conglomerates"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Consulting Services"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Electrical Equipment & Parts"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Engineering & Construction"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Farm & Heavy Construction Machinery"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Industrial Distribution"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Infrastructure Operations"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Integrated Freight & Logistics"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Marine Shipping"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Metal Fabrication"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Pollution & Treatment Controls"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Railroads"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Rental & Leasing Services"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Security & Protection Services"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Specialty Business Services"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Specialty Industrial Machinery"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Staffing & Employment Services"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Tools & Accessories"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Trucking"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Waste Management"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Agricultural Inputs"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Aluminum"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Building Materials"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Chemicals"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Coking Coal"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Copper"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Gold"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Lumber & Wood Production"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Other Industrial Metals & Mining"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Other Precious Metals & Mining"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Paper & Paper Products"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Silver"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Specialty Chemicals"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Steel"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Oil & Gas Drilling"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Oil & Gas E&P"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Oil & Gas Equipment & Services"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Oil & Gas Integrated"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Oil & Gas Midstream"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Oil & Gas Refining & Marketing"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Thermal Coal"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Uranium"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Utilities - Diversified"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Utilities - Independent Power Producers"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Utilities - Regulated Electric"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Utilities - Regulated Gas"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Utilities - Regulated Water"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Utilities - Renewable"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Real Estate - Development"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Real Estate - Diversified"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Real Estate Services"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "REIT - Diversified"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "REIT - Healthcare Facilities"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "REIT - Hotel & Motel"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "REIT - Industrial"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "REIT - Mortgage"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "REIT - Office"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "REIT - Residential"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "REIT - Retail"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "REIT - Specialty"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Asset Management"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Banks - Diversified"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Banks - Regional"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Capital Markets"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Credit Services"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Financial Conglomerates"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Financial Data & Stock Exchanges"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Insurance - Diversified"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Insurance - Life"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Insurance - Property & Casualty"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Insurance - Reinsurance"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Insurance - Specialty"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Insurance Brokers"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Mortgage Finance"),
        QT_TRANSLATE_NOOP("EquityResearchFormat", "Shell Companies"),
    };
    for (const char* label : labels) {
        if (value == QLatin1String(label))
            return QCoreApplication::translate("EquityResearchFormat", label);
    }
    return value;
}

/// Analyst consensus from Yahoo's recommendation key — the one mapping the header bar's REC
/// and the Overview / Analysis badges share.
struct Recommendation {
    QString text;  ///< translated label; empty when the key is missing / unknown ("none")
    int tone = 0;  ///< +1 buy side, 0 hold, -1 sell side
};

inline Recommendation recommendation(const QString& key) {
    // Labels live in the EquityResearchScreen translation context (where they always were).
    static const struct {
        const char* key;
        const char* label;
        int tone;
    } kMap[] = {
        {"strong_buy", QT_TRANSLATE_NOOP("EquityResearchScreen", "STRONG BUY"), 1},
        {"buy", QT_TRANSLATE_NOOP("EquityResearchScreen", "BUY"), 1},
        {"outperform", QT_TRANSLATE_NOOP("EquityResearchScreen", "OUTPERFORM"), 1},
        {"hold", QT_TRANSLATE_NOOP("EquityResearchScreen", "HOLD"), 0},
        {"neutral", QT_TRANSLATE_NOOP("EquityResearchScreen", "NEUTRAL"), 0},
        {"underperform", QT_TRANSLATE_NOOP("EquityResearchScreen", "UNDERPERFORM"), -1},
        {"sell", QT_TRANSLATE_NOOP("EquityResearchScreen", "SELL"), -1},
        {"strong_sell", QT_TRANSLATE_NOOP("EquityResearchScreen", "STRONG SELL"), -1},
    };
    const QString k = key.trimmed().toLower();
    for (const auto& m : kMap) {
        if (k == QLatin1String(m.key))
            return {QCoreApplication::translate("EquityResearchScreen", m.label), m.tone};
    }
    return {};
}

} // namespace fincept::screens::equity_fmt
