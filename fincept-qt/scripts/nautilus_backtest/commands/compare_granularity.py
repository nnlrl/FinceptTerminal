"""Compare matched trade-tick and derived one-minute OHLCV executions."""

from ..protocol import Command, UserError, object_schema


def run(request: dict) -> dict:
    from ..granularity_comparison import MINUTE_NS, compare, synthetic_trades
    from ..historical import bounds
    from ..market_data import load_market_data

    if request.keys() - {"data"}:
        raise UserError("invalid_request", "Specify only the optional data selector.")
    if "data" not in request:
        return compare(synthetic_trades(), "synthetic", "synthetic")

    selector = request["data"]
    if not isinstance(selector, dict) or selector.get("source") != "alpaca":
        raise UserError("invalid_data", "Select locally ingested Alpaca trade data.")
    if selector.get("granularity", "trades") != "trades":
        raise UserError("invalid_data", "The paired comparison derives bars from Alpaca trades.")
    data = load_market_data(selector)
    if data.granularity != "trades":
        raise UserError("invalid_data", "The paired comparison requires an Alpaca trade snapshot.")
    if "price_increment" not in data.source_variant:
        raise UserError("legacy_snapshot", "Run ingest_data for the same range to obtain a current snapshot from the cache.")
    if any(bound % MINUTE_NS for bound in bounds(data.replay_spec)):
        raise UserError("invalid_data", "Use UTC minute-aligned bounds to avoid incomplete OHLCV buckets.")
    return compare(data, "alpaca", "catalog")


COMMAND = Command(
    "Compare isolated Nautilus trade and derived 1m bar executions. "
    "Use pre-ingested Alpaca trades or the built-in synthetic example.",
    object_schema({"data": {"type": "object", "description": "Alpaca range or trade snapshot selector."}}),
    run,
    exposure="local",
)
