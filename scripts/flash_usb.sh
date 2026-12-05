#!/usr/bin/env bash
# Simple offline USB flasher for zOnhand OS on Metalio E-Ink 4.7 Plus (ESP32-S31)
# Modeled on dpReader31 / dpreader.pages.dev USB safety checks (0x8000 partition scan,
# 16 MB ROM backup, --chip esp32s31 --no-stub).
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
REL_DIR="$REPO_ROOT/web/flasher/releases"
MANIFEST="$REPO_ROOT/web/flasher/manifest.json"
BACKUP_DIR="$REPO_ROOT/backups"

find_esptool_py() {
    local cand
    for cand in "$HOME"/.espressif/python_env/idf6.*_py*_env/bin/python "$HOME"/.espressif/python_env/*/bin/python; do
        if [ -x "$cand" ] && "$cand" -c "import esptool, serial" >/dev/null 2>&1; then
            printf '%s\n' "$cand"
            return 0
        fi
    done
    if command -v python3 >/dev/null 2>&1 && python3 -c "import esptool, serial" >/dev/null 2>&1; then
        command -v python3
        return 0
    fi
    return 1
}

self_check() {
    local pybin=""
    if pybin="$(find_esptool_py 2>/dev/null || true)" && [ -n "$pybin" ]; then
        echo "[OK] esptool Python: $pybin"
    else
        echo "[WARN] esptool/pyserial not installed yet (pip install esptool==5.6.0)"
    fi
    python3 - "$REL_DIR" "$MANIFEST" <<'PYEOF'
import hashlib, json, sys
from pathlib import Path

rel_dir = Path(sys.argv[1])
manifest_path = Path(sys.argv[2])
manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
arts = manifest.get("artifacts", {})
required = ["app", "bootloader", "partitions", "ota_data_initial", "full"]
for key in required:
    info = arts[key]
    fpath = rel_dir / info["file"]
    assert fpath.is_file(), f"Missing release artifact: {fpath}"
    raw = fpath.read_bytes()
    assert len(raw) == info["size"], f"{info['file']} size mismatch ({len(raw)} != {info['size']})"
    digest = hashlib.sha256(raw).hexdigest()
    assert digest == info["sha256"].lower(), f"{info['file']} sha256 mismatch"
    print(f"[OK] {info['file']} ({len(raw)} B) SHA-256 verified")
print("[PASS] zOnhand USB CLI Flasher self-check OK")
PYEOF
}

if [ "${1:-}" = "--check" ]; then
    self_check
    exit 0
fi

PY_ESP="$(find_esptool_py || true)"
if [ -z "$PY_ESP" ]; then
    echo "============================================================"
    echo "  Không tìm thấy Python có esptool (>= 5.6) & pyserial!"
    echo "============================================================"
    echo "Chạy lệnh sau rồi mở lại công cụ này:"
    echo "  python3 -m pip install 'esptool==5.6.0' pyserial"
    exit 1
fi

run_esp() {
    local port="$1"
    shift
    "$PY_ESP" -m esptool --chip esp32s31 --port "$port" --baud 115200 --no-stub --before default-reset "$@"
}

detect_port() {
    local -a ports=()
    while IFS= read -r p; do
        [ -n "$p" ] && ports+=("$p")
    done < <(ls /dev/cu.usbmodem* 2>/dev/null || true)

    if [ "${#ports[@]}" -eq 0 ]; then
        echo ""
        echo "[!] Chưa phát hiện Metalio 4.7 Plus qua cổng USB (/dev/cu.usbmodem*)."
        echo "Kiểm tra nhanh (đặc biệt trên Mac M4 / Apple Silicon):"
        echo "  1. Dùng Hub USB-C -> USB-A + cáp USB-A -> USB-C (tránh cắm thẳng C-to-C)."
        echo "  2. Đưa máy vào BOOT: Cài đặt -> Nạp ROM (BOOT) -> Mở cổng nạp ROM"
        echo "     (hoặc giữ đồng thời AI + Nguồn 3-5 giây rồi nhả ra)."
        echo "  3. Bấm 'Allow' khi macOS hỏi quyền kết nối phụ kiện USB."
        return 1
    fi

    if [ "${#ports[@]}" -eq 1 ]; then
        printf '%s\n' "${ports[0]}"
        return 0
    fi

    echo "Chọn cổng thiết bị:" >&2
    local i=1
    for p in "${ports[@]}"; do
        echo "  [$i] $p" >&2
        i=$((i + 1))
    done
    local idx
    read -r -p "Nhập số thứ tự [1-${#ports[@]}]: " idx
    if ! [[ "$idx" =~ ^[0-9]+$ ]] || [ "$idx" -lt 1 ] || [ "$idx" -gt "${#ports[@]}" ]; then
        echo "[!] Lựa chọn không hợp lệ." >&2
        return 1
    fi
    printf '%s\n' "${ports[$((idx - 1))]}"
}

classify_device_partitions() {
    local port="$1"
    local tmp_tbl
    tmp_tbl="$(mktemp /tmp/zonhand_part_XXXXXX.bin)"
    trap 'rm -f "$tmp_tbl"' RETURN
    run_esp "$port" --after no-reset read-flash --flash-size 16MB --no-progress 0x8000 0x1000 "$tmp_tbl" >/dev/null
    "$PY_ESP" - "$tmp_tbl" <<'PYEOF'
import struct, sys
from pathlib import Path

raw = Path(sys.argv[1]).read_bytes()
if len(raw) != 0x1000:
    print("unknown")
    sys.exit(0)
if all(b == 0xFF for b in raw):
    print("blank")
    sys.exit(0)
found = {}
off = 0
while off + 32 <= len(raw):
    magic, kind, subtype, addr, size, label, flags = struct.unpack_from("<HBBII16sI", raw, off)
    if magic != 0x50AA:
        break
    name = label.split(b"\0", 1)[0].decode("ascii", "replace")
    if name in found or flags != 0:
        print("unknown")
        sys.exit(0)
    found[name] = (kind, subtype, addr, size)
    off += 32

common = {
    "otadata": (1, 0, 0xD000, 0x2000),
    "phy_init": (1, 1, 0xF000, 0x1000),
    "ota_0": (0, 16, 0x10000, 0x500000),
    "ota_1": (0, 17, 0x510000, 0x500000),
    "coredump": (1, 3, 0xFF0000, 0x10000),
}
if any(found.get(k) != v for k, v in common.items()):
    print("unknown")
elif len(found) == 7 and found.get("nvs") == (1, 2, 0x9000, 0x4000) and found.get("storage") == (1, 129, 0xA10000, 0x5E0000):
    print("legacy")
elif found.get("nvs") == (1, 2, 0xFB0000, 0x40000) and found.get("storage") == (1, 129, 0xA10000, 0x5A0000):
    print("new" if len(found) == 7 else "rc")
else:
    print("unknown")
PYEOF
}

clear
echo "============================================================"
echo "  zOnhand OS · Metalio E-Ink 4.7 Plus USB Flasher"
echo "  ESP32-S31 (--no-stub safe) · Model theo dpreader.pages.dev"
echo "============================================================"
echo ""

PORT="${ZONHAND_USB_PORT:-}"
if [ -z "$PORT" ]; then
    while ! PORT="$(detect_port)"; do
        echo ""
        read -r -p "Nhấn [Enter] để quét lại cổng USB, hoặc Ctrl+C để thoát... " _
    done
fi

echo "[+] Đang dùng cổng: $PORT"
echo "[*] Đang đọc bảng phân vùng 0x8000 để kiểm tra an toàn..."
LAYOUT="$(classify_device_partitions "$PORT" || echo "unreadable")"
echo -n "[*] Trạng thái máy: "
case "$LAYOUT" in
    new)    echo "Tương thích chuẩn 256 KiB NVS @ 0xFB0000 (zOnhand v0.0.7 / dpReader >= 1.4.2–1.8.9-vn) -> Hỗ trợ [1] Nạp Ứng Dụng & [2] Nạp Toàn Phần" ;;
    legacy) echo "Layout cũ 16 KiB NVS @ 0x9000 (dpReader <= 1.4.1) -> BẮT BUỘC [B] Sao lưu rồi [2] Nạp Toàn Phần (chuyển lên chuẩn 256 KiB NVS mới)" ;;
    rc)     echo "Layout chuyển tiếp (rc) -> BẮT BUỘC [B] Sao lưu rồi [2] Nạp Toàn Phần (chuẩn hóa 256 KiB NVS @ 0xFB0000)" ;;
    blank)  echo "Flash trống -> Chọn [2] Nạp Toàn Phần" ;;
    *)      echo "Không khớp chuẩn 256 KiB NVS (máy gốc CloudZao hoặc lạ) -> BẮT BUỘC [B] Sao lưu rồi [2] Nạp Toàn Phần" ;;
esac

echo ""
echo "Chọn thao tác:"
echo "  [B] Sao lưu toàn bộ 16 MB ROM ra ./backups/ (KHUYÊN DÙNG TRƯỚC TIÊN)"
echo "  [1] Nạp Ứng Dụng @ 0x10000 (giữ sách /flash, Wi-Fi & VCOM — cho máy chuẩn 256 KiB NVS: dpReader 1.4.2–1.8.9-vn / zOnhand)"
echo "  [2] Nạp Toàn Phần (0x2000 + 0x8000 + 0xD000 + 0x10000 + NVS 256 KiB @ 0xFB0000 — máy gốc CloudZao / dpReader <= 1.4.1 / cứu máy)"
echo "  [Q] Quay đầu nhanh về khe ota_0 (xóa 8 KiB otadata @ 0xD000, không ghi đè dữ liệu)"
echo "  [R] Khôi phục từ file Backup 16 MB (.bin @ 0x0)"
echo ""
read -r -p "Lựa chọn của bạn [B/1/2/Q/R]: " CHOICE
CHOICE="$(printf '%s' "$CHOICE" | tr '[:lower:]' '[:upper:]')"

case "$CHOICE" in
    B)
        mkdir -p "$BACKUP_DIR"
        OUT_BIN="$BACKUP_DIR/metalio47_backup_$(date +%Y%m%d_%H%M%S).bin"
        echo "[*] Đang sao lưu 16 MB ROM -> $OUT_BIN (không rút cáp USB)..."
        run_esp "$PORT" --after no-reset read-flash --flash-size 16MB 0x0 0x1000000 "$OUT_BIN"
        echo "[OK] Sao lưu hoàn tất: $OUT_BIN"
        ;;
    1)
        if [ "$LAYOUT" != "new" ]; then
            echo "[!] TỪ CHỐI AN TOÀN: Máy hiện có phân vùng '$LAYOUT' (khác chuẩn 256 KiB NVS @ 0xFB0000)."
            echo "    Hãy chọn [B] Sao lưu 16 MB rồi chạy [2] Nạp Toàn Phần để chuyển lên chuẩn 256 KiB NVS mới!"
            exit 1
        fi
        OTA_CLR="$(mktemp /tmp/zonhand_otaclr_XXXXXX.bin)"
        trap 'rm -f "$OTA_CLR"' EXIT
        python3 -c "from pathlib import Path; Path('$OTA_CLR').write_bytes(b'\xff' * 0x2000)"
        read -r -p "Xác nhận Nạp Ứng Dụng zOnhand @ 0x10000? Gõ YES để tiếp tục: " OK
        [ "$OK" = "YES" ] || { echo "Đã hủy."; exit 0; }
        run_esp "$PORT" --after hard-reset write-flash 0x10000 "$REL_DIR/zOnhand_metalio47_firmware.bin" 0xd000 "$OTA_CLR"
        echo "[OK] Nạp hoàn tất! Nếu máy chưa tự khởi động lại, giữ nút Nguồn ~3 giây."
        ;;
    2)
        echo "CẢNH BÁO: Nạp Toàn Phần sẽ ghi đè Bootloader (0x2000), Bảng phân vùng (0x8000), OTA Data (0xD000), App (0x10000) và làm sạch NVS 256 KiB (0xFB0000)."
        read -r -p "Bạn đã sao lưu 16 MB chưa? Gõ FULL để tiếp tục: " OK
        [ "$OK" = "FULL" ] || { echo "Đã hủy."; exit 0; }
        NVS_CLR="$(mktemp /tmp/zonhand_nvsclr_XXXXXX.bin)"
        trap 'rm -f "$NVS_CLR"' EXIT
        "$PY_ESP" -c "from pathlib import Path; Path('$NVS_CLR').write_bytes(b'\xff' * 0x40000)"
        run_esp "$PORT" --after hard-reset write-flash \
            0x2000   "$REL_DIR/bootloader.bin" \
            0x8000   "$REL_DIR/partitions.bin" \
            0xd000   "$REL_DIR/ota_data_initial.bin" \
            0x10000  "$REL_DIR/zOnhand_metalio47_firmware.bin" \
            0xfb0000 "$NVS_CLR"
        echo "[OK] Nạp Toàn Phần hoàn tất! Nếu máy chưa tự khởi động lại, giữ nút Nguồn ~3 giây."
        ;;
    Q)
        OTA_CLR="$(mktemp /tmp/zonhand_otaclr_XXXXXX.bin)"
        trap 'rm -f "$OTA_CLR"' EXIT
        python3 -c "from pathlib import Path; Path('$OTA_CLR').write_bytes(b'\xff' * 0x2000)"
        read -r -p "Xác nhận quay đầu nhanh về khe ota_0 (xóa 8 KiB 0xD000)? Gõ YES để tiếp tục: " OK
        [ "$OK" = "YES" ] || { echo "Đã hủy."; exit 0; }
        run_esp "$PORT" --after hard-reset write-flash 0xd000 "$OTA_CLR"
        echo "[OK] Đã xóa otadata (0xD000) để khởi động thẳng từ khe ota_0!"
        ;;
    R)
        read -r -p "Kéo thả hoặc nhập đường dẫn file Backup (.bin @ 0x0): " BAK
        BAK="${BAK%\"}"; BAK="${BAK#\"}"
        [ -f "$BAK" ] || { echo "[!] Không tìm thấy tệp: $BAK"; exit 1; }
        read -r -p "Xác nhận ghi đè 0x0 bằng '$BAK'? Gõ RESTORE để tiếp tục: " OK
        [ "$OK" = "RESTORE" ] || { echo "Đã hủy."; exit 0; }
        run_esp "$PORT" --after hard-reset write-flash 0x0 "$BAK"
        echo "[OK] Khôi phục hoàn tất!"
        ;;
    *)
        echo "Lựa chọn không hợp lệ."
        exit 1
        ;;
esac
