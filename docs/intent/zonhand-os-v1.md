# Statement of Intent — `zOnhand OS v1.0`

> **Trạng thái:** Confirmed by User (`2026-12-04`)  
> **Phạm vi:** Firmware `zOnhand OS v1.0` (`firmware/zonhand-os/`) cho **Metalio E-Ink 4 Plus** (`metalio47`, ESP32-S31) + `Z-Hub` Gateway + `Z-Truyen` LAN Hybrid + Hướng dẫn & Chẩn đoán nạp ROM Mac M4.

---

## 1. Outcome (Kết quả đầu ra)

Phát hành **zOnhand OS v1.0** (`esp_app_desc_t.project_name = "Kiikoread_Metalio_S31"`, `version = "2.0.0-zn"`) — hệ điều hành đọc sách & truyện thuần C/ESP-IDF v6.1 cho **Metalio E-Ink 4 Plus** (4.7", `684×1216`, ESP32-S31 RISC-V), hội tụ:

1. **Nền tảng ổn định của `dpReader31`:** Boot `DIO` 80 MHz, Octal PSRAM 200 MHz, `s31_sleep` thật, ngắt dòng tiếng Việt chuẩn âm tiết, và kích thước nhị phân **nghiêm ngặt `< 5 MiB`** để cài đặt **Zero-USB** trực tiếp qua thẻ SD hoặc Wi-Fi OTA kèm rollback phần cứng.
2. **Z-Ecosystem Editorial Zen UI:** Giao diện Pure E-Ink `#FFFFFF`/`#000000` (16 mức xám), Hero 70/30 Đọc tiếp + Kệ tuyển chọn + Lưới thư viện 3×3, **bảng LUT chỉnh tương phản chữ 11 nấc (`-5..+5`)**, và **đèn nền Warm/Cool tự đổi theo giờ thực (`PCF8563` RTC)**.
3. **Hệ sinh thái Âm thanh & TTS 3 Tầng + Studio Offline:** Driver `BH1098G` Bluetooth A2DP + loa `NS4150B` (`I2S0` Slave cố định `16 kHz` kèm LPF `6.5 kHz` + `Sonic` `0.7×–2.0×`), hỗ trợ Tầng 1 Edge Neural MP3 (`Z-Hub`), Tầng 2 BYOK Gemini TTS, Tầng 3 `vtts` offline trên thẻ SD (`Core 1` PIE vector), và Tầng 4 Plan C Studio (`.mp3` + `.sync.json`) cùng **Lock-Screen Live TTS Caption**.
4. **Đọc Truyện Tranh, Gateway & Trợ lý AI:** Trình đọc **CBZ / Comic Strip 16 mức xám (`684×1216`)**, chế độ độc lập **Standalone `Z-Hub` E-Ink Gateway** (`/api/eink/*`, `/api/gdrive/*`), tương thích đẩy file LAN từ **`Z-Truyen` (`shelf_server` HTTP 80 / WS 81 + `KOSync`)**, và trợ lý đọc hiểu **BYOK Gemini / Groq** qua phím `BOOT/AI`.

---

## 2. User (Người dùng mục tiêu)

- **Người dùng thiết bị Metalio E-Ink 4 Plus** cần một firmware tiếng Việt hoàn chỉnh cho đọc EPUB/TXT, đọc truyện tranh CBZ/web, nghe sách nói giọng tự nhiên (cả online lẫn offline trên máy bay), và tải sách Google Drive / web truyện trực tiếp.
- **Chủ sở hữu & nhà phát triển dùng macOS Apple Silicon (M4)** cần quy trình cài đặt **không phụ thuộc Windows** (ưu tiên Zero-USB qua SD/Wi-Fi OTA, có phương án USB dự phòng tương thích Mac M4) và bộ mô phỏng `sim/dpReader-sim` để kiểm thử trước khi nạp lên máy thật.

---

## 3. Why now (Vì sao làm ngay lúc này)

- Nhánh `firmware/zonhand-os/` đã được tách từ `dpReader31` (`1.2.1-vn`, dung lượng `~4.01 MiB`), còn dư `~1 MiB` trong khe `ota_0` / `ota_1` (`5 MiB`) — đủ để tích hợp tinh hoa của 5 firmware tham chiếu ngay mà không phá vỡ bảng phân vùng đang chạy trên máy người dùng.
- Báo cáo benchmark (`docs/FIRMWARE_BENCHMARK_AND_ZONHAND_SPEC.md`) và chuẩn giao diện (`docs/Z_ECOSYSTEM_UIUX_MASTER_SPEC.md`) đã xác minh đầy đủ phần cứng ESP32-S31, pinout `BH1098G` / `TCA9555` / `GPIO36` và các API `Z-Truyen` / `Z-Hub`.
- Việc nạp USB trên Mac M4 thường gặp lỗi do thiếu trở CC `5.1 kΩ` / USB-C PD và mux `GPIO36`, nên cần chốt giải pháp **Zero-USB OTA** + tài liệu/script chẩn đoán Mac M4 ngay từ v1.0.

---

## 4. Success Criteria (Tiêu chí thành công)

1. **Build & Invariant `< 5 MiB`:** Firmware ESP32-S31 biên dịch sạch bằng ESP-IDF v6.1, dung lượng `zOnhand_metalio47_firmware.bin` `< 5,242,880` bytes, `esp_app_desc_t.project_name == "Kiikoread_Metalio_S31"`, `version == "2.0.0-zn"`.
2. **Zero-USB Upgrade + Rollback:** Thiết bị đang chạy `dpReader31` cài được `zOnhand OS v1.0` qua thẻ SD (chạm 2 lần `.bin` trong mục Tệp) hoặc Wi-Fi (`http://dpreader.local`), giữ nguyên NVS/VCOM/sách, và tự động rollback về khe cũ nếu bản mới không gọi xác nhận `pico_ota_confirm_running()`.
3. **Simulator-First Gates:** Toàn bộ tính năng UI Zen, 11 nấc contrast, lịch đèn nền RTC, TTS/Audio pipeline + `.sync.json` + Lock-screen caption, CBZ reader, và `Z-Hub`/`Z-Truyen` bridge vượt qua bộ kiểm thử tự động trong `sim/dpReader-sim`.
4. **Mac M4 Self-Service:** Tài liệu `docs/MAC_M4_USB_FLASH_GUIDE.md` và script `scripts/diagnose_mac_usb.sh` chạy sạch trên macOS, phát hiện chính xác cổng USB/esptool/browser và hướng dẫn nạp thành công không cần Windows.

---

## 5. Hard Constraints (Ràng buộc bất biến)

- **Partition Table Invariant:** Giữ nguyên 100% bố cục `partitions_metalio.csv` của `dpReader31` (`ota_0 = 0x500000` tại `0x10000`, `ota_1 = 0x500000` tại `0x510000`, `storage = 0x5e0000` tại `0xa10000`).
- **Hardware Envelope ESP32-S31:** Flash `DIO` `80 MHz`, Octal PSRAM `200 MHz`, CPU `320 MHz`, `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`; mọi audio qua `I2S0` Slave `16 kHz`; `vtts` vector PIE chạy trên **Core 1**.
- **Read-only `vendor/`:** Không chỉnh sửa bất kỳ file nào trong `vendor/dpReader31/` và `vendor/cloudzao/`.
- **Bản quyền sạch:** Chỉ tích hợp thư viện tương thích Apache-2.0 / MIT / CC0-1.0 (`vtts`, `MetalioBtModule`, `sonic`, `minimp3`); không đưa mã GPL lây nhiễm (`faad2`, `wolfSSL`) vào firmware.
- **Zero-PII & Zero-Secret:** Tuyệt đối không hardcode API key, token, hay đường dẫn tuyệt đối đặc thù máy dev vào mã nguồn, spec hoặc script.

---

## 6. Out of Scope (Ngoài phạm vi v1.0)

- Chia lại phân vùng Flash (`> 5 MiB` OTA hoặc xóa phân vùng `storage` FAT) — bị loại khỏi v1.0 để bảo toàn khả năng nâng cấp Zero-USB từ `dpReader31`.
- Chạy JS engine trên thiết bị (`QuickJS`), chạy mô hình AI/TTS neural nặng (ONNX/`VieNeu`) trực tiếp trên ESP32-S31, hoặc thu âm micro / trợ lý giọng nói 2 chiều kiểu Dizi AI.
- Giải mã AAC/M4B trực tiếp bằng `faad2` GPL trên thiết bị (v1.0 phát MP3/WAV/VTTS; file M4B được `Z-Truyen` / `Z-Hub` chuyển sang MP3 + `.sync.json`).
- Công cụ flash độc quyền chỉ chạy trên Windows hoặc yêu cầu mã mở khóa máy chủ đóng.
