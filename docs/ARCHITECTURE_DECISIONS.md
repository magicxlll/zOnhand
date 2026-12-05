# Architecture Decisions — zOnhand (`zonhand`)

> Các quyết định kiến trúc & chuẩn vận hành cốt lõi cho **zOnhand OS** trên **Metalio E-Ink 4.7 Plus (`ESP32-S31`)**.

### Case: Golden Real-Device Build & Flash Standard for Metalio E-Ink 4.7 Plus (ESP32-S31)

- **Ngày chốt:** `2026-12-06` (xác thực thành công lần đầu trên máy thật với `zOnhand v0.0.7`, khóa quy chuẩn tại `zOnhand v0.0.8`).
- **Bối cảnh & Quyết định:**
  - Phân tích bản dump 16 MB thực tế từ Metalio E-Ink 4.7 Plus (`dpReader 1.8.8-vn` trên `ota_0`, `dpReader 1.8.9-vn` trên `ota_1`) và chạy thử nghiệm thực tế trên thiết bị đã chứng minh 4 điều kiện sống còn khi xây dựng & cài firmware `zOnhand OS`:
    1. **Khớp phân vùng 1:1 với `dpReader >= 1.4.2-vn`:** Sử dụng `nvs 256 KiB @ 0xFB0000` và `storage 5,760 KiB @ 0xA10000` cùng `ota_0`/`ota_1` `5 MiB` và giữ `PROJECT_NAME = "Kiikoread_Metalio_S31"`. Nhờ đó máy đang chạy `dpReader 1.8.9-vn` chỉ cần **Cập Nhật Ứng Dụng (`0x10000` + xóa `0xD000`)** mà giữ nguyên `/flash`, Wi-Fi, VCOM (`1200 mV`) và giữ `dpReader` ở khe dự phòng `ota_1`.
    2. **Kỷ luật Stack RISC-V & Bộ nhớ PSRAM (`CONFIG_ESP_MAIN_TASK_STACK_SIZE = 24,576 B`):** Simulator macOS (~8 MB stack) từng che khuất chuỗi overflow `31,384 B` (`zpack_rescan -> inv_load`) và các struct `11–98 KB` trên stack. Mọi struct/mảng `> 512 B` bắt buộc cấp phát qua `heap_caps_calloc(..., MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)` hoặc `static EXT_RAM_BSS_ATTR`; các worker `minimp3` dùng stack `>= 28,672 B` trên PSRAM; mọi subsystem `/sdcard`/`/flash` lazy-init sau khi VFS mount xong; chuỗi boot `app_main -> Home` sau tối ưu chỉ còn `7,136 B` (`< 30%`).
    3. **Cổng Kiểm Toán ELF Bắt Buộc:** Mọi bản build phát hành đều phải vượt qua `build_zonhand.py` (`ESP-IDF v6.1`, `16 MB DIO @ 80 MHz`), `verify_zonhand_release.py` (xác thực header `chip_id=32`, phân vùng `256 KiB NVS @ 0xFB0000`, `SHA-256`, Zero-PII nhị phân), **quét prologue `dpReader.elf` bằng `riscv32-esp-elf-objdump -d`** (bắt cả frame `li/lui + addi + add sp, sp, reg`, chặn boot `>= 10 KB` hoặc hàm `>= 4 KB`), và `sim/test_zonhand.sh` (`35/35`).
    4. **Web Serial Mặc Định `115,200 baud (Stub)`:** Thực nghiệm trên cổng `USB JTAG/serial debug unit (COM5)` của Metalio 4.7 Plus cho thấy tốc độ khuyến nghị cũ **`460,800 baud` lỗi không nạp được firmware**, còn **`115,200 baud (Stub)` nạp ổn định và khởi động thành công 100%** khi kết hợp luồng 3 bước + Live Boot Monitor 115200.
- **Tệp tham chiếu chính:** `Project_memory.md` (§9), `.claude/rules/project-rules.md` (Rule #7), `firmware/zonhand-os/boards/metalio47/partitions.csv`, `firmware/zonhand-os/tools/build_zonhand.py`, `firmware/zonhand-os/tools/verify_zonhand_release.py`, `web/flasher/index.html`, `web/flasher/app.js`.
