# zOnhand — Project Memory

> File này là memory cục bộ của dự án. Mọi phiên bắt đầu phải đọc file này + `docs/` để nắm context. Cập nhật liên tục sau mỗi debug.

## 1. Project Summary

**zOnhand** = trình máy ảo cho máy đọc sách **Metalio E-INK 4.7 Plus** (ESP32-S31 RISC-V, 16MB flash, EPD ED047TC2 4.7" e-paper, 684×1216).

Mục tiêu (chốt 2026-10-28, sau phỏng vấn intent):
1. **VM kiểu crosspoint-simulator**: compile source fw **CloudZao/Metalio-E-INK4-Plus** (ESP-IDF v6.1, LVGL, MIT) native, chạy trong SDL2 trên **macOS** — firmware không sửa code, shim phần cứng.
2. **RickyOS-Plus-1.2.9-full.bin** (đã có trong repo, 16.7MB): binary đóng → không chạy được trên VM. Vai trò: "spec sống" — REA phân tích (strings/regions/handoffs) + demo công khai → **đề xuất danh sách tính năng, user review từng mục** → spec + test scenarios chạy trên VM.
3. **Step 2 (sau khi VM đạt):** fork CloudZao thành nhánh mới, custom tính năng kiểu RickyOS, mỗi tính năng verify bằng test scenario trong VM trước.

## 2. Chốt kỹ thuật

- Kiến trúc: **SDL2 native + shim ESP-IDF host-sim** (giữ pipeline build ESP-IDF v6.1 gốc, thêm env host-sim bên cạnh). Không WASM/browser. Không QEMU binary-level.
- Pha 1 (đang làm): boot → hiển thị EPD (full + partial refresh, dither) → phím vật lý (3 trái + 2 phải + núm xoay, map GPIO thật từ `main/boards/metalio-e-ink4-plus/config.h`) + touch FT6336 (I2C 0x38) → đọc sách (lưới bìa 3×3 → chi tiết → nội dung; .epub/.txt/.ebook) → settings tối thiểu + NVS/RTC/gauge.
- Tiêu chí "thông" pha 1: cùng commit → cùng hành vi với máy thật. File SD thật đặt vào thư mục sim đọc được.
- Pha 2: Wi-Fi/cloud/USB MSC. Pha 3: AI voice, BT audio, frontlight, checklist.
- Out of scope hiện tại: chạy binary .bin đóng; Web/iOS/Windows.
- **User chưa có máy thật** → baseline hành vi = docs CloudZao + code + bằng chứng RickyOS (đã chạy tốt trên máy thật).

## 3. HW Metalio E-INK 4 Plus (để shim đúng)

| Linh kiện | Chi tiết | Ghi chú shim |
|---|---|---|
| MCU | ESP32-S31 (RISC-V), 16MB flash, Octal PSRAM @200MHz | QEMU không support → shim source-level |
| Display | ED047TC2, 4.7", 1216×684 native (UI 684×1216 portrait), EPDiy + TPS65185 PMIC | framebuffer only, full/partial refresh, dither |
| Touch | FT6336U capacitive, I2C 0x38 | map tọa độ host→device |
| Phím (đã verify source 2026-10-28) | **BOOT** (nút cảm ứng tròn dưới cạnh trái, "Physical Buttons") = GPIO61, IRQ; **VOL+/VOL-/POWER** (cạnh phải) = TCA9555 P10/P11/P17 (I2C 0x20); P13 = pulse lệnh tắt máy (OUTPUT, không phải nút); TCA INT = GPIO2 | **KHÔNG có núm xoay** — đối chiếu với ảnh marketing: 4 nút cảm ứng/physical = BOOT+VOL+POWER; "núm giữa" 2 cụm phải trên ảnh = P13 pulse = không bấm được. Virtual keys (vạch 1/2/3 cạnh phải, "Virtual Buttons"): FT6336 báo điểm OUT-OF-BAND Y=1600, X=100/200/300 → HOME/PREV/NEXT (không phải phần cứng thật) |
| Frontlight | Dual cool/warm, GPIO6/7, YX6016N | pha 3 |
| Audio | I2S mic+speaker qua BT chip (UART AT GPIO39/38) | pha 3, stub no-op |
| SD | microSD SDMMC 4-bit GPIO20-25 | thư mục host `./fs_/` |
| Wifi/BT | Wi-Fi on-chip; BT via UART AT | pha 2 |
| Sensors | SC7A20H, PCF8563 RTC, BQ27220 fuel gauge | RTC/gauge trong pha 1, accel pha 3 |
| Khác | Vibration motor, TCA9555 IO expander (0x20), USB MSC | MSC pha 2, haptics stub |
| Kích thước (ảnh #5) | 71 × 122 × 7.8 mm, 4.7" | dùng làm tỷ lệ khung thiết bị trong SDL window |

## 4. Status / Next Actions

- [x] Intent chốt, REA phân tích 4 nguồn (REA, reader-simulator, CloudZao, RickyOS install page)
- [x] Ảnh marketing thiết bị + phím vật lý đã chụp (source cho spec input mapping)
- [x] **Bước 1 (2026-10-28): Clone CloudZao về `vendor/cloudzao/`, đọc `config.h` + `metalio_keys.cc` + `lv_adapter_epdiy.cc` → có GPIO/IO map thật (xem §3 — sửa theo source, bỏ giả định "núm xoay")**. Node v26.12.1 (đủ cho REA), gh token scope bị giới hạn nhưng git HTTPS OK.
- [x] **Spec/plan/tasks + skills + rules + ADR + ref scans** (docs/, .claude/, README, file này) — đã commit+push lần đầu lên `magicxlll/zOnhand` (commit aeb2467)
- [x] **ESP-IDF v6.1 install ở `~/esp/esp-idf`** (Python 3.14 env, target `esp32s31` được hỗ trợ chính thức — B4 hạ cấp). BUILD FW THẬT fail: thiếu managed components `78__uart-uhci`, `espressif__iot_eth` (không có trong `main/idf_component.yml`) → **chờ user decide** (thêm dep + vendor file, hay chấp nhận baseline = harness native).
- [x] **T1 XONG (commits 5a5e2ea, ab73f2a):** harness native `ebook_sim` build + CHẠY thật trên macOS (SDL2, LVGL v9.5, đọc .ebook 1 chapter, >7s clean). Vá 5 chỗ trong `sim/`. Crash SIGSEGV đã fix (root cause: font `.ef` upstream là symlink hỏng → sửa symlink về `vendor/cloudzao/tools/epdfont/MiSans-Light/`). `sim/run.sh` launcher end-to-end.
- [x] **T3 XONG (cbe38a6):** panel **684×1216** (E-Ink4 Plus) thay harness mặc định 480×800.
- [x] **T4 XONG (7e10f53):** input shim — register `lv_sdl_mouse_create`+`lv_sdl_keyboard_create`; phím `←↑a k`=prev, `→↓d j`=next.
- [x] **T5 XONG (71fc056):** virtual-key strip (3 vạch cam HOME/PREV/NEXT trên bezel phải, đúng FT6336 out-of-band) + phím `H`=về trang 1. Display 728×1216 (panel 684 + strip 44).
- [x] **REA `.bin` XONG (09:15):** `docs/feature-list-recommended.md` (đã commit ở 795d606). Phát hiện: .bin = **CrossPoint Reader rebrand (RickyOS), Arduino-ESP32 RC1, KHÔNG cùng codebase** `vendor/cloudzao`. Tính năng riêng (WeRead/KOReader sync, OPDS, gamification, Gomoku, WAV) = Phase 2/3.
- [x] **T2' XONG:** app shell host (Home=lưới thư viện sách + Settings=chọn 字号 qua `.ef` thật) trên `BookSession` thật. Đủ 5 mục: impl `book_reader_show_home`/`settings`, input mode-aware (Home/Settings/Reader), font resolution an toàn + fallback, boot default -> Home, verify end-to-end qua `ebook_test` và `run.sh` (Home hiện sách → Enter mở → đọc J/K/H → Settings đổi font 25→30 render to hơn).
- [x] **T2-full XONG (theo D3, chuỗi shim 1 commit/shim):**
  - [x] `sim/shim/freertos/` — `xTaskCreate`→`std::thread`, `vTaskDelay`, `xEventGroup`, `xQueue`, `xSemaphore`, `esp_timer` (periodic/once via timer thread), `esp_err_to_name`. Đã test PASS 100% qua `test_freertos_shim` (commit `e9464a4`).
  - [x] `sim/shim/nvs/` — `nvs_*` (get/set str, i32, u8, blob, erase, commit, flash_erase) → file-based persistent storage (`$ZONHAND_NVS_DIR` hoặc `~/.zOnhand_sim/nvs/*.dat`). Đã test PASS 100% qua `test_nvs_shim` (commit `b4f7d34`).
  - [x] `sim/shim/wifi_audio_ota_noop/` — `board.StartNetwork()` no-op, audio no-op, OTA skip, `esp_wifi` / `esp_netif` / `esp_random` / `esp_chip_info` / `esp_app_desc` stubs. Đã test PASS 100% qua `test_wifi_audio_ota_shim` (commit `657f76a`).
  - [x] Boot `Application::Start()` thật (verify log boot khớp source `vendor/cloudzao/main/application.cc:1331`) qua `sim/shim/application_boot/test_boot_application` PASS 100% (boot flow, NVS, status bar, MainEventLoop thread scheduling, esp_timer periodic clock ticks). Không sửa 1 dòng code nào trong `vendor/`.
- [x] **Hardware Shim — TCA9555 & Keys (T4):** `sim/shim/hardware/tca9555_keys/` mô phỏng TCA9555 IO expander (I2C 0x20) + BOOT button (GPIO61, IRQ). Link trực tiếp với code gốc `vendor/cloudzao/main/boards/metalio-e-ink4-plus/input/metalio_keys.cc`. Đã verify PASS 100% qua `test_tca9555_keys` (VOL+ P10 down/up edge, VOL- P11 down/up edge, POWER P17 short click, POWER long press >=3000ms triggering shutdown pulse on P13, BOOT GPIO61 interrupt, vibration motor control, pulse train count).
- [x] **Hardware Shim — Battery Gauge & RTC (T6 subset):** `sim/shim/hardware/power_rtc/` mô phỏng BQ27220 Fuel Gauge + PCF8563 RTC + MetalioRtc HAL + MetalioPeriph_StartSystemMonitor. Link trực tiếp với file gốc `vendor/cloudzao/main/boards/metalio-e-ink4-plus/periph/metalio_rtc.cc` và `metalio_sys_mon.cc`. Đã verify PASS 100% qua `test_power_rtc` (default 70% 3850mV discharging, dynamic state update 92% 4180mV charging, host RTC time reading, custom time injection, system monitor background task logging CPU/RAM/Battery metrics).
- [x] **Interactive Emulator Integration (T2' + NVS + HW Keys + Top Status Bar + Standby Mode):** tích hợp toàn diện NVS persistence, physical keys mapping (P/p: Standby toggle, B/b: Home, VOL+/VOL- navigation & page turn), top status bar (pin BQ27220, đồng hồ PCF8563, tên màn hình), và màn hình chờ Standby (wallpaper e-paper, đồng hồ lớn, thông số pin, wake on any key). Đã verify PASS 100% 7 bước qua `test_t2_shell` (commit `ca9fbe9`).
- [x] **Phase 1 Master Verification Suite (`sim/test_phase1.sh`):** bộ kiểm thử tự động một lệnh chạy qua cả 5 module: Interactive Emulator -> TCA9555 & Keys -> BQ27220 & RTC -> Micro-unit Shims -> Firmware Boot `Application::Start()`. PASS 100% Green (commit `f0f3c2a`).
- [x] **dpReader31 Native macOS Simulator (`sim/dpReader-sim/`):**
  - Clone repo firmware chính thức hoạt động trên máy thật: `https://github.com/dephia31/dpReader31.git` vào `vendor/dpReader31/` (READ-ONLY, không sửa bất kỳ dòng code nào trong vendor). Cập nhật phiên bản mới nhất **`v1.1.9-vn`** (tối ưu PSRAM, FreeType monochrome hinting, KoSync auto-sync).
  - Hoàn thiện trình giả lập native macOS arm64 (`sim/dpReader-sim`):
    - Đồ họa: EPDiy 4bpp Grayscale framebuffer 684×1216, cửa sổ SDL2 800×1216 tích hợp thanh bezel 4 phím cứng Metalio (POWER, VOL+, VOL-, AI).
    - Cảm ứng: I2C CST836U chạm & vuốt mượt mà.
    - Lưu trữ: VFS hooking trong suốt chuyển hướng `/sdcard/...` và `/flash/...` sang `./storage/`.
    - Phông chữ & Assets: Assembly arm64 embedding nhúng `builtin.ttf` hỗ trợ tiếng Việt đầy đủ.
    - NVS Shim: Key-value store hỗ trợ đầy đủ iterators (`nvs_entry_find`) phục vụ quét sách và lưu tiến độ đọc.
    - Thread-safety: Main thread guard trong `vTaskDelay` loại bỏ hoàn toàn lỗi crash macOS Cocoa `nextEventMatchingMask`.
  - Đã kiểm tra tự động và thủ công PASS 100%: 4 tab chính (Trang chủ, Kệ sách, Tệp tin, Cài đặt), mở sách (sample.txt, epub), căn lề layout trang, lật trang phím cứng VOL-, phím tắt AI & POWER.
  - Launcher click đúp chạy ngay: `Chay_dpReader.command`, `Mo_May_Ao.command`, `sim/run.sh`.
- [x] **Hallmark Design & Khóa Tỷ lệ 71:122 theo Render Sản Phẩm (2026-10-30):**
  - Chuẩn hóa ngoại hình máy ảo theo đúng ảnh render sản phẩm thực tế (71mm × 122mm × 7.8mm):
    - Tỷ lệ 2 cạnh chuẩn xác tuyệt đối `71 : 122` (Logical canvas: `CANVAS_W=852, CANVAS_H=1464`, cửa sổ desktop: `497 x 854`).
    - Khóa tỷ lệ kéo giãn cửa sổ (Aspect Ratio Lock): Tích hợp Cocoa API `[nswin setContentAspectRatio:NSMakeSize(71, 122)]` & `[nswin setAspectRatio:NSMakeSize(71, 122)]` kết hợp bộ lọc `SDL_WINDOWEVENT_RESIZED`. Khi người dùng kéo góc hoặc cạnh, máy ảo tự động co giãn đồng thời 2 cạnh theo đúng tỷ lệ 71 : 122, ngăn chặn hoàn toàn méo hình.
    - Khung viền Render (Bezel): Tạo texture unibody nguyên khối (`assets/metalio_chassis_render.png` và nhúng `src/chassis_asset.h`) chuẩn xác:
      - Cạnh trên chuẩn hướng (top is top), các góc bo CNC chamfer đối xứng hoàn hảo, sạch sẽ 100% không dính text hay thanh trạng thái ảo bị ngược.
      - Cạnh dưới (chin) tích hợp nút tròn Home cảm ứng và 2 viên nhộng Prev/Next.
      - Phím bấm cạnh phải (Power, Vol+/Vol-, AI) nhô ra trực tiếp với hiệu ứng kim loại vát khối 3D (chamfer highlight, drop shadow) và **loại bỏ hoàn toàn vạch nền trắng** để nổi khối sắc nét.
      - Nền ngoài máy ảo: Studio dark tone (`#222428`) tôn vinh thân máy kim loại trắng ngọc trai và các phím cam anodized.
    - Màn hình hiển thị: Đặt chính xác tại `(X=84, Y=96, W=684, H=1216)`, hiển thị trực tiếp nội dung fw thật (4bpp Grayscale E-Ink) với cảm ứng trực tiếp (chạm lật trang, duyệt menu, chọn sách, gõ phím).
  - Map đầy đủ các nhóm phím và điều hướng toàn diện:
    - (1) Nhóm phím cứng:
      - Nút Nguồn: Cạnh phải trên (`sim_hw_inject_power()`, phím `P` / `Esc`; giữ im >1.5s kích hoạt menu Nguồn Shutdown/Sleep `READ_PICO_PMU_KEY_LONG`).
      - Nút Tăng/Giảm âm lượng: Rocker cạnh phải giữa (`sim_hw_inject_volume(+1)` và `-1`, lật trang tới/lui khi đọc sách, phím `Up`/`Down`, `K`/`J`, `PageUp`/`PageDown`; giữ im tự động lặp mượt mà mỗi 220ms).
      - Nút AI: Cạnh phải dưới (`sim_hw_inject_ai(METALIO_AI_SHORT)` mở Quick Menu AI / AI Q&A, phím `A` / `M`; giữ im >800ms kích hoạt `METALIO_AI_LONG`).
    - (2) Nhóm phím cảm ứng & Điều hướng về Trang chủ (Home):
      - Cảm ứng màn hình: Chạm trực tiếp; giữ im chuột trên màn hình truyền liên tục trạng thái chạm để chọn văn bản hoặc menu ngữ cảnh.
      - Phím Home cảm ứng (Nút tròn cam cằm dưới trái, phím `H`, `Escape`, `B`): Luôn đảm bảo quay về Trang chủ từ bất kỳ đâu (khi đang đọc sách, tự động điều hướng thoát về kệ sách và chuyển sang tab Trang chủ).
      - Phím Lật trang lui (Prev): Viên nhộng cằm dưới phải bên trái (`UI_KEY_1` tại `x=200, y=1600`, phím `[` / `,` / `Left`).
      - Phím Lật trang tới (Next): Viên nhộng cằm dưới phải bên phải (`UI_KEY_3` tại `x=300, y=1600`, phím `]` / `.` / `Right`).
    - Phản hồi xúc giác quang học thời gian thực: Phím sáng rực rỡ đúng viền khối tại thời điểm nhấn giữ và **tắt đi ngay lập tức khi thả tay**, không có độ trễ hay khối vuông che khuất.
    - Nhãn chỉ dẫn phím tắt (callout badges) có thể bật/tắt linh hoạt bằng phím `T` (mặc định ẩn).
  - Kiểm thử tự động `./sim/run.sh --test` PASS 100% tất cả các nút, giữ phím (hold), lật trang, và thoát đọc sách về Trang chủ, xuất ảnh [docs/ref/simulator_device_hallmark.png](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/docs/ref/simulator_device_hallmark.png).
- [x] **Nâng cấp mức độ mô phỏng phần cứng lên ~85%+ (Giai đoạn 1 - 2026-10-30):**
  - **Đèn nền quang học 2 kênh (Dual-channel Frontlight)**: Tích hợp logic PWM 2 kênh độc lập (Daylight Cool LED `215, 235, 255` & Candlelight Amber Warm LED `255, 210, 130`) trong `sim_hw.c` và hiển thị pha trộn quang học additive trong `sim_device_ui.c`. Bật/tắt nhanh bằng phím `F`.
  - **Phản hồi âm thanh gõ xúc giác (Haptic Tactile Click)**: Liên kết `AudioToolbox` framework trên macOS với `AudioServicesPlaySystemSound(1104)`, tái hiện âm thanh click cơ học tức thì (<1ms) cho mọi thao tác bấm phím vật lý, chạm màn hình và lật trang.
  - **Mô phỏng trọng lực SC7A20H & Hướng đọc chữ (Orientation Reflow)**: Tích hợp cảm biến gia tốc và lật hướng đọc ngang / dọc bằng phím `R`.
  - **Mô phỏng vật lý hạt mực điện tử (E-Ink Physics & Ghosting Simulator)**: Xây dựng bộ gia tốc lưu ảnh vi hạt (ghosting accumulator buffer `s_ghost_buffer`) trong `src/sim_eink.c` và `src/sim_eink.h`:
    - Lật trang cục bộ (partial refresh) tạo vệt mờ mực tồn lưu tự nhiên (~15% opacity).
    - Làm tươi toàn phần (anti-fade full refresh) kích hoạt chu kỳ đảo chiều điện tích DC-balance (waveform blink: Invert -> White -> Sharp settled image) và xóa sạch 100% hiện tượng lưu ảnh.
    - Phím tắt `G` cho phép bật/tắt chế độ vật lý E-Ink tức thì.
  - **Socket mạng Host cho KoSync & OPDS (Host Network Bridge)**: Kết nối API mạng với macOS socket và `curl` để đồng bộ tiến độ đọc sách KoSync và tải sách online từ thư viện mở OPDS.
- [x] **Giao diện 1-Click (App Launcher) cho macOS (Giai đoạn 2 - 2026-10-30):**
  - Xây dựng ứng dụng native macOS Swift AppKit: `zOnhand.app` (nằm trực tiếp tại thư mục gốc dự án) và script `Mo_May_Ao.command`:
    - **Bộ chọn hồ sơ firmware (Profile Selector)**: Hỗ trợ chọn giữa `dpReader31 (Tiếng Việt v1.1.9-vn)`, `CloudZao Metalio Plus (AI & Checklist)`, hoặc `Custom Firmware / Virtual SD`.
    - **Khu vực kéo thả 1-Click (Dropzone)**: Cho phép kéo thả trực tiếp file `.bin` (Firmware), `.epub` / `.txt` (Sách), hoặc `.ttf` (Phông chữ) vào cửa sổ launcher; hệ thống tự động phân tích header, kiểm tra magic byte `0xE9`, và cài đặt tự động vào đúng thư mục thẻ nhớ ảo `storage/`.
    - **Nút bấm 1-Click**:
      - `🚀 KHỞI CHẠY MÁY ẢO`: Chạy máy ảo ngay lập tức không cần mở Terminal.
      - `📂 Thẻ SD`: Mở thư mục `storage/` trong Finder chỉ với 1 click.
      - `🔄 Làm Mới`: Tự động biên dịch lại mã nguồn khi có thay đổi.
      - `Nhật ký hoạt động (Console Log)`: Hiển thị trực tiếp log hoạt động của máy ảo ngay trong giao diện Launcher.
  - Đã đóng gói thành bundle `zOnhand.app` chuẩn macOS (Info.plist, executable arm64 native).
- [ ] **Chờ user review:** danh sách tính năng RickyOS trong `docs/feature-list-recommended.md` (quyết Phase 2 scope).

### Decision (user chốt 2026-10-29, bản đầy đủ)
- **D1 — Cấu trúc VM: "(a) + rail [khuyến nghị]"** — mở rộng harness `ebook-emulator` ĐÃ chạy (demo nhanh), nhưng mọi shim (phím/touch/SD/NVS) viết **theo kiến trúc host-shim** (`sim/shim/`) để sau này đóng thành `sim/` sạch. Không viết lại từ 0.
- **D2 — Build fw thật: "bo qua, chạy VM trước"** — chưa có máy thật để so. Lùi `idf.py build` (thiếu `78__uart-uhci` + `espressif__iot_eth`) sang sau. (Ghi chú: `78/uart-uhci` CÓ trên GitHub `https://github.com/78/uart-uhci`; `espressif/iot_eth` KHÔNG public — cần user chỉ nguồn nếu after decide build thật.)
- **D3 — T2: "T2' rồi T2-full [khuyến nghị]"** — trước: app shell host (Home + Settings trên BookSession thật, ~1 ngày); sau: chuỗi shim FreeRTOS/NVS/wifi → boot `Application::Start()` thật.

## 5. Blockers & Open Questions

- **gh token của `magicxlll` thiếu scope `read:org`** → `gh` CLI không auth được; **git HTTPS OK** (token repo-local `.git/.git-credentials-local`, KHÔNG commit). Backup chạy qua `git push`.
- `RickyOS-Plus-1.2.9-full.bin` là **không phải** fw chính thức phát hành (trang demo ghi "chính thức chưa phát hành") — vật phẩm tham khảo.
- CloudZao fw AI voice (Baiwen) cần Wi-Fi/MQTT/WebSocket — pha 2, stub no-op trong pha 1.
- **Build fw thật (baseline) fail — BO QUA theo D2 (chốt 2026-10-29):** thiếu managed components `78__uart-uhci` + `espressif__iot_eth` (REQUIRES `main/CMakeLists.txt:230` nhưng KHÔNG có trong `main/idf_component.yml`; `managed_components/` ship thiếu). Lùi sang sau. `78/uart-uhci` CÓ trên GitHub; `espressif/iot_eth` KHÔNG public (cần user chỉ nguồn nếu after decide build thật).
- **Chờ user review REA:** danh sách tính năng RickyOS trong `docs/feature-list-recommended.md` (WeRead/KOReader/OPDS/gamification/Gomoku/WAV) → quyết Phase 2 scope.

## 5b. Phát hiện từ source (đúng 100%, dùng cho spec — không được thay bằng đoán)

- **4 nút cảm ứng/physical thật:** BOOT (nút tròn dưới cạnh trái, GPIO61, IRQ BOTHEDGE) · VOL+ (TCA P10) · VOL- (TCA P11) · POWER (TCA P17, idle high). Không có núm xoay/scroll wheel.
- **TCA P13 = pulse output** (PWR_PULSE, 15×100ms) do code phát ra để lệnh tắt máy — không phải nút. Nút "giữa" trên ảnh marketing = P13 = không bấm được.
- **3 Virtual Keys ("Virtual Buttons" = 3 vạch cam cạnh phải)** là FT6336 báo điểm **ngoài vùng màn hình** (Y=1600, X=100/200/300) → vk_home/vk_prev/vk_next, không phải phần cứng.
- **VOL+/VOL- = page_prev/page_next khi đang đọc (đúng ảnh: cạnh phải "dễ cảm nhận" = lướt trang), mới = volume khi ở menu** — semantic kép từ code `lv_adapter_epdiy.cc`.
- BOOT long = shutdown; POWER short = màn hình tắt/đánh thức; VOL+ long = vol max (hoặc page_prev liên tục khi đọc); VOL- long = mute (hoặc page_next).
- **TCA9555 expander** (I2C 0x20, INT=GPIO2) phải được mô phỏng chính xác trong simulator (mỗi phím = bit port).

## 6. File Map (thực tế hiện tại)

- `README.md` — doc chính
- `docs/` — ADRs, intent, spec pha 1 (`spec-phase-1.md`), `feature-list-recommended.md` (REA, chưa commit), **`handoff-2026-10-29.md` (báo cáo chi tiết + prompt phiên sau)**, `ref/` (source-scan ground truth)
- `.claude/skills/` + `.claude/rules/` — skill + rules dự án
- `Project_memory.md` — file này (repo root)
- `vendor/cloudzao/` — source fw (READ-ONLY; HEAD pin `2f55cb1`; gitignored khỏi backup repo)
- `vendor/dpReader31/` — firmware Metalio E-Ink 4 Plus Tiếng Việt v1.1.6-vn (READ-ONLY; gitignored)
- `firmware-reference/` — `RickyOS-Plus-1.2.9-full.bin` + output REA
- `sim/dpReader-sim/` — native simulator chạy dpReader31 (EPD 684×1216, CST836U, phím Metalio)
- `sim/ebook-emulator/` — harness native (copy từ `vendor/.../tools/ebook/emulator/`, `lvgl/` = symlink)
- `sim/run.sh` — launcher chạy sim (mặc định zOnhand OS, `--dpreader`, `--legacy`)
- `Chay_dpReader.command` / `Mo_May_Ao.command` / `Mo_Web_Flasher.command` — launcher click đúp macOS

## 7. Mốc Hoàn Thành zOnhand OS v2.0.0-zn (`2026-12-04`)

- **Firmware thật ESP32-S31 (`firmware/zonhand-os/`):** Fork từ `dpReader31` (`ESP-IDF v6.1`, Apache-2.0, giữ `vendor/` read-only).
  - Build & verify qua `firmware/zonhand-os/tools/build_zonhand.py` và `verify_zonhand_release.py`: `app.bin = 4,452,160` bytes (`4.25 MB`, còn trống `790,720` bytes trong slot `ota_0` 5 MiB), `chip_id=32` (`ESP32-S31`), `flash_mode=DIO`, `version="2.0.0-zn"`, `project_name="Kiikoread_Metalio_S31"`, tương thích nâng cấp Zero-USB từ `dpReader31` (bảng phân vùng `5 MiB` giữ nguyên kèm rollback phần cứng).
  - Tính năng cốt lõi:
    - **TTS 3 tầng + Plan C Studio + Audio (`components/zonhand_audio/` + `main/net/ztts_engine.c` + `main/apps/app_tts_player.c`):** Tầng 1 Edge Neural MP3 (`Z-Hub`), Tầng 2 BYOK Gemini TTS, Tầng 3 `vtts` C99 offline (`/sdcard/voices/*.vtts`), Tầng 4 Studio `.mp3`+`.sync.json`; LPF Butterworth 6.5 kHz + Sonic 0.7x–2.0x về 16 kHz I2S; điều khiển BT Classic `BH1098G` (UART `TX=39/RX=38` @ 115200 bps) và Lock-Screen Live TTS Caption (`boards/metalio47/src/main/sleep.c`).
    - **Z-Truyen Online / Google Drive & Truyện Tranh (`main/net/zhub_client.c` + `apps/app_ztruyen.c` + `apps/app_comic.c`):** Chế độ A (`Z-Hub`) + Plan C (`ZHUB_MODE_LAN`), tải EPUB/TXT/CBZ, đọc truyện tranh `.cbz` / online 684×1216 Floyd-Steinberg 16 mức xám (tự mở `.cbz` trong `app_files.c`).
    - **Trợ lý AI BYOK & Web Portal (`main/net/zai_client.c` + `apps/app_ai_assistant.c` + `components/read_pico_transfer/upload.html`):** Hỗ trợ Gemini (`gemini-2.5-flash`) & Groq (`llama-3.3-70b-versatile`), lưu key an toàn trong NVS (chỉ ghi, không trả plaintext qua HTTP GET).
    - **Editorial Zen Theme (`main/ui/ui_zen_theme.c`):** Bảng chỉnh đậm chữ E-Ink 11 nấc (`-5..+5`) cho khung đọc sách (không làm bẩn page cache) & lịch đèn nền Nóng/Lạnh tự động theo RTC `PCF8563`.
- **Gateway `Z-Hub` (`gateway/zhub-eink-gateway/`):** Node 20+ / Cloudflare Worker zero-deps (Edge Neural TTS, Google Drive proxy, adapter truyện + Plan C LAN bridge), `node --test`: **11/11 PASS**.
- **Hallmark Web Flasher (`web/flasher/` + `scripts/launch_flasher.sh` + `Mo_Web_Flasher.command`):** Hỗ trợ Zero-USB OTA & Web Serial ESP32-S31 (`resetIntoApp()`, backup 16MB, SHA-256 verify), kiểm tra asset HTTP 200 PASS.
- **Giải pháp kết nối USB Mac M4 (`docs/MAC_M4_USB_FLASH_GUIDE.md` + `scripts/diagnose_mac_usb.sh`):** Mac M4 **KHÔNG bắt buộc flash bằng Windows**; RCA gồm cáp C-to-C thiếu điện trở pull-down `5.1 kΩ` CC1/CC2 + `GPIO36` USJ mux (`--no-stub`, `esptool >= 5.6`). Phương án ưu tiên là **Zero-USB OTA** trực tiếp trên `dpReader31`.
- **Thiết kế lại toàn diện UI/UX BookMuse E-Ink 16-Gray (`docs/BOOKMUSE_STUDY_AND_HALLMARK_DNA.md` + `design.md`):**
  - Reverse-engineer bộ APK BookMuse (`muse/*.apk`) bằng **Craft Anything** & **Hallmark Study**: trích xuất ADN bố cục hình học Bauhaus, thanh điều hướng **N5 Floating Charcoal Pill (`#36`..`#560`) + Search FAB tách rời (`cx=608, x>=554 -> Z-Truyện`)**, huy hiệu Streak (`01 ngày liên tiếp`), dải 7 ngày, 5 ô nguồn sách nhanh, 3 ô Bento thống kê, và 4 biến thể bìa sách hình học procedural (`ui_muse_draw_geometric_cover()`) + chuẩn hóa thiếu glyph/dấu `...`.
  - Áp dụng đồng bộ 16 tông xám E-Ink trên toàn bộ `ui_nav.c`, `ui_click_feedback.c`, `app_dashboard.c`, `app_book.c`, `app_ztruyen.{h,c}`, `app_files.c`, `app_tts_player.c`, `app_ai_assistant.c`, `app_device_settings.c`, `app_comic.c`, và `book_ticket.c` (Lock Screen).
- **Simulator E2E & Visual QA (`sim/zonhand-sim/` + `sim/test_zonhand.sh`):** PASS **9/9 màn hình** qua kiểm định thị giác 3 vòng (`01_home`..`09_settings_root`, `tts_capture.wav` `rms=1723.4`, `pico_ota_inspect -> ready=1`).

## 8. Quy Chuẩn Kho Icon E-Ink 4 Nhóm (Bắt Buộc Cho Mọi UI/UX Firmware)

| Bộ Icon | Nguồn SVG (`tools/icons/...`) | Điểm mạnh nổi bật trên E-Ink | Khu vực UI Bắt buộc |
|---|---|---|---|
| **Lucide Icons** | `lucide/` (ISC) | Nét thoáng, cực kỳ sắc sảo ở ~297 PPI | **Thanh trạng thái (Status bar):** Pin/sạc, Wi-Fi, Bluetooth, Giờ |
| **Phosphor Icons** | `phosphor/` (MIT) | Có sẵn bản **`Fill`** và **`Duotone`** (2 tông xám 4bpp) | **Thanh điều hướng dưới cùng (Bottom Nav) & Thành phần lõi (Thư viện, Đang đọc, Thành tích)** |
| **Tabler Icons** | `tabler/` (MIT) | Chuyên ngành dàn trang, typography, đèn nền & cài đặt | **Menu cài đặt chi tiết & Bảng dàn trang (Font, Lề trang, Đèn nền, Làm mới, Kết nối)** |
| **Pixelarticons** | `pixelarticons/` (MIT) | Sắc cạnh tuyệt đối, Nearest-Neighbor 1-bit không khử răng cưa | **Thông báo nhỏ (Popup, Dialog, Lock) & Giao diện chế độ tiết kiệm pin / Nguồn** |

- **Quy trình bắt buộc khi cập nhật icon/UIUX:** Phân loại đúng nhóm kho icon theo bảng trên → vendor SVG vào `firmware/zonhand-os/tools/icons/<nhóm>/` → chạy `python3 firmware/zonhand-os/tools/gen_ui_icons.py --board all` → xác minh qua `python3 firmware/zonhand-os/tools/ui_icon_generator_host_test.py`.
- **Tái thiết kế độc bản **zOnhand Editorial Press** v2.1 (`design.md` + `.hallmark/log.json`, `2026-12-04`):**
  - Loại bỏ 100% dấu vết nhận diện của BookMuse (vòng tròn góc lớn, chấm halftone, sóng sin, floating pill nav + FAB tách rời, huy hiệu `...` trên bìa), kết hợp ADN Home **70/30 Hero Diptych + Ma & cột thống kê không khung** của Z-Truyen cùng ngôn ngữ ấn phẩm báo chí (**vạch đôi `ui_press_draw_double_rule`**, **góc căn `⌜ ⌝ ⌞ ⌟`**, **con dấu monogram `Z`**, **Architectural Ink Rail 5 cột** `Trang chủ | Thư viện | Z-Truyện | Tệp | Cài đặt`).
  - Trang Home gồm 4 dải chuẩn hóa: Masthead + Lời chào 4 buổi (`sáng/trưa/chiều/tối`) + **Danh ngôn đọc sách AI** (`main/net/zquote_daily.{h,c}` cache SD + worker nền `zai_ask()` Gemini/Groq + 48 câu văn học offline + nút `"Đổi câu"` vector); **Hero Diptych 70/30** bìa sách lớn `210×300` kèm cột telemetry dọc; **Lịch đọc 7 ngày**; **Gợi ý đọc hôm nay + 3 công cụ nhanh** (`Z-Truyện`, `Đọc TTS`, `Trợ lý AI`).
  - Kiểm chứng lần cuối: `verify_zonhand_release.py` PASS (`app.bin = 4,465,264 B`, `ota_slot_free_bytes = 777,616 B`, `zero_usb_ota_compatible = true`, `binary_zero_pii_verified = true`), `sim/test_zonhand.sh` PASS (`9/9` PNGs, `tts_capture.wav rms=1723.4`, `pico_ota_inspect -> ready=1`), Visual QA Pass 2 (**8 PASS / 1 MINOR / 0 DEFECT**).
- **Magazine Home v2.2 & Hệ thống Giữ Chân Độc Giả (`2026-12-04`):**
  - Thiết kế lại Home theo bố cục Tạp chí: Masthead `Chào buổi sáng/trưa/chiều/tối` chính giữa (`ui_press_draw_magazine_masthead`), Lịch tuần ngay dưới Masthead, Dải trích dẫn chạm-để-đổi nằm dưới Lịch (bỏ nút `"Đổi câu"`), **Hero Cover phóng đại `292×396`** với tên sách + `[Đọc tiếp]` / `[Nghe TTS]` đặt gọn dưới bìa, cột thống kê chuyên nghiệp (Cấp/Danh hiệu, thanh 10 nấc mục tiêu ngày, lưới 2×2 `Tốc độ tr/h | Đều đặn 30N | Tổng trang | Tổng giờ đọc`, Thành tích kế tiếp & thẻ **`TÚI MÙ NHÂN PHẨM`**), hàng đáy **1/3 Trái Gợi ý đọc + 2/3 Phải 3 bìa gần đây xếp lá bài chồng lớp không tựa đề**, bỏ dải 3 nút phụ dưới Home.
  - Xây dựng module thành tích & Gacha **`book/zreading_awards.{h,c}`** (NVS `"zn_awards"`, cộng Điểm Mực tự động từ `book_ticket_record()`, 6 nhánh huy chương × 4 cấp Đồng/Bạc/Vàng/Bạch Kim, Túi Mù Nhân Phẩm Pity `SR=5 / SSR=10`, 12 Ấn Ký Ex-Libris & Khung Hero trang bị lên Home và Lock Screen `book_ticket.c`) cùng màn hình tương tác `HOME_SALON` (3 tab `Túi Mù | Huy Chương | Bộ Sưu Tập`).
  - Kiểm chứng lần cuối: `verify_zonhand_release.py` PASS (`app.bin = 4,486,656 B`, `ota_slot_free_bytes = 756,224 B`, `zero_usb_ota_compatible = true`, `binary_zero_pii_verified = true`), `sim/test_zonhand.sh` PASS (**12/12 PNGs** `01_home`..`12_achievements`, `tts_capture.wav rms=1723.4`, `pico_ota_inspect -> ready=1`), Visual QA **12/12 PASS**.
- **Broadsheet Wireframe Home v2.3 & Tóm tắt Chương AI (`2026-12-04`):**
  - Bố cục lại Home đúng wireframe bất đối xứng: cột trái lời chào tạp chí 2 dòng (`Chào / buổi sáng..tối`) + số ấn bản; cột phải trên lịch 7 ngày gọn (`T2..CN`) & phải dưới dải danh ngôn chạm-để-đổi; **Hero Cover khổng lồ `344×476`** kèm 3 nút `[Tóm tắt] | [Đọc tiếp] | [TTS]`; cột phải bỏ nút gacha đáy, thay bằng **Huy hiệu Sách Mở / Ex-Libris chạm trực tiếp** mở **Thư Phòng Tàng Thư** (`Khai Ấn | Dấu Ấn | Tàng Thư`, *Giọt Mực · Phong Bì Tàng Thư · Phổ/Tuyển/Trân/Độc Bản*).
  - Tạo mô-đun tóm tắt từ đầu chương đến vị trí đang đọc **`net/zrecap_chapter.{h,c}`** (`HOME_RECAP`, trang sách phân trang + `[Đọc tiếp từ vị trí này]`, chống spoil).
  - Kệ sách đáy 3 quyển gần nhất (đã chống trùng theo `(file_size, modified)` cho NFC/NFD) xếp ngang chiều cao chuẩn `176px` với gáy trang 3D thu nhỏ dần (`6/5/4 px`) trên mặt kệ chung.
  - Kiểm chứng lần cuối: `verify_zonhand_release.py` PASS (`app.bin = 4,493,984 B`, `ota_slot_free_bytes = 748,896 B`, `zero_usb_ota_compatible = true`, `binary_zero_pii_verified = true`), `sim/test_zonhand.sh` PASS (**13/13 PNGs** `01_home`..`13_recap`, `tts_capture.wav rms=1723.4`, `pico_ota_inspect -> ready=1`), Visual QA **13/13 PASS**.
- **Clean Broadsheet Home v2.4 (`2026-12-04`):**
  - Tinh giản sạch toàn bộ 7 nét gạch/thanh tiến độ rậm trên Home (bỏ `SỐ XXX`, bỏ gạch giữa Lịch & Trích dẫn, bỏ vạch dọc/khung quote, bỏ kẻ đôi header, bỏ thanh XP dưới Giọt Mực, bỏ thanh tiến độ dưới tựa sách Hero & dưới `DẤU ẤN KẾ TIẾP`).
  - Lời chào cá nhân hóa 3 dòng gắn tên chủ thiết bị từ Cài đặt (`app_settings_device_name()`, nhãn cài đặt rõ `"Tên chủ thiết bị"` trong `app_device_settings.c`, ví dụ *"Chào / buổi tối, / Zit."* hoặc mặc định *"bạn."*).
  - Tên sách Hero căn giữa trực tiếp dưới ảnh bìa kèm phụ đề tiến độ nhỏ; bìa auto (`BOOK_AUTO_COVER_VERSION = 5u` trong `book_cover_auto.{h,c}`) và `ui_press_draw_book_cover()` bỏ toàn bộ khung phụ/đường thừa, căn giữa tựa sách trong bìa; bỏ ngoặc góc/bóng đổ mặc định, sticker `GỢI Ý`, gáy sách 3D và thanh kệ đáy.
  - **3 quyển đọc gần nhất (`ĐỌC GẦN ĐÂY`)** dựng hình thang phối cảnh 3D chuẩn (`draw_home_cover_trapezoid` với ánh xạ xạ ảnh `u = (t * k) / (1 + t * (k - 1))`, vẽ từ sau ra trước `2 -> 1 -> 0` kèm vạch cắt trắng `2px` và lọc glyph `ui_press_sanitize_cover_title`).
  - Kiểm chứng lần cuối: `verify_zonhand_release.py` PASS (`app.bin = 4,486,128 B`, `ota_slot_free_bytes = 756,752 B`, `zero_usb_ota_compatible = true`, `binary_zero_pii_verified = true`), `sim/test_zonhand.sh` PASS (**13/13 PNGs** `01_home`..`13_recap`, `tts_capture.wav rms=1723.4`, `pico_ota_inspect -> ready=1`), Visual QA Pass 2 **13/13 PASS**.
- **Hallmark De-Fork Redesign & 4-Family E-Ink Icons v2.5 (`2026-12-05`):**
  - **3 nút Hero Home bỏ viền con nhộng**, vẽ bằng `ui_press_draw_bracket_btn()` (2 góc `"L"` đối chéo trái-trên `┌` & phải-dưới `┘` kèm icon Phosphor: `Tóm tắt`, `Đọc tiếp`/`Khám phá`, `TTS`).
  - **49 SVG + MIT LICENSE** được vendor vào `tools/icons/{phosphor,tabler,pixelarticons}/`; `tools/gen_ui_icons.py` nâng cấp rasterizer đa nguồn (`87` masks, Phosphor Duotone lớp phụ `0.36`, Pixelarticons Nearest-Neighbor 1-bit không AA + `ui_icon_is_pixelart()` trong `ui_kit.c`).
  - **De-Fork toàn bộ điều hướng & màn hình chính:** Bottom Nav đổi thành `Bàn Đọc | Tủ Sách | Khám Phá | Kho Tệp | Hệ Thống` với Phosphor `Fill` (active + ngoặc góc `"L"`) / `Duotone` (inactive); `app_device_settings.c` tái kiến trúc thành **zOnhand Control Deck** (3 Quick Launch Tiles `Sách Nói TTS`, `Trợ Lý AI`, `Đèn Nền & Rung` + Lưới Bento 2×3 `01..06` + Telemetry + 2 nút bảo trì đáy); đồng bộ nhãn, Tabler/Pixelarticons và viền monochrome `<= 0x60` trên `app_files.c`, `app_book.c`, `app_ztruyen.c`, `app_tts_player.c`, `app_ai_assistant.c`, `app_comic.c`, `app_transfer.c`, `ui_power_dialog.c`, `ui_lock_feedback.c`, `ui_quick_menu.c`, gỡ bỏ chuỗi `"dpReader"` trên UI.
  - Kiểm chứng lần cuối: `ui_icon_generator_host_test.py` PASS (`87` masks), `sim/test_zonhand.sh` PASS (**13/13 screenshots** + `tts_capture.wav rms=1723.4`), Visual QA **12/12 PNGs PASS (0 defects)**, và `build_zonhand.py` + `verify_zonhand_release.py` PASS (`app.bin = 4,607,904 B`, `ota_slot_free_bytes = 634,976 B`, `project_name = "Kiikoread_Metalio_S31"`, `zero_usb_ota_compatible = true`, `binary_zero_pii_verified = true`).
- **Kiến Trúc Dual-Theme `Mực Giấy` & `Phím Nổi` v3.0 (`2026-12-05`):**
  - **2 Theme chọn trực tiếp trong `Cài đặt -> 04 Diện Mạo & Kệ -> Giao diện & Chủ đề` (`SETTINGS_UI_THEME`, NVS `"ui_theme"`):**
    - **`Mực Giấy` (`APP_UI_THEME_INK_FOLIO = 0`, mặc định):** Bỏ hoàn toàn 2 ký hiệu góc `"L"` (`ui_press_draw_two_corners` / `ui_press_draw_bracket_btn` đã bị xóa); nút hành động & tab không viền, không nền với hitbox ảo rộng quanh icon/nhãn (`ui_press_draw_action_btn`), nút chính dùng faux-bold + gạch chân `2px`.

## 9. Nhánh Độc Lập `zOnhand_ink` — Firmware `v3.0.0-ink` (`2026-12-05`)

- **Nhánh & Độc lập:** Mọi phát triển nằm trên nhánh mới **`zOnhand_ink`** (`origin/zOnhand_ink`), giữ nguyên nhánh `main` và giữ `vendor/` hoàn toàn read-only.
- **Bảo toàn chống brick Metalio 4.7 Plus (`esp32s31`):**
  - Bảng phân vùng `boards/metalio47/partitions.csv` byte-identical với `vendor/dpReader31/boards/metalio47/partitions.csv` (dual `5 MiB` `ota_0`/`ota_1`, `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`).
  - `project_name = "Kiikoread_Metalio_S31"`, `chip_id = 32`, `flash_mode = DIO`, hỗ trợ nạp **Zero-USB OTA** trực tiếp từ `dpReader31`.
  - Release `releases/v3.0.0-ink/zOnhand_metalio47_firmware.bin`: `app_bytes = 4,671,552` B (`ota_slot_free_bytes = 571,328` B), `app_sha256 = 43e1722a4e55f302ddb3bc89e43782548d1d2a3404fecbe5c35c971bcc483aeb`, `verify_zonhand_release.py` -> `verified: true`, `zero_usb_ota_compatible: true`, `binary_zero_pii_verified: true`.
- **Hệ thống Ink Engine (`main/ink/`):**
  - `platform/` (`z_display_profile.h`, `z_display_port.{h,c}`, `z_refresh_sched.{h,c}`), `renderer/` (`z_renderer.{h,c}`, `z_font_service.{h,c}`, `z_primitives.{h,c}`), `core/` (`z_content_pack.{h,c}`, `z_store.{h,c}`, `z_reading_engine.{h,c}`, `z_reward_engine.{h,c}`, `z_achievement.{h,c}`, `z_luck_engine.{h,c}`, `z_home_engine.{h,c}`), `ink_space/` (`z_ink_space_model.{h,c}`, `z_ink_space_api.{h,c}`), `ui/` (`z_ink_home_views.{h,c}`), cùng trang **`app_ink_space.{h,c}`** (tab 2 trên Bottom Nav: `Trang chủ | Thư viện | Mực | Z-Truyện | Hệ thống`).
  - Tích hợp `z_reading_engine_*` vào `app_book.c` (cô lập Reader-First: 0 network, 0 ghi flash giữa chừng, quyết toán lúc rời sách `free_book`), tích hợp Home/Tàng Thư 100 vật phẩm (5 chủ đề)/6 Huy chương×6 bậc/Bàn Mực (`60 Mực -> 1 Phiếu`, Choice Pack `1-in-3` tại Pity 12) vào `app_dashboard.c`, bổ sung `Chế độ Yên Tĩnh`, `Tiết kiệm Pin`, `Giảm chuyển động`, `Bút danh Ink Space` và `Mở Kho Tệp` trong `app_device_settings.c`.
- **Backend Cloudflare Beta (`server/ink-space-worker/`):**
  - `wrangler.toml`, `migrations/0001_init.sql` + rollback, `src/worker.js` (zero-PII, trả `404` với `/v1/users*`, `/v1/profiles*`, `/v1/follow*`, `/v1/dm*`), `src/local_d1_r2.mjs` (`node:sqlite` + R2 shim), `local_server.mjs`.
  - Benchmark 500 tài khoản (`test/load_500.mjs`, `docs/ink-space-capacity.md`): `100 DAU` (`900 reqs`, `3391.7 rps`, `p95=9.04ms`, `9,400` D1 reads, `1,000` D1 writes); `500 DAU` (`4,500 reqs`, `2337.4 rps`, `p95=14.12ms`, `47,000` D1 reads, `5,000` D1 writes).
- **Trạng thái kiểm định (`2026-12-05`):**
  - `bash firmware/zonhand-os/tools/run_ink_tests.sh` -> **PASS 100%** (ContentPack, Reading/RewardEngine, Monte Carlo 1000 pulls, zStore CRC+journal+dual-corrupt recovery, RefreshSched 32px alignment, UTF-8 combining marks, Live Ink Space C<->Worker sync, 6 PNGs `qa_ink_unit/`).
  - `bash sim/test_zonhand.sh` -> **PASS 100%** (`16/16` màn hình + `tts_capture.wav` `rms=1723.4` + `pico_ota_inspect -> ready=1 ver=3.0.0-ink`), `gateway.test.mjs` **11/11 PASS**, Visual QA Pass 2 **17/17 PASS**.
  - **Phần cứng thật chưa kiểm tra (`UNVERIFIED`):** Không có bo Metalio 4.7 thật gắn máy build, nên thời gian đo refresh EPDiy thực tế, đo dòng điện 2bpp/1bpp và flash trực tiếp qua USB chưa kiểm trên phần cứng (`docs/hardware-validation.md`).
    - **`Phím Nổi` (`APP_UI_THEME_TACTILE_DECK = 1`):** Bố cục Home Workbench 5 băng hoàn toàn mới (`render_root_tactile` trong `app_dashboard.c` — Command Header + Ex-Libris Pill, Hero Workbench nền gạch chéo + thanh gauge + 3 phím keycap đổ bóng cứng, Thước đo 3 cột, Lịch thẻ đục lỗ 7 ngày, Kệ gợi ý + 3 hàng chỉ mục `01..03`), Dock 5 keycap nổi, và điều khiển/card đổ bóng cơ học đồng bộ trên Settings, Library, Files, TTS, AI, Comic.
  - **Clean Slate Độc Lập Thương Hiệu:** Gỡ bỏ toàn bộ tên/chuỗi bên thứ 3 khỏi `firmware/zonhand-os/main/`, `components/read_pico_transfer/`, và `sim/zonhand-sim/` (`batch_search` = 0 match), giữ nguyên `.project_name = "Kiikoread_Metalio_S31"` trong OTA để bảo toàn nâng cấp Zero-USB.
  - **Kiểm chứng lần cuối v3.0:** `ui_icon_generator_host_test.py` PASS (`87` masks), `sim/test_zonhand.sh` PASS (**20/20 screenshots** cho cả 2 theme + `tts_capture.wav rms=1723.4`), Visual QA (`Visual QA Inspector`) **100% PASS (0 defects)**, và `build_zonhand.py` + `verify_zonhand_release.py` PASS (`app.bin = 4,621,584 B`, `ota_slot_free_bytes = 621,296 B`, `zero_usb_ota_compatible = true`, `binary_zero_pii_verified = true`).
