# Nautilus backtests from Chat Mode and the shell

Fincept provisions a dedicated `venv-nautilus` during Python setup and updates it
when the requirements lock changes. The local command runs once per process on
CPython 3.13.4 with NautilusTrader 2.0.0rc10. The pinned wheel is published for
macOS ARM64, Linux x86-64 and ARM64 with glibc 2.34 or later, and Windows x64.
Windows ARM64 uses the x64 interpreter under emulation.

On macOS, set `PYTHON` to the installed environment's interpreter. Set
`SCRIPTS` and `FIXTURES` using a checkout of this repository.

```sh
PYTHON="$HOME/Library/Application Support/com.fincept.terminal.community/venv-nautilus/bin/python3"
SCRIPTS="$(pwd)/fincept-qt/scripts"
FIXTURES="$(pwd)/fincept-qt/tests/python/nautilus_backtest"
CLI="$SCRIPTS/nautilus_backtest/cli.py"
printf '{}\n' | "$PYTHON" -B "$CLI" describe
```

A packaged macOS terminal bundles the CLI under
`FinceptTerminal.app/Contents/Resources/scripts`. The default Linux data root
is `~/.local/share/com.fincept.terminal.community`. On Windows, the interpreter
is under `%LOCALAPPDATA%\com.fincept.terminal.community\venv-nautilus\Scripts\python.exe`.

For development, a separate uv environment also works.

```sh
uv python install 3.13.4
uv venv --managed-python --python 3.13.4 /tmp/fincept-nautilus-dev
PYTHON=/tmp/fincept-nautilus-dev/bin/python3
uv pip sync --only-binary :all: --python "$PYTHON" fincept-qt/resources/requirements-nautilus.txt
```

## Run from Fincept Chat Mode

Select Codex in Fincept Chat Mode and enable terminal tools for the chat. Codex
is the primary client for Nautilus backtests. With Codex authenticated and the
Nautilus environment and Docker sandbox image ready, ask for a synthetic
backtest and its fills. For example, use SPY prices 100, 105, 112 and 110, buy
10 shares on the first bar and sell them on the third bar. With USD 10,000
starting cash and zero fees, the expected fills are USD 100 and USD 112 and
the expected net PnL is USD 120.

