#!/usr/bin/env bash
# Đóng gói bộ cài đặt 1-Click gọn nhẹ (không cần terminal/Python trên Windows) thành releases/zOnhand-1Click-Installer.zip
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
FLASHER_DIR="$REPO_ROOT/web/flasher"
OUT_DIR="$REPO_ROOT/releases"
OUT_ZIP="$OUT_DIR/zOnhand-1Click-Installer.zip"
VERSION="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1], encoding="utf-8"))["version"])' "$FLASHER_DIR/manifest.json")"
PKG_NAME="zOnhand-v${VERSION}-1Click-Installer"

echo "[1/3] Kiểm chứng toàn bộ 5 tệp nhị phân phát hành (SHA-256)..."
bash "$REPO_ROOT/scripts/flash_usb.sh" --check

STAGE_PARENT="$(mktemp -d /tmp/zonhand_1click_XXXXXX)"
trap 'rm -rf "$STAGE_PARENT"' EXIT
STAGE_DIR="$STAGE_PARENT/$PKG_NAME"
mkdir -p "$STAGE_DIR/releases"

echo "[2/3] Sao chép công cụ 1-Click vào thư mục đóng gói..."
cp "$FLASHER_DIR/CAI_ZONHAND_WINDOWS.bat" "$STAGE_DIR/"
cp "$FLASHER_DIR/CAI_ZONHAND_MACOS.command" "$STAGE_DIR/"
cp "$FLASHER_DIR/HUONG_DAN_NHANH.txt" "$STAGE_DIR/"
cp "$FLASHER_DIR/_win_server.ps1" "$STAGE_DIR/"
cp "$FLASHER_DIR/index.html" "$STAGE_DIR/"
cp "$FLASHER_DIR/style.css" "$STAGE_DIR/"
cp "$FLASHER_DIR/app.js" "$STAGE_DIR/"
cp "$FLASHER_DIR/esptool-bundle.js" "$STAGE_DIR/"
cp "$FLASHER_DIR/manifest.json" "$STAGE_DIR/"

chmod +x "$STAGE_DIR/CAI_ZONHAND_MACOS.command"

cp "$FLASHER_DIR/releases/manifest.json" "$STAGE_DIR/releases/"
cp "$FLASHER_DIR/releases/bootloader.bin" "$STAGE_DIR/releases/"
cp "$FLASHER_DIR/releases/partitions.bin" "$STAGE_DIR/releases/"
cp "$FLASHER_DIR/releases/ota_data_initial.bin" "$STAGE_DIR/releases/"
cp "$FLASHER_DIR/releases/zOnhand_metalio47_firmware.bin" "$STAGE_DIR/releases/"
cp "$FLASHER_DIR/releases/zOnhand_metalio47_full.bin" "$STAGE_DIR/releases/"

mkdir -p "$OUT_DIR"
rm -f "$OUT_ZIP"

echo "[3/3] Nén thành $OUT_ZIP..."
(
    cd "$STAGE_PARENT"
    zip -r -q "$OUT_ZIP" "$PKG_NAME" -x "*/.DS_Store"
)

echo ""
echo "[PASS] Đã tạo bộ cài 1-Click tại: $OUT_ZIP"
ls -lh "$OUT_ZIP"
unzip -l "$OUT_ZIP"
