# Đặc Tả Kỹ Thuật `zOnhand OS v1.0`

> **Mã hiệu:** `SPEC_ZONHAND_OS_V1` · **Phiên bản mục tiêu:** `2.0.0-zn`  
> **Phần cứng:** Metalio E-Ink 4 Plus (`metalio47`, ESP32-S31 RISC-V, 16 MB Flash, 16 MB Octal PSRAM, 4.7" `684×1216` EPD)  
> **Nền tảng gốc:** `firmware/zonhand-os/` (fork từ `dpReader31`, ESP-IDF v6.1, Apache-2.0)  
> **Tham chiếu:** `docs/FIRMWARE_BENCHMARK_AND_ZONHAND_SPEC.md`, `docs/Z_ECOSYSTEM_UIUX_MASTER_SPEC.md`, `docs/intent/zonhand-os-v1.md`

---

## 1. Bao Bì Phần Cứng ESP32-S31 & Bất Biến Dual-OTA `5 MiB`

### 1.1. Cấu hình Boot, Flash & Memory (`sdkconfig.defaults` / `esp_app_desc_t`)

Mọi bản build `zOnhand OS v1.0` bắt buộc giữ nguyên cấu hình phần cứng đã xác thực cho `ESP32-S31` (`chip_id = 32`, `bootloader_offset = 0x2000`):

| Tham số | Giá trị bắt buộc | Kconfig / Trường dữ liệu |
|---|---|---|
| **SoC & Xung nhịp** | ESP32-S31 RISC-V Dual-Core, `320 MHz` | `CONFIG_IDF_TARGET="esp32s31"`, `CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_320=y` |
| **Lưu ý kiến trúc Core** | Chỉ **Core 1** có đơn vị vector PIE | Ghim các kernel SIMD/PIE (`vtts_port_s31.c`) trên Core 1 |
| **Flash** | `16 MB`, chế độ `DIO` `80 MHz` | `CONFIG_ESPTOOLPY_FLASHSIZE="16MB"`, `CONFIG_ESPTOOLPY_FLASHMODE_DIO=y`, `CONFIG_ESPTOOLPY_FLASHFREQ_80M=y` |
| **PSRAM** | `16 MB` Octal `200 MHz`, BSS mở rộng | `CONFIG_SPIRAM_MODE_OCT=y`, `CONFIG_SPIRAM_SPEED_200M=y`, `CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY=y` |
| **Project Identity** | Giữ nguyên định danh OTA `dpReader31` | `esp_app_desc_t.project_name = "Kiikoread_Metalio_S31"` |
| **Firmware Version** | Chuỗi phiên bản v1.0 | `esp_app_desc_t.version = "2.0.0-zn"` |
| **Rollback Bootloader** | Bắt buộc bật xác thực ảnh khi boot | `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y` |
| **Giới hạn kích thước App** | **`< 5 MiB` (`< 5,242,880 B`)** | Mục tiêu đóng gói `<= 4.85 MiB` để chừa biên độ an toàn |

### 1.2. Bảng Phân Vùng Bất Biến (`partitions_metalio.csv`)

Không thay đổi bảng phân vùng so với `dpReader31` để đảm bảo nâng cấp Zero-USB từ máy đang chạy `dpReader31`:

| Name | Type | SubType | Offset | Size | Mục đích |
|---|---|---|---|---|---|
| `nvs` | `data` | `nvs` | `0x9000` | `0x4000` (16 KiB) | Cấu hình, Wi-Fi, BYOK keys, lịch sử, vị trí đọc |
| `otadata` | `data` | `ota` | `0xd000` | `0x2000` (8 KiB) | Con trỏ slot `ota_0`/`ota_1` & cờ rollback |
| `phy_init` | `data` | `phy` | `0xf000` | `0x1000` (4 KiB) | Dữ liệu hiệu chuẩn RF |
| `ota_0` | `app` | `ota_0` | `0x10000` | `0x500000` (**5 MiB**) | Khe firmware chính A |
| `ota_1` | `app` | `ota_1` | `0x510000` | `0x500000` (**5 MiB**) | Khe firmware dự phòng / nâng cấp B |
| `storage` | `data` | `fat` | `0xa10000` | `0x5e0000` (5.875 MiB) | Tài nguyên nội bộ / font / fallback |
| `coredump` | `data` | `coredump` | `0xff0000` | `0x10000` (64 KiB) | Lưu vết panic để chẩn đoán |

### 1.3. Quy Trình Cài Đặt Zero-USB & Rollback Phần Cứng

1. **Tương thích `pico_ota_inspect()`:** Khi máy đang chạy `dpReader31`, bộ kiểm tra trong `ota_update.c` kiểm tra `magic == 0xE9`, `chip_id == 32`, `size <= target->size` (`5 MiB`), và `candidate.project_name` thuộc `{"Kiikoread_Metalio_S31", "dpReader", "Metalio-E-Ink4-Plus"}`. Vì `zOnhand OS` giữ `.project_name = "Kiikoread_Metalio_S31"` và `.version = "2.0.0-zn"` với dung lượng `< 5 MiB`, gói `zOnhand_metalio47_firmware.bin` hợp lệ 100% để nạp trực tiếp qua:
   - **Thẻ nhớ SD:** Chép vào `/sdcard/` (hỗ trợ chạm 2 lần bất kỳ `.bin` nào trong tab **Tệp**, hoặc đặt tên `dpReader-update.bin` / `dpReader_metalio47_firmware.bin` / `update.bin` cho mục **Cài đặt → Cập nhật hệ thống**).
   - **Wi-Fi Transfer:** Tải `.bin` lên thẻ nhớ qua cổng `http://dpreader.local` rồi chạm 2 lần trong tab **Tệp**.
2. **An toàn dữ liệu:** `pico_ota_install()` chỉ ghi vào khe OTA không hoạt động (`ota_1` nếu đang chạy `ota_0`), không chạm vào `nvs`, `storage`, `bootloader`, VCOM `TPS65185`, hay thẻ nhớ SD.
3. **Hardware Rollback:** Bootloader chuyển khe mới sang trạng thái `ESP_OTA_IMG_PENDING_VERIFY`. Chỉ sau khi hệ thống khởi tạo xong màn hình EPD, chạm và vòng lặp chính, `pico_ota_confirm_running()` gọi `esp_ota_mark_app_valid_cancel_rollback()`. Nếu crash hoặc watchdog reset trước bước này, bootloader tự động quay về bản `dpReader31` cũ ở lần khởi động kế tiếp.

### 1.4. Bản Đồ Bus & Ngoại Vi Đã Xác Thực

- **I2C Port 1 (`100 kHz`):** `SDA = GPIO0`, `SCL = GPIO1`, `TCA9555 INT = GPIO2`, `Touch INT = GPIO5`.
  - `TCA9555` (`0x20`): `VOL+` (`P10`), `VOL-` (`P11`), `TP_RST` (`P12`), `PWR_PULSE` (`P13` output tắt máy), `BT_PA_PWR` (`P14`), `NS4150B PA_EN` (`P04`), `POWER` (`P17`).
  - `FT6336U`/`CST836U` (`0x38`): Chạm `684×1216` + 3 virtual keys (`Y=1600, X=100/200/300` = Home/Prev/Next).
  - `TPS65185` (`0x68`), `PCF8563` RTC (`0x51`), `BQ27220` Fuel Gauge (`0x55`), `SC7A20H` Gia tốc (`0x19`/`0x18`), `CX25601N` Charger (`0x6b`, thanh ghi `0x1E` bits `0..2` kiểm tra VBUS cho `metalio_usb_blocks_sleep()`).
- **Nút cứng & Mux USB:** `BOOT / AI` (`GPIO61`), `USB-Serial/JTAG` (`GPIO36` điều khiển qua `metalio_ana_sw()` trong `metalio_usb.c`).
- **Frontlight & SD:** Dual PWM `20 kHz` (`GPIO6` / `GPIO7`), microSD SDMMC 4-bit (`GPIO20–25`).

---

## 2. Z-Ecosystem Editorial Zen UI, Contrast 11 Nấc & Đèn Nền Theo Giờ

### 2.1. Ngôn Ngữ Giao Diện E-Ink (`Pure 1-Bit / 16-Gray Zen`)

Tuân thủ `docs/Z_ECOSYSTEM_UIUX_MASTER_SPEC.md`:
- **Bảng màu & Hình khối:** Nền `#FFFFFF`, chữ/viền chính `#000000`, thang 16 mức xám cho bìa sách, ảnh minh họa và thẻ nhấn nhẹ (`UI_GRAY_*`); bo góc squircle chuẩn Z; **0 blur, 0 bóng mờ (`drop-shadow`), 0 animation trôi nổi**.
- **Typography:** Kết hợp `Be Vietnam Pro` (UI & danh sách tiếng Việt sắc nét), `Fraunces` không nghiêng (tiêu đề Editorial/tên sách), và `Courier Prime` (`tabular-nums` cho phần trăm đọc, thời lượng nghe, đồng hồ).
- **Bố cục Trang chủ 3 Khấc:**
  1. **Khấc 1 (Hero 70/30 — Đọc tiếp):** Thẻ sách/truyện đang đọc dở (70% chiều rộng hiển thị bìa dither 16-gray + tiến độ `%` + chương hiện tại + nút *Đọc tiếp* / *Nghe tiếp*) và 30% phím hành động nhanh (*Tiếp tục nghe*, *Z-Hub*, *Cài đặt nhanh*).
  2. **Khấc 2 (Kệ tuyển chọn / Đọc gần đây):** Dải ngang 2–3 mục sách/truyện tranh/audiobook mới thêm hoặc đang ghim.
  3. **Khấc 3 (Lưới thư viện 3×3):** Lưới bìa 3 cột, tìm kiếm tiếng Việt không dấu, phân loại (Sách / Truyện tranh / Audiobook / Tệp).
- **Tương tác & Phản hồi E-Ink:** Mọi nút chạm đạt tối thiểu `44×44` px, phản hồi đảo màu nhanh (`80–120ms` bằng `DU`/`GL16`), hỗ trợ song song chạm + phím cứng (`VOL+`/`VOL-` lật trang khi đọc, chỉnh âm lượng khi ở màn hình Audio; `AI/BOOT` mở Quick Menu hoặc Play/Pause).

### 2.2. Bảng LUT Chỉnh Tương Phản Chữ 11 Nấc (`-5..+5`)

- **Phạm vi cài đặt:** `contrast_level ∈ [-5, +5]` (mặc định `0`), hỗ trợ đặt **toàn cục** và **ghi đè riêng từng cuốn sách** (lưu trong NVS/metadata sách).
- **Cơ chế kỹ thuật:**
  - FreeType render glyph ra 4-bit grayscale (`0..15`, trong đó `0` = đen đặc, `15` = trắng nền).
  - Áp dụng hàm ánh xạ LUT `uint8_t contrast_lut[11][16]` trước khi blit vào framebuffer `4bpp` của `epdiy`:
    - `level < 0` (`-5..-1`): tăng đường cong sáng ở vùng mid-tone, giảm độ đậm nét mảnh để chữ thanh mảnh hơn trên nền sáng.
    - `level == 0`: ánh xạ tuyến tính gốc của `dpReader31`.
    - `level > 0` (`+1..+5`): kéo vùng mid-tone xuống gần `0` (đen) bằng đường cong gamma `γ < 1` + kẹp ngưỡng anti-aliasing, giúp chữ đậm và sắc cạnh hơn mà **không làm thay đổi kích thước hộp chữ (glyph advance/metrics)** nên không phải re-paginate lại trang khi đổi tương phản.
  - Bắt buộc làm mới bộ đệm trang (`shelf_guard_key_t` / `reader_page_cache`) khi `contrast_level` thay đổi.

### 2.3. Lịch Đèn Nền Ấm/Lạnh Tự Động (`PCF8563` RTC)

- **Phần cứng:** 2 kênh PWM `20 kHz` (`Cool` và `Warm` trên `GPIO6`/`GPIO7`), nguồn thời gian từ `PCF8563` (`0x51`, đọc định kỳ mỗi 60 giây hoặc khi bật màn hình).
- **Chế độ hoạt động:**
  - `Manual`: Người dùng tự kéo thanh Độ sáng (`0–100%`) và Độ ấm (`0–100%`).
  - `Auto Schedule (Theo giờ thực)`:
    - `06:00 – 17:30`: Thiên Cool (`Warm = 15%..25%`, ưu tiên độ tương phản ban ngày).
    - `17:30 – 20:00`: Chuyển tiếp tuyến tính từ Cool sang Warm mỗi phút (tránh giật độ sáng).
    - `20:00 – 06:00`: Chế độ đọc đêm Amber Warm (`Warm = 85%..100%`, giảm tối đa ánh sáng xanh).
  - Người dùng vẫn chỉnh được tổng độ sáng (`brightness_master`) mà tỷ lệ pha Cool/Warm vẫn tuân theo lịch `PCF8563`.

---

## 3. Kiến Trúc Âm Thanh `BH1098G` & TTS 3 Tầng + Studio Offline

### 3.1. Lớp Phần Cứng Âm Thanh & Quản Lý Nguồn Chậm (Lazy Init)

| Thành phần | Giao tiếp / Chân | Hợp đồng vận hành |
|---|---|---|
| **Bluetooth A2DP (`BH1098G`)** | UART `TX=GPIO39, RX=GPIO38` @ `115200 bps` | Port sạch giao thức AT từ `MetalioBtModule` (MIT): `AT+RX=2`, `AT+TX=1`, `AT+MODE=1/2`, `AT+CONNECT=%s`. Tuân thủ `700ms` settle sau lệnh nguồn, `2000ms` khoảng nghỉ đổi mode, chặn gửi lặp `AT+PP=1`. |
| **I2S Audio Bus (`I2S0`)** | **I2S0 Slave**, `BCLK=42, WS=43, DOUT=44, DIN=45` | `BH1098G` làm Master cấp clock **cố định `16 kHz`**. ESP32-S31 chạy I2S0 Slave xuất `16-bit PCM` (mono nhân đôi hoặc stereo tùy slot). |
| **Khuếch đại & Cấp nguồn** | `NS4150B` (`TCA P04 PA_EN`), `BT_PA_PWR` (`TCA P14`) | **Lazy Init:** Khi chỉ đọc sách im lặng, giữ `BT_PA_PWR=0` và `PA_EN=0` (tiêu thụ `0 mA`). Chỉ bật `BT_PA_PWR` khi người dùng phát audio hoặc mở cài đặt Bluetooth; tắt tự động sau `30s` tạm dừng không hoạt động. |
| **Âm lượng độc lập** | NVS keys riêng cho Loa vs BT | Ghi nhớ tách biệt `vol_speaker` và `vol_bt` cùng `speed_tenths` (`7..20`, tương ứng `0.7×–2.0×`). |

### 3.2. `PcmPipeline`: LPF `6.5 kHz` + `Sonic` (`0.7×–2.0×`) -> `16 kHz`

Do `I2S0` bị khóa cứng ở `16 kHz` (tần số Nyquist `8 kHz`), mọi nguồn âm thanh có tần số lấy mẫu cao hơn (`22.05 / 24 / 44.1 / 48 kHz`) bắt buộc đi qua chuỗi xử lý đồng nhất:
1. Giải mã nguồn (`minimp3` cho MP3, parser PCM/WAV, hoặc output `vtts`).
2. Bộ lọc thông thấp IIR/biquad **`LPF 6.5 kHz`** chống hiện tượng gập phổ (aliasing) gây rè giọng nói.
3. Thư viện **`Sonic`** (Apache-2.0): đổi tốc độ đọc **`0.7× – 2.0×`** giữ nguyên cao độ giọng, đồng thời resample về chính xác **`16,000 Hz`**.
4. Đẩy vào ring-buffer DMA `I2S0` (cấp phát trong PSRAM, khung DMA nội bộ nhỏ gọn).

### 3.3. 4 Nguồn TTS / Audiobook (3 Tầng TTS + Plan C Studio)

| Tầng | Nguồn & Cơ chế | Kết nối & RAM | Khi nào dùng |
|---|---|---|---|
| **Tier 1 (Mặc định Online)** | **Edge Neural MP3 qua `Z-Hub`** (`POST /api/eink/tts`): gửi câu/đoạn văn tiếng Việt đã chuẩn hóa -> nhận stream **MP3 24 kHz mono** -> `minimp3` -> `PcmPipeline` `16 kHz`. | Wi-Fi, `< 0.5 MB` PSRAM | Mặc định khi máy có Wi-Fi và cần giọng đọc tự nhiên tức thì không cần API key riêng. |
| **Tier 2 (Cloud BYOK)** | **Gemini TTS** (hoặc endpoint tương thích dùng **key người dùng tự nhập** lưu trong NVS): gửi văn bản -> giải mã luồng audio trả về -> `PcmPipeline` `16 kHz`. | Wi-Fi + BYOK Key, `< 0.8 MB` PSRAM | Khi người dùng muốn chọn giọng Gemini riêng hoặc `Z-Hub` Edge Neural bị giới hạn. |
| **Tier 3 (Offline 100%)** | **`vtts` C99 no-malloc** (Apache-2.0): nạp gói giọng `/sdcard/voices/*.vtts` (~13 MB) + `lex_en.bin` (nếu có) vào `1.3–1.7 MB` PSRAM arena. **Bắt buộc port `vtts_port_s31.c` ghim task tổng hợp lên Core 1 (PIE vector).** | Hoàn toàn Offline, `~1.7 MB` PSRAM | Khi mất mạng / ngoài đường / bật chế độ máy bay mà vẫn muốn nghe bất kỳ file EPUB/TXT nào. |
| **Tier 4 (Plan C Studio)** | **Audiobook đóng gói sẵn (`.mp3` + `.sync.json`)** xuất từ `Z-Truyen` (`VieNeu v3 Turbo`) đặt tại `/sdcard/audiobooks/<book_id>/ch_XXXX.mp3` + `ch_XXXX.sync.json`. | Hoàn toàn Offline, `< 0.5 MB` PSRAM | Khi đi máy bay/du lịch muốn nghe giọng `VieNeu` siêu tự nhiên kèm gạch chân câu & lật trang chính xác từng mili-giây. |

### 3.4. Lock-Screen Live TTS Caption

- Khi màn hình chuyển sang trạng thái khóa / chờ trong lúc TTS (Tier 1/2/3) hoặc Studio Audiobook (Tier 4) đang phát:
  - Không tắt vòng phát audio; chỉ chuyển `s31_sleep` sang chế độ tiết kiệm CPU nhẹ giữa các khung truyền DMA/vtts.
  - Dùng `DU` / `GL16` partial update vẽ khối **Live TTS Caption** lên nửa dưới màn hình khóa gồm: tên sách + chương, **2–3 dòng câu đang đọc hiện tại** (cập nhật theo mốc câu hoặc `.sync.json`), thanh tiến độ chương, và hướng dẫn nút cứng (`AI`: Tạm dừng/Tiếp tục, `VOL+/VOL-`: Tua câu hoặc chỉnh âm lượng).

---

## 4. Kết Nối `Z-Hub`, `Z-Truyen` LAN, Truyện Tranh CBZ & Trợ Lý AI

### 4.1. Standalone Mode A: `Z-Hub` E-Ink Gateway (`cloudflare/worker.js`)

Thiết bị hoạt động **độc lập chỉ cần Wi-Fi**, ủy quyền toàn bộ việc parse HTML/chống Cloudflare/giải mã ảnh nặng lên `Z-Hub`:

- **Truyện chữ & Truyện tranh E-Ink JSON:**
  - `GET /api/eink/sources` — Danh sách nguồn truyện chữ & truyện tranh hỗ trợ.
  - `GET /api/eink/books?source=...&q=...&page=...` — Tìm kiếm / duyệt danh sách (JSON gọn, tối đa 15–20 mục/trang).
  - `GET /api/eink/book?source=...&id=...` — Thông tin sách + mục lục chương phân trang.
  - `GET /api/eink/chapter?source=...&id=...&ch=...` — Trả về text thuần sạch hoặc EPUB mini đã chuẩn hóa UTF-8.
  - `GET /api/eink/comic/chapter?...` & `GET /api/eink/comic/strip?...` — Cắt webtoon/ảnh truyện dài thành các dải ảnh **rộng đúng `684 px`**, nén **4-bit 16 mức xám** (hoặc 1-bit Atkinson dithered) để ESP32 chỉ giải nén trực tiếp ra framebuffer.
  - `POST /api/eink/tts` — Chuẩn hóa `TtsTextNormalizer` + tổng hợp Edge Neural trả về MP3 24 kHz mono.
- **Google Drive trực tiếp (`/api/gdrive/folder`, `/api/gdrive/download`):**
  - Tái sử dụng proxy anti-quota hiện có của `Z-Hub`, kiểm tra MIME & magic bytes (`PK\x03\x04`, `%PDF`, `BOOKMOBI`), stream thẳng ra `/sdcard/books/` trên ESP32 bằng buffer **chỉ `4–8 KB` RAM**.

### 4.2. Plan C: Hybrid LAN Adapter (`Z-Truyen` `shelf_server` + `MdsPushHub`)

Giữ tương thích 100% với app `Z-Truyen` trên điện thoại/Mac trong cùng mạng LAN:
- **HTTP Server Port `80`:** Nhận tải sách/truyện tranh/audiobook (`/upload`), đồng bộ cấu hình (`/api/settings`), nhận ảnh màn hình chờ `684×1216` (`/sleep.bmp`), và endpoint `/kosync` đồng bộ tiến độ đọc `partialMD5`.
- **WebSocket Server Port `81`:** Hỗ trợ chu trình đẩy gói hàng loạt `START` → `READY` → `DONE` → `FINISH` để `Z-Truyen` đẩy batch EPUB, CBZ-strip, hoặc gói `.mp3` + `.sync.json` từ máy tính/điện thoại sang `/sdcard/` chỉ với 1 chạm.

### 4.3. Trình Đọc Truyện Tranh 16 Mức Xám (`app_comic.c`, `684×1216`)

- **Định dạng:** `.cbz` (ZIP chứa JPEG/PNG/BMP) và gói comic strip từ `Z-Hub`/`Z-Truyen`.
- **Kiến trúc streaming bộ nhớ thấp:**
  - `zip_reader.c` đọc bảng mục lục trung tâm (Central Directory) ở cuối file `.cbz`, sắp xếp tên trang theo thứ tự tự nhiên (`natural sort`), **không giải nén toàn bộ file ra thẻ SD**.
  - Giải mã từng trang/dải trực tiếp vào buffer `4bpp` `684×1216` trên PSRAM (`~416 KB`/trang), giữ **lookahead 1 trang kế tiếp** ở task nền khi rảnh.
  - Hỗ trợ đọc **ngang (trái-sang-phải / phải-sang-trái Manga)** và **cuộn dải dọc (Webtoon strip)**, kèm chế độ làm tươi `GL16` mượt và tự động xả bóng ma `GC16` mỗi *N* trang (người dùng tùy chỉnh 3/5/10 trang).

### 4.4. Trợ Lý AI Đọc Sách BYOK (Gemini / Groq Text)

- **Kích hoạt:** Nhấn phím cứng **`AI / BOOT`** (`GPIO61`) khi đang đọc sách hoặc chọn từ Quick Menu.
- **Chức năng (Text-only JSON):** *Tóm tắt chương hiện tại*, *Giải thích khái niệm / nhân vật*, *Dịch đoạn văn đang đọc*, hoặc *Hỏi đáp nhanh theo ngữ cảnh đoạn chữ*.
- **Bảo mật & Tài nguyên:** Dùng **BYOK** (người dùng tự nhập Gemini API key hoặc Groq API key qua Web Portal cục bộ rồi lưu trong NVS; không bao giờ nhúng key vào firmware). Payload HTTPS giới hạn gọn (`<= 16 KB` context + `<= 16 KB` response buffer cấp phát trên PSRAM).

---

## 5. Ngân Sách Tài Nguyên Dự Kiến (16 MB PSRAM & 5 MiB Flash)

| Tài nguyên | Giới hạn cứng | Dự toán `zOnhand OS v1.0` | Biên độ an toàn |
|---|---|---|---|
| **Flash App (`ota_0`/`ota_1`)** | `5,242,880 B` (`5.00 MiB`) | `~4.01 MiB` (`dpReader31` gốc) + `~0.65 MiB` (`vtts` + `minimp3` + `sonic` + `BH1098G` + `app_comic` + `Z-Hub/AI client`) = **`~4.66 MiB`** | Còn dư **`~350–580 KiB`** |
| **PSRAM (`16 MB` Octal)** | `16,777,216 B` | `epdiy` (`1.59 MB`) + Wi-Fi/TLS/NimBLE (`~2.0 MB`) + Font/Page cache (`~1.5 MB`) + `vtts` arena (`1.7 MB`) hoặc Comic lookahead (`0.85 MB`) = **`~6.8 MB` đỉnh** | Còn dư **`> 9 MB`** |
| **Internal SRAM (`~320 KB` khả dụng)** | Tuyệt đối không OOM DMA | Chỉ giữ LCD GDMA row buffer, ISR, stack chính (`16 KiB`), I2S DMA nhỏ; toàn bộ TLS/NimBLE/LVGL/EPUB/Audio ring buffer nằm ở PSRAM | Đảm bảo không lỗi cấp phát DMA / Wi-Fi |
