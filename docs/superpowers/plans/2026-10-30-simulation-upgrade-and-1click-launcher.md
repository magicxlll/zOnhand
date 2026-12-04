# Kế Hoạch Triển Khai: Nâng Cấp Mô Phỏng Phần Cứng ~85%+ & Xây Dựng 1-Click App Launcher macOS

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Nâng cấp độ trung thực mô phỏng phần cứng của zOnhand từ ~70% lên ~85%+ (Frontlight 2 kênh quang học, Haptic Click Audio, SC7A20H Auto-rotation, E-Ink Ghosting/Anti-fade, Online Network Sockets) và xây dựng ứng dụng giao diện 1-Click (zOnhand Launcher) độc lập trên macOS để người dùng phổ thông khởi chạy, chọn firmware và kéo thả dữ liệu thẻ nhớ mà không cần mở terminal.

**Architecture:** 
- **Giai đoạn 1**: Mở rộng tầng shim SDL2/FreeRTOS/POSIX trong `sim/dpReader-sim/src/`: tích hợp bộ trộn ánh sáng Frontlight động (Cool/Warm), âm thanh tactile haptic qua Apple AudioToolbox, giả lập gia tốc kế SC7A20H xoay hướng chữ, mô phỏng lưu ảnh vật lý hạt mực E-Ink (ghosting) và socket mạng POSIX cho KoSync/OPDS.
- **Giai đoạn 2**: Xây dựng ứng dụng macOS native 1-Click (sử dụng Apple Swift/AppKit hoặc Webview Cocoa wrapper siêu nhẹ) với giao diện quản lý đa firmware profile (dpReader31, CloudZao, Custom Fork), hỗ trợ kéo thả sách/mod trực tiếp vào thẻ nhớ ảo, và nút bấm 1-click khởi chạy máy ảo tức thì.

**Tech Stack:** C11 / C++17, SDL2, SDL2_ttf, FreeType, POSIX Sockets, Apple Cocoa / AppKit, AudioToolbox, macOS Shell Scripts.

**Spec / Baseline Documents:**
- [Project_memory.md](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/Project_memory.md)
- [vendor/cloudzao/README.md](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/vendor/cloudzao/README.md)
- [sim/dpReader-sim/src/sim_main.c](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/sim/dpReader-sim/src/sim_main.c)

## Global Constraints
- Duy trì nguyên vẹn thư mục `vendor/` (read-only, không can thiệp code gốc firmware).
- Giữ vững tỷ lệ vật lý vàng 71 : 122 và khóa tỷ lệ co giãn Cocoa.
- Tuân thủ tiêu chuẩn thiết kế Hallmark: thẩm mỹ tối giản, không giật lag, phản hồi thời gian thực.
- Tất cả các tác vụ kết thúc bằng bài kiểm thử hồi quy tự động độc lập (`./sim/run.sh --test`).

---

## GIAI ĐOẠN 1: NÂNG CẤP MỨC ĐỘ MÔ PHỎNG PHẦN CỨNG LÊN ~85%+

### Task 1.1: Hoàn thiện mô phỏng Đèn nền quang học 2 kênh (Cool/Warm Frontlight)

**Files:**
- Modify: `sim/dpReader-sim/src/sim_hw.c:100-135`
- Modify: `sim/dpReader-sim/src/sim_device_ui.c:380-420`
- Modify: `sim/dpReader-sim/src/sim_main.c:240-260`

**Interfaces:**
- Consumes: `metalio_brightness()`, `metalio_warmth()`, `metalio_frontlight_enabled()`
- Produces: Dynamic dual-channel blend layer in `sim_device_ui_render()`

- [ ] **Step 1: Viết test case kiểm tra chuyển trạng thái Đèn nền**
  - Thêm kịch bản test trong `--test` mode của `sim_main.c`: kích hoạt bật đèn nền, tăng độ sáng, kiểm tra cờ `metalio_frontlight_enabled()` và lưu NVS.
- [ ] **Step 2: Hiện thực hóa lớp hòa trộn ánh sáng thực tế (Additive Optical Blend)**
  - Tách 2 dải màu LED:
    - Kênh ánh sáng lạnh (Cool daylight LED): RGB `(215, 235, 255)`
    - Kênh ánh sáng ấm (Warm amber candlelight LED): RGB `(255, 210, 130)`
  - Tính toán alpha tỉ lệ theo `intensity = brightness / 100.0` và `warmth_ratio = warmth / 100.0`.
- [ ] **Step 3: Gắn phím tắt điều khiển nhanh**
  - Phím `F`: Bật/Tắt đèn nền nhanh (`metalio_frontlight_toggle()`).
  - Phím `Shift + Up` / `Shift + Down`: Tăng / Giảm độ sáng đèn nền.
  - Phím `Shift + Right` / `Shift + Left`: Tăng / Giảm độ ấm màu.
- [ ] **Step 4: Chạy test & xác minh hình ảnh**
  - Chạy `./sim/run.sh --test` xác nhận đèn nền hoạt động và lưu ảnh chụp màn hình kiểm chứng.

