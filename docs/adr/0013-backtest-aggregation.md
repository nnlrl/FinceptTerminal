# 0013 — Use the finest available backtest data and allow explicit aggregation

**Status:** Accepted

Configure signal periods and execution granularity independently. Preserve each strategy's observation periods. Default execution to the finest historical granularity the selected source offers for the instrument under the account's entitlements. The user can explicitly select coarser execution without changing signal periods. Preserve the existing finest-available default for market data panels.

Allow explicit aggregation of finer data into coarser intervals. This amends the native-bars-only restriction in [ADR 0010](0010-nautilus-backtest-for-agents.md) for backtests. Keep native bars available and distinguish them from locally aggregated bars. A vendor can filter trades or assign them to intervals differently, so identical period labels need not describe identical inputs.

Check coverage across the full requested interval before running. If the selected granularity has gaps, show the affected instruments and intervals, then wait for the user to shorten the range or select one coarser granularity with full coverage. Only offer choices that still support the strategy's required inputs. Never silently lower resolution or splice different resolutions across dates.

Historical trades without quotes can support a clearly labelled trade-price estimate. This preserves the ability to study execution when historical quotes are unavailable. Leave unverifiable quote-dependent metrics unavailable with a reason. Such estimates cannot establish spread, displayed liquidity or queue position and do not qualify for quote-based calibration. This permission applies to historical simulation only. The [shadow book](0012-native-shadow-trading.md) still requires valid quotes for fills.

## Consequences

- Record the source, coverage, actual input granularity, native or aggregated origin, interval boundaries, signal periods, execution granularity and fill-price basis with each backtest. Expose incomplete coverage and unsupported combinations.
- Release a completed interval only after its end and after the required inputs become available. Never reconstruct intraday ordering or quote depth from coarser data.
- The ETF protection rule uses consecutive completed 15-minute intervals. Aggregation requires no additional candlestick view.
