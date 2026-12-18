"""Check the paired research report through the local JSON CLI."""

import json
from pathlib import Path

import pytest

from test_alpaca import cli
from test_cli import invoke


def test_open_price_projection_is_optimistic_on_synthetic_uptrend(tmp_path):
    report = invoke(tmp_path, "compare_granularity", {})
    assert report["provenance"]["kind"] == "synthetic"
    assert report["arms"]["trades"]["granularity"] == "trades"
    assert report["arms"]["bars"]["granularity"] == "1m"
    assert report["arms"]["bars"]["method"] == "aggregated_ohlcv_nautilus"
    assert [
        (row["side"], row["trade_fill_price"], row["bar_fill_price"], row["bar_open_price"])
        for row in report["fills"]
    ] == [("BUY", "103.00", "104.00", "100.00"), ("SELL", "106.00", "107.00", "105.00")]
    assert report["pnl_usd"] == {
        "trades": "27.50", "bars": "27.50", "bar_open_projection": "47.50",
        "bars_minus_trades": "0.00", "bar_open_projection_minus_trades": "20.00",
    }
    assert report["slippage_bps"]["vs_minute_open"]["trades"]["BUY"]["p50"] == "300.0000"
    assert report["slippage_bps"]["vs_trade_fill"]["bar_open_projection"]["SELL"]["p50"] == "94.3396"


def test_native_bars_and_default_trades_are_separate_backtest_inputs(cli, monkeypatch):
    from nautilus_backtest.protocol import UserError
    from nautilus_backtest.sources import alpaca

    # Alpaca-shaped synthetic responses. Native bar prices intentionally differ
    # from the OHLCV that could be generated from the trade fixture.
    start = "2024-01-02T14:30:00Z"
    second = "2024-01-02T14:31:00Z"
    trades = [
        {"t": timestamp, "p": price, "i": index, "s": 1 if index == 5 else 100, "x": "V", "z": "C", "c": ["@"]}
        for index, (timestamp, price) in enumerate([
            (start, 100), ("2024-01-02T14:30:30Z", 103.0015), ("2024-01-02T14:30:59Z", 104.0031),
            (second, 105), ("2024-01-02T14:31:30Z", 106.0025), ("2024-01-02T14:31:59Z", 107.0081),
        ], start=1)
    ]
    bars = [
        {"t": timestamp, "o": price, "h": price, "l": price, "c": price, "v": 1000}
        for timestamp, price in ((start, 200.0041), (second, 205.0021))
    ]
    requests = []

    def fetch(url, params, headers):
        kind = url.rsplit("/", 1)[-1]
        requests.append(kind)
        rows = trades if kind == "trades" else bars
        return 200, {}, json.dumps({"symbol": "SPY", kind: rows, "next_page_token": None})

    monkeypatch.setenv("FINCEPT_NAUTILUS_ALPACA_KEY", "fixture-key")
    monkeypatch.setenv("FINCEPT_NAUTILUS_ALPACA_SECRET", "fixture-secret")
    monkeypatch.setattr(alpaca, "SOURCE", alpaca.Alpaca(fetcher=fetch))
    selector = {"source": "alpaca", "symbol": "SPY", "start_ns": start, "end_ns": "2024-01-02T14:32:00Z"}
    trade_snapshot = cli.execute(["ingest_data"], json.dumps(selector))["snapshot_id"]
    minute_bars = {**selector, "granularity": "1m"}
    cli.execute(["ingest_data"], json.dumps(minute_bars))
    assert requests == ["trades", "bars"]

    monkeypatch.delenv("FINCEPT_NAUTILUS_ALPACA_SECRET")
    strategy = {"source": """
from nautilus_trader.trading import Strategy

class Idle(Strategy):
    pass

def make_strategy(context, parameters):
    return Idle()
"""}
    bars_strategy = {
        "path": str(Path(__file__).with_name("schedule_strategy.py")),
        "parameters": {"orders": {"1": 10}},
    }
    for data, selected_strategy, granularity, row_count in (
        (selector, strategy, "trades", 6), (minute_bars, bars_strategy, "1m", 2),
    ):
        summary = cli.execute(["run_backtest"], json.dumps({"data": data, "strategy": selected_strategy}))
        report = cli.execute(["get_run_report"], json.dumps({"run_id": summary["run_id"]}))
        manifest = report["manifest"]
        assert manifest["granularity"] == granularity
        assert manifest["data_row_count"] == row_count
        assert manifest["source_variant"]["feed"] == "sip"
        if granularity == "1m":
            fill, = report["fills"]
            assert fill["price"] == "200.004100"

    with pytest.raises(UserError, match="Supported granularities for alpaca: trades, 1m, 1d") as error:
        cli.execute(["run_backtest"], json.dumps({
            "data": {**selector, "granularity": "5m"}, "strategy": strategy,
        }))
    assert error.value.code == "invalid_data"

    saved_trades = {"source": "alpaca", "snapshot_id": trade_snapshot}
    study = cli.execute(["compare_granularity"], json.dumps({"data": saved_trades}))
    assert study["provenance"]["source_variant"]["feed"] == "sip"
    assert [
        (row["side"], row["trade_fill_price"], row["bar_fill_price"], row["bar_open_price"])
        for row in study["fills"]
    ] == [
        ("BUY", "103.001500", "104.003100", "100.000000"),
        ("SELL", "106.0024991", "107.008100", "105.000000"),
    ]
    sell = study["fills"][1]
    assert sell["trade_execution_count"] == 2
    assert sell["trade_commission_usd"] == sell["bar_commission_usd"] == "1.25"
    assert requests == ["trades", "bars"]


