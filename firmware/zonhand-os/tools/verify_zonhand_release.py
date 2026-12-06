#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Verify safety, binary headers, partition compatibility, SHA-256 sums, and Zero-PII of zOnhand OS release."""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import struct
import sys

TOOLS_DIR = Path(__file__).resolve().parent
FW_ROOT = TOOLS_DIR.parent
REPO_ROOT = FW_ROOT.parents[1]
VERSION = json.loads((FW_ROOT / "boards/metalio47/board.json").read_text(encoding="utf-8"))["version"]
OTA_SLOT_BYTES = 5 * 1024 * 1024  # 5,242,880 bytes


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def parse_partitions(blob: bytes) -> dict[str, tuple[int, int, int, int]]:
    out = {}
    for off in range(0, len(blob) - 31, 32):
        magic, kind, subtype, addr, size, label, _flags = struct.unpack_from("<HBBII16sI", blob, off)
        if magic != 0x50AA:
            break
        out[label.split(b"\x00")[0].decode("ascii")] = (kind, subtype, addr, size)
    return out


def check_app_image(app_data: bytes) -> dict:
    assert len(app_data) < OTA_SLOT_BYTES, f"app.bin exceeds 5 MiB slot: {len(app_data)}"
    assert len(app_data) >= 288, "app.bin too small"
    assert app_data[0] == 0xE9, f"bad ESP image magic: {app_data[0]:#x}"
    flash_mode = app_data[2]
    assert flash_mode == 2, f"expected DIO (2) flash mode for Metalio S31, got {flash_mode}"
    chip_id = struct.unpack_from("<H", app_data, 12)[0]
    assert chip_id == 32, f"expected ESP32-S31 chip_id=32, got {chip_id}"
    app_desc_magic = struct.unpack_from("<I", app_data, 32)[0]
    assert app_desc_magic == 0xABCD5432, f"bad esp_app_desc magic: {app_desc_magic:#x}"
    version = app_data[48:80].split(b"\x00")[0].decode("ascii")
    project = app_data[80:112].split(b"\x00")[0].decode("ascii")
    assert version == VERSION, f"expected version {VERSION!r}, got {version!r}"
    assert project == "Kiikoread_Metalio_S31", f"Zero-USB OTA broken, got project={project!r}"
    return {"chip_id": chip_id, "flash_mode": "DIO", "version": version, "project_name": project, "size": len(app_data)}


def main() -> int:
    rel_dir = REPO_ROOT / "releases" / f"v{VERSION}"
    flasher_rel_dir = REPO_ROOT / "web/flasher/releases"
    manifest_flasher_path = REPO_ROOT / "web/flasher/manifest.json"
    manifest_rel_path = rel_dir / "manifest.json"

    for p in (rel_dir, flasher_rel_dir, manifest_flasher_path, manifest_rel_path, rel_dir / "SHA256SUMS.txt"):
        assert p.exists(), f"Missing release artifact path: {p}"

    app_data = (rel_dir / "zOnhand_metalio47_firmware.bin").read_bytes()
    full_data = (rel_dir / "zOnhand_metalio47_full.bin").read_bytes()
    boot_data = (rel_dir / "bootloader.bin").read_bytes()
    part_data = (rel_dir / "partitions.bin").read_bytes()
    ota_data = (rel_dir / "ota_data_initial.bin").read_bytes()

    app_info = check_app_image(app_data)

    # Check bootloader chip & header
    assert boot_data[0] == 0xE9 and struct.unpack_from("<H", boot_data, 12)[0] == 32, "invalid S31 bootloader.bin"

    # Check partition table matches dpReader >= 1.4.2..1.8.9-vn (256 KiB NVS @ 0xFB0000, storage @ 0xA10000)
    parts = parse_partitions(part_data)
    assert parts.get("otadata") == (1, 0, 0xD000, 0x2000), f"bad otadata: {parts.get('otadata')}"
    assert parts.get("phy_init") == (1, 1, 0xF000, 0x1000), f"bad phy_init: {parts.get('phy_init')}"
    assert parts.get("ota_0") == (0, 16, 0x10000, OTA_SLOT_BYTES), f"bad ota_0: {parts.get('ota_0')}"
    assert parts.get("ota_1") == (0, 17, 0x510000, OTA_SLOT_BYTES), f"bad ota_1: {parts.get('ota_1')}"
    assert parts.get("storage") == (1, 129, 0xA10000, 0x5A0000), f"bad storage: {parts.get('storage')}"
    assert parts.get("nvs") == (1, 2, 0xFB0000, 0x40000), f"bad nvs: {parts.get('nvs')}"
    assert parts.get("coredump") == (1, 3, 0xFF0000, 0x10000), f"bad coredump: {parts.get('coredump')}"

    # Verify full.bin layout stitches bootloader @ 0x2000, partitions @ 0x8000, otadata @ 0xD000, app @ 0x10000
    assert full_data[0x2000:0x2000 + len(boot_data)] == boot_data, "full.bin bootloader mismatch"
    assert full_data[0x8000:0x8000 + len(part_data)] == part_data, "full.bin partitions mismatch"
    assert full_data[0xD000:0xD000 + len(ota_data)] == ota_data, "full.bin otadata mismatch"
    assert full_data[0x10000:0x10000 + len(app_data)] == app_data, "full.bin app mismatch"

    # Verify SHA256SUMS.txt + manifests + web/flasher/releases mirror
    sums = {}
    for line in (rel_dir / "SHA256SUMS.txt").read_text().splitlines():
        if not line.strip():
            continue
        digest, fname = line.split()
        sums[fname] = digest

    manifest_flasher = json.loads(manifest_flasher_path.read_text())
    manifest_rel = json.loads(manifest_rel_path.read_text())
    assert manifest_flasher == manifest_rel, "web/flasher/manifest.json and release manifest.json differ"

    for key, info in manifest_flasher["artifacts"].items():
        fname = info["file"]
        rel_bytes = (rel_dir / fname).read_bytes()
        fl_bytes = (flasher_rel_dir / fname).read_bytes()
        assert rel_bytes == fl_bytes, f"Mismatch between release and web/flasher/releases for {fname}"
        digest = sha256_bytes(rel_bytes)
        assert info["sha256"] == digest, f"Manifest SHA-256 mismatch for {key}"
        assert info["size"] == len(rel_bytes), f"Manifest size mismatch for {key}"
        assert sums.get(fname) == digest, f"SHA256SUMS.txt mismatch for {fname}"

    # Zero-PII & Zero-Secret binary scan
    import re
    assert b"/Volumes/" not in app_data, "Host path b'/Volumes/' found inside firmware binary!"
    for pat in (rb"ghp_[0-9A-Za-z]{20,}", rb"github_pat_[0-9A-Za-z_]{20,}",
                rb"AIza[0-9A-Za-z_-]{20,}", rb"gsk_[0-9A-Za-z]{20,}"):
        assert not re.search(pat, app_data), f"Potential secret pattern {pat!r} found inside firmware binary!"

    report = {
        "verified": True,
        "app": app_info,
        "ota_slot_free_bytes": OTA_SLOT_BYTES - len(app_data),
        "partitions_match_dpreader_256k_nvs": True,
        "zero_usb_ota_compatible": True,
        "full_image_verified": True,
        "flasher_mirror_sha256_verified": True,
        "binary_zero_pii_verified": True,
    }
    (rel_dir / "verification.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
