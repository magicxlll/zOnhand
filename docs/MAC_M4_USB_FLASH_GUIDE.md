# Hướng Dẫn Nạp Firmware Metalio E-Ink 4 Plus Trên Mac M4 (Apple Silicon)

> **Trả lời nhanh: KHÔNG cần Windows!**  
> Bạn hoàn toàn có thể nạp `zOnhand OS v1.0` trực tiếp từ **Mac M4** — và nếu máy đang chạy `dpReader31`, bạn thậm chí **không cần cắm cáp USB** nhờ cơ chế nâng cấp **Zero-USB** qua thẻ nhớ SD hoặc Wi-Fi.

---

## 1. Vì Sao Mac M4 Cắm Cáp USB-C Sang USB-C Thường Không Nhận Máy?

Có **3 nguyên nhân kỹ thuật thực tế** khiến MacBook M4 hay "im lặng" khi cắm trực tiếp cáp USB-C hai đầu vào Metalio E-Ink 4 Plus:

1. **Mac M4 kiểm soát USB-C PD rất chặt + thiếu trở `5.1 kΩ` trên chân CC1/CC2:**  
   Nhiều bo mạch ESP32-S31 sử dụng cổng USB-C không gắn đủ cặp điện trở pull-down `5.1 kΩ` xuống mass ở chân `CC1`/`CC2` (hoặc thiết kế mạch CC chưa chuẩn). Cổng Thunderbolt/USB4 trên Mac M4 tuân thủ chặt chẽ chuẩn USB-C PD: nếu không phát hiện đúng trở `5.1 kΩ` trong pha bắt tay (handshake), Mac sẽ **không cấp nguồn VBUS 5V** và không khởi tạo thiết bị USB. Trên Windows/PC dùng cổng USB-A cũ, nguồn 5V luôn được cấp sẵn nên lỗi này ít lộ ra.
2. **Mạch gạt USB `GPIO36` trên phần cứng Metalio (`metalio_usb.c`):**  
   Trên Metalio E-Ink 4 Plus, `GPIO36` (`metalio_ana_sw`) điều khiển bộ chuyển mạch đường dữ liệu USB `D+/D-` giữa:
   - Chế độ **USB MSC / OTG** (chia sẻ thẻ nhớ, hoặc lúc đang ngủ/đọc sách).
   - Chế độ **USB Serial/JTAG (`USB_SERIAL_JTAG`)** nội tại của ESP32-S31 để nạp ROM.  
   Theo `metalio_usb.c`, nếu thiết bị đang ở luồng OTG/MSC (`!gpio_get_level(GPIO_NUM_36)`), firmware chủ động **từ chối chiếm quyền USB** để bảo vệ thẻ nhớ, đồng thời cần chu kỳ ngắt 500ms (`serial_recover`) + 2 giây ân hạn (`enumeration_grace`) để macOS kịp nhận lại cổng `/dev/cu.usbmodem*`.
3. **Bảo mật macOS + yêu cầu công cụ riêng cho ESP32-S31:**  
   - macOS trên Apple Silicon hiện popup *"Allow accessories to connect"* — nếu bỏ qua hoặc bấm *Don't Allow*, cổng Serial sẽ bị chặn.  
   - Chip **ESP32-S31** (`chip_id = 32`) yêu cầu **`esptool >= 5.6`** với cờ **`--no-stub`** (hoặc trình duyệt hỗ trợ Web Serial như **Google Chrome / Microsoft Edge**, vì Safari và Firefox không hỗ trợ Web Serial).

---

## 2. Cách 0 (Khuyến Nghị & An Toàn Nhất): Nạp Zero-USB — 0 Cần Cáp USB

> **Điều kiện:** Máy đọc sách của bạn hiện đang chạy **`dpReader31`**.  
> **Tại sao nên chọn cách này:** `zOnhand OS v1.0` giữ nguyên `project_name = "Kiikoread_Metalio_S31"`, dung lượng `< 5 MiB` và khớp 100% bảng phân vùng `dpReader31`. Nạp theo cách này **giữ nguyên bootloader, hiệu chuẩn màn hình VCOM, toàn bộ sách/cài đặt** và **có rollback cứng** nếu bản mới gặp sự cố boot.

### Phương án 0A — Cài qua thẻ nhớ SD (Nhanh & Chắc chắn nhất)

