"""Compare actual Nautilus CLI results with the native C++ reference fixture."""

import csv
from decimal import Decimal
import json
from math import sqrt
from pathlib import Path
from statistics import mean, stdev

import pytest

from test_cli import invoke

FIXTURE = Path(__file__).with_name("cpp_reference.json")

STRATEGY = """\
from decimal import Decimal

from nautilus_trader.model import OrderSide, Price, Quantity
from nautilus_trader.trading import Strategy


class SmaCross(Strategy):
    def __init__(self):
        super().__init__()
        self.closes = []
        self.long = False

    def on_start(self):
        self.subscribe_bars(self.context.bar_type)

    def on_bar(self, bar):
        self.closes.append(bar.close.as_decimal())
        index = len(self.closes) - 1
        if index < max(self.warmup_bars, self.slow):
            return

        def spread(closes):
            return sum(closes[-self.fast:]) / self.fast - sum(closes[-self.slow:]) / self.slow

        previous, current = spread(self.closes[:-1]), spread(self.closes)
        if not self.long and previous <= 0 < current:
            self.submit_order(self.order_factory.market(self.context.instrument_id, OrderSide.BUY, self.quantity))
            self.long = True
        elif self.long and previous >= 0 > current:
            self.submit_order(self.order_factory.market(self.context.instrument_id, OrderSide.SELL, self.quantity))
            self.long = False

    def on_order_filled(self, event):
        if not event.is_buy:
            self.long = False
            return

        entry_price = event.last_px.as_decimal()
        if self.stop_loss_pct:
            stop = entry_price * (1 - self.stop_loss_pct / 100)
            self.submit_order(self.order_factory.stop_market(
                self.context.instrument_id, OrderSide.SELL, self.quantity, Price.from_str(f"{stop:.2f}"),
                reduce_only=True,
            ))
        if self.take_profit_pct:
            target = entry_price * (1 + self.take_profit_pct / 100)
            self.submit_order(self.order_factory.limit(
                self.context.instrument_id, OrderSide.SELL, self.quantity, Price.from_str(f"{target:.2f}"),
                reduce_only=True,
            ))


def make_strategy(context, parameters):
    strategy = SmaCross()
    strategy.context = context
    strategy.fast = parameters["fast"]
    strategy.slow = parameters["slow"]
    strategy.warmup_bars = parameters["warmup_bars"]
    strategy.quantity = Quantity.from_int(parameters["quantity"])
    strategy.stop_loss_pct = Decimal(str(parameters["stop_loss_pct"]))
    strategy.take_profit_pct = Decimal(str(parameters["take_profit_pct"]))
    return strategy
"""


def day_ns(bar):
    return bar["close_ms"] * 1_000_000


def money(value):
    return Decimal(str(value))


def curve_metrics(curve, starting_cash, periods_per_year):
    returns = [float(current / previous - 1) for previous, current in zip(curve, curve[1:])]
    drawdown = Decimal(0)
    peak = curve[0]
    for value in curve:
        peak = max(peak, value)
        drawdown = max(drawdown, (peak - value) / peak)
    return {
        "pnl": float(curve[-1] - starting_cash),
        "return_pct": float((curve[-1] / starting_cash - 1) * 100),
        "drawdown_pct": float(drawdown * 100),
        "sharpe": mean(returns) / stdev(returns) * sqrt(periods_per_year),
    }


