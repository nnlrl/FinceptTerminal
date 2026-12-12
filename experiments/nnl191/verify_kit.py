"""Run hand-authored interface checks through the shared CLI and Docker sandbox."""

import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from study import HERE, read_json, score_artifact, submission
from declarative import compile_spec


NATIVE_HYSTERESIS = """
from nautilus_trader.model import OrderSide, Quantity
from nautilus_trader.trading import Strategy

class Hysteresis(Strategy):
    def __init__(self, context):
        super().__init__()
        self.context = context
        self.held = False

    def on_start(self):
        self.subscribe_bars(self.context.bar_type)

    def on_bar(self, bar):
        close = bar.close.as_decimal()
        if self.held and close >= 103:
            side = OrderSide.SELL
        elif not self.held and close <= 98:
            side = OrderSide.BUY
        else:
            return
        order = self.order_factory.market(
            self.context.instrument_id, side, Quantity.from_int(2)
        )
        self.submit_order(order)
        self.held = side == OrderSide.BUY

def make_strategy(context, parameters):
    return Hysteresis(context)
"""


class StudySeam(unittest.TestCase):
    def test_packets_are_arm_specific_and_do_not_print_tapes(self):
        for arm, other in (("json", "native"), ("native", "json")):
            with self.subTest(arm=arm):
                result = subprocess.run(
                    [sys.executable, str(HERE / "study.py"), "packet", "sma-cross", arm, "/tmp/nnl191-test"],
                    text=True, capture_output=True, check=True,
                )
                self.assertIn(read_json(HERE / "tasks.json")["sma-cross"], result.stdout)
                self.assertIn((HERE / f"interface-{arm}.md").read_text(), result.stdout)
                self.assertNotIn((HERE / f"interface-{other}.md").read_text(), result.stdout)
                self.assertNotIn("fixtures.json", result.stdout)
                self.assertNotIn("tape-1", result.stdout)

    def test_cli_score_separates_one_shot_from_correctness(self):
        with tempfile.TemporaryDirectory(prefix="nnl191-mutation-") as temp:
            directory = Path(temp)
            path = directory / "strategy.py"
            path.write_text(NATIVE_HYSTERESIS.replace("close >= 103", "close >= 104"))
            common = [sys.executable, str(HERE / "study.py")]

            def invoke(command, *arguments):
                result = subprocess.run(
                    [*common, command, "hysteresis", "native", temp, *arguments],
                    text=True, capture_output=True, check=True,
                )
                return json.loads(result.stdout)

            self.assertEqual(invoke("call", "validate_strategy", str(path)), {"valid": True})
            run_id = invoke("call", "run_backtest", str(path))["run_id"]
            self.assertEqual(invoke("call", "get_run_report", run_id)["run_id"], run_id)
            score = invoke("score", str(path))
            self.assertTrue(score["one_shot_success"])
            self.assertTrue(score["workflow_completed_with_final_artifact"])
            self.assertFalse(score["correct_all_fixtures"])

    def test_native_and_declarative_round_trip_match_independent_fills(self):
        cases = read_json(HERE / "fixtures.json")
        with tempfile.TemporaryDirectory(prefix="nnl191-native-") as temp:
            path = Path(temp) / "strategy.py"
            path.write_text(NATIVE_HYSTERESIS)
            _, source = submission(path, "native")
            results = score_artifact(source, cases["hysteresis"])
            self.assertTrue(all(result["correct"] for result in results), results)
        specs = read_json(HERE / "reference-json.json")
        self.assertEqual(set(specs), set(cases))
        for case, spec in specs.items():
            with self.subTest(case=case):
                results = score_artifact(compile_spec(json.dumps(spec)), cases[case])
                self.assertTrue(all(result["correct"] for result in results), results)


if __name__ == "__main__":
    unittest.main()
