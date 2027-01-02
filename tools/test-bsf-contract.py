"""Verify the shared, values-only BSF fixture against an actual local bridge."""
import json
from pathlib import Path
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
CONTRACT = ROOT / "protocol/bsf-contract.json"


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def verify(bridge, spec, mode):
    version = mode["version"]
    frame_bytes = mode["frameBytes"]
    base = spec["frameHeaderBytes"] + spec["pixelBytes"]
    diagnostic = spec["diagnosticsBytes"] if mode["eventMax"] is not None else 0
    require(frame_bytes == base + diagnostic + mode["extensionBytes"], "invalid fixture length")
    allowed = {n for a, b in spec["baseRequestRanges"] for n in range(a, b + 1)}
    if mode["requestRange"] is not None:
        a, b = mode["requestRange"]
        allowed.update(range(a, b + 1))
    # Exercise every valid request byte during boot (except advancing ticks).
    # Verify a boot-complete frame and the first/last reserved boundaries.
    requests = bytes(sorted(allowed - {1})) + bytes([1]) * spec["bootTicks"]
    reserved = sorted(set(range(256)) - allowed)
    for invalid in (reserved[0], reserved[-1]):
        result = subprocess.run([str(bridge), *mode["args"]], input=requests + bytes([invalid]),
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30, check=False)
        require(result.returncode == 2, f"BSF{version}: reserved byte {invalid} not rejected")
        require(len(result.stdout) == (len(requests) + 1) * frame_bytes, f"BSF{version}: reply length mismatch")
        expected = b"BSF" + str(version).encode("ascii") + struct.pack("<HH", spec["width"], spec["height"])
        for start in range(0, len(result.stdout), frame_bytes):
            frame = result.stdout[start:start + frame_bytes]
            require(frame[:spec["frameHeaderBytes"]] == expected, f"BSF{version}: header mismatch")
            if diagnostic:
                count = frame[base + 3]
                require(count <= spec["eventCapacity"], f"BSF{version}: event count")
                for i in range(count):
                    event = frame[base + 8 + i * spec["eventRecordBytes"]]
                    require(event <= mode["eventMax"], f"BSF{version}: event exceeds vocabulary")
        if diagnostic:
            require(result.stdout[-frame_bytes + base] == 0, f"BSF{version}: boot tick count")
        else:
            require(result.stdout[-frame_bytes:] != result.stdout[:frame_bytes], "BSF1: boot frame did not change")
    print(f"BSF{version}: {frame_bytes} bytes, all {len(allowed)} legal bytes, reserved boundaries and boot verified")


def main():
    if len(sys.argv) != 2:
        print("Usage: test-bsf-contract.py PATH_TO_BASALT_STUDIO_BRIDGE", file=sys.stderr)
        return 2
    bridge = Path(sys.argv[1]).resolve(strict=True)
    spec = json.loads(CONTRACT.read_text(encoding="utf-8"))
    require(spec["schemaVersion"] == 1, "fixture schema")
    require(spec["pixelBytes"] == spec["width"] * spec["height"] * 2, "pixel bytes")
    require([m["version"] for m in spec["modes"]] == list(range(1, 8)), "mode coverage")
    for mode in spec["modes"]:
        verify(bridge, spec, mode)
    return 0


if __name__ == "__main__":
    sys.exit(main())