def run_reference(tmp_path, config, bars, quantity):
    starting_cash = money(config["initial_capital"])
    fee = money(config["costs"]["commission_per_order"])
    bars_csv = tmp_path / "bars.csv"
    with bars_csv.open("w", encoding="utf-8", newline="") as file:
        writer = csv.writer(file)
        writer.writerow(["ts_event", "open", "high", "low", "close", "volume"])
        for bar in bars:
            writer.writerow([day_ns(bar), *(bar[field] for field in ("open", "high", "low", "close", "volume"))])
    strategy = tmp_path / "sma_cross.py"
    strategy.write_text(STRATEGY, encoding="utf-8")

    summary = invoke(tmp_path, "run_backtest", {
        "data": {"source": "local_file", "path": str(bars_csv), "symbol": "SPY", "granularity": config["timeframe"]},
        "strategy": {"path": str(strategy), "parameters": {
            "fast": config["fast"], "slow": config["slow"],
            "warmup_bars": config["warmup_bars"], "quantity": quantity,
            "stop_loss_pct": config["protective_order_pct"]["stop_loss"],
            "take_profit_pct": config["protective_order_pct"]["take_profit"],
        }},
        "config": {"starting_cash": f"{starting_cash:.2f}", "fixed_fee": f"{fee:.2f}"},
    })
    report = invoke(tmp_path, "get_run_report", {"run_id": summary["run_id"]})
    assert summary["metrics"] == report["metrics"]
    return report


