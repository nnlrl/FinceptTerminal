# 0010 — Add a NautilusTrader backtest package for agents, alongside the existing engines

**Status:** Proposed

## Context

The terminal has two backtest stacks: the C++ `BacktestEngine` (Algo Trading
screen, JSON condition trees, `ExecutionModel` shared with live deployments)
and five Python providers behind the Backtesting screen (vectorbt default,
backtesting.py, zipline, bt, in-house). The owner is unhappy with all of:
fill and cost realism, strategy expressiveness, agent usability, result
reproducibility, data coverage, and the number of separate engines. No
backtest, strategy or data tool exists in the MCP server; agents can only
reach backtests by driving the UI or the `python` tool.

## Decision

- **A new, standalone Python package runs backtests on NautilusTrader 2.x**
  in its own uv venv (`venv-nautilus`, Python 3.13), because Nautilus 2.x
  needs Python 3.13–3.14 and the existing venvs are 3.11. The version is the
  latest 2.x pre-release on PyPI at implementation time, pinned exactly in
  the lock file and written into every backtest record. Not a sixth
  Backtesting provider: the provider interface is shaped for the GUI.
- **One agent interface for everyone.** The package exposes a JSON-in /
  JSON-out CLI; the terminal's existing MCP server registers it as tools
  (list datasets, ingest data, validate strategy, run backtest, get record)
  and calls it through `PythonRunner`. Chat Mode and external agents (Claude
  Code over the existing HTTP MCP) use the same tools; the CLI also works
  without the terminal running.
- **A backtest is fully determined by data snapshot, strategy version and
  config.** Every backtest writes a record with their hashes, the Nautilus
  version and the seed; replaying a record gives byte-identical results.
- **Agent-written Python strategies run in an isolated subprocess**: no
  network, read-only data directory, time and memory limits.
- **Granularity follows the data source.** Each source is used at the finest
  level it offers (Schwab and akshare: bars; Alpaca and Binance: trade
  ticks). A backtest may ask for coarser data; coarser bars come from the
  source's native bars, not aggregated ticks. The same rule applies to the
  live market-data panels (NNL-169): no target granularity is fixed; each
  panel shows the finest level its selected source provides and labels it.
- **Each backtest names its data source** and records it; without one it uses
  the default from settings. This differs from ADR 0009's single selection per
  dataset, because comparing the same strategy across sources is a
  first-class use.
- **All data goes into a Nautilus Parquet catalog**, downloaded per requested
  time range, never full history up front. The old `.npz` price cache is
  untouched.
- **First-phase markets and sources:** US equities (Schwab bars, plus a daily
  job that keeps Schwab's ~48-day 1-minute window to build longer history;
  Alpaca free-tier historical SIP trades), crypto (Binance spot and USDT
  perpetuals, BTC and ETH, from data.binance.vision), China A-shares (akshare
  daily bars). US is wired end to end and passes acceptance first.
- **Overfitting guard:** a backtest may belong to a *research*; reports apply
  a deflated-Sharpe discount by the research's attempt count, and mark
  backtests outside any research as not corrected for multiple testing.
  Hold-out and walk-forward are built into the run tool.
- **Nautilus is added as one more option; nothing old retires.** The five
  Python providers and the C++ engine stay. The Backtesting screen gets a
  Nautilus option next to the existing providers, and live / paper trading
  gets Nautilus as an alternative to the C++ `DeploymentRunner`, not a
  replacement. Consolidating the engines was considered and rejected: the
  owner prefers keeping every engine available for comparison.

## Alternatives considered

- **Run Nautilus inside the existing venvs.** Impossible: Python 3.11.
- **Nautilus 1.x stable.** Rejected: its API differs from 2.x and is about to
  be obsolete; this phase moves no real money.
- **A separate MCP server in the package.** Rejected: two MCP servers, two
  auth setups; the terminal already has an authenticated HTTP MCP.
- **Fix granularity at bars for every market.** Rejected: it throws away the
  tick data Alpaca and Binance give for free, and fill realism was a stated
  complaint.

## Consequences

Acceptance needs evidence outside the implementation: hand-computed PnL for
trivial strategies, a diff against the C++ engine on the same data with every
gap explained, a truncation test for look-ahead, byte-identical replay, the
bar-versus-tick fill gap on the same Alpaca data, and the one-shot success
rate of fresh subagents writing strategies from the interface docs alone.
NautilusTrader's licence must be checked for compatibility with AGPL-3.0
before distribution. Schwab OAuth needs periodic re-login (refresh token
lifetime to be confirmed in the prototype).
