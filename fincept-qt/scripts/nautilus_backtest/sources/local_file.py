"""Read synthetic or recorded US equity OHLCV bars from a local CSV file."""

import csv
from decimal import Decimal
from pathlib import Path
import re

from nautilus_trader.model import Bar, BarType, Currency, Equity, InstrumentId, Price, Quantity, Symbol, Venue

from ..market_data import MarketData
from ..protocol import UserError


GRANULARITIES = {"1m": "1-MINUTE", "1d": "1-DAY"}
COLUMNS = {"ts_event", "open", "high", "low", "close", "volume"}
MAX_NS = 2**63 - 1


class LocalFile:
    def describe(self) -> dict:
        return {"source": "local_file", "status": "available", "granularities": list(GRANULARITIES)}

    def load(self, request: dict) -> MarketData:
        if request.keys() - {"source", "path", "symbol", "granularity", "start_ns", "end_ns"}:
            raise UserError("invalid_data", "Unknown local-file data field.")
        symbol = request.get("symbol")
        if not isinstance(symbol, str) or not re.fullmatch(r"[A-Z][A-Z0-9.-]{0,19}", symbol):
            raise UserError("invalid_data", "data.symbol must be a US equity symbol, such as SPY.")
        granularity = request.get("granularity", "1m")
        if not isinstance(granularity, str) or granularity not in GRANULARITIES:
            raise UserError("invalid_data", "Local CSV granularity must be '1m' or '1d'.")
        path = request.get("path")
        if not isinstance(path, str) or not path:
            raise UserError("invalid_data", "data.path must be a local CSV path.")

        start, end = request.get("start_ns", 0), request.get("end_ns", MAX_NS + 1)
        if any(type(bound) is not int or not 0 <= bound <= MAX_NS + 1 for bound in (start, end)) or start >= end:
            raise UserError("invalid_data", "Specify an increasing UTC nanosecond range using start_ns and end_ns.")

        ticker = Symbol(symbol)
        instrument_id = InstrumentId(ticker, Venue("SIM"))
        bar_type = BarType.from_str(f"{instrument_id}-{GRANULARITIES[granularity]}-LAST-EXTERNAL")
        instrument = Equity(instrument_id, ticker, Currency.from_str("USD"), 2, Price.from_str("0.01"), 0, 0)
        path = Path(path).expanduser().absolute()
        bars = read_bars(path, bar_type, start, end)
        if not bars:
            raise UserError("no_data", "The local CSV contains no bars in the requested time range.")
        if "end_ns" not in request:
            end = bars[-1].ts_init + 1
        replay_spec = {
            "source": "local_file", "path": str(path), "symbol": symbol,
            "granularity": granularity, "start_ns": start, "end_ns": end,
        }
        return MarketData(instrument, bars, granularity, bar_type, replay_spec=replay_spec)


def read_bars(path: Path, bar_type: BarType, start: int, end: int) -> list[Bar]:
    previous = -1
    bars = []
    try:
        if not path.is_file():
            raise OSError("path is not a regular file")
        with path.open(encoding="utf-8-sig", newline="") as file:
            rows = csv.DictReader(file, strict=True)
            fields = rows.fieldnames or []
            if len(fields) != len(COLUMNS) or set(fields) != COLUMNS:
                raise UserError("invalid_data", "CSV columns must be ts_event, open, high, low, close, and volume.")
            for row in rows:
                try:
                    if None in row or None in row.values():
                        raise ValueError("row must have one value for every column")
                    ns = int(row["ts_event"])
                    if not 0 <= ns <= MAX_NS:
                        raise ValueError("ts_event is outside the UTC nanosecond range")
                    if not start <= ns < end:
                        continue
                    if ns <= previous:
                        raise ValueError("timestamps must be strictly increasing")
                    prices = [Decimal(row[key]) for key in ("open", "high", "low", "close")]
                    o, h, l, c = prices
                    if any(not p.is_finite() or not 0 < p <= 1_000_000_000 or p != p.quantize(Decimal("0.01")) for p in prices):
                        raise ValueError("OHLC prices must be positive, at most $1 billion and have at most two decimal places")
                    if l > min(o, c) or h < max(o, c):
                        raise ValueError("OHLC values are out of range")
                    volume = int(row["volume"])
                    if not 0 <= volume <= MAX_NS:
                        raise ValueError("volume must be a nonnegative whole number within the supported range")
                    converted = [Price.from_str(f"{p:.2f}") for p in prices]
                    bars.append(Bar(bar_type, *converted, Quantity.from_int(volume), ns, ns))
                    previous = ns
                except (ArithmeticError, TypeError, ValueError) as exc:
                    raise UserError("invalid_data", f"CSV line {rows.line_num}: {exc}") from exc
    except (OSError, UnicodeError, csv.Error) as exc:
        raise UserError("invalid_data", f"Cannot read local CSV: {exc}") from exc
    return bars


SOURCE = LocalFile()
