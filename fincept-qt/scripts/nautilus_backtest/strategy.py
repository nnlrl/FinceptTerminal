"""Load a native Strategy supplied by the local operator."""

from dataclasses import dataclass
from pathlib import Path
from types import ModuleType
import sys

from nautilus_trader.model import BarType, Equity, InstrumentId
from nautilus_trader.trading import Strategy

from .market_data import MarketData
from .protocol import UserError


@dataclass(frozen=True)
class StrategyContext:
    instrument: Equity
    bar_type: BarType | None

    @property
    def instrument_id(self) -> InstrumentId:
        return self.instrument.id


def load_strategy(spec: dict, data: MarketData) -> Strategy:
    if spec.keys() - {"path", "parameters"}:
        raise UserError("invalid_strategy", "Unknown strategy field.")
    path = spec.get("path")
    params = spec.get("parameters", {})
    if not isinstance(path, str) or not path or not isinstance(params, dict):
        raise UserError("invalid_strategy", "Specify a local strategy.path and an optional strategy.parameters object.")
    try:
        path = Path(path).expanduser().resolve()
        if path.suffix != ".py" or not path.is_file():
            raise ValueError("strategy.path must name a local Python file")
        module = ModuleType("_fincept_local_strategy")
        module.__file__ = str(path)
        sys.modules[module.__name__] = module
        exec(compile(path.read_bytes(), str(path), "exec"), module.__dict__)
        strategy = module.make_strategy(StrategyContext(data.instrument, data.bar_type), params)
        if not isinstance(strategy, Strategy):
            raise TypeError("make_strategy must return a NautilusTrader Strategy")
    except Exception as exc:
        raise UserError("invalid_strategy", f"Could not load strategy: {exc}") from exc
    return strategy
