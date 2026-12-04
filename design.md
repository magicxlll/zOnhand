# Design — zOnhand OS v2.2 (Magazine Broadsheet · Collector Blind-Bag Edition)

/* Hallmark · route: custom (bespoke) · structure: Magazine Broadsheet + Giant Hero Showcase + Unboxed Pro Telemetry + Overlapping Deck + Collector Salon · idea: "Living literary broadsheet with magazine masthead, giant hero cover with bottom controls, unboxed reading standards telemetry, blind-bag gacha, and overlapping card deck" */
/* Hallmark · pre-emit critique: P5 H5 E5 S5 R5 V5 */
/* Hallmark · nav: bespoke-architectural-ink-rail (5 equal press columns + double top rule + 5px active top bar + 0xE0 fill) · contrast: pass (40-41, 16-gray >= 4.5:1) · honest: pass (46) · tokens: pass (48) · icons: pass (30, 0 emoji) · headers: roman-only (38a) · tags: vertical-stack-only (54) */

Hệ thống thiết kế độc bản (**single source of truth**) cho `zOnhand OS` trên máy đọc sách **Metalio E-Ink 4 Plus (`684×1216`, 4bpp 16 tông xám `0x00..0xF0`)**. Nâng cấp từ v2.1 thành **Ấn Bản Tạp Chí Sưu Tập Đương Đại** với bố cục Home 5 dải tối ưu và hệ thống giữ chân độc giả (`zreading_awards.{h,c}`): huy chương 4 hạng, cấp độ/danh hiệu, Điểm Mực và **Túi Mù Nhân Phẩm** (Gacha N/R/SR/SSR).

## Magazine Home Layout (`app_dashboard.c`, `y = 66..1094`)
1. **Magazine Broadsheet Masthead (`y = 66..148`):**
   - Thanh kicker báo chí trên cùng (`SỐ XXX · Thứ · Ngày · Tháng` bên trái, `LV.X · XXX ĐIỂM MỰC` bên phải).
   - Tiêu đề chào theo buổi cỡ tạp chí chính giữa (`46px` faux-bold đôi: *Chào buổi sáng / trưa / chiều / tối*) đặt giữa hai tai báo (`TẠP CHÍ ĐỌC · X/24 HUY HIỆU` trái, Ấn Ký Ex-Libris hoặc con dấu `Z` bên phải) và kẻ đôi `y=146`. Bỏ hoàn toàn nút nhấn `"Đổi câu"`.
2. **Lịch Đọc Tuần Ngay Dưới Tiêu Đề (`y = 154..226`):** Dải 7 ngày `T2..CN` cân đối với ngày hôm nay đóng khung + thanh đáy `3px`, chạm để mở mục tiêu & lịch tháng.
3. **Câu Trích Dẫn Chạm Để Đổi (`y = 232..302`):** Dải Wash `0xF0` có thanh nhấn mực trái `3px`, dấu `“`, nội dung 1–2 dòng và phụ đề `"— Tác giả · Chạm để đổi câu"`. Chạm trực tiếp vào dải trích dẫn để xoay vòng danh ngôn AI/Văn học.
4. **Sân Khấu Hero 62% & Thống Kê Chuyên Nghiệp + Túi Mù 38% (`y = 318..850`):**
   - **Trái (`x=36..396`):** Ảnh bìa **Hero khổng lồ `292×396px`** kèm bóng đổ và khung sưu tập tùy biến theo đồ gacha (`Khung Góc`, `SR Khung Khắc Đồng`, `SSR Khung Bảo Tàng + Ấn Ký`). Tựa sách (`22px`), thanh tiến độ và cặp nút `[Đọc tiếp]` / `[Nghe TTS]` đặt gọn phía dưới bìa.
   - **Phải (`x=420..648`):** Cột thống kê không đóng hộp gồm:
     - **Danh Hiệu & Cấp Độ Độc Giả (`Lv.1..99`)** + thanh XP + Ấn ký Ex-Libris `52×52`.
     - **Chuỗi Ngày Liên Tiếp**, `Kỷ lục`, mục tiêu ngày với **thanh 10 nấc thói quen**.
     - **Lưới 2×2 Chuẩn Đọc Chuyên Nghiệp:** `Tốc độ đọc (tr/h)`, `Đều đặn 30 ngày (%)`, `Tổng trang lật`, `Tổng giờ đọc` từ `book_ticket_get_totals()`.
     - **Thành Tích Kế Tiếp** (`X/24`) + Thẻ hành động **`TÚI MÙ NHÂN PHẨM`** mở vào không gian Gacha & Huy chương `HOME_SALON`.
5. **Hàng Sách Đáy (`y = 858..1084`) — Bỏ dải 3 nút phụ:**
   - **1/3 Trái (`x=36..234`):** `GỢI Ý HÔM NAY` với ảnh bìa đứng sắc nét kèm nhãn `GỢI Ý`.
   - **2/3 Phải (`x=256..648`):** `ĐỌC GẦN ĐÂY` xếp **3 bìa sách gần nhất kiểu lá bài gối lên nhau** (`0, 1, 2`) với viền cắt trắng `3px` + bóng đổ, **không tiêu đề chữ**, cùng link `Tất cả sách ›`.

## Hệ Thống Thành Tích & Túi Mù Nhân Phẩm (`zreading_awards.{h,c}`, `HOME_SALON`)
- **6 Nhánh Huy Chương × 4 Cấp (24 huy hiệu):** *Ngọn Lửa Bền Bỉ* (chuỗi), *Hải Lý Trang Sách* (trang lật), *Đồng Hồ Trầm Tĩnh* (giờ đọc), *Kho Tàng Sưu Tập* (số sách), *Kẻ Đọc Giờ Vàng* (đêm/sáng sớm), *Bàn Tay Nhân Phẩm* (số lượt xé túi). Thăng hạng thưởng `+40 / +80 / +150 / +300 Điểm Mực`.
- **12 Vật Phẩm Sưu Tập (`N 55% · R 28% · SR 13% · SSR 4%` · Pity `SR=5`, `SSR=10`):** 10 Ấn ký Ex-Libris & 2 Khung Bìa Hero (`Khung Khắc Đồng`, `Khung Bảo Tàng`) trang bị trực tiếp lên Masthead, Hero Cover và Màn hình khóa (`book_ticket.c`). Trùng nâng sao `1..5` + hoàn `+35 Điểm Mực`.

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