Chat Mode supplies a run-scoped bearer credential to the local Fincept MCP
server. Codex receives per-run approval for `validate_strategy`, `run_backtest`
and `get_run_report` on that endpoint. For a real-data run, ingest an Alpaca
snapshot separately and provide its `snapshot_id` to the chat. Ask Codex to
validate the strategy on that snapshot, run it with the same data selector
and read the report by run ID. The external Codex client uses the same tools
over the authenticated terminal HTTP MCP endpoint. Claude Code and Google
Antigravity are optional clients that use their own MCP configuration.
[Claude Code MCP](https://docs.anthropic.com/en/docs/claude-code/mcp)
[Google Antigravity MCP](https://antigravity.google/docs/mcp/)

## Ingest daily Yahoo Finance bars

The default for a new terminal configuration and an unconfigured shell is
`yfinance`. Change the terminal default under Settings › Credentials › Default
Nautilus historical data source. Choose **Require a source** to require an
explicit provider on each managed request. The shell uses the separate
`FINCEPT_NAUTILUS_DEFAULT_SOURCE` variable. Set it to the empty string to require
explicit source selection. An explicit request source takes precedence.

```sh
"$PYTHON" -B "$CLI" ingest_data <<'JSON'
{"source":"yfinance","symbol":"SPY","granularity":"1d","start_ns":"2024-03-08T05:00:00Z","end_ns":"2024-03-12T04:00:00Z"}
JSON
```

Yahoo Finance provides credential-free regular-session daily OHLCV for US
equities and ETFs. `auto_adjust=False` preserves Yahoo's split-adjusted OHLC
without applying dividend adjustment from Adjusted Close. The variant is
`split_adjusted_no_dividends`. Prices are rounded to six decimal places;
the simulated instrument uses that increment to allow fills at split-adjusted
sub-cent prices. Select bars by their New York midnight bucket start, with an exclusive end. A daily bar becomes visible to strategies at the
next New York midnight, and ingestion rejects ranges ending after the current
New York midnight. [yfinance history](https://ranaroussi.github.io/yfinance/reference/yfinance.price_history.html)
[Yahoo Finance price adjustment](https://help.yahoo.com/kb/SLN28256.html)

`list_datasets` inspects local availability and coverage. Only explicit ingestion
can contact Yahoo Finance for uncached intervals. An empty or malformed Yahoo
response is an error and can be retried. Yahoo may revise prices after
corporate actions. Reuse the stored snapshot for reproducibility and pass
`{"source":"yfinance","snapshot_id":"…"}` to select it independently of later
default changes. The catalog keeps each provider's bars in a separate series.

## Ingest historical Alpaca SIP data

The terminal uses the complete **Nautilus Alpaca Paper Data Key** and **Nautilus
Alpaca Paper Data Secret** pair under Settings › Credentials if configured. When
both dedicated entries are absent, it uses the existing **Alpaca Market Data Key ID**
and **Alpaca Market Data Secret** pair. The shell checks the dedicated
`FINCEPT_NAUTILUS_ALPACA_KEY` and `FINCEPT_NAUTILUS_ALPACA_SECRET` first, then
`APCA_API_KEY_ID` and `APCA_API_SECRET_KEY` when both dedicated values are empty.
Set both values in a pair. `list_datasets` reports local configuration and catalog
coverage. Historical SIP permission is checked when an uncached request is fetched.

```sh
printf '{}\n' | "$PYTHON" -B "$CLI" list_datasets
"$PYTHON" -B "$CLI" ingest_data <<'JSON'
{"source":"alpaca","symbol":"SPY","granularity":"trades","start_ns":"2024-01-02T14:30:00Z","end_ns":"2024-01-02T21:00:00Z"}
JSON
```

The range is half-open. Use RFC 3339 UTC timestamps or decimal nanosecond
strings, especially from MCP clients. Supported granularities are `trades`
(the default), `1m`, and `1d`. All use Alpaca's SIP feed. Bars use Alpaca's
native raw OHLCV. The catalog selects them by the provider's bucket start.
Their availability timestamp is the end of the minute or the next New York
midnight for daily bars. The effective end allows for Alpaca's 15-minute SIP
delay and excludes unfinished buckets.

The response includes requested and effective bounds, fetched intervals, row
count and `snapshot_id`. Pass `{"source":"alpaca","snapshot_id":"…"}` as `data`
in `validate_strategy` or `run_backtest`, or use a fully ingested range selector
with the same fields as `ingest_data`. A completed empty interval is cached
but yields `no_data` when selected for a strategy. Retries download only
unfinished intervals. New Alpaca backtests use a $0.000001 simulation price
increment to preserve SIP prices recorded with six decimal places. Previous
snapshot IDs and saved replays retain their original $0.01 increment. Re-run
`ingest_data` with the same effective bounds to obtain a current snapshot ID
from the existing catalog without downloading the cached intervals.
Files live under
`script-data/nautilus_backtest/catalog/` in the active data root.

Alpaca's [historical trades](https://docs.alpaca.markets/us/reference/stocktradesingle-1)
and [native bars](https://docs.alpaca.markets/us/reference/stockbarsingle-1)
are separate datasets. Live acceptance with existing Alpaca Market Data
credentials imported 758,732 SPY SIP trades across 77 responses for the
December 16, 2026 regular session in 163.73 seconds. The catalog held
10,224,370 bytes of trade Parquet, plus 390 native one-minute bars and one
native daily bar. A repeat used the local catalog with zero market-data
requests. See the [account and catalog results](adr/0010-nautilus-backtest-for-agents.md#existing-alpaca-credentials-and-catalog-import-nnl-181-nnl-186).

## Compare trade and one-minute bar execution

`compare_granularity` runs two isolated backtests using the same strategy and fee
settings. The first uses individual trades. The second aggregates those trades
into UTC one-minute OHLCV buckets, available at minute close. This aggregation
is specific to the comparison. Normal provider-backed backtests use the
requested native granularity and record it in the manifest.

```sh
printf '{}\n' | "$PYTHON" -B "$CLI" compare_granularity > synthetic-comparison.json
"$PYTHON" -B "$CLI" compare_granularity > spy-comparison.json <<'JSON'
{"data":{"source":"alpaca","symbol":"SPY","start_ns":"2024-01-02T14:30:00Z","end_ns":"2024-01-02T14:35:00Z"}}
JSON
```

The empty request uses a deterministic synthetic uptrend. For SPY, first
ingest the complete UTC minute-aligned interval as Alpaca `trades`, using the
same range or the returned `{"source":"alpaca","snapshot_id":"…"}` selector.
The comparison reads only the local catalog. For a snapshot created with the
original price increment, use the range selector or obtain a current snapshot
ID with a cached ingest. Start with a short interval.
The report identifies the source, exact selection, both snapshot hashes,
strategy hash, and Nautilus version.

Both arms alternate buys and sells of 10 shares in minutes containing a trade
at or after second 30. The trade arm submits at the first such trade and the
OHLCV arm submits when the bar is available at close. The comparison drops the
last eligible minute when necessary to finish flat. Each order incurs $1.25
of fees and each arm starts with $10,000. Each scheduled order must fill its
full quantity at the trigger timestamp in both arms. When Nautilus splits an
order into multiple executions at that timestamp, the report gives their
quantity-weighted price, total commission, and execution count.

The JSON lists both simulated fill prices and timestamps, signed price
differences, side-adjusted slippage distributions in basis points and net PnL
differences. Positive slippage is adverse. P50 and P95 use nearest rank, with
the same-minute opening trade and the trade-arm fill as explicit benchmarks.
A separate opening-price projection reprices each simulated bar fill at its
same-minute open, holding order quantities and fees fixed. This intentionally
optimistic timing assumption serves as a sensitivity check against Nautilus's
simulated fills. In the synthetic example, both simulated arms produce $27.50
net PnL, while the opening-price projection produces $47.50. In the recorded
SPY SIP sample, the trade arm returned −$10.65, the bar arm −$0.40 and the
opening-price projection −$11.20. See the
[SPY comparison results](adr/0010-nautilus-backtest-for-agents.md#spy-execution-granularity-comparison-nnl-189).

## Ingest historical Schwab bars

Schwab is an optional provider. Developer approval and live account
acceptance are tracked separately in NNL-185.

Register a Schwab Trader API application with Market Data access and an HTTPS
loopback callback such as `https://127.0.0.1`. In **Settings › Credentials**,
save **Nautilus Schwab App Key** and **Nautilus Schwab App Secret**, then choose
**Sign in to Schwab**. Enter the exact callback URL registered for the
application. After consenting at Schwab, paste the full callback URL from the
browser into the terminal's masked field. A connection error on the loopback
page is expected during this manual callback flow. The terminal verifies the
callback URL and state before exchanging the code. Keep that URL local.

The terminal stores the application credentials and OAuth session in SecureStorage.
When uncached data requires authorization, the terminal uses the server-provided
access-token expiry and retries once after refresh. If Schwab rejects the refresh
grant, sign in again in Settings. `list_datasets` reports missing application
credentials, an unavailable session with a reason, or a configured session.
Entitlement and refresh-token validity are checked during fetching.

Use `{"source":"schwab","symbol":"SPY","granularity":"1m","start_ns":"…","end_ns":"…"}`
with `ingest_data`. The source provides native regular-session `1m` (default)
and `1d` candles with Schwab's default adjustment. Select by bucket start
using a half-open UTC interval. Availability is the minute close or the next
New York midnight for daily candles. The adapter rejects ranges that include
an unfinished bucket. For uncached minute data, it rejects requests older
than a provisional 48-day lookback. Cached ranges and snapshots remain usable
with expired or missing credentials. Select a snapshot for backtesting with
`{"source":"schwab","snapshot_id":"…"}`.

For stand-alone CLI ingestion, supply a valid short-lived access token in the
`FINCEPT_NAUTILUS_SCHWAB_ACCESS_TOKEN` process environment from a local secret
manager. The terminal manages refresh through the desktop MCP tool. The CLI
can discover and read cached datasets without credentials.

Offline tests use synthetic responses matching the published schema. Actual
SPY ingestion and backtesting, observed access and refresh lifetimes, earliest
accepted minute and daily bars, and recording real responses are pending
account authorization. NNL-173 can reuse the desktop OAuth service when its
live market data adapter is ready.

[Schwab Developer Portal](https://developer.schwab.com/products/trader-api--individual)
· [schwab-py historical data reference](https://schwab-py.readthedocs.io/en/stable/client.html)

## Run and read a synthetic backtest

[Provision the Nautilus sandbox](NAUTILUS_STRATEGIES.md) before executing a strategy.

Use a temporary data root for the example. The included schedule strategy buys
10 shares on the first bar and exits on the second. Each order incurs a
$1.25 fee, yielding $47.50 of net PnL.

```sh
export FINCEPT_DATA_DIR="$(mktemp -d)"
cat > "$FINCEPT_DATA_DIR/bars.csv" <<'CSV'
ts_event,open,high,low,close,volume
1700000000000000000,100,100,100,100,1000
1700000060000000000,105,105,105,105,1000
CSV
"$PYTHON" -B "$CLI" run_backtest > "$FINCEPT_DATA_DIR/summary.json" <<JSON
{
  "data": {"source": "local_file", "path": "$FINCEPT_DATA_DIR/bars.csv", "symbol": "SPY", "granularity": "1m"},
  "strategy": {"path": "$FIXTURES/schedule_strategy.py", "parameters": {"orders": {"1": 10, "2": -10}}},
  "config": {"starting_cash": "10000.00", "fixed_fee": "1.25"}
}
JSON
"$PYTHON" -c 'import json,sys; print(json.dumps({"run_id": json.load(sys.stdin)["run_id"]}))' \
  < "$FINCEPT_DATA_DIR/summary.json" | "$PYTHON" -B "$CLI" get_run_report
```

The CSV uses strictly increasing UTC Unix nanoseconds for bar-close
timestamps, USD prices to cents and whole-share volume. `granularity`
defaults to `1m` and also accepts `1d`. Optional `start_ns` and `end_ns` bound
the input to an inclusive start and an exclusive end.

A strategy file exports `make_strategy(context, parameters)` and returns a
native `nautilus_trader.trading.Strategy` instance. The context exposes
`instrument`, `instrument_id`, `bar_type` and `seed`. The commands
`run_backtest` and `validate_strategy` accept inline Python in MCP and also
support local paths when invoked directly from the shell.

The engine simulates one USD cash equity. The equity curve marks the position
at each bar close after processing fills at that timestamp. An open position
contributes to final equity and net PnL. Fills and money values use decimal
strings. Each completed backtest publishes four JSON files under
`script-data/nautilus_backtest/runs/<run_id>/` in the active data root.

## Replay a saved record

`replay` accepts the same `{"run_id":"…"}` object as `get_run_report`.
It verifies the installed Nautilus version, the data snapshot hash and the
strategy source hash before execution. It runs the recorded configuration and
publishes a new record only if all four JSON files exactly match the original.
The run ID is assigned to the directory and CLI response. It is the only
generated field excluded from the byte comparison. Existing schema-v1 records
can be read with `get_run_report`; replay supports schemas v2 and v3.

```sh
"$PYTHON" -c 'import json,sys; print(json.dumps({"run_id": json.load(sys.stdin)["run_id"]}))' \
  < "$FINCEPT_DATA_DIR/summary.json" | "$PYTHON" -B "$CLI" replay
```

The snapshot hash streams versioned canonical JSON lines for the instrument,
source, source variant, granularity and bar type, followed by the exact events
in the order provided to the engine. Nanosecond timestamps use integers and
prices and quantities use decimal strings. A source supplies its original order
among equal availability timestamps. Filenames, CSV formatting, file times and
unselected rows do not contribute to the hash. When a local CSV request omits
`end_ns`, the manifest freezes it at one nanosecond after the last selected
bar. Any row changes inside the recorded selection prevent replay.

The normalized `config.seed` defaults to `0` and accepts integers from `0` to
`4294967295`. It seeds Python's `random` module and the Nautilus fill model.
Use the configured seed for any other strategy-level random generator. A record
stores the replay selectors and input hashes. Keep the selected data and local
strategy source available to replay it.

## Research and chronological validation

Send `{"name":"SPY threshold sweep"}` to `create_research`. Use the
returned `research_id` as a top-level field in `run_backtest` and as the
sole field in a `get_research` request. Fincept reserves one attempt for each
backtest that reaches isolated execution, including executions that fail.
A holdout or walk-forward backtest reserves one attempt for its entire plan.
The manifest stores the research ID and attempt number. Replays use that
number even if the research has since accrued more attempts.

`sharpe` is unannualized with zero risk-free rate. Fincept uses the last
equity mark per UTC date with data and takes simple returns, starting with
the first date's mark relative to the starting cash. This includes partial
dates at the ends of a selected interval. Sharpe requires at least two
returns and nonzero sample variance.

`deflated_sharpe` is a probability between 0 and 1, computed using
[Bailey and López de Prado's DSR, equations 1 and 2](https://www.davidhbailey.com/dhbpapers/deflated-sharpe.pdf).
Fincept uses the daily return skewness and full kurtosis, requires four
returns, treats the recorded attempts as independent, and models the
variance across trials with the iid zero-skill approximation `1 / (T - 1)`,
where `T` is the selected return count. The report gives the attempt count
used and returns `null` with a reason when a statistic is unavailable.
Backtests without a research carry the status `未计入多重检验`.

Both validation modes evaluate the supplied strategy and parameters in
fresh sandboxes for each segment, each with its own starting cash. They
do not select parameters or transfer state between segments. Each sandbox
receives only its segment's data, partitioned by market event availability.

- `"holdout":{"start_ns":1700000180000000000,"end_ns":1700000360000000000}`
  uses the selected data before the holdout as in-sample data. Data at or
  after the holdout end are excluded from execution. Fills and the equity
  curve cover the out-of-sample interval. Both sets of metrics are under
  `metrics.validation`.
- `"walk_forward":{"start_ns":1700000000000000000,"end_ns":1700000540000000000,"train_ns":180000000000,"test_ns":120000000000,"step_ns":120000000000}`
  runs fixed-length rolling train and test intervals ending within the
  specified range. Starts are inclusive, ends exclusive, and all lengths
  are nanoseconds. Every segment must contain data. Use `step_ns` at least
  as large as `test_ns` so out-of-sample observations do not overlap. The
  report includes each train and test result and an out-of-sample aggregate
  that sums test PnL at the original allocation. Its equity curve carries
  accumulated PnL as an offset and resets positions at each new window.

## Command contract

Pass the command as the only argument and one JSON object on stdin. The CLI
writes one JSON value to stdout. Exit `0` returns the result, exit `2` returns
a user error and exit `1` returns an internal error. Error objects carry a
human-readable `error` message and a stable `code`. Validation and isolation
errors can also include structured `details`. General diagnostic output goes
to stderr.

`describe` accepts `{}` and provides names, descriptions, input schemas and
exposure. A bundled command module under `nautilus_backtest/commands` exports
`COMMAND = Command(description, schema, run, exposure=...)`, with the
module's name becoming the CLI name. Use the `local` exposure for commands
requiring a trusted operator. Keep module imports cheap and defer engine or
network setup until command execution.

Each module under `nautilus_backtest/sources` exposes a `SOURCE` implementing
`describe()` and `load(request)`. The latter returns the instrument, available
market events ordered by availability time, actual granularity and a bar type
for bar datasets. Module names serve as source identifiers.

Managed providers subclass `HistoricalSource`. The first advertised granularity
is the default. Implement `status()`, `variant(granularity)` and
`fetch(series, start, end, now_ns)`. The fetch must finish all pages of one
effective half-open interval or raise a structured `UserError`. Use
`ts_event` for the source's selection timestamp and `ts_init` for availability
to the engine. Override `effective_range(series, start, end, now_ns)` for
provider-specific history limits. The shared catalog publishes an interval
only after fetching and validating it and writing its native Parquet files.

Run the offline acceptance tests in the development venv after provisioning
the local sandbox image and installing pytest.

```sh
uv pip install --python "$PYTHON" pytest
"$PYTHON" -B -m pytest -q fincept-qt/tests/python/nautilus_backtest
```

### Compare with the C++ reference

The native `tst_algo_backtest_reference` target exports `cpp_reference.json`
with a 22-bar signal case from its deterministic daily generator and two
15-bar protective-order cases. Prices use equity tick precision. Each case
records bars, strategy parameters, C++ fills grouped into round trips, equity
and metrics.
To regenerate it from the repository root, configure a build with
`-DFINCEPT_BUILD_TESTS=ON` as in [AGENTS.md](../AGENTS.md), then run:

```sh
BUILD=fincept-qt/build/macos-release
cmake --build "$BUILD" --target tst_algo_backtest_reference
FINCEPT_CPP_REFERENCE_OUTPUT="$PWD/fincept-qt/tests/python/nautilus_backtest/cpp_reference.json" \
  "$BUILD/tests/tst_algo_backtest_reference" daily_signal_fills_for_nautilus
"$PYTHON" -B -m pytest -q fincept-qt/tests/python/nautilus_backtest/test_cpp_reference.py
```

Set `BUILD` to the configured directory. Leave `FINCEPT_CPP_REFERENCE_OUTPUT`
unset for ordinary Qt Test runs. The Python check uses the normal CLI and the
[local Docker sandbox](NAUTILUS_STRATEGIES.md#provision-the-sandbox).

Both engines use a long-only SMA(2)/SMA(4) crossover, five warm-up bars,
$10,000 in starting cash and a $1.25 fee per order. The 10% C++ order budget
allows ten whole shares on both entries at either engine's executable price.
The Nautilus strategy sends ten shares. C++ executes signals at the following
open, and the current Nautilus bar simulation fills at the signal close. On
these contiguous synthetic bars the close and following open have the same
wall-clock timestamp. Their prices and the bars to which the fills belong
still differ. The test verifies all four prices, both round-trip PnL deltas,
fees and each net asset value difference at cent precision.

| Metric | C++ | Nautilus |
| --- | ---: | ---: |
| Net PnL (USD) | -27.10 | -26.80 |
| Maximum drawdown (%) | 0.388044 | 0.374102 |
| Annualized Sharpe | -3.097591 | -2.784217 |

Drawdown and Sharpe above use the same post-warm-up bars with closing marks.
Sharpe uses consecutive simple returns, sample volatility, a zero risk-free
rate and annualization by √252. The test also checks the CLI's unannualized
Sharpe separately using initial funding and all of its daily marks. C++
reports its percentages and ratios rounded to three decimals.

The protective-order cases use the same SMA crossover and fees. At the
crossover, the signal close and the following open are both $100.00. The 10%
budget covers nine shares after the $1.25 fee. Each case enables one resting
order and crosses its price after the entry bar, with no gap through the order
level. The Nautilus strategy submits an actual stop-market or limit sell when
the buy fills. The CLI records the exit at the trigger bar's close, while C++
uses its opening timestamp. The fill prices and quantities agree exactly.

| Protective exit | Sell price (USD) | Net PnL (USD), both engines | Max drawdown (%), both engines | Annualized Sharpe, C++ | Annualized Sharpe, Nautilus |
| --- | ---: | ---: | ---: | ---: | ---: |
| 3% stop loss | 97.00 | -29.50 | 0.327 | -4.686 | -4.447 |
| 8% take profit | 108.00 | 69.50 | 0.000 | 5.579 | 5.686 |

Nautilus charges the entry fee on the signal-close mark. That mark is $1.25
lower than in C++, and all subsequent marks agree to the cent. Using the C++
fee timing for the first mark reconciles the return series and annualized
Sharpe.

All three comparison cases use zero slippage and zero taxes. The legacy C++
reference tests exercise nonzero basis-point slippage. The Nautilus CLI passes
only the seed to its fill model. In a direct check of pinned Nautilus
2.0.0rc10 on the same 22 bars, switching the native `DefaultFillModel` from
`prob_slippage=0` to `1` moved all four market fills one adverse $0.01 tick.
C++ instead adds price-proportional bps and a multiple of ATR, and applies
neither to the take-profit fill. A single-tick probability therefore cannot
express that legacy cost schedule. Exact parity would require a configurable
venue execution model with reference price, pre-fill ATR and order type.
Percentage taxes would require a fee model with access to fill side and notional.

For next-open parity, feed explicit opening events so orders can execute
without reading the completed bar. Gap fills and simultaneous stop/target
touches require separate cases with ordered intrabar events. The legacy
stop-first convention would need explicit priority if both levels are touched
and only OHLC is available. Trailing stops require a separate check of when the
trailing level updates relative to the trigger.
