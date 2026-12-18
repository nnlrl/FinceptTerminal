// ReportBuilderTemplates.cpp — the built-in template catalogue and builder
// (see ReportBuilderTemplates.h).
//
// Kept in a separate translation unit because the template catalog is
// ~700 lines of literal data and would dominate the service file.

#include "services/report_builder/ReportBuilderTemplates.h"

#include "core/report/ReportBinding.h"
#include "core/report/ReportBlocks.h"
#include "core/report/ReportDocument.h"

#include <QCoreApplication>
#include <QDateTime>

namespace fincept::services::report_templates {

namespace rep = report;

namespace {

// Same translation context and source text the template dialog used, so existing
// translations keep applying after the catalogue moved here.
QString rbt_tr(const char* text) {
    return QCoreApplication::translate("fincept::screens::ReportBuilderScreen", text);
}

// A prose slot: empty text with guidance shown on the canvas only (exports leave it out).
rep::ReportComponent rbt_slot(const QString& guidance) {
    rep::ReportComponent c;
    c.type = QStringLiteral("text");
    c.config.insert(QStringLiteral("placeholder"), guidance);
    return c;
}

void rbt_add(rep::ReportDocument& doc, rep::ReportComponent c) {
    c.id = doc.allocate_id();
    doc.components.append(c);
}

// ── Live-data templates: bound blocks + guidance, no invented numbers ─────────

void rbt_equity_note(rep::ReportDocument& doc, const QString& symbol_in) {
    namespace b = rep::blocks;
    const QString sym = symbol_in.trimmed().toUpper();
    doc.metadata.title = sym.isEmpty() ? rbt_tr("Equity Research Note")
                                       : sym + rbt_tr(" — Equity Research Note");
    rbt_add(doc, b::heading(rbt_tr("Snapshot"), 1));
    rbt_add(doc, b::bound(rep::quote_binding(sym)));
    rbt_add(doc, b::bound(rep::info_binding(sym), rbt_tr("Key statistics")));
    rbt_add(doc, b::heading(rbt_tr("Price performance"), 1));
    rbt_add(doc, b::bound(rep::history_binding({sym}, QStringLiteral("1y"), QStringLiteral("1d")),
                          sym.isEmpty() ? rbt_tr("Price, 1 year") : sym + rbt_tr(" — 1 year")));
    rbt_add(doc, rbt_slot(rbt_tr("What moved the stock this year: results, guidance, sector moves.")));
    rbt_add(doc, b::heading(rbt_tr("Financials"), 1));
    rbt_add(doc, b::bound(rep::financials_binding(sym, QStringLiteral("income"), QStringLiteral("annual"), 4),
                          rbt_tr("Income statement (annual)")));
    rbt_add(doc, b::bound(rep::financials_binding(sym, QStringLiteral("cashflow"), QStringLiteral("annual"), 4),
                          rbt_tr("Cash flow (annual)")));
    rbt_add(doc, b::heading(rbt_tr("Peer comparison"), 1));
    rbt_add(doc, b::bound(rep::peers_binding(sym, 5), rbt_tr("Peers")));
    rbt_add(doc, b::heading(rbt_tr("Recent news"), 1));
    rbt_add(doc, b::bound(rep::news_binding(sym, 8), rbt_tr("Headlines")));
    rbt_add(doc, b::heading(rbt_tr("Investment thesis"), 1));
    rbt_add(doc, rbt_slot(rbt_tr("Your thesis: what the market is missing, and what would prove you right.")));
    rbt_add(doc, b::heading(rbt_tr("Valuation"), 1));
    rbt_add(doc, rbt_slot(rbt_tr("Method, key assumptions and the resulting value range.")));
    rbt_add(doc, b::heading(rbt_tr("Risks"), 1));
    rbt_add(doc, rbt_slot(rbt_tr("What would make the thesis wrong — and how you would notice.")));
    rbt_add(doc, b::caption(QCoreApplication::translate("fincept::screens::ReportBuilderScreen", "For research purposes only; not investment advice. Market data from Yahoo "
                                          "Finance via Fincept; each block shows when its data was taken.")));
}

void rbt_portfolio_review(rep::ReportDocument& doc, const QString& portfolio_id) {
    namespace b = rep::blocks;
    doc.metadata.title = rbt_tr("Portfolio Review");
    rbt_add(doc, b::heading(rbt_tr("Summary"), 1));
    rbt_add(doc, b::bound(rep::portfolio_binding(portfolio_id, QStringLiteral("summary")), rbt_tr("Performance")));
    rbt_add(doc, rbt_slot(rbt_tr("How the period went in two sentences: return, what drove it.")));
    rbt_add(doc, b::heading(rbt_tr("Allocation"), 1));
    rbt_add(doc, b::bound(rep::portfolio_binding(portfolio_id, QStringLiteral("allocation")), rbt_tr("Allocation by holding")));
    rbt_add(doc, b::heading(rbt_tr("Holdings"), 1));
    rbt_add(doc, b::bound(rep::portfolio_binding(portfolio_id, QStringLiteral("holdings")), rbt_tr("Holdings")));
    rbt_add(doc, b::heading(rbt_tr("Commentary"), 1));
    rbt_add(doc, rbt_slot(rbt_tr("Contributors and detractors, risk, changes made in the period.")));
    rbt_add(doc, b::heading(rbt_tr("Next steps"), 1));
    rbt_add(doc, rbt_slot(rbt_tr("Planned trades, rebalancing and what you are watching.")));
    rbt_add(doc, b::caption(QCoreApplication::translate("fincept::screens::ReportBuilderScreen", "Values in the portfolio's base currency; holdings priced from the latest "
                                          "quotes. Each block shows when its data was taken.")));
}

void rbt_weekly_wrap(rep::ReportDocument& doc) {
    namespace b = rep::blocks;
    doc.metadata.title = rbt_tr("Weekly Market Wrap — week of %1")
                             .arg(QDate::currentDate().addDays(1 - QDate::currentDate().dayOfWeek()).toString(
                                 QStringLiteral("d MMM yyyy")));
    auto universe = [](const QString& u, const QString& sort, int limit) {
        rep::Binding bd = rep::quotes_binding({}, sort, limit);
        bd.params.insert(QStringLiteral("universe"), u);
        return bd;
    };
    rbt_add(doc, b::heading(rbt_tr("Major indices"), 1));
    rbt_add(doc, b::bound(universe(QStringLiteral("indices"), {}, 0), rbt_tr("Indices")));
    rbt_add(doc, b::bound(rep::history_binding({QStringLiteral("^GSPC"), QStringLiteral("^IXIC"), QStringLiteral("^STOXX50E")},
                                               QStringLiteral("1mo"), QStringLiteral("1d"), QStringLiteral("rebased")),
                          rbt_tr("S&P 500, Nasdaq, Euro Stoxx 50 — 1 month, rebased to 100")));
    rbt_add(doc, b::heading(rbt_tr("Rates, currencies and commodities"), 1));
    rbt_add(doc, b::bound(universe(QStringLiteral("macro"), {}, 0), rbt_tr("Cross-asset")));
    rbt_add(doc, b::heading(rbt_tr("Movers"), 1));
    rbt_add(doc, b::bound(universe(QStringLiteral("movers"), QStringLiteral("abs_change_desc"), 10),
                          rbt_tr("Largest moves today")));
    rbt_add(doc, b::heading(rbt_tr("Your watchlist"), 1));
    rbt_add(doc, b::bound(rep::watchlist_binding(QString(), QStringLiteral("change_desc")), rbt_tr("Watchlist")));
    rbt_add(doc, b::heading(rbt_tr("Headlines"), 1));
    rbt_add(doc, b::bound(rep::headlines_binding(10), rbt_tr("Headlines")));
    rbt_add(doc, b::heading(rbt_tr("Economic calendar"), 1));
    // Anchored on the day of each refresh (date ""), not on {{date}}: the free feed lists the
    // current week only, so a wrap regenerated every week keeps showing that week's releases
    // instead of failing on the date it was first created with.
    rbt_add(doc, b::bound(rep::econ_calendar_binding(QString(), QStringLiteral("week"), QStringLiteral("high")),
                          rbt_tr("This week's high-impact releases")));
    rbt_add(doc, b::heading(rbt_tr("What to watch next week"), 1));
    rbt_add(doc, rbt_slot(rbt_tr("Data releases, central-bank meetings, earnings you are watching.")));
    rbt_add(doc, b::caption(QCoreApplication::translate("fincept::screens::ReportBuilderScreen", "Market data from Yahoo Finance via Fincept; headlines from the News tab's "
                                          "feeds; economic calendar from Forex Factory's free weekly export (forecast "
                                          "and previous values, no actuals). Each block shows when its data was taken.")));
}

// The quarter whose results come next: the last completed calendar quarter ("Q3 2026").
QString rbt_last_quarter() {
    const QDate d = QDate::currentDate();
    int q = (d.month() - 1) / 3; // 0..3 = the current quarter
    int y = d.year();
    if (q == 0) {
        q = 4;
        --y;
    }
    return QStringLiteral("Q%1 %2").arg(q).arg(y);
}

rep::ReportComponent rbt_cover(const QString& subtitle, const QString& disclaimer) {
    rep::ReportComponent c;
    c.type = QStringLiteral("cover");
    c.config.insert(QStringLiteral("subtitle"), subtitle);
    if (!disclaimer.isEmpty())
        c.config.insert(QStringLiteral("disclaimer"), disclaimer);
    return c;
}

rep::ReportComponent rbt_chart(const rep::Binding& bind, const QString& title, const QMap<QString, QString>& extra = {}) {
    rep::ReportComponent c = rep::blocks::bound(bind, title);
    for (auto it = extra.cbegin(); it != extra.cend(); ++it)
        c.config.insert(it.key(), it.value());
    return c;
}

rep::Binding rbt_fin_chart(const QString& sym, const QString& period, int n, const QStringList& items) {
    rep::Binding b = rep::financials_binding(sym, QStringLiteral("income"), period, n);
    b.view = QString::fromLatin1(rep::view::kChart);
    b.params.insert(QStringLiteral("items"), rep::to_json_array(items));
    return b;
}

// Earnings preview / review. Every data block follows the {{symbol}} variable, so one
// report re-targets by changing the variable; {{period}} names the quarter in the text.
void rbt_earnings(rep::ReportDocument& doc, const QString& symbol_in, bool review) {
    namespace b = rep::blocks;
    const QString sym = symbol_in.trimmed().toUpper();
    const QString v = QStringLiteral("{{symbol}}");
    doc.metadata.variables.insert(QStringLiteral("symbol"), sym);
    doc.metadata.variables.insert(QStringLiteral("period"), rbt_last_quarter());
    doc.metadata.title = review ? rbt_tr("{{symbol}} — Earnings review") : rbt_tr("{{symbol}} — Earnings preview");
    doc.metadata.number_headings = true;
    rbt_add(doc, rbt_cover(review ? rbt_tr("{{period}} results: what happened")
                                  : rbt_tr("{{period}} results: what to expect"),
                           QCoreApplication::translate("fincept::screens::ReportBuilderScreen", "For research purposes only; not investment advice. Market data from Yahoo "
                                          "Finance via Fincept, each block dated.")));
    rbt_add(doc, b::heading(rbt_tr("Snapshot"), 1));
    rbt_add(doc, b::bound(rep::quote_binding(v)));
    rbt_add(doc, b::bound(rep::info_binding(v), rbt_tr("Key statistics (incl. next earnings date)")));
    if (review) {
        rbt_add(doc, b::heading(rbt_tr("Results vs expectations"), 1));
        rbt_add(doc, rbt_slot(QCoreApplication::translate("fincept::screens::ReportBuilderScreen", "Revenue, margin and EPS against what the market expected; the one number "
                                             "that mattered.")));
        rbt_add(doc, b::heading(rbt_tr("Guidance and management commentary"), 1));
        rbt_add(doc, rbt_slot(rbt_tr("What changed in the outlook, and how credible it is.")));
        rbt_add(doc, b::heading(rbt_tr("Price reaction"), 1));
        rbt_add(doc, rbt_chart(rep::history_binding({v}, QStringLiteral("1mo"), QStringLiteral("1d"), QStringLiteral("price"),
                                                    QStringLiteral("candle")),
                               rbt_tr("{{symbol}} — 1 month around the print"),
                               {{QStringLiteral("annot_last"), QStringLiteral("1")}}));
    } else {
        rbt_add(doc, b::heading(rbt_tr("Price into the print"), 1));
        rbt_add(doc, rbt_chart(rep::history_binding({v}, QStringLiteral("3mo"), QStringLiteral("1d"), QStringLiteral("price"),
                                                    QStringLiteral("candle")),
                               rbt_tr("{{symbol}} — 3 months, daily"),
                               {{QStringLiteral("annot_last"), QStringLiteral("1")},
                                {QStringLiteral("annot_minmax"), QStringLiteral("1")}}));
    }
    rbt_add(doc, b::heading(rbt_tr("Last eight quarters"), 1));
    rbt_add(doc, b::bound(rep::financials_binding(v, QStringLiteral("income"), QStringLiteral("quarterly"), 8),
                          rbt_tr("Income statement (quarterly)")));
    rbt_add(doc, rbt_chart(rbt_fin_chart(v, QStringLiteral("quarterly"), 8,
                                         {QStringLiteral("Total Revenue"), QStringLiteral("Net Income")}),
                           rbt_tr("Revenue and net income by quarter")));
    rbt_add(doc, rbt_chart(rbt_fin_chart(v, QStringLiteral("quarterly"), 8, {QStringLiteral("Diluted EPS")}),
                           rbt_tr("Diluted EPS by quarter")));
    rbt_add(doc, b::heading(review ? rbt_tr("What changes in the thesis") : rbt_tr("What to watch"), 1));
    rbt_add(doc, rbt_slot(review ? rbt_tr("What the quarter proved or disproved, and what you do now.")
                                 : QCoreApplication::translate("fincept::screens::ReportBuilderScreen", "The three numbers or remarks that will move the stock, and where you "
                                                  "stand against consensus.")));
    rbt_add(doc, b::heading(rbt_tr("Peers"), 1));
    rbt_add(doc, b::bound(rep::peers_binding(v, 5), rbt_tr("Peer comparison")));
    rbt_add(doc, b::heading(rbt_tr("Recent news"), 1));
    rbt_add(doc, b::bound(rep::news_binding(v, 8), rbt_tr("Headlines")));
    rbt_add(doc, b::caption(QCoreApplication::translate("fincept::screens::ReportBuilderScreen", "Consensus estimates are not included: no free source provides them. Each data "
                                          "block shows when its data was taken.")));
}

// M&A teaser: target snapshot, financial summary and trading comparables from live data;
// the valuation comes from M&A Analytics through its "Add to report" button (a snapshot the
// user adds — this template never reaches into that tab).
void rbt_ma_teaser(rep::ReportDocument& doc, const QString& symbol_in) {
    namespace b = rep::blocks;
    const QString sym = symbol_in.trimmed().toUpper();
    const QString v = QStringLiteral("{{symbol}}");
    doc.metadata.variables.insert(QStringLiteral("symbol"), sym);
    doc.metadata.title = rbt_tr("{{symbol}} — Transaction teaser");
    doc.metadata.watermark = rbt_tr("CONFIDENTIAL");
    doc.metadata.confidentiality = rbt_tr("Strictly private and confidential — not for distribution");
    doc.metadata.number_headings = true;
    rbt_add(doc, rbt_cover(rbt_tr("Strictly private and confidential"),
                           QCoreApplication::translate("fincept::screens::ReportBuilderScreen", "This document is for discussion only and is not an offer. Market data from "
                                          "Yahoo Finance via Fincept, each block dated.")));
    rbt_add(doc, b::heading(rbt_tr("Opportunity"), 1));
    rbt_add(doc, rbt_slot(rbt_tr("The transaction in three sentences: what, why now, for whom.")));
    rbt_add(doc, b::heading(rbt_tr("Target snapshot"), 1));
    rbt_add(doc, b::bound(rep::quote_binding(v)));
    rbt_add(doc, b::bound(rep::info_binding(v), rbt_tr("Key statistics")));
    rbt_add(doc, b::heading(rbt_tr("Financial summary"), 1));
    rbt_add(doc, b::bound(rep::financials_binding(v, QStringLiteral("income"), QStringLiteral("annual"), 4),
                          rbt_tr("Income statement (annual)")));
    rbt_add(doc, rbt_chart(rbt_fin_chart(v, QStringLiteral("annual"), 4, {QStringLiteral("Total Revenue"), QStringLiteral("EBITDA")}),
                           rbt_tr("Revenue and EBITDA")));
    rbt_add(doc, b::bound(rep::financials_binding(v, QStringLiteral("cashflow"), QStringLiteral("annual"), 4),
                          rbt_tr("Cash flow (annual)")));
    rbt_add(doc, b::heading(rbt_tr("Trading comparables"), 1));
    rbt_add(doc, b::bound(rep::peers_binding(v, 6), rbt_tr("Comparable companies")));
    rbt_add(doc, b::heading(rbt_tr("Valuation"), 1));
    {
        rep::ReportComponent c;
        c.type = QStringLiteral("callout");
        c.config.insert(QStringLiteral("style"), QStringLiteral("info"));
        c.config.insert(QStringLiteral("heading"), rbt_tr("From M&A Analytics"));
        c.content = QCoreApplication::translate("fincept::screens::ReportBuilderScreen", "Open M&A Analytics on this target and use its Add to Report button on the football "
                                   "field and the valuation summary — they arrive here as dated snapshots. Delete this "
                                   "note afterwards.");
        rbt_add(doc, c);
    }
    rbt_add(doc, b::heading(rbt_tr("Investment highlights"), 1));
    rbt_add(doc, rbt_slot(rbt_tr("Four or five reasons a buyer should care, each backed by a number above.")));
    rbt_add(doc, b::heading(rbt_tr("Process and next steps"), 1));
    rbt_add(doc, rbt_slot(rbt_tr("Timetable, information available, contacts.")));
}

} // namespace

QVector<BuiltinTemplate> catalogue() {
    const QString live = rbt_tr("Live Data");
    const QString general = rbt_tr("General Purpose");
    const QString retail = rbt_tr("Retail Investor");
    const QString trader = rbt_tr("Trader");
    const QString inst = rbt_tr("Institutional / Analyst");
    const QString macro = rbt_tr("Economist / Macro");
    const QString crypto = rbt_tr("Crypto / Digital Assets");
    const QString fixed = rbt_tr("Fixed Income");
    const QString quant = rbt_tr("Quant / Risk");
    const QString corp = rbt_tr("Corporate / Business");
    return {
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Equity Research Note"), live,
         QCoreApplication::translate("fincept::screens::ReportBuilderScreen", "Quote, key statistics, 1-year chart, income and cash-flow statements, peers and news for one "
                "symbol — filled from live data, with slots for your thesis."),
         "symbol", true},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Portfolio Review (Live)"), live,
         QCoreApplication::translate("fincept::screens::ReportBuilderScreen", "Performance KPIs, allocation donut and holdings table of one of your portfolios — filled from the "
                "Portfolio tab's data."),
         "portfolio", true},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Weekly Market Wrap"), live,
         QCoreApplication::translate("fincept::screens::ReportBuilderScreen", "Indices, rates / FX / commodities, the day's movers, your watchlist, a 1-month index chart, "
                "headlines and this week's economic calendar — filled from live data."),
         "", true},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Earnings Preview"), live,
         QCoreApplication::translate("fincept::screens::ReportBuilderScreen", "Cover, snapshot, 3-month candles, eight quarters of revenue / net income / EPS (table and bars), "
                "peers and news for one symbol, with slots for what to watch."),
         "symbol", true},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Earnings Review"), live,
         QCoreApplication::translate("fincept::screens::ReportBuilderScreen", "Cover, snapshot, results and guidance slots, the price reaction, eight quarters of financials, "
                "peers and news for one symbol."),
         "symbol", true},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "M&A Teaser"), live,
         QCoreApplication::translate("fincept::screens::ReportBuilderScreen", "Confidential teaser for a target: snapshot, financial summary, trading comparables; the valuation "
                "comes from M&A Analytics with its Add to Report button."),
         "symbol", true},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Blank Report"), general, rbt_tr("Empty document with title and date — start from scratch."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Meeting Notes"), general, rbt_tr("Agenda, attendees, discussion points, action items, next steps."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Investment Memo"), general, rbt_tr("Executive summary, thesis, opportunity, risks, recommendation."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Stock Research"), retail, rbt_tr("Company overview, financials, valuation, thesis, and risks."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Portfolio Review"), retail, rbt_tr("Holdings, performance, allocation pie, risk metrics, notes."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Watchlist Report"), retail, rbt_tr("Tracked tickers with price, change, target, and notes columns."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Dividend Income Report"), retail, rbt_tr("Dividend stocks table, yield chart, income projection, calendar."), "",
         false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Daily Market Brief"), trader, rbt_tr("Indices snapshot, top movers, news highlights, watchlist."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Trade Journal"), trader, rbt_tr("Trade log table, P&L chart, win rate stats, lessons learned."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Technical Analysis"), trader, rbt_tr("Price chart placeholder, indicators table, S/R levels, setup."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Pre-Market Checklist"), trader, rbt_tr("Macro events, key levels, planned trades, risk per trade."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Equity Research Report"), inst, rbt_tr("Full buy-side template: overview, financials, DCF, comparables."), "",
         false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Earnings Review"), inst, rbt_tr("Revenue/EPS vs estimates, guidance, segment breakdown, outlook."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "M&A Deal Summary"), inst, rbt_tr("Deal overview, rationale, comparables, synergies, valuation."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Sector Deep Dive"), inst, rbt_tr("Sector overview, sub-industries, key players, trends, risks."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Macro Economic Summary"), macro, rbt_tr("GDP, inflation, unemployment, central bank policy, outlook."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Country Risk Report"), macro, rbt_tr("Political, economic, financial, market risk tables and charts."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Central Bank Monitor"), macro, rbt_tr("Rate decisions, forward guidance, balance sheet, implications."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Crypto Research Report"), crypto, rbt_tr("Project overview, tokenomics, on-chain metrics, price chart."), "",
         false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "DeFi Protocol Analysis"), crypto, rbt_tr("Protocol overview, TVL, revenue, risks, token valuation."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Crypto Portfolio Review"), crypto, rbt_tr("Holdings, allocation, cost basis table, P&L, risk exposure."), "",
         false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Bond Research Report"), fixed, rbt_tr("Issuer overview, credit profile, yield analysis, recommendation."), "",
         false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Yield Curve Analysis"), fixed, rbt_tr("Curve chart, spread table, duration/convexity, macro drivers."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Quant Strategy Report"), quant, rbt_tr("Strategy description, backtest results, stats, drawdown chart."), "",
         false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Risk Management Report"), quant, rbt_tr("VaR, CVaR, stress tests, correlation matrix, recommendations."), "",
         false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Business Performance"), corp, rbt_tr("KPI dashboard, revenue chart, cost breakdown, targets vs actual."), "",
         false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Project Status Report"), corp, rbt_tr("Objectives, milestones table, status, risks, next actions."), "", false},
        {QT_TRANSLATE_NOOP("fincept::screens::ReportBuilderScreen", "Financial Statement"), corp, rbt_tr("Income statement, balance sheet, cash flow tables."), "", false},
    };
}

