"""Read the declarative SDK pin. Emit only a validated immutable Docker reference."""
import json
import re
import sys
from pathlib import Path

PIN = Path(__file__).resolve().parents[1] / "firmware/cardputer-adv/sdk-pin.json"
KEYS = {"schemaVersion", "version", "repository", "indexDigest", "linuxAmd64Digest"}
MAX_BYTES = 4096


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("Duplicate SDK pin key")
        result[key] = value
    return result


def parse(raw: bytes) -> str:
    if len(raw) > MAX_BYTES:
        raise ValueError("SDK pin exceeds size limit")
    pin = json.loads(raw.decode("utf-8"), object_pairs_hook=unique_object)
    if not isinstance(pin, dict) or set(pin) != KEYS:
        raise ValueError("Unexpected SDK pin schema")
    if type(pin["schemaVersion"]) is not int or pin["schemaVersion"] != 1:
        raise ValueError("Unsupported SDK pin schema version")
    if not isinstance(pin["version"], str) or not re.fullmatch(r"5\.5\.(?:0|[1-9][0-9]{0,2})", pin["version"]):
        raise ValueError("Expected stable ESP-IDF 5.5 patch version")
    if pin["repository"] != "espressif/idf":
        raise ValueError("SDK image repository is not allowed")
    for key in ("indexDigest", "linuxAmd64Digest"):
        if not isinstance(pin[key], str) or not re.fullmatch(r"sha256:[0-9a-f]{64}", pin[key]):
            raise ValueError("Invalid SDK digest")
    if pin["indexDigest"] == pin["linuxAmd64Digest"]:
        raise ValueError("Image index and platform manifest must differ")
    return f'espressif/idf@{pin["indexDigest"]}'


def main() -> int:
    try:
        with PIN.open("rb") as source:
            print(parse(source.read(MAX_BYTES + 1)))
    except (OSError, UnicodeError, ValueError, RecursionError):
        print("Invalid or unreadable SDK pin", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
