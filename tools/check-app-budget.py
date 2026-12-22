"""Check actual application image size against the generated factory partition."""
import csv
import sys
from pathlib import Path

MIN_HEADROOM = 32 * 1024


def partition_size(text):
    text = text.strip().lower()
    if text.endswith(("k", "m")):
        return int(text[:-1], 0) * (1024 if text.endswith("k") else 1024 * 1024)
    return int(text, 0)


def factory_capacity(lines):
    matches = []
    for row in csv.reader(lines):
        if not row or not row[0].strip() or row[0].lstrip().startswith("#"):
            continue
        if len(row) < 5:
            raise ValueError("Malformed partition row")
        if row[1].strip().lower() in ("app", "0", "0x0", "0x00") and row[2].strip().lower() in (
            "factory", "0", "0x0", "0x00"
        ):
            matches.append(partition_size(row[4]))
    if len(matches) != 1 or matches[0] <= 0:
        raise ValueError("Expected exactly one positive factory app partition")
    return matches[0]


def check_budget(capacity, image):
    if image <= 0 or capacity <= 0:
        raise ValueError("Invalid application image or partition size")
    return capacity - image >= MIN_HEADROOM


def main(args):
    if len(args) != 2:
        print("Usage: check-app-budget.py partition.csv application.bin", file=sys.stderr)
        return 2
    try:
        with Path(args[0]).open(encoding="utf-8") as table:
            capacity = factory_capacity(table)
        image = Path(args[1]).stat().st_size
        accepted = check_budget(capacity, image)
        remaining = capacity - image
        print(f"Factory app: {image} / {capacity} bytes, free {remaining} bytes "
              f"({remaining / capacity:.2%}); minimum {MIN_HEADROOM} bytes")
        if not accepted:
            print("Application flash reserve below policy; review size before merge.", file=sys.stderr)
        return 0 if accepted else 1
    except (OSError, ValueError) as error:
        print(f"Cannot verify application budget: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
