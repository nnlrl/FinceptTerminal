"""Run Fincept's Nautilus backtest commands over JSON stdin/stdout."""

from contextlib import redirect_stdout
from importlib import import_module
import json
import math
from pathlib import Path
import signal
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
    mcp = args[:1] == ["--mcp"]
    if mcp:
        args = args[1:]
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
    command = catalog[command_name]
    if mcp:
        if command_name == "describe":
            from nautilus_backtest.commands.describe import run

            try:
                import_module("nautilus_backtest.engine")
            except (ImportError, OSError) as exc:
                raise UserError("sandbox_unavailable", "The host Nautilus runtime could not be imported.") from exc
            return run(request, mcp=True)
        if command.exposure != "mcp":
            raise UserError("invalid_command", f"Command is not available through MCP: {command_name}")
        if command.mcp_validate is not None:
            command.mcp_validate(request)
        if command.mcp_run is not None:
            return command.mcp_run(request)
    return command.run(request)


def main() -> int:
    try:
        with redirect_stdout(sys.stderr):
            output = json.dumps(execute(sys.argv[1:], sys.stdin.read()), allow_nan=False)
    except UserError as exc:
        error = {"error": str(exc), "code": exc.code}
        if exc.details is not None:
            error["details"] = exc.details
        print(json.dumps(error))
        return 2
    except Exception:
        traceback.print_exc(file=sys.stderr)
        print(json.dumps({"error": "Nautilus backtest command failed. See stderr.", "code": "internal_error"}))
        return 1
    print(output)
    return 0


def terminate(signum: int, _frame) -> None:
    # Unwind subprocess and temporary-directory cleanup. Additional SIGTERM
    # requests must not interrupt a cleanup already in progress.
    signal.signal(signum, signal.SIG_IGN)
    raise SystemExit(128 + signum)


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, terminate)
    raise SystemExit(main())
