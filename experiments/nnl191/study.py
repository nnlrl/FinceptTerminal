#!/usr/bin/env python3
"""Build masked trial prompts, call the backtest tools, and score the frozen tapes."""

import argparse
from decimal import Decimal
from hashlib import sha256
import json
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile

from declarative import compile_spec


HERE = Path(__file__).resolve().parent
DEFAULT_CLI = HERE.parent.parent / "fincept-qt/scripts/nautilus_backtest/cli.py"
TOOLS = ("validate_strategy", "run_backtest", "get_run_report")
ARMS = ("native", "json")
CONFIG = {"starting_cash": "10000.00", "fixed_fee": "1.00", "seed": 0}
EPOCH = 1_700_000_000_000_000_000
MINUTE = 60_000_000_000


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def trial_packet(case, arm, trial_dir):
    prefix = shlex.join([sys.executable, str(Path(__file__).resolve()), "call",
                         case, arm, str(trial_dir.resolve())])
    common = (HERE / "interface-common.md").read_text().replace("{prefix}", prefix)
    interface = (HERE / f"interface-{arm}.md").read_text()
    print(f"# Strategy request\n\n{read_json(HERE / 'tasks.json')[case]}\n\n{common}\n{interface}")


def request(command, data_root, fixture=None, source=None, run_id=None):
    """Invoke the actual Fincept CLI with the same transport checks as C++ MCP."""
    data = None if fixture is None else {
        "source": "synthetic_bars", "symbol": "ACME", "prices": fixture["prices"],
    }
    if command == "get_run_report":
        payload = {"run_id": run_id}
    else:
        payload = {"strategy": {"source": source}, "data": data}
        if command == "run_backtest":
            payload["config"] = CONFIG
    cli = Path(os.environ.get("NNL191_CLI", DEFAULT_CLI)).expanduser().resolve()
    env = dict(os.environ, FINCEPT_DATA_DIR=str(data_root.resolve()))
    try:
        completed = subprocess.run(
            [sys.executable, str(cli), "--mcp", command], env=env,
            input=json.dumps(payload), text=True, capture_output=True, timeout=60,
        )
        response = json.loads(completed.stdout)
        if not isinstance(response, dict):
            raise ValueError("expected a JSON object")
        return completed.returncode, response
    except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
        return 1, {"code": "study_cli_error", "error": str(exc)}


def submission(path, arm):
    raw = path.read_bytes()
    digest = sha256(raw).hexdigest()
    return digest, source_text(raw, arm)


def source_text(raw, arm):
    source = raw.decode("utf-8")
    return compile_spec(source) if arm == "json" else source


def trial_call(args):
    directory = args.trial_dir.resolve()
    directory.mkdir(parents=True, exist_ok=True)
    log = directory / "calls.jsonl"
    trial_id = {"case": args.case, "arm": args.arm}
    if log.exists():
        first = json.loads(log.read_text().splitlines()[0])
        if first["trial"] != trial_id:
            raise ValueError("trial directory can only be used for one case and arm")

    event = {"trial": trial_id, "tool": args.tool}
    if args.tool == "get_run_report":
        event["requested_run_id"] = args.argument
        code, response = request(args.tool, directory / "data", run_id=args.argument)
    else:
        try:
            raw = Path(args.argument).read_bytes()
            event["argument_sha256"] = sha256(raw).hexdigest()
            source = source_text(raw, args.arm)
            fixture = read_json(HERE / "fixtures.json")[args.case][0]
            code, response = request(args.tool, directory / "data", fixture=fixture, source=source)
        except (ValueError, OSError, RecursionError) as exc:
            code, response = 2, {"code": "invalid_submission", "error": str(exc)}

    event["status"] = code
    if code:
        event["error"] = response
    elif "run_id" in response:
        event["run_id"] = response["run_id"]
    with log.open("a", encoding="utf-8") as stream:
        stream.write(json.dumps(event) + "\n")
    print(json.dumps(response))
    return code


def money(value):
    return f"{value:.2f}"


