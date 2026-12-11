"""Read an existing backtest record by ID."""

from ..protocol import Command, UserError, object_schema
from ..report import read_report


def run(request: dict) -> dict:
    if request.keys() != {"run_id"}:
        raise UserError("invalid_request", "Specify only the run_id returned by run_backtest.")
    return read_report(request["run_id"])


COMMAND = Command(
    "Read the manifest, fills, equity curve and metrics for a saved Nautilus backtest.",
    object_schema({"run_id": {"type": "string", "pattern": "^[a-f0-9]{32}$"}}, ("run_id",)),
    run,
)
