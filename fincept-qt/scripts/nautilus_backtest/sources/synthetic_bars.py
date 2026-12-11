"""Deterministic inline OHLCV fixture for offline backtests."""

from decimal import Decimal
import re

from nautilus_trader.model import Bar, BarType, Currency, Equity, InstrumentId, Price, Quantity, Symbol, Venue

from ..market_data import MarketData
from ..protocol import UserError


class SyntheticBars:
    def describe(self) -> dict:
        return {"source": "synthetic_bars", "status": "available", "granularities": ["1m"]}

    def load(self, request: dict) -> MarketData:
        if request.keys() != {"source", "symbol", "prices"}:
            raise UserError("invalid_data", "Synthetic bars require only source, symbol and prices.")
        symbol, prices = request["symbol"], request["prices"]
        if not isinstance(symbol, str) or not re.fullmatch(r"[A-Z][A-Z0-9.-]{0,19}", symbol):
            raise UserError("invalid_data", "data.symbol must be a US equity symbol, such as SPY.")
        if not isinstance(prices, list) or not 1 <= len(prices) <= 1000:
            raise UserError("invalid_data", "Specify between 1 and 1000 synthetic prices.")

        ticker = Symbol(symbol)
        instrument_id = InstrumentId(ticker, Venue("SIM"))
        bar_type = BarType.from_str(f"{instrument_id}-1-MINUTE-LAST-EXTERNAL")
        instrument = Equity(instrument_id, ticker, Currency.from_str("USD"), 2, Price.from_str("0.01"), 0, 0)
        bars = []
        for index, value in enumerate(prices):
            if (not isinstance(value, str) or not re.fullmatch(r"[0-9]{1,10}(?:\.[0-9]{1,2})?", value)
                    or not 0 < Decimal(value) <= 1_000_000_000):
                raise UserError("invalid_data", f"Synthetic price {index + 1} must be a positive USD decimal.")
            price = Price.from_str(f"{Decimal(value):.2f}")
            timestamp = 1_700_000_000_000_000_000 + index * 60_000_000_000
            bars.append(Bar(bar_type, price, price, price, price, Quantity.from_int(1000), timestamp, timestamp))
        return MarketData(instrument, bars, "1m", bar_type)


SOURCE = SyntheticBars()
