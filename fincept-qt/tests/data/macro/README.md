# Public macro recordings

- `world-bank-us-gdp.json`: World Bank WDI U.S. GDP for 2023–2025 (`NY.GDP.MKTP.CD`).
- `akshare-gdp.json`: the three 2026 quarters from AKShare 1.20.36 `macro_china_gdp`, with only the period and year-to-date growth columns retained.
- `bis-policy-rates.csv`: selected rows from the BIS `WS_CBPOL` CSV for the U.S., China and euro area. The sample includes consecutive U.S. rate changes and repeated values.
- `ecb-2y-10y.csv`: ECB Data Portal AAA spot 2Y and 10Y yields.

Public responses were collected on 2026-12-06. The FRED unit test uses constructed observations with the documented response shape to cover positive inversion and an unmatched tenor without an API key.