1. Tải file **`zOnhand_metalio47_firmware.bin`** (kiểm tra dung lượng phải nhỏ hơn `5 MiB` / `5,242,880 bytes`).
2. Cắm thẻ nhớ microSD của máy vào Mac (qua đầu đọc thẻ), chép file `.bin` vào thư mục gốc thẻ SD.
   - *(Mẹo: Có thể giữ tên `zOnhand_metalio47_firmware.bin` để chạm cài từ mục Tệp, hoặc đổi thành `dpReader-update.bin` nếu muốn cài từ mục Cài đặt hệ thống).*
3. Gắn thẻ nhớ lại vào Metalio và bật máy.
4. Trên màn hình máy đọc sách:
   - Mở tab **Tệp**, tìm file `.bin` vừa chép.
   - Chạm **lần 1**: máy kiểm tra header/khe OTA và hiện thông báo `"Gói cập nhật 2.0.0-zn: chạm lần nữa để cài đặt"`.
   - Chạm **lần 2**: giữ pin ổn định (nên > 30%), máy tự ghi vào khe OTA trống và tự khởi động lại sang `zOnhand OS v1.0`.
   - *(Hoặc vào **Cài đặt → Cập nhật hệ thống → Cập nhật từ thẻ nhớ → Cài đặt gói cập nhật trên thẻ nhớ**).*

### Phương án 0B — Đẩy file qua Wi-Fi (Không cần tháo thẻ SD)

1. Trên máy đọc sách đang chạy `dpReader31`, bật tính năng **Truyền tệp qua Wi-Fi** (cùng mạng Wi-Fi với Mac M4).
2. Trên trình duyệt bất kỳ của Mac (kể cả Safari), mở địa chỉ hiển thị trên màn hình (mặc định **`http://dpreader.local`** hoặc IP cục bộ hiển thị trên máy).
3. Tải file `zOnhand_metalio47_firmware.bin` lên thư mục gốc thẻ nhớ.
4. Thoát chế độ Wi-Fi Transfer trên máy đọc sách -> vào tab **Tệp** -> chạm **2 lần** vào file `.bin` vừa tải để cài đặt tương tự Phương án 0A.

---

## 3. Cách 1: Fix Kết Nối USB Trên Mac M4 (Đạt 100% Khi Cần Nạp Cáp)

Dùng cách này khi bạn muốn nạp trực tiếp từ Mac M4 (ví dụ nạp từ firmware hãng khác, cứu máy không boot được, hoặc nạp bản dev).

### Bước 1: Chuẩn bị đúng cáp & Hub (Quan trọng nhất)

- **KHÔNG cắm thẳng dây USB-C sang USB-C.**
- Hãy dùng **Hub USB-C sang USB-A** (hoặc đầu chuyển Apple/bên thứ ba USB-C → USB-A) + **cáp USB-A sang USB-C có dây dữ liệu** (Data cable).
- *Lý do:* Cổng USB-A luôn cấp nguồn 5V chuẩn không cần bắt tay CC1/CC2 PD, giúp chip ESP32-S31 trên Metalio lên nguồn và nhận dữ liệu ổn định trên Mac M4.

### Bước 2: Chạy script chẩn đoán nhanh trên Mac

Mở Terminal tại thư mục gốc dự án `zOnhand` và chạy:

```sh
bash scripts/diagnose_mac_usb.sh
```

Script này **chỉ đọc** (không sửa đổi hệ thống) và sẽ báo ngay cho bạn:
- Mac M4 đã thấy thiết bị USB Espressif (`VID 0x303a`) chưa.
- Tên cổng `/dev/cu.usbmodem*` đang có.
- Phiên bản `esptool` hiện tại đã đạt `>= 5.6` chưa.
- Trình duyệt nào trên máy hỗ trợ Web Serial (Chrome / Edge).

### Bước 3: Đưa Metalio vào đúng chế độ BOOT (mở cổng USB Serial `GPIO36`)

- **Khi máy đang chạy bình thường (`dpReader31`):**
  1. Cắm cáp USB từ Hub USB-A vào máy.
  2. Trên máy đọc sách vào **Cài đặt → Nạp ROM (BOOT) → Mở cổng nạp ROM** (màn hình sẽ chuyển trạng thái chờ kết nối USB-JTAG/Serial và mở đường dẫn `GPIO36`).
  3. **Lưu ý:** Không bật chế độ chia sẻ ổ đĩa thẻ nhớ (MSC/OTG) cùng lúc, vì firmware sẽ chặn chuyển sang chế độ nạp để bảo vệ thẻ SD.
