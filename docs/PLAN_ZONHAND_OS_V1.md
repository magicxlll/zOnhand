# Kế Hoạch Triển Khai & Cổng Kiểm Chứng `zOnhand OS v1.0`

> **Tài liệu gốc:** `docs/intent/zonhand-os-v1.md`, `docs/SPEC_ZONHAND_OS_V1.md`  
> **Nguyên tắc thực thi:** Simulator-First (`sim/dpReader-sim`) -> ESP-IDF S31 Build (`< 5 MiB`) -> Xác thực máy thật / Zero-USB OTA. Tuyệt đối không sửa `vendor/`.

---

## Tổng Quan Các Pha

1. **Pha 0:** Chuẩn hóa khung repo `firmware/zonhand-os/` & Baseline Simulator/Build `< 5 MiB`
2. **Pha 1:** Z-Ecosystem Editorial Zen UI + Contrast 11 Nấc (`-5..+5`) + Lịch Đèn Nền `PCF8563`
3. **Pha 2:** Audio HAL (`BH1098G` + `I2S0` 16 kHz + `NS4150B` Lazy Init) + TTS 3 Tầng + Plan C Studio + Lock-Screen Caption
4. **Pha 3:** `Z-Hub` E-Ink Gateway (`/api/eink/*`, `/api/gdrive/*`) + Plan C `Z-Truyen` LAN Adapter
5. **Pha 4:** Trình đọc Truyện Tranh CBZ/Strip 16 Mức Xám (`684×1216`) + Trợ Lý AI BYOK Gemini/Groq
6. **Pha 5:** Đóng gói Release `< 5 MiB`, Kiểm thử Web Flasher, Audit Bảo Mật & Zero-USB OTA Rollback Drill

---

## Chi Tiết Triển Khai & Cổng Kiểm Chứng (Verification Gates)

### Pha 0 — Chuẩn Hóa Nền Móng `zOnhand OS` & Baseline

- **Đầu việc:**
  - Cập nhật metadata build trong `firmware/zonhand-os/` (`boards/metalio47/board.json`, `ota_update.c`, `metalio-s31-update.json`): giữ `.project_name = "Kiikoread_Metalio_S31"`, nâng `.version = "2.0.0-zn"`, xuất tên binary chuẩn `zOnhand_metalio47_firmware.bin`.
  - Xác nhận `partitions_metalio.csv` khớp từng byte với `dpReader31` (`ota_0` & `ota_1` = `0x500000` / `5 MiB`).
  - Đảm bảo `sim/dpReader-sim/` biên dịch sạch với source `firmware/zonhand-os/` (hoặc cấu hình profile chuyển nguồn sạch không đụng `vendor/`).
- **Cổng kiểm chứng Gate 0:**
  - `idf.py build` trên target `esp32s31` thành công, kích thước file `.bin` `< 5,242,880 B` (baseline `~4.01 MiB`).
  - `bash sim/test_phase1.sh` và `bash sim/run.sh --test` PASS 100%.

---

### Pha 1 — Z-Ecosystem Editorial Zen UI, Contrast 11 Nấc & Đèn Nền RTC

- **Đầu việc:**
  - Triển khai token màu & layout chuẩn `docs/Z_ECOSYSTEM_UIUX_MASTER_SPEC.md` trên `app_dashboard.c` / `ui/`: Khấc 1 Hero 70/30 Đọc tiếp + Khấc 2 Kệ tuyển chọn + Khấc 3 Lưới thư viện 3×3, bỏ mọi blur/bóng mờ, kiểm tra touch target `>= 44×44` px và flash feedback `80–120ms`.
  - Triển khai bảng `contrast_lut[11][16]` cho 11 nấc tương phản chữ (`-5..+5`) trong bộ render font FreeType/EPD, hỗ trợ lưu theo từng sách và làm mới cache trang khi đổi nấc.
  - Kết nối `PCF8563` RTC (`0x51`) với driver PWM đèn nền `GPIO6`/`GPIO7` (`20 kHz`) cho đường cong tự động Cool/Warm (`06:00–17:30`, `17:30–20:00` chuyển tiếp, `20:00–06:00` Amber Warm), kèm giao diện bật/tắt trong `app_device_settings.c`.
