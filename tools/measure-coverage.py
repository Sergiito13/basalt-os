"""Measure two independent LLVM coverage samples from an instrumented host build."""
import argparse
from collections import Counter
import json
import os
from pathlib import Path
import subprocess
import tempfile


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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="single-config Clang build with coverage mapping")
    build = parser.parse_args().build.resolve()
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
    source = Path(next(line.split("=", 1)[1] for line in cache.splitlines()
                       if line.startswith("CMAKE_HOME_DIRECTORY:"))).resolve()
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        result = {module: sample(build, source, Path(tmp), module, pattern)
                  for module, pattern in (("core", "^shell[.]command[.]"),
                                          ("ui", "^ui[.]render_equivalence$"))}
    print(json.dumps(result, indent=2, sort_keys=True))


if __name__ == "__main__":
    main()
