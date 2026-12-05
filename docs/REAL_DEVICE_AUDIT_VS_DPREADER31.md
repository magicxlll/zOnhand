# Kiểm Toán Đối Chiếu 1:1 Firmware `zOnhand` vs `dpReader31` (Bản Cài Máy Thật Metalio E-Ink 4.7 Plus)

> Mục tiêu: Rà soát toàn diện kiến trúc, driver phần cứng, phân vùng Flash, bộ nhớ RAM/PSRAM và điểm khác biệt 1:1 giữa `firmware/zonhand-os/` (`zOnhand v0.0.5` / `2.0.0-zn`) và gốc `vendor/dpReader31/` (`v1.1.9-vn`) + đối chiếu chuẩn phân vùng `dpReader >= 1.4.2-vn` (`https://dpreader.pages.dev/`) trước khi nạp lên phần cứng **Metalio E-Ink 4.7 Plus (ESP32-S31)**.

---

## 1. Bảng Đối Chiếu Kết Cấu 1:1 (`zOnhand OS` vs `vendor/dpReader31`)

| Lớp / Thành phần | `vendor/dpReader31` (v1.1.9-vn) | `firmware/zonhand-os` (`zOnhand v0.0.5`) | Đánh giá tương thích phần cứng |
|---|---|---|---|
| **Chip & Board Target** | ESP32-S31 (`chip_id=32`), Metalio 4.7 Plus (`ED047TC2 684x1216`) | Giữ nguyên `boards/metalio47/`, `board.json` | Khớp 100% |
| **Bảng phân vùng (`partitions.csv`)** | `nvs` `16 KiB @ 0x9000`, `otadata @ 0xD000`, `phy_init @ 0xF000`, `ota_0/ota_1` `5 MiB @ 0x10000 / 0x510000`, `storage` `5.875 MiB @ 0xA10000`, `coredump @ 0xFF0000` | **Giống 100% từng byte** (`diff` rỗng với `vendor/dpReader31/boards/metalio47/partitions.csv`) | Khớp 100% với `dpReader <= 1.4.1-vn`; xem cảnh báo `dpReader >= 1.4.2-vn` (`NVS 256 KiB`) ở Mục 3 |
| **`sdkconfig.defaults`** | ESP-IDF defaults cho S31 PSRAM, Wi-Fi, BLE, Flash 16MB | **Giống 100% từng byte** (`diff` rỗng với `vendor/dpReader31/boards/metalio47/sdkconfig.defaults`) | An toàn tuyệt đối |
| **OTA Identity (`ota_update.c`)** | `project_name = "Kiikoread_Metalio_S31"`, `version = "1.2.1-vn"` | Giữ nguyên `project_name = "Kiikoread_Metalio_S31"`, `version = "2.0.0-zn"` | Tương thích nâng cấp từ SD/Wi-Fi |
| **Drivers phần cứng (`components/`)** | `metalio_hw`, `epdiy`, `read_pico_pmu`, `read_pico_sd`, `read_pico_touch`, `usb_storage`, `fonts`, `boot`, `vcom`... | Tất cả driver lõi E-Ink/PMU/VCOM/Touch/SD/USB **không sửa**; chỉ thêm `components/zonhand_audio/` & đổi SSID Wi-Fi AP `"dpReader31"` → `"zOnhand"` trong `read_pico_transfer/` | An toàn 100% cho TPS65185 VCOM, ED047TC2, TCA9555, FT6336U, PCF8563, BQ27220, CW32L010 |
| **Audio / BT (`components/zonhand_audio/`)** | Không có | Thêm `s31_i2s_audio.c` (`I2S_NUM_0` BCLK=42/WS=43/DOUT=44/DIN=45), `bh1098g_bt.c` (`UART_NUM_1`), `pcm_pipeline.c` (Sonic + LPF 4th-order) — **chỉ khởi tạo lười (lazy)** khi mở TTS Player, không chạm chân lúc boot | An toàn khi khởi động & ngủ sâu |
| **Board Init (`app_main.c` & `sleep.c`)** | Khởi tạo hw, RTC, VCOM, splash, font, lock, `pico_ota_confirm_running()`, `app_loop_run()` | Chỉ thêm: nối TTS handler (`app_ztruyen_set_tts_handler`), auto-frontlight, & thẻ caption TTS khi khoá máy (`draw_tts_lock_caption` ở `sleep.c`). Đã gỡ lỗi gọi `zink_space_api_init()` trước lúc mount SD/Flash | Đúng thứ tự boot S31 |
| **Biểu tượng hệ thống (`ui_icons.h`)** | Icon gốc (`ui_icon_masks`) | 4 nhóm icon E-Ink (Lucide / Phosphor / Tabler / Pixelarticons) với ranh giới `px-power` chuẩn xác; cập nhật slot 0 Bottom Nav thành Đèn Bàn (`ph-lamp-*`) | Kiểm định tự động `ui_icon_generator_host_test.py` |
| **Ứng dụng & Mạng (`main/`)** | `dashboard`, `book`, `files`, `settings`, `image` | Thêm 5 app (`ztruyen`, `comic`, `tts_player`, `ai_assistant`, `ink_space`), hệ theme kép (`Mực Giấy` & `Phím Nổi`), `zreading_awards` (100 huy hiệu lõi + 36 dấu ấn), `zpack_manager` (gói `.zpk` lưu microSD, 0 byte Flash), `main/net/*` | Tách biệt rõ với lõi đọc |

