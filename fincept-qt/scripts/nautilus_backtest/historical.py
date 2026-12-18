"""Shared contract and interval storage for remote historical prices."""

from contextlib import contextmanager
from dataclasses import dataclass, replace
from datetime import UTC, datetime, timedelta
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import shutil
import tempfile
import time
from zoneinfo import ZoneInfo

from fincept_paths import atomic_write_text, data_root
from nautilus_trader.model import Bar, BarType, Currency, Equity, InstrumentId, Price, Symbol, TradeTick, Venue
from nautilus_trader.persistence import ParquetDataCatalog

from .market_data import MarketData
from .protocol import UserError, object_schema
from .report import canonical_json
from .snapshot import snapshot_hash


SECOND = 1_000_000_000
DAY = 86_400 * SECOND
MAX_NS = 2**63 - 1
EPOCH = datetime(1970, 1, 1, tzinfo=UTC)
BAR_TYPES = {"1m": "1-MINUTE", "1d": "1-DAY"}
BOUND_SCHEMA = {"anyOf": [
    {"type": "string", "description": "UTC RFC3339 (Z) or decimal nanoseconds since Unix epoch."},
    {"type": "integer", "minimum": 0, "maximum": MAX_NS},
]}
SELECTOR_PROPERTIES = {
    "source": {"type": "string"},
    "symbol": {"type": "string", "pattern": "^[A-Z][A-Z0-9.-]{0,19}$"},
    "granularity": {"type": "string"},
    "start_ns": BOUND_SCHEMA,
    "end_ns": BOUND_SCHEMA,
}
RANGE_SELECTOR = object_schema(SELECTOR_PROPERTIES, ("symbol", "start_ns", "end_ns"))
SNAPSHOT_SELECTOR = object_schema({
    "source": {"type": "string"},
    "snapshot_id": {"type": "string", "pattern": "^[a-f0-9]{64}$"},
}, ("snapshot_id",))
Event = Bar | TradeTick


def datetime_ns(value: datetime) -> int:
    delta = value - EPOCH
    return (delta.days * 86400 + delta.seconds) * SECOND + delta.microseconds * 1000


