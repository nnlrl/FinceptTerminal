"""Discover configured local and remote market data sources."""

from ..historical import HistoricalSource
from ..market_data import data_sources
from ..protocol import Command, UserError, object_schema


def run(request: dict) -> dict:
    if request:
        raise UserError("invalid_request", "list_datasets expects an empty JSON object.")
    sources = data_sources().values()
    return {
        "sources": [adapter.describe() for adapter in sources],
        "datasets": [item for adapter in sources if isinstance(adapter, HistoricalSource)
                     for item in adapter.datasets()],
    }


COMMAND = Command("List historical market data sources and their status.", object_schema({}), run)
