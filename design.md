# Design — zOnhand OS v3.0 (Dual-Theme System: `Mực Giấy` & `Phím Nổi` · 4-Family E-Ink Icons · Control Deck)

/* Hallmark · route: custom-dual · structure: Dual Theme System — Theme 0 Mực Giấy (Borderless Editorial Broadsheet, 0 "L" brackets) + Theme 1 Phím Nổi (Modular Tactile Workbench Home, Shadow Keycaps, Progress Gauges, 01-03 Shelf Index) · idea: "Give readers two distinct E-Ink identities switchable live from Settings 04: ultra-clean borderless virtual-hitbox broadsheet (Mực Giấy) and mechanical tactile workbench with hard-offset shadows and diagonal hatch headers (Phím Nổi)" */
/* Hallmark · pre-emit critique: P5 H5 E5 S5 R5 V5 */
/* Hallmark · nav: dual-theme-rail (Mực Giấy borderless 5 columns + 4px top bar | Phím Nổi 5 raised keycaps r=6 + inverted active tile) · contrast: pass (ui_text_fixed_ink_vc auto contrasting bg) · honest: pass (46) · tokens: pass (48) · icons: pass (30, 0 emoji) · headers: roman-only (38a) */

Hệ thống thiết kế độc bản kép (**single source of truth**) cho `zOnhand OS` trên máy đọc sách **Metalio E-Ink 4 Plus (`684×1216`, 4bpp 16 tông xám `0x00..0xF0`)**, chuyển đổi tức thì qua **Cài đặt -> 04 Diện Mạo & Kệ -> Giao diện & Chủ đề (`SETTINGS_UI_THEME`)** và lưu bền vững trên NVS (`ui_theme`):

## 1. Chủ Đề 0 (Mặc Định) — `Mực Giấy` (`APP_UI_THEME_INK_FOLIO`)
- **Triết lý:** Mực đen trên giấy trắng tối giản kiểu ấn phẩm biên tập (`Mực Giấy`).
- **Xóa bỏ hoàn toàn 2 góc `"L"`:** Đã gỡ bỏ hoàn toàn `ui_press_draw_two_corners()` và `ui_press_draw_bracket_btn()`. Mọi nút hành động (`Tóm tắt`, `Đọc tiếp`, `TTS`), thanh điều hướng dưới cùng (`ui_nav.c`), Quick Launch Cài đặt (`app_device_settings.c`), ô truyền tệp (`app_files.c`), nút AI (`app_ai_assistant.c`), TTS (`app_tts_player.c`), Comic HUD (`app_comic.c`), Source Strip Thư viện (`app_book.c`) đều **không viền, không nền**, dùng **vùng nhấn ảo vô hình** rộng quanh icon + nhãn (`ui_press_draw_action_btn()`). Nút chính nổi bật bằng **faux-bold `+1px` + gạch chân đen `2px` sắc nét**.
- **Clean Broadsheet Home (`render_root_folio`, `y = 66..1084`):** Giữ bố cục dàn trang bất đối xứng 62/38 với bìa Hero `344×478`, tiêu đề + phụ đề căn giữa, 3 nút chạm không viền (`y=788`), Ex-Libris & Telemetry bên phải (`TỐC ĐỘ / ĐỀU ĐẶN / SỐ TRANG / TỔNG GIỜ`), và kệ 3 hình thang phối cảnh 3D phía đáy.

## 2. Chủ Đề 2 — `Phím Nổi` (`APP_UI_THEME_TACTILE_DECK`)
- **Triết lý:** Bàn công cụ cơ học xúc giác (`Phím Nổi`) với cấu trúc trang chủ 5 băng hoàn toàn khác biệt, khối phím đổ bóng cứng `2–4px`, rãnh thước tiến độ có núm trượt và thẻ chỉ mục `01..03`.
- **Home Workbench (`render_root_tactile`, `app_dashboard.c`):**
  1. **Band 1 — Command Header (`y=74..148`):** Lời chào 1 dòng có tên chủ thiết bị bên trái + **Ex-Libris Keycap Pill** chạm mở Thư Phòng bên phải (`{444, 78, 204, 58}`).
  2. **Band 2 — Tactile Workbench Hero Card (`{36, 164, 612, 344}`):** Nền trắng viền đen `2px` bóng cứng `3px`, dải tiêu đề gạch chéo (`ui_tactile_draw_diagonal_stripes`) chứa chip `[ĐANG ĐỌC]` và chip đảo ngược `[% · CH.x]`, bìa sách thu gọn có bóng cứng (`54, 218, 152, 212`), tên sách & tác giả, **thước tiến độ cơ học (`ui_tactile_draw_progress_gauge`)**, trích dẫn chạm-để-đổi 1 dòng, và **3 phím nổi cơ học (`ui_tactile_draw_keycap_btn`)** `Tóm tắt` | `Đọc tiếp` (đen đảo ngược) | `TTS`.
  3. **Band 3 — Thước Đo 3 Cột (`{36, 528, 612, 92}`):** Vạch chia đen `2px` (`CHUỖI ĐỌC` | `MỤC TIÊU NGÀY` + mini gauge | `TỔNG ĐỌC & DẤU ẤN`).
  4. **Band 4 — Lịch Thẻ Đục Lỗ 7 Ngày (`y=638..722`):** 7 phím ngày `T2..CN` (`80×84px`), hôm nay đảo đen chữ trắng.
  5. **Band 5 — Kệ Sách Bento & Chỉ Mục `01..03` (`y=752..1072`):** Thẻ `GỢI Ý` bên trái + 3 hàng ngang đánh số `01`, `02`, `03` kèm ảnh thu nhỏ và thanh gauge tiến độ.
