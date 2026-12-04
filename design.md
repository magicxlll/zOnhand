# Design — zOnhand OS v2.4 (Clean Broadsheet · Owner Greeting · Centered Covers · 3D Perspective Recent Shelf)

/* Hallmark · route: custom (bespoke) · structure: Asymmetric Clean Broadsheet + Personal Owner Greeting + Giant Unadorned Hero 62% + Pure Heraldic Crest & Telemetry 38% + True 3D Perspective Trapezoid Shelf · idea: "Strip redundant rules, progress bars, and cover ornaments so typography, photography, personalized owner greeting, and 3D perspective book covers command an airy 16-gray E-Ink front page" */
/* Hallmark · pre-emit critique: P5 H5 E5 S5 R5 V5 */
/* Hallmark · nav: bespoke-architectural-ink-rail (5 equal press columns + double top rule + 5px active top bar + 0xE0 fill) · contrast: pass (40-41, 16-gray >= 4.5:1) · honest: pass (46) · tokens: pass (48) · icons: pass (30, 0 emoji) · headers: roman-only (38a) · tags: vertical-stack-only (54) */

Hệ thống thiết kế độc bản (**single source of truth**) cho `zOnhand OS` trên máy đọc sách **Metalio E-Ink 4 Plus (`684×1216`, 4bpp 16 tông xám `0x00..0xF0`)**. Tinh giản tối đa các đường kẻ thừa và thanh tiến độ rậm rạp, cá nhân hóa lời chào theo tên chủ thiết bị, căn giữa toàn bộ tên sách trong bìa cũng như dưới Hero, và dựng 3 bìa sách đọc gần nhất theo **hình thang phối cảnh 3D chuẩn mực**.

## Clean Broadsheet Home (`app_dashboard.c`, `y = 66..1084`)
1. **Asymmetric Header Không Kẻ Thừa (`y = 66..224`):**
   - **Trái (`x=36..218`):** Ngày tháng (`13px`) + Lời chào 3 dòng cỡ lớn theo thời gian trong ngày và **tên chủ thiết bị** lấy từ `app_settings_device_name()` (*"Chào / buổi sáng | trưa | chiều | tối, / \<Tên\>."*, mặc định *"bạn."* nếu chưa đặt). Đã **loại bỏ** dòng số ấn bản (`SỐ XXX · TẠP CHÍ ĐỌC`).
   - **Phải Trên (`x=238..648, y=70..140`):** Lịch đọc 7 ngày gọn (`T2..CN`) có ô đóng khung ngày hôm nay; **loại bỏ** đường kẻ ngang phân cách giữa lịch và trích dẫn.
   - **Phải Dưới (`x=238..648, y=150..224`):** Danh ngôn chạm-để-đổi thoáng nhẹ **không khung viền, không nền xám, không vạch đứng dày bên trái** (`— Tác giả · Chạm đổi câu`).
   - **Loại bỏ** kẻ đôi báo in toàn bề rộng bên dưới Header (`y=232`), thay bằng khoảng trắng phân nhịp.
2. **Sân Khấu Hero 62% & Thư Phòng Telemetry 38% (`y = 246..842`):**
   - **Trái (`x=36..438`):**
     - Ảnh bìa **Hero khổng lồ `344×478px`** (`x=63, y=248`) sạch gọn không góc ngoặc (`⌜ ⌝ ⌞ ⌟`), không bóng đổ nặng, không khung kép trang trí (chỉ áp khung sưu tập khi người dùng chủ động trang bị SR/SSR từ Tàng Thư).
     - Tên sách căn **chính giữa trực tiếp dưới bìa Hero** (`x=235, EPD_DRAW_ALIGN_CENTER`), kèm phụ đề tiến độ nhỏ căn giữa (`% · Chương X` hoặc `Chưa mở · 0%`), **loại bỏ** thanh tiến độ đen.
     - 3 nút hành động ngang hàng (`y=788`): **`[Tóm tắt]`** (`HOME_RECAP` chống spoil), **`[Đọc tiếp]`**, **`[TTS]`**.
   - **Phải (`x=460..648`):**
     - **Huy Hiệu Độc Giả chạm được (`x=554, y=288`):** Mở **Thư Phòng Tàng Thư (`HOME_SALON`)**, kèm Danh hiệu + `Bậc · Giọt Mực`; **loại bỏ** thanh XP đen dưới Giọt Mực.
     - Chuỗi Ngày Liên Tiếp + Mục Tiêu Ngày (10 nấc) + Lưới 2×2 (`TỐC ĐỘ`, `ĐỀU ĐẶN`, `SỐ TRANG`, `TỔNG GIỜ`).
     - **`DẤU ẤN KẾ TIẾP` (`X/24`):** Tên huy hiệu mục tiêu & tiến độ chữ gọn nhẹ, **loại bỏ** thanh tiến độ đen bên dưới.
3. **Kệ Sách Phối Cảnh 3D & Bìa Sạch (`y = 852..1084`):**
   - **Bìa sách procedural & fallback (`BOOK_AUTO_COVER_VERSION = 5u`, `ui_press_draw_book_cover`):** Loại bỏ toàn bộ viền trong, đường kẻ phụ, dấu kim cương, vạch gáy, mã số 4 chữ số, sticker `GỢI Ý`, gáy trang 3D nhân tạo và thanh kệ đáy; giữ mặt bìa tối giản + tên sách căn **chính giữa** bìa, đồng thời lọc bỏ glyph ngoài font (`ui_press_sanitize_cover_title`) tránh ô vuông thiếu chữ.
   - **1/3 Trái (`GỢI Ý HÔM NAY`):** 1 bìa sách sạch (`134×176px` tại `x=69, y=892`).
   - **2/3 Phải (`ĐỌC GẦN ĐÂY` — 3 Hình Thang Phối Cảnh 3D `draw_home_cover_trapezoid`):** 3 quyển gần nhất đứng nghiêng cùng chiều sâu thực (cạnh trái lùi xa `y=906..1054` cao `148px`, cạnh phải gần mắt `y=888..1072` cao `184px`, bề rộng `132px` tại `x=268 / 384 / 500`), vẽ từ sau ra trước (`2 -> 1 -> 0`) với vạch cắt trắng `2px` tách lớp sắc nét và ánh xạ texture chuẩn phối cảnh `u = (t * k) / (1 + t * (k - 1))`.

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

## Architectural Radii & Rules
- `UI_PRESS_RADIUS_SM = 6px` (cover, badges, calendar focus, epigraph block)
- `UI_PRESS_RADIUS_MD = 8px` (press CTA buttons, icon stamps, search field, source tiles, tool strip)
- `UI_PRESS_RADIUS_LG = 10px` (folio cards, profile & settings cards)
- `double-rule`: `2px` `0x00` + `3px` gap + `1px` `0x60`

## Anti-Slop & Integrity Checklist
- **0 BookMuse tells:** Không vòng tròn cắt mép đen, không halftone dot, không sóng sin 4 đường, không pill bottom nav, không detached round FAB, không badge `...` trên bìa sách.
- **0 Số liệu bịa (`Gate 46`):** Toàn bộ chuỗi ngày, phút hôm nay, buổi/tuần, tổng số sách đọc từ `book_ticket` & `scan_books()`.
- **0 Emoji icon (`Gate 30`) & 0 Italic header (`Gate 38a`).**
- **100% Unified System:** Toàn bộ 9 màn hình dùng chung `ui_press_*` trong `ui_zen_theme.{h,c}` + `ui_nav.c`.
