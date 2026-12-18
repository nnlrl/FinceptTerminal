"""Verify runtime limits and execute one staged Nautilus backtest."""

from contextlib import redirect_stdout
from decimal import Decimal
from importlib.metadata import version
import errno
import json
import os
from pathlib import Path
import random
import socket
import sys
import traceback

from .protocol import UserError
from .sandbox_settings import MEMORY_BYTES, PID_LIMIT

INPUTS = Path("/inputs")


def check_containment() -> None:
    cgroup = Path("/sys/fs/cgroup")
    required = {"memory.max": MEMORY_BYTES, "memory.swap.max": 0, "pids.max": PID_LIMIT}
    for name, limit in required.items():
        if (cgroup / name).read_text().strip() != str(limit):
            raise RuntimeError(f"Missing container limit {name}.")
    proc_status = dict(line.split(":", 1) for line in Path("/proc/self/status").read_text().splitlines())
    if (os.getuid() != 65534 or int(proc_status["CapEff"], 16) != 0
            or proc_status["NoNewPrivs"].strip() != "1" or proc_status["Seccomp"].strip() != "2"):
        raise RuntimeError("Missing container privilege restrictions.")
    for path in (Path("/"), INPUTS, Path("/worker")):
        if not os.statvfs(path).f_flag & os.ST_RDONLY:
            raise RuntimeError(f"Expected read-only mount at {path}.")
    for _, interface in socket.if_nameindex():
        if interface != "lo" and int((Path("/sys/class/net") / interface / "flags").read_text(), 16) & 1:
            raise RuntimeError("Unexpected active network interface.")


def crash_details(exc: BaseException) -> tuple[str, str]:
    current = exc
    visited = set()
    while current is not None and id(current) not in visited:
        visited.add(id(current))
        if isinstance(current, UserError):
            return current.code, str(current)
        if isinstance(current, MemoryError):
            return "strategy_memory_limit", "The strategy failed to allocate memory."
        if isinstance(current, OSError):
            if current.errno == errno.EROFS:
                return "strategy_data_write_denied", "The strategy attempted to write to a read-only filesystem."
            if (isinstance(current, socket.gaierror)
                    or current.errno in {errno.ENETUNREACH, errno.EHOSTUNREACH, errno.ECONNREFUSED}):
                return "strategy_network_denied", "A strategy network operation failed in the offline container."
        current = current.__cause__ or current.__context__
    return "strategy_crashed", "The strategy raised an unhandled error."


def read_inputs():
    from nautilus_trader.model import BarType, Equity

    request = json.loads((INPUTS / "request.json").read_bytes())
    if sys.version_info[:2] != (3, 13) or version("nautilus_trader") != request["nautilus_version"]:
        raise RuntimeError("The container does not have the pinned Nautilus runtime.")
    bar_type = BarType.from_str(request["bar_type"]) if request["bar_type"] else None
    return request, Equity.from_dict(request["instrument"]), bar_type


def read_market_events(bar_type):
    from nautilus_trader.model import Bar, TradeTick

    decode_event = (TradeTick if bar_type is None else Bar).from_dict
    with (INPUTS / "market.jsonl").open(encoding="utf-8") as stream:
        for line in stream:
            yield decode_event(json.loads(line))


def execute() -> dict:
    try:
        check_containment()
        request, instrument, bar_type = read_inputs()
        from .engine import run_engine
        from .strategy import StrategyContext, load_strategy
    except MemoryError:
        return {"code": "strategy_memory_limit", "error": "The container could not allocate memory."}
    except Exception:
        traceback.print_exc(file=sys.stderr)
        return {"code": "sandbox_unavailable", "error": "The container failed its sandbox or runtime checks."}

    try:
        random.seed(request["seed"])
        # The Nautilus wheel currently has no NumPy dependency. Seed it if present.
        try:
            import numpy
        except ModuleNotFoundError as exc:
            if exc.name != "numpy":
                raise
        else:
            numpy.random.seed(request["seed"])

        context = StrategyContext(instrument, bar_type, request["seed"])
        strategy = load_strategy(INPUTS / "strategy.py", context, request["parameters"])
        record = run_engine(
            context, strategy, lambda: read_market_events(bar_type),
            Decimal(request["starting_cash"]), Decimal(request["fixed_fee"]),
            legacy_equity_timestamps=request["legacy_equity_timestamps"],
        )
        return {"record": record}
    except BaseException as exc:
        traceback.print_exc(file=sys.stderr)
        code, message = crash_details(exc)
        return {"code": code, "error": message}


def main() -> int:
    with redirect_stdout(sys.stderr):
        output = json.dumps(execute(), allow_nan=False)
    print(output, flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
