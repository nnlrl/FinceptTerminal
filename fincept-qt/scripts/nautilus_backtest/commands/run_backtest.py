"""Run a backtest using a trusted local native strategy file."""

from decimal import Decimal
from importlib.metadata import version


from ..protocol import Command, UserError, object_schema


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
    return amount


def run(request: dict) -> dict:
    from ..engine import run_engine, usd
    from ..market_data import load_market_data
    from ..report import write_report
    from ..strategy import load_strategy

    if request.keys() - {"data", "strategy", "config"}:
        raise UserError("invalid_request", "Unknown backtest field.")
    data_spec, strategy_spec, config = request.get("data"), request.get("strategy"), request.get("config", {})
    if not all(isinstance(value, dict) for value in (data_spec, strategy_spec, config)):
        raise UserError("invalid_request", "Specify data and strategy objects, and optionally a config object.")
    if config.keys() - {"starting_cash", "fixed_fee"}:
        raise UserError("invalid_config", "Unknown configuration field.")
    starting_cash = money(config.get("starting_cash", "10000.00"), "starting_cash")
    fixed_fee = money(config.get("fixed_fee", "0.00"), "fixed_fee")
    if starting_cash <= 0:
        raise UserError("invalid_config", "config.starting_cash must be positive.")

    data = load_market_data(data_spec)
    strategy = load_strategy(strategy_spec, data)
    record = run_engine(data, strategy, starting_cash, fixed_fee)
    record["manifest"] = {
        "schema_version": 1,
        "data_source": data_spec.get("source", "local_file"),
        "granularity": data.granularity,
        "data": data_spec,
        "strategy": strategy_spec,
        "config": {"starting_cash": usd(starting_cash), "fixed_fee": usd(fixed_fee)},
        "nautilus_version": version("nautilus_trader"),
    }
    return {"run_id": write_report(record), "metrics": record["metrics"]}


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
        }),
    }, ("data", "strategy")),
    run,
    exposure="local",
)
