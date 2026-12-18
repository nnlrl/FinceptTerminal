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
  in its own uv venv (`venv-nautilus`, Python 3.13). The selected release
  requires Python `>=3.13,<3.16`, while the existing venvs use 3.11. Pin
  `2.0.0rc10` in the lock file and write it into every backtest record. The
  existing Backtesting provider interface is designed for the GUI.
- **One agent interface for everyone.** The package exposes a JSON-in /
  JSON-out CLI; the terminal's existing MCP server registers it as tools
  (list datasets, ingest data, validate strategy, run backtest, get record)
  and calls it through `PythonRunner`. Codex is the primary client for
  Chat Mode and external acceptance over the existing authenticated HTTP MCP
  server. Claude Code and Antigravity are optional clients. The standalone
  CLI also works without the terminal running.
- **A backtest is fully determined by data snapshot, strategy version and
  config.** Every backtest writes a record with their hashes, the Nautilus
  version and the seed; replaying a record gives byte-identical results.
- **Agent-written Python strategies run in an isolated subprocess**: no
  network, read-only data directory, time and memory limits.
- **Granularity follows the data source.** Each source is used at the finest
  level it offers (Yahoo Finance, Schwab and akshare: bars; Alpaca and Binance: trade
  ticks). A backtest may ask for coarser data; coarser bars come from the
  source's native bars, not aggregated ticks. The same rule applies to the
  live market-data panels (NNL-169): no target granularity is fixed; each
  panel shows the finest level its selected source provides and labels it.
- **Each backtest names its data source** and records it; without one it uses
  the default from settings, initially Yahoo Finance. The operator may require
  explicit source selection. This differs from ADR 0009's single selection per
  dataset, because comparing the same strategy across sources is a
  first-class use.
- **All data goes into a Nautilus Parquet catalog**, downloaded per requested
  time range, never full history up front. The old `.npz` price cache is
  untouched.
- **First release:** US equities through Alpaca SIP historical trades and
  native minute and daily bars with existing Alpaca Market Data credentials.
  The terminal reuses the existing pair when both Nautilus overrides are
  absent. Yahoo Finance remains the credential-free native daily option and
  the default for an unconfigured terminal. Yahoo prices use the
  split-adjusted basis without dividend adjustment, with availability
  recorded at the next New York midnight. The Schwab adapter and OAuth flow
  remain available as an optional extension. Developer approval and live
  account acceptance are tracked in NNL-185. Source and variant are frozen in
  snapshots and backtest records. Future phases cover Binance spot and USDT
  perpetuals (BTC and ETH) and akshare daily bars for China A-shares.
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

## NNL-181 experiment (2026-12-11)

### Python environment and upstream tests

