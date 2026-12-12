"""Alpaca historical SIP trades and native bars for US equities."""

from datetime import datetime, timedelta
from decimal import Decimal
from email.utils import parsedate_to_datetime
import json
import os
import re
import time
from urllib.error import HTTPError, URLError
from urllib.parse import urlencode
from urllib.request import HTTPRedirectHandler, Request, build_opener
from zoneinfo import ZoneInfo

from nautilus_trader.model import AggressorSide, Bar, Price, Quantity, TradeId, TradeTick

from ..historical import DAY, EPOCH, SECOND, Event, HistoricalSource, Series, datetime_ns, format_utc, parse_utc
from ..protocol import UserError


MARKET_URL = "https://data.alpaca.markets"
ASSETS_URL = "https://paper-api.alpaca.markets"
MINUTE = 60 * SECOND
SIP_DELAY = 15 * MINUTE
MAX_PAGES = 10_000
MAX_RETRY_DELAY = 65.0
RETRY_BACKOFF = (1.0, 2.0, 4.0)


class NoRedirects(HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None


def http_get(url: str, params: dict, headers: dict) -> tuple[int, dict, bytes]:
    query = f"?{urlencode(params)}" if params else ""
    request = Request(url + query, headers=headers)
    try:
        with build_opener(NoRedirects()).open(request, timeout=15) as response:
            # The longest documented page has 10,000 rows. Bound the body even
            # if a server sends an invalid HTTP response.
            return response.status, dict(response.headers.items()), response.read(16 * 1024 * 1024 + 1)
    except HTTPError as exc:
        with exc:
            return exc.code, dict(exc.headers.items()), b""
    except (URLError, TimeoutError, OSError) as exc:
        raise UserError("provider_transient", "Alpaca could not be reached. Retry the request.") from exc


def retry_delay(headers: dict, default: float, now_ns: int) -> float:
    headers = {key.lower(): value for key, value in headers.items()}
    now = now_ns / SECOND
    if value := headers.get("retry-after"):
        try:
            return float(value)
        except ValueError:
            try:
                return max(0.0, parsedate_to_datetime(value).timestamp() - now)
            except (ValueError, OverflowError, TypeError):
                pass
    if value := headers.get("x-ratelimit-reset"):
        try:
            return max(0.0, int(value) - now)
        except ValueError:
            pass
    return default


def ny_midnight(ns: int, *, next_day: bool = False) -> int:
    ny = ZoneInfo("America/New_York")
    local_day = (EPOCH + timedelta(seconds=ns // SECOND)).astimezone(ny).date()
    if next_day:
        local_day += timedelta(days=1)
    return datetime_ns(datetime.combine(local_day, datetime.min.time(), tzinfo=ny))


def uint(value, bits: int) -> int:
    if type(value) is not int or not 0 <= value < 2**bits:
        raise ValueError("invalid integer field")
    return value


def price(value, places: int) -> Price:
    if not isinstance(value, Decimal) and type(value) is not int:
        raise ValueError("invalid price type")
    number = Decimal(value)
    if not number.is_finite() or not 0 < number <= 1_000_000_000:
        raise ValueError("invalid price")
    formatted = format(number, f".{places}f")
    if number != Decimal(formatted):
        raise ValueError("price exceeds supported precision")
    return Price.from_str(formatted)


def trade(row: dict, ts: int, series: Series, instrument_id) -> TradeTick | None:
    update = row.get("u", "")
    if update not in ("", "corrected", "incorrect", "canceled"):
        raise ValueError("unknown trade update")
    if update in ("incorrect", "canceled"):
        return None
    trade_id = uint(row["i"], 64)
    exchange, tape = row["x"], row["z"]
    if not re.fullmatch(r"[A-Z]", exchange) or tape not in ("A", "B", "C", "N", "O"):
        raise ValueError("invalid exchange or tape")
    size = uint(row["s"], 32)
    if size == 0:
        raise ValueError("invalid trade size")
    # Encode the venue-assigned ID with trade date, tape and exchange. Keep
    # corrections distinguishable and retain all distinct rows in page order.
    date = row["t"][:10].replace("-", "")
    kind = "C" if update == "corrected" else "T"
    qualified = TradeId(f"{kind}{date}-{exchange}{tape}-{trade_id}")
    return TradeTick(instrument_id, price(row["p"], series.precision), Quantity.from_int(size),
                     AggressorSide.NO_AGGRESSOR, qualified, ts, ts)


def bar(row: dict, ts: int, series: Series, bar_type) -> Bar:
    if series.granularity == "1m":
        if ts % MINUTE:
            raise ValueError("unaligned minute bar")
        close_ns = ts + MINUTE
    else:
        if ts != ny_midnight(ts):
            raise ValueError("unaligned daily bar")
        close_ns = ny_midnight(ts, next_day=True)
    o, h, l, c = (price(row[key], series.precision) for key in ("o", "h", "l", "c"))
    if l > min(o, c) or h < max(o, c):
        raise ValueError("invalid OHLC values")
    return Bar(bar_type, o, h, l, c, Quantity.from_int(uint(row["v"], 63)), ts, close_ns)


class Alpaca(HistoricalSource):
    source = "alpaca"
    granularities = ("trades", "1m", "1d")
    max_fetch_ns = 6 * 60 * MINUTE

    def __init__(self, *, fetcher=http_get, clock=time.time_ns, sleep=time.sleep):
        super().__init__(clock=clock)
        self.fetcher = fetcher
        self.sleep = sleep

    def fetch_window_ns(self, series: Series) -> int:
        if series.granularity == "1d":
            return 365 * DAY
        if series.granularity == "1m":
            return 30 * DAY
        return self.max_fetch_ns

    @staticmethod
    def credentials() -> tuple[str, str]:
        return (
            os.environ.get("FINCEPT_NAUTILUS_ALPACA_KEY", "").strip(),
            os.environ.get("FINCEPT_NAUTILUS_ALPACA_SECRET", "").strip(),
        )

    def status(self) -> dict:
        if all(self.credentials()):
            return {"status": "available"}
        return {"status": "missing_key", "reason":
                "Configure the Alpaca paper-account key and secret in Settings > Credentials."}

    def variant(self, granularity: str) -> dict:
        variant = {"feed": "sip", "currency": "USD", "asof": "-", "normalization": 1}
        if granularity == "trades":
            return {**variant, "updates": "historical_valid_prints"}
        return {**variant, "adjustment": "raw", "bar_availability": "bucket_end"}

    def effective_end(self, series: Series, now_ns: int) -> int:
        cutoff = now_ns - SIP_DELAY
        if series.granularity == "1m":
            return cutoff - cutoff % MINUTE
        if series.granularity == "1d":
            return ny_midnight(cutoff)
        return cutoff

    def request(self, url: str, params: dict, headers: dict) -> dict:
        for default in (*RETRY_BACKOFF, None):
            code, response_headers, body = self.fetcher(url, params, headers)
            if code != 429:
                break
            if default is None:
                raise UserError("provider_rate_limited", "Alpaca rate limit exceeded. Retry later.")
            delay = retry_delay(response_headers, default, self.clock())
            if not 0 <= delay <= MAX_RETRY_DELAY:
                raise UserError("provider_rate_limited", "Alpaca rate limit exceeded. Retry later.")
            self.sleep(delay)

        if code == 401:
            raise UserError("provider_auth", "Alpaca rejected the API credentials. Check the paper-account key and secret.")
        if code == 403:
            raise UserError("unavailable", "Alpaca denied access. Check the API credentials and historical SIP permissions.")
        if code == 404:
            raise UserError("unknown_symbol", "Alpaca does not recognize the requested US equity symbol.")
        if code >= 500:
            raise UserError("provider_transient", "Alpaca returned a temporary server error. Retry later.")
        if code != 200:
            raise UserError("provider_response", "Alpaca rejected the historical data request.")
        try:
            if len(body) > 16 * 1024 * 1024:
                raise ValueError
            payload = json.loads(body, parse_float=Decimal)
            if not isinstance(payload, dict):
                raise ValueError
        except (ValueError, TypeError, RecursionError) as exc:
            raise UserError("provider_response", "Alpaca returned an invalid JSON payload.") from exc
        return payload

    def fetch(self, series: Series, start: int, end: int, now_ns: int) -> list[Event]:
        key, secret = self.credentials()
        if not key or not secret:
            raise UserError("missing_key", "Configure the Alpaca paper-account key and secret.")
        headers = {"APCA-API-KEY-ID": key, "APCA-API-SECRET-KEY": secret}
        params = {
            "start": format_utc(start), "end": format_utc(end - 1), "feed": "sip",
            "limit": 10_000, "sort": "asc", "currency": "USD", "asof": "-",
        }
        bar_type = series.bar_type
        instrument_id = series.instrument.id
        field = "bars" if bar_type else "trades"
        if bar_type:
            params.update(timeframe="1Min" if series.granularity == "1m" else "1Day", adjustment="raw")
        url = f"{MARKET_URL}/v2/stocks/{series.symbol}/{field}"
        rows = []
        seen_tokens = set()
        previous = -1
        for _ in range(MAX_PAGES):
            page = self.request(url, params, headers)
            try:
                raw = page[field]
                if raw is None:
                    raw = []
                if page["symbol"] != series.symbol or not isinstance(raw, list) or page.get("currency", "USD") != "USD":
                    raise ValueError
                for row in raw:
                    ts = parse_utc(row["t"])
                    if not start <= ts < end:
                        continue
                    if ts < previous or (bar_type and ts == previous):
                        raise ValueError
                    previous = ts
                    event = bar(row, ts, series, bar_type) if bar_type else trade(row, ts, series, instrument_id)
                    if event is not None:
                        rows.append(event)
                token = page["next_page_token"]
                if token is None:
                    break
                if not isinstance(token, str) or not token or token in seen_tokens:
                    raise ValueError
                seen_tokens.add(token)
                params["page_token"] = token
            except (ArithmeticError, ValueError, TypeError, KeyError, RuntimeError) as exc:
                raise UserError("provider_response", "Alpaca returned malformed rows or invalid pagination.") from exc
        else:
            raise UserError("provider_response", "Alpaca pagination did not finish. Request a shorter range.")

        if previous < 0:
            asset = self.request(f"{ASSETS_URL}/v2/assets/{series.symbol}", {}, headers)
            if asset.get("symbol") != series.symbol or asset.get("class") != "us_equity":
                raise UserError("unknown_symbol", "Alpaca does not recognize the requested US equity symbol.")
        return rows


SOURCE = Alpaca()
