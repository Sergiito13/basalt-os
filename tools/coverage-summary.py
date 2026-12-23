"""Print measured coverage report counters for review."""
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
