"""Prepare reproducible inputs and run a native strategy in isolation."""

from decimal import Decimal
from functools import partial
from hashlib import sha256
from importlib.metadata import version
import json

from ..protocol import Command, UserError, object_schema
from ..report import canonical_json
from ..research import RESEARCH_ID, get_research, reserve_attempt
from ..strategy_validation import (
    INLINE_STRATEGY, LOCAL_DATA, LOCAL_STRATEGY, MCP_DATA, enforce_mcp_inputs, prepare_strategy,
)
from ..validation_windows import HOLDOUT_SCHEMA, WALK_FORWARD_SCHEMA, run_validation, validation_plan

MANIFEST_VERSION = 4
SHARPE_MANIFEST_VERSION = 3
SUPPORTED_MANIFEST_VERSIONS = {2, SHARPE_MANIFEST_VERSION, MANIFEST_VERSION}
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
    from ..market_data import MarketData, load_market_data, resolve_source
    from ..performance import daily_returns, sharpe_metrics
    from ..report import write_report
    from ..sandbox import run_isolated
    from ..snapshot import SNAPSHOT_VERSION, snapshot_hash

    if request.keys() - {"data", "strategy", "config", "research_id", "holdout", "walk_forward"}:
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

    research_id = request.get("research_id")
    if "research_id" in request and expected_manifest is None:
        get_research(research_id)

    nautilus_version = version("nautilus_trader")
    if expected_manifest is not None and expected_manifest.get("nautilus_version") != nautilus_version:
        raise UserError("nautilus_version_mismatch", "The installed Nautilus version differs from the saved backtest.")
    fallback = expected_manifest.get("data_source") if expected_manifest is not None else None
    if fallback is None and "path" in data_spec:
        fallback = "local_file"
    source = resolve_source(data_spec, fallback=fallback)
    resolved_data = {**data_spec, "source": source}
    try:
        saved_variant = expected_manifest.get("source_variant") if expected_manifest is not None else None
        data = load_market_data(resolved_data, saved_variant=saved_variant)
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
    schema_version = expected_manifest["schema_version"] if expected_manifest is not None else MANIFEST_VERSION
    # Preserve the original selector exactly when replaying pre-default records.
    saved_data = data_spec if expected_manifest is not None and "source" not in data_spec else resolved_data
    manifest = {
        "schema_version": schema_version,
        "snapshot_version": SNAPSHOT_VERSION,
        "data_source": source,
        "source_variant": data.source_variant or {},
        "granularity": data.granularity,
        "data": data.replay_spec if data.replay_spec is not None else saved_data,
        "data_snapshot_hash": data_hash,
        "data_row_count": len(data.events),
        "strategy": strategy.spec,
        "strategy_hash": strategy_hash,
        "config": {"starting_cash": usd(starting_cash), "fixed_fee": usd(fixed_fee), "seed": seed},
        "nautilus_version": nautilus_version,
    }
    if schema_version >= MANIFEST_VERSION:
        manifest["equity_timestamp_basis"] = "market_event_availability_ns"
        manifest["equity_sampling"] = "last_trade_per_utc_minute" if data.bar_type is None else "each_bar"
    mode, windows = validation_plan(request, data)
    if mode is not None:
        manifest[mode] = request[mode]
    if expected_manifest is not None:
        research = expected_manifest.get("research")
    elif research_id is not None:
        research = reserve_attempt(research_id)
    else:
        research = None
    if research is not None:
        manifest["research"] = research
    if expected_manifest is not None and expected_manifest != manifest:
        raise UserError("manifest_mismatch", "The replay inputs differ from the saved backtest manifest.")
    attempt_count = research["attempt_number"] if research is not None else None

    def simulate(partition: MarketData) -> dict:
        record = run_isolated(
            partition, strategy, starting_cash, fixed_fee, seed,
            legacy_equity_timestamps=schema_version < MANIFEST_VERSION,
        )
        if schema_version >= SHARPE_MANIFEST_VERSION:
            returns = daily_returns(record["equity_curve"], starting_cash)
            record["metrics"].update(sharpe_metrics(returns, attempt_count))
        return record

    if mode is None:
        record = simulate(data)
    else:
        record = run_validation(mode, windows, data, simulate, starting_cash, attempt_count)
    record["manifest"] = manifest
    return {"run_id": write_report(record, replay_of=replay_of), "metrics": record["metrics"]}


CONFIG = object_schema({
    "starting_cash": {"type": "string"},
    "fixed_fee": {"type": "string"},
    "seed": {"type": "integer", "minimum": 0, "maximum": MAX_SEED},
})


OPTIONS = {
    "config": CONFIG,
    "research_id": RESEARCH_ID,
    "holdout": HOLDOUT_SCHEMA,
    "walk_forward": WALK_FORWARD_SCHEMA,
}


COMMAND = Command(
    "Run a Nautilus strategy in isolation. Supports research, holdout and rolling walk-forward windows.",
    object_schema({"data": LOCAL_DATA, "strategy": LOCAL_STRATEGY, **OPTIONS}, ("data", "strategy")),
    run,
    mcp_validate=partial(enforce_mcp_inputs, required_data=True),
    mcp_schema=object_schema({"data": MCP_DATA, "strategy": INLINE_STRATEGY, **OPTIONS}, ("data", "strategy")),
)
