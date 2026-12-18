"""Yahoo Finance regular-session daily bars for US equities and ETFs."""

from datetime import timedelta
from decimal import Decimal
from importlib.util import find_spec

from nautilus_trader.model import Bar, Price, Quantity

from ..historical import DAY, EPOCH, SECOND, HistoricalSource, Series, catalog_root, datetime_ns, ny_midnight
from ..protocol import UserError


def ny_date_ceiling(ns: int) -> str:
    midnight = ns if ns == ny_midnight(ns) else ny_midnight(ns, next_day=True)
    # New York midnight is on the same UTC calendar date.
    return (EPOCH + timedelta(seconds=midnight // SECOND)).date().isoformat()


class YahooFinance(HistoricalSource):
    source = "yfinance"
    granularities = ("1d",)
    max_fetch_ns = 3650 * DAY

    def status(self) -> dict:
        if find_spec("yfinance") is None:
            return {"status": "unavailable", "reason": "Install the managed Nautilus environment with yfinance."}
        return {"status": "available"}

    def variant(self, granularity: str) -> dict:
        return {"feed": "yahoo_finance", "session": "regular", "currency": "USD",
                "adjustment": "split_adjusted_no_dividends", "bar_availability": "bucket_end",
                "price_increment": "0.000001", "normalization": 1}

    def effective_end(self, series: Series, now_ns: int) -> int:
        return ny_midnight(now_ns)

    def effective_range(self, series: Series, start: int, end: int, now_ns: int) -> tuple[int, int]:
        if end > self.effective_end(series, now_ns):
            raise UserError("out_of_range", "Yahoo Finance daily history must end by today's New York midnight.")
        return start, end

    def fetch(self, series: Series, start: int, end: int, now_ns: int) -> list[Bar]:
        first, last = ny_date_ceiling(start), ny_date_ceiling(end)
        if first == last:
            return []
        try:
            import pandas as pd
            import yfinance
            from curl_cffi.requests import RequestsError
            from yfinance.exceptions import YFException, YFRateLimitError
        except ImportError as exc:
            raise UserError("unavailable", "The managed Nautilus environment could not import yfinance.") from exc

        try:
            yfinance.set_tz_cache_location(str(catalog_root().parent / "yfinance-cache"))
            ticker = yfinance.Ticker(series.symbol)
            history = ticker.history(
                start=first, end=last, interval="1d", prepost=False, actions=False, auto_adjust=False,
                back_adjust=False, repair=False, keepna=True, timeout=10, raise_errors=True,
            )
            if isinstance(history, pd.DataFrame) and history.empty:
                raise UserError("unavailable", "Yahoo Finance returned no daily history for this symbol and range.")
            metadata = ticker.get_history_metadata()
        except YFRateLimitError as exc:
            raise UserError("provider_rate_limited", "Yahoo Finance rate limit exceeded. Retry later.") from exc
        except (YFException, RequestsError, TimeoutError, OSError) as exc:
            raise UserError("unavailable", "Yahoo Finance could not provide daily history for this symbol and range.") from exc
        except (ArithmeticError, KeyError, RuntimeError, TypeError, ValueError) as exc:
            raise UserError("provider_response", "Yahoo Finance returned an invalid daily history response.") from exc

        try:
            fields = ["Open", "High", "Low", "Close", "Volume"]
            if (not isinstance(history, pd.DataFrame) or not history.columns.is_unique
                    or not isinstance(history.index, pd.DatetimeIndex)
                    or str(history.index.tz) != "America/New_York"
                    or not history.index.is_unique or not history.index.is_monotonic_increasing
                    or metadata["currency"] != "USD" or metadata["instrumentType"] not in {"EQUITY", "ETF"}):
                raise ValueError
            rows = []
            bar_type = series.bar_type
            for day, opening, high, low, closing, volume in history[fields].itertuples():
                ts = datetime_ns(day.to_pydatetime())
                if ts != ny_midnight(ts) or not start <= ts < end:
                    raise ValueError
                prices = [Decimal(str(value)) for value in (opening, high, low, closing)]
                if not all(number.is_finite() and 0 < number <= 1_000_000_000 for number in prices):
                    raise ValueError
                op, hi, lo, cl = prices
                integer_volume = int(volume)
                if (not lo <= min(op, cl) <= max(op, cl) <= hi
                        or integer_volume != volume or not 0 <= integer_volume < 2**63):
                    raise ValueError
                op, hi, lo, cl = (Price.from_str(format(number, f".{series.precision}f")) for number in prices)
                if lo.as_decimal() <= 0:
                    raise ValueError
                available = ny_midnight(ts, next_day=True)
                rows.append(Bar(bar_type, op, hi, lo, cl, Quantity.from_int(integer_volume), ts, available))
        except (ArithmeticError, KeyError, RuntimeError, TypeError, ValueError) as exc:
            raise UserError("provider_response", "Yahoo Finance returned invalid US daily candles.") from exc
        return rows


SOURCE = YahooFinance()
