"""Exercise snapshot capture and deterministic replay through the JSON CLI."""

import hashlib
from pathlib import Path

from test_cli import invoke


START = 1_700_000_000_000_000_000
MINUTE = 60_000_000_000
HEADER = "ts_event,open,high,low,close,volume\n"
STRATEGY = Path(__file__).with_name("schedule_strategy.py")
ARTIFACTS = ("manifest.json", "fills.json", "equity_curve.json", "metrics.json")


def write_bars(path, prices):
    path.write_text(HEADER + "".join(
        f"{START + index * MINUTE},{p},{p},{p},{p},1000\n"
        for index, p in enumerate(prices)
    ), encoding="utf-8")


def run_request(path, *, end_ns, orders=None):
    return {
        "data": {"path": str(path), "symbol": "SPY", "start_ns": START, "end_ns": end_ns},
        "strategy": {"path": str(STRATEGY), "parameters": {"orders": orders or {"1": 10, "2": -10}}},
        "config": {"starting_cash": "10000", "fixed_fee": "1.25", "seed": 27},
    }


def report_path(home, run_id):
    return home / "script-data" / "nautilus_backtest" / "runs" / run_id


def test_replay_after_append_outside_window_is_byte_identical(tmp_path):
    bars = tmp_path / "bars.csv"
    write_bars(bars, [100, 105, 110])
    request = run_request(bars, end_ns=START + 3 * MINUTE)
    original = invoke(tmp_path, "run_backtest", request)
    report = invoke(tmp_path, "get_run_report", {"run_id": original["run_id"]})
    manifest = report["manifest"]
    assert manifest["data_source"] == "local_file"
    assert manifest["granularity"] == "1m"
    assert manifest["nautilus_version"] == "2.0.0rc10"
    assert manifest["config"] == {"starting_cash": "10000.00", "fixed_fee": "1.25", "seed": 27}
    assert manifest["strategy_hash"] == hashlib.sha256(STRATEGY.read_bytes()).hexdigest()
    assert len(manifest["data_snapshot_hash"]) == 64
    assert manifest["data_row_count"] == 3
    assert manifest["data"]["end_ns"] == START + 3 * MINUTE
    assert original["metrics"]["net_pnl"] == "47.50"

    # Equivalent CSV spellings and one new bar exactly at the exclusive end.
    write_bars(bars, ["100.00", "105.0", 110, 120])
    replayed = invoke(tmp_path, "replay", {"run_id": original["run_id"]})
    assert replayed["run_id"] != original["run_id"]
    for name in ARTIFACTS:
        assert (report_path(tmp_path, replayed["run_id"]) / name).read_bytes() == (
            report_path(tmp_path, original["run_id"]) / name
        ).read_bytes()


def test_replay_keeps_original_end_when_initial_request_has_no_end(tmp_path):
    bars = tmp_path / "bars.csv"
    write_bars(bars, [100, 105])
    request = run_request(bars, end_ns=None)
    del request["data"]["end_ns"]
    original = invoke(tmp_path, "run_backtest", request)
    write_bars(bars, [100, 105, 125])
    replayed = invoke(tmp_path, "replay", {"run_id": original["run_id"]})
    assert replayed["metrics"] == original["metrics"]
    assert (report_path(tmp_path, original["run_id"]) / "manifest.json").read_bytes() == (
        report_path(tmp_path, replayed["run_id"]) / "manifest.json"
    ).read_bytes()


def test_replay_rejects_changed_or_empty_snapshot_without_publishing(tmp_path):
    bars = tmp_path / "bars.csv"
    write_bars(bars, [100, 105, 110])
    request = run_request(bars, end_ns=START + 3 * MINUTE)
    original = invoke(tmp_path, "run_backtest", request)
    for changed in ([100, 107, 110], []):
        write_bars(bars, changed)
        result = invoke(tmp_path, "replay", {"run_id": original["run_id"]}, expected=2)
        assert result["code"] == "data_snapshot_mismatch"
        assert list(report_path(tmp_path, original["run_id"]).parent.iterdir()) == [
            report_path(tmp_path, original["run_id"])
        ]


def test_replay_checks_strategy_source_even_if_results_would_be_identical(tmp_path):
    bars = tmp_path / "bars.csv"
    write_bars(bars, [100, 105])
    strategy = tmp_path / "strategy.py"
    source = STRATEGY.read_text(encoding="utf-8")
    strategy.write_text(source, encoding="utf-8")
    request = run_request(bars, end_ns=START + 2 * MINUTE)
    request["strategy"]["path"] = str(strategy)
    original = invoke(tmp_path, "run_backtest", request)

    strategy.write_text(source + "\n# Revised strategy version\n", encoding="utf-8")
    result = invoke(tmp_path, "replay", {"run_id": original["run_id"]}, expected=2)
    assert result["code"] == "strategy_hash_mismatch"


def test_perturbing_or_removing_future_bars_preserves_pre_cut_fills_and_positions(tmp_path):
    bars = tmp_path / "bars.csv"
    cut = START + 2 * MINUTE
    request = run_request(bars, end_ns=START + 5 * MINUTE)
    request["strategy"] = {"path": str(Path(__file__).with_name("causal_strategy.py"))}
    reports = []
    for prices in ([100, 105, 107, 125, 130], [100, 105, 107, 99, 98], [100, 105, 107]):
        write_bars(bars, prices)
        summary = invoke(tmp_path, "run_backtest", request)
        reports.append(invoke(tmp_path, "get_run_report", {"run_id": summary["run_id"]}))

    def prefix(report, key):
        return [row for row in report[key] if row["ts_event"] <= cut]

    original, perturbed, truncated = reports
    fill_prefix = prefix(original, "fills")
    curve_prefix = prefix(original, "equity_curve")
    assert len(fill_prefix) == 1
    assert fill_prefix[0]["side"] == "BUY"
    assert fill_prefix[0]["quantity"] == "16"   # First random.randint(1, 20) at seed 27.
    assert [row["position_qty"] for row in curve_prefix] == ["16"] * 3
    assert len({report["manifest"]["data_snapshot_hash"] for report in reports}) == 3
    for variant in (perturbed, truncated):
        assert prefix(variant, "fills") == fill_prefix
        assert prefix(variant, "equity_curve") == curve_prefix
    assert original["fills"][-1]["side"] == "SELL"
    assert original["equity_curve"][-1]["position_qty"] == "0"
    assert perturbed["equity_curve"][-1]["position_qty"] == "16"


def test_replay_refuses_to_publish_if_saved_record_bytes_differ(tmp_path):
    bars = tmp_path / "bars.csv"
    write_bars(bars, [100, 105])
    original = invoke(tmp_path, "run_backtest", run_request(bars, end_ns=START + 2 * MINUTE))
    directory = report_path(tmp_path, original["run_id"])
    # A record edited outside the CLI cannot pass the byte-for-byte check.
    metrics = directory / "metrics.json"
    metrics.write_bytes(metrics.read_bytes() + b"\n")
    result = invoke(tmp_path, "replay", {"run_id": original["run_id"]}, expected=2)
    assert result["code"] == "replay_result_mismatch"
    assert "metrics.json" in result["error"]
    assert list(directory.parent.iterdir()) == [directory]
