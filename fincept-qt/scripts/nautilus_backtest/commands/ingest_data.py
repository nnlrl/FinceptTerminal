"""Ingest and publish a durable market-data snapshot."""

from ..historical import RANGE_SELECTOR, HistoricalSource
from ..market_data import data_sources, resolve_source
from ..protocol import Command, UserError


def run(request: dict) -> dict:
    source = resolve_source(request)
    adapter = data_sources().get(source)
    if not isinstance(adapter, HistoricalSource):
        raise UserError("unknown_source", "The selected source does not support managed ingestion.")
    return adapter.ingest({**request, "source": source})


COMMAND = Command(
    "Import complete historical data for one symbol and return a reusable snapshot identifier. "
    "Use a half-open UTC range. For bars, select the range by the source's bucket start.",
    RANGE_SELECTOR,
    run,
)
