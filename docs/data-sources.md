# Public data sources

In the no-auth build, **Settings › Data Sources** shows the configured source for each dataset and market. The catalog in [DataSourceCatalog.cpp](../fincept-qt/src/no_auth/data_sources/DataSourceCatalog.cpp) defines the candidates, default and adapter. The first listed default market handles requests with no market parameter. API keys stay in **Settings › Credentials**. A choice takes effect on the next request, including a manual refresh. The authenticated build uses its existing server routes.

Availability in the terminal depends on the catalog, the adapter and the presence of a local credential. Provider failures affect the request. The following statuses describe the upstream candidates and their access requirements, with remaining adapter work specified in NNL-162–168. “Unpublished” means no verified limit was recorded.

| Dataset | Market and candidates | API key | Update frequency | Limit and terms | Upstream status |
| --- | --- | --- | --- | --- | --- |
| `rates.treasury` | US Treasury CSV with official XML transport fallback (default), FRED DGS series | FRED | Business days | Treasury quota unpublished, FRED series terms apply | Current Treasury CSV accessible, FRED needs a key |
| `rates.euro_curve` | Euro area ECB YC AAA Svensson spot curve | No | Business days | Quota unpublished, ECB source credit | Public |
| `rates.china_curve` | ChinaBond government curve using the endpoint of AKShare’s `bond_china_yield` | No | Business days | Quota unpublished, upstream data terms apply | Public website |
| `volatility.vix_futures` | US Cboe settlement CSV (default), Cboe CDN | No | Trading day settlement. Looks back up to seven calendar days for the latest published VX curve | Quota unpublished, Cboe usage terms | Settlement CSV connected, legacy Cboe CDN futures endpoint blocked |
| `crypto.global` | Global CoinGecko public (default), CoinGecko Demo | Demo | Provider cache | Public variable IP limit, Demo 100/min and 10,000/month, attribution required for Demo | Optional Demo key with the default source. Required when Demo is selected. |
| `crypto.trending` | Global CoinGecko public (default), CoinGecko Demo | Demo | Provider cache | Same CoinGecko quotas and attribution | Optional Demo key with the default source. Required when Demo is selected. |
| `calendar.economic` | US/global Forex Factory (default), Nasdaq economic events. WallstreetCN China macro calendar (AKShare's upstream) | No | Forex Factory publishes only the current US Eastern week. Nasdaq supplies one day per request. WallstreetCN uses Asia/Shanghai calendar dates | Quotas unpublished. Website feeds subject to publisher terms | Connected. Forex Factory does not provide actuals. Nasdaq does not publish importance |
| `macro.upcoming-events` | US/global Forex Factory (default), Nasdaq economic events. WallstreetCN China macro calendar | No | Current week or publisher schedule | Same economic calendar sources and terms | Connected. Sentiment compares comparable actual and forecast or consensus readings |
| `calendar.earnings` | US Nasdaq (default), Finnhub. China Eastmoney disclosures (AKShare upstream) | Finnhub | Daily / on issuer announcement | Nasdaq and Eastmoney quotas unpublished. Finnhub documents one month of free history and new updates | Connected. Eastmoney appointment data supplies dates without EPS |
| `calendar.ipos` | US Nasdaq IPO calendar | No | On announcement or status change | Quota unpublished, Nasdaq website terms | Connected. Dates follow each deal stage |
| `calendar.splits` | US Nasdaq splits calendar | No | On issuer announcement | Quota unpublished, Nasdaq website terms | Connected. Nasdaq publishes effective dates over its rolling window. Optionability is unknown |
| `equity.trades` | U.S. Alpaca IEX trade-by-trade (default) | Alpaca market data ID and secret | Real-time WebSocket, session prints on demand via REST | Basic 30 streaming symbols, 200 historical API calls/minute, Alpaca market-data terms | Available with credentials |
| `equity.orderbook` | U.S. Alpaca IEX top of book (default), one bid and one ask, size in round lots | Alpaca market data ID and secret | Real-time WebSocket | Shares the Basic stream symbol limit with trades | Available with credentials |
| `equity.trades` | China A-shares, Eastmoney split-trade snapshot (default), size in lots | No | Polls the visible Shanghai/Shenzhen stock about every 5 seconds during regular exchange sessions. Uses the recent window from `/api/qt/stock/details/get`. | Public website endpoint. Quota and freshness SLA unpublished. Provider website terms apply. | Provisional. Off-hours shell sample received, and subsequent requests returned connection closed. |
| `equity.orderbook` | China A-shares, Tencent five-level snapshot (default), size in lots | No | Polls the visible Shanghai/Shenzhen stock about every 3 seconds during regular exchange sessions. | Public website endpoint. Quota and freshness SLA unpublished. Provider website terms apply. | Provisional. Production Qt adapter decoded all ten levels off-hours on 2026-12-10. |
| `analyst.overview` | US Yahoo Finance via yfinance | No | On analyst publication | Variable limits, unofficial and for personal use | Yahoo connected |
| `options.chain` | US Yahoo Finance via yfinance (default), Cboe delayed quote CDN | No | Delayed quotes | Variable Yahoo limits, personal use. Cboe market-data terms apply | Yahoo connected, Cboe CDN blocked |
| `ownership.overview` | US Yahoo Finance via yfinance (default), SEC EDGAR filings | No, SEC contact User-Agent | When filings or Yahoo summaries update | Yahoo personal use. SEC Fair Access, max 10 requests/s | Yahoo connected, EDGAR requires holdings adapter |
| `macro.ceic.indicators` | US World Bank WDI (default), IMF DataMapper. China Eastmoney via AKShare | No | Series-specific, often annual for World Bank | Provider terms and source credit apply, quotas unpublished | World Bank and AKShare public, IMF returned 403 |
| `macro.ceic.series` | US World Bank WDI (default), IMF DataMapper. China Eastmoney via AKShare | No | Series-specific | Same as economic indicators | Same as economic indicators |
| `macro.ceic.series.countries` | Public macro country catalogue (US and China), IMF DataMapper | No | Catalogue updates | Same as economic indicators | World Bank public, IMF returned 403 |
| `macro.ceic.series.indicators` | US World Bank WDI (default), IMF DataMapper. China Eastmoney via AKShare | No | Catalogue updates | Same as economic indicators | Same as economic indicators |
| `macro.wgb.central-bank-rates` | US, China and euro area via BIS WS_CBPOL | No | Daily series, rates change on effective dates | Quota unpublished, BIS source and usage terms apply | Public |
| `macro.wgb.country-detail` | US BIS and Treasury, China BIS and ChinaBond, euro area BIS and ECB | No | Policy-rate effective dates and business-day yields | Terms of the underlying series apply | Public series |
| `macro.wgb.inverted-yields` | US FRED 2Y/10Y, euro area ECB YC 2Y/10Y | FRED | Business days | FRED and ECB series terms apply | FRED needs a key, ECB public |
| `macro.wgb.bond-spreads` | National / commercial yield-spread feeds | Paid feeds | Market-specific | Vendor entitlement | Hidden under NNL-161 |
| `macro.wgb.sovereign-cds` | Commercial sovereign CDS feeds | Paid entitlement | Vendor-specific | Vendor licensing | Hidden under NNL-161 |
| `macro.wgb.credit-ratings` | Commercial ratings providers | Paid entitlement | Ratings actions | Vendor licensing | Hidden under NNL-161 |
| `macro.wgb.yield-forecast` | Commercial forecast feeds | Paid entitlement | Vendor-specific | Vendor licensing | Hidden under NNL-161 |
| `maritime.area` | AISStream | Key | Streaming | Account requirements | Hidden under NNL-161, new sign-ups closed in prior research |
| `maritime.history` | Historical AIS services | Paid entitlement | Vendor-specific | Vendor licensing | Hidden under NNL-161 |
| `geopolitics.events` | Global GDELT candidate | No | Endpoint-specific | GDELT data policies | Hidden under NNL-161 |
| `geopolitics.countries` | Global GDELT candidate | No | Endpoint-specific | GDELT data policies | Hidden under NNL-161 |
| `geopolitics.categories` | Global GDELT candidate | No | Endpoint-specific | GDELT data policies | Hidden under NNL-161 |
| `geopolitics.cities` | Global GDELT candidate | No | Endpoint-specific | GDELT data policies | Hidden under NNL-161 |

The A-share panels share a single poll per subscribed symbol and channel. Polling pauses at lunch, on
exchange holidays, and outside the regular sessions. Error recovery backs off and permits a manual
retry while the market is open. The Shanghai and Shenzhen session gate has built-in holiday coverage
for 2025–2027 and accepts extensions through `market_holidays.json`. Beijing is unavailable in both
A-share panels. The production adapters require no Python, broker account, or key.

Equity and Dashboard display the clock time in Asia/Shanghai from each Eastmoney split-trade row.
The live response can include older prints when an instrument is quiet. A response received during
the session provides an observation time, while the trade date remains unavailable.
Taiwan egress and in-session source freshness/rate limits are pending verification.

The local A-share archive requests the current trading date and symbol from TongDaXin's public
Shanghai quote server. While the terminal is open, it processes the local Shanghai/Shenzhen equity
watchlists one symbol at a time from 15:31 Shanghai time and retries failed provider requests once
from 16:15. If a local write fails, the terminal retries the verified snapshot at one-minute
intervals until the Shanghai date changes. It keeps one year of snapshots and leaves an explicit
gap for a skipped or unverifiable day.
The history view shows TongDaXin split prints in lots with minute precision, including auctions
and the fixed-price session.

A snapshot requires an explicit terminal page, the requested date's unadjusted Tencent day bar, and
a same-day Tencent quote published at or after 15:31 Shanghai time. Regular prints must match the day bar's
volume and closing price, and fall inside its price range. Fixed-price prints must match the
independent quote's volume and amount at the closing price. The checks use the provider units for
each board. For example, Tencent reports STAR Market trade sizes in shares and TongDaXin reports
integer lots. If a share total cannot be reconciled, the date remains missing. The public providers
give no availability guarantee.

For Equity Research, the Yahoo adapter uses the terminal's shared `fincept_yahoo.py` session and rate limiter.
The options view derives mid from a valid two-sided quote and computes DTE from the New York calendar date.
The C++ Black–Scholes–Merton model uses a flat continuous 4% risk-free rate and the reported trailing
annual dividend yield when available (zero otherwise). It solves IV from the mid when possible and uses
Yahoo's IV for Greeks when the solve cannot produce one. The recorded analyst, options and ownership
responses for AAPL are replayed with `PYTHONPATH=fincept-qt/scripts python -m unittest discover -s fincept-qt/tests -p test_equity_research_yahoo.py`.
Run this command from the repository root with the terminal's Python environment.

Provider references

- Rates and macro. [Treasury rates](https://home.treasury.gov/resource-center/data-chart-center/interest-rates), [FRED API terms](https://fred.stlouisfed.org/docs/api/terms_of_use.html), [ECB API](https://data.ecb.europa.eu/help/api/overview), [World Bank data terms](https://www.worldbank.org/en/about/legal/terms-of-use-for-datasets), [BIS policy rates](https://data.bis.org/topics/CBPOL).
- Calendars and markets. [Forex Factory calendar](https://www.forexfactory.com/calendar), [Nasdaq terms](https://www.nasdaq.com/legal), [Finnhub API](https://finnhub.io/docs/api), [Cboe settlement data](https://www.cboe.com/us/futures/market_statistics/settlement/), [yfinance usage](https://github.com/ranaroussi/yfinance), [SEC API documentation](https://www.sec.gov/search-filings/edgar-application-programming-interfaces), [AKShare documentation](https://akshare.akfamily.xyz/), [WallstreetCN calendar](https://wallstreetcn.com/calendar).
- Crypto. The default source sends unauthenticated requests until a **CoinGecko Demo** key is saved in **Settings › Credentials** (`COINGECKO_DEMO_API_KEY`). Once saved, both overview requests include the Demo key. Selecting **CoinGecko Demo API** explicitly requires that key. The existing **CoinGecko Pro** credential (`COINGECKO_API_KEY`) serves other connectors. [Demo authentication](https://docs.coingecko.com/demo/reference/authentication), [CoinGecko API plans](https://www.coingecko.com/en/api/pricing), [CoinGecko licensing](https://support.coingecko.com/articles/1043089972-what-are-the-differences-between-commercial-and-custom-licenses).

## Tick data research (NNL-169)

Report based on 2026-12-03 documentation review. These are candidates for future work.

| Market | Candidate | Access and coverage |
| --- | --- | --- |
| US equities | Alpaca Basic / paid | Basic includes IEX trades and quotes, up to 30 WebSocket symbols. Paid SIP covers US venues and OPRA options, with historical availability from 2016 depending on feed and entitlement. |
| US equities and CME futures | Databento | Paid trades and market-by-order data, including L3 where covered. Pricing and redistribution depend on market-data licences. |
| US and international markets | IBKR TWS | Tick-by-tick and market depth on eligible markets with brokerage and market-data entitlements. Mainland China account eligibility and charges need verification. |
| A-share trades | AKShare Tencent `stock_zh_a_tick_tx` and Eastmoney `stock_intraday_em` | Public website feeds, most recent session. Historical collection requires daily local capture. Exchange terms and source availability apply. The older `stock_zh_a_tick_tx_js` is undocumented. |
| A-share trade and order depth | QMT / xtquant, Juejin broker network | Broker-provisioned Level 2. QMT requires Windows. Juejin coverage includes Shanghai and Shenzhen trades with order-by-order reporting on Shenzhen per the research. |
| A-share bars | Tushare | Paid historical minute bars. The researched tier lacks ticks. |
| China futures | TqSdk | Free tick snapshots on supported feeds. Exchange tick snapshots have lower granularity than individual trades or orders. |
| Crypto | Binance / OKX public WebSocket | Public trades and order-book updates. Endpoint and access rules vary by jurisdiction. |

The research did not identify a free consolidated US SIP, US L3 market-by-order, OPRA tick history, A-share order-by-order or multi-year historical tick source. [NNL-169](https://linear.app/nnlrl0108/issue/NNL-169) records the provider comparison and research date.

### U.S. equity trades and quotes

Save **Alpaca Market Data Key ID** and **Alpaca Market Data Secret** under **Settings › Credentials**. Equity Trading shows IEX trade-by-trade prints in **Market Trades**. When broker market depth is unavailable, the quote panel shows the IEX best bid and offer, sized in round lots as supplied by Alpaca. The IEX labels describe one exchange. Select a New York trading date and **Load session** to request the latest IEX prints for that date, 80 at a time. **Older trades** uses Alpaca’s next-page cursor. The terminal fetches them on demand and keeps them in memory. Dashboard **Trades** and **Working Orders** both offer **U.S. stocks (Alpaca IEX)** in their gear menus.

When an Alpaca broker stream uses the same Key ID as the standalone IEX feed, the broker stream takes precedence. Standalone IEX panels show the connection status and resume when the broker stream closes. A separate market data account can stream alongside the broker. Historical requests always use the market data credentials.

[Alpaca market data plans](https://docs.alpaca.markets/us/docs/about-market-data-api), [IEX WebSocket protocol](https://docs.alpaca.markets/us/docs/real-time-stock-pricing-data), [Historical trades](https://docs.alpaca.markets/us/reference/stocktradesingle-1).

### Public macro indicators and rates

The Macro panel reports World Bank WDI annual observations for the United States and Eastmoney observations via the packaged AKShare release for China. The selected source supplies the cadence, units and observation dates. The country catalogue lists the number of mapped series. The indicator catalogue counts finite observations and reports their coverage.

| Indicator slug | World Bank WDI series (annual) | AKShare function (China) |
| --- | --- | --- |
| `gdp` | `NY.GDP.MKTP.CD` (current USD) | |
| `real-gdp-growth` | `NY.GDP.MKTP.KD.ZG` (annual growth) | `macro_china_gdp` (year-to-date YoY, by quarter) |
| `cpi-inflation` | `FP.CPI.TOTL.ZG` (annual inflation) | `macro_china_cpi` (monthly observation, YoY) |
| `unemployment-rate` | `SL.UEM.TOTL.ZS` (ILO modelled estimate) | |
| `population` | `SP.POP.TOTL` (people) | |
| `manufacturing-pmi` | | `macro_china_pmi` (monthly index) |

BIS provides daily observations for the policy rate. The last move compares the latest value to the preceding distinct rate in the three-year lookback. The date the rate began and the move are blank when the lookback contains no change. Country bond summaries show policy-rate and 10-year-yield dates separately.

The inversion view subtracts the same-date 10-year yield from the 2-year yield and expresses the result in basis points. A positive value indicates inversion. The US uses the selected FRED source and the euro area uses ECB AAA euro-area government spot rates. An unavailable market displays its source error while the other market can still display its observations.

Sources and terms: [World Bank API](https://datahelpdesk.worldbank.org/knowledgebase/articles/889392-about-the-indicators-api-documentation), [World Bank data terms](https://www.worldbank.org/en/about/legal/terms-of-use-for-datasets), [AKShare](https://akshare.akfamily.xyz/), [BIS policy rates](https://data.bis.org/topics/CBPOL), [FRED DGS2](https://fred.stlouisfed.org/series/DGS2), [FRED DGS10](https://fred.stlouisfed.org/series/DGS10), [ECB yield curves](https://www.ecb.europa.eu/stats/financial_markets_and_interest_rates/euro_area_yield_curves/html/index.en.html).
