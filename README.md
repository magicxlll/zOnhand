# zOnhand OS (`v3.0.0-ink`) — Firmware & Máy Ảo Metalio E-INK 4.7 Plus

Phiên bản `v3.0.0-ink` trên nhánh **`zOnhand_ink`** kế thừa trọn vẹn nền tảng chống brick + Zero-USB OTA (`dpReader31`, ESP32-S31, dual `5 MiB` `ota_0`/`ota_1`, `Kiikoread_Metalio_S31`) và toàn bộ tính năng lõi của zOnhand (**TTS 3 tầng + vtts offline**, **Z-Truyện + `.cbz`**, **Trợ lý AI BYOK**, **Đèn nền & Độ đậm chữ Zen**), đồng thời tái kiến trúc giao diện & kinh tế đọc theo đặc tả [`zEink/zOnhand-FW-SPEC.md`](zEink/zOnhand-FW-SPEC.md).

## Điểm Mới Trên Nhánh `zOnhand_ink` (`v3.0.0-ink`)

- **Kiến trúc Reader-First & Native Pixel `684×1216` (`main/ink/`):** Trình đọc sách không thực hiện network call hay ghi flash trong lúc đang đọc; thời gian đọc hợp lệ (`>= 8 phút`, tạm dừng sau `120s` rảnh, chống lùi đồng hồ) chỉ quyết toán một lần lúc thoát sách qua **`zStore`** (snapshot CRC32 + journal chống sập nguồn).
- **Home, Tàng Thư 100 Vật Phẩm & Bàn Mực (`app_dashboard.c`, `ink/ui/z_ink_home_views.c`):** Broadsheet Home trên canvas `684×1216` với Hero sách đang đọc/ghim, dải đọc (`Chế độ Yên Tĩnh` ẩn toàn bộ số liệu thưởng), Phòng trưng bày **5 chủ đề × 20 món = 100 vật phẩm**, **6 Huy chương × 6 bậc**, **Bàn Mực (`60 Mực -> 1 Phiếu`)** kèm Pity `5` Hiếm+ & Pity `12` chọn `1 trong 3`.
- **Không Gian Mực (`apps/app_ink_space.c` + `server/ink-space-worker/`):** Bảng tin cộng đồng sách ẩn danh (`drifting_alias` mặc định, cảnh báo rõ khi bật `fixed_alias`, **không** tìm người / profile / follow / DM), hàng chờ offline (`ink_outbox.bin`), chạy trên Cloudflare Worker + D1 + R2 (`local_server.mjs` SQLite trên máy ảo).
- **Điều Hướng 5 Tab Chuẩn:** `Trang chủ | Thư viện | Mực | Z-Truyện | Hệ thống` (hỗ trợ mở `Kho Tệp` nhanh từ `Thư viện` và `Hệ thống -> 06 Bảo Trì`).

## Khởi Chạy & Kiểm Thử Nhanh Trên macOS Simulator

```bash
# Chạy máy ảo SDL2 tương tác trực tiếp (kèm bàn phím & nút cứng Metalio)
./sim/run.sh

# Chạy toàn bộ test C host + Live Ink Space server (35+ assertions + 6 PNGs)
bash firmware/zonhand-os/tools/run_ink_tests.sh

# Chạy Worker Cloudflare tests & benchmark 500 tài khoản (100 DAU / 500 DAU)
node --test server/ink-space-worker/test/ink_space.test.mjs
node server/ink-space-worker/test/load_500.mjs

# Chạy bộ E2E Simulator + Z-Hub (8787) + Ink Space (8788) + 16 screenshots + WAV audio
bash sim/test_zonhand.sh

# Build & kiểm định firmware ESP32-S31 thật (yêu cầu ESP-IDF v6.1)
. "$HOME/esp/esp-idf/export.sh" >/dev/null
python3 firmware/zonhand-os/tools/build_zonhand.py
python3 firmware/zonhand-os/tools/verify_zonhand_release.py
```

## Tài Liệu Liên Quan

- [`Project_memory.md`](Project_memory.md) — Bộ nhớ & trạng thái phiên mới nhất.
- [`docs/hardware-validation.md`](docs/hardware-validation.md) — Bảng kiểm `VERIFIED` vs `UNVERIFIED` phần cứng Metalio 4.7 Plus.
- [`docs/ink-space-capacity.md`](docs/ink-space-capacity.md) — Đánh giá tải Cloudflare Free Tier cho 500 tài khoản thử nghiệm.
- [`docs/LESSONS_LEARNED.md`](docs/LESSONS_LEARNED.md) & [`docs/ARCHITECTURE_DECISIONS.md`](docs/ARCHITECTURE_DECISIONS.md) — Bài học kỹ thuật & quyết định kiến trúc.
