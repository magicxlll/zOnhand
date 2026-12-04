# Design — zOnhand OS v2.1 (Editorial Press — Bespoke E-Ink)

/* Hallmark · route: custom (bespoke) · structure: Editorial Press + Z-Truyen 70/30 Hero Diptych · idea: "Monochrome literary broadsheet with unboxed hairline reading telemetry, AI book-aware epigraph & architectural double-rule ink rail" */
/* Hallmark · pre-emit critique: P5 H5 E5 S5 R5 V5 */
/* Hallmark · nav: bespoke-architectural-ink-rail (5 equal press columns + double top rule + solid 4px active top bar) · contrast: pass (40-41, 16-gray >= 4.5:1) · honest: pass (46) · tokens: pass (48) · icons: pass (30, 0 emoji) · headers: roman-only (38a) · tags: vertical-stack-only (54) */

Hệ thống thiết kế độc bản (**single source of truth**) cho `zOnhand OS` trên máy đọc sách **Metalio E-Ink 4 Plus (`684×1216`, 4bpp 16 tông xám `0x00..0xF0`)**. Kết hợp cấu trúc **Z-Truyện 70/30 Hero Diptych & triết lý *Ma (間)*** cùng mỹ học **Ấn Bản Tạp Chí Đương Đại (Editorial Press)** — loại bỏ hoàn toàn dấu vết BookMuse (không vòng tròn cắt mép, không chấm halftone, không sóng sin, không pill bar trôi nổi, không FAB tìm kiếm tách rời, không huy hiệu `...` trên bìa).

## Genre & Bespoke Structure
- **Genre:** Editorial Press + Z-Truyen Zen Stage Soul (16-tone E-Ink).
- **5 Trụ cột Trang chủ (`app_dashboard.c`):**
  1. **Press Masthead + Lời chào 4 buổi + AI Reading Epigraph (`y = 78..270`):** Ngày tháng eyebrow (`y=90`) + lời chào sáng/trưa/chiều/tối theo giờ thực (`y=126`) + nút tem `"Đổi câu ↻"` bên phải + kẻ đôi báo in (`2px` + `3px` + `1px` tại `y=154`). Khối Châm ngôn Đọc sách AI (`y=166..266`) dùng móc ngoặc kép khắc mực, trích câu ngắn từ AI (Gemini/Groq BYOK theo ngày & tựa sách đang đọc, fallback ~48 câu văn học offline).
  2. **Z-Truyện 70/30 Hero Diptych (`y = 280..654`):**
     - **Trái 68% (`x=36..444`):** Ảnh bìa lớn (`210×300px`) khung dấu định vị góc báo in (`⌜ ⌝ ⌞ ⌟`), thông tin `"ĐỌC GẦN NHẤT"`, tiêu đề 3 dòng word-wrap, tác giả, thanh tiến độ mảnh, 2 nút press (`[Đọc tiếp]` & `[Nghe TTS]`) và 1 dòng trích đoạn chương bên dưới.
     - **Đường kẻ dọc mảnh `1px` (`x=456`)** ngăn tách hoàn toàn không đóng hộp kiểu Z-Truyện.
     - **Phải 32% (`x=472..648`):** Cột **Thống kê đọc thật** (`Chuỗi ngày liên tiếp`, `Phút đọc hôm nay / Mục tiêu`, `Buổi & phút tuần này`, `Tổng số sách trong thư viện`).
  3. **Lịch Đọc 7 Ngày Báo In (`y = 666..782`):** Kẻ phân tách `1px` tại `y=662`, nhãn `"LỊCH ĐỌC TUẦN NÀY"` + tháng/năm, dải 7 ngày `THỨ 2..CN` với ô ngày hôm nay viền sắc nét + thanh mực đáy `3px`.
  4. **Gợi Ý Đọc Hôm Nay & Dải 3 Công Cụ (`y = 796..1076`):** Thẻ đề xuất bìa mini + 3 nút hành động `Z-Truyện | Đọc TTS | Trợ lý AI`.
- **Navigation (`Bespoke Architectural Ink Rail`):**
  - Nền trắng giấy `0xFF` (`y = 1096..1216`) + **Kẻ Đôi Báo In** (`2px` `0x00` tại `y=1096` + `1px` `0x60` tại `y=1101`).
  - **5 cột đều nhau (`x0=12`, `slot_w=132px`, tâm `{78, 210, 342, 474, 606}`):** `Trang chủ | Thư viện | Z-Truyện | Tệp | Cài đặt`.
  - Mục đang chọn: thanh mực đen `5px` neo mép trên (`0x00`) + nền nhấn `0xF0` bo góc `8px` + icon/chữ đen `0x00`; vạch chia cột mảnh `1px` `0xD0` giữa các mục.
- **Lock Screen (`book_ticket.c`):** Header `"zOnhand  /  Ấn Bản Đọc Sách"` + dấu kim cương colophon (`── ◆ ──`) + kẻ đôi báo in.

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
