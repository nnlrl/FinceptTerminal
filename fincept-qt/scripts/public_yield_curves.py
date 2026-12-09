"""Public sovereign yield observations, expressed in percent by date and tenor."""

import csv
import json
import math
import os
import sys
from concurrent.futures import ThreadPoolExecutor
from datetime import date, datetime, timedelta
from html.parser import HTMLParser
from io import StringIO
from urllib.error import HTTPError
from urllib.parse import urlencode
from urllib.request import Request, urlopen
from xml.etree import ElementTree

TREASURY = "https://home.treasury.gov/resource-center/data-chart-center/interest-rates"
TREASURY_CSV = (TREASURY + "/daily-treasury-rates.csv/{year}/all?"
                "type=daily_treasury_yield_curve&field_tdr_date_value={year}&page&_format=csv")
TREASURY_XML = TREASURY + "/pages/xml?data=daily_treasury_yield_curve&field_tdr_date_value={year}"

# Normalized key, maturity in years, CSV display label, XML field.
TREASURY_TENORS = (
    ("month_1", 1 / 12, "1 Mo", "BC_1MONTH"),
    ("month_1_5", 1.5 / 12, "1.5 Month", "BC_1_5MONTH"),
    ("month_2", 2 / 12, "2 Mo", "BC_2MONTH"),
    ("month_3", 0.25, "3 Mo", "BC_3MONTH"),
    ("month_4", 4 / 12, "4 Mo", "BC_4MONTH"),
    ("month_6", 0.5, "6 Mo", "BC_6MONTH"),
    ("year_1", 1, "1 Yr", "BC_1YEAR"),
    ("year_2", 2, "2 Yr", "BC_2YEAR"),
    ("year_3", 3, "3 Yr", "BC_3YEAR"),
    ("year_5", 5, "5 Yr", "BC_5YEAR"),
    ("year_7", 7, "7 Yr", "BC_7YEAR"),
    ("year_10", 10, "10 Yr", "BC_10YEAR"),
    ("year_20", 20, "20 Yr", "BC_20YEAR"),
    ("year_30", 30, "30 Yr", "BC_30YEAR"),
)


class ProviderError(Exception):
    """A safe, user-facing error that omits request URLs and credentials."""


def read_response(url: str, provider: str) -> str:
    try:
        request = Request(url, headers={"User-Agent": "Mozilla/5.0 (compatible; FinceptTerminal)"})
        with urlopen(request, timeout=12) as response:
            return response.read().decode("utf-8-sig")
    except HTTPError as exc:
        exc.close()
        raise ProviderError(f"{provider} returned HTTP {exc.code}.") from None
    except OSError:
        raise ProviderError(f"{provider} could not be reached.") from None
    except UnicodeError:
        raise ProviderError(f"{provider} returned unreadable data.") from None


def finite(value: object) -> float | None:
    try:
        rate = float(value)
    except (TypeError, ValueError):
        return None
    return rate if math.isfinite(rate) else None


def treasury_rows(text: str, is_xml: bool) -> list[dict]:
    if is_xml:
        ns = {"m": "http://schemas.microsoft.com/ado/2007/08/dataservices/metadata",
              "d": "http://schemas.microsoft.com/ado/2007/08/dataservices"}
        try:
            root = ElementTree.fromstring(text)
        except ElementTree.ParseError:
            raise ProviderError("U.S. Treasury XML returned malformed data.") from None
        records = [{node.tag.rsplit("}", 1)[-1]: node.text for node in fields.findall("d:*", ns)}
                   for fields in root.findall(".//m:properties", ns)]
    else:
        records = csv.DictReader(StringIO(text))

    rows = []
    for record in records:
        try:
            day = (date.fromisoformat(record["NEW_DATE"][:10]) if is_xml
                   else datetime.strptime(record["Date"], "%m/%d/%Y").date())
        except (KeyError, TypeError, ValueError):
            continue
        rates = {key: rate for key, _, label, xml in TREASURY_TENORS
                 if (rate := finite(record.get(xml if is_xml else label))) is not None}
        if len(rates) >= 4:
            rows.append({"date": day.isoformat(), **rates})
    return sorted(rows, key=lambda row: row["date"])


