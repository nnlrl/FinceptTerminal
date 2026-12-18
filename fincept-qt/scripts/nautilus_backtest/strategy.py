"""Load a native Strategy inside the isolated worker."""

from dataclasses import dataclass
from pathlib import Path
from types import ModuleType
import sys

from nautilus_trader.model import BarType, Equity, InstrumentId
from nautilus_trader.trading import Strategy

from .protocol import UserError


@dataclass(frozen=True)
class StrategyContext:
    instrument: Equity
    bar_type: BarType | None
    seed: int = 0

    @property
    def instrument_id(self) -> InstrumentId:
        return self.instrument.id


def load_strategy(path: Path, context: StrategyContext, parameters: dict) -> Strategy:
    module = ModuleType("_fincept_local_strategy")
    module.__file__ = str(path)
    sys.modules[module.__name__] = module
    exec(compile(path.read_bytes(), str(path), "exec"), module.__dict__)
    strategy = module.make_strategy(context, parameters)
    if not isinstance(strategy, Strategy):
        raise UserError("invalid_strategy", "make_strategy must return a NautilusTrader Strategy.")
    return strategy
