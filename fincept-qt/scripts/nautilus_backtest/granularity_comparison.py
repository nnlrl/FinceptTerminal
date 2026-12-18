"""Run paired executions and measure an open-price counterfactual."""

from decimal import Decimal
from hashlib import sha256
from importlib.metadata import version
from itertools import groupby
from pathlib import Path

from nautilus_trader.model import AggressorSide, Bar, Price, Quantity, TradeId, TradeTick

from .engine import usd
from .historical import SECOND, Series
from .market_data import MarketData
from .protocol import UserError
from .sandbox import run_isolated
from .snapshot import snapshot_hash
from .strategy_validation import prepare_strategy


MINUTE_NS = 60 * SECOND
DELAY_NS = 30 * SECOND
SHARES = 10
STARTING_CASH = Decimal("10000.00")
FIXED_FEE = Decimal("1.25")
SEED = 0


def synthetic_trades() -> MarketData:
    start = 1704205800000000000
    series = Series("synthetic", "SYNTH", "trades", {"fixture": "rising_intraminute_v1"}, 2)
    instrument_id = series.instrument.id
    trades = []
    for sequence, (offset, price) in enumerate([
        (0, "100.00"), (30, "103.00"), (59, "104.00"),
        (60, "105.00"), (90, "106.00"), (119, "107.00"),
    ]):
        ns = start + offset * SECOND
        trades.append(TradeTick(
            instrument_id, Price.from_str(price), Quantity.from_int(100),
            AggressorSide.NO_AGGRESSOR, TradeId(str(sequence)), ns, ns,
        ))
    return series.data(trades, start, start + 2 * MINUTE_NS)


