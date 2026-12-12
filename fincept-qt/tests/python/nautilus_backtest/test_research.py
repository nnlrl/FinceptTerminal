"""Exercise the research and chronological validation JSON contracts."""

from concurrent.futures import ThreadPoolExecutor

import pytest

from test_cli import invoke
from test_replay import HEADER, MINUTE, START, STRATEGY, run_request, write_bars


def test_research_can_be_created_and_reopened_through_cli_and_mcp(tmp_path):
    research = invoke(tmp_path, "create_research", {"name": "SPY threshold"}, mcp=True)
    assert research["name"] == "SPY threshold"
    assert research["attempt_count"] == 0
    assert invoke(tmp_path, "get_research", {"research_id": research["research_id"]}) == research


def test_attempts_deflate_sharpe_and_replay_keeps_original_attempt(tmp_path):
    research_id = invoke(tmp_path, "create_research", {"name": "Repeated tests"})["research_id"]
    bars = tmp_path / "daily.csv"
    bars.write_text(
        HEADER + "".join(
            f"{START + 86_400_000_000_000 * index},{p},{p},{p},{p},1000\n"
            for index, p in enumerate([100, 145, 80, 180, 125, 205])
        ), encoding="utf-8",
    )
    request = {
        "data": {"path": str(bars), "symbol": "SPY", "granularity": "1d"},
        "strategy": {"path": str(STRATEGY), "parameters": {"orders": {"1": 10}}},
        "research_id": research_id,
    }
    with ThreadPoolExecutor(max_workers=3) as executor:
        runs = list(executor.map(lambda _: invoke(tmp_path, "run_backtest", request), range(3)))
    reports = [invoke(tmp_path, "get_run_report", {"run_id": run["run_id"]}) for run in runs]
    reports.sort(key=lambda report: report["manifest"]["research"]["attempt_number"])
    assert [report["manifest"]["research"] for report in reports] == [
        {"research_id": research_id, "attempt_number": number} for number in (1, 2, 3)
    ]
    metrics = [report["metrics"] for report in reports]
    assert {metric["sharpe"] for metric in metrics} == {metrics[0]["sharpe"]}
    # R reference from the six daily marks of 10 shares held at $100.
    assert metrics[0]["sharpe"] == pytest.approx(0.2757209448651822)
    assert [metric["multiple_testing"]["attempt_count"] for metric in metrics] == [1, 2, 3]
    first, second, third = [metric["deflated_sharpe"] for metric in metrics]
    assert first == pytest.approx(0.7290866987537767)
    assert 0 < third < second < first < 1
    replay = invoke(tmp_path, "replay", {"run_id": reports[0]["run_id"]})
    assert replay["metrics"] == metrics[0]
    assert invoke(tmp_path, "get_research", {"research_id": research_id})["attempt_count"] == 3


def test_holdout_keeps_future_rows_out_of_strategy_container(tmp_path):
    split = START + 3 * MINUTE
    end = START + 6 * MINUTE
    bars = tmp_path / "bars.csv"
    write_bars(bars, [100, 101, 102, 123, 126, 130, 999])
    strategy = tmp_path / "partition_strategy.py"
    strategy.write_text(
        STRATEGY.read_text(encoding="utf-8").split("\ndef make_strategy", 1)[0] + """

def make_strategy(context, parameters):
    import json
    with open("/inputs/market.jsonl", encoding="utf-8") as source:
        times = [json.loads(line)["ts_init"] for line in source]
    assert times in [parameters["training_times"], parameters["test_times"]], times
    strategy = ScheduledOrders()
    strategy.context = context
    strategy.orders = {"1": 10}
    return strategy
""", encoding="utf-8",
    )
    request = run_request(bars, end_ns=START + 7 * MINUTE)
    request["strategy"] = {
        "path": str(strategy),
        "parameters": {"training_times": [START + MINUTE * i for i in range(3)],
                       "test_times": [split + MINUTE * i for i in range(3)]},
    }
    request["config"]["fixed_fee"] = "0"
    request["holdout"] = {"start_ns": split, "end_ns": end}
    run = invoke(tmp_path, "run_backtest", request)
    report = invoke(tmp_path, "get_run_report", {"run_id": run["run_id"]})
    metrics = report["metrics"]
    assert metrics["scope"] == "out_of_sample"
    assert metrics["validation"]["in_sample"]["net_pnl"] == "20.00"
    assert metrics["validation"]["out_of_sample"]["net_pnl"] == "70.00"
    assert metrics["multiple_testing"]["status"] == "未计入多重检验"
    assert metrics["sharpe"] is None
    assert metrics["sharpe_unavailable_reason"] == "insufficient_daily_returns"
    assert [row["ts_event"] for row in report["equity_curve"]] == [split + i * MINUTE for i in range(3)]
    assert invoke(tmp_path, "replay", {"run_id": run["run_id"]})["metrics"] == metrics


def test_walk_forward_rolls_training_and_pools_only_test_windows(tmp_path):
    bars = tmp_path / "bars.csv"
    write_bars(bars, [100, 101, 104, 120, 125, 130, 127, 140, 146])
    end = START + 9 * MINUTE
    request = run_request(bars, end_ns=end, orders={"1": 10})
    request["config"]["fixed_fee"] = "0"
    research_id = invoke(tmp_path, "create_research", {"name": "Rolling tests"})["research_id"]
    request["research_id"] = research_id
    request["walk_forward"] = {
        "start_ns": START, "end_ns": end, "train_ns": 3 * MINUTE,
        "test_ns": 2 * MINUTE, "step_ns": 2 * MINUTE,
    }
    run = invoke(tmp_path, "run_backtest", request)
    report = invoke(tmp_path, "get_run_report", {"run_id": run["run_id"]})
    validation = report["metrics"]["validation"]
    windows = validation["windows"]
    assert validation["method"] == "walk_forward"
    assert [window["in_sample_range"]["start_ns"] for window in windows] == [
        START + i * MINUTE for i in (0, 2, 4)
    ]
    assert [window["out_of_sample_range"]["end_ns"] for window in windows] == [
        START + i * MINUTE for i in (5, 7, 9)
    ]
    assert [window["out_of_sample"]["net_pnl"] for window in windows] == ["50.00", "-30.00", "60.00"]
    assert validation["aggregate"]["net_pnl"] == "80.00"
    assert report["metrics"]["ending_equity"] == report["equity_curve"][-1]["equity"] == "10080.00"
    assert [row["ts_event"] for row in report["equity_curve"]] == [START + i * MINUTE for i in range(3, 9)]
    assert len(report["fills"]) == 3
    assert invoke(tmp_path, "replay", {"run_id": run["run_id"]})["metrics"] == report["metrics"]
    assert invoke(tmp_path, "get_research", {"research_id": research_id})["attempt_count"] == 1


def test_isolated_failure_still_counts_as_a_research_attempt(tmp_path):
    research_id = invoke(tmp_path, "create_research", {"name": "Failed attempts"})["research_id"]
    result = invoke(tmp_path, "run_backtest", {
        "data": {"source": "synthetic_bars", "symbol": "SPY", "prices": ["100", "110"]},
        "strategy": {"source": "def make_strategy(context, parameters):\n    raise RuntimeError('fail')\n"},
        "research_id": research_id,
    }, expected=2, mcp=True)
    assert result["code"] == "strategy_crashed"
    assert invoke(tmp_path, "get_research", {"research_id": research_id})["attempt_count"] == 1
