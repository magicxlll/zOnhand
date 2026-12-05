# Rules dự án zOnhand

> Mọi phiên (human hay agent) làm việc trong repo này phải tuân thủ. Đọc `Project_memory.md` trước, đọc `docs/spec-phase-1.md` khi bắt đầu làm.

## 1. Nguyên tắc bất di bất dịch

1. **Firmware source CloudZao (`vendor/cloudzao/`) KHÔNG được sửa** trừ khi task ghi rõ "phải sửa" + có approval của user. Mục tiêu là "chạy fw thật, shim phần cứng bên dưới."
2. **Không "đoán" GPIO/behavior** — mọi input mapping, behavior, partition offset phải trích từ source (pin SHA trong `docs/spec-phase-1.md` §9). Source code là ground-truth, không phải ảnh marketing (trừ kích thước vật lý 71×122×7.8mm).
3. **Cùng commit = cùng hành vi:** bất kỳ build sim nào phải giữ `idf.py build` (bản flash thật) pass. Đừng phá pipeline gốc vì sim.
4. **Đã kiểm chứng trên máy thật Metalio E-Ink 4.7 Plus (`ESP32-S31`) từ `v0.0.7` (`2026-12-06`)** — mọi tính năng mới vừa phải qua Simulator E2E vừa phải đạt đủ cổng kiểm định máy thật tại Rule #7 và `Project_memory.md` §9.
5. **Không commit token/secret.** Token gh nằm trong `.git/.git-credentials-local` (ngoài working tree, đã chmod 600). `gh` CLI không authenticate được (token thiếu scope `read:org`) — dùng `git` HTTPS trực tiếp.
6. **Luật Kho Icon E-Ink 4 Nhóm (Bắt buộc cho mọi UI/UX firmware):**
   - **Lucide Icons** (`tools/icons/lucide/`): Thanh trạng thái (Status bar: Pin/sạc, Wi-Fi, Bluetooth, Giờ).
   - **Phosphor Icons** (`tools/icons/phosphor/`, bản `Fill` & `Duotone`): Thanh điều hướng dưới cùng (Bottom Nav), Thư viện, Đang đọc, Thành tích.
   - **Tabler Icons** (`tools/icons/tabler/`): Menu cài đặt chi tiết & Bảng dàn trang (Font, Lề trang, Đèn nền, Làm mới, Kết nối).
   - **Pixelarticons** (`tools/icons/pixelarticons/`, Nearest-Neighbor 1-bit không AA): Thông báo nhỏ (Popup/Dialog/Lock) & Chế độ tiết kiệm pin / Nguồn.
   Mọi thay đổi icon phải vendor SVG gốc và chạy `python3 firmware/zonhand-os/tools/gen_ui_icons.py --board all` + `ui_icon_generator_host_test.py`.
7. **Luật Chuẩn Vàng Build & Flash Máy Thật (Bắt buộc từ `v0.0.7+`, chi tiết tại `Project_memory.md` §9):**
   - Luôn build bằng `ESP-IDF v6.1` (`IDF_PATH="$HOME/esp/esp-idf"`), giữ `16 MB DIO @ 80 MHz`, `PROJECT_NAME = "Kiikoread_Metalio_S31"`, và bảng phân vùng **`256 KiB NVS @ 0xFB0000` + `storage 5,760 KiB @ 0xA10000`** (`boards/metalio47/partitions.csv`).
   - **CẤM** biến/mảng cục bộ `> 512 B` trên stack (`CONFIG_ESP_MAIN_TASK_STACK_SIZE = 24,576 B`); dùng PSRAM (`heap_caps_calloc`) hoặc `EXT_RAM_BSS_ATTR`, và task giải mã `minimp3` phải có `>= 28,672 B` stack PSRAM.
   - Trước mỗi bản phát hành bắt buộc qua đủ cổng: `build_zonhand.py` -> `verify_zonhand_release.py` -> **RISC-V ELF full-prologue stack audit** (`dpReader.elf`, boot chain `< 10 KB`, mỗi hàm `< 4 KB` / `-Wframe-larger-than=2500`) -> `sim/test_zonhand.sh` -> `pack_1click_installer.sh`.
   - Công cụ Web Serial (`web/flasher/`) **BẮT BUỘC mặc định `115,200 baud (Stub)`** (đã kiểm chứng `460,800 baud` lỗi không nạp được trên máy thật Metalio 4.7 Plus).

## 2. Workflow bắt buộc

- **Trước khi code task nào:** đọc task đó trong `docs/spec-phase-1.md` §4 (Est, files chạm, acceptance).
- **Sau mỗi task/debug:**
  1. Cấp mã debug tuần tự tăng dần bắt đầu từ **`zOnhand v0.0.1`** (`v0.0.2`, `v0.0.3`…) và ghi 1 mục vào `docs/DEBUG_LOG.md` + nêu rõ `Debug Build: zOnhand vX.Y.Z` trong báo cáo (không đổi `PROJECT_NAME = "Kiikoread_Metalio_S31"` để giữ OTA).
  2. commit (msg conventional: `feat(sim): T3 EPD SDL2 renderer`, `fix(sim): ...`, `docs: ...`).
  3. `git push origin main`.
  4. cập nhật `Project_memory.md` (gì đã chạy, gì đã fix, gì còn dở, next action).
  5. đánh dấu `[x]` task trong `docs/spec-phase-1.md` §4.
- **Khi gặp blocker (B1–B7 trong spec):** ghi rõ trong `Project_memory.md` + escalate user, không tự "bỏ qua" bằng cách sửa fw hoặc đổi kiến trúc (trừ khi spec ghi rõ).

## 3. Phạm vi phase (đừng vượt)

- Phase 1 (hiện tại): boot → EPD → keys/touch → reading → settings + NVS/RTC/gauge. **Không** Wi-Fi/cloud, **không** AI voice, **không** BT audio, **không** frontlight — đó là Phase 2/3, T11+.
- Web/WASM/iOS/Windows: **out of scope hoàn toàn** cho Phase 1.

## 4. Style code

- C++ (fw) giữ style fw (4-space, `constexpr`, ESP_LOG*). Shim host: C++17, STL (`std::mutex`, `std::thread`, `std::condition_variable`), không thêm dependency ngoài SDL2 + CMake.
- Mỗi shim file (S1–S12 trong spec §3.2) là 1 module, không trộn lẫn API.
- Comment giải thích "tại sao" (đặc biệt mapping GPIO), không "cái gì."
