"""Digest the exact typed instrument and ordered events fed to Nautilus."""

from hashlib import sha256

from .market_data import MarketData
from .report import canonical_json


SNAPSHOT_VERSION = 1


def snapshot_hash(source: str, data: MarketData) -> str:
    # The pinned Nautilus serializers use decimal strings for prices and
    # quantities and integers for both timestamps. Keep event order, including
    # the order supplied by the adapter among equal availability timestamps.
    header = {
        "snapshot_version": SNAPSHOT_VERSION,
        "instrument": data.instrument.to_dict(),
        "source": source,
        "source_variant": data.source_variant or {},
        "granularity": data.granularity,
        "bar_type": str(data.bar_type) if data.bar_type is not None else None,
    }
    digest = sha256((canonical_json(header) + "\n").encode("utf-8"))
    for event in data.events:
        digest.update((canonical_json(event.to_dict()) + "\n").encode("utf-8"))
    return digest.hexdigest()
