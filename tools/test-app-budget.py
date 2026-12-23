import contextlib
import io
import runpy
import tempfile
import unittest
from pathlib import Path

budget = runpy.run_path(str(Path(__file__).with_name("check-app-budget.py")))
table = budget["table_entries"]
config = budget["build_layout"]
check = budget["check_budget"]
minimum = budget["MIN_HEADROOM"]
root = budget["ROOT"]
flash = 8 * 1024 * 1024
table_offset = 0x8000
slot = 0x280000

VALID = [
    "# Name, Type, SubType, Offset, Size, Flags",
    "nvs,data,nvs,0x9000,24K,",
    "phy_init,data,phy,0xf000,4K,",
    "factory,app,factory,0x10000,2560K,",
]


class AppBudgetTests(unittest.TestCase):
    def test_reviewed_layout_and_generated_notation(self):
        source = (root / "firmware/cardputer-adv/partitions.csv").read_text(encoding="utf-8").splitlines()
        expected = table(source, flash, table_offset)
        self.assertEqual(expected, table(VALID, flash, table_offset))
        self.assertEqual(expected[-1].size, slot)
        self.assertEqual(expected[-1].end, 0x290000)
        self.assertEqual(flash - expected[-1].end, 0x570000)
        for size in ("2560K", "0x280000", "2621440"):
            self.assertEqual(table(VALID[:-1] + [f"factory,0x00,0x00,0x10000,{size},"],
                                   flash, table_offset), expected)

    def test_legacy_size_supported_for_comparison(self):
        for size in ("1M", "1024K", "0x100000", "1048576"):
            self.assertEqual(table(VALID[:-1] + [f"factory,app,factory,0x10000,{size},"],
                                   flash, table_offset)[-1].size, 1048576)

    def test_invalid_layouts(self):
        malformed = (
            [],
            VALID[:-1],
            VALID[:-1] + ["factory,app,ota_0,0x10000,1M"],
            VALID + ["other,app,factory,0x290000,1M"],
            VALID + ["factory,data,nvs,0x290000,4K"],
            VALID + ["extra,data,nvs,0x280000,4K"],  # overlaps factory
            VALID + ["extra,data,nvs,0x800000,4K"],  # past physical end
            VALID + ["extra,data,nvs,0x8000,4K"],    # partition table
            VALID + ["extra,data,nvs,0x290001,4K"],  # unaligned data
            VALID[:-1] + ["factory,app,factory,0x11000,2560K"], # unaligned app
            VALID[:-1] + ["factory,app,factory,0x10000,0"],
            VALID[:-1] + ["factory,app,factory,0x10000,?"],
            VALID[:-1] + ["factory,app,factory,0x10000,0x280001"],
            VALID[:-1] + ["factory,app,factory,0x10000,8M"],
            VALID[:-1] + ["factory,app,factory,0"],
        )
        for rows in malformed:
            with self.subTest(rows=rows), self.assertRaises(ValueError):
                table(rows, flash, table_offset)

    def test_configuration_agrees_with_target_defaults(self):
        defaults = budget["config_values"]((root / "firmware/cardputer-adv/sdkconfig.defaults")
                                           .read_text(encoding="utf-8").splitlines())
        generated = {**defaults, "CONFIG_ESPTOOLPY_FLASHSIZE": '"8MB"'}
        self.assertEqual(config(defaults, generated), (flash, table_offset, "partitions.csv"))
        for key, value in (("CONFIG_ESPTOOLPY_FLASHSIZE", '"4MB"'),
                           ("CONFIG_PARTITION_TABLE_CUSTOM", "n"),
                           ("CONFIG_PARTITION_TABLE_CUSTOM_FILENAME", '"other.csv"'),
                           ("CONFIG_PARTITION_TABLE_OFFSET", "0x9000")):
            with self.subTest(key=key), self.assertRaises(ValueError):
                config(defaults, {**generated, key: value})

    def test_cli_rejects_valid_but_different_generated_layout(self):
        defaults = (root / "firmware/cardputer-adv/sdkconfig.defaults").read_text(encoding="utf-8")
        with tempfile.TemporaryDirectory() as work:
            folder = Path(work)
            config_file = folder / "sdkconfig"
            config_file.write_text(defaults + 'CONFIG_ESPTOOLPY_FLASHSIZE="8MB"\n', encoding="utf-8")
            generated_csv = folder / "partitions.csv"
            image = folder / "app.bin"
            args = [str(generated_csv), str(image), str(config_file)]
            with image.open("wb") as stream:
                stream.truncate(slot - minimum)
            with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
                generated_csv.write_text("\n".join(VALID), encoding="utf-8")
                self.assertEqual(budget["main"](args), 0)
                with image.open("ab") as stream:
                    stream.write(b"x")
                self.assertEqual(budget["main"](args), 1)
                generated_csv.write_text("\n".join(VALID[:-1] + ["factory,app,factory,0x10000,1M,"]),
                                         encoding="utf-8")
                self.assertEqual(budget["main"](args), 2)


    def test_reserve_boundary_and_oversize(self):
        self.assertEqual(minimum, 32 * 1024)
        self.assertTrue(check(slot, slot - minimum))
        self.assertFalse(check(slot, slot - minimum + 1))
        self.assertFalse(check(slot, slot + 1))
        with self.assertRaises(ValueError):
            check(slot, 0)


if __name__ == "__main__":
    unittest.main()
