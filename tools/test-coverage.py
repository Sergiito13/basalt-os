"""Exercise the numerical and scope guard without requiring a compiler."""
import copy
import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location("coverage", Path(__file__).with_name("measure-coverage.py"))
coverage = importlib.util.module_from_spec(spec)
spec.loader.exec_module(coverage)


def report():
    totals = {}
    for metric in coverage.METRICS:
        totals.update({f"{metric}_count": 1000, f"{metric}_covered": 800})
    return {"schema": 1, "scope": "gcc-host-suite", "toolchain": "GCC 13 / gcovr 8.6", "tests": ["a"],
            "modules": {name: {"totals": totals.copy()} for name in coverage.MODULES}}


class RegressionGuard(unittest.TestCase):
    def test_summary_aggregates_unique_source_lines(self):
        files = [{"filename": f"{name}/source.cpp", "line_total": 10, "line_covered": 9,
                  "function_total": 2, "function_covered": 2, "branch_total": 4,
                  "branch_covered": 3} for name in coverage.MODULES]
        data = {"gcovr/summary_format_version": "0.6", "files": files}
        modules = coverage.summarize_gcovr(data)
        self.assertEqual(modules["core"]["totals"]["lines_covered"], 9)
        data["files"].append(files[0])
        with self.assertRaises(ValueError):
            coverage.summarize_gcovr(data)

    def test_equal_and_new_tests(self):
        old = report()
        new = copy.deepcopy(old)
        new["tests"].append("b")
        self.assertEqual(coverage.regressions(old, new), [])

    def test_line_drop_blocks(self):
        old, new = report(), report()
        new["modules"]["core"]["totals"]["lines_covered"] = 789
        self.assertEqual(len(coverage.regressions(old, new)), 1)

    def test_small_branch_drop_allowed(self):
        old, new = report(), report()
        new["modules"]["ui"]["totals"]["branches_covered"] = 790
        self.assertEqual(coverage.regressions(old, new), [])

    def test_missing_module_measurement_blocks(self):
        old, new = report(), report()
        new["modules"]["simulator"]["totals"]["functions_count"] = 0
        self.assertEqual(len(coverage.regressions(old, new)), 1)

    def test_incompatible_scope_or_tests_rejected(self):
        old, new = report(), report()
        new["toolchain"] = "GCC 14"
        with self.assertRaises(ValueError):
            coverage.regressions(old, new)
        new = report()
        new["tests"] = []
        with self.assertRaises(ValueError):
            coverage.regressions(old, new)


if __name__ == "__main__":
    unittest.main()