The [PyPI release history](https://pypi.org/project/nautilus-trader/#history)
listed `2.0.0rc10` (2026-11-30) as the latest 2.x pre-release on the experiment
date. Pin `nautilus_trader==2.0.0rc10` in the dedicated environment and its
lockfile. The [release's CPython 3.13 ARM64 macOS wheel](https://pypi.org/project/nautilus-trader/2.0.0rc10/#files)
was installed from PyPI with uv 0.10.0 on an Apple M4, macOS 27.2.1
(build 26B131), with uv-managed CPython 3.13.12. The imported package reported
`2.0.0rc10` and resolved inside the dedicated venv.

```sh
uv venv --managed-python --python 3.13 .venv
uv pip install --python .venv/bin/python 'nautilus_trader==2.0.0rc10'
.venv/bin/python -c 'import nautilus_trader; print(nautilus_trader.__version__)'
```

The wheel was `nautilus_trader-2.0.0rc10-cp313-cp313-macosx_11_0_arm64.whl`.
Its PyPI SHA-256 is
`c7733121ea820f75a59a2931ddc955e5fe62f6c11223888df322c19ab93d3c05`.

Ran the unmodified [v2.0.0rc10 upstream Python tests](https://github.com/nautechsystems/nautilus_trader/tree/09d9233f940a52eeba235063367dc3338cd15313/python/tests)
against the installed release wheel. The test command followed the
[upstream wheel isolation check](https://github.com/nautechsystems/nautilus_trader/blob/09d9233f940a52eeba235063367dc3338cd15313/scripts/ci/check-python-isolation.bash)
with `--import-mode=importlib`, the upstream Python root and
`TEST_DATA_ROOT_PATH` set to the upstream checkout. Regular tests ran with four
xdist workers. The live-node module ran separately, following the upstream
Makefile's isolation. Results were **7,619 passed, 11 skipped, 2 xfailed** in the
regular suite and **41 passed** in the live-node module. The upstream default
collection excludes the allocation-tracking suite under `tests/memleak`.
Rust source tests, doctests and example type checking were outside this
wheel-based pytest run.

### Process model and crash check

Both prototypes implemented the same stdin/stdout request-response protocol
with a fresh `BacktestEngine` per request. A fixed-fee strategy bought 10 shares
of synthetic US equity ACME at $100 and sold at $101. It paid $1 per fill and
finished with $10,008 cash on both 20 bars and 10,000 bars, starting from
$10,000. The fixture consisted of 1-minute flat OHLC bars with prices
increasing by $1 every 10 bars. Every timed request checked both fills,
ending cash and iteration count. The probe used the [public backtest API](https://nautilustrader.io/docs/latest/concepts/backtesting/apis-and-runs/)
described by Context7 and checked the actual calls against the pinned wheel.

Measured wall-clock milliseconds on the same machine, shown as median / p95.
For each workload, ran 20 fresh subprocesses, 20 resident-service launches and
five warm requests per service launch. Readiness ends after imports when the
worker emits a ready line. A first or warm response includes data and engine
setup, replay, disposal and JSON serialization. Each one-shot timing includes
launch, first response and process exit.

| Timing (ms) | 20 bars | 10,000 bars |
| --- | ---: | ---: |
| One-shot ready | 42.66 / 49.39 | 42.75 / 52.57 |
| One-shot first request after readiness | 184.72 / 238.74 | 195.00 / 213.00 |
| One-shot launch through exit | 263.29 / 356.09 | 276.52 / 329.83 |
| Resident ready | 42.32 / 45.94 | 42.89 / 46.99 |
| Resident first request after readiness | 181.50 / 196.26 | 193.94 / 210.86 |
| Resident launch through first response | 224.22 / 242.26 | 236.39 / 254.96 |
| Resident warm request | 0.41 / 0.75 | 11.47 / 13.16 |

A deliberate `SIGABRT` killed the one-shot worker. The parent received the
signal exit and completed the next request in a fresh worker. The equivalent
abort killed the in-process resident service and a new service instance was
required for the next request. Process-per-run lets the parent enforce
limits and contain engine or strategy crashes. The subprocess still needs an
OS isolation mechanism for network and filesystem restrictions and proper
cleanup of any descendants. This benchmark exercised neither that isolation
nor catalog I/O, disk-cold startup, concurrent workloads, or live data.
**Recommendation:** start one worker per backtest and revisit process reuse if
measured throughput warrants it.

### License

The pinned wheel's metadata and [corresponding source license](https://github.com/nautechsystems/nautilus_trader/blob/09d9233f940a52eeba235063367dc3338cd15313/LICENSE)
identify NautilusTrader as LGPL-3.0-only. FinceptTerminal uses
[AGPL-3.0](../../LICENSE). These terms permit the planned use of NautilusTrader
as a separately installed, replaceable library via its Python interface.
[LGPL-3.0 sections 0 and 4](https://ftp.gnu.org/gnu/Licenses/lgpl-3.0.txt)
cover the use of library interfaces, including subclassing, and permit
conveying a combined work under the application's terms when the LGPL
conditions are met. In particular, §4 requires appropriate notices, GPL
and LGPL license copies and a way to use a compatible modified library or
recombine it with the application. When conveying the library binary, also
satisfy the corresponding source requirements under the GPL terms incorporated
by LGPL-3.0. AGPL §13 applies to remote users of the modified terminal.
The process boundary is a reliability choice. Verify these obligations
against the actual release packaging before distribution.

### Public Yahoo Finance check

A credential-free SPY import returned two native daily bars for March 8 and
11, 2024, in an isolated Python 3.13 environment. This interval spans the
New York daylight-saving transition. A Docker-isolated backtest bought ten
shares at 511.720001 and sold at 511.279999, giving −$4.40 with zero fees.
The simulated Yahoo instrument uses a $0.000001 increment to support
split-adjusted sub-cent prices. Replaying after switching the default to Schwab
produced byte-identical fills, equity, metrics and manifest files. Offline
tests cover timestamp conversion, local snapshot reuse, rate limiting and
malformed provider responses.

### Existing Alpaca credentials and catalog import (NNL-181, NNL-186)

An authenticated run using the existing terminal Alpaca Market Data
credentials imported the full SPY regular session on December 16, 2026
(14:30–21:00 UTC, exclusive end). The provider returned HTTP 200 for all
77 paginated `feed=sip` responses. The catalog held 758,732 trade rows.
Ingestion took 163.73 seconds wall clock. The trade Parquet files occupied
10,224,370 bytes. With the native bar samples the catalog contained
10,234,610 Parquet bytes. The native SIP bar endpoint supplied 390 raw
one-minute bars for the session and one raw daily bar for the New York
calendar day.

A repeated full-session request returned the same snapshot without any
market-data HTTP requests in 3.18 seconds. Extending a shorter cached
selection by one minute fetched only that minute. `list_datasets` reported
Alpaca as available with `trades`, `1m` and `1d`. Two recorded SIP pages
replayed through an injected fetcher without network requests, importing
16,792 trades and exercising the missing-credential path. The entitlement
result applies to the existing account and historical SIP endpoint.
New-account registration and key issuance were outside this run.

Schwab Developer approval, OAuth access and refresh token lifetimes,
earliest native daily and minute bars, and a live-account SPY backtest
are tracked in NNL-185.

### SPY execution granularity comparison (NNL-189)

The comparison used 22,840 SIP trades from 14:30 to 14:35 UTC on December
16, 2026, and five one-minute bars aggregated from those same trades.
Both Nautilus arms alternated 10-share buys and sells, paying USD 1.25
per order. The trade arm submitted on the first trade at or after second
30 and the bar arm at minute close. The four order prices differed by
−0.985000, +0.1195009, −0.110000 and −0.190000 USD per share, measured as
bar fill minus trade fill. Net PnL was −USD 10.65 on trades and −USD 0.40
on bars, a +USD 10.25 bar-minus-trade difference. Repricing the same bar
orders at their minute opens yielded −USD 11.20, or −USD 0.55 versus
the trade arm. One 10-share trade-side order filled in two executions
at its trigger timestamp. The report uses their quantity-weighted price.
These measurements describe this simulated strategy and sample. They
include different order submission times across granularities.

## NNL-191 strategy interface study

In six paired synthetic US-equity tasks, both native Python and the JSON
prototype achieved **6/6 first-pass workflows**, **6/6 correct strategies**
on all three tapes per task, and **6/6 satisfying both**. The requests ranged
from SMA crosses and thresholds to recursive EMA, a loss-dependent cooldown,
and trailing exits with conditional re-entry. The wrapper exercised the
production CLI MCP mode and the Docker-isolated Nautilus runtime.
See the [results and reproducible artifacts](../../experiments/nnl191/RESULTS.md).

NNL-183 uses Codex as the primary live MCP client. An authenticated Codex CLI
0.172.0 session submitted a synthetic SPY strategy against the local native HTTP
server and retrieved the two fills by run ID. The run bought ten shares at
USD 100, sold at USD 112 and returned USD 120 net PnL with zero fees.
The Alpaca follow-up replayed all 12 unchanged submissions on a cached
390-bar native SPY SIP session through authenticated native HTTP MCP.
Both arms matched the independent full fill and cash, position and equity
ledger checks for all six requests. A fresh isolated Codex CLI session then
authored a native SMA crossover strategy from the interface and task packet.
It validated and ran identical source and retrieved its report on the first
tool sequence. The independently verified run had 130 fills, 390 equity
marks, USD 130 in fees and −USD 114.81 net PnL. Three archived cases stayed
flat with their original thresholds on this session. The archived replays
measure execution and correctness. The fresh Codex run measures authoring
on one task. See the [Alpaca acceptance evidence](../../experiments/nnl191/ALPACA_RESULTS.md).

**Recommendation:** use native Python Strategy subclasses for the first
release and keep the JSON prototype as an experiment. Both arms covered the
tested cases, and native callbacks also cover order events and multiple
instruments. This round supplied no observed success-rate gain to justify a
second production authoring interface. Revisit that choice if broader trials
demonstrate a usability or operational benefit.

## Consequences

Acceptance needs evidence outside the implementation: hand-computed PnL for
trivial strategies, a diff against the C++ engine on the same data with every
gap explained, a truncation test for look-ahead, byte-identical replay, the
bar-versus-tick fill gap on the same Alpaca data, and the one-shot success
rate of fresh subagents writing strategies from the interface docs alone.
Release packaging must satisfy the license terms recorded above. First-release
client acceptance uses Codex through the terminal's authenticated HTTP MCP
with an Alpaca snapshot. Schwab account acceptance is tracked in NNL-185.
