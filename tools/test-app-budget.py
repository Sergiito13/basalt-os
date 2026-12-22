import runpy
import unittest
from pathlib import Path

budget = runpy.run_path(str(Path(__file__).with_name("check-app-budget.py")))
capacity = budget["factory_capacity"]
check = budget["check_budget"]
minimum = budget["MIN_HEADROOM"]


class AppBudgetTests(unittest.TestCase):
    def test_generated_factory_csv(self):
        for size in ("1M", "1024K", "0x100000", "1048576"):
            self.assertEqual(capacity(["# Name, Type, SubType, Offset, Size, Flags",
                                       "nvs,data,nvs,0x9000,24K,",
                                       f"factory,app,factory,0x10000,{size},"]), 1048576)

    def test_missing_duplicate_or_malformed(self):
        for lines in ([], ["factory,app,ota_0,0x10000,1M"],
                      ["factory,app,factory,0", "factory,app,factory,0,1M"],
                      ["f,app,factory,0,1M", "g,app,factory,0,1M"],
                      ["f,app,factory,0,0"], ["f,app,factory,0,?"]):
            with self.assertRaises(ValueError):
                capacity(lines)

    def test_boundary_and_oversize(self):
        slot = 1048576
        self.assertTrue(check(slot, slot - minimum))
        self.assertFalse(check(slot, slot - minimum + 1))
        self.assertFalse(check(slot, slot + 1))
        with self.assertRaises(ValueError):
            check(slot, 0)


if __name__ == "__main__":
    unittest.main()
