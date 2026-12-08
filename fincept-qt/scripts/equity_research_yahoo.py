"""Public Yahoo Finance datasets for the Equity Research tabs (personal use)."""

import argparse
import json
from datetime import date, datetime, timezone

import fincept_json
import fincept_yahoo as fy


class YahooDataError(ValueError):
    """A user-facing failure for a valid request that returned no usable data."""


def fields(row, names):
    return {dest: row.get(source) for dest, source in names.items()}


def frame_rows(frame, indexed=False):
    if frame is None or frame.empty:
        return []
    # yfinance frames contain pandas NA/NaN, timestamps and numpy scalars. Pandas'
    # JSON writer preserves unknowns as null and gives datetime columns ISO dates.
    rows = json.loads(frame.to_json(orient="split", date_format="iso", double_precision=12))
    records = [dict(zip(rows["columns"], values)) for values in rows["data"]]
    if indexed:
        for index, record in zip(rows["index"], records):
            record["index"] = index
    return records


def pct(value):
    return None if value is None else round(value * 100, 10)


def day(value):
    return value[:10] if value else None


def instant(value):
    if not value:
        return None
    if isinstance(value, (int, float)):
        return datetime.fromtimestamp(value, timezone.utc).isoformat().replace("+00:00", "Z")
    return value.removesuffix("Z").removesuffix(".000") + "Z"


def analyst(ticker, limit):
    targets = ticker.analyst_price_targets or {}
    trend = [fields(row, {"period": "period", "strong_buy": "strongBuy", "buy": "buy", "hold": "hold",
                          "sell": "sell", "strong_sell": "strongSell"})
             for row in frame_rows(ticker.recommendations)]

    estimates = {}
    for name, frame, names in (
        ("eps", ticker.earnings_estimate, {"avg": "avg", "low": "low", "high": "high",
                                          "year_ago": "yearAgoEps", "analysts": "numberOfAnalysts"}),
        ("revenue", ticker.revenue_estimate, {"avg": "avg", "low": "low", "high": "high",
                                              "year_ago": "yearAgoRevenue", "analysts": "numberOfAnalysts"}),
        ("eps_trend", ticker.eps_trend, {"current": "current", "7_days_ago": "7daysAgo", "30_days_ago": "30daysAgo",
                                        "60_days_ago": "60daysAgo", "90_days_ago": "90daysAgo"}),
        ("eps_revisions", ticker.eps_revisions, {"up_last_7_days": "upLast7days", "up_last_30_days": "upLast30days",
                                                 "down_last_7_days": "downLast7Days", "down_last_30_days": "downLast30days"}),
    ):
        for row in frame_rows(frame, indexed=True):
            period = row["index"]
            values = fields(row, names)
            if name in ("eps", "revenue"):
                values["growth"] = pct(row.get("growth"))
            estimates.setdefault(period, {"period": period})[name] = values

    history = [dict(fields(row, {"eps_actual": "epsActual", "eps_estimate": "epsEstimate",
                                 "eps_difference": "epsDifference"}),
                    quarter=day(row["index"]), surprise_pct=pct(row.get("surprisePercent")))
               for row in frame_rows(ticker.earnings_history, indexed=True)]
    upgrades = [
        dict(fields(row, {"firm": "Firm", "to_grade": "ToGrade", "from_grade": "FromGrade", "action": "Action",
                          "price_target_action": "priceTargetAction", "price_target": "currentPriceTarget",
                          "prior_price_target": "priorPriceTarget"}), date=instant(row["index"]))
        for row in frame_rows(ticker.upgrades_downgrades, indexed=True)
    ]
    upgrades.sort(key=lambda row: row["date"] or "", reverse=True)
    if not any((targets, trend, estimates, history, upgrades)):
        raise YahooDataError("Yahoo Finance returned no analyst data for this symbol.")

    info = ticker.info or {}
    return {
        **fields(info, {"name": "longName", "currency": "financialCurrency"}),
        "price_targets": {**fields(targets, {"current_price": "current", "mean": "mean", "median": "median",
                                             "high": "high", "low": "low"}),
                          **fields(info, {"analysts": "numberOfAnalystOpinions",
                                          "recommendation_mean": "recommendationMean",
                                          "recommendation_key": "recommendationKey"})},
        "recommendation_trend": trend,
        "estimates": list(estimates.values()),
        "earnings_history": history,
        "upgrades_downgrades": upgrades[:limit],
        "upgrades_downgrades_total": len(upgrades),
    }


def ownership(ticker, limit):
    major = {row["index"]: row["Value"] for row in frame_rows(ticker.major_holders, indexed=True)}
    institutions = holder_rows(ticker.institutional_holders)
    funds = holder_rows(ticker.mutualfund_holders)
    transactions = []
    for row in frame_rows(ticker.insider_transactions):
        code = row.get("Ownership")
        transactions.append(dict(
            fields(row, {"insider": "Insider", "relation": "Position", "shares": "Shares", "value": "Value"}),
            date=day(row.get("Start Date")), transaction=row.get("Text") or row.get("Transaction"),
            ownership={"D": "direct", "I": "indirect"}.get(code, code),
        ))
    transactions.sort(key=lambda row: row["date"] or "", reverse=True)
    roster = [dict(fields(row, {"name": "Name", "relation": "Position", "latest_transaction": "Most Recent Transaction",
                                "shares_direct": "Shares Owned Directly", "shares_indirect": "Shares Owned Indirectly"}),
                   latest_transaction_date=day(row.get("Latest Transaction Date")))
              for row in frame_rows(ticker.insider_roster_holders)]
    activity = insider_activity(ticker.insider_purchases)
    if not any((major, institutions, funds, transactions, roster, activity)):
        raise YahooDataError("Yahoo Finance returned no ownership data for this symbol.")
    return {
        "breakdown": {"insiders_pct": pct(major.get("insidersPercentHeld")),
                      "institutions_pct": pct(major.get("institutionsPercentHeld")),
                      "institutions_float_pct": pct(major.get("institutionsFloatPercentHeld")),
                      "institutions_count": major.get("institutionsCount")},
        "institutional_holders": institutions,
        "fund_holders": funds,
        "insider_transactions": transactions[:limit],
        "insider_transactions_total": len(transactions),
        "insider_roster": roster,
        "insider_activity": activity,
    }


