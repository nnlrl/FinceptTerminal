"""Check the shared strategy API before starting a backtest."""

from functools import partial

from ..protocol import Command, UserError, object_schema
from ..strategy_validation import (
    INLINE_STRATEGY, LOCAL_DATA, LOCAL_STRATEGY, SYNTHETIC_DATA, enforce_mcp_inputs, read_strategy,
    validate_data_references, validate_source,
)


def run(request: dict) -> dict:
    spec, data_spec = request.get("strategy"), request.get("data")
    if (request.keys() - {"strategy", "data"} or not isinstance(spec, dict)
            or ("data" in request and not isinstance(data_spec, dict))):
        raise UserError("invalid_request", "Specify a strategy object and optionally a data object.")
    tree = validate_source(read_strategy(spec).source)
    data = None
    if data_spec is not None:
        from ..market_data import load_market_data

        data = load_market_data(data_spec)
    validate_data_references(tree, data)
    return {"valid": True}


COMMAND = Command(
    "Check a Nautilus strategy's syntax, shared interfaces and available data without executing it.",
    object_schema({"strategy": LOCAL_STRATEGY, "data": LOCAL_DATA}, ("strategy",)),
    run,
    mcp_validate=partial(enforce_mcp_inputs, required_data=False),
    mcp_schema=object_schema({"strategy": INLINE_STRATEGY, "data": SYNTHETIC_DATA}, ("strategy",)),
)