def ny_midnight(ns: int, *, next_day: bool = False) -> int:
    ny = ZoneInfo("America/New_York")
    day = (EPOCH + timedelta(seconds=ns // SECOND)).astimezone(ny).date()
    day += timedelta(days=next_day)
    return datetime_ns(datetime.combine(day, datetime.min.time(), tzinfo=ny))


def parse_utc(value: str) -> int:
    text = re.fullmatch(r"(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d)(?:\.(\d{1,9}))?Z", value)
    if not text:
        raise ValueError("expected UTC RFC3339")
    base, fraction = text.groups()
    return datetime_ns(datetime.fromisoformat(base + "Z")) + int((fraction or "").ljust(9, "0"))


def format_utc(ns: int) -> str:
    seconds, fraction = divmod(ns, SECOND)
    return (EPOCH + timedelta(seconds=seconds)).strftime("%Y-%m-%dT%H:%M:%S") + f".{fraction:09d}Z"


def bounds(request: dict) -> tuple[int, int]:
    def timestamp(value) -> int:
        if type(value) is int:
            return value
        if isinstance(value, str):
            return int(value) if re.fullmatch(r"[0-9]{1,19}", value) else parse_utc(value)
        raise ValueError

    try:
        start, end = (timestamp(request[name]) for name in ("start_ns", "end_ns"))
        if 0 <= start < end <= MAX_NS:
            return start, end
    except (ValueError, KeyError):
        pass
    raise UserError("invalid_data", "Specify increasing start_ns and end_ns as UTC RFC3339 or integer nanoseconds.")


def catalog_root() -> Path:
    return data_root() / "script-data" / "nautilus_backtest" / "catalog"


@dataclass(frozen=True)
class Series:
    source: str
    symbol: str
    granularity: str
    variant: dict
    precision: int
    # A matching-instrument change can reuse the same normalized event files.
    legacy_variant: dict | None = None

    @property
    def instrument(self) -> Equity:
        ticker = Symbol(self.symbol)
        instrument_id = InstrumentId(ticker, Venue("SIM"))
        increment = Price.from_str(self.variant.get("price_increment", format(0.01, f".{self.precision}f")))
        return Equity(instrument_id, ticker, Currency.from_str("USD"), self.precision, increment, 0, 0)

    @property
    def bar_type(self) -> BarType | None:
        kind = BAR_TYPES.get(self.granularity)
        return BarType.from_str(f"{self.symbol}.SIM-{kind}-LAST-EXTERNAL") if kind else None

    @property
    def directory(self) -> Path:
        semantics = {"source_variant": self.legacy_variant or self.variant, "price_precision": self.precision}
        key = sha256(canonical_json(semantics).encode()).hexdigest()
        return catalog_root() / self.source / self.symbol / self.granularity / key

    def selector(self, start: int, end: int) -> dict:
        # Use decimal strings at the CLI/MCP boundary to preserve nanoseconds.
        return {
            "source": self.source, "symbol": self.symbol, "granularity": self.granularity,
            "start_ns": str(start), "end_ns": str(end),
        }

    def data(self, events: list[Event], start: int, end: int) -> MarketData:
        return MarketData(
            self.instrument, events, self.granularity, self.bar_type,
            replay_spec=self.selector(start, end), source_variant=self.variant,
        )


@dataclass(frozen=True)
class Segment:
    start: int
    end: int
    path: Path


SEGMENT_NAME = re.compile(r"([0-9]{19})-([0-9]{19})")


def segments(directory: Path) -> list[Segment]:
    if not directory.exists():
        return []
    result = []
    for path in sorted(directory.iterdir()):
        name = SEGMENT_NAME.fullmatch(path.name)
        if name and path.is_dir():
            start, end = map(int, name.groups())
            if start >= end or (result and start < result[-1].end):
                raise UserError("catalog_corrupt", "Committed catalog intervals are invalid.")
            result.append(Segment(start, end, path))
    return result


def gaps(committed: list[Segment], start: int, end: int):
    cursor = start
    for segment in committed:
        if segment.start >= end:
            break
        if segment.end <= cursor:
            continue
        if segment.start > cursor:
            yield cursor, segment.start
        cursor = segment.end
    if cursor < end:
        yield cursor, end


@contextmanager
def writer_lock(directory: Path):
    directory.mkdir(parents=True, exist_ok=True)
    with (directory / ".write.lock").open("a+b") as lock:
        if os.name == "nt":
            import msvcrt
            lock.seek(0)
            try:
                msvcrt.locking(lock.fileno(), msvcrt.LK_LOCK, 1)
            except OSError as exc:
                raise UserError("catalog_busy", "Another ingestion is writing this series. Retry later.") from exc
        else:
            import fcntl
            fcntl.flock(lock, fcntl.LOCK_EX)
        yield
    # Closing the lock descriptor releases the OS lock even after a crash.


def publish(series: Series, start: int, end: int, rows: list[Event]) -> None:
    staging = Path(tempfile.mkdtemp(prefix=".staging-", dir=series.directory))
    try:
        if any(not start <= row.ts_event < end or row.ts_init < row.ts_event for row in rows):
            raise UserError("provider_response", "Provider returned rows outside its completed interval.")
        if rows:
            catalog = ParquetDataCatalog(str(staging))
            storage_series = replace(series, variant=series.legacy_variant) if series.legacy_variant else series
            catalog.write_instruments([storage_series.instrument])
            if series.bar_type:
                catalog.write_bars(rows)
            else:
                catalog.write_trades(rows)
        atomic_write_text(staging / "segment.json", canonical_json({"row_count": len(rows)}))
        staging.rename(series.directory / f"{start:019}-{end:019}")
    finally:
        shutil.rmtree(staging, ignore_errors=True)


def read_rows(series: Series, committed: list[Segment], start: int, end: int) -> list[Event]:
    if next(gaps(committed, start, end), None) is not None:
        raise UserError("data_not_ingested", "Ingest the requested range before backtesting.")
    rows = []
    for segment in committed:
        if segment.start >= end or segment.end <= start:
            continue
        try:
            info = json.loads((segment.path / "segment.json").read_text(encoding="utf-8"))
            count = info["row_count"]
            if count == 0:
                continue
            catalog = ParquetDataCatalog(str(segment.path))
            if series.bar_type:
                items = catalog.query_bars([str(series.bar_type)])
            else:
                items = catalog.query_trades([str(series.instrument.id)])
            if len(items) != count:
                raise ValueError
        except (OSError, ValueError, KeyError, TypeError, RuntimeError) as exc:
            raise UserError("catalog_corrupt", "A committed market-data interval is missing or unreadable.") from exc
        rows.extend(row for row in items if start <= row.ts_event < end)
    return sorted(rows, key=lambda row: row.ts_init)


class HistoricalSource:
    """Adapters implement status, variant, effective bounds, and complete fetches."""

    source: str
    granularities: tuple[str, ...]
    precision = 6
    max_fetch_ns = DAY * 30

    def __init__(self, *, clock=time.time_ns):
        self.clock = clock

    def describe(self) -> dict:
        return {
            "source": self.source, "market": "us_equities",
            "granularities": list(self.granularities), **self.status(),
        }

    def status(self) -> dict:
        raise NotImplementedError

    def variant(self, granularity: str) -> dict:
        raise NotImplementedError

    def legacy_variant(self, granularity: str) -> dict | None:
        return None

    def effective_end(self, series: Series, now_ns: int) -> int:
        return now_ns

    def effective_range(self, series: Series, start: int, end: int, now_ns: int) -> tuple[int, int]:
        """Restrict the requested interval to provider-supported coverage."""
        return start, min(end, self.effective_end(series, now_ns))

    def fetch_window_ns(self, series: Series) -> int:
        return self.max_fetch_ns

    def fetch(self, series: Series, start: int, end: int, now_ns: int) -> list[Event]:
        """Fetch a complete half-open interval, keyed by event or bucket-open time."""
        raise NotImplementedError

    def series(self, request: dict) -> Series:
        if request.get("source") != self.source or request.keys() - SELECTOR_PROPERTIES.keys():
            raise UserError("invalid_data", "Unknown historical data selector field.")
        symbol = request.get("symbol")
        if not isinstance(symbol, str) or not re.fullmatch(SELECTOR_PROPERTIES["symbol"]["pattern"], symbol):
            raise UserError("invalid_data", "Specify a US equity symbol, such as SPY.")
        granularity = request.get("granularity", self.granularities[0])
        if granularity not in self.granularities:
            raise UserError("invalid_data", f"Supported granularities for {self.source}: {', '.join(self.granularities)}.")
        return Series(self.source, symbol, granularity, self.variant(granularity), self.precision,
                      self.legacy_variant(granularity))

    @property
    def snapshot_directory(self) -> Path:
        return catalog_root() / "snapshots" / self.source

    def validate_selector(self, request: dict) -> None:
        if "snapshot_id" not in request:
            self.series(request)
            bounds(request)
            return
        snapshot_id = request["snapshot_id"]
        if (request.keys() != {"source", "snapshot_id"} or request["source"] != self.source
                or not isinstance(snapshot_id, str) or not re.fullmatch(r"[a-f0-9]{64}", snapshot_id)):
            raise UserError("invalid_data", "Specify only source and the snapshot_id returned by ingest_data.")

    def load(self, request: dict, *, saved_variant: dict | None = None) -> MarketData:
        self.validate_selector(request)
        expected_hash = None
        if snapshot_id := request.get("snapshot_id"):
            try:
                manifest = json.loads((self.snapshot_directory / f"{snapshot_id}.json").read_text(encoding="utf-8"))
                if sha256(canonical_json(manifest).encode()).hexdigest() != snapshot_id:
                    raise ValueError
                request = manifest["data"]
                expected_hash = manifest["snapshot_hash"]
            except FileNotFoundError as exc:
                raise UserError("snapshot_not_found", "No stored snapshot for this source and identifier.") from exc
            except (OSError, KeyError, TypeError, ValueError) as exc:
                raise UserError("catalog_corrupt", "The catalog snapshot manifest is invalid.") from exc
        series = self.series(request)
        if snapshot_id:
            # Old snapshot manifests predate the explicit simulation variant.
            default_variant = series.legacy_variant or series.variant
            saved_variant = manifest.get("source_variant", default_variant)
            if saved_variant is None:
                raise UserError("catalog_corrupt", "The catalog snapshot manifest is invalid.")
        if saved_variant is not None and saved_variant != series.variant:
            if series.legacy_variant is None or saved_variant != series.legacy_variant:
                raise UserError("data_snapshot_mismatch", "The stored market data variant is unsupported.")
            series = replace(series, variant=series.legacy_variant)
        start, end = bounds(request)
        rows = read_rows(series, segments(series.directory), start, end)
        result = series.data(rows, start, end)
        if expected_hash is not None and snapshot_hash(series.source, result) != expected_hash:
            raise UserError("data_snapshot_mismatch", "Stored market data differs from the ingested snapshot.")
        if not rows:
            raise UserError("no_data", "The fully ingested range contains no market events.")
        return result

    def ingest(self, request: dict) -> dict:
        series = self.series(request)
        requested_start, requested_end = bounds(request)
        now = self.clock()
        start, end = self.effective_range(series, requested_start, requested_end, now)
        if not requested_start <= start <= requested_end or end > requested_end:
            raise UserError("provider_response", "Effective history falls outside the requested range.")
        if end <= start:
            raise UserError("out_of_range", "This range has no complete history available from the source yet.")

        fetched = []
        with writer_lock(series.directory):
            for residue in series.directory.glob(".staging-*"):
                shutil.rmtree(residue, ignore_errors=True)
            missing = list(gaps(segments(series.directory), start, end))
            if missing:
                status = self.status()
                if status["status"] != "available":
                    raise UserError(status["status"], status["reason"])
            window = self.fetch_window_ns(series)
            for low, high in missing:
                for left in range(low, high, window):
                    right = min(left + window, high)
                    rows = sorted(self.fetch(series, left, right, now), key=lambda row: row.ts_init)
                    publish(series, left, right, rows)
                    fetched.append({"start_ns": str(left), "end_ns": str(right)})
            rows = read_rows(series, segments(series.directory), start, end)
            selector = series.selector(start, end)
            manifest = {"data": selector, "snapshot_hash": snapshot_hash(series.source, series.data(rows, start, end))}
            if series.legacy_variant is not None:
                manifest["source_variant"] = series.variant
            snapshot_id = sha256(canonical_json(manifest).encode()).hexdigest()
            atomic_write_text(self.snapshot_directory / f"{snapshot_id}.json", canonical_json(manifest) + "\n")
        return {
            **manifest, "snapshot_id": snapshot_id, "source_variant": series.variant,
            "requested": {"start_ns": str(requested_start), "end_ns": str(requested_end)},
            "effective": {"start_ns": str(start), "end_ns": str(end)},
            "row_count": len(rows), "fetched": fetched,
        }

    def datasets(self) -> list[dict]:
        root = catalog_root() / self.source
        result = []
        for symbol_dir in sorted(root.glob("*")):
            for granularity in self.granularities:
                series = Series(self.source, symbol_dir.name, granularity, self.variant(granularity), self.precision,
                                self.legacy_variant(granularity))
                if intervals := segments(series.directory):
                    result.append({
                        "source": self.source, "symbol": series.symbol, "granularity": granularity,
                        "source_variant": series.variant,
                        "intervals": [{"start_ns": str(s.start), "end_ns": str(s.end)} for s in intervals],
                    })
        return result
