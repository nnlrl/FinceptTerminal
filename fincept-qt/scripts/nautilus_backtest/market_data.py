"""Common read interface for discovered historical market data sources."""

from dataclasses import dataclass
from typing import Protocol

from nautilus_trader.model import Bar, BarType, Equity, TradeTick

from . import sources
from .protocol import UserError, modules


@dataclass(frozen=True)
class MarketData:
    instrument: Equity
    events: list[Bar] | list[TradeTick]
    granularity: str
    bar_type: BarType | None = None
    # Optional adapter-normalized selector for replay, and stable provenance
    # that distinguishes e.g. provider feed, session and adjustment mode.
    replay_spec: dict | None = None
    source_variant: dict | None = None


class DataSource(Protocol):
    def describe(self) -> dict: ...

    def load(self, request: dict) -> MarketData: ...


def data_sources() -> dict[str, DataSource]:
    return {module.__name__.rsplit(".", 1)[1]: module.SOURCE for module in modules(sources)}


def load_market_data(request: dict) -> MarketData:
    source = request.get("source", "local_file")
    if not isinstance(source, str):
        raise UserError("invalid_data", "data.source must be a source name.")
    adapter = data_sources().get(source)
    if adapter is None:
        raise UserError("unknown_source", f"Unknown data source: {source}")
    return adapter.load(request)
