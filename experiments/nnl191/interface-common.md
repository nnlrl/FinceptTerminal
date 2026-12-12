## Offline Nautilus strategy tools

Use the task's designated fixture through this command prefix:

    {prefix}

Append the following tool and argument to the prefix:

| Tool | Argument | Success output |
| --- | --- | --- |
| `validate_strategy` | Path to your strategy file | `{"valid":true}` |
| `run_backtest` | Same strategy file | `run_id` and summary `metrics` |
| `get_run_report` | The resulting `run_id` | `manifest`, `fills`, `equity_curve`, `metrics` |

Each command outputs JSON. Errors have `code` and `error`. Complete all three calls in order, using the same submission file for validation and execution. If a call fails, you may revise and retry, then report the error and what you changed. Submit the final strategy file and the observed `run_id`. Use only this interface documentation and the task statement, and do not look inside the study files or other submissions.

Each input is a single synthetic US equity, one completed flat OHLC bar at a time, starting with zero shares. Position rules are long-only and never add to an existing position. The current bar is available on its close. Issue at most one market order per bar. Orders fill at the current bar price, one dollar fixed fee per fill, starting cash $10,000. Hold the existing position when no trade is requested. Leave the position as is on the final bar. The strategy must work on other sequences of the same kind and must derive decisions from the available bars.
