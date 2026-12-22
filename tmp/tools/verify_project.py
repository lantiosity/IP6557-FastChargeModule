"""Verify the project and built LLVM images. No device access."""
from hashlib import sha256
from pathlib import Path
import re
import struct
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
PROJECT = "01_IP6557-FastChargeModule_261222"


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def check_sources():
    project = ROOT / "MDK-ARM" / (PROJECT + ".uvprojx")
    tree = ET.parse(project)
    for key in ("TargetName", "OutputName"):
        require(tree.findtext(".//" + key) == PROJECT, f"Unexpected Keil {key}")
    files = [(project.parent / node.text.replace("\\", "/")).resolve()
             for node in tree.findall(".//FilePath")]
    expected = set((ROOT / "Core/Src").glob("*.c")) | set((ROOT / "Core/Inc").glob("*.h"))
    require(set(files) == expected and len(files) == len(expected),
            f"Keil/Core mismatch or duplicate file: {set(files) ^ expected}")
    for doc in [ROOT / "README.md", *(ROOT / "docs").rglob("*.md")]:
        for link in re.findall(r"\]\(([^)]+)\)", doc.read_text(encoding="utf-8")):
            if not link.startswith(("https://", "http://", "#")):
                require((doc.parent / link.split("#")[0]).exists(), f"{doc}: {link}")
    print("PASS: Keil file list and local documentation links")


def check_image(suffix):
    base = ROOT / "tmp/firmware" / (PROJECT + suffix)
    data = base.with_suffix(".bin").read_bytes()
    require(8 <= len(data) <= 32768, f"Invalid Flash size: {base}")
    sp, pc = struct.unpack_from("<II", data)
    start = 0x08000000
    require(sp == 0x20002800 and pc & 1 and start <= pc - 1 < start + len(data),
            f"Invalid vector table: {base}")
    # Account for extended linear/segment addresses in Intel HEX.
    upper, ended = 0, False
    payload = {}
    for line in base.with_suffix(".hex").read_text(encoding="ascii").splitlines():
        record = bytes.fromhex(line[1:])
        require(not ended and line.startswith(":") and len(record) >= 5
                and len(record) == record[0] + 5 and sum(record) % 256 == 0,
                f"Invalid record: {line}")
        addr, kind = struct.unpack_from(">HB", record, 1)
        block = record[4:-1]
        if kind == 0:
            for i, value in enumerate(block, upper + addr - start):
                require(0 <= i < len(data) and i not in payload, f"Invalid offset {i}")
                payload[i] = value
        elif kind in (2, 4):
            require(len(block) == 2, line)
            upper = int.from_bytes(block, "big") << (4 if kind == 2 else 16)
        elif kind == 1:
            require(not block, line)
            ended = True
        else:
            require(kind in (3, 5) and len(block) == 4, line)
    require(ended and len(payload) == len(data)
            and all(data[i] == v for i, v in payload.items()), f"HEX/BIN mismatch: {base}")
    print(f"PASS: {base.name} {len(data)} bytes SHA-256 {sha256(data).hexdigest()}")


if __name__ == "__main__":
    check_sources()
    for variant in ("", "_18mhz", "_swap"):
        check_image(variant)