- **Cổng kiểm chứng Gate 1:**
  - Unit test kiểm tra tính đơn điệu và biên `0..15` của cả 11 mức `contrast_lut`, cùng phép nội suy đường cong đèn nền qua các mốc `05:59`, `06:00`, `18:45`, `20:00`, `23:30`.
  - Automated Simulator (`sim/dpReader-sim`) render và chụp kiểm tra Home 3 khấc + Reader ở các nấc contrast `-5`, `0`, `+5` + chuyển đổi đèn nền phím `F` theo RTC mô phỏng.

---

### Pha 2 — Audio HAL (`BH1098G`), `PcmPipeline` & TTS 3 Tầng + Studio Offline

- **Đầu việc:**
  - **2A. Audio HAL & Simulator Audio Shim:**
    - Port `MetalioBtModule` (MIT) qua UART `TX=39, RX=38` (`115200 bps`, `700ms` settle, `2000ms` mode gap, chống lặp `AT+PP=1`).
    - Cấu hình `I2S0` Slave `16 kHz` (`BCLK=42, WS=43, DOUT=44`) + điều khiển lazy power `TCA P04` (`NS4150B PA_EN`) & `TCA P14` (`BT_PA_PWR`), tắt nguồn sau `30s` idle; lưu âm lượng riêng Loa vs BT.
    - Bổ sung SDL2 Audio output shim trong `sim/dpReader-sim/` để nghe thử trực tiếp trên macOS.
  - **2B. `PcmPipeline`, Tier 1/2 Online TTS & Tier 4 Plan C Studio:**
    - Tích hợp `minimp3` (CC0-1.0) + bộ lọc `LPF 6.5 kHz` + `Sonic` (Apache-2.0, `0.7×–2.0×` resample `16 kHz`).
    - Cài đặt client **Tier 1** (`Z-Hub` Edge Neural MP3 stream) và **Tier 2** (BYOK Gemini TTS).
    - Cài đặt trình phát **Tier 4** đọc `/sdcard/audiobooks/<book_id>/ch_XXXX.mp3` + `ch_XXXX.sync.json`, đồng bộ gạch chân câu và tự lật trang theo timestamp.
  - **2C. Tier 3 Offline `vtts` & Lock-Screen Live TTS Caption:**
    - Tích hợp `lib/vtts` (Apache-2.0) đọc `/sdcard/voices/*.vtts` vào `1.3–1.7 MB` PSRAM arena.
    - Viết **`vtts_port_s31.c`** sử dụng tập lệnh vector PIE trên **Core 1** (ghim FreeRTOS task `xTaskCreatePinnedToCore(..., 1)`), kèm benchmark tốc độ tổng hợp thực tế `>= 1.5×` realtime.
    - Triển khai **Lock-Screen Live TTS Caption** trên `lock_screen.c` cập nhật câu đang đọc bằng partial `DU`/`GL16` + điều khiển nút cứng `AI`/`VOL+`/`VOL-`.
- **Cổng kiểm chứng Gate 2:**
  - Test trên macOS Simulator: phát thử Tier 1/2/4 qua SDL2 audio, xác minh `.sync.json` tự lật trang đúng mốc thời gian, xác minh Lock-screen caption hiển thị khi nhấn nút Nguồn khóa máy.
  - Test trên ESP32-S31 thật: đo tỷ lệ sử dụng Internal SRAM (không tràn DMA), kiểm tra `vtts` trên Core 1 chạy mượt không watchdog reset, kiểm tra lazy power `BT_PA_PWR`/`PA_EN` về 0 khi idle, kiểm tra ghép nối tai nghe BT qua `BH1098G`.

---

### Pha 3 — Standalone `Z-Hub` Gateway & Plan C `Z-Truyen` LAN Adapter

