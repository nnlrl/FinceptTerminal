"""Load a native Strategy supplied by the local operator."""

from dataclasses import dataclass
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
    seed: int = 0

    @property
    def instrument_id(self) -> InstrumentId:
        return self.instrument.id


def load_strategy(source: bytes, spec: dict, data: MarketData, seed: int = 0) -> Strategy:
    try:
        filename = spec.get("path", "<nautilus-strategy>")
        module = ModuleType("_fincept_local_strategy")
        module.__file__ = filename
        sys.modules[module.__name__] = module
        exec(compile(source, filename, "exec"), module.__dict__)
        strategy = module.make_strategy(
            StrategyContext(data.instrument, data.bar_type, seed), spec["parameters"]
        )
        if not isinstance(strategy, Strategy):
            raise TypeError("make_strategy must return a NautilusTrader Strategy")
    except Exception as exc:
        raise UserError("invalid_strategy", f"Could not load strategy: {exc}") from exc
    return strategy