def test_nautilus_bar_fills_against_cpp_reference(tmp_path):
    reference = json.loads(FIXTURE.read_text(encoding="utf-8"))
    config, bars, cpp = reference["config"], reference["bars"], reference["result"]
    # This case isolates signal execution. Both engines charge a fixed fee per
    # order, with taxes, slippage and protective orders disabled.
    assert config["protective_order_pct"] == {"stop_loss": 0, "take_profit": 0, "trailing_stop": 0}
    assert config["costs"] == {
        "commission_per_order": 1.25, "lot_size": 1,
        "commission_pct": 0, "commission_per_unit": 0, "commission_min": 0, "commission_max": 0,
        "buy_tax_pct": 0, "sell_tax_pct": 0, "slippage_bps": 0, "slippage_atr_frac": 0,
        "borrow_pct_annual": 0, "preset": "none",
    }
    assert config["timeframe"] == "1d"
    assert config["side"] == "BUY"
    assert config["risk_free_pct"] == 0
    starting_cash = money(config["initial_capital"])
    fee = money(config["costs"]["commission_per_order"])
    # The fixed Nautilus order size matches the whole shares affordable under
    # the C++ percentage budget at each signal close and following open.
    quantity = 10
    size_fraction = money(config["position_size_pct"]) / 100
    assert size_fraction == money("0.10")
    report = run_reference(tmp_path, config, bars, quantity)

    # Same four SMA signal closes. Each C++ fill is queued for the following
    # open, while Nautilus fills the market order on the signal close.
    assert len(cpp["trades"]) == 2
    cpp_fills = []
    for trade in cpp["trades"]:
        assert trade["reason"] == "exit_signal"
        assert trade["side"] == "LONG"
        assert money(trade["fees"]) == 2 * fee  # C++ reports commission per round trip.
        assert trade["slippage"] == trade["borrow"] == 0
        cpp_fills.extend([
            ("BUY", trade["entry_bar"], money(trade["entry_price"]), trade["shares"], trade["entry_time"]),
            ("SELL", trade["exit_bar"], money(trade["exit_price"]), trade["shares"], trade["exit_time"]),
        ])
    bar_by_close_ns = {day_ns(bar): i for i, bar in enumerate(bars)}
    assert len(report["fills"]) == len(cpp_fills)
    # Dollar deltas = signal close minus following open, in fill order.
    expected = [
        ("BUY", 5, "96.79", "0.11"),
        ("SELL", 8, "95.08", "-0.32"),
        ("BUY", 16, "94.35", "-0.24"),
        ("SELL", 20, "93.88", "0.22"),
    ]
    cpp_cash = nt_cash = starting_cash
    for native, fill, (side, signal_bar, price, price_delta) in zip(
        cpp_fills, report["fills"], expected, strict=True,
    ):
        cpp_side, cpp_bar, cpp_price, cpp_quantity, cpp_time = native
        assert cpp_side == fill["side"] == side
        assert cpp_bar == signal_bar + 1
        assert cpp_time == bars[cpp_bar]["open_ms"]
        assert bar_by_close_ns[fill["ts_event"]] == signal_bar
        assert money(fill["price"]) == money(price) == money(bars[signal_bar]["close"])
        assert cpp_price == money(bars[cpp_bar]["open"])
        assert money(fill["price"]) - cpp_price == money(price_delta)
        assert int(fill["quantity"]) == cpp_quantity == quantity
        assert money(fill["commission"]) == fee
        nt_price = money(fill["price"])
        if side == "BUY":
            assert (cpp_cash * size_fraction - fee) // cpp_price == cpp_quantity
            assert (nt_cash * size_fraction - fee) // nt_price == quantity
        direction = 1 if side == "BUY" else -1
        cpp_cash -= direction * quantity * cpp_price + fee
        nt_cash -= direction * quantity * nt_price + fee

    # Shifted fill prices explain both round-trip PnL deltas after equal fees.
    # First trade: 10 × (-0.32 - 0.11). Second: 10 × (0.22 - (-0.24)).
    for index, expected_delta in enumerate(("-4.30", "4.60")):
        buy, sell = report["fills"][2 * index:2 * index + 2]
        net_pnl = (money(sell["price"]) - money(buy["price"])) * quantity - 2 * fee
        assert net_pnl - money(cpp["trades"][index]["pnl"]) == money(expected_delta)

    # C++ omits warm-up marks and labels daily marks with the date's open.
    # Nautilus keeps them and timestamps marks at the close. Align by bar.
    first = config["warmup_bars"]
    assert cpp["equity_time"] == [bar["open_ms"] for bar in bars[first:]]
    assert [point["ts_event"] for point in report["equity_curve"]] == [day_ns(bar) for bar in bars]
    assert [money(point["equity"]) for point in report["equity_curve"][:first]] == [starting_cash] * first
    cpp_curve = [money(value) for value in cpp["equity_curve"]]
    nt_curve = [money(point["equity"]) for point in report["equity_curve"][first:]]
    # Starting from cash, each fill difference changes the cash ledger by
    # quantity × fill price. The exposure also begins and ends one bar sooner.
    # These are the per-day marked differences, beginning at fixture bar 5.
    expected_deltas = [
        "-1.25", "-1.10", "-1.10", "-2.35", "-4.30", "-4.30", "-4.30", "-4.30",
        "-4.30", "-4.30", "-4.30", "-5.55", "-1.90", "-1.90", "-1.90", "-3.15", "0.30",
    ]
    assert [nt - native for nt, native in zip(nt_curve, cpp_curve, strict=True)] == list(map(money, expected_deltas))

    annualization = config["periods_per_year"]
    assert cpp["ratio_basis"] == "bar" and cpp["ratio_periods_per_year"] == annualization == 252
    cpp_metrics = curve_metrics(cpp_curve, starting_cash, annualization)
    nt_metrics = curve_metrics(nt_curve, starting_cash, annualization)
    assert cpp_metrics == pytest.approx({
        "pnl": cpp["total_return_abs"], "return_pct": cpp["total_return"],
        "drawdown_pct": cpp["max_drawdown"], "sharpe": cpp["sharpe_ratio"],
    }, abs=0.0005, rel=0)  # Legacy reported percentages and ratios are rounded to 3 decimals.
    assert cpp_metrics["pnl"] == -27.10
    assert nt_metrics["pnl"] == -26.80
    # With the same observation window, the earlier Nautilus fills lead to
    # smaller peak-to-trough loss and a less negative annualized Sharpe.
    assert nt_metrics["drawdown_pct"] - cpp_metrics["drawdown_pct"] == pytest.approx(-0.01394247, abs=1e-8, rel=0)
    assert nt_metrics["sharpe"] - cpp_metrics["sharpe"] == pytest.approx(0.31337379, abs=1e-8, rel=0)

    # The CLI's native headline Sharpe includes initial funding and all marks
    # and is unannualized. Check that convention independently as well.
    full_curve = [starting_cash, *(money(point["equity"]) for point in report["equity_curve"])]
    assert report["metrics"]["sharpe"] == pytest.approx(
        curve_metrics(full_curve, starting_cash, 1)["sharpe"], abs=1e-12, rel=0,
    )
    assert report["metrics"]["sharpe_return_count"] == len(bars)
    assert money(report["metrics"]["net_pnl"]) == money(nt_metrics["pnl"])
    assert money(report["metrics"]["total_fees"]) == money(cpp["total_fees"]) == 4 * fee


