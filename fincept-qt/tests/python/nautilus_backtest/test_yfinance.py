"""Offline history and default selection through the public CLI."""

import json
from pathlib import Path

import pandas as pd
import pytest
import yfinance

SCRIPTS = Path(__file__).resolve().parents[3] / "scripts"
HISTORY = {"symbol": "SPY", "start_ns": "2024-03-08T05:00:00Z", "end_ns": "2024-03-12T04:00:00Z"}
STRATEGY = {"source": "def make_strategy(context, parameters):\n    pass\n"}


@pytest.fixture
def cli(tmp_path, monkeypatch):
    monkeypatch.syspath_prepend(str(SCRIPTS))
    monkeypatch.setenv("FINCEPT_DATA_DIR", str(tmp_path))
    monkeypatch.delenv("FINCEPT_NAUTILUS_DEFAULT_SOURCE", raising=False)
    monkeypatch.setattr(yfinance, "set_tz_cache_location", lambda path: None)
    from nautilus_backtest import cli
    return cli


def history_frame():
    index = pd.to_datetime(["2024-03-08", "2024-03-11"]).tz_localize("America/New_York")
    return pd.DataFrame({
        "Open": [511.250000001, 510.25], "High": [512.0, 512.0],
        "Low": [509.0, 509.0], "Close": [511.110001, 511.420001],
        "Adj Close": [490.10, 492.25], "Volume": [12345, 43210],
    }, index=index)


def test_default_daily_ingestion_caches_and_reads_the_same_snapshot(cli, monkeypatch, tmp_path):
    from nautilus_trader.persistence import ParquetDataCatalog

    requests = []

    class Ticker:
        def __init__(self, symbol):
            assert symbol == "SPY"

        def history(self, **kwargs):
            requests.append(kwargs)
            return history_frame()

        def get_history_metadata(self):
            return {"currency": "USD", "instrumentType": "ETF"}

    monkeypatch.setattr(yfinance, "Ticker", Ticker)
    sources = {source["source"]: source for source in cli.execute(["list_datasets"], "{}")["sources"]}
    assert sources["yfinance"]["status"] == "available"
    assert sources["yfinance"]["granularities"] == ["1d"]
    assert requests == []

    result = cli.execute(["--mcp", "ingest_data"], json.dumps(HISTORY))
    assert result["row_count"] == 2
    assert result["data"]["source"] == "yfinance"
    assert result["source_variant"]["adjustment"] == "split_adjusted_no_dividends"
    fetched, = requests
    assert (fetched["start"], fetched["end"], fetched["interval"], fetched["auto_adjust"], fetched["prepost"]) == (
        "2024-03-08", "2024-03-12", "1d", False, False,
    )
    market_file, = tmp_path.rglob("data/bars/**/*.parquet")
    first, second = ParquetDataCatalog(str(market_file.parents[3])).query_bars()
    assert (first.ts_event, first.ts_init) == (1709874000000000000, 1709960400000000000)
    assert (second.ts_event, second.ts_init) == (1710129600000000000, 1710216000000000000)
    assert str(first.open) == "511.250000"
    assert str(first.close) == "511.110001"

    repeated = cli.execute(["ingest_data"], json.dumps(HISTORY))
    assert repeated["snapshot_id"] == result["snapshot_id"]
    assert repeated["fetched"] == []
    selector = {"snapshot_id": result["snapshot_id"]}
    assert cli.execute(["--mcp", "validate_strategy"], json.dumps({
        "strategy": STRATEGY, "data": selector,
    })) == {"valid": True}
    run = cli.execute(["run_backtest"], json.dumps({
        "data": selector,
        "strategy": {"path": str(Path(__file__).with_name("schedule_strategy.py")),
                     "parameters": {"orders": {"1": 10, "2": -10}}},
    }))
    assert run["metrics"]["fill_count"] == 2
    assert run["metrics"]["net_pnl"] == "3.10"
    monkeypatch.setenv("FINCEPT_NAUTILUS_DEFAULT_SOURCE", "schwab")
    replay = cli.execute(["replay"], json.dumps({"run_id": run["run_id"]}))
    assert replay["metrics"] == run["metrics"]
    assert len(requests) == 1


@pytest.mark.parametrize(("response", "code"), [
    ("rate_limit", "provider_rate_limited"), ("empty", "unavailable"),
    ("invalid", "provider_response"), ("current_session", "out_of_range"),
])
def test_failed_or_incomplete_history_is_not_committed(cli, monkeypatch, tmp_path, response, code):
    from nautilus_backtest.protocol import UserError
    from nautilus_backtest.sources.yfinance import SOURCE
    from yfinance.exceptions import YFRateLimitError

    class Ticker:
        def __init__(self, symbol):
            assert response != "current_session"

        def history(self, **kwargs):
            if response == "rate_limit":
                raise YFRateLimitError
            if response == "empty":
                return history_frame().iloc[:0]
            frame = history_frame()
            frame.loc[frame.index[-1], "Close"] = float("nan")
            return frame

        def get_history_metadata(self):
            return {"currency": "USD", "instrumentType": "ETF"}

    monkeypatch.setattr(yfinance, "Ticker", Ticker)
    monkeypatch.setattr(SOURCE, "clock", lambda: 1710259200000000000)
    request = {**HISTORY}
    if response == "current_session":
        request["end_ns"] = "2024-03-12T14:00:00Z"
    with pytest.raises(UserError) as exc:
        cli.execute(["ingest_data"], json.dumps(request))
    assert exc.value.code == code
    assert not list(tmp_path.rglob("*.parquet"))


def test_explicit_source_and_opt_out_override_the_builtin_default(cli, monkeypatch):
    from nautilus_backtest.protocol import UserError

    monkeypatch.setenv("FINCEPT_NAUTILUS_DEFAULT_SOURCE", "")
    with pytest.raises(UserError) as exc:
        cli.execute(["ingest_data"], json.dumps(HISTORY))
    assert exc.value.code == "invalid_data"
    synthetic = {"source": "synthetic_bars", "symbol": "SPY", "prices": ["100", "101"]}
    assert cli.execute(["--mcp", "validate_strategy"], json.dumps({
        "strategy": STRATEGY, "data": synthetic,
    })) == {"valid": True}
