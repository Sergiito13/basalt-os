"""Regression tests for the pinned ADV SDK and security settings."""
import unittest
import runpy
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DIGEST = "sha256:aa17bee083eb2dddc80b9e42303da1b37c2339cec539fcb38ebf32c5c3e5cafe"

validate = runpy.run_path(str(ROOT / "tools/check-sdk-security.py"))["validate"]
VALID = "CONFIG_COMPILER_STACK_CHECK_MODE_STRONG=y\nCONFIG_LWIP_DNS_MAX_HOST_IP=1\n"

class SdkBaselineTests(unittest.TestCase):
    def test_exact_sdk_version(self):
        main = (ROOT / "firmware/cardputer-adv/main/main.cpp").read_text(encoding="utf-8")
        self.assertIn('ESP_IDF_VERSION_VAL(5, 5, 7)', main)
        self.assertIn('"Use ESP-IDF 5.5.7"', main)

    def test_offline_digest(self):
        workflow = (ROOT / ".github/workflows/cardputer-adv.yml").read_text(encoding="utf-8")
        self.assertIn('image="$(python3 tools/read-sdk-pin.py)"', workflow)
        self.assertIn('docker pull "$image"', workflow)
        self.assertIn('--pull=never --network none', workflow)
        self.assertIn(':/src:ro', workflow)
        self.assertIn('contents: read', workflow)
        self.assertIn('persist-credentials: false', workflow)

    def test_manifest_and_documentation(self):
        parse = runpy.run_path(str(ROOT / "tools/read-sdk-pin.py"))["parse"]
        manifest = ROOT / "firmware/cardputer-adv/sdk-pin.json"
        raw = manifest.read_bytes()
        self.assertEqual(parse(raw), f"espressif/idf@{DIGEST}")
        pin = json.loads(raw)
        self.assertEqual(pin["version"], "5.5.7")
        self.assertEqual(pin["indexDigest"], DIGEST)
        self.assertEqual(pin["linuxAmd64Digest"], "sha256:0c586ef0d297a8f38ff30a7e43916173599c185733d1300c32fe4ed3d2078e6b")
        docs = (ROOT / "docs/sdk-security-baseline.md").read_text(encoding="utf-8")
        for value in (pin["version"], pin["indexDigest"], pin["linuxAmd64Digest"]):
            self.assertIn(value, docs)
        guide = (ROOT / "docs/cardputer-adv.md").read_text(encoding="utf-8")
        self.assertIn('image="$(python3 tools/read-sdk-pin.py)" || exit 1', guide)

    def test_rejects_malformed_or_ambiguous_manifest(self):
        parse = runpy.run_path(str(ROOT / "tools/read-sdk-pin.py"))["parse"]
        raw = (ROOT / "firmware/cardputer-adv/sdk-pin.json").read_bytes()
        valid = json.loads(raw)
        def changed(**kw):
            return json.dumps(dict(valid, **kw)).encode()
        for invalid in (b"{}", b"[]", b"not JSON", b" " * 4097,
                        raw.replace(b'"schemaVersion": 1', b'"schemaVersion": 1, "schemaVersion": 1'),
                        changed(schemaVersion=True), changed(version="5.5.7-rc1"),
                        changed(repository="evil/idf"), changed(indexDigest="sha256:123"),
                        changed(indexDigest="sha256:" + "a" * 64 + "\n--privileged"),
                        changed(linuxAmd64Digest=valid["indexDigest"]),
                        changed(args=["--privileged"])):
            with self.subTest(invalid=invalid[:96]), self.assertRaises((ValueError, UnicodeError)):
                parse(invalid)

    def test_required_defaults(self):
        config = (ROOT / "firmware/cardputer-adv/sdkconfig.defaults").read_text(encoding="utf-8").splitlines()
        self.assertIn('CONFIG_COMPILER_STACK_CHECK_MODE_STRONG=y', config)
        self.assertIn('CONFIG_LWIP_DNS_MAX_HOST_IP=1', config)

    def test_generated_config_guard_called(self):
        script = (ROOT / "tools/check-cardputer.sh").read_text(encoding="utf-8")
        self.assertIn('python ../../tools/check-sdk-security.py "$out/sdkconfig"', script)

    def test_accepts_generated_config(self):
        validate(VALID + "# CONFIG_COMPILER_STACK_CHECK_MODE_NONE is not set\n"
                 "CONFIG_BASALT_SD_SMOKE=y\n")
        validate(VALID.replace("\n", "\r\n"))

    def test_rejects_missing_or_disabled_stack_guard(self):
        for config in (VALID.splitlines()[1], VALID.replace("STRONG=y", "STRONG=n")):
            with self.subTest(config=config), self.assertRaises(ValueError):
                validate(config)

    def test_rejects_missing_or_multiple_dns_addresses(self):
        for config in (VALID.splitlines()[0], VALID.replace("IP=1", "IP=2"),
                       VALID.replace("IP=1", "IP=8"), VALID.replace("IP=1", "IP=0")):
            with self.subTest(config=config), self.assertRaises(ValueError):
                validate(config)

    def test_rejects_duplicate_or_conflicting_options(self):
        for config in (VALID + "CONFIG_LWIP_DNS_MAX_HOST_IP=1\n",
                       VALID + "# CONFIG_COMPILER_STACK_CHECK_MODE_STRONG is not set\n",
                       VALID + "CONFIG_COMPILER_STACK_CHECK_MODE_NONE=y\n",
                       VALID + "CONFIG_COMPILER_STACK_CHECK_MODE_NORM=y\n",
                       VALID + "CONFIG_COMPILER_STACK_CHECK_MODE_ALL=y\n"):
            with self.subTest(config=config), self.assertRaises(ValueError):
                validate(config)

if __name__ == "__main__":
    unittest.main()
