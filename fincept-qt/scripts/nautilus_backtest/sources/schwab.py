"""Schwab Market Data API regular-session native bars."""

from datetime import datetime, timedelta
from decimal import Decimal
import json
import os
import time
from urllib.error import HTTPError, URLError
from urllib.parse import urlencode
from urllib.request import HTTPRedirectHandler, Request, build_opener
from zoneinfo import ZoneInfo

from nautilus_trader.model import Bar, Price, Quantity

from ..historical import DAY, EPOCH, MAX_NS, SECOND, HistoricalSource, datetime_ns
from ..protocol import UserError


PRICE_HISTORY = "https://api.schwabapi.com/marketdata/v1/pricehistory"
ACCESS_TOKEN_ENV = "FINCEPT_NAUTILUS_SCHWAB_ACCESS_TOKEN"
STATUS_ENV = "FINCEPT_NAUTILUS_SCHWAB_STATUS"
MINUTE = 60 * SECOND
MILLISECOND = SECOND // 1000
# Provisional client guard based on published community observations. The
# account-specific boundary is pending live acceptance (NNL-181 / NNL-185).
MINUTE_LOOKBACK = 48 * DAY
MAX_RESPONSE = 4 * 1024 * 1024


class NoRedirects(HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None


def http_get(params: dict, access_token: str) -> tuple[int, bytes]:
    request = Request(f"{PRICE_HISTORY}?{urlencode(params)}", headers={
        "Accept": "application/json",
        "Authorization": f"Bearer {access_token}",
    })
    try:
        with build_opener(NoRedirects()).open(request, timeout=15) as response:
            return response.status, response.read(MAX_RESPONSE + 1)
    except HTTPError as exc:
        with exc:
            return exc.code, b""
    except (URLError, TimeoutError, OSError) as exc:
        raise UserError("provider_transient", "Schwab could not be reached. Retry the request.") from exc


def ny_midnight(ns: int, *, next_day: bool = False) -> int:
    ny = ZoneInfo("America/New_York")
    day = (EPOCH + timedelta(seconds=ns // SECOND)).astimezone(ny).date()
    day += timedelta(days=next_day)
    return datetime_ns(datetime.combine(day, datetime.min.time(), tzinfo=ny))


def price(value, precision: int) -> Price:
    if type(value) not in (int, Decimal):
        raise ValueError("invalid price")
    number = Decimal(value)
    if not number.is_finite() or not 0 < number <= 1_000_000_000:
        raise ValueError("invalid price")
    normalized = format(number, f".{precision}f")
    if Decimal(normalized) != number:
        raise ValueError("price exceeds supported precision")
    return Price.from_str(normalized)


class Schwab(HistoricalSource):
    source = "schwab"
    granularities = ("1m", "1d")

    def __init__(self, *, fetcher=http_get, clock=time.time_ns):
        super().__init__(clock=clock)
        self.fetcher = fetcher

    def status(self) -> dict:
        state = os.environ.get(STATUS_ENV, "")
        if state == "available" or os.environ.get(ACCESS_TOKEN_ENV):
            return {"status": "available"}
        if state == "login_required":
            return {"status": "unavailable", "reason": "Sign in to Schwab in Settings > Credentials."}
        if state == "storage_error":
            return {"status": "unavailable", "reason": "Schwab credentials could not be read from secure storage."}
        return {"status": "missing_key", "reason": "Configure the Schwab app key and secret in Settings > Credentials."}

    def variant(self, granularity: str) -> dict:
        return {"feed": "schwab_price_history", "session": "regular", "currency": "USD",
                "adjustment": "provider_default", "bar_availability": "bucket_end", "normalization": 1}

    def effective_range(self, series, start: int, end: int, now_ns: int) -> tuple[int, int]:
        cutoff = now_ns - now_ns % MINUTE if series.granularity == "1m" else ny_midnight(now_ns)
        if end > cutoff:
            raise UserError("out_of_range", "Schwab history requires a range ending by the last completed bucket.")
        return start, end

    def fetch_window_ns(self, series) -> int:
        return 7 * DAY if series.granularity == "1m" else 365 * DAY

    def fetch(self, series, start: int, end: int, now_ns: int) -> list[Bar]:
        minute = series.granularity == "1m"
        if minute and start < (now_ns - MINUTE_LOOKBACK) // MINUTE * MINUTE:
            raise UserError("out_of_range", "Uncached Schwab 1-minute history is limited to a provisional 48-day window.")
        access_token = os.environ.get(ACCESS_TOKEN_ENV, "")
        if not access_token:
            raise UserError("schwab_refresh_required", "Schwab access expired. Sign in to Schwab in Settings > Credentials.")
        params = {
            "symbol": series.symbol, "periodType": "day" if minute else "year",
            "frequencyType": "minute" if minute else "daily", "frequency": 1,
            "startDate": start // MILLISECOND, "endDate": (end - 1) // MILLISECOND,
            "needExtendedHoursData": "false", "needPreviousClose": "false",
        }
        code, body = self.fetcher(params, access_token)
        if code == 401:
            raise UserError("schwab_refresh_required", "Schwab access expired. Sign in to Schwab in Settings > Credentials.")
        if code == 403:
            raise UserError("unavailable", "Schwab denied Market Data access. Check the app's Market Data permissions.")
        if code == 404:
            raise UserError("unknown_symbol", "Schwab did not find the requested US equity symbol.")
        if code == 429:
            raise UserError("provider_rate_limited", "Schwab rate limit exceeded. Retry later.")
        if code >= 500:
            raise UserError("provider_transient", "Schwab returned a temporary server error. Retry later.")
        if code != 200:
            raise UserError("provider_response", "Schwab rejected the historical data request. Check the symbol and range.")
        try:
            if len(body) > MAX_RESPONSE:
                raise ValueError
            payload = json.loads(body, parse_float=Decimal)
            candles = payload["candles"]
            if (payload["symbol"] != series.symbol or not isinstance(candles, list)
                    or payload["empty"] is not (not candles) or payload.get("nextPageToken")):
                raise ValueError
            rows = []
            previous = -1
            bar_type = series.bar_type
            for candle in candles:
                milliseconds = candle["datetime"]
                if type(milliseconds) is not int or not 0 <= milliseconds <= MAX_NS // MILLISECOND:
                    raise ValueError
                ts = milliseconds * MILLISECOND
                if not start <= ts < end:
                    continue
                if ts <= previous or (ts % MINUTE if minute else ts != ny_midnight(ts)):
                    raise ValueError
                previous = ts
                available = ts + MINUTE if minute else ny_midnight(ts, next_day=True)
                opening, high, low, closing = (price(candle[key], series.precision)
                                               for key in ("open", "high", "low", "close"))
                volume = candle["volume"]
                if not low <= min(opening, closing) <= max(opening, closing) <= high or (
                    type(volume) is not int or not 0 <= volume < 2**63
                ):
                    raise ValueError
                rows.append(Bar(bar_type, opening, high, low, closing, Quantity.from_int(volume), ts, available))
        except (ArithmeticError, KeyError, RecursionError, RuntimeError, TypeError, ValueError) as exc:
            raise UserError("provider_response", "Schwab returned invalid historical candles.") from exc
        return rows


SOURCE = Schwab()