bool is_builtin(const QString& name) {
    for (const BuiltinTemplate& t : catalogue())
        if (t.name == name)
            return true;
    return false;
}

rep::ReportDocument build(const QString& name, const rep::ReportTheme& theme, const QVariantMap& params) {
    rep::ReportDocument doc;
    doc.metadata.footer_center = rbt_tr("Page {page}");
    doc.metadata.date = QDateTime::currentDateTime().toString("yyyy-MM-dd");
    // The theme is a look the user picked, not template content: a fresh ReportDocument
    // carries Light Professional, so applying any template used to silently reset a
    // Dark Corporate / Midnight Blue report back to white.
    doc.theme = theme;

    auto add = [&](const QString& type, const QString& content = {}, const QMap<QString, QString>& cfg = {}) {
        rep::ReportComponent c;
        c.id = doc.allocate_id();
        c.type = type;
        c.content = content;
        c.config = cfg;
        doc.components.append(c);
    };

    // ── Live data ─────────────────────────────────────────────────────────────

    if (name == "Equity Research Note") {
        rbt_equity_note(doc, params.value(QStringLiteral("symbol")).toString());
    } else if (name == "Portfolio Review (Live)") {
        rbt_portfolio_review(doc, params.value(QStringLiteral("portfolio_id")).toString());
    } else if (name == "Weekly Market Wrap") {
        rbt_weekly_wrap(doc);
    } else if (name == "Earnings Preview") {
        rbt_earnings(doc, params.value(QStringLiteral("symbol")).toString(), /*review=*/false);
    } else if (name == "Earnings Review") {
        rbt_earnings(doc, params.value(QStringLiteral("symbol")).toString(), /*review=*/true);
    } else if (name == "M&A Teaser") {
        rbt_ma_teaser(doc, params.value(QStringLiteral("symbol")).toString());

    // ── General Purpose ───────────────────────────────────────────────────────

    } else if (name == "Blank Report") {
        doc.metadata.title = rbt_tr("Untitled Report");
        add("heading", rbt_tr("Title"));
        add("text", rbt_tr("Start writing here..."));

    } else if (name == "Meeting Notes") {
        doc.metadata.title = rbt_tr("Meeting Notes");
        add("toc");
        add("heading", rbt_tr("Meeting Details"));
        add("table", {}, {{"rows", "4"}, {"cols", "2"}});
        add("heading", rbt_tr("Attendees"));
        add("list", rbt_tr("Name — Role\nName — Role\nName — Role"));
        add("heading", rbt_tr("Agenda"));
        add("list", rbt_tr("Item 1\nItem 2\nItem 3"));
        add("divider");
        add("heading", rbt_tr("Discussion Points"));
        add("text", rbt_tr("Summarise key discussion points here."));
        add("heading", rbt_tr("Decisions Made"));
        add("list", rbt_tr("Decision 1\nDecision 2"));
        add("heading", rbt_tr("Action Items"));
        add("table", {}, {{"rows", "5"}, {"cols", "3"}});
        add("heading", rbt_tr("Next Meeting"));
        add("text", rbt_tr("Date / time / agenda for next meeting."));

    } else if (name == "Investment Memo") {
        doc.metadata.title = rbt_tr("Investment Memo");
        add("toc");
        add("heading", rbt_tr("Executive Summary"));
        add("text", rbt_tr("One-paragraph summary of the investment opportunity and recommendation."));
        add("heading", rbt_tr("Opportunity"));
        add("text", rbt_tr("Describe the investment opportunity, market context, and why now."));
        add("heading", rbt_tr("Investment Thesis"));
        add("list", rbt_tr("Thesis point 1\nThesis point 2\nThesis point 3"));
        add("heading", rbt_tr("Financial Snapshot"));
        add("table", {}, {{"rows", "5"}, {"cols", "3"}});
        add("heading", rbt_tr("Valuation"));
        add("chart", {},
            {{"chart_type", "bar"},
             {"title", rbt_tr("Valuation Scenarios")},
             {"data", "80,100,130"},
             {"labels", rbt_tr("Bear,Base,Bull")}});
        add("heading", rbt_tr("Key Risks"));
        add("list", rbt_tr("Risk 1\nRisk 2\nRisk 3"));
        add("heading", rbt_tr("Recommendation"));
        add("text", rbt_tr("State your recommendation and conviction level."));
        add("divider");
        add("quote", rbt_tr("This memo is for internal use only. Not investment advice."));

    } else if (name == "Stock Research") {
        doc.metadata.title = rbt_tr("Stock Research");
        add("toc");
        add("heading", rbt_tr("Company Overview"));
        add("text", rbt_tr("Describe the company, its business model, products/services, and competitive position."));
        add("market_data", {}, {{"symbol", "AAPL"}});
        add("heading", rbt_tr("Financial Highlights"));
        add("table", {}, {{"rows", "6"}, {"cols", "4"}});
        add("heading", rbt_tr("Earnings History"));
        add("chart", {},
            {{"chart_type", "bar"},
             {"title", rbt_tr("Revenue vs Net Income")},
             {"data", "120,130,145,160"},
             {"labels", "FY21,FY22,FY23,FY24"}});
        add("heading", rbt_tr("Valuation Metrics"));
        add("table", {}, {{"rows", "5"}, {"cols", "3"}});
        add("heading", rbt_tr("Investment Thesis"));
        add("text", rbt_tr("Why you are considering this stock."));
        add("heading", rbt_tr("Risks"));
        add("list", rbt_tr("Regulatory\nCompetition\nMacro headwinds\nExecution risk"));
        add("heading", rbt_tr("Price Target"));
        add("text", rbt_tr("Your price target and timeline."));
        add("divider");
        add("quote", rbt_tr("For personal research purposes only. Not financial advice."));

    } else if (name == "Portfolio Review") {
        doc.metadata.title = rbt_tr("Portfolio Review");
        add("toc");
        add("heading", rbt_tr("Holdings Summary"));
        add("table", {}, {{"rows", "8"}, {"cols", "6"}});
        add("heading", rbt_tr("Portfolio Performance"));
        add("chart", {},
            {{"chart_type", "line"},
             {"title", rbt_tr("Portfolio Value")},
             {"data", "10000,10500,9800,11200,12000,11500,13000"}});
        add("heading", rbt_tr("Asset Allocation"));
        add("chart", {},
            {{"chart_type", "pie"},
             {"title", rbt_tr("Allocation")},
             {"data", "40,30,20,10"},
             {"labels", rbt_tr("Equities,Fixed Income,Crypto,Cash")}});
        add("heading", rbt_tr("Top Performers"));
        add("table", {}, {{"rows", "4"}, {"cols", "3"}});
        add("heading", rbt_tr("Underperformers"));
        add("table", {}, {{"rows", "4"}, {"cols", "3"}});
        add("heading", rbt_tr("Risk Metrics"));
        add("table", {}, {{"rows", "5"}, {"cols", "2"}});
        add("heading", rbt_tr("Notes & Next Steps"));
        add("text", rbt_tr("Commentary on portfolio health and planned changes."));

    } else if (name == "Watchlist Report") {
        doc.metadata.title = rbt_tr("Watchlist Report");
        add("heading", rbt_tr("Watchlist Snapshot"));
        add("market_data", {}, {{"symbol", "AAPL"}});
        add("market_data", {}, {{"symbol", "MSFT"}});
        add("market_data", {}, {{"symbol", "GOOGL"}});
        add("market_data", {}, {{"symbol", "AMZN"}});
        add("market_data", {}, {{"symbol", "TSLA"}});
        add("divider");
        add("heading", rbt_tr("Watchlist Detail"));
        add("table", {}, {{"rows", "8"}, {"cols", "6"}});
        add("heading", rbt_tr("Observations"));
        add("text", rbt_tr("Key observations and setup notes for tracked names."));

    } else if (name == "Dividend Income Report") {
        doc.metadata.title = rbt_tr("Dividend Income Report");
        add("toc");
        add("heading", rbt_tr("Dividend Holdings"));
        add("table", {}, {{"rows", "8"}, {"cols", "6"}});
        add("heading", rbt_tr("Annual Income Projection"));
        add("chart", {},
            {{"chart_type", "bar"},
             {"title", rbt_tr("Monthly Dividend Income")},
             {"data", "200,180,220,210,195,230,215,240,200,220,210,250"},
             {"labels", rbt_tr("Jan,Feb,Mar,Apr,May,Jun,Jul,Aug,Sep,Oct,Nov,Dec")}});
        add("heading", rbt_tr("Yield by Holding"));
        add("chart", {},
            {{"chart_type", "pie"},
             {"title", rbt_tr("Income Contribution")},
             {"data", "30,25,20,15,10"},
             {"labels", "VZ,T,PFE,KO,MO"}});
        add("heading", rbt_tr("Dividend Calendar"));
        add("table", {}, {{"rows", "8"}, {"cols", "4"}});
        add("heading", rbt_tr("Growth Targets"));
        add("text", rbt_tr("Target yield, DRIP strategy, and reinvestment notes."));

    } else if (name == "Daily Market Brief") {
        doc.metadata.title = rbt_tr("Daily Market Brief");
        add("heading", rbt_tr("Market Overview"));
        add("market_data", {}, {{"symbol", "^GSPC"}});
        add("market_data", {}, {{"symbol", "^DJI"}});
        add("market_data", {}, {{"symbol", "^IXIC"}});
        add("market_data", {}, {{"symbol", "^VIX"}});
        add("market_data", {}, {{"symbol", "DX-Y.NYB"}});
        add("divider");
        add("heading", rbt_tr("Sector Performance"));
        add("chart", {},
            {{"chart_type", "bar"},
             {"title", rbt_tr("Sector Returns Today")},
             {"data", "0.5,-0.3,1.2,-0.8,0.4,0.9,-0.2,1.1,0.3,-0.5,0.7"},
             {"labels", "XLK,XLF,XLV,XLE,XLI,XLY,XLP,XLC,XLB,XLU,XLRE"}});
        add("heading", rbt_tr("Top Movers"));
        add("table", {}, {{"rows", "7"}, {"cols", "4"}});
        add("heading", rbt_tr("Key Events & News"));
        add("text", rbt_tr("Enter today's key market events, earnings, and macro news."));
        add("heading", rbt_tr("Watchlist Levels"));
        add("table", {}, {{"rows", "6"}, {"cols", "5"}});
        add("heading", rbt_tr("Commentary"));
        add("text", rbt_tr("Market tone, breadth observations, and outlook."));

    } else if (name == "Trade Journal") {
        doc.metadata.title = rbt_tr("Trade Journal");
        add("toc");
        add("heading", rbt_tr("Trade Log"));
        add("table", {}, {{"rows", "10"}, {"cols", "8"}});
        add("heading", rbt_tr("P&L Summary"));
        add("chart", {},
            {{"chart_type", "line"}, {"title", rbt_tr("Cumulative P&L")}, {"data", "0,150,-80,320,210,480,390,620"}});
        add("heading", rbt_tr("Statistics"));
        add("table", {}, {{"rows", "7"}, {"cols", "2"}});
        add("heading", rbt_tr("Win/Loss Breakdown"));
        add("chart", {},
            {{"chart_type", "pie"}, {"title", rbt_tr("Win vs Loss")}, {"data", "62,38"}, {"labels", rbt_tr("Wins,Losses")}});
        add("heading", rbt_tr("Best Trades"));
        add("table", {}, {{"rows", "4"}, {"cols", "5"}});
        add("heading", rbt_tr("Worst Trades"));
        add("table", {}, {{"rows", "4"}, {"cols", "5"}});
        add("heading", rbt_tr("Lessons Learned"));
        add("text", rbt_tr("What worked, what didn't, and adjustments for next session."));
        add("heading", rbt_tr("Rules Checklist"));
        add("list", QCoreApplication::translate("fincept::screens::ReportBuilderScreen", "Followed entry rules\nRespected stop loss\nDid not revenge trade\nPositioned sized "
                    "correctly\nLogged all trades"));

    } else if (name == "Technical Analysis") {
        doc.metadata.title = rbt_tr("Technical Analysis");
        add("heading", rbt_tr("Instrument"));
        add("market_data", {}, {{"symbol", "AAPL"}});
        add("heading", rbt_tr("Price Chart"));
        add("image", {}, {{"width", "700"}, {"caption", rbt_tr("Daily chart — add screenshot here")}, {"align", "center"}});
        add("heading", rbt_tr("Key Levels"));
        add("table", {}, {{"rows", "6"}, {"cols", "3"}});
        add("heading", rbt_tr("Indicators"));
        add("table", {}, {{"rows", "6"}, {"cols", "3"}});
        add("heading", rbt_tr("Pattern / Setup"));
        add("text", rbt_tr("Describe the chart pattern or setup and the rationale."));
        add("heading", rbt_tr("Trade Plan"));
        add("table", {}, {{"rows", "4"}, {"cols", "3"}});
        add("heading", rbt_tr("Bias"));
        add("quote", rbt_tr("Bullish / Bearish / Neutral — state your directional bias and timeframe."));

    } else if (name == "Pre-Market Checklist") {
        doc.metadata.title = rbt_tr("Pre-Market Checklist");
        add("heading", rbt_tr("Overnight Summary"));
        add("market_data", {}, {{"symbol", "ES=F"}});
        add("market_data", {}, {{"symbol", "NQ=F"}});
        add("market_data", {}, {{"symbol", "CL=F"}});
        add("market_data", {}, {{"symbol", "GC=F"}});
        add("divider");
        add("heading", rbt_tr("Economic Calendar"));
        add("table", {}, {{"rows", "5"}, {"cols", "4"}});
        add("heading", rbt_tr("Earnings Today"));
        add("table", {}, {{"rows", "5"}, {"cols", "3"}});
        add("heading", rbt_tr("Key Levels to Watch"));
        add("table", {}, {{"rows", "5"}, {"cols", "4"}});
        add("heading", rbt_tr("Planned Trades"));
        add("table", {}, {{"rows", "4"}, {"cols", "5"}});
        add("heading", rbt_tr("Risk Parameters"));
        add("table", {}, {{"rows", "4"}, {"cols", "2"}});
        add("heading", rbt_tr("Mental Checklist"));
        add("list", rbt_tr("Reviewed overnight news\nIdentified key levels\nSet max daily loss\nNo FOMO trades\nLog every trade"));

    } else if (name == "Equity Research Report") {
        doc.metadata.title = rbt_tr("Equity Research Report");
        add("toc");
        add("heading", rbt_tr("Company Overview"));
        add("text", rbt_tr("Business description, history, products/services, and competitive moat."));
        add("market_data", {}, {{"symbol", "AAPL"}});
        add("heading", rbt_tr("Industry & Market"));
        add("text", rbt_tr("Industry dynamics, total addressable market, and competitive landscape."));
        add("heading", rbt_tr("Financial Analysis"));
        add("table", {}, {{"rows", "8"}, {"cols", "5"}});
        add("chart", {},
            {{"chart_type", "bar"},
             {"title", rbt_tr("Revenue & EPS Growth")},
             {"data", "100,115,130,148,169"},
             {"labels", "FY20,FY21,FY22,FY23,FY24"}});
        add("heading", rbt_tr("Valuation"));
        add("table", {}, {{"rows", "5"}, {"cols", "4"}});
        add("chart", {},
            {{"chart_type", "bar"},
             {"title", rbt_tr("Valuation vs Peers")},
             {"data", "22,18,25,19,28"},
             {"labels", "AAPL,MSFT,GOOGL,META,AMZN"}});
        add("heading", rbt_tr("Investment Thesis"));
        add("list", rbt_tr("Catalyst 1\nCatalyst 2\nCatalyst 3"));
        add("heading", rbt_tr("Risks"));
        add("list", rbt_tr("Regulatory risk\nCompetitive pressure\nMacro sensitivity\nExecution risk"));
        add("heading", rbt_tr("Rating & Price Target"));
        add("table", {}, {{"rows", "3"}, {"cols", "3"}});
        add("divider");
        add("quote", rbt_tr("This report is for informational purposes only. Not investment advice."));

    } else if (name == "Earnings Review") {
        doc.metadata.title = rbt_tr("Earnings Review");
        add("market_data", {}, {{"symbol", "AAPL"}});
        add("heading", rbt_tr("Results vs Estimates"));
        add("table", {}, {{"rows", "5"}, {"cols", "4"}});
        add("heading", rbt_tr("Revenue Breakdown"));
        add("chart", {},
            {{"chart_type", "bar"},
             {"title", rbt_tr("Revenue by Segment")},
             {"data", "42,18,10,8,6"},
             {"labels", rbt_tr("iPhone,Services,Mac,iPad,Wearables")}});
        add("heading", rbt_tr("Margin Analysis"));
        add("table", {}, {{"rows", "4"}, {"cols", "3"}});
        add("heading", rbt_tr("Guidance"));
        add("table", {}, {{"rows", "4"}, {"cols", "4"}});
        add("heading", rbt_tr("Management Commentary"));
        add("text", rbt_tr("Key quotes and commentary from the earnings call."));
        add("heading", rbt_tr("Our Take"));
        add("text", rbt_tr("Analysis of results relative to expectations and impact on thesis."));
        add("heading", rbt_tr("Revised Estimates"));
        add("table", {}, {{"rows", "4"}, {"cols", "3"}});

    } else if (name == "M&A Deal Summary") {
        doc.metadata.title = rbt_tr("M&A Deal Summary");
        add("toc");
        add("heading", rbt_tr("Deal Overview"));
        add("table", {}, {{"rows", "6"}, {"cols", "2"}});
        add("heading", rbt_tr("Strategic Rationale"));
        add("list", rbt_tr("Strategic fit\nMarket expansion\nSynergy opportunity\nDefensive rationale"));
        add("heading", rbt_tr("Comparable Transactions"));
        add("table", {}, {{"rows", "7"}, {"cols", "5"}});
        add("heading", rbt_tr("Synergy Analysis"));
        add("chart", {},
            {{"chart_type", "bar"},
             {"title", rbt_tr("Synergy Build-Up ($M)")},
             {"data", "50,120,200,250"},
             {"labels", rbt_tr("Yr1,Yr2,Yr3,Yr4")}});
        add("heading", rbt_tr("Valuation Bridge"));
        add("table", {}, {{"rows", "5"}, {"cols", "3"}});
        add("heading", rbt_tr("Key Risks"));
        add("list", rbt_tr("Integration risk\nRegulatory clearance\nCulture clash\nPremium paid\nFinancing risk"));
        add("heading", rbt_tr("Timeline"));
        add("table", {}, {{"rows", "5"}, {"cols", "3"}});
        add("quote", rbt_tr("Deal subject to regulatory approval and shareholder vote."));

    } else if (name == "Sector Deep Dive") {
        doc.metadata.title = rbt_tr("Sector Deep Dive");
        add("toc");
        add("heading", rbt_tr("Sector Overview"));
        add("text", rbt_tr("Define the sector, key sub-industries, and economic significance."));
        add("heading", rbt_tr("Market Size & Growth"));
        add("chart", {},
            {{"chart_type", "bar"},
             {"title", rbt_tr("Market Size ($B)")},
             {"data", "800,900,1020,1160,1320"},
             {"labels", "2020,2021,2022,2023,2024E"}});
        add("heading", rbt_tr("Key Players"));
        add("table", {}, {{"rows", "8"}, {"cols", "4"}});
        add("heading", rbt_tr("Competitive Dynamics"));
        add("text", rbt_tr("Porter's five forces or similar competitive analysis framework."));
        add("heading", rbt_tr("Structural Trends"));
        add("list", rbt_tr("Trend 1\nTrend 2\nTrend 3\nTrend 4"));
        add("heading", rbt_tr("Valuation Comparison"));
        add("chart", {},
            {{"chart_type", "bar"},
             {"title", rbt_tr("P/E Ratio by Company")},
             {"data", "22,19,25,17,30"},
             {"labels", rbt_tr("Co1,Co2,Co3,Co4,Co5")}});
        add("heading", rbt_tr("Risks & Headwinds"));
        add("list", rbt_tr("Regulatory pressure\nTechnology disruption\nCyclicality\nGeopolitical exposure"));
        add("heading", rbt_tr("Investment Opportunities"));
        add("text", rbt_tr("Best positioned names and sub-themes to play."));

    } else if (name == "Macro Economic Summary") {
        doc.metadata.title = rbt_tr("Macro Economic Summary");
        add("toc");
        add("heading", rbt_tr("Global Snapshot"));
        add("table", {}, {{"rows", "6"}, {"cols", "4"}});
        add("heading", rbt_tr("GDP Growth"));
        add("chart", {},
            {{"chart_type", "line"},
             {"title", rbt_tr("GDP Growth Rate (%)")},
             {"data", "2.1,2.3,1.8,2.5,2.2,1.9,2.4"},
             {"labels", "Q1 23,Q2 23,Q3 23,Q4 23,Q1 24,Q2 24,Q3 24"}});
        add("heading", rbt_tr("Inflation"));
        add("chart", {},
            {{"chart_type", "line"},
             {"title", rbt_tr("CPI YoY (%)")},
             {"data", "6.0,5.2,4.3,3.7,3.2,2.9,2.6"},
             {"labels", "Q1 23,Q2 23,Q3 23,Q4 23,Q1 24,Q2 24,Q3 24"}});
        add("heading", rbt_tr("Labour Market"));
        add("table", {}, {{"rows", "4"}, {"cols", "3"}});
        add("heading", rbt_tr("Central Bank Policy"));
        add("table", {}, {{"rows", "6"}, {"cols", "4"}});
        add("heading", rbt_tr("Key Risks to Outlook"));
        add("list", rbt_tr("Geopolitical escalation\nCredit tightening\nChina slowdown\nEnergy price shock\nElection uncertainty"));
        add("heading", rbt_tr("Outlook"));
        add("text", rbt_tr("Macro outlook summary and base-case scenario for the next 6–12 months."));

    } else if (name == "Country Risk Report") {
        doc.metadata.title = rbt_tr("Country Risk Report");
        add("toc");
        add("heading", rbt_tr("Country Overview"));
        add("table", {}, {{"rows", "6"}, {"cols", "2"}});
        add("heading", rbt_tr("Political Risk"));
        add("text", rbt_tr("Government stability, rule of law, corruption index, and geopolitical exposure."));
        add("heading", rbt_tr("Economic Risk"));
        add("table", {}, {{"rows", "6"}, {"cols", "3"}});
        add("chart", {},
            {{"chart_type", "line"},
             {"title", rbt_tr("GDP Growth vs Inflation")},
             {"data", "3.0,3.4,2.8,1.9,2.5"},
             {"labels", "2020,2021,2022,2023,2024E"}});
        add("heading", rbt_tr("Financial Risk"));
        add("table", {}, {{"rows", "5"}, {"cols", "3"}});
        add("heading", rbt_tr("Market Risk"));
        add("table", {}, {{"rows", "4"}, {"cols", "3"}});
        add("heading", rbt_tr("Overall Risk Rating"));
        add("table", {}, {{"rows", "5"}, {"cols", "3"}});
        add("heading", rbt_tr("Outlook"));
        add("text", rbt_tr("Summary of country risk outlook and key watchpoints."));

    } else if (name == "Central Bank Monitor") {
        doc.metadata.title = rbt_tr("Central Bank Monitor");
        add("heading", rbt_tr("Rate Decisions"));
        add("table", {}, {{"rows", "7"}, {"cols", "4"}});
        add("heading", rbt_tr("Rate Path"));
        add("chart", {},
            {{"chart_type", "line"},
             {"title", rbt_tr("Policy Rate (%)")},
             {"data", "0.25,0.5,1.0,2.0,3.5,4.5,5.25,5.25,5.0"},
             {"labels", rbt_tr("Jan22,Mar22,Jun22,Sep22,Dec22,Mar23,Jun23,Sep23,Dec23")}});
        add("heading", rbt_tr("Forward Guidance Summary"));
        add("text", rbt_tr("Summarise the forward guidance from major central banks."));
        add("heading", rbt_tr("Balance Sheet"));
        add("chart", {},
            {{"chart_type", "bar"},
             {"title", rbt_tr("Balance Sheet Size ($T)")},
             {"data", "8.9,8.5,8.1,7.8,7.4"},
             {"labels", "Q4 22,Q1 23,Q2 23,Q3 23,Q4 23"}});
        add("heading", rbt_tr("Market Implications"));
        add("text", rbt_tr("Impact on equities, bonds, FX, and commodities."));
        add("heading", rbt_tr("Key Upcoming Events"));
        add("table", {}, {{"rows", "5"}, {"cols", "3"}});

    } else if (name == "Crypto Research Report") {
        doc.metadata.title = rbt_tr("Crypto Research Report");
        add("toc");
        add("heading", rbt_tr("Project Overview"));
        add("text", rbt_tr("Describe the project, its purpose, technology, and value proposition."));
        add("market_data", {}, {{"symbol", "BTC-USD"}});
        add("heading", rbt_tr("Tokenomics"));
        add("table", {}, {{"rows", "7"}, {"cols", "2"}});
        add("chart", {},
            {{"chart_type", "pie"},
             {"title", rbt_tr("Token Distribution")},
             {"data", "20,15,30,25,10"},
             {"labels", rbt_tr("Team,Investors,Community,Treasury,Public")}});
        add("heading", rbt_tr("On-Chain Metrics"));
        add("table", {}, {{"rows", "6"}, {"cols", "3"}});
        add("heading", rbt_tr("Price History"));
        add("chart", {},
            {{"chart_type", "line"},
             {"title", rbt_tr("Price (USD)")},
             {"data", "16000,20000,25000,30000,28000,42000,38000,52000"}});
        add("heading", rbt_tr("Competitive Landscape"));
        add("text", rbt_tr("Key competitors and differentiation."));
        add("heading", rbt_tr("Risks"));
        add("list", rbt_tr("Regulatory risk\nSmart contract bugs\nCompetitor displacement\nLiquidity risk\nTeam/execution risk"));
        add("heading", rbt_tr("Investment Thesis"));
        add("text", rbt_tr("Thesis, catalysts, and price targets."));
        add("quote", rbt_tr("Crypto assets are highly volatile. This is not financial advice."));

    } else if (name == "DeFi Protocol Analysis") {
        doc.metadata.title = rbt_tr("DeFi Protocol Analysis");
        add("toc");
        add("heading", rbt_tr("Protocol Overview"));
        add("text", rbt_tr("What the protocol does, how it works, and what problem it solves."));
        add("heading", rbt_tr("Key Metrics"));
        add("table", {}, {{"rows", "7"}, {"cols", "3"}});
        add("heading", rbt_tr("TVL History"));
        add("chart", {},
            {{"chart_type", "line"},
             {"title", rbt_tr("Total Value Locked ($M)")},
             {"data", "500,800,1200,900,1500,2000,1800,2400"}});
        add("heading", rbt_tr("Revenue & Fees"));
        add("chart", {},
            {{"chart_type", "bar"},
             {"title", rbt_tr("Monthly Protocol Revenue ($K)")},
             {"data", "120,150,180,140,200,230,210,250"}});
        add("heading", rbt_tr("Governance & Token"));
        add("text", rbt_tr("Token utility, governance rights, staking mechanics, and emission schedule."));
        add("heading", rbt_tr("Risks"));
        add("list", QCoreApplication::translate("fincept::screens::ReportBuilderScreen", "Smart contract exploit\nOracle manipulation\nRegulatory action\nLiquidity "
                    "fragmentation\nFork/governance risk"));
        add("heading", rbt_tr("Valuation"));
        add("text", rbt_tr("P/S, P/TVL, or other relevant DeFi valuation metrics and comparables."));

    } else if (name == "Crypto Portfolio Review") {
        doc.metadata.title = rbt_tr("Crypto Portfolio Review");
        add("heading", rbt_tr("Holdings"));
        add("table", {}, {{"rows", "8"}, {"cols", "6"}});
        add("heading", rbt_tr("Current Prices"));
        add("market_data", {}, {{"symbol", "BTC-USD"}});
        add("market_data", {}, {{"symbol", "ETH-USD"}});
        add("market_data", {}, {{"symbol", "SOL-USD"}});
        add("heading", rbt_tr("Allocation"));
        add("chart", {},
            {{"chart_type", "pie"},
             {"title", rbt_tr("Portfolio Allocation")},
             {"data", "50,25,15,10"},
             {"labels", rbt_tr("BTC,ETH,SOL,Other")}});
        add("heading", rbt_tr("Performance"));
        add("chart", {},
            {{"chart_type", "line"},
             {"title", rbt_tr("Portfolio Value (USD)")},
             {"data", "10000,9500,12000,11000,15000,13000,18000"}});
        add("heading", rbt_tr("Notes"));
        add("text", rbt_tr("Rebalancing notes, conviction levels, and next moves."));

    } else if (name == "Bond Research Report") {
        doc.metadata.title = rbt_tr("Bond Research Report");
        add("toc");
        add("heading", rbt_tr("Issuer Overview"));
        add("text", rbt_tr("Issuer description, business profile, and credit history."));
        add("heading", rbt_tr("Bond Details"));
        add("table", {}, {{"rows", "8"}, {"cols", "2"}});
        add("heading", rbt_tr("Credit Profile"));
        add("table", {}, {{"rows", "5"}, {"cols", "4"}});
        add("heading", rbt_tr("Yield Analysis"));
        add("chart", {},
            {{"chart_type", "line"},
             {"title", rbt_tr("Yield vs Benchmark")},
             {"data", "3.0,3.2,3.5,3.8,4.1,4.3,4.0"},
             {"labels", rbt_tr("Jan,Feb,Mar,Apr,May,Jun,Jul")}});
        add("heading", rbt_tr("Duration & Convexity"));
        add("table", {}, {{"rows", "4"}, {"cols", "2"}});
        add("heading", rbt_tr("Comparable Bonds"));
        add("table", {}, {{"rows", "5"}, {"cols", "5"}});
        add("heading", rbt_tr("Recommendation"));
        add("text", rbt_tr("Buy / Hold / Sell with rationale and target spread."));

    } else if (name == "Yield Curve Analysis") {
        doc.metadata.title = rbt_tr("Yield Curve Analysis");
        add("heading", rbt_tr("Yield Curve Shape"));
        add("chart", {},
            {{"chart_type", "line"},
             {"title", rbt_tr("US Treasury Yield Curve")},
             {"data", "5.3,5.1,4.9,4.7,4.6,4.5,4.4,4.3"},
             {"labels", "3M,6M,1Y,2Y,3Y,5Y,10Y,30Y"}});
        add("heading", rbt_tr("Key Spreads"));
        add("table", {}, {{"rows", "5"}, {"cols", "3"}});
        add("heading", rbt_tr("Historical Comparison"));
        add("chart", {},
            {{"chart_type", "bar"},
             {"title", rbt_tr("10Y-2Y Spread (bps)")},
             {"data", "-80,-60,-40,-20,5,15,30"},
             {"labels", rbt_tr("Oct23,Nov23,Dec23,Jan24,Feb24,Mar24,Apr24")}});
        add("heading", rbt_tr("Duration & Convexity"));
        add("table", {}, {{"rows", "4"}, {"cols", "3"}});
        add("heading", rbt_tr("Macro Drivers"));
        add("text", rbt_tr("Explain the key macro factors driving current curve shape."));
        add("heading", rbt_tr("Implications"));
        add("list", rbt_tr("Recession signal interpretation\nFed policy implications\nSector rotation impact\nCurrency effects"));

    } else if (name == "Quant Strategy Report") {
        doc.metadata.title = rbt_tr("Quant Strategy Report");
        add("toc");
        add("heading", rbt_tr("Strategy Description"));
        add("text", rbt_tr("Describe the strategy, signal generation logic, universe, and execution rules."));
        add("heading", rbt_tr("Backtest Parameters"));
        add("table", {}, {{"rows", "6"}, {"cols", "2"}});
        add("heading", rbt_tr("Performance Summary"));
        add("table", {}, {{"rows", "8"}, {"cols", "2"}});
        add("heading", rbt_tr("Equity Curve"));
        add("chart", {},
            {{"chart_type", "line"},
             {"title", rbt_tr("Strategy vs Benchmark")},
             {"data", "100,108,115,112,124,131,128,142,150"},
             {"labels", rbt_tr("Jan,Feb,Mar,Apr,May,Jun,Jul,Aug,Sep")}});
        add("heading", rbt_tr("Drawdown Analysis"));
        add("chart", {},
            {{"chart_type", "bar"},
             {"title", rbt_tr("Monthly Drawdowns (%)")},
             {"data", "0,-2.1,-0.5,-3.2,-1.1,0,-1.8,-0.4,0"}});
        add("heading", rbt_tr("Factor Exposure"));
        add("table", {}, {{"rows", "6"}, {"cols", "3"}});
        add("heading", rbt_tr("Stress Tests"));
        add("table", {}, {{"rows", "5"}, {"cols", "3"}});
        add("heading", rbt_tr("Limitations & Risks"));
        add("list", rbt_tr("Overfitting risk\nTransaction cost sensitivity\nRegime change\nCapacity constraints\nData snooping bias"));

    } else if (name == "Risk Management Report") {
        doc.metadata.title = rbt_tr("Risk Management Report");
        add("toc");
        add("heading", rbt_tr("Portfolio Risk Summary"));
        add("table", {}, {{"rows", "6"}, {"cols", "2"}});
        add("heading", rbt_tr("VaR Analysis"));
        add("chart", {},
            {{"chart_type", "bar"},
             {"title", rbt_tr("VaR by Confidence Level")},
             {"data", "1.2,1.8,2.5,3.1"},
             {"labels", "90%,95%,99%,99.9%"}});
        add("heading", rbt_tr("Stress Test Results"));
        add("table", {}, {{"rows", "7"}, {"cols", "3"}});
        add("heading", rbt_tr("Correlation Matrix"));
        add("text", rbt_tr("Paste or describe key pairwise correlations between holdings."));
        add("heading", rbt_tr("Concentration Risk"));
        add("chart", {},
            {{"chart_type", "pie"},
             {"title", rbt_tr("Position Concentration")},
             {"data", "25,20,18,15,12,10"},
             {"labels", rbt_tr("Pos1,Pos2,Pos3,Pos4,Pos5,Other")}});
        add("heading", rbt_tr("Liquidity Risk"));
        add("table", {}, {{"rows", "5"}, {"cols", "3"}});
        add("heading", rbt_tr("Recommendations"));
        add("list", QCoreApplication::translate("fincept::screens::ReportBuilderScreen", "Reduce concentration in top 3 positions\nAdd hedges for macro exposure\nReview stop-loss "
                    "levels\nRebalance sector exposure"));

    } else if (name == "Business Performance") {
        doc.metadata.title = rbt_tr("Business Performance Report");
        add("toc");
        add("heading", rbt_tr("Executive Summary"));
        add("text", rbt_tr("One-paragraph summary of business performance this period."));
        add("heading", rbt_tr("Key Performance Indicators"));
        add("table", {}, {{"rows", "8"}, {"cols", "4"}});
        add("heading", rbt_tr("Revenue"));
        add("chart", {},
            {{"chart_type", "bar"},
             {"title", rbt_tr("Revenue ($M)")},
             {"data", "42,45,48,44,51,53,50,55"},
             {"labels", "Q1 22,Q2 22,Q3 22,Q4 22,Q1 23,Q2 23,Q3 23,Q4 23"}});
        add("heading", rbt_tr("Cost Breakdown"));
        add("chart", {},
            {{"chart_type", "pie"},
             {"title", rbt_tr("Cost Structure")},
             {"data", "40,25,20,15"},
             {"labels", "COGS,R&D,S&M,G&A"}});
        add("heading", rbt_tr("Department Performance"));
        add("table", {}, {{"rows", "6"}, {"cols", "4"}});
        add("heading", rbt_tr("Targets vs Actuals"));
        add("chart", {},
            {{"chart_type", "bar"},
             {"title", rbt_tr("Target vs Actual")},
             {"data", "100,95,100,102,100,88"},
             {"labels", rbt_tr("Jan,Feb,Mar,Apr,May,Jun")}});
        add("heading", rbt_tr("Issues & Risks"));
        add("list", rbt_tr("Issue 1\nIssue 2\nIssue 3"));
        add("heading", rbt_tr("Next Period Targets"));
        add("table", {}, {{"rows", "5"}, {"cols", "3"}});

    } else if (name == "Project Status Report") {
        doc.metadata.title = rbt_tr("Project Status Report");
        add("heading", rbt_tr("Project Overview"));
        add("table", {}, {{"rows", "5"}, {"cols", "2"}});
        add("heading", rbt_tr("Overall Status"));
        add("table", {}, {{"rows", "4"}, {"cols", "3"}});
        add("heading", rbt_tr("Milestones"));
        add("table", {}, {{"rows", "7"}, {"cols", "4"}});
        add("heading", rbt_tr("Progress This Period"));
        add("text", rbt_tr("Summarise completed work and progress against plan."));
        add("heading", rbt_tr("Issues & Blockers"));
        add("table", {}, {{"rows", "5"}, {"cols", "4"}});
        add("heading", rbt_tr("Risks"));
        add("table", {}, {{"rows", "5"}, {"cols", "4"}});
        add("heading", rbt_tr("Next Steps"));
        add("list", rbt_tr("Action 1 — Owner — Due date\nAction 2 — Owner — Due date\nAction 3 — Owner — Due date"));

    } else if (name == "Financial Statement") {
        doc.metadata.title = rbt_tr("Financial Statement");
        add("toc");
        add("heading", rbt_tr("Income Statement"));
        add("table", {}, {{"rows", "12"}, {"cols", "4"}});
        add("chart", {},
            {{"chart_type", "bar"},
             {"title", rbt_tr("Revenue & Net Income")},
             {"data", "400,450,500,420,480,530"},
             {"labels", "H1 22,H2 22,H1 23,H2 23,H1 24,H2 24"}});
        add("page_break");
        add("heading", rbt_tr("Balance Sheet"));
        add("table", {}, {{"rows", "14"}, {"cols", "3"}});
        add("page_break");
        add("heading", rbt_tr("Cash Flow Statement"));
        add("table", {}, {{"rows", "12"}, {"cols", "3"}});
        add("heading", rbt_tr("Key Ratios"));
        add("table", {}, {{"rows", "8"}, {"cols", "3"}});
        add("divider");
        add("quote", rbt_tr("Prepared in accordance with applicable accounting standards."));
    }

    // Every chart above carries made-up placeholder numbers. Flag them so the canvas
    // (and the PDF/HTML export) labels them SAMPLE DATA until the user replaces the
    // data — they used to print as if they were the company's real figures.
    for (auto& c : doc.components) {
        if (c.type == QLatin1String("chart") && !c.config.value("data").isEmpty())
            c.config["sample"] = "1";
    }
    return doc;
}

} // namespace fincept::services::report_templates
