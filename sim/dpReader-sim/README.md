# dpReader31 E-Ink Simulator (Metalio E-Ink 4 Plus)

Trình giả lập macOS native cho firmware **dpReader31** (`v1.1.6-vn`, Tiếng Việt), mô phỏng đầy đủ phần cứng máy đọc sách **Metalio E-Ink 4 Plus** (ESP32-S31 + Màn hình EPD 684×1216 4-bit Grayscale).

---

## 1. Cách chạy nhanh trên macOS

### Cách 1: Click đúp chuột từ Finder (Dành cho người dùng Mac)
- Click đúp vào file [`Chay_dpReader.command`](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/Chay_dpReader.command) ở thư mục gốc dự án.
- Máy sẽ tự động mở Terminal, kiểm tra thư viện SDL2, biên dịch (nếu cần) và khởi chạy cửa sổ máy ảo.

### Cách 2: Chạy từ dòng lệnh Terminal
```bash
# Ở thư mục gốc dự án:
./sim/run.sh

# Hoặc:
cd sim/dpReader-sim
./dpReader_sim
```

### Chạy kiểm tra tự động (Regression Smoke Test)
```bash
./sim/run.sh --test
```
Lệnh test sẽ tự động boot vào Trang chủ, chuyển sang tab Kệ sách, mở sách `sample.txt`, lật trang bằng nút phần cứng VOL- và xác nhận UI hoạt động hoàn hảo.

---

## 2. Hướng dẫn điều khiển máy ảo (Map 6 phím chức năng đúng với máy thật)

Giao diện máy ảo mô phỏng chính xác khung vỏ nhôm CNC, màn hình E-Ink 4.7" chìm và 6 phím chức năng theo ảnh phần cứng thực tế:

| Phím / Nút | Vị trí trên máy | Chức năng | Phím tắt bàn phím |
| :--- | :--- | :--- | :--- |
| **(1) Phím cứng: Nguồn** | Cạnh phải trên (nút cam) | Bật/tắt nguồn, khóa/mở màn hình, menu nguồn | `P` hoặc `ESC` |
| **(2) Phím cứng: Tăng/Giảm** | Cạnh phải giữa (rocker cam dài) | Nửa trên: Tăng âm / Cuộn lên / Lùi trang (`Vol+`)<br>Nửa dưới: Giảm âm / Cuộn xuống / Tới trang (`Vol-`) | `Up` / `K` / `PageUp`<br>`Down` / `J` / `PageDown` |
| **(3) Phím cứng: Back** | Cạnh phải dưới (nút cam) | Quay lại màn hình trước, thoát chế độ đọc sách về kệ | `B` hoặc `Backspace` |
| **(4) Phím cảm ứng: Home** | Cằm dưới bên trái (nút tròn hổ phách) | Chạm cảm ứng trở về Màn hình chính (Trang chủ) | `H` |
| **(5) Phím cảm ứng: Lùi trang** | Cằm dưới bên phải (viên nhộng trái `◀`) | Lùi trang đọc sách / lùi danh sách (Prev Page) | `[` hoặc `,` hoặc `Left` |
| **(6) Phím cảm ứng: Tới trang** | Cằm dưới bên phải (viên nhộng phải `▶`) | Tới trang đọc sách / tới danh sách (Next Page) | `]` hoặc `.` hoặc `Right` |

### Thao tác bổ trợ khác:
- **Chuột trái trên màn hình E-Ink**: Thao tác cảm ứng vuốt chạm trực tiếp (CST836U multi-gesture).
- **Phím `A` / `M`**: Mở Quick Menu / AI Assistant.
- **Phím `T`**: Bật / Tắt hiển thị nhãn số `(01)` đến `(06)` trên khung vỏ máy ảo.
- **Phím `Q`**: Thoát máy ảo.

---

## 3. Kiến trúc Giả lập (Simulator Architecture)

1. **Giao diện Phần cứng & Hallmark Industrial Design (`sim_device_ui.c` & `sim_main.c`):**
   - Khung vỏ nhôm phay CNC nguyên khối anodized bạc matte (`CHASSIS_W=760, CHASSIS_H=1380`), bo góc R32 với viền vát kép dual-light chamfer.
   - Màn hình chìm 4-bit Grayscale EPD (`684 x 1216`), có rãnh bezel đổ bóng quang học chân thực.
   - Tỷ lệ khung `CANVAS_W=980, CANVAS_H=1510` đạt tỷ lệ chuẩn xác ~0.582 tương đương kích thước thực `71 × 122 mm`.
   - Nhãn callout số `01` - `06` màu cam san hô phong cách Bauhaus/Hallmark sang trọng, hỗ trợ phím `T` để chuyển đổi giữa chế độ hướng dẫn và máy thuần túy.
   - Thread-safe: bảo vệ main thread của macOS Cocoa khỏi xung đột AppKit event loop khi các tác vụ FreeRTOS chạy background.

2. **Cảm ứng & Nút cứng (`sim_touch.c`, `sim_hw.c`, `sim_device_ui.c`):**
   - Giả lập chip cảm ứng `CST836U` và các phím cảm ứng ngoài băng tần `Y=1600` (`UI_KEY_1`, `UI_KEY_2`, `UI_KEY_3`) kết nối trực tiếp với firmware gốc.
   - Giả lập PMU Pico Microcontroller (`read_pico_pmu`) truyền trạng thái nút nguồn, pin, đèn nền.
   - Bộ điều khiển debounce và mô phỏng phản hồi xúc giác (tactile amber flash) thời gian thực cho cả chuột lẫn bàn phím.

3. **Hệ thống Lưu trữ & VFS (`sim_sd.c` & `sim_vfs_hook.h`):**
   - Ánh xạ đường dẫn thiết bị `/sdcard/...` và `/flash/...` sang thư mục máy tính cục bộ `./storage/...`.
   - Sách đặt trong `sim/dpReader-sim/storage/sdcard/books/` sẽ tự động hiển thị trên Kệ sách.

4. **NVS Non-Volatile Storage (`nvs_shim.cpp`):**
   - Lưu trữ cấu hình hệ thống, độ sáng, cỡ chữ, tiến độ đọc sách dạng JSON key-value có hỗ trợ duyệt iterator (`nvs_entry_find`).

5. **Phông chữ Tiếng Việt & TTF (`sim_assets.c`):**
   - Nhúng trực tiếp binary symbol của `builtin.ttf` (hỗ trợ Tiếng Việt và các ngôn ngữ) thông qua clang assembly directives tương thích Apple arm64.
