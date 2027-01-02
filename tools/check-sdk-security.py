"""Fail closed unless the generated ADV Kconfig satisfies its security baseline."""
import sys
from pathlib import Path

REQUIRED = {
    "CONFIG_COMPILER_STACK_CHECK_MODE_STRONG": "y",
    "CONFIG_LWIP_DNS_MAX_HOST_IP": "1",
}
OTHER_STACK_MODES = (
    "CONFIG_COMPILER_STACK_CHECK_MODE_NONE",
    "CONFIG_COMPILER_STACK_CHECK_MODE_NORM",
    "CONFIG_COMPILER_STACK_CHECK_MODE_ALL",
)

def validate(text: str) -> None:
    lines = text.splitlines()
    for key, value in REQUIRED.items():
        matches = [line for line in lines
                   if line.startswith(key + "=") or line == f"# {key} is not set"]
        if matches != [f"{key}={value}"]:
            raise ValueError(f"Expected exactly one {key}={value}")
    for key in OTHER_STACK_MODES:
        if f"{key}=y" in lines:
            raise ValueError(f"Conflicting compiler stack mode: {key}")

def main() -> int:
    if len(sys.argv) != 2:
        print("Usage: check-sdk-security.py SDKCONFIG", file=sys.stderr)
        return 2
    try:
        validate(Path(sys.argv[1]).read_text(encoding="utf-8"))
    except (OSError, UnicodeError, ValueError) as error:
        print(f"SDK security baseline failed: {error}", file=sys.stderr)
        return 1
    print("ADV security: strong compiler stack protection; single DNS address per host")
    return 0

if __name__ == "__main__":
    sys.exit(main())