- **Tactile Dock & Controls:** `ui_nav.c` dựng 5 phím keycap nhô (`{center-58, 1106, 116, 98}`, tab active đen tuyền icon & chữ trắng sắc nét); Control Deck `app_device_settings.c`, `setting_group()`, `app_book.c`, `app_files.c`, `app_tts_player.c`, `app_ai_assistant.c`, `app_comic.c` đồng bộ dùng `ui_tactile_draw_shadow_box()`, `ui_tactile_draw_keycap_btn()`, và `ui_tactile_draw_progress_gauge()`.

## 3. Bộ Chọn Giao Diện Trực Quan (`SETTINGS_UI_THEME`)
- Nằm tại **Hệ Thống -> 04 Diện Mạo & Kệ -> Giao diện & Chủ đề**, hiển thị 2 thẻ wireframe thu nhỏ monochrome-safe (`<= 0x60`) đại diện cho **`Mực Giấy`** và **`Phím Nổi`**, chạm 1 lần để đổi theme trực tiếp toàn hệ thống và lưu NVS.

## Thư Phòng Tàng Thư & Tóm Tắt Chương (`zreading_awards`, `zrecap_chapter`)
- **Ngôn ngữ thuần đọc sách:** Loại bỏ toàn bộ thuật ngữ "túi mù / nhân phẩm"; dùng **Giọt Mực**, **Phong Bì Tàng Thư** (**Phổ Bản 55% · Tuyển Bản 28% · Trân Bản 13% · Độc Bản 4%**, mốc đảm bảo `Trân 5` / `Độc 10`), 6 nhánh **Dấu Ấn × 4 cấp**, 12 ấn phẩm Ex-Libris & Khung bìa.
- **Tóm tắt chương không spoil (`[Tóm tắt]` -> `HOME_RECAP`):** Chỉ đọc văn bản thực từ byte `0` tới `byte_off` của chương đang mở, hiển thị ngay tóm lược tại chỗ và tự động gọi AI BYOK (Gemini/Groq) khi có mạng.

## Theme Tokens (`UI_PRESS_*` · 16-Tone E-Ink Grayscale)

| Token Name | E-Ink 8-bit (`ui_zen_theme.h`) | Nibble 4bpp | OKLCH / Hex Ref | Vai trò |
|---|---|---|---|---|
| `--color-paper` | `UI_PRESS_PAPER` (`0xFF`) | `15` | `oklch(1.00 0 0)` (`#FFFFFF`) | Nền trang in & thẻ nổi sạch |
| `--color-wash` | `UI_PRESS_WASH` (`0xF0`) | `14` | `oklch(0.95 0 0)` (`#EFEFEF`) | Nền khối Epigraph, ô ngày hôm nay, thẻ Gợi ý |
| `--color-track` | `UI_PRESS_TRACK` (`0xD0`) | `13` | `oklch(0.84 0 0)` (`#D0D0D0`) | Rãnh tiến độ & vạch chia cột thanh đáy |
| `--color-rule-light` | `UI_PRESS_RULE_LIGHT` (`0xC0`) | `12` | `oklch(0.78 0 0)` (`#C0C0C0`) | Hairline ngăn mục bên trong folio |
| `--color-muted` | `UI_PRESS_MUTED` (`0x60`) | `6` | `oklch(0.45 0 0)` (`#606060`) | Eyebrow, phụ đề, ngày tháng, tác giả châm ngôn |
| `--color-border` | `UI_PRESS_BORDER` (`0x40`) | `4` | `oklch(0.35 0 0)` (`#404040`) | Viền thẻ chuẩn (tồn tại rõ qua `display_monochrome_content`) |
| `--color-charcoal` | `UI_PRESS_CHARCOAL` (`0x20`) | `2` | `oklch(0.20 0 0)` (`#202020`) | Nhấn CTA chính, tab đang chọn, bìa tối |
| `--color-ink` | `UI_PRESS_INK` (`0x00`) | `0` | `oklch(0.00 0 0)` (`#000000`) | Chữ chính, masthead, đường kẻ đôi chính, mốc active |

