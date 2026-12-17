"""Drive the offline backtest through the same JSON CLI used by the terminal."""

import json
import os
from pathlib import Path
import subprocess
import sys

import pytest


SCRIPTS = Path(__file__).resolve().parents[3] / "scripts"
CLI = SCRIPTS / "nautilus_backtest" / "cli.py"


def invoke(home, command, request, *, cli=CLI, expected=0, mcp=False):
    result = subprocess.run(
        [sys.executable, "-B", str(cli), *(["--mcp"] if mcp else []), command],
        input=json.dumps(request),
        capture_output=True,
        text=True,
        timeout=75,
        env={**os.environ, "FINCEPT_DATA_DIR": str(home)},
        check=False,
    )
    assert result.returncode == expected, result.stderr + result.stdout
    return json.loads(result.stdout)


def run_report(tmp_path, orders, fixed_fee):
    bars = tmp_path / "bars.csv"
    bars.write_text(
        "ts_event,open,high,low,close,volume\n"
        "1700000000000000000,100,100,100,100,1000\n"
        "1700000060000000000,105,105,105,105,1000\n"
        "1700000120000000000,112,112,112,112,1000\n"
        "1700000180000000000,110,110,110,110,1000\n",
        encoding="utf-8",
    )
    request = {
        "data": {"path": str(bars), "symbol": "SPY"},
        "strategy": {
            "path": str(Path(__file__).with_name("schedule_strategy.py")),
            "parameters": {"orders": orders},
        },
        "config": {"starting_cash": "10000.00", "fixed_fee": fixed_fee},
    }
    summary = invoke(tmp_path, "run_backtest", request)
    report = invoke(tmp_path, "get_run_report", {"run_id": summary["run_id"]})
    assert summary["metrics"] == report["metrics"]
    return report


def fill_values(report):
    return [(f["side"], f["quantity"], f["price"], f["commission"]) for f in report["fills"]]


def test_buy_and_hold_marks_open_position_after_every_bar(tmp_path):
    report = run_report(tmp_path, {"1": 10}, "0.00")
    assert fill_values(report) == [("BUY", "10", "100.00", "0.00")]
    assert [row["equity"] for row in report["equity_curve"]] == [
        "10000.00", "10050.00", "10120.00", "10100.00",
    ]
    assert report["metrics"]["net_pnl"] == "100.00"
    assert report["manifest"]["data_source"] == "local_file"


def test_round_trip_includes_no_unrealized_profit_after_exit(tmp_path):
    report = run_report(tmp_path, {"1": 10, "3": -10}, "0.00")
    assert fill_values(report) == [
        ("BUY", "10", "100.00", "0.00"),
        ("SELL", "10", "112.00", "0.00"),
    ]
    assert [row["equity"] for row in report["equity_curve"]] == [
        "10000.00", "10050.00", "10120.00", "10120.00",
    ]
    assert report["metrics"]["net_pnl"] == "120.00"


def test_fixed_fee_charged_on_each_side_of_two_round_trips(tmp_path):
    report = run_report(tmp_path, {"1": 10, "2": -10, "3": 5, "4": -5}, "1.25")
    assert fill_values(report) == [
        ("BUY", "10", "100.00", "1.25"),
        ("SELL", "10", "105.00", "1.25"),
        ("BUY", "5", "112.00", "1.25"),
        ("SELL", "5", "110.00", "1.25"),
    ]
    assert report["metrics"]["total_fees"] == "5.00"
    assert report["metrics"]["net_pnl"] == "35.00"
    assert report["equity_curve"][-1]["position_qty"] == "0"


def test_describe_discovers_a_new_command_module_and_its_schema(tmp_path):
    from shutil import copy2, copytree

    package = tmp_path / "nautilus_backtest"
    copytree(CLI.parent, package)
    copy2(SCRIPTS / "fincept_paths.py", tmp_path)
    (package / "commands" / "fixture_command.py").write_text(
        "from ..protocol import Command, object_schema\n"
        "COMMAND = Command('Echo a test value.', "
        "object_schema({'value': {'type': 'string'}}, ('value',)), lambda request: request)\n",
        encoding="utf-8",
    )
    cli = package / "cli.py"
    definitions = invoke(tmp_path, "describe", {}, cli=cli)["commands"]
    by_name = {definition["name"]: definition for definition in definitions}
    assert by_name["fixture_command"] == {
        "name": "fixture_command",
        "description": "Echo a test value.",
        "inputSchema": {
            "type": "object",
            "properties": {"value": {"type": "string"}},
            "required": ["value"],
            "additionalProperties": False,
        },
        "exposure": "mcp",
    }
    assert set(by_name) >= {"describe", "run_backtest", "get_run_report"}
    assert by_name["run_backtest"]["exposure"] == "mcp"
    assert invoke(tmp_path, "fixture_command", {"value": "ok"}, cli=cli) == {"value": "ok"}


def test_describe_advertises_signed_64_bit_nanosecond_limits_for_mcp(tmp_path):
    schemas = {
        command["name"]: command["inputSchema"]["properties"]
        for command in invoke(tmp_path, "describe", {}, mcp=True)["commands"]
    }
    largest_signed_int = 9_223_372_036_854_775_807
    for mode in ("holdout", "walk_forward"):
        for field in schemas["run_backtest"][mode]["properties"].values():
            assert field["maximum"] == largest_signed_int
    for boundary in ("start_ns", "end_ns"):
        integer_schema = next(
            field for field in schemas["ingest_data"][boundary]["anyOf"] if field["type"] == "integer"
        )
        assert integer_schema["maximum"] == largest_signed_int


def test_cli_returns_json_for_user_and_internal_errors(tmp_path):
    bad_id = invoke(tmp_path, "get_run_report", {"run_id": "../escape"}, expected=2)
    assert bad_id["code"] == "invalid_run_id"
    missing = invoke(tmp_path, "get_run_report", {"run_id": "a" * 32}, expected=2)
    assert missing["code"] == "run_not_found"
    damaged = tmp_path / "script-data" / "nautilus_backtest" / "runs" / ("a" * 32)
    damaged.mkdir(parents=True)
    (damaged / "manifest.json").write_text("broken", encoding="utf-8")
    failure = invoke(tmp_path, "get_run_report", {"run_id": "a" * 32}, expected=1)
    assert failure["code"] == "internal_error"


def test_mcp_report_pages_deliver_every_saved_row(tmp_path):
    report = run_report(tmp_path, {"1": 10, "3": -10}, "1.25")
    request = {"run_id": report["run_id"]}
    index = invoke(tmp_path, "get_run_report", request, mcp=True)
    assert index == {"run_id": report["run_id"], "fill_count": 2, "equity_row_count": 4}
    for section in ("manifest", "metrics"):
        value = invoke(tmp_path, "get_run_report", {**request, "section": section}, mcp=True)
        assert value[section] == report[section]
    for section in ("fills", "equity_curve"):
        rows = []
        offset = 0
        while offset is not None:
            page = invoke(tmp_path, "get_run_report", {
                **request, "section": section, "offset": offset, "limit": 1,
            }, mcp=True)
            assert page["offset"] == offset
            assert page["total"] == len(report[section])
            rows.extend(page[section])
            offset = page["next_offset"]
        assert rows == report[section]
    invalid = invoke(tmp_path, "get_run_report", {
        **request, "section": "fills", "offset": -1,
    }, mcp=True, expected=2)
    assert invalid["code"] == "invalid_request"
