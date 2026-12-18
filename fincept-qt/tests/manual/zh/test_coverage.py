"""Exercise the evidence manifest without launching a terminal."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


class CoverageTest(unittest.TestCase):
    def test_unseen_and_unusable_evidence_never_counts_as_reviewable(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            ids = ["visible", "copy", "covered", "empty", "absent", "missing", "blank", "bad"]
            inventory = {"shared": ["dock:" + page for page in ids], "hidden_in_no_auth": ["dock:hidden"]}
            (root / "inventory.json").write_text(json.dumps({"entries": inventory}))
            for page in ids + ["hidden"]:
                if page == "absent":
                    continue
                if page != "missing":
                    (root / f"{page}.png").write_bytes(("visible" if page == "copy" else page).encode())
                record = {
                    "visible": page != "covered",
                    "painted": page != "blank",
                    "text": [] if page == "empty" else ["定价Â·" if page == "bad" else "定价"],
                }
                (root / f"{page}.json").write_text(json.dumps(record))
            result = subprocess.run(
                [sys.executable, str(Path(__file__).with_name("coverage_report.py")),
                 "noauth", str(root / "inventory.json"), d],
                capture_output=True, text=True,
            )
            self.assertEqual(result.returncode, 1, result.stderr)
            statuses = {key: value["status"] for key, value in json.loads(result.stdout).items()}
            self.assertEqual(statuses, {
                "visible": "duplicate", "copy": "duplicate", "covered": "obscured",
                "empty": "no visible text", "absent": "unobserved", "missing": "no image",
                "blank": "blank", "bad": "encoding", "hidden": "unexpected route",
            })


if __name__ == "__main__":
    unittest.main()
