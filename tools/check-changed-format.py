"""Run clang-format only on added/modified C++ lines; report the proposed diff."""
import argparse
import difflib
from pathlib import Path
import re
import subprocess
import sys


def git(*args):
    return subprocess.check_output(["git", *args])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("base")
    parser.add_argument("--formatter", default="clang-format")
    parser.add_argument("--strict", action="store_true")
    args = parser.parse_args()
    base = git("rev-parse", "--verify", args.base + "^{commit}").decode().strip()
    paths = git("diff", "--diff-filter=AMR", "--name-only", "-z", base, "HEAD", "--",
                "*.cpp", "*.hpp", "*.h", "*.cc", "*.cxx").decode().split("\0")
    differences = False
    for name in filter(None, paths):
        path = Path(name)
        if not path.is_file():
            raise SystemExit(f"Changed C++ file not found: {name}")
        patch = git("diff", "--no-ext-diff", "--no-color", "--unified=0", base, "HEAD",
                    "--", name).decode()
        ranges = []
        for match in re.finditer(r"^@@ .*? \+(\d+)(?:,(\d+))? @@", patch, re.M):
            start, count = int(match[1]), int(match[2] or 1)
            if count:
                ranges.append(f"--lines={start}:{start+count-1}")
        if not ranges:
            continue
        original = path.read_text(encoding="utf-8")
        formatted = subprocess.check_output(
            [args.formatter, "--style=file", *ranges, str(path)], text=True, encoding="utf-8")
        delta = "".join(difflib.unified_diff(
            original.splitlines(keepends=True), formatted.splitlines(keepends=True),
            fromfile=name, tofile=name))
        if delta:
            differences = True
            print(delta, end="")
    if not differences:
        print("No formatting differences on modified C++ lines.")
    return int(args.strict and differences)


if __name__ == "__main__":
    sys.exit(main())
