"""Public macro providers for the terminal's existing macro dataset envelopes."""

import csv
import json
import re
import sys
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from datetime import date, datetime, timedelta, timezone
from io import StringIO
from urllib.parse import urlencode

from fincept_json import stdout_to_stderr
from public_yield_curves import ProviderError, finite, load_curve, read_response


@dataclass(frozen=True)
class Indicator:
    slug: str
    code: str
    name: str
    unit: str
    category: str
    frequency: str = "Annual"
    value_column: str = ""


WDI = (
    Indicator("gdp", "NY.GDP.MKTP.CD", "Nominal GDP", "Current USD", "National Accounts"),
    Indicator("real-gdp-growth", "NY.GDP.MKTP.KD.ZG", "Real GDP Growth", "% YoY", "National Accounts"),
    Indicator("cpi-inflation", "FP.CPI.TOTL.ZG", "Consumer Price Inflation", "% YoY", "Prices"),
    Indicator("unemployment-rate", "SL.UEM.TOTL.ZS", "Unemployment (ILO Estimate)", "% of labour force", "Labour"),
    Indicator("population", "SP.POP.TOTL", "Population", "People", "Population"),
)
CHINA = (
    Indicator("real-gdp-growth", "macro_china_gdp", "GDP Growth (Year to Date)", "% YoY", "National Accounts",
              "Quarterly", "国内生产总值-同比增长"),
    Indicator("cpi-inflation", "macro_china_cpi", "Consumer Price Inflation", "% YoY", "Prices",
              "Monthly", "全国-同比增长"),
    Indicator("manufacturing-pmi", "macro_china_pmi", "Manufacturing PMI", "Index", "Industry",
              "Monthly", "制造业-指数"),
)
# The market registry and user-facing country slugs are separate from the BIS codes.
MARKETS = {
    "us": ("united-states", "United States", "US", "treasury"),
    "cn": ("china", "China", "CN", "chinabond"),
    "eu": ("euro-area", "Euro Area", "XM", "ecb"),
}


def success(name, rows, **meta):
    return {"success": True, "data": {name: rows, "total_count": len(rows)}, "meta": meta}


def country_matches(market, country):
    slug, name, bis_code, _ = MARKETS[market]
    country = country.strip().casefold().replace("_", "-").replace(" ", "-")
    aliases = {"us": "usa", "cn": "chn", "eu": "eurozone"}
    return not country or country in {market, slug, bis_code.lower(), aliases[market]} or country in name.lower().replace(" ", "-")


def world_bank_points(indicators):
    url = "https://api.worldbank.org/v2/country/USA/indicator/" + ";".join(i.code for i in indicators)
    query = urlencode({"source": 2, "format": "json", "per_page": 1000})
    try:
        metadata, observations = json.loads(read_response(url + "?" + query, "World Bank"))
        if not isinstance(observations, list) or int(metadata["pages"]) > 1:
            raise ValueError
        points = {item.code: {} for item in indicators}
        for row in observations:
            if row["countryiso3code"] != "USA":
                continue
            year = int(row["date"])
            points[row["indicator"]["id"]][(year, "")] = finite(row["value"])
        return points
    except (ValueError, TypeError, KeyError):
        raise ProviderError("World Bank returned unreadable indicator data.") from None


def akshare_points(indicators):
    try:
        import akshare as ak
    except ImportError:
        raise ProviderError("Install the AKShare data package to load China macro indicators.") from None

    def load(item):
        try:
            table = getattr(ak, item.code)()
            return normalize_akshare(table.to_dict("records"), item)
        except Exception:
            # AkShare/network exceptions may contain URLs or multiline diagnostics.
            raise ProviderError(f"AKShare could not load {item.name} from Eastmoney.") from None

    with ThreadPoolExecutor(max_workers=3) as pool:
        return {item.code: points for item, points in zip(indicators, pool.map(load, indicators))}