- **Đầu việc:**
  - Mở rộng `Z-Hub` (`cloudflare/worker.js`) với các endpoint E-Ink gọn nhẹ (`/api/eink/sources`, `/books`, `/book`, `/chapter`, `/comic/chapter`, `/comic/strip`, `/tts`) và tái sử dụng `/api/gdrive/folder`, `/api/gdrive/download`.
  - Viết client trên `zOnhand OS` duyệt mục lục, tải EPUB/TXT/CBZ-strip và Google Drive thẳng về `/sdcard/` qua buffer streaming `4–8 KB` RAM.
  - Triển khai tương thích `Z-Truyen` LAN: mở rộng HTTP Port `80` (`/upload`, `/api/settings`, `/sleep.bmp`, `/kosync`) và WebSocket Port `81` (`START/READY/DONE/FINISH`).
- **Cổng kiểm chứng Gate 3:**
  - Bộ test hợp đồng API `Z-Hub`: xác minh kích thước ảnh strip `width == 684px`, `4-bit` 16-gray hợp lệ, kiểm tra chặn MIME độc hại và kiểm tra magic bytes trên `/api/gdrive/download`.
  - Simulator Host Network Bridge test: giả lập app `Z-Truyen` đẩy 1 sách EPUB + 1 gói Studio `.mp3`+`.sync.json` + 1 ảnh `sleep.bmp` qua localhost Port 80/81 vào thư mục `./storage/` của simulator thành công 100%.

---

### Pha 4 — Trình Đọc Truyện Tranh CBZ (`684×1216`) & Trợ Lý AI BYOK

- **Đầu việc:**
  - Viết `zip_reader.c` (đọc stream từ SD, natural sort trang ảnh) và `app_comic.c` (giải mã ảnh JPEG/PNG/strip ra `4bpp` `684×1216` PSRAM, lookahead 1 trang, điều hướng ngang/dọc, chu kỳ xả bóng ma `GC16`).
  - Viết `app_ai.c` gọi REST API **BYOK Gemini / Groq** (text-only JSON, nhập key qua Web Portal vào NVS, nút `BOOT/AI` `GPIO61` kích hoạt khi đọc sách).
- **Cổng kiểm chứng Gate 4:**
  - Stress test trong Simulator với file `.cbz` >= 50 trang: lật trang liên tục qua phím `VOL+`/`VOL-`/cảm ứng không rò rỉ PSRAM, chu kỳ `GC16` kích hoạt đúng số trang cấu hình.
  - Unit/Integration test bộ parse JSON phản hồi Gemini/Groq (bao gồm timeout mạng, HTTP 401/429 thiếu/sai key, cắt đoạn an toàn không tràn buffer).

---

### Pha 5 — Đóng Gói Release `< 5 MiB`, Web Flasher & Safety Audit

- **Đầu việc:**
  - Build bản release `zOnhand_metalio47_firmware.bin` bằng ESP-IDF v6.1, sinh manifest `verification.json` (SHA-256, `size`, `chip_id=32`, `project_name="Kiikoread_Metalio_S31"`, `version="2.0.0-zn"`, `partitions`).
  - Cập nhật `firmware/zonhand-os/web/` (Web Serial `esptool-js`) để hiển thị đúng hướng dẫn Mac M4, kiểm tra tên file và ngăn chọn nhầm offset phá phân vùng `nvs`/`storage`.
  - Kiểm tra `scripts/diagnose_mac_usb.sh` và `docs/MAC_M4_USB_FLASH_GUIDE.md`.
- **Cổng kiểm chứng Gate 5 (Bắt buộc trước khi phát hành):**
  - **Size Gate:** `stat -f%z zOnhand_metalio47_firmware.bin` (macOS) **nghiêm ngặt `< 5242880`** (`< 5 MiB`).
  - **Hygiene Gate:** Quét toàn repo đảm bảo `0` secret/API key, `0` đường dẫn tuyệt đối máy dev, `git diff vendor/` trống hoàn toàn.
  - **Simulator Gate:** Chạy `bash sim/test_phase1.sh` và `bash sim/run.sh --test` PASS 100%.
  - **Zero-USB OTA & Rollback Drill:** Cài `zOnhand_metalio47_firmware.bin` lên máy đang chạy `dpReader31` qua thẻ SD -> kiểm tra boot vào `2.0.0-zn` giữ nguyên sách & VCOM -> kiểm tra xác nhận `pico_ota_confirm_running()` -> diễn tập mô phỏng lỗi boot để xác nhận bootloader rollback an toàn về khe cũ.
