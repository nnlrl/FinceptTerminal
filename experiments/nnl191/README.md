# NNL-191 offline strategy interface study

This kit measures strategy authoring against the existing Nautilus execution
path on deterministic synthetic US equity bars. Six requests span thresholds,
rolling comparisons, recursive EMA, a loss-dependent cooldown, and a combined
trailing exit and re-entry gate. Each arm uses the same three frozen tapes per
request. The agent's run uses the first tape. The other two tapes are withheld
until scoring.

The [first offline round](RESULTS.md) records the paired outcomes and replay artifacts.

## Run a round

1. Use the repository's pinned Python 3.13 Nautilus environment and the local
   `fincept/nautilus-sandbox:1` Docker image. If testing a different checkout of
   the engine, set `NNL191_CLI` to its absolute `nautilus_backtest/cli.py` path.
2. For each of the six request IDs in `tasks.json` and each arm (`native`,
   `json`), allocate a fresh local directory. Use a new agent with no inherited
   conversation and the same model, reasoning, tool permissions and budget in
   both arms. Generate the packet below and pass only its output to the agent.
   Each agent receives its task and its own interface, with no examples drawn
   from scored tasks. Keep the evaluator, hidden tapes, reference submissions,
   prior attempts and other agents' results outside the agent's context.
3. Have the agent save its strategy in the allocated trial directory. Keep the
   agent's first response, environment and model settings, all tool calls, and
   final strategy. Do not coach an agent after a failure. Rotate which arm
   runs first by task. Record missing tools, permission denials and environment
   failures separately from interface failures.
4. Score the final artifact. Report the count of first-pass workflows, the
   count of final strategies matching all three tapes, and the count satisfying
   both, with the paired outcomes and failure stage for each request. Include
   attempts with missing artifacts explicitly. For any documentation retest,
   freeze the old and revised packets, then repeat with entirely fresh agents
   and the same tapes, keeping rounds separate.

```sh
python study.py packet sma-cross native /tmp/nnl191-r1-sma-native
python study.py score sma-cross native /tmp/nnl191-r1-sma-native /tmp/nnl191-r1-sma-native/strategy.py
```

`calls.jsonl` records SHA-256 hashes of submitted file contents at each call,
the tool's status and errors, and run IDs. Treat the call log as a trial artifact.
One-shot success requires that the first three calls are successful validation,
execution of the exact validated bytes, and retrieval of that execution's
report. Correctness independently compares actual fills, the full cash,
position and equity ledger, and deterministic metrics to the expected ledger
on all three tapes. A workflow can complete on its first try and still trade
incorrectly, while a corrected submission may pass correctness after a retry.
The evaluator also identifies if the final bytes actually completed validation,
execution and report retrieval during the trial.

The order oracle stores one-based bar numbers and signed share quantities.
Expected fills use that bar's close and the configured fixed per-fill fee.
Worked examples include `hysteresis/tape-3`, where $98.01 and $102.99 do not
trigger, but $98 at bar 6 and $103 at bar 8 do. The two-share round trip yields
$8 after two $1 fees. On `loss-cooldown/tape-1`, entries at bars 6 and 14 are
allowed after loss exits on bars 3 and 11. Earlier qualifying closes within
the two-bar cooldown do not fill. On `trailing-reentry/tape-2`, a $99 close
exits a $101 position via the absolute floor before the $3 trailing rule fires.

## Experiment boundary

The wrapper invokes Fincept's production `cli.py --mcp` for validation,
execution and report retrieval, with a separate `FINCEPT_DATA_DIR` per trial.
It does not exercise the terminal's HTTP MCP transport, authenticate to a
broker, or ingest Schwab data. Record bridged CLI calls separately from
any direct HTTP MCP follow-up. The supplied strategy file is executed only
through the existing Docker sandbox. The study uses no account or network
data.

The JSON translation runs in the experiment wrapper. The compiled strategy
goes through the same engine, checks and Docker sandbox as native Python.
The prototype covers fixed whole-share market orders, one symbol's bars,
conditional arithmetic, fixed historical offsets and simultaneous state
updates. Native Nautilus callbacks and arbitrary Python can additionally
express dynamic lookbacks and order-event-driven or multi-instrument logic.
An experiment result on these six tasks alone cannot establish a production
advantage for either interface. This directory changes no production tools
or schemas.

## Harness self-check

Run `python verify_kit.py` in the pinned environment before a round. The test
uses prepared specimens only. It verifies packet separation, all 18 fixed
declarative expectations, a matching native specimen, and a native specimen
that successfully completes the workflow but fails correctness. These runs
test the harness and never enter the agent-trial results.
