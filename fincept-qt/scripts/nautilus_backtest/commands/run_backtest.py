"""Run a backtest using a trusted local native strategy file."""

from decimal import Decimal
from hashlib import sha256
from importlib.metadata import version
import json

from ..protocol import Command, UserError, object_schema
from ..report import canonical_json

MANIFEST_VERSION = 2
MAX_SEED = 2**32 - 1


def money(value, field: str) -> Decimal:
    try:
        if not isinstance(value, str):
            raise ValueError
        amount = Decimal(value)
        if (not amount.is_finite() or not 0 <= amount <= Decimal("1000000000")
                or amount != amount.quantize(Decimal("0.01"))):
            raise ValueError
    except (ArithmeticError, ValueError) as exc:
        raise UserError("invalid_config", f"config.{field} must be a USD decimal string with at most two places.") from exc
    return Decimal("0.00") if amount.is_zero() else amount.quantize(Decimal("0.01"))


def run(request: dict) -> dict:
    return run_backtest(request)


def run_backtest(
    request: dict, *, expected_manifest: dict | None = None, replay_of: str | None = None
) -> dict:
    from ..engine import usd
    from ..market_data import load_market_data
    from ..report import write_report
    from ..sandbox import run_isolated
    from ..snapshot import SNAPSHOT_VERSION, snapshot_hash
    from ..strategy_validation import prepare_strategy

    if request.keys() - {"data", "strategy", "config"}:
        raise UserError("invalid_request", "Unknown backtest field.")
    # Strategies can observe mapping iteration order. Execute the same order
    # used in the serialized replay request.
    request = json.loads(canonical_json(request))
    data_spec, strategy_spec, config = request.get("data"), request.get("strategy"), request.get("config", {})
    if not all(isinstance(value, dict) for value in (data_spec, strategy_spec, config)):
        raise UserError("invalid_request", "Specify data and strategy objects, and optionally a config object.")
    if config.keys() - {"starting_cash", "fixed_fee", "seed"}:
        raise UserError("invalid_config", "Unknown configuration field.")
    starting_cash = money(config.get("starting_cash", "10000.00"), "starting_cash")
    fixed_fee = money(config.get("fixed_fee", "0.00"), "fixed_fee")
    if starting_cash <= 0:
        raise UserError("invalid_config", "config.starting_cash must be positive.")

    seed = config.get("seed", 0)
    if type(seed) is not int or not 0 <= seed <= MAX_SEED:
        raise UserError("invalid_config", "config.seed must be an unsigned 32-bit integer.")

    nautilus_version = version("nautilus_trader")
    if expected_manifest is not None and expected_manifest.get("nautilus_version") != nautilus_version:
        raise UserError("nautilus_version_mismatch", "The installed Nautilus version differs from the saved backtest.")
    source = data_spec.get("source", "local_file")
    try:
        data = load_market_data(data_spec)
    except UserError as exc:
        if expected_manifest is not None and exc.code == "no_data":
            raise UserError("data_snapshot_mismatch", "The saved data snapshot now has no rows.") from exc
        raise
    data_hash = snapshot_hash(source, data)
    if expected_manifest is not None and expected_manifest.get("data_snapshot_hash") != data_hash:
        raise UserError("data_snapshot_mismatch", "The current data snapshot hash differs from the saved backtest.")
    strategy = prepare_strategy(strategy_spec)
    strategy_hash = sha256(strategy.source).hexdigest()
    if expected_manifest is not None and expected_manifest.get("strategy_hash") != strategy_hash:
        raise UserError("strategy_hash_mismatch", "The current strategy source hash differs from the saved backtest.")
    manifest = {
        "schema_version": MANIFEST_VERSION,
        "snapshot_version": SNAPSHOT_VERSION,
        "data_source": source,
        "source_variant": data.source_variant or {},
        "granularity": data.granularity,
        "data": data.replay_spec if data.replay_spec is not None else data_spec,
        "data_snapshot_hash": data_hash,
        "data_row_count": len(data.events),
        "strategy": strategy.spec,
        "strategy_hash": strategy_hash,
        "config": {"starting_cash": usd(starting_cash), "fixed_fee": usd(fixed_fee), "seed": seed},
        "nautilus_version": nautilus_version,
    }
    if expected_manifest is not None and expected_manifest != manifest:
        raise UserError("manifest_mismatch", "The replay inputs differ from the saved backtest manifest.")
    record = run_isolated(data, strategy, starting_cash, fixed_fee, seed)
    record["manifest"] = manifest
    return {"run_id": write_report(record, replay_of=replay_of), "metrics": record["metrics"]}


COMMAND = Command(
    "Run a trusted local Nautilus strategy on historical data and save the backtest record.",
    object_schema({
        "data": {
            **object_schema({
                "source": {"type": "string"},
                "path": {"type": "string"},
                "symbol": {"type": "string"},
                "granularity": {"type": "string"},
                "start_ns": {"type": "integer"},
                "end_ns": {"type": "integer"},
            }, ("symbol",)),
            "additionalProperties": True,
        },
        "strategy": object_schema({
            "path": {"type": "string"},
            "parameters": {"type": "object"},
        }, ("path",)),
        "config": object_schema({
            "starting_cash": {"type": "string"},
            "fixed_fee": {"type": "string"},
            "seed": {"type": "integer", "minimum": 0, "maximum": MAX_SEED},
        }),
    }, ("data", "strategy")),
    run,
    exposure="local",
)
