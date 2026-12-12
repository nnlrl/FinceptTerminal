"""Behavior at the Nautilus JSON command boundary."""

from pathlib import Path

from test_cli import invoke


SYNTHETIC = {
    "source": "synthetic_bars",
    "symbol": "SPY",
    "prices": ["100.00", "105.00", "112.00"],
}
VALID = """
def make_strategy(context, parameters):
    return None
"""


def test_validate_reports_syntax_location(tmp_path):
    result = invoke(tmp_path, "validate_strategy", {
        "strategy": {"source": "def make_strategy(context, parameters)\n    pass\n"},
    }, expected=2)
    assert result["code"] == "invalid_strategy"
    assert result["details"]["diagnostics"][0]["line"] == 1
    assert result["details"]["diagnostics"][0]["kind"] == "syntax"


WATCHDOG = """
def make_strategy(context, parameters):
    import time
    print("started slow strategy", flush=True)
    time.sleep(30)
"""
MEMORY_LIMIT = """
def make_strategy(context, parameters):
    print("started memory allocation", flush=True)
    return bytearray(640 * 1024 * 1024)
"""


def backtest(home, source, *, expected=2, parameters=None, mcp=False):
    return invoke(home, "run_backtest", {
        "strategy": {"source": source, "parameters": parameters or {}},
        "data": SYNTHETIC,
    }, expected=expected, mcp=mcp)


def test_validation_accepts_shared_strategy_without_importing_it(tmp_path):
    import_marker = tmp_path / "strategy_imported"
    source = (
        f"open({str(import_marker)!r}, 'w').close()\n"
        "REQUIRES_DATA = {'instrument_ids': ['SPY.SIM'], 'columns': ['close']}\n"
        + Path(__file__).with_name("schedule_strategy.py").read_text(encoding="utf-8")
    )
    result = invoke(tmp_path, "validate_strategy", {"strategy": {"source": source}, "data": SYNTHETIC})
    assert result == {"valid": True}
    assert not import_marker.exists()


def test_validation_reports_required_factory_and_backtest_import(tmp_path):
    result = invoke(tmp_path, "validate_strategy", {
        "strategy": {"source": "from nautilus_trader import backtest\n"},
    }, expected=2)
    assert [(item["kind"], item["line"]) for item in result["details"]["diagnostics"]] == [
        ("interface", 1), ("backtest_only", 1),
    ]


def test_validation_reports_missing_market_data_references(tmp_path):
    source = """REQUIRES_DATA = {'columns': ['bid'], 'instrument_ids': ['QQQ.SIM']}

class Example:
    def on_bar(self, bar):
        return bar.bid_price

def make_strategy(context, parameters):
    return Example()
"""
    result = invoke(tmp_path, "validate_strategy", {
        "strategy": {"source": source}, "data": SYNTHETIC,
    }, expected=2)
    assert result["code"] == "invalid_strategy"
    diagnostics = result["details"]["diagnostics"]
    assert [(item["kind"], item["line"], item["column"]) for item in diagnostics] == [
        ("data_reference", 1, 1), ("data_reference", 5, 16),
    ]
    assert "QQQ.SIM" in diagnostics[0]["message"]
    assert "bid_price" in diagnostics[1]["message"]


def test_mcp_rejects_strategy_and_market_data_paths(tmp_path):
    strategy_path = tmp_path / "strategy.py"
    strategy_path.write_text(VALID, encoding="utf-8")
    bars_path = tmp_path / "bars.csv"
    bars_path.write_text("ts_event,open,high,low,close,volume\n", encoding="utf-8")
    for command in ("run_backtest", "validate_strategy"):
        strategy_error = invoke(tmp_path, command, {
            "strategy": {"path": str(strategy_path)}, "data": SYNTHETIC,
        }, mcp=True, expected=2)
        assert strategy_error["code"] == "invalid_strategy"
        data_error = invoke(tmp_path, command, {
            "strategy": {"source": VALID}, "data": {"source": "local_file", "path": str(bars_path), "symbol": "SPY"},
        }, mcp=True, expected=2)
        assert data_error["code"] == "invalid_data"
    commands = {item["name"]: item for item in invoke(tmp_path, "describe", {}, mcp=True)["commands"]}
    assert "path" not in commands["run_backtest"]["inputSchema"]["properties"]["strategy"]["properties"]


def test_run_fails_closed_before_strategy_import_when_image_is_unavailable(tmp_path, monkeypatch):
    monkeypatch.setenv("FINCEPT_NAUTILUS_SANDBOX_IMAGE_ID", "sha256:" + "0" * 64)
    import_marker = tmp_path / "strategy_imported"
    result = backtest(tmp_path, f"open({str(import_marker)!r}, 'w').close()\n" + VALID)
    assert result["code"] == "sandbox_unavailable"
    assert not import_marker.exists()


def test_sandbox_denies_network_and_data_writes(tmp_path):
    network = backtest(tmp_path, """
def make_strategy(context, parameters):
    import socket
    socket.create_connection(("192.0.2.1", 443), timeout=1)
""")
    assert network["code"] == "strategy_network_denied"
    assert "Network is unreachable" in network["details"]["output"]
    filesystem = backtest(tmp_path, """
def make_strategy(context, parameters):
    open("/inputs/market.jsonl", "a").close()
""")
    assert filesystem["code"] == "strategy_data_write_denied"
    assert "Read-only file system" in filesystem["details"]["output"]


def test_sandbox_reports_the_wall_clock_limit(tmp_path, monkeypatch):
    monkeypatch.setenv("FINCEPT_NAUTILUS_SANDBOX_TIMEOUT_SECONDS", "5")
    result = backtest(tmp_path, WATCHDOG)
    assert result["code"] == "strategy_timeout"
    assert "started slow strategy" in result["details"]["output"]


def test_sandbox_reports_memory_limits_from_runtime_evidence(tmp_path):
    result = backtest(tmp_path, MEMORY_LIMIT)
    assert result["code"] == "strategy_memory_limit"
    assert "started memory allocation" in result["details"]["output"]


def test_a_worker_crash_does_not_poison_the_next_run(tmp_path):
    failed = backtest(tmp_path, """
def make_strategy(context, parameters):
    import os
    print("exiting from strategy", flush=True)
    os._exit(23)
""")
    assert failed["code"] == "strategy_crashed"
    assert "exiting from strategy" in failed["details"]["output"]
    valid_source = Path(__file__).with_name("schedule_strategy.py").read_text(encoding="utf-8")
    next_run = backtest(tmp_path, valid_source, expected=0, parameters={"orders": {"1": 10}}, mcp=True)
    assert next_run["metrics"]["ending_equity"] == "10120.00"


def test_validation_checks_trade_fields_and_accepts_alternative_event_handlers(tmp_path):
    source = """
from nautilus_trader.trading import Strategy

class Mixed(Strategy):
    def on_bar(self, bar):
        return bar.close

    def on_trade(self, trade):
        return trade.price

def make_strategy(context, parameters):
    return Mixed()
"""
    request = {"strategy": {"source": source}, "data": {
        "source": "synthetic_bars", "symbol": "SPY", "prices": ["100.00"],
    }}
    assert invoke(tmp_path, "validate_strategy", request, mcp=True) == {"valid": True}
    request["strategy"]["source"] = source.replace("trade.price", "trade.close")
    failure = invoke(tmp_path, "validate_strategy", request, mcp=True, expected=2)
    assert failure["code"] == "invalid_strategy"
    diagnostic, = failure["details"]["diagnostics"]
    assert diagnostic == {"kind": "data_reference", "line": 9, "column": 16,
                          "message": "on_trade has no event field 'close'."}
