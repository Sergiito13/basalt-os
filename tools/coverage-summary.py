"""Print report counters and the compact reproducible baseline for review."""
import json
from pathlib import Path
import sys

for path in sys.argv[1:]:
    report = json.loads(Path(path).read_text(encoding="utf-8"))
    print(f"{path}: {len(report['tests'])} tests, {report['toolchain']}")
    for name, result in report["modules"].items():
        totals = result["totals"]
        print(name, " ".join(
            f"{metric}: {totals[f'{metric}_covered']}/{totals[f'{metric}_count']}"
            for metric in ("lines", "functions", "branches")))
    compact = {key: report[key] for key in ("schema", "scope", "toolchain", "tests")}
    compact["modules"] = {name: {"totals": result["totals"]}
                          for name, result in report["modules"].items()}
    print("Compact baseline:", json.dumps(compact, sort_keys=True))
