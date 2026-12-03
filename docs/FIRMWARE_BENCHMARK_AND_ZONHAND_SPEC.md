# Báo Cáo Nghiên Cứu Firmware Metalio E-Ink 4 Plus & Đặc Tả Kiến Trúc `zOnhand OS`

> **Phiên bản:** `v1.0-draft` (`2026-12-04`)  
> **Đối tượng phần cứng:** Metalio E-INK 4 Plus (4.7", `684×1216`, ESP32-S31 RISC-V, 16 MB Flash, 16 MB Octal PSRAM)  
> **Nguồn bằng chứng:** Phân tích tĩnh `craft-anything` (Deep Mode), mã nguồn mở đối chiếu (`vendor/dpReader31`, `vendor/cloudzao`, `crosspoint-reader`, `hva-org/echopoint`), đồ thị tri thức `Z-Truyen` (`graphify-out/graph.json`, `8,722` nodes / `325` communities) và chuẩn `Z_ECOSYSTEM_UIUX_MASTER_SPEC.md`.

---

## 1. Ground Truth Phần Cứng & Giới Hạn Vật Lý Metalio E-Ink 4 Plus

Trích xuất xác thực từ `vendor/cloudzao/main/boards/metalio-e-ink4-plus/config.h` và `vendor/dpReader31/components/metalio_hw/`:

| Thành phần | Thông số thật (Verified) | Tác động kiến trúc `zOnhand OS` |
|---|---|---|
| **MCU & Bộ nhớ** | **ESP32-S31** RISC-V dual-core (320 MHz), **16 MB Flash** (`DIO` 80 MHz), **16 MB Octal PSRAM** (200 MHz). Lưu ý: trên S31 chỉ **Core 1** có đơn vị vector PIE. | Không chạy được JS engine nặng (`QuickJS`/Cloudflare bypass), không chạy mô hình ONNX `VieNeu` (~10–100 MB). Rất phù hợp chạy **C/C++ native + `vtts` C99 (~13 MB trên SD)** và streaming HTTP/WS. |
| **Màn hình EPD** | **ED047TC2 / E0470A14-AF** 4.7", `684×1216` portrait, parallel 8-bit (`EPDiy` + PMIC `TPS65185` I2C `0x68`, VCOM đọc từ PMU). | `~416 KB` cho 1 framebuffer 4bpp (16 mức xám); bộ ba `front + back + diff` của `epdiy` chiếm `~1.59 MB` PSRAM. Hỗ trợ **GC16 / GL16 / DU / Continuous DU**. |
| **Cảm ứng & Phím** | `FT6336U`/`CST836U` (I2C `0x38`, INT `GPIO5`, RST `TCA P12`). **4 nút thật**: `BOOT` (`GPIO61`), `VOL+` (`TCA P10`), `VOL-` (`TCA P11`), `POWER` (`TCA P17`). `TCA P13` = xung tắt máy (OUTPUT). **3 virtual keys** ngoài màn (`Y=1600, X=100/200/300` = Home/Prev/Next). | Mọi UI/Reader bắt buộc tương thích **song song chạm + phím cứng**: `VOL+`/`VOL-` lật trang khi đọc & chỉnh âm lượng khi ở Audio; phím `AI`/`BOOT` gọi Quick Menu hoặc Play/Pause TTS. |
| **Âm thanh & Bluetooth** | **BH1098G** qua UART (`TX=39, RX=38` @ 115200 bps) + **I2S Slave** (`BCLK=42, WS=43, DOUT=44, DIN=45`, clock **cố định 16 kHz** do BH1098G cấp) + Amp loa **NS4150B** (`TCA P04 PA_EN`, `TCA P14 BT_PA_PWR`). | **Lợi thế lớn:** BH1098G xử lý A2DP Classic **ngoài chip** nên không đốt Internal SRAM của ESP32-S31. Ngược lại, mọi audio (22.05/24/44.1/48 kHz) **phải LPF 6.5 kHz + resample về 16 kHz mono** trước khi đẩy I2S. |
| **Đèn nền & Cảm biến** | Frontlight 2 kênh Cool/Warm (`GPIO6`/`7`, PWM 20 kHz), `SC7A20H` (gia tốc `0x19`), `PCF8563` RTC (`0x51`), `BQ27220` pin (`0x55`), microSD SDMMC 4-bit (`GPIO20-25`). | Đủ phần cứng cho tự động đổi nhiệt màu đèn nền theo giờ thực, xoay màn hình, và sleep tiết kiệm pin (`s31_sleep`). |

---

## 2. Phân Tích Chuyên Sâu 5 Firmware Tham Chiếu (+ EchoPoint) Qua `craft-anything`

> Quy ước độ tin cậy theo chuẩn `craft-anything`: **Observed** (đọc trực tiếp từ bytes/chuỗi/source kèm `ev_...`), **Derived** (suy diễn tất định từ kích thước/bảng phân vùng), **Inferred** (đánh giá kỹ thuật).

### 2.1. `dpReader31` (`Kiikoread_Metalio_S31` `1.2.1-vn`) — *Nền tảng ESP-IDF S31 tối ưu nhất*
- **Observed:**
  - Header `esp_app_desc_t`: `project_name = Kiikoread_Metalio_S31`, `version = 1.2.1-vn`, `idf_ver = v6.1`, build `Oct 30 2026 16:24:39`, size **`4,205,504 B` (~4.01 MB)** (`ev_6038191d...`, `ev_cdc2c9bc...`).
  - `firmware_regions_list`: 1 `pem-certificate` (`0x33fe8`), 1 `zlib` (`0xe2231`) (`ev_453f76d3...`).
  - Bảng phân vùng `partitions_metalio.csv`: `ota_0`/`ota_1` mỗi khe `5 MB` (`0x500000`), `storage` FAT `5.875 MB` (`0xa10000`).
  - Stack & tính năng (`vendor/dpReader31/`): ESP-IDF v6.1 RISC-V thuần; giao diện `app_desc_t` module hóa sạch (`app_registry.c`); `epdiy` `684×1216` (`ev_d56a1dc3...`), `GL48`/`GL37`/`rd_gc16`/`continuous_du`; `s31_sleep` (light/deep sleep thật trên S31); **ngắt dòng tiếng Việt đúng âm tiết**; OPDS (`ev_87b5e546...` `sach.vreader.cloud:8443/opds`), KOSync `partialMD5`, Web Portal + Wi-Fi Transfer, BLE Page Turner, OTA (`ev_f2ed5523...`).
  - Âm thanh/TTS: Chỉ có driver HAL `I2S0`/`I2S1` cơ bản; **chưa có** TTS, Audiobook hay driver `BH1098G`.
  - Đã có sẵn **macOS SDL2 Simulator** (`sim/dpReader-sim/`) biên dịch trực tiếp source `main/`.
- **Derived:** Kích thước `4.01 MB` nhỏ hơn 25–42% so với các bản Arduino/FreeInk và còn dư `~1 MB` trong mỗi slot OTA `5 MB` để tích hợp thêm TTS/CBZ/WebDAV.
- **Inferred:** Nền tảng BSP S31 chín muồi nhất (điện áp VCOM/TPS65185, light-sleep, bootloader `DIO` 80 MHz, quản lý PSRAM `16 MB` bằng Kconfig thuần).

### 2.2. `CrossPink` (`crosspink` `9.12.8`) — *Tham chiếu TTS & Audiobook toàn diện nhất*
- **Observed:**
  - Header `esp_app_desc_t`: `project_name = crosspink`, `version = 9.12.8`, `idf_ver = v6.1-803-g94639ab7251`, build `Dec 3 2026 12:39:10`, size **`7,305,168 B` (~6.97 MB)** (`ev_1f80baa9...`, `ev_c90f1699...`).
  - `firmware_regions_list`: 5 khối `gzip` (`0x209da4..0x21c8a8`), 10 PEM crypto blocks (`0x640c..0x6678`) (`ev_494a2be0...`).
  - Stack: `framework-arduinoespressif32` + `FreeInk` + PlatformIO (`nimble-s31-compat`, `EpdiyS31`) (`ev_eb0cfc53...`, `ev_166232fc...`).
  - **Hệ sinh thái TTS 3 lớp rất thông minh:**
    1. **Offline trên máy (`VTTS`):** `vtts_par` (`ev_6faae2d6...`), `/voices/vtts-vien-nuen-s-v0.13.q8.vtts` (`ev_101a762c...`), `lex_en.bin` — tải gói giọng qua WebUSB `crosspink.pages.dev/voices/`.
    2. **Cloud AI/TTS:** Gemini (`generativelanguage.googleapis.com/v1beta/interactions`, `ev_a4008296...`), OpenAI (`tts-1`, `tts-1-hd`, `gpt-4o-mini-tts`), Anthropic (`claude-haiku-4-5`).
    3. **Browser Audiobook Studio (`crosspink.pages.dev/audiobook/`):** Chạy **VieNeu Turbo ngay trên trình duyệt máy tính**, tạo MP3 từng chương + **mốc đồng bộ câu** để chép vào `/audiobooks/` trên thẻ SD giúp máy đọc tự lật trang theo audio!
  - Audio & BT: `AudiobookPlayer` (`.mp3`/`.m4b`/`.m4a`/`.wav`, `ev_4df3db7d...`), `BH1098G` UART AT (`AT+RX=2`, `AT+TX=1`, `AT+MODE=1`, `AT+MODE=2`, `AT+CONNECT=%s`, `ev_25db991b...`), nhớ riêng âm lượng loa/tai nghe & tốc độ đọc (`speedTenths`).
  - *(Lưu ý kiểm chứng file local `fw metalio/Crosspink pixel.bin`: `craft-anything` bác bỏ giả thuyết `hyp_2` — đây thực chất là bản dump 16 MB full-flash của **`linkui` `9bc65002-dirty`** [CrossLink Pixel] chứa phân vùng đơn `ota_0` `5 MB` + `assets` `ASET` `7 MB` + `storage` `TGFC` `3.88 MB` và NVS cũ của CloudZao `ev_da685e72...`, `ev_8a6438eb...`, `ev_36f1a41c...`.)*
- **Derived:** Binary `6.97 MB` vượt ngưỡng `5 MB`, bắt buộc repartition qua cáp USB (`-install.bin`) với slot OTA ~7.5–8 MB (`fnd_5`).
- **Unknown (`unk_1a8d4dd0fe89b952`):** Symbol tên thư viện codec cụ thể (`minimp3` vs `helix` vs `faad2`) bị strip trong bản release.

### 2.3. `DuoReader` (`2.0.3`) — *Tham chiếu UX Nghe Sách & Trợ Lý Giọng Nói*
- **Observed (từ cổng công khai `duoreader.pages.dev` & `manifest.json`):**
  - Layout 5 phần trên `ESP32-S31` 16 MB: `bootloader.bin` (`0x2000`), `partition-table.bin` (`0x8000`), `ota-data.bin` (`0xD000`), `resources.bin` (`0x80000`, `120,278 B`), `duoreader-app.bin` (`0xF0000`, **`6,666,704 B` ~6.36 MB**).
  - Tính năng công bố: **TTS offline không cần mạng** (gói giọng ~13 MB trên thẻ nhớ, đọc Việt + xen Anh, 2 cỡ nhanh/hay, 4 tông giọng, tốc độ `0.7×–2.0×`), loa ngoài hoặc tai nghe Bluetooth, **màn hình khóa hiển thị sách & câu đang đọc**, trợ lý giọng nói **Dizi AI** (mặt robot đổi biểu cảm, tìm sách trên Google Drive cá nhân & Project Gutenberg bằng giọng nói, từ điển, ghi chú giọng nói).
- **Unknown (`unk_533836a71982bb80` — Critical):** Tệp `duoreader-app.bin` bị khóa sau cổng `api/unlock` (`x-duoreader-token`). Không vượt kiểm soát truy cập nên chưa thể kiểm tra `esp_app_desc_t` và mã nhị phân bên trong.
- **Inferred:** Qua liên kết công khai tới `tuanpmt/vtts` và `hva-org/echopoint` trên trang chủ cùng mô tả gói giọng ~13 MB, nhiều khả năng DuoReader dùng nhân `vtts` làm lõi TTS offline kết hợp tầng AI voice/Google Drive backend riêng.

### 2.4. `Tenor Reader` (`tenor-reader` `1.0.12`) — *Chuẩn Mực UI 16 Mức Xám & Công Cụ Đọc Sâu*
- **Observed:**
  - Header `esp_app_desc_t`: `project_name = tenor-reader`, `version = 1.0.12`, `idf_ver = v6.1-803-g94639ab7251`, size **`5,694,784 B` (~5.43 MB)** (`ev_156a7489...`).
  - `firmware_regions_list`: 1 khối `lzma` (`0x116219`), 9 PEM certs (`ev_8fb58767...`).
  - Bảng phân vùng `tenor_1.0.12_partitions.bin`: Dual OTA khổng lồ **`ota_0` = `7.875 MB` + `ota_1` = `7.875 MB`**, không có phân vùng `storage` FAT (`ev_0584e11c...`).
  - Stack & tính năng (`ev_3857bf85...`, `ev_03d8b1eb...`, `ev_10aa3cd0...`, `ev_6c261287...`): Arduino-ESP32 + FreeInk (`BoardMetalioPlus`), **16 mức xám đầy đủ (`ED047TC2, 16 grays`)**, **chỉnh tương phản chữ 11 nấc** & đặt font/cỡ chữ/lề/giãn dòng riêng cho từng cuốn, đọc `EPUB`/`TXT`/`MD`, tìm sách không dấu, Bộ sưu tập & gom bộ sách, **StarDict + Wikipedia**, trích dẫn/bookmark, Wi-Fi/Calibre/WebDAV/OPDS, `KOSync` (`kosync.tenor.vn`), thống kê phút đọc/mục tiêu/thành tích, **đèn ấm/lạnh tự đổi theo giờ**, BLE remote.
  - Không quan sát thấy chuỗi `vtts`, `BH1098`, hay `Audiobook` trong `1.0.12`.
- **Derived:** Đánh đổi phân vùng lưu trữ nội bộ để lấy dual OTA 7.875 MB rất an toàn cho mở rộng tính năng tương lai; toàn bộ sách/từ điển/font đặt trên thẻ microSD.

### 2.5. `CrossPoint Reader` (`feat-metalio-eink4plus`) & `EchoPoint` (`hva-org/echopoint`) — *Kho Mã Nguồn Mở Tái Sử Dụng*
- **Observed (`CrossPoint feat-metalio-eink4plus`):**
  - PlatformIO + Arduino-ESP32 `4.0.0-RC1` (`pioarduino 61.04.00-RC1`), dùng cờ `qio_opi` (rủi ro nếu flash mạch máy yêu cầu `DIO`), phải dùng `--wrap=nimble_mem_*` (`S31NimbleMemory.cpp`) + `trim_tinyusb.py` để ép NimBLE/TinyUSB vào PSRAM, và phải giới hạn Wi-Fi TX ≤ 15 dBm để tránh rớt AP.
  - Có sẵn: EPUB 2/3, XTC/XTCH, TXT, BMP, **StarDict**, **WebDAV**, **Calibre**, OPDS, KOSync, Highlights/Clippings, `kGrayUiLevels` 16-gray tuning.
  - **Khoảng trống chí mạng trên S31:** `Free-Ink/freeink-sdk` gán cứng `NO_AUDIO` (`FREEINK_CAP_AUDIO=0`) và chưa hỗ trợ Light Sleep (`FREEINK_FRONTLIGHT_LS` off).
- **Observed (`EchoPoint`, GPL-3.0):**
  - Chỉ build cho **ESP32-S3** (`metalio_eink4`), **chưa có target ESP32-S31 (`metalio_eink4_plus`)**.
  - Tuy nhiên chứa các thư viện mã nguồn mở cực kỳ giá trị:
    - `lib/vtts` (**Apache-2.0**, C99 no-malloc): arena `1.3–1.7 MB` PSRAM + `39,968 B` runtime PSRAM + `lex_en.bin` MMU mmap. Lưu ý `vtts_par_freertos.c` chỉ ra trên S31 chỉ **Core 1** có PIE vector; hiện EchoPoint mới có `vtts_port_s3.c` (Xtensa), chưa có `vtts_port_s31.c`.
    - `lib/MetalioBtModule` (**MIT**): giao thức UART AT chuẩn cho BH1098G (`700ms` settle, `2000ms` mode gap, chống double `AT+PP=1`).
    - `lib/Audiobook` + `sonic` (**Apache-2.0**) + `minimp3` (**CC0-1.0**) + `faad2` (**GPL-2.0+**): `PcmPipeline` chuyển 22.05/44.1/48 kHz -> LPF 6.5 kHz -> Sonic resample về **16 kHz** + chỉnh tốc độ `0.75×–2.0×` giữ nguyên cao độ.

---

## 3. Ma Trận So Sánh Tổng Hợp (14 Tiêu Chí)

| Tiêu chí | `dpReader31` (`1.2.1-vn`) | `CrossPink` (`9.12.8`) | `DuoReader` (`2.0.3`) | `Tenor Reader` (`1.0.12`) | `CrossPoint` (`S31`) + `EchoPoint` (`S3`) |
|---|---|---|---|---|---|
| **1. SDK & Toolchain** | ESP-IDF v6.1 thuần (C) | Arduino + FreeInk (PIO) | Đóng (cổng WebFlash) | Arduino + FreeInk (PIO) | Arduino 4.0 RC1 + FreeInk (PIO) |
| **2. Hỗ trợ ESP32-S31** | **Hoàn chỉnh (DIO, Sleep)** | Tốt (S31 EpdiyS31) | Tốt (S31) | Tốt (BoardMetalioPlus) | CrossPoint: chưa Audio/LS; EchoPoint: **chỉ S3** |
| **3. Dung lượng App** | **~4.01 MB** (gọn nhất) | ~6.97 MB | ~6.36 MB (+120KB res) | ~5.43 MB | ~5.5–7.0 MB |
| **4. Layout OTA** | Dual 5 MB + 5.88 MB FAT | Cần OTA ≥7.5 MB | App ở `0xF0000` | Dual 7.88 MB (no FAT) | Dual 6.25 MB + 3.38 MB |
| **5. Định dạng sách** | EPUB, TXT | EPUB, TXT, XTC, BMP | EPUB, TXT | EPUB, TXT, MD | EPUB, TXT, XTC/XTCH, BMP |
| **6. Truyện tranh (CBZ)** | Chưa | Chưa (chỉ ảnh EPUB/BMP) | Chưa | Chưa | Chưa |
| **7. Đồ họa E-Ink** | GL48/GL37, 16-gray ảnh | GL16/GC16, gray16 strip | Chữ nét E-ink + bìa | **16-gray chuẩn + 11 nấc contrast** | `gray16` cover + 4-tone text |
| **8. Tiếng Việt UX/Wrap** | **Rất tốt (100% VN + word-wrap)** | Tốt (Song ngữ VN/EN) | Tốt (VN/EN) | **Rất tốt (tìm không dấu + bộ sưu tập)** | Cơ bản (i18n) |
| **9. TTS Offline** | Không | **Có (`vtts` SD `/voices/`)** | **Có (`vtts` ~13MB, 4 tông, lock caption)** | Không | EchoPoint có `vtts` (chưa port S31) |
| **10. TTS Tự nhiên / Studio** | Không | **Cloud TTS + Browser VieNeu Studio** | Dizi AI Voice (online) | Không | Không (chỉ đọc MP3/M4B) |
| **11. Bluetooth Audio (BH1098G)** | Không (chỉ BLE page-turn) | **Có (Loa + BT A2DP)** | **Có (Loa + BT A2DP)** | Không (chỉ BLE remote) | EchoPoint có (`MetalioBtModule` trên S3) |
| **12. AI Assistant** | Quick Menu nút AI | Gemini / OpenAI / Claude | **Dizi AI (voice + Drive + robot UI)** | Không | Không |
| **13. Network & Cloud** | OPDS, KOSync, Wi-Fi Web | OPDS, KOSync, Calibre, WS | Drive search (qua Dizi) | **OPDS, WebDAV, Calibre, KOSync, Wiki** | OPDS, WebDAV, Calibre, KOSync |
| **14. Simulator / License** | **Có (`sim/dpReader-sim`) / Apache-2.0** | Đóng / fork CrossPoint | Đóng (cần unlock code) | Đóng | Không S31 Sim / GPL-3.0 (EchoPoint) |

---

## 4. Chắt Lọc "Tinh Hoa" Từ 5 FW & Đồ Thị Tri Thức `Z-Truyen`

### 4.1. Tinh hoa giữ lại từ 5 Firmware
1. **Từ `dpReader31`:** Lõi BSP ESP-IDF v6.1 S31 (`DIO80`, `s31_sleep`, `epdiy` GL48/GL37, `sim/dpReader-sim`), tách âm tiết tiếng Việt, cache trang/bìa giới hạn PSRAM, quy trình cập nhật `.bin` 2-chạm trong Quản lý tệp.
2. **Từ `CrossPink`:** Mô hình TTS kép (vừa có `vtts` offline trên thẻ vừa có Studio tạo `.mp3` + mốc đồng bộ `.sync` từ **VieNeu Turbo**), lưu volume riêng cho Loa vs Tai nghe BT, tự động nhớ vị trí & gạch chân câu đang đọc.
3. **Từ `DuoReader`:** UX "Nghe bằng tai — Màn hình khóa hiển thị câu đang đọc", chọn nhanh tốc độ `0.7×–2.0×` và tông giọng ngay ở thanh chân trang, tra/tìm sách Google Drive rảnh tay.
4. **Từ `Tenor Reader`:** **11 nấc chỉnh tương phản chữ**, cài đặt hiển thị riêng từng cuốn, 16 mức xám cho bìa/minh họa, bộ sưu tập/gom bộ sách, tìm kiếm không dấu, từ điển StarDict, thống kê đọc theo ngày, **đèn ấm/lạnh tự đổi theo giờ**.
5. **Từ `CrossPoint + EchoPoint`:** Các module mã nguồn mở có thể tái sử dụng ngay (`vtts` Apache-2.0, `MetalioBtModule` MIT, `sonic` Apache-2.0, `minimp3` CC0-1.0, `BtModuleProtocol.h`), hỗ trợ `WebDAV` & `XTC/XTCH`.

### 4.2. Tinh hoa đưa từ `Z-Truyen` (`graphify`: 8,722 nodes, 325 communities) sang `zOnhand OS`
- **35+ Nguồn Truyện Chữ & Truyện Tranh (`SourceManager` + `ExtensionManager` + `CommunityPluginSource`):** 29 nguồn native (14 truyện chữ + 15 truyện tranh) + plugin JS chạy trên app/edge, không thể chạy trực tiếp trên ESP32-S31 nhưng có thể xuất qua **API E-Ink JSON gọn nhẹ** (`GET /api/eink/sources|books|book|chapter|comic/chapter|comic/strip`).
- **Google Drive & Anti-Quota Bypass (`PublicDriveParser` + `cloudflare/worker.js`):** Dùng lại trực tiếp `/api/gdrive/folder` và `/api/gdrive/download` (đã xử lý cookie file >25MB, chặn MIME độc hại, kiểm tra magic bytes `PK\x03\x04`/`%PDF`/`BOOKMOBI`) để tải sách thẳng về `/sdcard/books` với buffer RAM chỉ 4–8 KB.
- **VieNeu v3 Nano/Turbo + `TtsTextNormalizer` + `SentenceTokenizer`:** Chuẩn hóa chữ viết tắt/số La Mã tiếng Việt và tách câu trên host/gateway; truyền về ESP32 dạng stream MP3 24 kHz mono hoặc gói offline `.mp3` + `.sync.json`.
- **Đồng bộ hệ sinh thái (`shelf_server.dart` + `MdsPushHub` + `KoSyncManager`):** Giữ tương thích 100% **WS Port `81` (`START/READY/DONE/FINISH`)** + **HTTP Port `80` (`/upload`, `/api/settings`, `/sleep.bmp`)** và `/kosync` để điện thoại/Mac chạy `Z-Truyen` đẩy sách, ảnh bìa 684×1216 dither (`DitheringEngine` + `BmpEncoder`), và đồng bộ tiến độ 1 chạm.
- **UI DNA (`Z_ECOSYSTEM_UIUX_MASTER_SPEC.md`):** Chế độ `Pure 1-Bit / 16-Gray E-Ink`: nền `#FFFFFF`, chữ `#000000`, bo góc squircle chuẩn Z, **0 bóng mờ, 0 blur, 0 animation trôi nổi tốn pin**, font `Be Vietnam Pro` + `Fraunces` (no italic) + `Courier Prime` (`tabular-nums`), bố cục **Khấc 1 Hero 70/30 Đọc tiếp** + **Khấc 2 Kệ tuyển chọn** + **Khấc 3 Lưới thư viện 3×3**, touch target `>= 44×44` kèm flash feedback `80–120ms`.

---

## 5. Đề Xuất Giải Pháp Kiến Trúc `zOnhand OS`

### 5.1. Chọn Nền Tảng Gốc: Khuyến Nghị **Option A (Fork `dpReader31` — ESP-IDF v6.1)**

| Tiêu chí quyết định | Option A: Fork `dpReader31` (Khuyến nghị) | Option B: Fork `CrossPoint + EchoPoint` |
|---|---|---|
| **Tính ổn định S31** | **Thắng tuyệt đối:** Boot `DIO`, `s31_sleep`, 16-gray `GL48/GL37`, PSRAM Kconfig chuẩn không hack `--wrap`. | CrossPoint S31 **chưa có Audio & chưa có Light Sleep**; EchoPoint chưa hỗ trợ S31. |
| **Tốc độ phát triển & Test** | **Có sẵn `sim/dpReader-sim` trên macOS**, chạy UI/cảm ứng/E-Ink physics ngay lập tức bằng `app_desc_t` plugin. | Không có simulator giao diện cho Metalio Plus 4.7; phải flash máy thật liên tục. |
| **TTS & Audio** | Port sạch `vtts` (Apache-2.0) + `sonic` + `minimp3` + `MetalioBtModule` + driver I2S Slave của `cloudzao`. | Vẫn phải tự viết `HalAudio` cho `freeink-sdk` S31 và giải quyết xung đột 2 nhánh SDK cũ/mới. |
| **Bản quyền** | **Giữ nguyên Apache-2.0** toàn hệ thống (tránh `faad2`/`wolfSSL` GPL). | Bị kéo sang **GPL-3.0** (bắt buộc công khai toàn bộ mã nguồn mỗi lần phân phối). |

> **Điều chỉnh bảng phân vùng khuyến nghị cho `zOnhand OS` (16 MB Flash):** Nâng `ota_0`/`ota_1` lên **`6 MB` mỗi slot** (`0x600000`) + giữ `storage` FAT ~`3 MB` + phân vùng **`tts_lex` (`1 MB`)** để mmap `lex_en.bin` — vừa đủ chỗ cho toàn bộ reader + `vtts` + CBZ + WebDAV + HTTP client mà vẫn giữ Dual-OTA rollback an toàn.

### 5.2. Kiến Trúc TTS 3 Tầng (Đảm Bảo Tự Nhiên & Không Ngốn Pin/RAM)
1. **Tầng 1 — Offline 100% (`vtts` C99 trên máy):** Gói giọng ~13 MB trong `/sdcard/voices/`, nạp vào `1.3–1.7 MB` PSRAM arena, phát qua loa (`NS4150B`) hoặc tai nghe BT (`BH1098G` A2DP) ở `16 kHz` thông qua LPF 6.5 kHz + `Sonic` (`0.7×–2.0×`). Kèm **Live Lock-screen Caption**. *(Lưu ý kỹ thuật: cần viết/port kernel vector PIE `vtts_port_s31.c` ghim trên Core 1 để tránh fallback scalar chậm.)*
2. **Tầng 2 — Online Giọng Tự Nhiên (`Z-Hub` / `Z-Truyen` LAN Stream):** Khi có Wi-Fi, gửi từng đoạn văn bản (đã chuẩn hóa bởi `TtsTextNormalizer`) tới `Z-Truyen` trong mạng LAN (`VieNeu v3 Turbo`) hoặc `Z-Hub`/Edge Neural để nhận luồng **MP3 24 kHz mono** -> `minimp3` -> `Sonic` -> I2S `16 kHz`. Giọng tự nhiên như người thật, tốn < `0.5 MB` PSRAM.
3. **Tầng 3 — Offline Studio Audiobook + Sync (`Z-Truyen` Exporter):** `Z-Truyen` trên điện thoại/Mac tổng hợp sẵn cả chương bằng `VieNeu v3 Turbo`, đóng gói `ch_XXXX.mp3` + `ch_XXXX.sync.json` và đẩy qua Wi-Fi/WS Port 81 vào `/sdcard/audiobooks/`. Đi máy bay/offline vẫn nghe giọng `VieNeu` siêu tự nhiên, màn hình tự gạch chân câu & tự lật trang đúng từng mili-giây.

### 5.3. Kiến Trúc Kết Nối Truyện Chữ, Truyện Tranh & Google Drive (Hybrid)
- **Chế độ Độc lập qua Wi-Fi (`Z-Hub E-Ink Gateway` tại `hub.zit.io.vn/api/eink/...`):** Mở rộng `cloudflare/worker.js` hiện có (vốn đã chạy `/api/gdrive/folder`, `/api/gdrive/download`, `/api/relay`) để xử lý parsing web truyện/Anti-Cloudflare và resize/dither ảnh truyện tranh thành các dải ảnh **rộng đúng `684px`, `4-bit` 16 mức xám (hoặc 1-bit Atkinson)** trước khi gửi về ESP32. Thiết bị không bao giờ phải tải trang HTML nặng hay giải mã WebP khổng lồ.
- **Chế độ Đồng hành cùng App `Z-Truyen` Mobile/Mac (LAN `shelf_server` + `MdsPushHub`):** Chạy chung Wi-Fi để duyệt 29+ nguồn truyện chữ/tranh, tải batch 50 chương thành EPUB/CBZ-strip, đồng bộ KOSync và đẩy màn hình chờ `sleep.bmp` qua WS Port 81 / HTTP Port 80.
- **Trình Đọc Truyện Tranh (`.cbz`):** Streaming từng entry ảnh trong ZIP (`zip_reader.c`), giải mã theo dải `684×1216` trên PSRAM với lookahead 1 trang kế tiếp và làm tươi GC16/GL16 chống bóng ma.

### 5.4. Lộ Trình Đề Xuất (Simulator-First trong `sim/dpReader-sim`)
- **Pha A (Nền móng `zOnhand OS` & UI DNA):** Fork `dpReader31` thành nhánh firmware riêng trong `zOnhand` (giữ `vendor/` sạch), áp dụng `Z-Ecosystem` E-Ink UI (Hero 70/30 + Kệ 3×3 + 11 nấc tương phản + đèn nền theo giờ) và thêm SDL2 Audio shim + Host Network Bridge trong `sim/dpReader-sim`.
- **Pha B (Audio & TTS 3 Tầng):** Tích hợp `BH1098G` AT + I2S Slave + `minimp3`/`sonic` (Tầng 2 & 3 trước để đạt giọng tự nhiên tức thì + kiểm thử trên Simulator), sau đó tích hợp `vtts` offline + `vtts_port_s31.c` (Tầng 1) + Lock-screen Caption.
- **Pha C (Truyện Chữ, Truyện Tranh & Google Drive):** Thêm `app_comic.c` (CBZ/strip 16-gray), `Z-Hub` E-Ink client (`/api/eink/*`, `/api/gdrive/*`), và server nhận đẩy file `MdsPushHub` Port 80/81 từ app `Z-Truyen`.

---

## 6. Những Điểm Mở Cần Chốt Qua Phỏng Vấn Người Dùng
1. **Mô hình kết nối ưu tiên:** Độc lập hoàn toàn qua Wi-Fi (`Z-Hub` Cloud Gateway), ưu tiên đi cặp cùng app `Z-Truyen` trên điện thoại, hay Hybrid cả hai?
2. **Nền tảng gốc (`dpReader31` ESP-IDF vs `CrossPoint+EchoPoint`) & Chính sách phân phối:** Firmware làm cho nhu cầu cá nhân/nội bộ zApp hay phát hành cộng đồng rộng rãi (ảnh hưởng tới lựa chọn bản quyền Apache-2.0 vs GPL-3.0 và bảng phân vùng USB)?
3. **Thứ tự ưu tiên tính năng MVP:** Tập trung Đọc + TTS tự nhiên trước, hay Truyện Tranh + Google Drive/Web trước?
4. **Tính năng trợ lý AI giọng nói (kiểu Dizi AI / Baiwen):** Có cần mic + AI voice Q&A trên Metalio Plus hay chỉ tập trung Đọc + Nghe TTS + Tải truyện?
