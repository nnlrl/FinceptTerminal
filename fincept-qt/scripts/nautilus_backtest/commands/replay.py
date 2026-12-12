"""Replay a saved backtest after verifying its original inputs."""

from ..protocol import Command, UserError, object_schema
from ..report import read_manifest
from .run_backtest import LEGACY_MANIFEST_VERSION, MANIFEST_VERSION, run_backtest


def run(request: dict) -> dict:
    if request.keys() != {"run_id"}:
        raise UserError("invalid_request", "Specify only the run_id returned by run_backtest.")
    run_id = request["run_id"]
    manifest = read_manifest(run_id)
    if manifest.get("schema_version") not in {LEGACY_MANIFEST_VERSION, MANIFEST_VERSION}:
        raise UserError("unsupported_replay", "This backtest record uses an unsupported manifest version.")
    return run_backtest(
        {key: manifest[key] for key in ("data", "strategy", "config", "holdout", "walk_forward") if key in manifest},
        expected_manifest=manifest, replay_of=run_id,
    )


COMMAND = Command(
    "Verify the inputs of a saved Nautilus backtest and replay it.",
    object_schema({"run_id": {"type": "string", "pattern": "^[a-f0-9]{32}$"}}, ("run_id",)),
    run,
    exposure="local",
)
