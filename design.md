# Design — zOnhand OS v2.3 (Broadsheet Wireframe · AI Chapter Recap · Bookshelf Exhibition)

/* Hallmark · route: custom (bespoke) · structure: Asymmetric Magazine Header + Giant Hero 62% + Pure Heraldic Crest & Telemetry 38% + Equal-Height Perspective Bookshelf · idea: "Broadsheet literary workspace with two-line display greeting, right weekly calendar + quote, giant hero cover with AI chapter-so-far recap, clickable bibliophile crest, and equal-height receding bookshelf" */
/* Hallmark · pre-emit critique: P5 H5 E5 S5 R5 V5 */
/* Hallmark · nav: bespoke-architectural-ink-rail (5 equal press columns + double top rule + 5px active top bar + 0xE0 fill) · contrast: pass (40-41, 16-gray >= 4.5:1) · honest: pass (46) · tokens: pass (48) · icons: pass (30, 0 emoji) · headers: roman-only (38a) · tags: vertical-stack-only (54) */

Hệ thống thiết kế độc bản (**single source of truth**) cho `zOnhand OS` trên máy đọc sách **Metalio E-Ink 4 Plus (`684×1216`, 4bpp 16 tông xám `0x00..0xF0`)**. Hoàn thiện theo bố cục tạp chí bất đối xứng, cơ chế **Tóm tắt chương đến vị trí đọc hiện tại** (`zrecap_chapter.{h,c}`), kệ sách chiều sâu đều chiều cao, và ngôn ngữ thuần dân đọc sách (**Thư Phòng Tàng Thư** — *Khai Ấn · Dấu Ấn · Tàng Thư · Giọt Mực*).

## Broadsheet Magazine Home (`app_dashboard.c`, `y = 66..1094`)
1. **Asymmetric Magazine Header (`y = 66..234`):**
   - **Trái (`x=36..218`):** Ngày tháng (`13px`) + Lời chào 2 dòng cỡ lớn kiểu tạp chí (*"Chào / buổi sáng | trưa | chiều | tối"*, faux-bold đôi `38px`) + Số ấn bản (`SỐ XXX · TẠP CHÍ ĐỌC`).
   - **Phải Trên (`x=238..648, y=70..142`):** Lịch đọc 7 ngày gọn (`T2..CN`) có ô đóng khung ngày hôm nay + gạch hoạt động.
   - **Phải Dưới (`x=238..648, y=152..224`):** Dải danh ngôn chạm-để-đổi (`— Tác giả · Chạm đổi câu`), **không có nút nhấn đổi câu**.
   - **Kẻ Đôi Báo In toàn bề rộng (`y=232`)**.
2. **Sân Khấu Hero 62% & Thư Phòng Telemetry 38% (`y = 246..842`):**
   - **Trái:** Ảnh bìa **Hero khổng lồ `344×476px`** center-crop đầy khung + khung sưu tập + tựa sách + thanh tiến độ + **3 nút hành động ngang hàng (`y=788`)**: **`[Tóm tắt]`** (mở `HOME_RECAP` dùng AI tóm tắt từ đầu chương đến `byte_off` hiện tại rồi nhấn `[Đọc tiếp từ vị trí này]`), **`[Đọc tiếp]`**, và **`[TTS]`**.
   - **Phải (Không nút hộp ở đáy):**
     - **Huy Hiệu Độc Giả chạm được (`x=554, y=290`):** Hiển thị Ấn Ký Ex-Libris hoặc Huy hiệu Sách Mở + Bậc + **Giọt Mực** + thanh kinh nghiệm; chạm vào huy hiệu sẽ mở **Thư Phòng Tàng Thư (`HOME_SALON`)**.
     - **Chuỗi Ngày Liên Tiếp + Mục Tiêu Ngày (10 nấc)** + dòng khích lệ.
     - **Lưới 2×2 Chuẩn Đọc Chuyên Nghiệp:** `TỐC ĐỘ (tr/h)`, `ĐỀU ĐẶN (%)`, `SỐ TRANG`, `TỔNG GIỜ`.
     - **`DẤU ẤN KẾ TIẾP` (`X/24`)**.
3. **Kệ Sách Chiều Sâu Đều Chiều Cao (`y = 852..1084`):**
   - **1/3 Trái:** `GỢI Ý HÔM NAY` (`134×176px`) + gáy trang sách 3D.
   - **2/3 Phải:** `ĐỌC GẦN ĐÂY` — **3 quyển gần nhất (không trùng bản sao macOS NFC/NFD)** đứng cạnh nhau cùng **chiều cao chuẩn `176px`**, bề rộng & mép trang 3D thu nhỏ dần (`132 / 114 / 96 px` · mép `6 / 5 / 4 px`) tạo hiệu ứng chiều sâu kệ sách trên mặt kệ chung `y=1066`.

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
