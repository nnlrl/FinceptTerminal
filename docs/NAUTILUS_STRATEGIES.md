# Nautilus strategy execution

## Provision the sandbox

The backtest CLI uses the managed CPython 3.13 Nautilus environment on the host
for market data and records. Strategy code and the engine run in a new Linux
Docker container. This backend requires a local Linux Docker engine with
cgroup v2 memory, swap and process limits. Docker Desktop on macOS can supply
that engine.

From the repository root, build the image once while the Python registry and
Docker Hub are reachable.

```sh
docker build -f fincept-qt/resources/Dockerfile.nautilus-sandbox \
  -t fincept/nautilus-sandbox:1 fincept-qt/resources
```

An installed app bundles the Dockerfile and `requirements-nautilus-sandbox.txt`
together in its resources directory. From that directory, run
`docker build -f Dockerfile.nautilus-sandbox -t fincept/nautilus-sandbox:1 .`.
The image provides only the pinned Linux runtime. Each run stages the worker
code from the current terminal or CLI, including compatibility logic for
recorded backtests.

Backtests resolve the provisioned local image to its immutable ID. Set
`FINCEPT_NAUTILUS_SANDBOX_IMAGE_ID` to that full `sha256:` ID to pin a particular
trusted build. Runtime image pulls are disabled. Missing runtimes and failed
containment checks return `sandbox_unavailable`.

The container receives the selected normalized market data, strategy source,
parameters and the bundled worker code as read-only files. It runs without
external networking, host credentials or a Docker socket. The container
memory cap is 512 MiB, swap is disabled, and process count is limited to 64.
The host wall-clock budget defaults to 60 seconds and can be set at launch
with `FINCEPT_NAUTILUS_SANDBOX_TIMEOUT_SECONDS` from 1 through 300 seconds. The
terminal calling this CLI also has its own process timeout. Cancellation or
timeout gives the launcher a bounded interval to stop the container and
remove its staging files. Container output
is bounded and error details include the last 4 KiB of its diagnostic output.

## Write and validate a portable strategy

Define a module-level synchronous `make_strategy(context, parameters)` that
returns a native `nautilus_trader.trading.Strategy`. Use the shared trading
interfaces for subscriptions, events, orders and lifecycle callbacks. Keep
historical file loading, simulation engine setup and backtest-only imports
outside the strategy so the same code can be handed to a live runner.

Pass inline Python in `strategy.source` or a local Python file in
`strategy.path` when using the CLI directly. MCP accepts inline code only.
The `validate_strategy` command accepts the strategy and optional `data` object
used by `run_backtest`. It checks syntax, the factory signature, known
backtest-only imports and direct field references in bar and trade callbacks.
A module can explicitly declare data requirements, for example
`REQUIRES_DATA = {"instrument_ids": ["SPY.SIM"], "columns": ["close"]}`. With
`data` supplied, the validator checks declared fields and instrument IDs
against that selection. Diagnostics include source lines and columns.

Validation compiles code without importing it. It cannot establish the
runtime behavior of arbitrary Python, the factory's return type, or the
availability of dynamically computed data references. The execution boundary
holds even if a strategy catches an exception from a denied operation.
Network and filesystem error labels describe unhandled Python exceptions
with observable denial errors. Caught or native attempts may be visible only
to the strategy itself.

In the terminal, choose the default historical source in Settings → API
Credentials. Managed ingestion and catalog selectors use that setting when
`source` is omitted. The standalone CLI uses `FINCEPT_NAUTILUS_DEFAULT_SOURCE`
for the same purpose. Use `alpaca` for SIP trades and native bars, `yfinance`
for credential-free daily bars, or `schwab` when the optional OAuth session is
configured. An explicit source takes precedence. Replay uses the source saved
in the manifest. Standalone CLI requests with `data.path` default to the local
file adapter.

MCP also accepts an explicitly synthetic fixture with `data.source = "synthetic_bars"`,
`data.symbol = "SPY"` and a list of prices such as
`data.prices = ["100.00", "105.00"]`. Synthetic prices generate deterministic
one-minute bars for smoke tests.