def treasury_year(year: int) -> list[dict]:
    errors = []
    for template, is_xml in ((TREASURY_CSV, False), (TREASURY_XML, True)):
        provider = "U.S. Treasury XML" if is_xml else "U.S. Treasury CSV"
        try:
            rows = treasury_rows(read_response(template.format(year=year), provider), is_xml)
            if rows:
                return rows
            errors.append(f"{provider} returned no usable observations for {year}.")
        except ProviderError as exc:
            errors.append(str(exc))
    raise ProviderError(" ".join(errors))


def treasury_range(start: date, end: date) -> list[dict]:
    years = range(start.year, end.year + 1)
    rows = []
    with ThreadPoolExecutor(max_workers=3) as pool:
        for year, future in zip(years, [pool.submit(treasury_year, year) for year in years]):
            try:
                rows.extend(future.result())
            except ProviderError:
                # An active-year feed may not exist before the first trading
                # day, but the previous year's history is still usable.
                if not (year == end.year and end.month == 1 and end.day <= 7 and rows):
                    raise
    return rows


FRED = "https://api.stlouisfed.org/fred/series/observations"
FRED_TENORS = {"DGS1MO": "month_1", "DGS3MO": "month_3", "DGS6MO": "month_6", "DGS1": "year_1",
               "DGS2": "year_2", "DGS3": "year_3", "DGS5": "year_5", "DGS7": "year_7",
               "DGS10": "year_10", "DGS20": "year_20", "DGS30": "year_30"}


def fred_rows(start: date, end: date, tenors: set[str] | None = None) -> list[dict]:
    credential = os.environ.get("FRED_API_KEY", "").strip()
    if not credential:
        raise ProviderError("Add FRED_API_KEY in Settings › Credentials.")

    def observations(series_id: str) -> list:
        query = urlencode({"series_id": series_id, "api_key": credential, "file_type": "json",
                           "observation_start": start.isoformat(), "observation_end": end.isoformat()})
        try:
            reply = json.loads(read_response(FRED + "?" + query, "FRED"))
        except ValueError:
            raise ProviderError("FRED returned an unreadable observation response.") from None
        if not isinstance(reply, dict) or not isinstance(reply.get("observations"), list):
            raise ProviderError("FRED returned an unreadable observation response.")
        return reply["observations"]

    daily = {}
    selected = {series: key for series, key in FRED_TENORS.items() if tenors is None or key in tenors}
    with ThreadPoolExecutor(max_workers=4) as pool:
        for key, points in zip(selected.values(), pool.map(observations, selected)):
            for obs in points:
                if not isinstance(obs, dict):
                    continue
                day = obs.get("date")
                rate = finite(obs.get("value"))
                if isinstance(day, str) and rate is not None:
                    daily.setdefault(day, {"date": day})[key] = rate
    return list(daily.values())


ECB_YC = "https://data-api.ecb.europa.eu/service/data/YC/B.U2.EUR.4F.G_N_A.SV_C_YM."
ECB_TENORS = {"SR_3M": "month_3", "SR_6M": "month_6", "SR_1Y": "year_1", "SR_2Y": "year_2",
              "SR_3Y": "year_3", "SR_5Y": "year_5", "SR_7Y": "year_7", "SR_10Y": "year_10",
              "SR_20Y": "year_20", "SR_30Y": "year_30"}


def ecb_rows(start: date, end: date, tenors: set[str] | None = None) -> list[dict]:
    today = date.today()
    params = {"format": "csvdata"}
    # ECB's open-ended startPeriod queries can return HTTP 503 for recent
    # dates. Twenty observations per tenor cover this 21-day business-day
    # window. load_curve applies the requested date bounds to the response.
    if start >= today - timedelta(days=21) and end >= today - timedelta(days=7):
        params["lastNObservations"] = 20
    else:
        params["startPeriod"] = start.isoformat()
        if end < today - timedelta(days=7):
            params["endPeriod"] = end.isoformat()
    query = urlencode(params)
    selected = {series: key for series, key in ECB_TENORS.items() if tenors is None or key in tenors}
    text = read_response(ECB_YC + "+".join(selected) + "?" + query, "ECB")
    daily = {}
    for obs in csv.DictReader(StringIO(text)):
        key = selected.get(obs.get("DATA_TYPE_FM"))
        day = obs.get("TIME_PERIOD", "")
        rate = finite(obs.get("OBS_VALUE"))
        if key and rate is not None:
            daily.setdefault(day, {"date": day})[key] = rate
    return list(daily.values())


