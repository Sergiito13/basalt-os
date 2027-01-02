"""Export only a verified factory-layout ADV build set after CI build gates.

This describes a candidate, not an authorized/signed or merged flash image.
"""
import hashlib
import json
from pathlib import Path
import re
import runpy
import stat
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
FLASH_BYTES = 8 * 1024 * 1024
FACTORY_CAPACITY = 0x280000
LAYOUT = (
    ("bootloader.bin", "bootloader/bootloader.bin", 0, 0x8000),
    ("partition-table.bin", "partition_table/partition-table.bin", 0x8000, 0x1000),
    ("application.bin", "basalt_cardputer_adv.bin", 0x10000, FACTORY_CAPACITY - 32768),
)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def read_fixed(root, name, maximum):
    path = root / name
    require(path.resolve(strict=True) == path and stat.S_ISREG(path.lstat().st_mode),
            "Expected regular, unlinked generated file")
    with path.open("rb") as source:
        data = source.read(maximum + 1)
    require(0 < len(data) <= maximum, "Generated file size outside bounds")
    return data


def unique_pairs(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, "Duplicate JSON key")
        result[key] = value
    return result


def decode_json(data):
    return json.loads(data.decode("utf-8"), object_pairs_hook=unique_pairs)


def flash_settings(metadata):
    require(isinstance(metadata, dict), "Invalid build flash map")
    files = metadata.get("flash_files")
    settings = metadata.get("flash_settings")
    extra = metadata.get("extra_esptool_args")
    require(isinstance(files, dict) and len(files) == len(LAYOUT), "Unexpected flash file count")
    normalized = {}
    for offset, name in files.items():
        require(re.fullmatch(r"0x[0-9a-fA-F]{1,6}", offset), "Invalid flash offset")
        address = int(offset, 16)
        require(address not in normalized, "Duplicate flash offset")
        normalized[address] = name
    require(normalized == {address: source for _, source, address, _ in LAYOUT},
            "Unexpected flash layout or path")
    require(isinstance(extra, dict) and extra.get("chip") == "esp32s3", "Unexpected chip")
    require(isinstance(settings, dict) and settings.get("flash_size") == "8MB", "Unexpected flash size")
    mode, freq = settings.get("flash_mode"), settings.get("flash_freq")
    require(mode in ("dio", "dout", "qio", "qout") and freq in ("20m", "26m", "40m", "80m"),
            "Unsupported flash settings")
    for role in ("bootloader", "partition-table", "app"):
        if role in metadata:
            record = metadata[role]
            require(isinstance(record, dict), "Invalid image role")
            encrypted = record.get("encrypted", False)
            require(encrypted is False or encrypted == "false", "Encrypted role is unsupported")
    return mode, freq


def partition_valid(data):
    rows = ((1, 2, 0x9000, 0x6000, "nvs"), (1, 1, 0xf000, 0x1000, "phy_init"),
            (0, 0, 0x10000, FACTORY_CAPACITY, "factory"))
    table = b"".join(struct.pack("<HBBII16sI", 0x50aa, kind, subtype, offset, size, label.encode(), 0)
                     for kind, subtype, offset, size, label in rows)
    table += b"\xeb\xeb" + b"\xff"*14 + hashlib.md5(table, usedforsecurity=False).digest()
    return len(data) == 0xc00 and data == table + b"\xff" * (0xc00 - len(table))


def esp_image_valid(data):
    if (len(data) < 24 or data[0] != 0xe9 or not 1 <= data[1] <= 16
            or data[12:14] != b"\x09\x00" or data[23] not in (0, 1)):
        return False
    offset, checksum = 24, 0xef
    for _ in range(data[1]):
        if offset + 8 > len(data):
            return False
        size = struct.unpack_from("<I", data, offset + 4)[0]
        offset += 8
        if offset + size > len(data):
            return False
        for byte in data[offset:offset + size]:
            checksum ^= byte
        offset += size
    end = ((offset + 16) // 16) * 16
    if end > len(data) or data[end - 1] != checksum:
        return False
    return (len(data) == end if data[23] == 0 else
            len(data) == end + 32 and hashlib.sha256(data[:end]).digest() == data[end:])


def export_candidate(build, output, variant, commit):
    require(variant in ("interactive", "smoke", "diagnostics"), "Unexpected profile")
    require(re.fullmatch(r"[a-f0-9]{40}", commit), "Invalid checkout commit")
    build, output = Path(build).absolute(), Path(output).absolute()
    require(build.resolve(strict=True) == build and build.is_dir(), "Unlinked build directory required")
    require(output.resolve(strict=True) == output and output.is_dir() and not any(output.iterdir()),
            "Empty, unlinked candidate directory required")
    mode, freq = flash_settings(decode_json(read_fixed(build, "flasher_args.json", 16384)))
    parts, rows = {}, []
    for name, source, address, limit in LAYOUT:
        data = read_fixed(build, source, limit)
        require(partition_valid(data) if name == "partition-table.bin" else esp_image_valid(data),
                f"Invalid generated {name}")
        parts[name] = data
        rows.append({"name": name, "address": address, "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()})
    pin_bytes = read_fixed(ROOT, "firmware/cardputer-adv/sdk-pin.json", 4096)
    runpy.run_path(str(ROOT / "tools/read-sdk-pin.py"))["parse"](pin_bytes)
    pin = decode_json(pin_bytes)
    notice = read_fixed(ROOT, "docs/licenses/BMI270-config.txt", 16384)
    manifest = {
        "schemaVersion": 1, "commit": commit, "variant": variant,
        "sdkVersion": pin["version"], "sdkIndexDigest": pin["indexDigest"],
        "sdkLinuxAmd64Digest": pin["linuxAmd64Digest"], "chip": "esp32s3",
        "flashBytes": FLASH_BYTES, "flashMode": mode, "flashFreq": freq,
        "factoryCapacity": FACTORY_CAPACITY, "files": rows,
    }
    # Manifest last; failure cannot leave a valid-looking complete package.
    for name, data in (*parts.items(), ("BMI270-config-LICENSE.txt", notice),
                       ("manifest.json", (json.dumps(manifest, indent=2) + "\n").encode("utf-8"))):
        with (output / name).open("xb") as target:
            target.write(data)
    print(f"Candidate {variant} checkout {commit}: verified three segments")
    for row in rows:
        print(f'{row["name"]}: {row["bytes"]} B SHA-256 {row["sha256"]}')


def main():
    if len(sys.argv) != 5:
        print("Usage: export-adv-candidate.py BUILD OUTPUT PROFILE CHECKOUT_COMMIT", file=sys.stderr)
        return 2
    try:
        export_candidate(*sys.argv[1:])
    except (ValueError, OSError, UnicodeError, RecursionError) as error:
        print(f"Candidate export rejected: {type(error).__name__}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
