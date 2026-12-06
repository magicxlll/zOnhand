#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Build zOnhand OS (esp32s31) release package and sync artifacts to web/flasher/releases."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

TOOLS_DIR = Path(__file__).resolve().parent
FW_ROOT = TOOLS_DIR.parent
REPO_ROOT = FW_ROOT.parents[1]
BOARD_JSON = FW_ROOT / "boards/metalio47/board.json"
VERSION = json.loads(BOARD_JSON.read_text(encoding="utf-8"))["version"]

ARTIFACTS = [
    ("app", "zOnhand_metalio47_firmware.bin", "0x10000"),
    ("full", "zOnhand_metalio47_full.bin", "0x0"),
    ("bootloader", "bootloader.bin", "0x2000"),
    ("partitions", "partitions.bin", "0x8000"),
    ("ota_data_initial", "ota_data_initial.bin", "0xD000"),
]


def detect_idf_python(explicit: str | None) -> Path:
    if explicit:
        return Path(explicit)
    home = Path.home()
    for pat in ("idf6.1_py*_env/bin/python", "idf6.*_py*_env/bin/python"):
        matches = sorted((home / ".espressif/python_env").glob(pat))
        if matches:
            return matches[0]
    return Path(sys.executable)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--python", help="ESP-IDF Python interpreter path")
    parser.add_argument("--skip-idf", action="store_true", help="Re-package existing build_out without rebuilding")
    args = parser.parse_args()

    idf_python = detect_idf_python(args.python)
    build_out = FW_ROOT / "build_out"

    if not args.skip_idf:
        cmd = [
            str(idf_python),
            str(TOOLS_DIR / "build_firmware.py"),
            "--board",
            "metalio47",
            "--output",
            str(build_out),
            "--python",
            str(idf_python),
        ]
        print("[build_zonhand] Running:", " ".join(cmd))
        res = subprocess.run(cmd, cwd=REPO_ROOT)
        if res.returncode != 0:
            return res.returncode

    pkg_dir = build_out / "packages/metalio47"
    if not (pkg_dir / "dpReader_metalio47_firmware.bin").is_file():
        raise FileNotFoundError(f"Expected built firmware missing in {pkg_dir}")

    rel_dir = REPO_ROOT / "releases" / f"v{VERSION}"
    rel_dir.mkdir(parents=True, exist_ok=True)

    shutil.copy2(pkg_dir / "dpReader_metalio47_firmware.bin", rel_dir / "zOnhand_metalio47_firmware.bin")
    shutil.copy2(pkg_dir / "dpReader_metalio47_full.bin", rel_dir / "zOnhand_metalio47_full.bin")
    shutil.copy2(pkg_dir / "bootloader.bin", rel_dir / "bootloader.bin")
    shutil.copy2(pkg_dir / "partitions.bin", rel_dir / "partitions.bin")
    shutil.copy2(pkg_dir / "ota_data_initial.bin", rel_dir / "ota_data_initial.bin")

    for helper in ("flash_usb.py", "FLASH_USB.bat", "FLASH_USB.command", "FREETYPE_LICENSE.txt", "FREETYPE_NOTICE.txt"):
        src = pkg_dir / helper
        if src.is_file():
            dst = rel_dir / helper
            shutil.copy2(src, dst)
            if helper.endswith(".command"):
                os.chmod(dst, 0o755)

    # Rewrite flash_args and USB scripts in releases/v2.0.0-zn to reference zOnhand_*.bin
    flash_args_src = pkg_dir / "flash_args"
    if flash_args_src.is_file():
        text = flash_args_src.read_text()
        text = text.replace("firmware.bin", "zOnhand_metalio47_firmware.bin")
        (rel_dir / "flash_args").write_text(text)
    flash_usb_py = rel_dir / "flash_usb.py"
    if flash_usb_py.is_file():
        py_text = flash_usb_py.read_text()
        py_text = py_text.replace("dpReader_metalio47_firmware.bin", "zOnhand_metalio47_firmware.bin")
        py_text = py_text.replace("dpReader_metalio47_full.bin", "zOnhand_metalio47_full.bin")
        flash_usb_py.write_text(py_text)

    # Sync 5 binary artifacts to web/flasher/releases/
    flasher_rel_dir = REPO_ROOT / "web/flasher/releases"
    flasher_rel_dir.mkdir(parents=True, exist_ok=True)
    for _, fname, _ in ARTIFACTS:
        shutil.copy2(rel_dir / fname, flasher_rel_dir / fname)

    # Build manifests + SHA256SUMS.txt
    sha_lines = []
    manifest_artifacts = {}
    for key, fname, offset in ARTIFACTS:
        fpath = rel_dir / fname
        digest = sha256_file(fpath)
        fsize = fpath.stat().st_size
        sha_lines.append(f"{digest}  {fname}\n")
        manifest_artifacts[key] = {
            "file": fname,
            "path": f"./releases/{fname}",
            "offset": offset,
            "size": fsize,
            "sha256": digest,
        }

    (rel_dir / "SHA256SUMS.txt").write_text("".join(sha_lines))

    manifest_path = REPO_ROOT / "web/flasher/manifest.json"
    manifest = json.loads(manifest_path.read_text()) if manifest_path.is_file() else {
        "schema": 1,
        "name": "zOnhand OS",
        "project_name": "Kiikoread_Metalio_S31",
        "board": "Metalio-EINK4-Plus-S31",
        "chip": "ESP32-S31",
        "chip_id": 32,
        "layout": "metalio-s31-dual-5m-v1",
        "minimum_base_version": "1.0.0",
    }
    manifest["version"] = VERSION
    manifest["debug_build"] = f"zOnhand v{VERSION}"
    manifest["minimum_base_version"] = "0.0.1"
    manifest["notes"] = (
        f"zOnhand v{VERSION} — Sửa toàn bộ nút Nghe sách/VOL-/+, tải giọng VieNeu offline ra thẻ SD, "
        "vào Khám phá tức thì không treo, đồng bộ cỡ chữ x1.2 & bìa Làm mới nhanh sắc nét 16 tông xám."
    )
    manifest["artifacts"] = manifest_artifacts
    manifest_json = json.dumps(manifest, ensure_ascii=False, indent=2) + "\n"
    manifest_path.write_text(manifest_json, encoding="utf-8")
    (rel_dir / "manifest.json").write_text(manifest_json, encoding="utf-8")
    (flasher_rel_dir / "manifest.json").write_text(manifest_json, encoding="utf-8")

    ota_feed_dir = REPO_ROOT / "ota"
    ota_feed_dir.mkdir(parents=True, exist_ok=True)
    ota_feed = {
        "schema": 1,
        "version": VERSION,
        "project": "Kiikoread_Metalio_S31",
        "board": "Metalio-EINK4-Plus-S31",
        "layout": "metalio-s31-dual-5m-v1",
        "minimum_base_version": "0.0.1",
        "url": f"https://github.com/magicxlll/zOnhand/releases/download/v{VERSION}/zOnhand_metalio47_firmware.bin",
        "sha256": manifest_artifacts["app"]["sha256"],
        "notes": manifest["notes"],
        "size": manifest_artifacts["app"]["size"],
    }
    (ota_feed_dir / "metalio-s31-update.json").write_text(
        json.dumps(ota_feed, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )

    print(
        json.dumps(
            {
                "version": VERSION,
                "release_dir": str(rel_dir.relative_to(REPO_ROOT)),
                "app_bytes": manifest_artifacts["app"]["size"],
                "full_bytes": manifest_artifacts["full"]["size"],
                "app_sha256": manifest_artifacts["app"]["sha256"],
            },
            ensure_ascii=False,
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
