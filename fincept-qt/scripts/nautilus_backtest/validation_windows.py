"""Prepare chronological input partitions before launching a strategy sandbox."""

from bisect import bisect_left
from dataclasses import dataclass, replace
from decimal import Decimal
from typing import TYPE_CHECKING

from .protocol import UserError, object_schema

if TYPE_CHECKING:
    from .market_data import MarketData


MAX_NS = 2**63
RANGE_FIELDS = {"start_ns", "end_ns"}
ROLLING_FIELDS = RANGE_FIELDS | {"train_ns", "test_ns", "step_ns"}
NANOSECOND = {"type": "integer", "minimum": 0, "exclusiveMaximum": MAX_NS}
DURATION = {**NANOSECOND, "minimum": 1}
HOLDOUT_SCHEMA = object_schema({"start_ns": NANOSECOND, "end_ns": NANOSECOND}, ("start_ns", "end_ns"))
WALK_FORWARD_SCHEMA = object_schema({
    "start_ns": NANOSECOND, "end_ns": NANOSECOND,
    "train_ns": DURATION, "test_ns": DURATION, "step_ns": DURATION,
}, ("start_ns", "end_ns", "train_ns", "test_ns", "step_ns"))


@dataclass(frozen=True)
class Period:
    start_ns: int
    end_ns: int
    left: int
    right: int

    def market_data(self, data: "MarketData") -> "MarketData":
        return replace(data, events=data.events[self.left:self.right], replay_spec=None, source_variant=None)

    def range(self) -> dict:
        return {"start_ns": self.start_ns, "end_ns": self.end_ns}


def validation_plan(request: dict, data: "MarketData") -> tuple[str | None, list[tuple[Period, Period]]]:
    modes = request.keys() & {"holdout", "walk_forward"}
    if not modes:
        return None, []
    if len(modes) != 1:
        raise UserError("invalid_validation", "Specify either holdout or walk_forward.")
    mode = next(iter(modes))
    fields = RANGE_FIELDS if mode == "holdout" else ROLLING_FIELDS
    spec = request[mode]
    if (not isinstance(spec, dict) or spec.keys() != fields
            or any(type(value) is not int or not 0 <= value < MAX_NS for value in spec.values())
            or spec["start_ns"] >= spec["end_ns"]):
        raise UserError("invalid_validation", f"Specify {mode} using {', '.join(sorted(fields))} in UTC nanoseconds.")

    start, end = spec["start_ns"], spec["end_ns"]
    # Partition when each event becomes available. An open vendor bucket
    # may still contain an unobservable close at or after the split.
    timestamps = [event.ts_init for event in data.events]

    def period(start_ns: int, end_ns: int) -> Period:
        left = bisect_left(timestamps, start_ns)
        right = bisect_left(timestamps, end_ns)
        if left == right:
            raise UserError("empty_validation_window", f"No market data in [{start_ns}, {end_ns}).")
        return Period(start_ns, end_ns, left, right)

    if mode == "holdout":
        return mode, [(period(timestamps[0], start), period(start, end))]

    train, test, step = spec["train_ns"], spec["test_ns"], spec["step_ns"]
    if not train or not test or step < test:
        raise UserError("invalid_validation", "Use positive train and test durations with step_ns >= test_ns.")
    available = end - start - train - test
    if available < 0:
        raise UserError("invalid_validation", "The range must fit at least one complete train/test window.")
    return mode, [
        (period(anchor, anchor + train), period(anchor + train, anchor + train + test))
        for anchor in range(start, end - train - test + 1, step)
    ]


def run_validation(
    mode: str, windows: list[tuple[Period, Period]], data: "MarketData",
    simulate, starting_cash: Decimal, attempt_count: int | None,
) -> dict:
    from .engine import usd
    from .performance import daily_returns, sharpe_metrics

    observations = []
    fills, curve = [], []
    pnl = fees = Decimal(0)
    for in_sample, out_of_sample in windows:
        training_metrics = simulate(in_sample.market_data(data))["metrics"]
        evaluation = simulate(out_of_sample.market_data(data))
        observations.append({
            "in_sample_range": in_sample.range(),
            "out_of_sample_range": out_of_sample.range(),
            "in_sample": training_metrics,
            "out_of_sample": dict(evaluation["metrics"]),
        })
        if mode == "holdout":
            evaluation["metrics"].update({
                "scope": "out_of_sample",
                "validation": {"method": mode, **observations[0]},
            })
            return evaluation

        fills.extend(evaluation["fills"])
        # Each test window uses the original allocation. Add realized and
        # marked PnL from completed windows without carrying their positions.
        curve.extend({
            **row,
            "equity": usd(Decimal(row["equity"]) + pnl),
            "cash": usd(Decimal(row["cash"]) + pnl),
        } for row in evaluation["equity_curve"])
        pnl += Decimal(evaluation["metrics"]["net_pnl"])
        fees += Decimal(evaluation["metrics"]["total_fees"])

    aggregate = {
        "currency": "USD",
        "starting_cash": usd(starting_cash),
        "ending_equity": usd(starting_cash + pnl),
        "net_pnl": usd(pnl),
        "total_fees": usd(fees),
        "fill_count": len(fills),
        **sharpe_metrics(daily_returns(curve, starting_cash), attempt_count),
    }
    return {
        "fills": fills,
        "equity_curve": curve,
        "metrics": {
            **aggregate,
            "scope": "out_of_sample",
            "validation": {
                "method": mode,
                "windows": observations,
                "aggregation": "sum_fixed_allocation_test_window_pnl",
                "aggregate": aggregate,
            },
        },
    }
