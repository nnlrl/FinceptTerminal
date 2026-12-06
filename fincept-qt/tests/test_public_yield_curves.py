"""Recorded provider contracts for public yield curves.

Run with python3 -m unittest discover -s tests -p test_public_yield_curves.py.
"""

import json
import sys
import unittest
from pathlib import Path
from datetime import date
from io import BytesIO
from urllib.error import HTTPError
from urllib.parse import parse_qs, urlparse
from unittest.mock import patch

TESTS = Path(__file__).resolve().parent
FIXTURES = TESTS / "data" / "yield_curves"
sys.path.insert(0, str(TESTS.parent / "scripts" / "derivatives"))

import deriv_market
import public_yield_curves


class TreasuryTests(unittest.TestCase):
    def test_derivatives_uses_official_xml_when_csv_moved(self):
        xml = (FIXTURES / "treasury.xml").read_text()

        def open_response(request, **kwargs):
            url = request.full_url
            if "/pages/xml?" in url:
                return BytesIO(xml.encode())
            raise HTTPError(url, 404, "Not found", None, None)

        with patch.object(public_yield_curves, "urlopen", side_effect=open_response):
            result = deriv_market.cmd_treasury(["--year", "2026"])

        self.assertTrue(result["ok"], result)
        self.assertEqual(result["date"], "2026-12-03")
        self.assertEqual(result["prev_date"], "2026-12-02")
        ten = result["tenors"].index(10)
        self.assertEqual(result["yields"][ten], 5.08)
        self.assertEqual(result["prev_yields"][ten], 5.07)


class DashboardTests(unittest.TestCase):
    def test_ecb_preserves_latest_same_day_spot_rates(self):
        csv = (FIXTURES / "ecb.csv").read_bytes()
        with patch.object(public_yield_curves, "urlopen", side_effect=lambda *a, **k: BytesIO(csv)):
            reply = public_yield_curves.load_curve("ecb", date(2026, 12, 1), date(2026, 12, 3))

        actual = reply["data"]
        self.assertEqual(actual["date"], "2026-12-03")
        self.assertEqual([row["date"] for row in actual["rows"]], ["2026-12-01", "2026-12-02", "2026-12-03"])
        points = {p["years"]: p["rate"] for p in actual["points"]}
        self.assertAlmostEqual(points[10], 3.3089393307)
        self.assertAlmostEqual(points[2], 3.0441477283)

    def test_china_selects_government_rows_and_leaves_unquoted_tenors_missing(self):
        html = (FIXTURES / "chinabond.html").read_bytes()
        with patch.object(public_yield_curves, "urlopen", side_effect=lambda *a, **k: BytesIO(html)):
            reply = public_yield_curves.load_curve("chinabond", date(2026, 12, 1), date(2026, 12, 6))

        latest = reply["data"]["rows"][-1]
        self.assertEqual(latest["date"], "2026-12-04")
        self.assertEqual(latest["year_10"], 1.5580)
        self.assertEqual(latest["month_3"], 1.1696)
        self.assertNotIn("year_2", latest)

    def test_treasury_csv_uses_requested_days_in_chronological_order(self):
        csv = (FIXTURES / "treasury.csv").read_bytes()
        with patch.object(public_yield_curves, "urlopen", side_effect=lambda *a, **k: BytesIO(csv)):
            reply = public_yield_curves.load_curve("treasury", date(2026, 12, 2), date(2026, 12, 6))

        rows = reply["data"]["rows"]
        self.assertEqual([row["date"] for row in rows], ["2026-12-02", "2026-12-03"])
        self.assertEqual(rows[-1]["year_10"], 5.08)
        self.assertEqual(rows[-1]["year_2"], 4.86)
        self.assertEqual(reply["meta"]["as_of"], "2026-12-03T00:00:00Z")

    def test_fred_combines_keyed_series_and_ignores_unquoted_observations(self):
        def open_response(request, **kwargs):
            query = parse_qs(urlparse(request.full_url).query)
            self.assertEqual(query["api_key"], ["fake-key"])
            self.assertEqual(query["observation_start"], ["2026-12-01"])
            self.assertEqual(query["observation_end"], ["2026-12-03"])
            value = {"DGS2": "3.80", "DGS10": "4.11", "DGS3MO": "4.20"}.get(query["series_id"][0], ".")
            return BytesIO(json.dumps({"observations": [{"date": "2026-12-03", "value": value}]}).encode())

        with patch.dict("os.environ", {"FRED_API_KEY": "fake-key"}):
            with patch.object(public_yield_curves, "urlopen", side_effect=open_response):
                reply = public_yield_curves.load_curve("fred", date(2026, 12, 1), date(2026, 12, 3))

        self.assertEqual(reply["data"]["rows"], [
            {"date": "2026-12-03", "year_2": 3.80, "year_10": 4.11, "month_3": 4.20},
        ])
