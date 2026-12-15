"""Verify and package the 1.85B application and artwork filesystem.

Run after `pio run -e board_1_85B` and `pio run -e board_1_85B -t buildfs`,
using PlatformIO's Python (includes littlefs-python). Does not flash a device.
"""
import hashlib
import json
from collections import defaultdict
from pathlib import Path
import re
import shutil
import struct
import zipfile
from littlefs import LittleFS, UserContext

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / ".pio/build/board_1_85B"
RELEASE = ROOT / ".pio/fab-release-185b"


def verify_filesystem(image):
    fs = LittleFS(context=UserContext(buffer=bytearray(image)), mount=False,
                  block_size=4096, block_count=len(image)//4096, read_size=1,
                  prog_size=1, cache_size=4096, lookahead_size=32, name_max=64)
    fs.mount()
    records = json.loads((ROOT / "data/token-art-manifest.json").read_text(encoding="utf-8"))
    asset_ids = set(re.findall(r"\{0x([A-F0-9]{8})u,", (ROOT / "src/fab/fab_catalog.cpp").read_text(encoding="utf-8")))
    assert {record["id"] for record in records if not record.get("variant")} == asset_ids
    paths = set()
    variants_by_card = defaultdict(set)
    for record in records:
        assert record["id"] in asset_ids
        variant = record.get("variant", 0)
        assert isinstance(variant, int) and 0 <= variant < 100
        suffix = f"-{variant:02d}" if variant else ""
        path = "tokens/" + record["id"] + suffix + ".jpg"
        assert path not in paths, path
        paths.add(path)
        variants_by_card[record["id"]].add(variant)
        if record.get("origin") != "attachment":
            assert record["image"].startswith(("https://legendstory-production-s3-public.s3.amazonaws.com/media/cards/",
                                               "https://content.fabrary.net/cards/",
                                               "https://blog.judge.fabtcg.com/wp-content/uploads/")), path
        assert record.get("artists"), record["name"]
        with fs.open(path, "rb") as file:
            pixels = file.read()
        assert hashlib.sha256(pixels).hexdigest() == record["artwork_sha256"], path
        assert pixels == (ROOT / "data" / path).read_bytes(), path
    for id_, variants in variants_by_card.items():
        assert variants == set(range(len(variants))), id_
    with fs.open("token-art-manifest.json", "rb") as file:
        assert file.read() == (ROOT / "data/token-art-manifest.json").read_bytes(), "Stale filesystem manifest; rebuild buildfs"
    used_blocks = fs.used_block_count
    # Exercise journal-directory creation and append on an in-memory copy.
    fs.makedirs("records", exist_ok=True)
    with fs.open("records/match-00000001.csv", "wb") as file:
        file.write(b"header\r\n")
    with fs.open("records/match-00000001.csv", "ab") as file:
        file.write(b"event\r\n")
    with fs.open("records/match-00000001.csv", "rb") as file:
        assert file.read() == b"header\r\nevent\r\n"
    fs.unmount()
    return dict(images=len(records), artwork_bytes=sum(r["size"] for r in records), filesystem_used_bytes=used_blocks*4096)


def main():
    app = (BUILD / "firmware.bin").read_bytes()
    assert len(app) <= 0x500000 and app[0] == 0xE9 and app[12:14] == b"\x09\x00"
    assert app[32:36] == bytes.fromhex("3254cdab") and b"FAB-PUCK-185B-v2" in app
    partitions = (BUILD / "partitions.bin").read_bytes()
    parsed = {}
    for offset in range(0, len(partitions), 32):
        magic, kind, subtype, address, size, name, flags = struct.unpack_from("<HBBII16sI", partitions, offset)
        if magic != 0x50AA:
            break
        parsed[name.split(b"\0")[0].decode()] = (address, size)
    assert parsed["nvs"] == (0x9000, 0x5000)
    assert parsed["app0"] == (0x10000, 0x500000) and parsed["app1"] == (0x510000, 0x500000)
    assert parsed["spiffs"] == (0xA10000, 0x5F0000)
    image = (BUILD / "littlefs.bin").read_bytes()
    assert len(image) == 0x5F0000
    stats = verify_filesystem(image)
    factory = (BUILD / "firmware.factory.bin").read_bytes()
    assert factory[0x10000:0x10000+len(app)] == app
    assert factory[0x8000:0x8000+len(partitions)] == partitions
    bootloader = (BUILD / "bootloader.bin").read_bytes()
    assert factory[:len(bootloader)] == bootloader
    RELEASE.mkdir(parents=True, exist_ok=True)
    for filename in ("firmware.bin", "bootloader.bin", "partitions.bin", "littlefs.bin"):
        shutil.copyfile(BUILD / filename, RELEASE / filename)
    (RELEASE / "boot_app0.bin").write_bytes(factory[0xE000:0x10000])
    complete = bytearray(b"\xff" * 0x1000000)
    complete[:len(factory)] = factory
    complete[0xA10000:] = image
    (RELEASE / "factory-complete.bin").write_bytes(complete)
    shutil.copyfile(ROOT / "tools/flash_fab_usb.ps1", RELEASE / "flash-usb.ps1")
    shutil.copyfile(ROOT / "docs/FAB-1.85B-INSTALL.md", RELEASE / "INSTALL.zh-CN.md")
    files = ["firmware.bin", "bootloader.bin", "partitions.bin", "boot_app0.bin", "littlefs.bin", "factory-complete.bin"]
    manifest = dict(board="ESP32-S3-Touch-LCD-1.85B", version="2.1.0", **stats,
                    offsets=dict(bootloader="0x0", partitions="0x8000", boot_app0="0xe000", application="0x10000", filesystem="0xa10000"),
                    files={name: dict(bytes=(RELEASE/name).stat().st_size, sha256=hashlib.sha256((RELEASE/name).read_bytes()).hexdigest()) for name in files})
    (RELEASE / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    archive = RELEASE / "FAB-PUCK-1.85B-v2.1.0.zip"
    with zipfile.ZipFile(archive, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as bundle:
        for name in files + ["flash-usb.ps1", "INSTALL.zh-CN.md", "manifest.json"]:
            bundle.write(RELEASE / name, name)
    print(json.dumps(stats))
    print(f"Verified OTA header, board marker, partition offsets, {stats['images']} JPEG hashes and LittleFS record append.")
    print("Release:", RELEASE)
    print("ZIP:", archive.stat().st_size, "bytes")


if __name__ == "__main__":
    main()
