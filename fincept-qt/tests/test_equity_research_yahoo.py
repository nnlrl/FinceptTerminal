"""Replay a recorded yfinance 0.2.66 response through the script's dataset entry point."""
import json
import unittest
from pathlib import Path
from types import SimpleNamespace

from pandas import DataFrame

import equity_research_yahoo as provider


class EquityResearchYahooTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        path = Path(__file__).parent / "data" / "equity_research" / "aapl-yfinance.json"
        cls.record = json.loads(path.read_text())

    def ticker(self):
        data = {key: DataFrame(**value) if isinstance(value, dict) and "columns" in value else value
                for key, value in self.record.items()}
        data["ticker"] = data["symbol"]
        data["info"] = {}

        data["option_chain"] = lambda expiry: SimpleNamespace(
            **{key: DataFrame(**value) if key in ("puts", "calls") else value
               for key, value in self.record["option_chain"].items() if key != "expiration"})
        return SimpleNamespace(**data)

    def test_analyst_overview_uses_provider_surprises(self):
        data = provider.get_dataset(self.ticker(), "analyst", "AAPL", "", 1)
        self.assertEqual(data["price_targets"]["mean"], 347.35843)
        self.assertEqual(data["recommendation_trend"][0]["strong_buy"], 6)
        self.assertEqual(data["estimates"][0]["eps_revisions"]["down_last_7_days"], 1)
        self.assertEqual(data["earnings_history"][0]["eps_difference"], 0.17)
        self.assertEqual(data["earnings_history"][0]["surprise_pct"], 6.34)
        self.assertEqual(len(data["upgrades_downgrades"]), 1)
        self.assertEqual(data["upgrades_downgrades_total"], 4)

    def test_ownership_preserves_nulls_and_reported_net_activity(self):
        data = provider.get_dataset(self.ticker(), "ownership", "AAPL", "", 2)
        self.assertAlmostEqual(data["breakdown"]["insiders_pct"], 1.686)
        self.assertAlmostEqual(data["institutional_holders"][0]["pct_held"], 7.96)
        self.assertEqual(data["insider_transactions"][0]["ownership"], "direct")
        self.assertEqual(data["insider_transactions_total"], 4)
        self.assertEqual(len(data["insider_transactions"]), 2)
        self.assertEqual(data["insider_activity"]["net_shares"], 327026)
        self.assertEqual(data["insider_activity"]["net_count"], 34)
        self.assertIsNone(data["insider_roster"][0]["shares_indirect"])

    def test_options_keeps_quote_and_trade_times_separate(self):
        data = provider.get_dataset(self.ticker(), "options", "AAPL", "2026-12-07", 0)
        self.assertEqual(data["underlying"]["price"], 345.87)
        self.assertEqual(data["underlying"]["last_trade_time"], "2026-12-04T21:00:01Z")
        call = next(row for row in data["contracts"] if row["contract"] == "AAPL261207C00345000")
        self.assertEqual(call["bid"], 2.48)
        self.assertEqual(call["last_trade_time"], "2026-12-04T20:59:57Z")
        self.assertGreater(len(data["expirations"]), 1)

    def test_unlisted_expiration_is_an_error(self):
        with self.assertRaisesRegex(ValueError, "does not list"):
            provider.get_dataset(self.ticker(), "options", "AAPL", "2099-12-07", 0)


if __name__ == "__main__":
    unittest.main()
