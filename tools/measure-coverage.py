"""Measure the full instrumented host suite, or the historical LLVM samples."""
import argparse
from collections import Counter
import json
import os
from pathlib import Path
import subprocess
import tempfile
import sys


def sample(build, source, folder, module, pattern):
    # CTest may run the case enumerator. Keep its profile out of the measured calls.
    env = dict(os.environ, LLVM_PROFILE_FILE=str(folder / "discovery.profraw"))
    listing = subprocess.check_output(
        ["ctest", "--test-dir", build, "--show-only=json-v1", "-R", pattern], env=env)
    tests = json.loads(listing)["tests"]
    if not tests or any(not t.get("command") for t in tests):
        raise SystemExit(f"Build all sample targets first ({module})")
    binaries = {t["command"][0] for t in tests}
    if len(binaries) != 1 or len({t["name"] for t in tests}) != len(tests):
        raise SystemExit(f"Expected unique tests from a single executable for {module}")

    profiles = []
    for i, test in enumerate(tests):
        profile = folder / f"{module}-{i}.profraw"
        env["LLVM_PROFILE_FILE"] = str(profile)
        subprocess.run(test["command"], check=True, cwd=build, env=env, stdout=subprocess.DEVNULL)
        if not profile.is_file() or not profile.stat().st_size:
            raise SystemExit(f"No LLVM profile from {test['name']}. Check instrumentation.")
        profiles.append(profile)

    merged = folder / f"{module}.profdata"
    subprocess.run(["llvm-profdata", "merge", "-j", "2", "-sparse", *profiles, "-o", merged],
                   check=True)
    raw = subprocess.check_output(["llvm-cov", "export", "-summary-only", "-num-threads=2",
                                   "-instr-profile", merged, binaries.pop()])
    files = {}
    totals = Counter()
    for item in json.loads(raw)["data"][0]["files"]:
        path = Path(item["filename"]).resolve()
        if not path.is_relative_to(source / module):
            continue
        relative = path.relative_to(source).as_posix()
        if relative in files:
            raise SystemExit(f"Repeated source: {relative}")
        files[relative] = item["summary"]
        for metric in ("lines", "functions", "regions", "branches"):
            for count in ("covered", "count"):
                totals[f"{metric}_{count}"] += item["summary"][metric][count]
    if not totals["lines_count"]:
        raise SystemExit(f"No mapped {module} sources in this build")
    return {"tests": sorted(t["name"] for t in tests), "files": files, "totals": dict(totals)}




MODULES = ("core", "ui", "simulator", "firmware")
METRICS = {"lines": "line", "functions": "function", "branches": "branch"}


def summarize_gcovr(data):
    if data["gcovr/summary_format_version"] != "0.6":
        raise ValueError("Unsupported gcovr summary schema")
    modules = {name: {"files": {}, "totals": {}} for name in MODULES}
    for item in data["files"]:
        path = Path(item["filename"])
        if path.is_absolute() or not path.parts or ".." in path.parts:
            raise ValueError(f"Unexpected source path: {path}")
        module = path.parts[0]
        if module not in modules:
            continue
        files = modules[module]["files"]
        key = path.as_posix()
        if key in files:
            raise ValueError(f"Repeated source: {key}")
        counts = {}
        for metric, gcov in METRICS.items():
            covered, total = item[f"{gcov}_covered"], item[f"{gcov}_total"]
            if not isinstance(covered, int) or not isinstance(total, int) or not 0 <= covered <= total:
                raise ValueError(f"Invalid coverage counters: {key}/{metric}")
            counts[f"{metric}_covered"] = covered
            counts[f"{metric}_count"] = total
        files[key] = counts
    for name, result in modules.items():
        totals = Counter()
        for summary in result["files"].values():
            totals.update(summary)
        if not totals["lines_count"]:
            raise ValueError(f"No mapped {name} sources in host coverage")
        result["totals"] = dict(totals)
    return modules