---

### Task 1.2: Tích hợp Âm thanh Xúc giác thực tế (Haptic Click Sound)

**Files:**
- Modify: `sim/dpReader-sim/src/sim_hw.c:1-35`
- Modify: `sim/dpReader-sim/Makefile:25-32`

**Interfaces:**
- Consumes: macOS `AudioToolbox/AudioToolbox.h` -> `AudioServicesPlaySystemSound(1104)`
- Produces: `metalio_haptic_click()` phát âm thanh cơ học mỗi khi chạm màn hình hoặc bấm phím

- [ ] **Step 1: Cấu hình build liên kết với framework AudioToolbox**
  - Thêm `-framework AudioToolbox` vào `LDFLAGS` trong [Makefile](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/sim/dpReader-sim/Makefile).
- [ ] **Step 2: Hiện thực hóa `metalio_haptic_click()`**
  - Kiểm tra cờ `metalio_haptic_enabled()`.
  - Gọi âm thanh click hệ thống độ trễ cực thấp (<1ms) không block luồng xử lý chính.
- [ ] **Step 3: Liên kết sự kiện click với phản hồi haptic**
  - Kích hoạt click khi chạm vào các tab điều hướng, mở sách, bấm nút Home, bấm phím Vol+/Vol- và phím Nguồn.
- [ ] **Step 4: Kiểm thử âm thanh**
  - Chạy thử máy ảo, bấm các nút và xác nhận âm thanh phát ra giòn, nhẹ, đúng chất xúc giác e-reader cao cấp.

---

### Task 1.3: Mô phỏng Cảm biến trọng lực SC7A20H & Xoay Hướng đọc

**Files:**
- Modify: `sim/dpReader-sim/src/sim_main.c:240-260`
- Modify: `vendor/dpReader31/main/settings.h` (read reference)

**Interfaces:**
- Consumes: `app_settings_book_vertical()`, `app_settings_set_book_vertical(bool)`
- Produces: Phím `R` mô phỏng cảm biến SC7A20H đổi hướng xoay trang / chữ dọc

- [ ] **Step 1: Map phím tắt `R` với hàm cấu hình xoay hướng**
  - Khi người dùng bấm phím `R`: đảo trạng thái đọc dọc/ngang (`app_settings_set_book_vertical(!app_settings_book_vertical())`).
- [ ] **Step 2: Xử lý reflow lại trang sách đang đọc**
  - Đánh dấu màn hình dirty (`sim_display_mark_dirty()`) để LVGL và book layout engine tự động tái bố cục văn bản theo hướng mới.
- [ ] **Step 3: Kiểm tra chuyển đổi hướng đọc trong test tự động**
  - Bổ sung bước nhấn `R` trong `--test` mode, kiểm tra sách đổi layout không bị vỡ chữ.

---

### Task 1.4: Mô phỏng Vật lý hạt mực E-Ink (Bóng mờ Ghosting & Anti-fade Refresh)

**Files:**
- Create: `sim/dpReader-sim/src/sim_epd_physics.h`
- Create: `sim/dpReader-sim/src/sim_epd_physics.c`
- Modify: `sim/dpReader-sim/src/sim_display.c:1-80`
- Modify: `sim/dpReader-sim/Makefile:30-45`

**Interfaces:**
- Consumes: Framebuffer hiện tại và Framebuffer trước đó
- Produces: `sim_epd_apply_ghosting(uint8_t *fb, bool is_full_refresh)`

- [ ] **Step 1: Viết module tính toán lưu ảnh (Ghosting accumulator)**
  - Sau mỗi lần Partial Refresh (lật trang nhanh), giữ lại ~3-5% tàn dư điểm ảnh đen của trang trước để tạo cảm giác hạt mực vi nang thật.
- [ ] **Step 2: Xử lý chu kỳ quét sạch mực (Full Refresh / Anti-fade)**
  - Khi firmware gọi `update_display_full()` hoặc khi chuyển chương/thoát menu: nhấp nháy chuyển trạng thái (flash đảo đen-trắng) và xóa sạch 100% bóng mờ.
- [ ] **Step 3: Tích hợp công tắc bật/tắt hiệu ứng vật lý**
  - Mặc định cho phép người dùng tùy chọn: chế độ pixel hoàn hảo LCD hoặc chế độ mô phỏng mực thật (phím `G` để bật/tắt ghosting).
- [ ] **Step 4: Chạy kiểm thử tự động và xác minh**

---

### Task 1.5: Kết nối Mạng thật qua Host POSIX Socket (KoSync & OPDS Online)

**Files:**
- Modify: `sim/dpReader-sim/src/sim_stubs.c:1-60`
- Modify: `sim/dpReader-sim/src/sim_main.c:1-50`

**Interfaces:**
- Consumes: Host networking (POSIX sockets, `curl` hoặc `libcurl`)
- Produces: `kosync_auto_poll()`, `kosync_auto_submit()`, `http_client_fetch()`

