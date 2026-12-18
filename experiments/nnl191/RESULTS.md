# NNL-191 first offline round

Twelve fresh Codex agents with no inherited conversation each received one
generated packet and one submission path. They used the same inherited model
and reasoning settings. Native trials were nominally launched first for each
pair, with overlapping work and no randomized order. Each pair used the same
request, execution settings and three fixed synthetic ACME US equity tapes.
The first tape was available through the tools. The other two were used only
by the scorer.

| Request | Python one-shot | Python correct | JSON one-shot | JSON correct |
| --- | --- | --- | --- | --- |
| SMA cross | Pass | 3/3 | Pass | 3/3 |
| Hysteresis thresholds | Pass | 3/3 | Pass | 3/3 |
| Breakout with price filter | Pass | 3/3 | Pass | 3/3 |
| Recursive EMA cross | Pass | 3/3 | Pass | 3/3 |
| Loss-triggered cooldown | Pass | 3/3 | Pass | 3/3 |
| Trailing exit and re-entry gate | Pass | 3/3 | Pass | 3/3 |
| **Trials passing each measure** | **6/6** | **6/6** | **6/6** | **6/6** |

One-shot means the first three recorded calls validated the submitted bytes,
ran those same bytes, and fetched that run's report. Every trial recorded exactly
those three calls, all successful, on its final submission. The separate
correctness score compared fills, fees, the full bar-by-bar cash, position and
equity ledger, and selected deterministic metrics against the frozen expected
orders. Both arms passed both measures on 6/6 trials. All 36 replay scores
matched. No validation, execution, report retrieval or correctness failure
was observed. There was no observed documentation failure to motivate a
revision, and this round contains no documentation retest.

## Runtime and scope

The trial wrapper called production `cli.py --mcp` on Python 3.13.12 with
NautilusTrader 2.0.0rc10. Both arms used the real `fincept/nautilus-sandbox:1`
Docker execution path (`linux/arm64`, image ID
`sha256:dbc5571700ce7852958ce434e1d94180e56e92e9b55aa25ec96ec868d040d8a3`).
The tested harness commit was `35e8203c1e88159a011347c760436b994f861b4b`.
The wrapper translated JSON into Python before sending it down the same
validation and execution path. This round exercised CLI MCP semantics with
synthetic bars. It provides no direct HTTP MCP, Claude Code, or authenticated
Schwab data-ingestion evidence. The [Alpaca SIP follow-up](ALPACA_RESULTS.md) records native HTTP
MCP replays and the fresh Codex verification. Schwab account acceptance
is tracked separately in NNL-185.

Six paired requests with one agent per arm and request, one model setting and
fixed short tapes give limited ability to detect a reliability difference.
The score starts at the first wrapper call and does not measure offline
drafting effort or correctness outside the supplied tapes. The JSON prototype
covers a single instrument, fixed whole-share market orders, fixed historical
offsets and simultaneous state updates. Native Python also supports dynamic
lookbacks, order-event callbacks and multi-instrument strategies. Those
additional cases were outside this round.

Use native Python Strategy subclasses for the first release. The JSON arm
expressed all six requests and showed no observed improvement in one-shot
success or correctness. A production JSON interface would require its own
schema, compiler and compatibility maintenance. Revisit the decision if
broader trials establish a benefit that justifies those costs.

## Reproduce the scoring

The [raw trial summary](round-1/trials.jsonl) records one row per trial with
tool calls, status codes, run IDs, tape-level judgments and hashes of the
submission, packet, call log and scorer output. The adjacent files preserve
the exact submitted strategy bytes. The harness source and fixed tapes are
in this directory. The packet hashes include the generation-time paths.
Replay checks the recorded workflow and executes the archived strategy on
all three tapes. The replay cannot regenerate the original agent sessions.

From `experiments/nnl191`, in the pinned environment with Docker running,
prepare a scratch directory and replay one archived trial as follows. Change
the case, arm and submission suffix for the other trials.

```sh
TRIAL_DIR="$(mktemp -d)"
python - "$TRIAL_DIR" <<'PY'
import json
from pathlib import Path
import sys

rows = [json.loads(line) for line in Path("round-1/trials.jsonl").read_text().splitlines()]
trial = next(row for row in rows if (row["case"], row["arm"]) == ("sma-cross", "native"))
calls = "".join(json.dumps(call) + "\n" for call in trial["tool_calls"])
(Path(sys.argv[1]) / "calls.jsonl").write_text(calls)
PY
python study.py score sma-cross native "$TRIAL_DIR" round-1/sma-cross-native.py
```
