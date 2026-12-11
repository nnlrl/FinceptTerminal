"""Publish and read complete backtest records under the terminal's data root."""

import json
from pathlib import Path
import re
import shutil
import tempfile
import uuid

from fincept_paths import atomic_write_text, data_root

from .protocol import UserError


ARTIFACTS = ("manifest", "fills", "equity_curve", "metrics")


def report_root() -> Path:
    return data_root() / "script-data" / "nautilus_backtest" / "runs"


def write_report(record: dict) -> str:
    root = report_root()
    root.mkdir(parents=True, exist_ok=True)
    run_id = uuid.uuid4().hex
    staging = Path(tempfile.mkdtemp(prefix=".report-", dir=root))
    try:
        for key in ARTIFACTS:
            raw = json.dumps(record[key], ensure_ascii=False, allow_nan=False, sort_keys=True, separators=(",", ":"))
            atomic_write_text(staging / f"{key}.json", raw + "\n")
        staging.rename(root / run_id)
    finally:
        shutil.rmtree(staging, ignore_errors=True)
    return run_id


def read_report(run_id: str) -> dict:
    if not isinstance(run_id, str) or not re.fullmatch(r"[a-f0-9]{32}", run_id):
        raise UserError("invalid_run_id", "run_id must be the 32-character identifier returned by run_backtest.")
    directory = report_root() / run_id
    if not directory.is_dir():
        raise UserError("run_not_found", f"No backtest record for {run_id}.")
    return {"run_id": run_id, **{
        key: json.loads((directory / f"{key}.json").read_text(encoding="utf-8"))
        for key in ARTIFACTS
    }}