---

## 2. Số Liệu Bộ Nhớ & Không Gian Flash (ESP32-S31 Release `zOnhand v0.0.5`)

*Số liệu trích trực tiếp từ `esp_idf_size` trên `dpReader.map` / `dpReader.elf` và `verify_zonhand_release.py` bản `v0.0.5`:*

- **Flash App (`ota_0` trần 5,242,880 B / 5 MiB):** `4,840,512 B` (ảnh `.bin`, còn trống **`402,368 B` / `392.9 KiB`** trong `ota_0`; bản full gộp `4,906,048 B`; Flash `.text 3,015,444 B` + `.rodata 1,638,432 B`).
- **Internal DIRAM (503,744 B tổng):** Đã dùng `269,484 B` (`53.5%` — gồm `.text 135,388 B`, `.bss 83,568 B`, `.data 50,528 B`), còn dư **`234,260 B` (`~228.8 KiB`)** cho Wi-Fi / TLS / heap nội bộ.
- **External PSRAM tĩnh (`.bss`):** `240,680 B` (`~235.0 KiB` — gồm `s_packs` `64.2 KiB`, `s_log_buf` `32 KiB`, `s_lru` `17 KiB`, `seqs` `17 KiB`, `s_inv` `14.5 KiB`, `s_slots` `8.8 KiB`, `g_cnxMgr` `5.1 KiB`). Các buffer lớn của `zink_space_api` (`s_feed_cache`, `s_outbox`, `s_saved`) cấp phát vào PSRAM qua `heap_caps_calloc(..., MALLOC_CAP_SPIRAM)` nên không ăn Internal DRAM.
- **LP SRAM:** `1,084 B / 32,768 B` (`3.31%`).

---

## 3. Phân Hạng Rủi Ro (`Must fix` / `Should fix` / `Nice to have`)

### Must fix (Đã xử lý trong `zOnhand v0.0.5`)
1. **[Đã vá] Gọi `zink_space_api_init()` trước `read_pico_init(&hw)` trong `app_main.c`:**
   - *Hiện tượng cũ:* `app_main.c` gọi `zink_space_api_init()` ở dòng 193 trước khi thẻ microSD hoặc `/flash` được mount. Hàm `storage_dir()` không thấy `/sdcard`, cố mở `/flash/.zonhand/ink_space` khi phân vùng chưa sẵn sàng, dẫn tới sinh `install_secret` ngẫu nhiên mới mỗi lần boot và không nạp được `feed_cache.bin` / `saved_books.bin`.
   - *Cách sửa (`v0.0.5`):* Bỏ gọi sớm trong `app_main.c`; thêm kiểm tra `storage_ready()` và cơ chế `lazy_load_if_ready()` trong `zink_space_api.c` để chỉ đọc/ghi `device.dat` và các cache `.bin` sau khi `/sdcard` hoặc `/flash` đã mount thật.
