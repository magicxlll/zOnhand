# zOnhand_ink — Hardware Validation Matrix (Metalio E-Ink 4 Plus)

> **Device:** Metalio E-Ink 4 Plus (`metalio47`)  
> **Branch:** `zOnhand_ink` (forked from `dpReader31` / `zOnhand OS` v2.5 verified hardware foundation)  
> **Rule:** Every value below is marked `VERIFIED` only when backed by existing board code, `sdkconfig.defaults`, partition tables, or host probe tests in this repository. Physical board timing/power/ghosting measurements remain `UNVERIFIED` until measured on real Metalio 4.7 hardware.

---

## 1. Hardware & SDK Verification Table

| Component / Parameter | Value | Status | Source Evidence |
|---|---|---|---|
| **MCU / Target** | `esp32s31` (RISC-V, 320 MHz, `chip_id=0x0020` / `32`) | **VERIFIED** | `boards/metalio47/board.json`, `sdkconfig.defaults:100,111`, `kiiko_board_config.h:24` |
| **SDK / Toolchain** | ESP-IDF `v6.1` (`~/.espressif/python_env/idf6.1_py3.14_env`) | **VERIFIED** | `tools/build_firmware.py:241,311`, local toolchain check |
| **Flash & Partition Layout** | 16 MB Flash, `DIO @ 80 MHz`, dual 5 MiB OTA (`ota_0 @ 0x10000`, `ota_1 @ 0x510000`), `otadata @ 0xD000`, `storage @ 0xA10000` (5.875 MiB), `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y` | **VERIFIED** | `boards/metalio47/partitions.csv`, `sdkconfig.defaults:1-3,91,101-102` |
| **Zero-USB OTA Compatibility** | `project_name = "Kiikoread_Metalio_S31"` in `.rodata_desc`, partitions match `vendor/dpReader31` byte-for-byte | **VERIFIED** | `main/ota_update.c:32-44`, `tools/verify_zonhand_release.py:45-46,71-73` |
| **PSRAM Configuration** | Octal PSRAM @ 200 MHz (`CONFIG_SPIRAM_MODE_OCT=y`, `CONFIG_SPIRAM_USE_MALLOC=y`, `CONFIG_SPIRAM_MALLOC_RESERVE_INTERNAL=65536`) | **VERIFIED** | `sdkconfig.defaults:4,8,12,103-104` |
| **Exact PSRAM IC Part / Physical MiB** | Runtime probed at boot (`heap_caps_get_total_size(MALLOC_CAP_SPIRAM)`) | **UNVERIFIED** (no board attached) | `boards/metalio47/src/main/app_main.c:216-219` |
| **Display Panel & Resolution** | ED047TC2 / E0470A01, 4.7" Carta, physical `1216 × 684`, logical portrait `684 × 1216` (`EPD_ROT_INVERTED_PORTRAIT`), 297 PPI | **VERIFIED** | `kiiko_board_config.h:35-36`, `epdiy/src/displays.c:7-13`, `display.c:174-175` |
| **EPDiy Driver & Bus** | Bundled EPDiy (8-bit LCD parallel bus: `D0..D7=GPIO8..15`, `PCLK=16`, `CKV=40`, `LEH=17`, `SPH=4`, `STV=35`, `XOE=18`, `MODE=19`) | **VERIFIED** | `boards/metalio47/src/components/read_pico/read_pico_board.c:17-36` |
| **EPDiy Framebuffer Format** | Native `MODE_PACKING_2PPB` (4 bpp packed, upper/lower nibble), physical row stride `608 B`, frame size `415,872 B` in PSRAM (`front_fb`/`back_fb`). 1bpp/2bpp internal buffers convert cleanly through adapter (`z_display_port`) without allocating duplicate 4bpp buffers in internal SRAM or RGBA | **VERIFIED** | `sim/zonhand-sim/include/epdiy.h:94-97`, `display.c:128,191` |
| **VCOM & PMIC** | TPS65185 over I2C; NVS calibrated VCOM (`1200 mV` vendor default, `900..2000 mV` window) | **VERIFIED** | `kiiko_board_config.h:37-45`, `read_pico_board.c:67` |
| **I2C1 Devices & GPIO** | `SDA=GPIO0`, `SCL=GPIO1` @ 100 kHz: `TCA/FCA9555 (0x20, INT=GPIO2)`, `FT6336U/CST836U (0x38, INT=GPIO5)`, `SC7A20H (0x19)`, `BQ27220 (0x55)`, `PCF8563 (0x51)` | **VERIFIED** | `sdkconfig.defaults:113-118`, `read_pico_board.c:97-98` |
| **Physical & Virtual Keys** | AI/BOOT `GPIO61`; `VOL+/VOL-/POWER` on `FCA9555 P10/P11/P17`; Out-of-band touch virtual keys `Y=1600, X=100/200/300` | **VERIFIED** | `metalio_hw.h:40-54`, `Project_memory.md §3` |
| **Audio / BT Classic** | `BH1098G` UART AT (`TX=39 / RX=38` @ 115200 bps) + `NS4150B` `PA_EN` + 16 kHz I2S PCM pipeline (`zonhand_audio`) | **VERIFIED** | `components/zonhand_audio/`, `Project_memory.md §3` |
| **USB Route** | `GPIO36` USJ/UTMI mux (`CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`, TinyUSB MSC) | **VERIFIED** | `sdkconfig.defaults:21,89,119`, `metalio_hw.h:99-117` |
| **Vietnamese Font Coverage** | Embedded `builtin.ttf` (758 codepoints) & `Bitter-Medium.ttf` (977 codepoints): 0 missing glyphs on full VN diacritic test | **VERIFIED** | Host `cmap` probe (`builtin.ttf`, `Bitter-Medium.ttf`) |
| **Refresh & Alignment Policy** | Fixed navigation ends at `y=1088` (`UI_NAV_REFRESH_END`, 32-col aligned); `epd_difference_column_range` aligns columns to 32 px | **VERIFIED** | `display.c:166-182`, `epdiy.h:585` |
| **2-bit Grayscale Panel Capability** | Supported logically by adapter; hardware 2bpp-only waveform optimization gated off until physical panel validation | **UNVERIFIED** | `zOnhand-FW-SPEC.md §0.1, §3.6` |
| **Boot-to-Home Timing (`<= 3s`)** | Simulated on host (`MockEpdiyDisplay` + SDL2); real ESP32-S31 silicon + SPI flash timing not measured | **UNVERIFIED** | Requires physical Metalio 4.7 board |
| **Page-Turn p50/p95 Latency** | Host render + `MockEpdiyDisplay` timing verified; physical EPDiy waveform scan time not measured | **UNVERIFIED** | Requires physical Metalio 4.7 board |
| **Physical Ghosting / Sunlight / Power** | Simulated via `sim_eink` ghost accumulator; physical temperature/VCOM drift, active mA, deep-sleep uA, and brownout recovery not measured | **UNVERIFIED** | Requires physical Metalio 4.7 board |

---

## 2. Host & Adapter Strategy (No Physical Board Attached)
1. **Single Display Profile (`main/ink/platform/z_display_profile.h`)**: Declares `684 × 1216` portrait, `297 PPI`, safe margins `(24, 20, 24, 20)`, content width `636`, `UI_NAV_REFRESH_END = 1088`, and `max_dirty_rects = 8`.
2. **EPDiy Boundary (`main/ink/platform/z_display_port.{h,c}`)**: Encapsulates `EpdiyDisplayPort` (`capabilities`, `begin_frame`, `submit_frame`, `wait_ready`, `sleep_panel`, `wake_panel`). On target/sim it writes packed 4bpp into EPDiy's rotated framebuffer without touching internal SRAM or allocating RGBA buffers. On host unit tests it mounts `MockEpdiyDisplay`.
3. **Reader Hot-Path Isolation**: Page-turn rendering reads only the active book buffer + font glyph cache; zero network I/O, zero cover decode, zero `zStore` flash writes, zero `LuckEngine` calls during page turns.
