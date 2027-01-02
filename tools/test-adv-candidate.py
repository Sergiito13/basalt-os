"""Synthetic, offline candidate package regression tests; never a flash test."""
import hashlib
import json
from pathlib import Path
import runpy
import struct
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
export = runpy.run_path(str(ROOT / "tools/export-adv-candidate.py"))["export_candidate"]
COMMIT = "a" * 40


def esp_image():
    header = bytearray(24)
    header[:2] = b"\xe9\x01"
    header[12:14] = b"\x09\x00"
    header[23] = 1
    body = bytes(header) + struct.pack("<II", 0x40380000, 4) + b"1234"
    checksum = 0xef ^ 49 ^ 50 ^ 51 ^ 52
    data = body + bytes((-len(body)-1) % 16) + bytes([checksum])
    return data + hashlib.sha256(data).digest()


def partitions():
    data = b"".join(struct.pack("<HBBII16sI", 0x50aa, kind, subtype, offset, size,
                                label.encode(), 0)
                    for kind, subtype, offset, size, label in
                    [(1, 2, 0x9000, 0x6000, "nvs"), (1, 1, 0xf000, 0x1000, "phy_init"),
                     (0, 0, 0x10000, 0x280000, "factory")])
    data += b"\xeb\xeb" + b"\xff" * 14 + hashlib.md5(data).digest()
    return data + b"\xff" * (0xc00 - len(data))


class CandidateTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.build = self.root / "build"
        self.out = self.root / "candidate"
        (self.build / "bootloader").mkdir(parents=True)
        (self.build / "partition_table").mkdir()
        self.out.mkdir()
        (self.build / "bootloader/bootloader.bin").write_bytes(esp_image())
        (self.build / "basalt_cardputer_adv.bin").write_bytes(esp_image())
        (self.build / "partition_table/partition-table.bin").write_bytes(partitions())
        self.meta = {"flash_files": {"0x0": "bootloader/bootloader.bin", "0x8000": "partition_table/partition-table.bin", "0x10000": "basalt_cardputer_adv.bin"},
                     "flash_settings": {"flash_mode": "dio", "flash_freq": "80m", "flash_size": "8MB"},
                     "extra_esptool_args": {"chip": "esp32s3"}}
        self.save_meta()

    def save_meta(self):
        (self.build / "flasher_args.json").write_text(json.dumps(self.meta), encoding="utf-8")

    def package(self, variant="interactive", commit=COMMIT):
        return export(self.build, self.out, variant, commit)

    def reject(self):
        with self.assertRaises((ValueError, OSError)):
            self.package()
        self.assertFalse((self.out / "manifest.json").exists())

    def test_success_and_exact_hashes(self):
        self.package()
        m = json.loads((self.out / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(m["commit"], COMMIT)
        self.assertEqual(m["sdkVersion"], "5.5.7")
        self.assertEqual(m["factoryCapacity"], 0x280000)
        self.assertEqual([x["name"] for x in m["files"]], ["bootloader.bin", "partition-table.bin", "application.bin"])
        self.assertEqual([x["address"] for x in m["files"]], [0, 0x8000, 0x10000])
        for row in m["files"]:
            content = (self.out / row["name"]).read_bytes()
            self.assertEqual(row["bytes"], len(content))
            self.assertEqual(row["sha256"], hashlib.sha256(content).hexdigest())
        self.assertEqual(hashlib.sha256((self.out / "BMI270-config-LICENSE.txt").read_bytes()).hexdigest(),
                         "ac432a39cce59059285fecc364cde65736a867541fb030dc8a517c414b087def")
        self.assertEqual(sorted(x.name for x in self.out.iterdir()), ["BMI270-config-LICENSE.txt", "application.bin", "bootloader.bin", "manifest.json", "partition-table.bin"])

    def test_unexpected_ota_and_offset(self):
        self.meta["flash_files"]["0xd000"] = "ota_data_initial.bin"
        self.save_meta()
        self.reject()

    def test_path_traversal(self):
        self.meta["flash_files"]["0x0"] = "../bootloader.bin"
        self.save_meta()
        self.reject()

    def test_encrypted(self):
        self.meta["app"] = {"encrypted": True}
        self.save_meta()
        self.reject()

    def test_bad_flash_geometry(self):
        self.meta["flash_settings"]["flash_size"] = "16MB"
        self.save_meta()
        self.reject()

    def test_partition_corruption(self):
        path = self.build / "partition_table/partition-table.bin"
        data = bytearray(path.read_bytes()); data[112] ^= 1; path.write_bytes(data)
        self.reject()

    def test_image_corruption(self):
        path = self.build / "basalt_cardputer_adv.bin"
        data = bytearray(path.read_bytes()); data[-1] ^= 1; path.write_bytes(data)
        self.reject()

    def test_duplicate_json(self):
        path = self.build / "flasher_args.json"
        path.write_text('{"flash_files":{},' + path.read_text(encoding="utf-8")[1:], encoding="utf-8")
        self.reject()

    def test_existing_output_rejected(self):
        (self.out / "application.bin").write_bytes(b"keep")
        self.reject()
        self.assertEqual((self.out / "application.bin").read_bytes(), b"keep")

    def test_workflow_uses_exact_checkout_provenance(self):
        workflow = (ROOT / ".github/workflows/cardputer-adv.yml").read_text(encoding="utf-8")
        condition = ("github.event_name == 'pull_request' && "
                     "github.event.pull_request.head.repo.full_name == github.repository && "
                     "github.head_ref == 'feature/adv-board-readiness'")
        expression = '${{ ' + condition + ' && github.event.pull_request.head.sha || github.sha }}'
        export = "${{ github.event_name != 'pull_request' || (" + condition + ") }}"
        self.assertIn('EXPORT_CANDIDATE: ' + export, workflow)
        self.assertIn('if: ' + export, workflow)
        self.assertIn('ref: ' + expression, workflow)
        self.assertIn('EXPECTED_COMMIT: ' + expression, workflow)
        self.assertIn('test "$commit" = "$EXPECTED_COMMIT"', workflow)
        self.assertIn('name: basalt-adv-candidate-${{ matrix.variant }}-' + expression, workflow)
        self.assertIn('--candidate "$commit"', workflow)
        self.assertIn('--pull=never --network none', workflow)
        self.assertIn('retention-days: 7', workflow)

    def test_bad_provenance(self):
        for variant, commit in (("../x", COMMIT), ("interactive", "a"*39)):
            with self.assertRaises(ValueError):
                self.package(variant, commit)


if __name__ == "__main__":
    unittest.main()