2. **[Đã vá] Lệch bố cục phân vùng giữa `zOnhand` (`NVS 16 KiB`) và `dpReader >= 1.4.2-vn` (`NVS 256 KiB`) / máy gốc CloudZao:**
   - *Nguy cơ nếu nạp sai:* Dùng file `app.bin` đơn lẻ nạp vào `@ 0x10000` trên máy đang có bảng phân vùng khác (như máy gốc nhà sản xuất CloudZao, hoặc bản RC có `nvs_old`) sẽ gây lệch `nvs` / `otadata` hoặc không boot. Ngoài ra `dpReader >= 1.4.2-vn` dời `nvs` xuống `0xFB0000 (256 KiB)` và thu hẹp `storage` từ `0x5E0000` còn `0x5A0000`.
   - *Cách xử lý trong công cụ USB Flasher `v0.0.5`:* Đọc trực tiếp `0x1000` bytes tại `0x8000` (bảng phân vùng) ngay khi kết nối USB — tương tự cơ chế `classifyS31Partitions()` trên `dpreader.pages.dev` — để tự nhận diện:
     - **`legacy` (`16 KiB NVS @ 0x9000`, `ota_0 @ 0x10000`):** Khớp 100% với `zOnhand`. Cho phép **Nạp ứng dụng (`0x10000` + xoá `0xD000`)** giữ nguyên sách & VCOM.
     - **`new` (`256 KiB NVS @ 0xFB0000`, `ota_0 @ 0x10000`):** Cùng offset `otadata` (`0xD000`) và `ota_0` (`0x10000`) nhưng **NVS khác offset**. Bắt buộc **Sao lưu 16 MB + Nạp toàn phần (`0x0`)** khi chuyển hẳn sang hệ `zOnhand` (tránh trộn NVS cũ).
     - **`unknown` / `blank` (CloudZao gốc hoặc chưa phân vùng):** Tự động khóa chế độ App-only và hướng dẫn **Sao lưu 16 MB trước + Nạp toàn phần (`0x0`)**.
3. **[Đã vá] Lỗi kiểm trang `Sau →` trong `render_book_folio()` (`app_ink_space.c:754`):** Kiểm nhầm `s_feed_page` thay vì `s_book_page` khi bật/tắt nút sang trang theo từng cuốn sách.

### Should fix (Theo dõi khi thử nghiệm trên máy thật)
1. **Một số mảng tĩnh vừa phải còn nằm ở Internal DRAM (`.bss`):**
   - `s_reply` (`16 KiB` trong `zai_client` / `zhub_client`) và `s_share_quotes` (`4.8 KiB` trong reader). Hiện Internal DRAM vẫn dư ~`228 KiB` (`53.5%` dùng), hoàn toàn đủ chạy Wi-Fi + TLS, nhưng nếu sau này mở đồng thời AI streaming + TTS + Ink Space sync thì nên gắn `EXT_RAM_BSS_ATTR` cho `s_reply` và `s_share_quotes`.
2. **Cold-boot splash trong `app_main.c:135`:** Vẫn hiển thị wordmark `"dpReader"` ở màn hình khởi động lạnh `0.5s` đầu tiên (vô hại với phần cứng, giúp dễ nhận biết bootloader đang chạy).
3. **Host mặc định Không Gian Mực (`https://ink.zit.io.vn`):** Trên máy thật khi chưa có mạng hoặc domain chưa trỏ về worker thực, `zink_space_api` tự fallback mượt về cache/outbox cục bộ sau timeout HTTP 8s. Khi thử với máy chủ cục bộ LAN, người dùng có thể đổi URL trực tiếp trong màn hình *Danh tính & Máy chủ* của app Mực.

### Nice to have (Kiểm chứng thực tế giai đoạn test máy thật)
1. **Kiểm tra đồng thời BLE Page-Turner + Loa/BT BH1098G** trong phiên đọc dài trên phần cứng thật (đặc biệt độ trễ nhả UART1 khi sleep).
2. **Kiểm tra chu trình OTA Rollback cứng:** Thử nạp qua thẻ nhớ `zOnhand_metalio47_firmware.bin` từ một máy đang chạy `dpReader <= 1.4.1-vn` để xác nhận giữ nguyên VCOM (`vcom_setup_load_mv()`) và sách.

---

## 4. Checklist An Toàn Trước Khi Nạp Lần Đầu Lên Máy Thật

1. **Dây cáp trên Mac M4 / Apple Silicon:** Không cắm thẳng USB-C ↔ USB-C nếu bo thiếu trở `5.1 kΩ` trên CC1/CC2. Luôn đi qua **Hub USB-C → USB-A** và **cáp USB-A → USB-C có dây dữ liệu**.
2. **Đưa máy vào chế độ BOOT (`GPIO36` USJ):**
   - Máy đang mở bình thường: `Cài đặt → Nạp ROM (BOOT) → Mở cổng nạp ROM`.
   - Máy treo / cứu máy: giữ đồng thời nút **AI + Nguồn trong 3–5 giây**, rồi nhả cả hai.
3. **LUÔN Sao lưu toàn bộ 16 MB ROM trước (bắt buộc):**
   - Chứa sẵn calibration **VCOM màn hình**, **NVS** và toàn bộ firmware hiện có của máy. Nếu bất kỳ bước nào trục trặc, nút **Khôi phục 0x0** sẽ đưa máy về nguyên trạng 100%.
