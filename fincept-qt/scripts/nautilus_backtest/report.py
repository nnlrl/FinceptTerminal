"""Publish and read complete backtest records under the terminal's data root."""

from filecmp import cmp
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


def canonical_json(value) -> str:
    return json.dumps(value, ensure_ascii=False, allow_nan=False, sort_keys=True, separators=(",", ":"))


def write_report(record: dict, *, replay_of: str | None = None) -> str:
    original = report_directory(replay_of) if replay_of is not None else None
    root = report_root()
    root.mkdir(parents=True, exist_ok=True)
    run_id = uuid.uuid4().hex
    staging = Path(tempfile.mkdtemp(prefix=".report-", dir=root))
    try:
        for key in ARTIFACTS:
            filename = f"{key}.json"
            atomic_write_text(staging / filename, canonical_json(record[key]) + "\n")
            if original is not None and not cmp(staging / filename, original / filename, shallow=False):
                raise UserError("replay_result_mismatch", f"Replayed {filename} differs from the saved backtest record.")
        staging.rename(root / run_id)
    finally:
        shutil.rmtree(staging, ignore_errors=True)
    return run_id


def report_directory(run_id: str) -> Path:
    if not isinstance(run_id, str) or not re.fullmatch(r"[a-f0-9]{32}", run_id):
        raise UserError("invalid_run_id", "run_id must be the 32-character identifier returned by run_backtest.")
    directory = report_root() / run_id
    if not directory.is_dir():
        raise UserError("run_not_found", f"No backtest record for {run_id}.")
    return directory


def read_section(directory: Path, section: str) -> dict | list[dict]:
    return json.loads((directory / f"{section}.json").read_text(encoding="utf-8"))


def read_manifest(run_id: str) -> dict:
    return read_section(report_directory(run_id), "manifest")


def read_report(run_id: str) -> dict:
    directory = report_directory(run_id)
    return {"run_id": run_id, **{
        key: read_section(directory, key)
        for key in ARTIFACTS
    }}