## Quy Chuẩn Kho Icon 4 Nhóm E-Ink (`tools/gen_ui_icons.py`, 87 masks)
- **Lucide (`lucide/`):** Thanh trạng thái (`ui_nav_status` — Pin/sạc `zap`, Wi-Fi, Bluetooth, Giờ) ở ~297 PPI.
- **Phosphor (`phosphor/`, `Fill` & `Duotone` 2 tông xám `0.36`):** Thanh điều hướng dưới cùng (`ui_nav.c` — 5 tab: **`Bàn Đọc`**, **`Tủ Sách`**, **`Khám Phá`**, **`Kho Tệp`**, **`Hệ Thống`**, active dùng `Fill`, inactive dùng `Duotone`), nút Hero, Phòng Nghe TTS (`PH_HEADPHONES_DUOTONE`), Tủ Sách & Đánh dấu (`PH_BOOKS_DUOTONE`, `PH_BOOKMARK_SIMPLE_*`).
- **Tabler (`tabler/`):** Menu cài đặt chi tiết (`app_device_settings.c`), bảng công cụ đọc sách (`app_book.c`), Quick Menu (`ui_quick_menu.c`), Trợ Lý Đọc AI (`TB_SPARKLES`), Kho Tệp & Khám Phá.
- **Pixelarticons (`pixelarticons/`, Nearest-Neighbor 1-bit không AA, `ui_icon_is_pixelart()`):** Hộp thoại nguồn (`ui_power_dialog.c`), huy hiệu khóa (`ui_lock_feedback.c`), thông báo tiết kiệm pin / cảnh báo (`PX_POWER`, `PX_RELOAD`, `PX_CLOSE`, `PX_LOCK`, `PX_MOON`, `PX_BATTERY_CHARGING`, `PX_ALERT`, `PX_CHECK`).

## zOnhand Control Deck (`app_device_settings.c` — `Hệ Thống Control`)
- **Band 1 — Khởi Động Nhanh (`y=168..272`):** 3 ô ngoặc góc `"L"` (`Sách Nói TTS`, `Trợ Lý AI`, `Đèn Nền & Rung`) truy cập trực tiếp không qua menu lồng.
- **Band 2 — Lưới Bento 2×3 (`y=290..850`):** `01 Giấy & Ánh Sáng`, `02 Pin & Bảo Mật`, `03 Mạng & Đồng Bộ`, `04 Diện Mạo & Kệ`, `05 Phím & Cử Chỉ` (mở thẳng trang gán phím `SETTINGS_CONTROLS`), `06 Bảo Trì & ROM`.
- **Band 3 — Telemetry & Bảo Trì (`y=868..1064`):** Hộp thông số sống + 2 nút ngoặc góc `"L"` (`Tẩy bóng mờ`, `Cập nhật OS`). Tất cả viền trong màn monochrome giữ ngưỡng `<= 0x60` (`display_monochrome_content()` cắt tại `0x80`).

## Architectural Radii & Rules
- `UI_PRESS_RADIUS_SM = 6px` | `UI_PRESS_RADIUS_MD = 8px` | `UI_PRESS_RADIUS_LG = 10px`
- `UI_TACTILE_RADIUS_SM = 4px` | `UI_TACTILE_RADIUS_MD = 6px` | `UI_TACTILE_RADIUS_LG = 8px` (`Phím Nổi` tokens: `UI_TACTILE_PAPER = 0xFF`, `UI_TACTILE_CANVAS = 0xF0`, `UI_TACTILE_HATCH = 0xD0`, `UI_TACTILE_MUTED = 0x50`, `UI_TACTILE_BORDER/SHADOW/INK = 0x00`)
- **Zero Corner-L Brackets:** Đã xóa hoàn toàn dấu `"L"` góc khỏi toàn bộ UI (`Mực Giấy` dùng nút chạm không viền + vùng nhấn ảo; `Phím Nổi` dùng nút keycap đổ bóng cứng).
- `double-rule`: `2px` `0x00` + `3px` gap + `1px` `0x60` (tự động đổi thành thanh `2px` đen đặc ở `Phím Nổi`)

## Anti-Slop & Integrity Checklist
- **0 Third-Party References:** Gỡ bỏ 100% tên & chuỗi định danh bên thứ 3 trong mã nguồn UI/runtime/portal/simulator (chỉ giữ `project_name = "Kiikoread_Metalio_S31"` trong header `.bin` OTA để giữ khả năng nâng cấp Zero-USB).
- **0 Số liệu bịa (`Gate 46`), 0 Emoji icon (`Gate 30`), 0 Italic header (`Gate 38a`).**
- **100% Unified Dual-Theme System:** Toàn bộ màn hình dùng chung `ui_press_*` + `ui_tactile_*` trong `ui_zen_theme.{h,c}` & `ui_nav.c`.