4. **Chọn đúng chế độ nạp theo kết quả đọc phân vùng `0x8000`:**
   - Máy đang chạy `dpReader <= 1.4.1-vn` (`16 KiB NVS`): dùng **Nạp ứng dụng (`0x10000`)** — nhanh, giữ VCOM & thư viện `/flash/books`.
   - Máy gốc CloudZao hoặc `dpReader >= 1.4.2-vn` (`256 KiB NVS`): **bắt buộc dùng Nạp toàn phần (`0x0` hoặc 4 tệp `0x2000, 0x8000, 0xD000, 0x10000`)**.
5. **Khắc phục nhanh sau nạp:** Nếu E-Ink hơi nhạt sau khi xoá NVS toàn phần, giữ **phím Âm lượng lúc bật nguồn** để mở Bảng gỡ lỗi & chỉnh lại VCOM (mặc định hãng `1200 mV`).

---

## 5. Giải Pháp "Quay Đầu" Khi Lỗi Giữa Chừng & Chuyển Sang Firmware Khác An Toàn

### A. Khi nạp USB bị lỗi / mất kết nối / rớt cáp giữa chừng ("Quay đầu")
1. **Mask-ROM ESP32-S31 bất tử (không thể hỏng bootloader nạp phần cứng):**
   - Chế độ nạp ROM của ESP32-S31 nằm cứng trong Silicon ROM (không nằm trên Flash 16 MB). Nếu mất điện hay tụt cáp giữa lúc ghi `bootloader.bin` hoặc `app.bin`, máy chỉ cần **giữ đồng thời nút AI + Nguồn trong 3–5 giây rồi nhả ra** (kết hợp Hub USB-C → USB-A trên Mac M4) là cổng `/dev/cu.usbmodem*` hiện lại ngay.
2. **Quay đầu tức thì về bản gốc qua Backup 16 MB (`Khôi Phục 0x0`):**
   - Trước khi bấm **Nạp Toàn Phần**, luôn bấm **Sao Lưu 16 MB ROM (.bin)** ở Bước 1 Web Flasher (hoặc phím `[B]` trong `Nap_USB_zOnhand.command`). Nếu bất kỳ lỗi nào xảy ra, chỉ cần vào chế độ BOOT phần cứng rồi bấm **Khôi Phục 0x0** (`[R]`) để ghi lại nguyên bản ROM cũ (kèm VCOM, NVS, phân vùng cũ).
3. **Dual-OTA Rollback & Quay đầu nhanh `otadata` (`Quay Đầu về ota_0`):**
   - Khi nâng cấp app thông thường, bản mới ghi vào khe dự phòng và chỉ xác nhận khe mới sau khi `app_main.c:262` chạy `pico_ota_confirm_running()` thành công qua màn hình/cảm ứng. Nếu bản mới lỗi không vào được app chính, lần reset kế tiếp bootloader tự quay về khe ổn định trước đó; hoặc người dùng có thể bấm nút **`Quay Đầu về ota_0`** (`[Q]` trong CLI) để xóa nhanh `8 KiB` tại `0xD000` (không đụng sách/VCOM).

### B. Đang ở `zOnhand` muốn chuyển sang firmware khác (`dpReader`, `CloudZao`, bản custom)
1. **Chuyển qua cáp USB (khuyên dùng, nạp được mọi firmware):**
   - Mở trực tiếp trên máy đọc sách: **`Hệ Thống → 06 Bảo Trì & ROM → Chế độ Nạp ROM (BOOT USB) → Mở cổng nạp ROM`** (`app_device_settings.c:1972`).
   - Hoặc bấm **Khôi Phục 0x0** bằng file Backup 16 MB bạn đã lưu trước đó để trở về 100% nguyên bản (kể cả quay về `dpReader >= 1.4.2-vn` 256 KiB NVS hoặc firmware gốc `CloudZao`), hoặc dùng **Chế độ 3 (Nạp File `.bin` Tùy Chọn)** để nạp bất kỳ `.bin` S31 nào.
2. **Chuyển không cần cáp USB (qua thẻ microSD 2 chạm):**
   - Nhờ giữ nguyên `project_name = "Kiikoread_Metalio_S31"` và bảng phân vùng `legacy 16 KiB NVS`, các firmware tương thích layout `dpReader <= 1.4.1-vn` (5 MiB `ota_0`) có thể chép thẳng file `.bin` vào `/sdcard/` → mở tab **Tủ Sách → Kho Tệp** và **chạm 2 lần** (`app_files.c:829` + `pico_ota_install()`) để chuyển firmware mà không cần cáp USB. *(Lưu ý: nếu chuyển sang `dpReader >= 1.4.2-vn` vốn đổi NVS lên `256 KiB @ 0xFB0000`, nên nạp từ USB để đồng bộ phân vùng sạch sẽ.)*