- **Khi máy bị treo hoặc không vào được giao diện:**
  - Nhấn giữ đồng thời phím **AI** (`GPIO61`, nút tròn cạnh dưới trái) + phím **Nguồn** trong **3–5 giây** rồi nhả cả hai ra (hoặc giữ phím **AI** trước rồi mới cắm cáp USB vào máy).

### Bước 4: Cho phép phụ kiện USB trên macOS

- Nếu macOS hiện hộp thoại *"Allow accessory to connect?"* (hoặc trong *System Settings → Privacy & Security → Allow accessories to connect*), hãy chọn **Allow**.
- Kiểm tra lại trong Terminal:
  ```sh
  ls /dev/cu.usbmodem* /dev/cu.usbserial* 2>/dev/null
  ```
  Bạn phải thấy một cổng dạng `/dev/cu.usbmodem1101` (hoặc tương tự).

### Bước 5: Tiến hành nạp firmware

Chọn **1 trong 2** cách dưới đây:

- **Lựa chọn A — Web Flasher trên trình duyệt (dễ nhất):**
  1. Mở trang Web Flasher (`firmware/zonhand-os/web/index.html` qua local server hoặc bản host) bằng **Google Chrome** hoặc **Microsoft Edge** *(không dùng Safari/Firefox)*.
  2. Bấm nút **Kết nối thiết bị**, chọn cổng `USB JTAG/serial debug unit` (`cu.usbmodem...`).
  3. Chọn chế độ nạp App (`0x10000`) nếu giữ nguyên dữ liệu sách/NVS, hoặc Full Flash chỉ khi cần khôi phục hoàn toàn bảng phân vùng.

- **Lựa chọn B — Dòng lệnh `esptool >= 5.6` (cho developer):**
  - Bắt buộc dùng `--chip esp32s31`, `--baud 115200`, và **`--no-stub`**:
    ```sh
    python3 -m esptool --chip esp32s31 --port /dev/cu.usbmodemXXXX --baud 115200 --no-stub read-mac
    ```
  - Hoặc chạy script nạp an toàn giữ dữ liệu có sẵn trong repo (khi có đầy đủ bundle + `verification.json` + `esptool==5.6.0`):
    ```sh
    python3 vendor/dpReader31/tools/flash_test_usb.py --port /dev/cu.usbmodemXXXX
    ```
    *(Lưu ý: Chỉ nạp mỗi App vào `0x10000` + reset `otadata` ở `0xd000` sau khi xác minh đúng bảng phân vùng 16 MB; không chạm `nvs` hay `storage`).*

---

## 4. Bảng Xử Lý Nhanh Sự Cố Thường Gặp

| Hiện tượng | Nguyên nhân khả dĩ | Cách khắc phục dứt điểm |
|---|---|---|
| Cắm C-to-C không thấy gì trên Mac M4 | Thiếu trở `5.1 kΩ` CC1/CC2 | Đổi sang **Hub USB-C→A + cáp USB-A→C data** (hoặc dùng **Cách 0 Zero-USB**). |
| `system_profiler` không thấy `0x303a` | Chưa mở cổng BOOT hoặc cáp chỉ sạc | Vào **Cài đặt → Nạp ROM (BOOT) → Mở cổng nạp ROM**, hoặc giữ **AI + Nguồn 3–5s**, đổi cáp data khác. |
| Thấy USB Mass Storage nhưng không thấy `usbmodem` | Máy đang ở chế độ chia sẻ thẻ nhớ (`GPIO36 = 0`) | Ngắt chia sẻ ổ đĩa (Eject trên Mac) rồi mở lại **Nạp ROM (BOOT)**. |
| Nút Kết nối Web Flasher bị khóa | Đang mở bằng Safari / Firefox | Chuyển sang **Google Chrome** hoặc **Microsoft Edge**. |
| `esptool` báo không hỗ trợ `esp32s31` hoặc lỗi stub | Phiên bản `esptool < 5.6` hoặc thiếu `--no-stub` | Cài `python3 -m pip install "esptool==5.6.0"` và luôn truyền **`--no-stub --baud 115200`**. |
| Báo *Wrong board / partition layout differs* | Bảng phân vùng trên máy không phải layout `5 MiB` của `dpReader31` | Không ép nạp App-only; sao lưu sách trên SD trước rồi mới nạp Full Flash đúng bảng phân vùng. |
