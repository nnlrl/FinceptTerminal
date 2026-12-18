"""Common read interface for discovered historical market data sources."""

from dataclasses import dataclass
import os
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


def resolve_source(request: dict, *, fallback: str | None = None) -> str:
    source = request.get("source", fallback or os.environ.get("FINCEPT_NAUTILUS_DEFAULT_SOURCE", "yfinance"))
    if not isinstance(source, str) or not source:
        raise UserError("invalid_data", "Specify a data source or configure a default historical data source.")
    return source


def load_market_data(request: dict, *, saved_variant: dict | None = None) -> MarketData:
    from .historical import HistoricalSource

    source = resolve_source(request, fallback="local_file" if "path" in request else None)
    if not isinstance(source, str):
        raise UserError("invalid_data", "data.source must be a source name.")
    adapter = data_sources().get(source)
    if adapter is None:
        raise UserError("unknown_source", f"Unknown data source: {source}")
    selector = {**request, "source": source}
    if saved_variant is not None and isinstance(adapter, HistoricalSource):
        return adapter.load(selector, saved_variant=saved_variant)
    return adapter.load(selector)
