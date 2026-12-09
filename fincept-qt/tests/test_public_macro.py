import json
import sys
from datetime import date
from io import BytesIO
from types import SimpleNamespace
from urllib.parse import parse_qs, urlparse
import unittest
from pathlib import Path
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'scripts'))
from public_macro import fetch

FIXTURES = HERE / 'data' / 'macro'
TODAY = date(2026, 12, 6)


class MacroProviderTest(unittest.TestCase):
    def test_world_bank_gdp_range_and_count(self):
        with patch('public_macro.read_response', return_value=(FIXTURES / 'world-bank-us-gdp.json').read_text()):
            result = fetch('world-bank', 'series', {'country': 'united-states', 'indicator': 'gdp',
                                                      'year_from': '2023', 'year_to': '2025', 'limit': '2'})
        self.assertTrue(result['success'])
        self.assertEqual(result['data']['total_count'], 3)
        self.assertEqual([row['year'] for row in result['data']['series']], [2023, 2024])
        self.assertEqual(result['data']['series'][0]['value'], 27811517000000)
        self.assertEqual(result['meta']['unit'], 'Current USD')


    def test_indicator_catalogue_counts_observations_and_country_scopes(self):
        with patch('public_macro.read_response', return_value=(FIXTURES / 'world-bank-us-gdp.json').read_text()):
            result = fetch('world-bank', 'series/indicators', {'country': 'united-states', 'indicator': 'gdp'})
        self.assertEqual(result['data']['total_count'], 1)
        self.assertEqual(result['data']['indicators'][0]['data_points'], 3)
        self.assertEqual(result['data']['indicators'][0]['date_range'], '2023 – 2025')
        countries = fetch('world-bank', 'series/countries', {})['data']
        self.assertEqual(countries['total_count'], 2)
        self.assertEqual(countries['countries'], [{'country': 'united-states', 'row_count': 5},
                                                   {'country': 'china', 'row_count': 3}])

    def test_akshare_preserves_cumulative_quarter(self):
        payload = json.loads((FIXTURES / 'akshare-gdp.json').read_text())
        table = SimpleNamespace(to_dict=lambda orient: payload)
        client = SimpleNamespace(macro_china_gdp=lambda: table)
        with patch.dict(sys.modules, {'akshare': client}):
            result = fetch('akshare', 'series', {'country': 'china', 'indicator': 'real-gdp-growth',
                                                  'year_from': '2026'})
        self.assertTrue(result['success'], result)
        self.assertEqual([(r['period'], r['value']) for r in result['data']['series']],
                         [('Q1', 5.0), ('Q2', 4.7), ('Q3', 4.6)])
        self.assertEqual(result['meta']['frequency'], 'Quarterly')

    def test_bis_uses_the_previous_distinct_rate(self):
        with patch('public_macro.read_response', return_value=(FIXTURES / 'bis-policy-rates.csv').read_text()):
            result = fetch('bis', 'central-bank-rates', {}, TODAY)
        rows = result['data']['central_bank_rates']
        self.assertEqual(result['data']['total_count'], 3)
        self.assertEqual((rows[0]['rate_pct'], rows[0]['change_bp'], rows[0]['rate_since']),
                         (3.875, 25, '2026-09-17'))
        self.assertEqual((rows[1]['rate_pct'], rows[1]['change_bp'], rows[1]['rate_since']), (3.0, None, None))

    def test_ecb_computes_observed_same_day_spread_even_when_not_inverted(self):
        payload = (FIXTURES / 'ecb-2y-10y.csv').read_bytes()
        with patch('public_yield_curves.urlopen', side_effect=lambda *a, **kw: BytesIO(payload)):
            result = fetch('eu', 'inverted-yields', {}, TODAY)
        self.assertTrue(result['success'], result)
        row = result['data']['inverted_yields'][0]
        self.assertEqual(row['date'], '2026-12-03')
        self.assertEqual(row['year_2'], 3.0441477283)
        self.assertEqual(row['year_10'], 3.3089393307)
        self.assertAlmostEqual(row['spread_bp'], -26.47916024)
        self.assertFalse(row['inverted'])

    def test_fred_missing_key_never_contacts_the_provider(self):
        with patch.dict('os.environ', {'FRED_API_KEY': ''}), patch('public_yield_curves.urlopen') as request:
            result = fetch('us', 'inverted-yields', {}, TODAY)
        self.assertFalse(result['success'], result)
        self.assertIn('FRED_API_KEY', result['message'])
        request.assert_not_called()

    def test_fred_computes_positive_inversion_and_leaves_missing_pairs_null(self):
        def recorded_response(request, **options):
            series = parse_qs(urlparse(request.full_url).query)['series_id'][0]
            return BytesIO(json.dumps({'observations': fred_response[series]}).encode())

        fred_response = {'DGS2': [{'date': '2026-12-02', 'value': '4.1'}],
                         'DGS10': [{'date': '2026-12-02', 'value': '3.9'}]}
        with patch.dict('os.environ', {'FRED_API_KEY': 'test-key'}), \
                patch('public_yield_curves.urlopen', side_effect=recorded_response):
            complete = fetch('us', 'inverted-yields', {}, TODAY)['data']['inverted_yields'][0]
            fred_response['DGS2'].append({'date': '2026-12-03', 'value': '4.0'})
            fred_response['DGS10'].append({'date': '2026-12-03', 'value': '.'})
            incomplete = fetch('us', 'inverted-yields', {}, TODAY)['data']['inverted_yields'][0]
        self.assertEqual((complete['spread_bp'], complete['inverted']), (20, True))
        self.assertEqual((incomplete['date'], incomplete['year_10'], incomplete['spread_bp'], incomplete['inverted']),
                         ('2026-12-03', None, None, None))


if __name__ == '__main__':
    unittest.main()