def test_active_session_reports_minute_marks_and_all_fills(cli, monkeypatch):
    from nautilus_backtest.sources import alpaca

    # An active SPY session can exceed the sandbox memory budget for a single
    # engine input and its response cap for an equity row per print.
    trade_count = 700_000
    trades_per_minute = trade_count // 2
    page_size = 10_000

    def timestamp(index):
        minute, offset = divmod(index, trades_per_minute)
        # Three trades share a timestamp near the first batch boundary;
        # a gap follows that group so a clock alert can fire between batches.
        gap = 1_000_000 if minute == 0 and offset >= 32_769 else 0
        return f"2024-01-02T14:{30 + minute}:00.{offset // 3 + gap:09d}Z"

    def fetch(url, params, headers):
        offset = int(params.get("page_token", 0))
        stop = min(trade_count, offset + page_size)
        trades = [
            {"t": timestamp(index),
             "p": 100 + index // trades_per_minute, "i": index + 1, "s": 100, "x": "V", "z": "C", "c": ["@"]}
            for index in range(offset, stop)
        ]
        following = str(stop) if stop < trade_count else None
        return 200, {}, json.dumps({"symbol": "SPY", "trades": trades, "next_page_token": following})

    monkeypatch.setenv("FINCEPT_NAUTILUS_ALPACA_KEY", "fixture-key")
    monkeypatch.setenv("FINCEPT_NAUTILUS_ALPACA_SECRET", "fixture-secret")
    monkeypatch.setattr(alpaca, "SOURCE", alpaca.Alpaca(fetcher=fetch))
    selector = {"source": "alpaca", "symbol": "SPY",
                "start_ns": "2024-01-02T14:30:00Z", "end_ns": "2024-01-02T14:32:00Z"}
    snapshot = cli.execute(["ingest_data"], json.dumps(selector))
    assert snapshot["row_count"] == trade_count
    strategy = {"source": """
from nautilus_trader.model import OrderSide, Quantity
from nautilus_trader.trading import Strategy

class RoundTrip(Strategy):
    count = 0
    starts = 0
    alerts = None

    def on_start(self):
        self.starts += 1
        self.alerts = []
        self.subscribe_trades(self.context.instrument_id)
        self.clock.set_time_alert_ns("at_batch_end", 1704205800000010922, self.record_count)
        self.clock.set_time_alert_ns("after_batch_end", 1704205800000100000, self.record_count)

    def record_count(self, event):
        self.alerts.append((event.name, self.count))

    def on_trade(self, trade):
        self.count += 1
        side = {1: OrderSide.BUY, 700_000: OrderSide.SELL}.get(self.count)
        if side is not None:
            self.submit_order(self.order_factory.market(
                self.context.instrument_id, side, Quantity.from_int(10)))

    def on_stop(self):
        assert self.starts == 1 and self.count == 700_000
        assert self.alerts == [("at_batch_end", 32_769), ("after_batch_end", 32_769)]

def make_strategy(context, parameters):
    strategy = RoundTrip()
    strategy.context = context
    return strategy
"""}
    summary = cli.execute(["--mcp", "run_backtest"], json.dumps({
        "data": {"source": "alpaca", "snapshot_id": snapshot["snapshot_id"]},
        "strategy": strategy, "config": {"fixed_fee": "1.25"},
    }))
    report = cli.execute(["get_run_report"], json.dumps({"run_id": summary["run_id"]}))
    assert report["manifest"]["equity_sampling"] == "last_trade_per_utc_minute"
    assert report["metrics"]["net_pnl"] == "7.50"
    assert report["metrics"]["total_fees"] == "2.50"
    assert [(fill["side"], fill["price"]) for fill in report["fills"]] == [
        ("BUY", "100.000000"), ("SELL", "101.000000"),
    ]
    assert [r["equity"] for r in report["equity_curve"]] == ["9998.75", "10007.50"]
    assert [r["ts_event"] for r in report["equity_curve"]] == [
        1704205800001116666, 1704205860000116666,
    ]