def expected_report(fixture):
    orders = dict(fixture["orders"])
    cash, position = Decimal(CONFIG["starting_cash"]), 0
    fills, curve = [], []
    fee = Decimal(CONFIG["fixed_fee"])
    for index, close in enumerate(map(Decimal, fixture["prices"]), 1):
        timestamp = EPOCH + (index - 1) * MINUTE
        order = orders.get(index, 0)
        if order:
            fills.append({
                "ts_event": timestamp, "instrument_id": "ACME.SIM",
                "side": "BUY" if order > 0 else "SELL", "quantity": str(abs(order)),
                "price": money(close), "commission": money(fee),
            })
            cash -= order * close + fee
            position += order
        equity = cash + position * close
        curve.append({"ts_event": timestamp, "cash": money(cash), "position_qty": str(position),
                      "equity": money(equity)})
    return {"fills": fills, "equity_curve": curve, "metrics": {
        "starting_cash": CONFIG["starting_cash"], "ending_equity": money(equity),
        "net_pnl": money(equity - Decimal(CONFIG["starting_cash"])),
        "total_fees": money(len(fills) * fee), "fill_count": len(fills), "currency": "USD",
    }}


def compare_report(actual, fixture):
    expected = expected_report(fixture)
    differences = []
    for key in ("fills", "equity_curve"):
        if expected[key] != actual.get(key):
            differences.append({"section": key, "expected": expected[key], "observed": actual.get(key)})
    for key, value in expected["metrics"].items():
        if value != actual.get("metrics", {}).get(key):
            differences.append({"section": f"metrics.{key}", "expected": value,
                                "observed": actual.get("metrics", {}).get(key)})
    return differences


def first_attempt(events):
    first_three = events[:len(TOOLS)]
    if [event["tool"] for event in first_three] != list(TOOLS):
        return False
    validation, run, report = first_three
    return (all(event["status"] == 0 for event in first_three)
            and validation["argument_sha256"] == run["argument_sha256"]
            and run["run_id"] == report["run_id"])


def score_artifact(source, fixtures):
    results = []
    with tempfile.TemporaryDirectory(prefix="nnl191-score-") as temp:
        root = Path(temp)
        for fixture in fixtures:
            outcome = {"fixture_id": fixture["id"]}
            results.append(outcome)
            for tool in TOOLS:
                run_id = outcome.get("run_id")
                code, response = request(tool, root, fixture, source, run_id)
                if code:
                    outcome.update({"correct": False, "failed_at": tool, "error": response})
                    break
                if tool == "run_backtest":
                    outcome["run_id"] = response["run_id"]
                if tool == "get_run_report":
                    diffs = compare_report(response, fixture)
                    outcome.update({"correct": not diffs, "differences": diffs})
    return results


def score(args):
    log_path = args.trial_dir / "calls.jsonl"
    events = [json.loads(line) for line in log_path.read_text().splitlines()] if log_path.exists() else []
    trial_id = {"case": args.case, "arm": args.arm}
    if any(event["trial"] != trial_id for event in events):
        raise ValueError("call log does not match the case and arm")

    result = {
        "trial": trial_id,
        "tool_calls": events,
        "one_shot_success": first_attempt(events),
        "workflow_completed_with_final_artifact": False,
        "artifact_sha256": None,
        "correct_all_fixtures": False,
        "fixtures": [],
    }
    try:
        digest, source = submission(args.artifact, args.arm)
    except (ValueError, OSError, RecursionError) as exc:
        result["artifact_error"] = str(exc)
        print(json.dumps(result, indent=2))
        return

    result["artifact_sha256"] = digest
    validations = set()
    runs = set()
    for event in events:
        if event["status"] != 0:
            continue
        if event["tool"] == "validate_strategy":
            validations.add(event["argument_sha256"])
        elif event["tool"] == "run_backtest" and event["argument_sha256"] == digest:
            if digest in validations:
                runs.add(event["run_id"])
        elif event["tool"] == "get_run_report" and event["run_id"] in runs:
            result["workflow_completed_with_final_artifact"] = True

    fixtures = read_json(HERE / "fixtures.json")[args.case]
    result["fixtures"] = score_artifact(source, fixtures)
    result["correct_all_fixtures"] = all(item["correct"] for item in result["fixtures"])
    print(json.dumps(result, indent=2))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    task_ids = read_json(HERE / "tasks.json").keys()
    for name in ("packet", "call", "score"):
        command = commands.add_parser(name)
        command.add_argument("case", choices=task_ids)
        command.add_argument("arm", choices=ARMS)
        command.add_argument("trial_dir", type=Path)
        if name == "call":
            command.add_argument("tool", choices=TOOLS)
            command.add_argument("argument")
        if name == "score":
            command.add_argument("artifact", type=Path)

    args = parser.parse_args()
    if args.command == "packet":
        trial_packet(args.case, args.arm, args.trial_dir)
    elif args.command == "call":
        return trial_call(args)
    else:
        score(args)
    return 0


if __name__ == "__main__":
    sys.exit(main())