CHINABOND = "https://yield.chinabond.com.cn/cbweb-pbc-web/pbc/historyQuery"
CHINA_TENORS = {"3月": "month_3", "6月": "month_6", "1年": "year_1", "3年": "year_3",
                "5年": "year_5", "7年": "year_7", "10年": "year_10", "30年": "year_30"}


class ChinaBondTable(HTMLParser):
    """Read the rows of the ChinaBond table used by AKShare bond_china_yield."""

    def __init__(self):
        super().__init__()
        self.row = []
        self.cell = None
        self.header = []
        self.curves = []

    def handle_starttag(self, tag, attrs):
        if tag == "tr":
            self.row = []
        elif tag in {"td", "th"}:
            self.cell = []

    def handle_data(self, data):
        if self.cell is not None:
            self.cell.append(data)

    def handle_endtag(self, tag):
        if tag in {"td", "th"} and self.cell is not None:
            self.row.append("".join(self.cell).strip())
            self.cell = None
        elif tag == "tr":
            if self.row[:2] == ["曲线名称", "日期"]:
                self.header = self.row
            elif self.header and len(self.row) == len(self.header) and self.row[0] == "中债国债收益率曲线":
                rates = {CHINA_TENORS[tenor]: rate for tenor, value in zip(self.header[2:], self.row[2:])
                         if tenor in CHINA_TENORS and (rate := finite(value)) is not None}
                self.curves.append({"date": self.row[1], **rates})


def china_rows(start: date, end: date) -> list[dict]:
    rows = []
    while start <= end:
        # The underlying ChinaBond service accepts less than one year per request.
        chunk_end = min(start + timedelta(days=350), end)
        query = urlencode({"startDate": start.isoformat(), "endDate": chunk_end.isoformat(),
                           "gjqx": "0", "qxId": "ycqx", "locale": "cn_ZH"})
        table = ChinaBondTable()
        table.feed(read_response(CHINABOND + "?" + query, "ChinaBond"))
        if not table.header:
            raise ProviderError("ChinaBond returned an unreadable yield curve table.")
        rows.extend(table.curves)
        start = chunk_end + timedelta(days=1)
    return rows


def load_curve(source: str, start: date, end: date, tenors: set[str] | None = None) -> dict:
    """Fetch dated curves. A tenor selection permits partially quoted days."""
    try:
        load = _LOADERS[source]
        rows = load(start, end, tenors) if source in {"fred", "ecb"} else load(start, end)
        rows = sorted(
            (row for row in rows if start.isoformat() <= row["date"] <= end.isoformat()
             and (tenors is not None or len(row) >= 3)),
            key=lambda row: row["date"],
        )
        if tenors is not None:
            rows = [{key: value for key, value in row.items() if key == "date" or key in tenors} for row in rows]
        if not rows:
            raise ProviderError("The selected source returned no usable curve observations for this period.")
    except ProviderError as exc:
        return {"success": False, "message": str(exc)}

    latest = rows[-1]
    day = latest["date"]
    data = {"rows": rows}
    if source == "ecb":
        data.update(date=day, points=[{"years": years, "rate": latest[key]}
                                      for key, years, _, _ in TREASURY_TENORS if key in latest])
    return {"success": True, "data": data, "meta": {"as_of": day + "T00:00:00Z"}}


_LOADERS = {"treasury": treasury_range, "fred": fred_rows, "ecb": ecb_rows, "chinabond": china_rows}


def main():
    try:
        _, source, start_text, end_text = sys.argv
        start, end = date.fromisoformat(start_text), date.fromisoformat(end_text)
        if start > end or (end - start).days > 400 or source not in _LOADERS:
            raise ValueError
    except ValueError:
        message = "Invalid yield curve source or date range."
        result = {"success": False, "message": message}
    else:
        try:
            result = load_curve(source, start, end)
            if result["success"]:
                print(json.dumps(result, allow_nan=False))
                return
        except Exception:
            result = {"success": False, "message": "The yield curve data script could not complete. Try again."}
    result["error"] = result["message"]
    print(json.dumps(result, allow_nan=False))


if __name__ == "__main__":
    main()
