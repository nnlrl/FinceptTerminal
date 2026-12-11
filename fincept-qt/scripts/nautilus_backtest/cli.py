"""Run Fincept's Nautilus backtest commands over JSON stdin/stdout."""

from contextlib import redirect_stdout
import json
import math
from pathlib import Path
import sys
import traceback

if not __package__:
    # Match PythonRunner's module invocation when launched directly from a shell.
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

from nautilus_backtest import commands
from nautilus_backtest.protocol import UserError, discover_commands


def reject_constant(value):
    raise ValueError(f"{value} is not valid JSON")


def parse_float(value: str) -> float:
    result = float(value)
    if not math.isfinite(result):
        raise ValueError("JSON number is out of range")
    return result


def execute(args: list[str], payload: str) -> dict:
    if len(args) != 1:
        raise UserError("invalid_command", "Specify one command. Run describe to see the available commands.")
    command_name = args[0]
    try:
        request = json.loads(payload, parse_constant=reject_constant, parse_float=parse_float)
    except (ValueError, RecursionError) as exc:
        raise UserError("invalid_json", "Send one JSON object on stdin.") from exc
    if not isinstance(request, dict):
        raise UserError("invalid_request", "The request must be a JSON object.")

    catalog = discover_commands(commands)
    if command_name not in catalog:
        raise UserError("invalid_command", f"Unknown command: {command_name}")
    return catalog[command_name].run(request)


def main() -> int:
    try:
        with redirect_stdout(sys.stderr):
            output = json.dumps(execute(sys.argv[1:], sys.stdin.read()), allow_nan=False)
    except UserError as exc:
        print(json.dumps({"error": str(exc), "code": exc.code}))
        return 2
    except Exception:
        traceback.print_exc(file=sys.stderr)
        print(json.dumps({"error": "Nautilus backtest command failed. See stderr.", "code": "internal_error"}))
        return 1
    print(output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