- [ ] **Step 1: Thay thế stub KoSync bằng socket kết nối thật**
  - Mở cổng kết nối gửi nhận JSON tiến độ đọc tới server KoSync (hoặc localhost KoSync server).
- [ ] **Step 2: Cho phép tải sách qua OPDS online**
  - Kết nối tính năng duyệt danh mục sách OPDS trong tab Tủ sách trực tiếp tới kho sách trực tuyến.
- [ ] **Step 3: Xác minh kết nối mạng trong simulator**
  - Kiểm tra đồng bộ tiến độ sách và tải file sách về `./storage/books/`.

---

## GIAI ĐOẠN 2: XÂY DỰNG GIAO DIỆN 1-CLICK (APP LAUNCHER) CHO MACOS

### Task 2.1: Kiến trúc & Khung ứng dụng Launcher Native macOS

**Files:**
- Create: `launcher/zOnhand-Launcher.app` structure
- Create: `launcher/src/main.swift` (hoặc Cocoa lightweight WebView/SwiftUI launcher)
- Create: `launcher/build.sh`

**Interfaces:**
- Produces: Ứng dụng độc lập `zOnhand.app` chạy được trên bất kỳ máy Mac (Apple Silicon M1/M2/M3/M4 & Intel).

- [ ] **Step 1: Thiết kế giao diện Dashboard 1-Click theo tiêu chuẩn Hallmark**
  - Giao diện tinh gọn, thẩm mỹ Apple hiện đại:
    - Thẻ chọn phiên bản Firmware (Firmware Profile Selector).
    - Nút bấm lớn "Khởi Chạy Máy Ảo" (Launch Simulator).
    - Nút tắt "Mở Kệ Sách SD Card" (Open Storage in Finder).
    - Nút "Cập Nhật Firmware Mới Nhất" (Sync / Rebuild).
- [ ] **Step 2: Viết mã nguồn Swift khởi chạy subprocess**
  - Gọi thực thi binary `dpReader_sim` ngầm định, kiểm tra trạng thái tiến trình và xử lý thoát an toàn.
- [ ] **Step 3: Biên dịch nhúng icon ứng dụng Retina cao cấp**
  - Tạo bộ icon `.icns` từ hình render sản phẩm Metalio E-Ink 4.7 Plus.

---

### Task 2.2: Hệ thống Firmware Profiles (Đa Firmware)

**Files:**
- Create: `launcher/profiles.json`
- Modify: `launcher/src/profile_manager.swift`

**Interfaces:**
- Profiles:
  - `dpReader31`: Firmware đọc sách tiếng Việt v1.1.9-vn ổn định.
  - `CloudZao`: Firmware AI Assistant, Baiwen voice, Checklist.
  - `Custom`: Bản mod tuỳ chỉnh của người dùng từ thư mục cục bộ.

- [ ] **Step 1: Định nghĩa cấu hình Profile**
  - Tên hiển thị, mô tả tính năng, đường dẫn binary, tham số khởi chạy.
- [ ] **Step 2: Xây dựng menu dropdown chọn profile trực quan**
  - Người dùng click chọn profile -> Launcher tự động trỏ tới bản build tương ứng.

---

### Task 2.3: Tính năng Kéo Thả Cài Đặt (Drag-and-Drop Mod/Book Installer)

**Files:**
- Modify: `launcher/src/drop_zone.swift`

**Interfaces:**
- Input: Kéo thả file `.epub`, `.txt`, `.ttf`, hoặc thư mục mod `.zip` vào cửa sổ Launcher
- Action: Tự động phân loại và copy vào đúng thư mục `./storage/books/`, `./storage/fonts/`, hoặc phân vùng mod tương ứng.

- [ ] **Step 1: Xử lý sự kiện kéo thả file trên AppKit window**
  - Nhận diện đuôi file (`.epub`, `.txt`, `.ttf`, `.otf`, `.zip`).
- [ ] **Step 2: Tự động tổ chức file vào thẻ nhớ ảo SD**
  - Hiện thông báo thành công "Đã thêm 3 cuốn sách vào Kệ sách máy ảo".

---

### Task 2.4: Đóng gói Độc lập 1-Click (Standalone Distribution Package)

**Files:**
- Create: `dist/create_dmg.sh`
- Create: `zOnhand-Setup-1Click.command`

**Interfaces:**
- Produces: File cài đặt `.dmg` hoặc thư mục `.app` double-click chạy ngay cho người dùng cuối mà không cần cài Xcode hay Homebrew.

- [ ] **Step 1: Đóng gói dylib liên kết tĩnh (bundle dependencies)**
  - Sử dụng `@rpath` / `dylibbundler` để nhúng sẵn `libSDL2`, `libpng`, `libfreetype` vào trong `.app/Contents/Frameworks/`.
- [ ] **Step 2: Viết script tự động nén DMG có phông nền hướng dẫn**
  - Người dùng chỉ cần kéo `zOnhand.app` vào thư mục `Applications`.
- [ ] **Step 3: Kiểm thử độc lập trên môi trường máy Mac sạch (không có tool dev)**
  - Đảm bảo click đúp là mở máy ảo ngay lập tức.
