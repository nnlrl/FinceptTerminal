"""Compare a fresh audit inventory against one isolated visual walk."""
import argparse
import collections
import hashlib
import json
from pathlib import Path


def report(mode, inventory, root):
    entries = inventory["entries"]
    expected = set(entries["shared"])
    if mode == "auth":
        expected.update(entries["hidden_in_no_auth"])
    docks = {s.removeprefix("dock:") for s in expected if s.startswith("dock:")}
    # The legacy workbench ID opens a section of Agent Config. Report its
    # own evidence without counting it as a separate factory.
    if "agent_config" in docks:
        docks.add("agent_workbench")
    observed = {p.stem for p in root.glob("*.json") if p.name != "inventory.json"}
    images = {p.stem: hashlib.sha256(p.read_bytes()).hexdigest()
              for p in root.glob("*.png") if p.stat().st_size}
    counts = collections.Counter(images.values())
    rows = {}
    for key in sorted(docks | observed):
        info = json.loads((root / f"{key}.json").read_text()) if key in observed else {}
        text = " · ".join(info.get("text", []))
        if key not in docks:
            status = "unexpected route"
        elif key not in observed:
            status = "unobserved"
        elif not info.get("visible"):
            status = "obscured"
        elif key not in images:
            status = "no image"
        elif not info.get("painted"):
            status = "blank"
        elif counts[images[key]] > 1:
            status = "duplicate"
        elif not text.strip():
            status = "no visible text"
        elif any(marker in text for marker in ("\ufffd", "\u00c2\u00b7")):
            status = "encoding"
        else:
            status = "review required"
        rows[key] = {**info, "status": status, "sha256": images.get(key)}
    return rows


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("auth", "noauth"))
    parser.add_argument("inventory", type=Path)
    parser.add_argument("shots", type=Path)
    args = parser.parse_args()
    rows = report(args.mode, json.loads(args.inventory.read_text()), args.shots)
    print(json.dumps(rows, indent=2, ensure_ascii=False))
    raise SystemExit(int(not rows or any(r["status"] != "review required" for r in rows.values())))