def holder_rows(frame):
    return [dict(fields(row, {"holder": "Holder", "shares": "Shares", "value": "Value"}),
                 report_date=day(row.get("Date Reported")), pct_held=pct(row.get("pctHeld")),
                 pct_change=pct(row.get("pctChange")))
            for row in frame_rows(frame)]


def insider_activity(frame):
    rows = frame_rows(frame)
    if not rows:
        return None
    label = frame.columns[0]
    by_label = {row[label]: row for row in rows}
    purchases = by_label.get("Purchases", {})
    sales = by_label.get("Sales", {})
    net = by_label.get("Net Shares Purchased (Sold)", {})
    return {
        "period": label.removeprefix("Insider Purchases Last ").strip(),
        "buy_count": purchases.get("Trans"),
        "buy_shares": purchases.get("Shares"),
        "sell_count": sales.get("Trans"),
        "sell_shares": sales.get("Shares"),
        "net_count": net.get("Trans"),
        "net_shares": net.get("Shares"),
        "net_pct_insider_shares": pct(by_label.get("% Net Shares Purchased (Sold)", {}).get("Shares")),
        "total_insider_shares": by_label.get("Total Insider Shares Held", {}).get("Shares"),
    }


def options(ticker, expiration):
    expirations = sorted(ticker.options)
    if not expirations:
        raise YahooDataError("Yahoo Finance returned no option expirations for this symbol.")
    expiration = expiration or expirations[0]
    if expiration not in expirations:
        raise YahooDataError(f"Yahoo Finance does not list option expiration {expiration} for this symbol.")
    chain = ticker.option_chain(expiration)
    underlying = chain.underlying or {}
    quote_time = instant(underlying.get("regularMarketTime"))
    contracts = []
    for option_type, frame in (("call", chain.calls), ("put", chain.puts)):
        for row in frame_rows(frame):
            if not row.get("contractSymbol") or not (row.get("strike") or 0) > 0:
                continue
            contract = fields(row, {"contract": "contractSymbol", "strike": "strike", "last": "lastPrice",
                                    "bid": "bid", "ask": "ask", "change": "change", "change_pct": "percentChange",
                                    "volume": "volume", "open_interest": "openInterest", "iv": "impliedVolatility"})
            contracts.append(dict(contract, type=option_type, expiration=expiration,
                                  last_trade_time=instant(row.get("lastTradeDate"))))
    if not contracts:
        raise YahooDataError(f"Yahoo Finance returned no option quotes for {expiration}.")
    return {
        "exchange": underlying.get("fullExchangeName") or underlying.get("exchange"),
        "underlying": dict(fields(underlying, {"symbol": "symbol", "security_type": "quoteType",
                                               "price": "regularMarketPrice", "bid": "bid", "ask": "ask",
                                               "prev_close": "regularMarketPreviousClose",
                                               "change": "regularMarketChange",
                                               "change_pct": "regularMarketChangePercent",
                                               "volume": "regularMarketVolume"}),
                           last_trade_time=quote_time),
        "expiration": expiration,
        "expirations": expirations,
        "contracts": contracts,
        "trailing_dividend_yield": underlying.get("trailingAnnualDividendYield"),
        "delayed_minutes": underlying.get("exchangeDataDelayedBy"),
    }


def get_dataset(ticker, dataset, symbol, expiration, limit):
    if dataset == "analyst":
        data = analyst(ticker, limit)
    elif dataset == "ownership":
        data = ownership(ticker, limit)
    else:
        data = options(ticker, expiration)
    return dict(data, symbol=symbol, resolved_symbol=ticker.ticker)


class JsonArgumentParser(argparse.ArgumentParser):
    def error(self, message):
        raise ValueError("Invalid Yahoo Finance dataset, symbol, or options.")


def main():
    parser = JsonArgumentParser()
    parser.add_argument("dataset", choices=("analyst", "options", "ownership"))
    parser.add_argument("symbol")
    parser.add_argument("--expiration", default="")
    parser.add_argument("--limit", type=int, default=25)
    try:
        args = parser.parse_args()
        if args.expiration:
            try:
                if date.fromisoformat(args.expiration).isoformat() != args.expiration:
                    raise ValueError
            except ValueError:
                raise ValueError("Enter a valid option expiration date.") from None
    except ValueError as error:
        message = str(error)
    else:
        args.limit = max(0, min(args.limit, 500 if args.dataset == "analyst" else 200))
        try:
            fy.configure(max_wait_s=8)
            with fincept_json.stdout_to_stderr():
                ticker = fy.yf().Ticker(args.symbol)
                data = get_dataset(ticker, args.dataset, args.symbol, args.expiration, args.limit)
            fincept_json.emit({"success": True, "data": data})
            return
        except ImportError:
            message = "The Yahoo Finance library is not installed."
        except YahooDataError as error:
            message = str(error)
        except Exception as error:
            error_name = type(error).__name__
            if error_name == "YFRateLimitError":
                message = "Yahoo Finance is rate limiting requests. Try again later."
            else:
                message = f"Yahoo Finance request failed ({error_name}). Try again."
    fincept_json.emit({"success": False, "message": message, "error": message})


if __name__ == "__main__":
    main()