def suite(build, source, gcovr, gcov):
    # A previous execution could leave counters for tests no longer present.
    if any(build.rglob("*.gcda")):
        raise SystemExit("Full-suite coverage requires a fresh instrumented build directory")
    if not any(build.rglob("*.gcno")):
        raise SystemExit("No GCC coverage mapping. Configure -DBASALT_COVERAGE=ON with GCC")
    listing = subprocess.check_output(
        ["ctest", "--test-dir", build, "--show-only=json-v1"])
    tests = json.loads(listing)["tests"]
    if not tests or len({t["name"] for t in tests}) != len(tests):
        raise SystemExit("Empty or duplicate full CTest suite")
    if any(not t.get("command") for t in tests):
        raise SystemExit("Build all CTest targets first")
    # Keep test logs on stderr so stdout is a machine-readable report.
    subprocess.run(["ctest", "--test-dir", build, "--output-on-failure",
                    "--no-tests=error", "--timeout", "60"], check=True, stdout=sys.stderr)
    command = [gcovr, "--root", source, "--gcov-executable", gcov,
               "--filter", r"^(core|ui|simulator|firmware)/", "-j", "2",
               build, "--json-summary"]
    data = json.loads(subprocess.check_output(command, cwd=source))
    return {
        "schema": 1,
        "toolchain": (subprocess.check_output([gcov, "--version"], text=True).strip().splitlines()[0]
                      + " / " + subprocess.check_output([gcovr, "--version"], text=True).strip().splitlines()[0]),
        "scope": "gcc-host-suite",
        "tests": sorted(t["name"] for t in tests),
        "modules": summarize_gcovr(data),
    }

def regressions(base, current):
    if (base["schema"], base["scope"], base["toolchain"]) != (
            current["schema"], current["scope"], current["toolchain"]):
        raise ValueError("Coverage tooling/scope changed; establish a comparable reviewed baseline")
    # Existing tests cannot silently disappear. New meaningful tests are welcome.
    if not set(base["tests"]).issubset(current["tests"]):
        raise ValueError("Coverage comparison has missing baseline tests")
    failures = []
    for name in MODULES:
        old, new = (report["modules"][name]["totals"] for report in (base, current))
        for metric, tolerance in (("lines", 1.0), ("functions", 2.0), ("branches", 2.0)):
            count, covered = f"{metric}_count", f"{metric}_covered"
            # Zero denominators are not a percentage; report only.
            if not old.get(count):
                continue
            if not new.get(count):
                failures.append(f"{name}/{metric}: missing mapped elements")
                continue
            before, after = 100 * old[covered] / old[count], 100 * new[covered] / new[count]
            if before - after > tolerance:
                failures.append(f"{name}/{metric}: {before:.2f}% -> {after:.2f}% "
                                f"(limit {tolerance:g} percentage points)")
    return failures
def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="single-config instrumented host build")
    parser.add_argument("--suite", action="store_true", help="run the full host suite")
    parser.add_argument("--gcovr", default="gcovr")
    parser.add_argument("--gcov", default="gcov")
    parser.add_argument("--baseline", type=Path, help="compare a prior full-suite JSON report")
    args = parser.parse_args()
    build = args.build.resolve()
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
    source = Path(next(line.split("=", 1)[1] for line in cache.splitlines()
                       if line.startswith("CMAKE_HOME_DIRECTORY:"))).resolve()
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        if args.suite:
            result = suite(build, source, args.gcovr, args.gcov)
        else:
            result = {module: sample(build, source, Path(tmp), module, pattern)
                      for module, pattern in (("core", "^shell[.]command[.]"),
                                              ("ui", "^ui[.]render_equivalence$"))}
    print(json.dumps(result, indent=2, sort_keys=True))
    if args.baseline:
        if not args.suite:
            parser.error("--baseline requires --suite")
        failures = regressions(json.loads(args.baseline.read_text(encoding="utf-8")), result)
        for failure in failures:
            print(f"Coverage regression: {failure}", file=sys.stderr)
        if failures:
            sys.exit(1)


if __name__ == "__main__":
    main()