def normalize_akshare(records, item):
    period_col = "季度" if item.frequency == "Quarterly" else "月份"
    pattern = r"(\d{4})年(?:第)?(?:1[-—–])?([1-4])季度" if item.frequency == "Quarterly" else r"(\d{4})年(\d{1,2})月份?"
    points = {}
    for row in records:
        match = re.fullmatch(pattern, str(row[period_col]).strip())
        if match:
            year, period = map(int, match.groups())
            if item.frequency == "Monthly" and not 1 <= period <= 12:
                continue
            label = f"Q{period}" if item.frequency == "Quarterly" else f"{period:02d}"
            points[(year, label)] = finite(row[item.value_column])
    if records and not points:
        raise ValueError("Unrecognized AkShare period format")
    return points


def series_provider(provider, operation, query):
    if operation == "series/countries":
        return success("countries", [{"country": "united-states", "row_count": len(WDI)},
                                     {"country": "china", "row_count": len(CHINA)}])

    market = "cn" if provider == "akshare" else "us"
    indicators = CHINA if market == "cn" else WDI
    country = query.get("country", "")
    if not country_matches(market, country):
        raise ProviderError("The selected macro source does not cover this country.")
    category = query.get("category", "").casefold()
    slug = (query.get("indicator") or query.get("series_id") or "").casefold()
    indicators = [item for item in indicators if category in item.category.casefold() and
                  (not slug or slug in {item.slug, item.code.casefold()})]
    list_name = "series" if operation == "series" else "indicators"
    rows = []
    if not indicators:
        return success(list_name, rows)

    first_year = int(query.get("year_from", 0))
    last_year = int(query.get("year_to", 9999))
    if first_year > last_year:
        raise ProviderError("The macro year range is invalid.")
    limit = min(1000, max(1, int(query.get("limit", 1000))))
    points = akshare_points(indicators) if market == "cn" else world_bank_points(indicators)
    for item in indicators:
        history = sorted((point, value) for point, value in points[item.code].items() if value is not None)
        info = {"series_id": item.code, "name": item.name, "unit": item.unit,
                "category": item.category, "frequency": item.frequency, "slug": item.slug}
        if operation == "series":
            if query.get("latest_only") == "true":
                history = [(point, value) for point, value in history if first_year <= point[0] <= last_year][-1:]
            else:
                history = sorted((point, value) for point, value in points[item.code].items()
                                 if first_year <= point[0] <= last_year)
            rows.extend({**info, "year": year, "period": period, "value": value} for (year, period), value in history)
        elif history:
            first = " ".join(filter(None, map(str, history[0][0])))
            last = " ".join(filter(None, map(str, history[-1][0])))
            rows.append({**info, "indicator": item.slug, "data_points": len(history), "date_range": f"{first} – {last}"})
    series_meta = {"unit": indicators[0].unit, "frequency": indicators[0].frequency} if len(indicators) == 1 else {}
    result = success(list_name, rows, **series_meta)
    result["data"][list_name] = rows[:limit]
    return result


def bis_rates(markets, today):
    codes = "+".join(MARKETS[market][2] for market in markets)
    url = "https://stats.bis.org/api/v1/data/BIS,WS_CBPOL,1.0/D." + codes
    query = urlencode({"startPeriod": (today - timedelta(days=1096)).isoformat(), "format": "csv"})
    reader = csv.DictReader(StringIO(read_response(url + "?" + query, "BIS")))
    if not {"REF_AREA", "TIME_PERIOD", "OBS_VALUE"}.issubset(reader.fieldnames or []):
        raise ProviderError("BIS returned unreadable policy-rate data.")
    observations = {MARKETS[market][2]: {} for market in markets}
    for obs in reader:
        code = obs["REF_AREA"]
        day = obs["TIME_PERIOD"]
        rate = finite(obs["OBS_VALUE"])
        if code in observations and day and day <= today.isoformat() and rate is not None:
            observations[code][day] = rate

    rows = []
    for market in markets:
        slug, name, code, _ = MARKETS[market]
        history = sorted(observations[code].items(), reverse=True)
        if not history:
            continue
        last_day, current = history[0]
        move = next((i for i, (_, value) in enumerate(history) if value != current), None)
        rows.append({"country": name, "country_slug": slug, "rate_pct": current, "period": last_day,
                     "rate_since": history[move - 1][0] if move is not None else None,
                     "change_bp": round((current - history[move][1]) * 100, 8) if move is not None else None})
    if markets and not rows:
        raise ProviderError("BIS returned no usable policy-rate observations.")
    return rows