@pytest.mark.parametrize(("reason", "exit_price", "pnl"), [
    ("stop_loss", "97.00", "-29.50"),
    ("take_profit", "108.00", "69.50"),
])
def test_nautilus_protective_exit_against_cpp_reference(tmp_path, reason, exit_price, pnl):
    reference = json.loads(FIXTURE.read_text(encoding="utf-8"))["protective_runs"][reason]
    config, bars, cpp = reference["config"], reference["bars"], reference["result"]
    report = run_reference(tmp_path, config, bars, quantity=9)
    buy, sell = report["fills"]
    trade, = cpp["trades"]
    assert trade["reason"] == reason
    assert trade["entry_bar"] == 6
    assert buy["ts_event"] == day_ns(bars[5]) == trade["entry_time"] * 1_000_000
    assert money(bars[5]["close"]) == money(bars[6]["open"]) == money("100.00")
    assert trade["exit_bar"] == 7
    # C++ labels the exit at the bar's open. Nautilus knows the bar's range at its close.
    assert trade["exit_time"] == bars[7]["open_ms"]
    assert sell["ts_event"] == day_ns(bars[7])
    assert buy["side"] == "BUY" and sell["side"] == "SELL"
    assert buy["quantity"] == sell["quantity"] == str(trade["shares"]) == "9"
    assert money(buy["price"]) == money(trade["entry_price"]) == money("100.00")
    assert money(sell["price"]) == money(trade["exit_price"]) == money(exit_price)
    assert trade["slippage"] == cpp["total_slippage"] == 0
    assert config["costs"]["slippage_bps"] == config["costs"]["slippage_atr_frac"] == 0
    assert buy["commission"] == sell["commission"] == "1.25"
    assert money(report["metrics"]["total_fees"]) == money(cpp["total_fees"]) == money("2.50")
    assert money(trade["pnl"]) == money(cpp["total_return_abs"]) == money(pnl)
    assert money(report["metrics"]["net_pnl"]) == money(pnl)

    first = config["warmup_bars"]
    assert cpp["equity_time"] == [bar["open_ms"] for bar in bars[first:]]
    points = report["equity_curve"][first:]
    assert [point["ts_event"] for point in points] == [day_ns(bar) for bar in bars[first:]]
    native = [money(value) for value in cpp["equity_curve"]]
    nautilus = [money(point["equity"]) for point in points]
    # The entry fee appears on the signal-close mark in Nautilus. From the
    # next open onward both engines hold the same shares and cash.
    assert nautilus[0] - native[0] == money("-1.25")
    assert nautilus[1:] == native[1:]
    starting_cash = money(config["initial_capital"])
    periods = config["periods_per_year"]
    native_metrics = curve_metrics(native, starting_cash, periods)
    nt_metrics = curve_metrics(nautilus, starting_cash, periods)
    assert native_metrics["drawdown_pct"] == pytest.approx(cpp["max_drawdown"], abs=0.0005, rel=0)
    assert native_metrics["sharpe"] == pytest.approx(cpp["sharpe_ratio"], abs=0.0005, rel=0)
    assert nt_metrics["drawdown_pct"] == native_metrics["drawdown_pct"]
    # Moving the entry fee to the first interval reconciles the two daily
    # return series and the annualized Sharpe on the shared observation window.
    fee_aligned = [nautilus[0] + money(buy["commission"]), *nautilus[1:]]
    assert curve_metrics(fee_aligned, starting_cash, periods)["sharpe"] == native_metrics["sharpe"]
