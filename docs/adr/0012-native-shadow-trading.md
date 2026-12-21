# 0012 — Extend native Backtesting with shadow trading

**Status:** Accepted

Use Fincept's native Backtesting interface for backtest analysis and review. Add shadow trading there, reusing Fincept's backtest engines, market data collection, alerting and paper trading infrastructure. The existing Streamlit and Grafana views provide examples for checking behavior. Embedding them would keep a second application stack responsible for the same workflows.

## Decision

Keep shadow trading reusable across strategies. Port the existing ETF comparison as its first configuration, with 13 candidate groups and a separate execution calibration group. The strategy supplies its factors, benchmark and protection rules. The shared feature owns independent virtual books, comparison and attribution.

Each calibration group binds to one existing reference, either an Algo paper deployment or an ordinary paper account. Candidates run independently of that binding. Open the calibration book only after matching the reference's cash and positions at the same instant. Preserve the reference identity, compare independent executions of the same targets and show unmatched activity separately. Copying reference fills into the shadow book would erase the differences under test.

Import existing backtest batches, paper snapshots and shadow records as read-only history. Start new Fincept books independently. Carrying balances or forward scores across a change of execution engine would mix incompatible observations.

Use a 35% peak-to-equity drawdown threshold for deleveraging in all 13 new ETF candidate books and the calibration book. Preserve the rules in force for each historical record. Do not modify the bound reference or conflate its alerts with the shadow drawdown rule.

Collection, shadow execution, settlement and alerts follow the Fincept process lifetime. Leaving a screen must not interrupt them. A full exit suspends them. Mark coverage gaps on restart and never invent orders or fills for the missing interval.

Missing inputs suspend only the affected operations. Missing signals prevent the corresponding plan, and missing valid quotes prevent the corresponding fills. Other groups continue. Exclude affected sessions from common forward rankings while retaining independently valid observations.

## Consequences

- Keep ordinary backtest and review changes in the existing module. This integration adds no candlestick view.
- Keep group ranking, execution calibration, HMM forecast degradation, intraday fill quality, forward risk observation, risk-matched scoring, fills and holdings, and factor decay available within shadow trading.
- Follow [ADR 0013](0013-backtest-aggregation.md) for historical execution and aggregation. Historical price estimates cannot fill gaps in forward observations.
- Shadow orders never reach a broker. Exclude the calibration group from ranking. Keep historical comparisons separate from observations recorded after activation.
- This decision concerns ownership of the feature. It does not authorize switching off any existing service or transferring order submission.
