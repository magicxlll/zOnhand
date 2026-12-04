#!/usr/bin/env bash
# End-to-end automated verification for zOnhand OS macOS SDL2 Simulator + Z-Hub Gateway
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
SIM_DIR="$HERE/zonhand-sim"
QA_DIR="$SIM_DIR/build/qa"
SD_DIR="$SIM_DIR/storage/sdcard"
GW_PORT=8787
GW_PID=""
INK_PORT=8788
INK_PID=""

cleanup() {
    if [ -n "$GW_PID" ] && kill -0 "$GW_PID" >/dev/null 2>&1; then
        kill "$GW_PID" >/dev/null 2>&1 || true
        wait "$GW_PID" 2>/dev/null || true
    fi
    if [ -n "$INK_PID" ] && kill -0 "$INK_PID" >/dev/null 2>&1; then
        kill "$INK_PID" >/dev/null 2>&1 || true
        wait "$INK_PID" 2>/dev/null || true
    fi
}
trap cleanup EXIT

echo "==> [1/5] Preparing sample SD card fixtures..."
mkdir -p "$QA_DIR" "$SD_DIR/books" "$SD_DIR/comics" "$SD_DIR/voices" "$SD_DIR/pictures" "$SD_DIR/fonts"
rm -f "$QA_DIR"/*.bmp "$QA_DIR"/*.png "$QA_DIR"/tts_capture.wav

# Copy real ESP32-S31 release binary if present for pico_ota_inspect() check
FW_BIN="$ROOT/releases/v3.0.0-ink/zOnhand_metalio47_firmware.bin"
[ -f "$FW_BIN" ] || { echo "FAIL: Missing $FW_BIN (build release first)"; exit 1; }
cp "$FW_BIN" "$SD_DIR/zOnhand_metalio47_firmware.bin"

python3 - "$SD_DIR/books" <<'PYEOF'
import sys, struct, zipfile
from pathlib import Path

books = Path(sys.argv[1])

# Sample Vietnamese TXT
(books / "01_de_men_phieu_luu_ky.txt").write_text(
    "Dế Mèn Phiêu Lưu Ký\n\n"
    "Chương 1: Bài học đường đời đầu tiên.\n\n"
    "Tôi sống độc lập từ thuở bé. Ấy là tục lệ lâu đời trong họ nhà dế chúng tôi.\n"
    "Đọc sách trên màn hình E-Ink 16 sắc độ xám thật dịu mắt.\n",
    encoding="utf-8",
)

# Valid 3-page 24-bit BMP -> 00_sample_comic.cbz (tests zip_reader + BMP/16-gray pipeline)
def make_bmp(w, h, shade):
    row_stride = (w * 3 + 3) & ~3
    img = bytearray(row_stride * h)
    for y in range(h):
        for x in range(w):
            v = ((x + y + shade * 40) % 220) + 20
            off = y * row_stride + x * 3
            img[off] = v
            img[off + 1] = v
            img[off + 2] = v
    hdr = struct.pack("<2sIHHI", b"BM", 54 + len(img), 0, 0, 54)
    dib = struct.pack("<IIIHHIIIIII", 40, w, h, 1, 24, 0, len(img), 2835, 2835, 0, 0)
    return hdr + dib + bytes(img)

with zipfile.ZipFile(books / "00_sample_comic.cbz", "w", zipfile.ZIP_DEFLATED) as zf:
    for idx in range(1, 4):
        zf.writestr(f"page_{idx:03d}.bmp", make_bmp(320, 480, idx))

import json
(books / "sample_audiobook.sync.json").write_text(json.dumps({
    "title": "Dế Mèn Phiêu Lưu Ký",
    "segments": [
        {"text": "Xin chào, đây là trình đọc sách nói ba tầng zOnhand OS trên Metalio Plus.", "start_ms": 0, "end_ms": 1000},
        {"text": "Âm thanh chuẩn 16 kHz qua bộ lọc LPF và Sonic tăng tốc không méo tiếng.", "start_ms": 1000, "end_ms": 2000},
    ],
}, ensure_ascii=False, indent=2), encoding="utf-8")
PYEOF

ffmpeg -y -loglevel error -f lavfi -i "sine=frequency=440:duration=2.0" -ar 24000 -ac 1 -b:a 48k "$SD_DIR/books/sample_audiobook.mp3"

echo "==> [2/5] Starting local Z-Hub E-Ink Gateway on 127.0.0.1:$GW_PORT..."
PORT="$GW_PORT" node "$ROOT/gateway/zhub-eink-gateway/local_server.mjs" >"$QA_DIR/gateway.log" 2>&1 &
GW_PID=$!

for _ in $(seq 1 30); do
    if curl -fsS "http://127.0.0.1:$GW_PORT/api/eink/health" >/dev/null 2>&1; then
        break
    fi
    sleep 0.2
done
curl -fsS "http://127.0.0.1:$GW_PORT/api/eink/health" >/dev/null || { cat "$QA_DIR/gateway.log"; exit 1; }

echo "==> [2b/5] Starting local Ink Space Worker on 127.0.0.1:$INK_PORT..."
PORT="$INK_PORT" INK_SPACE_MEMORY=1 INK_SPACE_DISABLE_COOLDOWN=1 \
    node "$ROOT/server/ink-space-worker/local_server.mjs" >"$QA_DIR/ink_space.log" 2>&1 &
INK_PID=$!

for _ in $(seq 1 30); do
    if curl -fsS "http://127.0.0.1:$INK_PORT/health" >/dev/null 2>&1; then
        break
    fi
    sleep 0.2
done
curl -fsS "http://127.0.0.1:$INK_PORT/health" >/dev/null || { cat "$QA_DIR/ink_space.log"; exit 1; }

# Seed 2 community posts so Ink Space Feed displays live content on open
SEED_TOK="$(curl -fsS -X POST "http://127.0.0.1:$INK_PORT/v1/bootstrap" -H 'content-type: application/json' \
    -d '{"installation_secret":"sim_seed_device_001","display_name":"Hạc Giấy"}' | python3 -c 'import json,sys; print(json.load(sys.stdin)["token"])')"
curl -fsS -X POST "http://127.0.0.1:$INK_PORT/v1/posts" \
    -H "authorization: Bearer $SEED_TOK" -H "idempotency-key: sim_seed_1" \
    -H 'content-type: application/json' \
    -d '{"title":"Số Đỏ","author":"Vũ Trọng Phụng","category":"văn học","status":"finished","commentary":"Càng đọc trên màn hình mực càng thấm chất trào phúng.","display_name":"Hạc Giấy"}' >/dev/null
curl -fsS -X POST "http://127.0.0.1:$INK_PORT/v1/posts" \
    -H "authorization: Bearer $SEED_TOK" -H "idempotency-key: sim_seed_2" \
    -H 'content-type: application/json' \
    -d '{"title":"Tắt Đèn","author":"Ngô Tất Tố","category":"tiểu thuyết","status":"currently_reading","commentary":"Nhịp văn mộc mạc và rất hợp đọc buổi tối với đèn ấm.","display_name":"Lữ khách 12"}' >/dev/null

echo "==> [3/5] Building zonhand_sim..."
make -C "$SIM_DIR" -j"$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

echo "==> [4/5] Running zonhand_sim --test..."
rm -rf "$QA_DIR/nvs" && mkdir -p "$QA_DIR/nvs"
(
    cd "$SIM_DIR"
    ZONHAND_NVS_DIR="$QA_DIR/nvs" \
    ZONHAND_SIM_AUDIO_OUT="$QA_DIR/tts_capture.wav" \
    ZONHAND_SIM_NO_SDL_AUDIO=1 \
    ZONHAND_INK_SPACE_URL="http://127.0.0.1:$INK_PORT" \
    ./zonhand_sim --test
)

echo "==> [5/5] Verifying screenshots & WAV audio output..."
python3 - "$QA_DIR" <<'PYEOF'
import math, struct, sys
from pathlib import Path

qa = Path(sys.argv[1])
expected_bmps = [
    "01_home.bmp",
    "02_ztruyen.bmp",
    "03_comic_cbz.bmp",
    "04_tts_player.bmp",
    "05_ai_assistant.bmp",
    "06_settings_zen.bmp",
    "07_library.bmp",
    "08_files.bmp",
    "09_ink_space_feed.bmp",
    "09b_ink_space_compose.bmp",
    "10_luck_sealed.bmp",
    "10b_luck_reveal.bmp",
    "11_gallery_items.bmp",
    "12_achievements.bmp",
    "13_recap.bmp",
    "14_settings_root.bmp",
]
for name in expected_bmps:
    p = qa / name
    assert p.is_file() and p.stat().st_size > 100000, f"Missing or tiny screenshot: {p}"
    data = p.read_bytes()
    off = struct.unpack_from("<I", data, 10)[0]
    pixels = data[off::64]
    distinct = len(set(pixels))
    assert distinct >= 3, f"Screenshot appears blank/uniform: {name} (distinct={distinct})"
    print(f"[QA] {name}: {p.stat().st_size} bytes, sampled distinct pixel bytes={distinct}")

wav = qa / "tts_capture.wav"
assert wav.is_file() and wav.stat().st_size > 1000, f"Missing or empty TTS WAV output: {wav}"
wdata = wav.read_bytes()
assert wdata[:4] == b"RIFF" and wdata[8:12] == b"WAVE", "Invalid WAV header"
pcm_len = struct.unpack_from("<I", wdata, 40)[0]
assert pcm_len > 1000, f"TTS WAV PCM data too short: {pcm_len}"
samples = struct.unpack_from(f"<{pcm_len // 2}h", wdata, 44)
rms = math.sqrt(sum(s * s for s in samples) / max(1, len(samples)))
assert rms > 50.0, f"TTS WAV appears silent (rms={rms:.2f})"
print(f"[QA] tts_capture.wav: {wav.stat().st_size} bytes, pcm_bytes={pcm_len}, rms={rms:.1f} [NON-SILENT OK]")
PYEOF

for bmp in "$QA_DIR"/*.bmp; do
    sips -s format png "$bmp" --out "${bmp%.bmp}.png" >/dev/null
done
echo "[OK] sim/test_zonhand.sh passed 100%! PNGs in sim/zonhand-sim/build/qa/"
