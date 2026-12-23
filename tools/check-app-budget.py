"""Validate the configured flash layout and enforce the real factory image reserve."""
import csv
import re
import sys
from pathlib import Path
from typing import NamedTuple

ROOT = Path(__file__).resolve().parents[1]
FIRMWARE = ROOT / "firmware" / "cardputer-adv"
SECTOR = 0x1000
APP_ALIGNMENT = 0x10000


def read_reserve():
    # The boot diagnostic and build gate use the same policy literal.
    header = (ROOT / "core/include/basalt/boot_diagnostics.hpp").read_text(encoding="utf-8")
    values = re.findall(r"^inline constexpr std::uint64_t diagnostic_flash_reserve = ([1-9][0-9]*);$",
                        header, re.MULTILINE)
    if len(values) != 1:
        raise ValueError("Expected one literal diagnostic_flash_reserve in core")
    return int(values[0])


MIN_HEADROOM = read_reserve()


class Partition(NamedTuple):
    name: str
    kind: str
    subtype: str
    offset: int
    size: int
    flags: str

    @property
    def end(self):
        return self.offset + self.size


def partition_size(text):
    text = text.strip().lower()
    if text.endswith(("k", "m")):
        return int(text[:-1], 0) * (1024 if text.endswith("k") else 1024 * 1024)
    return int(text, 0)


def table_entries(lines, flash_size, table_offset):
    if (flash_size <= 0 or table_offset < SECTOR or table_offset % SECTOR or
            table_offset + SECTOR > flash_size):
        raise ValueError("Invalid flash capacity or partition-table offset")
    entries = []
    names = set()
    for row in csv.reader(lines):
        if not row or not row[0].strip() or row[0].lstrip().startswith("#"):
            continue
        if not 5 <= len(row) <= 6:
            raise ValueError("Malformed partition row")
        name, kind, subtype, offset, size = (field.strip() for field in row[:5])
        kind, subtype = kind.lower(), subtype.lower()
        # The IDF CSV normally emits symbolic types; accept their numeric equivalents.
        kind = {"0": "app", "0x0": "app", "0x00": "app",
                "1": "data", "0x1": "data", "0x01": "data"}.get(kind, kind)
        if kind == "app" and subtype in ("0", "0x0", "0x00"):
            subtype = "factory"
        if kind == "data":
            subtype = {"1": "phy", "0x1": "phy", "0x01": "phy",
                       "2": "nvs", "0x2": "nvs", "0x02": "nvs"}.get(subtype, subtype)
        if not name or len(name.encode("utf-8")) > 15 or name in names:
            raise ValueError(f"Invalid or duplicate partition name: {name}")
        if kind not in ("app", "data") or not subtype:
            raise ValueError(f"Invalid type/subtype: {name}")
        part = Partition(name, kind, subtype, partition_size(offset), partition_size(size),
                         row[5].strip() if len(row) == 6 else "")
        alignment = APP_ALIGNMENT if kind == "app" else SECTOR
        if (part.offset < table_offset + SECTOR or part.offset % alignment or
                part.size <= 0 or part.size % SECTOR or part.end > flash_size):
            raise ValueError(f"Partition outside configured flash or misaligned: {name}")
        entries.append(part)
        names.add(name)
    entries.sort(key=lambda part: part.offset)
    if any(left.end > right.offset for left, right in zip(entries, entries[1:])):
        raise ValueError("Overlapping partitions")
    factory = [p for p in entries if p.kind == "app" and p.subtype == "factory"]
    if len(factory) != 1 or factory[0].name != "factory":
        raise ValueError("Expected exactly one factory app partition")
    return entries


def config_values(lines):
    result = {}
    for line in lines:
        if not line.startswith("CONFIG_") or "=" not in line:
            continue
        key, value = line.strip().split("=", 1)
        if key in result:
            raise ValueError(f"Repeated sdkconfig key: {key}")
        result[key] = value.strip()
    return result


def build_layout(defaults, generated):
    selectors = [re.fullmatch(r"CONFIG_ESPTOOLPY_FLASHSIZE_([1-9][0-9]*)MB", key)
                 for key, value in defaults.items() if value == "y"]
    sizes = [item.group(1) for item in selectors if item]
    if len(sizes) != 1:
        raise ValueError("Expected one flash size in sdkconfig.defaults")
    size = sizes[0]
    if (generated.get(f"CONFIG_ESPTOOLPY_FLASHSIZE_{size}MB") != "y" or
            generated.get("CONFIG_ESPTOOLPY_FLASHSIZE") != f'"{size}MB"'):
        raise ValueError("Generated flash size differs from target defaults")
    filename = defaults.get("CONFIG_PARTITION_TABLE_CUSTOM_FILENAME", "").strip('"')
    if not filename or Path(filename).name != filename:
        raise ValueError("Invalid custom partition filename")
    if (defaults.get("CONFIG_PARTITION_TABLE_CUSTOM") != "y" or
            generated.get("CONFIG_PARTITION_TABLE_CUSTOM") != "y" or
            generated.get("CONFIG_PARTITION_TABLE_CUSTOM_FILENAME") != f'"{filename}"'):
        raise ValueError("Generated configuration does not select the approved custom table")
    table_offset = partition_size(defaults.get("CONFIG_PARTITION_TABLE_OFFSET", ""))
    if partition_size(generated.get("CONFIG_PARTITION_TABLE_OFFSET", "")) != table_offset:
        raise ValueError("Partition table offset differs from target defaults")
    return int(size) * 1024 * 1024, table_offset, filename


def check_budget(capacity, image):
    if image <= 0 or capacity <= 0:
        raise ValueError("Invalid application image or partition size")
    return capacity - image >= MIN_HEADROOM


def main(args):
    if len(args) != 3:
        print("Usage: check-app-budget.py partition.csv application.bin sdkconfig", file=sys.stderr)
        return 2
    try:
        defaults = config_values((FIRMWARE / "sdkconfig.defaults").read_text(encoding="utf-8").splitlines())
        generated = config_values(Path(args[2]).read_text(encoding="utf-8").splitlines())
        total, table_offset, filename = build_layout(defaults, generated)
        expected = table_entries((FIRMWARE / filename).read_text(encoding="utf-8").splitlines(),
                                 total, table_offset)
        entries = table_entries(Path(args[0]).read_text(encoding="utf-8").splitlines(),
                                total, table_offset)
        if entries != expected:
            raise ValueError("Generated partition table differs from the reviewed CSV")
        print(f"Configured flash: {total} bytes; partition table at 0x{table_offset:x}")
        for part in entries:
            print(f"Partition {part.name}: 0x{part.offset:x}..0x{part.end:x} (exclusive), {part.size} bytes")
        free = total - table_offset - SECTOR - sum(p.size for p in entries)
        print(f"Unallocated flash after bootloader/table: {free} bytes")
        capacity = next(p.size for p in entries if p.kind == "app" and p.subtype == "factory")
        image = Path(args[1]).stat().st_size
        accepted = check_budget(capacity, image)
        remaining = capacity - image
        print(f"Factory app: {image} / {capacity} bytes, free {remaining} bytes "
              f"({remaining / capacity:.2%}); minimum {MIN_HEADROOM} bytes")
        if not accepted:
            print("Application flash reserve below policy; review size before merge.", file=sys.stderr)
        return 0 if accepted else 1
    except (OSError, ValueError, csv.Error) as error:
        print(f"Cannot verify application budget: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