def aggregate_minutes(data: MarketData) -> tuple[MarketData, list[tuple[Bar, int]]]:
    bar_type = Series("comparison", str(data.instrument.id.symbol), "1m", {}, 2).bar_type
    bars = []
    eligible = []
    for minute, group in groupby(data.events, key=lambda trade: trade.ts_event // MINUTE_NS):
        trades = list(group)
        start = minute * MINUTE_NS
        prices = [trade.price for trade in trades]
        bar = Bar(bar_type, prices[0], max(prices), min(prices), prices[-1],
                  Quantity.from_int(sum(int(trade.size.as_decimal()) for trade in trades)),
                  start, start + MINUTE_NS)
        bars.append(bar)
        first = next((trade for trade in trades if trade.ts_event >= start + DELAY_NS), None)
        if first is not None:
            eligible.append((bar, first.ts_init))
    return MarketData(data.instrument, bars, "1m", bar_type,
                      source_variant={"method": "derived_ohlcv"}), eligible


def scheduled_fill(executions: list[dict], side: str) -> tuple[Decimal, Decimal]:
    quantity = sum(Decimal(fill["quantity"]) for fill in executions)
    if quantity != SHARES or any(fill["side"] != side for fill in executions):
        raise UserError("comparison_unmatched_fills", "Each scheduled order must fill its full quantity at its trigger.")
    notional = sum(Decimal(fill["price"]) * Decimal(fill["quantity"]) for fill in executions)
    commission = sum(Decimal(fill["commission"]) for fill in executions)
    return notional / quantity, commission


def paired_fills(
    eligible: list[tuple[Bar, int]], trade_fills: list[dict], bar_fills: list[dict]
) -> list[dict]:
    trades_by_time = {ts: list(group) for ts, group in groupby(trade_fills, key=lambda fill: fill["ts_event"])}
    bars_by_time = {ts: list(group) for ts, group in groupby(bar_fills, key=lambda fill: fill["ts_event"])}
    if (trades_by_time.keys() != {trade_time for _, trade_time in eligible}
            or bars_by_time.keys() != {bar.ts_init for bar, _ in eligible}):
        raise UserError("comparison_unmatched_fills", "Expected executions at each scheduled trigger in both arms.")
    rows = []
    for index, (bar, trade_time) in enumerate(eligible):
        side = "BUY" if index % 2 == 0 else "SELL"
        trade_executions = trades_by_time[trade_time]
        bar_executions = bars_by_time[bar.ts_init]
        trade_price, trade_fee = scheduled_fill(trade_executions, side)
        bar_price, bar_fee = scheduled_fill(bar_executions, side)
        bar_open = bar.open.as_decimal()
        rows.append({
            "minute_start_ns": str(bar.ts_event),
            "trade_fill_ns": str(trade_time),
            "bar_fill_ns": str(bar.ts_init),
            "side": side,
            "quantity": str(SHARES),
            "trade_fill_price": str(trade_price),
            "bar_fill_price": str(bar_price),
            "trade_execution_count": len(trade_executions),
            "bar_execution_count": len(bar_executions),
            "trade_commission_usd": usd(trade_fee),
            "bar_commission_usd": usd(bar_fee),
            "bar_open_price": str(bar.open),
            "bar_minus_trade_price": str(bar_price - trade_price),
            "bar_open_minus_trade_price": str(bar_open - trade_price),
        })
    return rows


def slippage_distribution(rows: list[dict], field: str, benchmark: str) -> dict:
    result = {}
    for side, sign in (("BUY", 1), ("SELL", -1)):
        costs = []
        for row in rows:
            if row["side"] == side:
                reference = Decimal(row[benchmark])
                cost = (sign * (Decimal(row[field]) - reference) * 10_000 / reference).quantize(Decimal("0.0001"))
                costs.append(abs(cost) if cost.is_zero() else cost)
        costs.sort()
        count = len(costs)
        result[side] = {
            "count": count,
            "min": f"{costs[0]:.4f}",
            "p50": f"{costs[(count + 1) // 2 - 1]:.4f}",
            "p95": f"{costs[(count * 95 + 99) // 100 - 1]:.4f}",
            "max": f"{costs[-1]:.4f}",
        }
    return result


def compare(data: MarketData, source: str, kind: str) -> dict:
    bars, eligible = aggregate_minutes(data)
    # Drop the last eligible minute when needed so both arms finish flat.
    eligible = eligible[:len(eligible) // 2 * 2]
    if not eligible:
        raise UserError("comparison_no_round_trip", "Select at least two minutes with trades at or after second 30.")
    parameters = {
        "minute_ns": MINUTE_NS, "delay_ns": DELAY_NS, "shares": SHARES,
        "schedule": {
            str(bar.ts_event // MINUTE_NS): "BUY" if index % 2 == 0 else "SELL"
            for index, (bar, _) in enumerate(eligible)
        },
    }
    strategy = prepare_strategy({
        "path": str(Path(__file__).with_name("granularity_strategy.py")), "parameters": parameters,
    })
    trade_result = run_isolated(data, strategy, STARTING_CASH, FIXED_FEE, SEED)
    bar_result = run_isolated(bars, strategy, STARTING_CASH, FIXED_FEE, SEED)
    rows = paired_fills(eligible, trade_result["fills"], bar_result["fills"])
    trade_pnl = Decimal(trade_result["metrics"]["net_pnl"])
    bar_pnl = Decimal(bar_result["metrics"]["net_pnl"])
    # The counterfactual changes only the prices of the actual bar fills.
    open_pnl = bar_pnl + sum(
        (Decimal(row["bar_fill_price"]) - Decimal(row["bar_open_price"]))
        * SHARES * (1 if row["side"] == "BUY" else -1)
        for row in rows
    )
    return {
        "schema_version": 1,
        "provenance": {"kind": kind, "source": source, "selector": data.replay_spec,
                       "source_variant": data.source_variant},
        "arms": {
            "trades": {"granularity": "trades", "method": "nautilus_trade_events",
                       "row_count": len(data.events), "snapshot_hash": snapshot_hash(source, data)},
            "bars": {"granularity": "1m", "method": "aggregated_ohlcv_nautilus",
                     "row_count": len(bars.events), "snapshot_hash": snapshot_hash("comparison", bars)},
            "bar_open_projection": {"method": "reprice_actual_bar_fills_at_the_same_minute_open"},
        },
        "strategy": {
            "method": "alternate_buy_sell_in_minutes_with_a_trade_at_or_after_second_30",
            "trade_trigger": "first_trade_at_or_after_second_30",
            "bar_trigger": "minute_close",
            "shares": SHARES, "seed": SEED, "starting_cash_usd": usd(STARTING_CASH),
            "fixed_fee_usd": usd(FIXED_FEE), "source_hash": sha256(strategy.source).hexdigest(),
            "nautilus_version": version("nautilus_trader"),
        },
        "fills": rows,
        "slippage_bps": {
            "convention": "positive_is_adverse_buy_above_or_sell_below_the_benchmark",
            "quantile_method": "nearest_rank",
            "vs_minute_open": {
                "trades": slippage_distribution(rows, "trade_fill_price", "bar_open_price"),
                "bars": slippage_distribution(rows, "bar_fill_price", "bar_open_price"),
            },
            "vs_trade_fill": {
                "bars": slippage_distribution(rows, "bar_fill_price", "trade_fill_price"),
                "bar_open_projection": slippage_distribution(rows, "bar_open_price", "trade_fill_price"),
            },
        },
        "pnl_usd": {
            "trades": usd(trade_pnl), "bars": usd(bar_pnl), "bar_open_projection": usd(open_pnl),
            "bars_minus_trades": usd(bar_pnl - trade_pnl),
            "bar_open_projection_minus_trades": usd(open_pnl - trade_pnl),
        },
    }