def yield_rows(source, today, tenors):
    result = load_curve(source, today - timedelta(days=21), today, tenors)
    if not result["success"]:
        raise ProviderError(result["message"])
    return result["data"]["rows"]


def inverted(market, today):
    _, country, _, _ = MARKETS[market]
    rows = yield_rows("fred" if market == "us" else "ecb", today, {"year_2", "year_10"})
    # Each input row joins tenors by observation date. An incomplete latest date
    # remains incomplete; an earlier complete observation cannot stand in for it.
    latest = rows[-1]
    rate_2y = latest.get("year_2")
    rate_10y = latest.get("year_10")
    spread = round((rate_2y - rate_10y) * 100, 8) if rate_2y is not None and rate_10y is not None else None
    row = {"country": country, "date": latest["date"], "year_2": rate_2y, "year_10": rate_10y,
           "spread_bp": spread, "inverted": None if spread is None else spread > 0}
    return success("inverted_yields", [row])


def country_detail(market, today):
    slug, _, _, source = MARKETS[market]
    with ThreadPoolExecutor(max_workers=2) as pool:
        rate_future = pool.submit(bis_rates, [market], today)
        curve_future = pool.submit(yield_rows, source, today, {"year_10"})
        rate = rate_future.result()[0]
        curve = curve_future.result()[-1]
    fetched_at = datetime.now(timezone.utc).isoformat(timespec="seconds").replace("+00:00", "Z")
    row = {"country_slug": slug, "bond_10y_yield": curve.get("year_10"), "bond_10y_date": curve["date"],
           "cb_rate": rate["rate_pct"], "cb_rate_date": rate["rate_since"], "cb_observation_date": rate["period"],
           "main_spread_value": None, "fetched_at": fetched_at}
    return success("country_detail", [row], fetched_at=fetched_at)


def fetch(provider, operation, query, today=None):
    """Fetch one registered provider and return the normalized dataset envelope."""
    today = today or date.today()
    try:
        if provider in {"world-bank", "akshare"}:
            return series_provider(provider, operation, query)
        if operation == "central-bank-rates":
            markets = [market for market in MARKETS if country_matches(market, query.get("country", ""))]
            return success("central_bank_rates", bis_rates(markets, today) if markets else [])
        if operation == "country-detail":
            return country_detail(provider, today)
        if operation == "inverted-yields":
            return inverted(provider, today)
    except ProviderError as exc:
        return {"success": False, "message": str(exc)}
    except (TypeError, ValueError):
        return {"success": False, "message": "Invalid macro data request."}
    return {"success": False, "message": "Unknown macro data request."}


def main():
    try:
        _, provider, operation, args = sys.argv
        query = json.loads(args)
        if not isinstance(query, dict):
            raise ValueError
    except ValueError:
        result = {"success": False, "message": "Invalid macro data request."}
    else:
        try:
            with stdout_to_stderr():
                result = fetch(provider, operation, query)
            if result["success"]:
                print(json.dumps(result, allow_nan=False))
                return
        except Exception:
            result = {"success": False, "message": "The public macro data script could not complete. Try again."}
    result["error"] = result["message"]
    print(json.dumps(result, allow_nan=False))


if __name__ == "__main__":
    main()
