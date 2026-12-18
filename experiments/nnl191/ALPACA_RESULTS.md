# NNL-191 Alpaca SIP acceptance

The [first blinded study](RESULTS.md) measured six authoring trials per arm on
synthetic tapes. Both arms scored 6/6 for first-pass workflow and 6/6 for
correctness. The Alpaca acceptance adds a real-data replay of those 12 unchanged
submissions and a fresh native Python authoring trial through Codex CLI. The
replays exercise execution and correctness for an existing submission. The fresh
trial exercises authoring and all three tools.

## Data and runtime

- Alpaca US equities SIP, SPY, raw provider-native one-minute bars, regular
  session on 2026-12-16 from 14:30 to 21:00 UTC. All 390 bars were cached after
  an authenticated ingestion. The same-range cache-only ingest with the current
  simulator produced snapshot
  `b53f5ec507b02a7c5b8ebd5fdfc8b7a2ba750aba5321445a452df3b30b1c4e97`
  with a six-decimal price increment and zero fetched intervals.
- Fincept native Qt HTTP MCP on the authenticated loopback interface, with
  Nautilus execution in the local Docker sandbox. The Qt binary was the
  `e182ff36` native HTTP checkpoint, the Python runtime code was from
  integration commit `622919fe`, and the Codex adapter carried `8ff6e72f`.
  A request without the bearer received HTTP 401.
- Identical settings for all runs included $10,000 starting cash, a $1 fixed
  fee per fill, seed 0, orders at the completed bar close, and no forced exit.
  The independent scorer read the catalog locally and recomputed signals,
  fill timestamps and exact prices, fees, all 390 cash and position marks, and
  ending equity and PnL. It did not call the simulator or either submission.

## Results

All 12 archived submissions completed validation, execution and report-index
retrieval over native HTTP. The experiment compiler translated the JSON
submissions before their validated Python reached the production tools.
Both arms matched every independently expected fill and ledger row in all six
requests.

| Original strategy | Fills per arm | Net PnL per arm | Python score | JSON score |
| --- | ---: | ---: | --- | --- |
| SMA cross | 130 | −$114.81 | Pass | Pass |
| Hysteresis | 0 | $0.00 | Pass | Pass |
| Breakout with price filter | 0 | $0.00 | Pass | Pass |
| Recursive EMA cross | 120 | −$94.64 | Pass | Pass |
| Loss-triggered cooldown | 0 | $0.00 | Pass | Pass |
| Trailing exit and re-entry | 2 | −$15.86 | Pass | Pass |

The three no-trade cases preserved their original thresholds and provide
evidence for the flat path on this session. Their other branches remain
covered by the frozen synthetic tapes. The legacy snapshot ID uses the
original cent-grid simulation for replay compatibility. Four archived
submissions failed the close-fill check on that variant, with the first
differences at sub-cent prices. All four passed after the current snapshot
was rebuilt from the same cached bars.

The fresh external Codex CLI trial used an isolated configuration directory
and scratch project, with shell, web and app tools disabled. The trial packet
contained the native strategy interface, the SMA crossover request and an
opaque Alpaca snapshot ID. Codex submitted
inline Python, validated and ran identical bytes, and retrieved the report
index on the first sequence of calls. The result matched the independent
oracle on all 130 fills, $130 in commissions, 390 equity rows, a flat ending
position, $9,885.19 ending equity and −$114.81 net PnL. The model saw run summary
metrics and report counts. The raw market bars and full ledger stayed local.
An initial CLI bootstrap with an unsigned scratch profile failed before
authoring. A successful default-home smoke check preceded the isolated trial.
Those setup checks are separate from the authoring results.

[Compact evidence](alpaca-evidence.json) records the snapshot hash, artifact
hashes, run IDs, scores and model settings. The matched evidence supports
keeping native Python for the first release. A single historical session and
a single fresh native task add limited evidence about live authoring reliability.

## Reproduction

1. Obtain the same local catalog range with `ingest_data`, using
   `{"source":"alpaca","symbol":"SPY","granularity":"1m","start_ns":"2026-12-16T14:30:00Z","end_ns":"2026-12-16T21:00:00Z"}`.
   Check the returned snapshot ID, row count and six-decimal increment.
2. Use the original `round-1/` source for each native submission. For each
   JSON submission, compile the original bytes with
   `declarative.compile_spec`. Call `validate_strategy` then `run_backtest`
   with the exact same inline `strategy.source` and
   `data = {"source":"alpaca","snapshot_id":"…"}`. Set
   `config = {"starting_cash":"10000.00","fixed_fee":"1.00","seed":0}`
   for execution. Call `get_run_report` with its run ID and `section = "index"`.
3. With the pinned Nautilus Python environment, load the saved local run and
   independently check its full ledger:

   ```sh
   python score_alpaca.py sma-cross "$RUN_ID" \
     --data-dir "$FINCEPT_DATA_DIR" --snapshot-id "$SNAPSHOT_ID"
   ```

   The script also accepts the other five task IDs from `tasks.json`.
