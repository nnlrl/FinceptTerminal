"""Independently check archived and freshly authored strategies on cached real SIP bars."""

import argparse
import json
from decimal import Decimal
from hashlib import sha256
from pathlib import Path

from nautilus_trader.persistence import ParquetDataCatalog

cases = {
    "sma-cross": 3,
    "hysteresis": 2,
    "breakout-filter": 4,
    "ema-cross": 5,
    "loss-cooldown": 3,
    "trailing-reentry": 6,
}


def signals(case, closes):
    n = cases[case]
    position = 0
    entry = ema = peak = None
    state = None
    last_loss = -3
    can_enter = True
    for i, close in enumerate(closes):
        delta = 0
        if case in ("sma-cross", "ema-cross"):
            if case == "sma-cross":
                if i < 2:
                    yield delta
                    continue
                new_state = closes[i - 1] + close - 2 * closes[i - 2]
            else:
                ema = close if ema is None else (close + ema) / 2
                new_state = close - ema
            if state is not None and position == 0 and state <= 0 < new_state:
                delta = n
            elif state is not None and position and state >= 0 > new_state:
                delta = -n
            state = new_state
        elif case == "hysteresis":
            if position == 0 and close <= 98:
                delta = n
            elif position and close >= 103:
                delta = -n
        elif case == "breakout-filter":
            if (
                position == 0
                and i >= 3
                and close > max(closes[i - 3 : i])
                and close - closes[i - 1] >= 3
            ):
                delta = n
            elif position and close < min(closes[i - 2 : i]):
                delta = -n
        elif case == "loss-cooldown":
            if position == 0 and i - last_loss > 2 and close <= 98:
                delta = n
                entry = close
            elif position and (close >= 102 or close <= entry - 2):
                delta = -n
                if close < entry:
                    last_loss = i
        elif case == "trailing-reentry":
            if position:
                peak = max(peak, close)
                if close <= peak - 3 or close <= 99:
                    delta = -n
                    can_enter = False
            elif (
                can_enter and i >= 2 and close >= 101 and close > max(closes[i - 2 : i])
            ):
                delta = n
                peak = close
            elif not can_enter and close <= 100:
                can_enter = True
        position += delta
        yield delta


def expected(case, bars):
    cash, position = Decimal("10000.00"), 0
    fills, curve = [], []
    closes = [bar.close.as_decimal() for bar in bars]
    for bar, close, delta in zip(bars, closes, signals(case, closes), strict=True):
        ts = bar.ts_init
        if delta:
            cash -= close * delta + 1
            position += delta
            fills.append(
                (ts, "BUY" if delta > 0 else "SELL", abs(delta), close, Decimal(1))
            )
        equity = cash + position * close
        curve.append(
            (
                ts,
                cash.quantize(Decimal(".01")),
                position,
                equity.quantize(Decimal(".01")),
            )
        )
    return fills, curve


def as_fills(rows):
    return [
        (
            r["ts_event"],
            r["side"],
            int(r["quantity"]),
            Decimal(r["price"]),
            Decimal(r["commission"]),
        )
        for r in rows
    ]


def as_curve(rows):
    return [
        (
            r["ts_event"],
            Decimal(r["cash"]),
            Decimal(r["position_qty"]),
            Decimal(r["equity"]),
        )
        for r in rows
    ]


def verify(case, run_id, data_dir, snapshot_id):
    backtest = data_dir / "script-data" / "nautilus_backtest"
    catalog = backtest / "catalog"
    snapshot = json.loads(
        (catalog / "snapshots" / "alpaca" / f"{snapshot_id}.json").read_text()
    )
    selector = snapshot["data"]
    if (selector["symbol"], selector["granularity"]) != ("SPY", "1m"):
        raise ValueError("The study uses SPY one-minute bars.")
    start, end = int(selector["start_ns"]), int(selector["end_ns"])
    bars = []
    for segment in (catalog / "alpaca" / "SPY" / "1m").glob("*/*/segment.json"):
        local = ParquetDataCatalog(str(segment.parent))
        bars.extend(
            bar
            for bar in local.query_bars(["SPY.SIM-1-MINUTE-LAST-EXTERNAL"])
            if start <= bar.ts_event < end
        )
    bars.sort(key=lambda bar: bar.ts_init)
    if len(bars) != 390 or len({bar.ts_init for bar in bars}) != 390:
        raise ValueError("Expected one complete 390-minute SPY session.")
    directory = backtest / "runs" / run_id
    got = {
        k: json.loads((directory / f"{k}.json").read_text())
        for k in ("manifest", "fills", "equity_curve", "metrics")
    }
    manifest = got["manifest"]
    assert (
        manifest["data_source"] == "alpaca"
        and manifest["source_variant"]["feed"] == "sip"
    )
    assert manifest["data_row_count"] == 390 and manifest["granularity"] == "1m"
    assert manifest["data_snapshot_hash"] == snapshot["snapshot_hash"]
    assert manifest["source_variant"]["price_increment"] == "0.000001"
    assert all(r["instrument_id"] == "SPY.SIM" for r in got["fills"])
    exp_fills, exp_curve = expected(case, bars)
    observed_fills, observed_curve = (
        as_fills(got["fills"]),
        as_curve(got["equity_curve"]),
    )
    metrics = got["metrics"]
    cash = Decimal("10000.00")
    ending_equity = exp_curve[-1][-1]
    tests = {
        "full_fills_match": observed_fills == exp_fills,
        "full_ledger_matches": observed_curve == exp_curve,
        "metrics_match": (
            metrics["currency"] == "USD"
            and Decimal(metrics["starting_cash"]) == cash
            and Decimal(metrics["ending_equity"]) == ending_equity
            and Decimal(metrics["net_pnl"]) == ending_equity - cash
            and metrics["fill_count"] == len(exp_fills)
            and Decimal(metrics["total_fees"]) == len(exp_fills)
        ),
    }
    mismatch = {}
    for name, observations, expectations in [
        ("fills", observed_fills, exp_fills),
        ("equity", observed_curve, exp_curve),
    ]:
        if observations != expectations:
            diff = next(
                (
                    (str(obs), str(exp))
                    for obs, exp in zip(observations, expectations)
                    if obs != exp
                ),
                None,
            )
            mismatch[name] = {
                "observed_count": len(observations),
                "expected_count": len(expectations),
                "first_mismatch": diff,
            }
    return {
        "checks": tests,
        "mismatch": mismatch,
        "fills": len(exp_fills),
        "equity_points": len(exp_curve),
        "ending_position": exp_curve[-1][-2],
        "expected_ending_equity": str(ending_equity),
        "expected_net_pnl": str(ending_equity - cash),
        "observed_net_pnl": metrics["net_pnl"],
        "observed_fill_count": metrics["fill_count"],
        "run_id": run_id,
        "report_sha256": {
            part: sha256((directory / f"{part}.json").read_bytes()).hexdigest()
            for part in got
        },
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("case", choices=cases)
    parser.add_argument("run_id")
    parser.add_argument("--data-dir", type=Path, required=True)
    parser.add_argument("--snapshot-id", required=True)
    args = parser.parse_args()
    result = verify(args.case, args.run_id, args.data_dir, args.snapshot_id)
    print(json.dumps(result, indent=2))
    raise SystemExit(0 if all(result["checks"].values()) else 1)
