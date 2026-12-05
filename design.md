# Design — zOnhand OS v2.5 (Hallmark De-Fork · 4-Family E-Ink Icons · 2-Corner `"L"` Brackets · Control Deck)

/* Hallmark · route: custom (bespoke) · structure: Asymmetric Clean Broadsheet + 2-Corner "L" Action Brackets + 4-Family E-Ink Icon Classification + zOnhand Control Deck (3 Quick Tiles + 2x3 Bento + Live Telemetry) · idea: "Replace capsule pills and generic fork rows with an unmistakable architectural press system: 4 dedicated icon families tuned to E-Ink PPI and monochrome thresholds, corner-L action brackets, and ergonomic Control Deck navigation" */
/* Hallmark · pre-emit critique: P5 H5 E5 S5 R5 V5 */
/* Hallmark · nav: bespoke-architectural-ink-rail (5 equal press columns + double top rule + 5px active top bar + 0xE0 fill) · contrast: pass (40-41, 16-gray >= 4.5:1) · honest: pass (46) · tokens: pass (48) · icons: pass (30, 0 emoji) · headers: roman-only (38a) · tags: vertical-stack-only (54) */

Hệ thống thiết kế độc bản (**single source of truth**) cho `zOnhand OS` trên máy đọc sách **Metalio E-Ink 4 Plus (`684×1216`, 4bpp 16 tông xám `0x00..0xF0`)**. Tinh giản tối đa các đường kẻ thừa và thanh tiến độ rậm rạp, cá nhân hóa lời chào theo tên chủ thiết bị, căn giữa toàn bộ tên sách trong bìa cũng như dưới Hero, và dựng 3 bìa sách đọc gần nhất theo **hình thang phối cảnh 3D chuẩn mực**.

## Clean Broadsheet Home (`app_dashboard.c`, `y = 66..1084`) & `v0.0.5` Updates
1. **Asymmetric Header Không Kẻ Thừa (`y = 66..224`):**
   - **Trái (`x=36..208`):** Ngày tháng (`13px`) + Lời chào 3 dòng cỡ lớn theo thời gian trong ngày và **tên chủ thiết bị** lấy từ `app_settings_device_name()` (*"Chào / buổi sáng | trưa | chiều | tối, / \<Tên\>."*, mặc định *"bạn."* nếu chưa đặt). Đã **loại bỏ** dòng số ấn bản (`SỐ XXX · TẠP CHÍ ĐỌC`).
   - **Khoảng đệm Lời chào & Lịch (`ui_press_draw_time_sky_emblem`):** Biểu tượng bầu trời theo giờ (mặt trời sáng/trưa/chiều hoặc trăng khuyết tối + sao nhỏ lồng sau đám mây nền giấy) đặt tự nhiên ở khoảng trống giữa Lời chào và Lịch (hỗ trợ cả **Mực Giấy** & **Phím Nổi**).
   - **Phải Trên (`x=252..648, y=70..140`):** Lịch đọc 7 ngày gọn (`T2..CN`) có ô đóng khung ngày hôm nay; **loại bỏ** đường kẻ ngang phân cách giữa lịch và trích dẫn.
   - **Phải Dưới (`x=252..648, y=150..224`):** Danh ngôn chạm-để-đổi thoáng nhẹ **không khung viền, không nền xám, không vạch đứng dày bên trái** (`— Tác giả · Chạm đổi câu`).
   - **Vạch ngăn mảnh xám (`y=234` Mực Giấy / `y=152` Phím Nổi):** Đường kẻ `1px` `UI_PRESS_RULE_LIGHT` / `UI_PRESS_MUTED` tách nhẹ vùng Header/Lịch phía trên khỏi bìa Hero lớn phía dưới.
2. **Sân Khấu Hero 62% & Thư Phòng Telemetry 38% (`y = 246..842`):**
   - **Trái (`x=36..438`):**
     - Ảnh bìa **Hero khổng lồ `344×478px`** (`x=63, y=248`) sạch gọn không góc ngoặc (`⌜ ⌝ ⌞ ⌟`), không bóng đổ nặng, không khung kép trang trí (chỉ áp khung sưu tập khi người dùng chủ động trang bị SR/SSR từ Tàng Thư).
     - Tên sách căn **chính giữa trực tiếp dưới bìa Hero** (`x=235, EPD_DRAW_ALIGN_CENTER`), kèm phụ đề tiến độ nhỏ căn giữa (`% · Chương X` hoặc `Chưa mở · 0%`), **loại bỏ** thanh tiến độ đen.
     - 3 nút hành động ngang hàng (`y=788`) **bỏ viền con nhộng**, vẽ bằng **`ui_press_draw_bracket_btn()` (2 góc `"L"` đối chéo trái-trên `┌` & phải-dưới `┘` + icon Phosphor)**: **`Tóm tắt`** (`UI_ICON_PH_SPARKLE_DUOTONE`), **`Đọc tiếp`/`Khám phá`** (`UI_ICON_PH_BOOK_OPEN_TEXT_FILL` / `UI_ICON_PH_COMPASS_FILL`), **`TTS`** (`UI_ICON_PH_HEADPHONES_DUOTONE`).
   - **Phải (`x=460..648`):**
     - **Huy Hiệu Độc Giả chạm được (`x=554, y=288`):** Mở **Thư Phòng Tàng Thư (`HOME_SALON`)**, kèm Danh hiệu + `Bậc · Giọt Mực`; **loại bỏ** thanh XP đen dưới Giọt Mực.
     - Chuỗi Ngày Liên Tiếp + Mục Tiêu Ngày (10 nấc) + Lưới 2×2 (`TỐC ĐỘ`, `ĐỀU ĐẶN`, `SỐ TRANG`, `TỔNG GIỜ`).
     - **`DẤU ẤN KẾ TIẾP` (`X/24`):** Tên huy hiệu mục tiêu & tiến độ chữ gọn nhẹ, **loại bỏ** thanh tiến độ đen bên dưới.
3. **Kệ Sách Phối Cảnh 3D & Bìa Sạch (`y = 852..1084`):**
   - **Bìa sách procedural & fallback (`BOOK_AUTO_COVER_VERSION = 5u`, `ui_press_draw_book_cover`):** Loại bỏ toàn bộ viền trong, đường kẻ phụ, dấu kim cương, vạch gáy, mã số 4 chữ số, sticker `GỢI Ý`, gáy trang 3D nhân tạo và thanh kệ đáy; giữ mặt bìa tối giản + tên sách căn **chính giữa** bìa, đồng thời lọc bỏ glyph ngoài font (`ui_press_sanitize_cover_title`) tránh ô vuông thiếu chữ.
   - **1/3 Trái (`GỢI Ý HÔM NAY`):** 1 bìa sách sạch (`134×176px` tại `x=69, y=892`).
   - **2/3 Phải (`ĐỌC GẦN ĐÂY` — 3 Hình Thang Phối Cảnh 3D `draw_home_cover_trapezoid`):** 3 quyển gần nhất đứng nghiêng cùng chiều sâu thực (cạnh trái lùi xa `y=906..1054` cao `148px`, cạnh phải gần mắt `y=888..1072` cao `184px`, bề rộng `132px` tại `x=268 / 384 / 500`), vẽ từ sau ra trước (`2 -> 1 -> 0`) với vạch cắt trắng `2px` tách lớp sắc nét và ánh xạ texture chuẩn phối cảnh `u = (t * k) / (1 + t * (k - 1))`.

## Thư Phòng Tàng Thư 100 Huy Hiệu & Tóm Tắt Chương (`zreading_awards`, `zrecap_chapter`)
- **Kinh tế Mực Spec §5.1–§5.2 & Session RAM-only (`v0.0.2`):** Phiên đọc hợp lệ `>= 8 phút` tính `floor(phút/5)+2 Mực` (trần `16 Mực/phiên`, `40 Mực/ngày` thời gian đọc), chỉ giữ trên RAM trong Reader (idle `120s`, turn dwell `>= 2s`) và flush atomic 1 lần khi thoát qua `book_ticket_record_session()`; thưởng thêm `+3/chương`, `+20/cuốn` (chống trùng theo `book_hash` ring), `+5` quay lại sau 7 ngày, `+10` mục tiêu ngày, `+25` hoàn bộ `20/20`.
- **Bộ 100 Huy Hiệu & Pity Kép Dual-Theme (`Mực Giấy` + `Phím Nổi`):** **`60 Mực`** = 1 **Khai Ấn** (`Thường 60% · Tinh 25% · Hiếm 12% · Di sản 3%`), `Pity 5` bảo đảm `Hiếm+`, `Pity 12` cho **Chọn 1 trong 3 huy hiệu mới**; trùng tách **Mảnh Huy Hiệu** (`+6..+35`) để đúc **Hiếm (30M) / Di sản (60M)**; đủ `19/20` bộ tự mở vĩnh viễn **`#20 Độc bản` (+25 Mực)**. Song hành **6 nhánh Dấu Ấn × 6 bậc (`Sơ Ấn -> Kỳ Tích = 36 Dấu Ấn`)** và **Tàng Thư 5 bộ × 3 trang** hiển thị trực tiếp sprite `64×64` 2bpp PackBits RLE (`ui_press_draw_badge_100`).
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

## Quy Chuẩn Kho Icon 4 Nhóm E-Ink (`tools/gen_ui_icons.py`, 100 masks)
- **Lucide (`lucide/`):** Thanh trạng thái (`ui_nav_status` — Pin/sạc `zap`, Wi-Fi, Bluetooth, Giờ) ở ~297 PPI.
- **Phosphor (`phosphor/`, `Fill` & `Duotone` 2 tông xám `0.36`):** Thanh điều hướng dưới cùng (`ui_nav.c` — 5 tab: **`Bàn Đọc`** dùng Đèn Bàn `UI_ICON_PH_LAMP_*`, **`Tủ Sách`**, **`Khám Phá`**, **`Mực`** (Không Gian Mực — `UI_ICON_PH_DROP_*`), **`Hệ Thống`**, active dùng `Fill` + khung 2 góc `"L"`, inactive dùng `Duotone`; `Kho Tệp` truy cập qua `Tủ Sách -> Tile 0`), nút Hero, Phòng Nghe TTS (`PH_HEADPHONES_DUOTONE`), Tủ Sách & Đánh dấu (`PH_BOOKS_DUOTONE`, `PH_BOOKMARK_SIMPLE_*`), Không Gian Mực (`PH_FEATHER_*`, `PH_HEART_*`, `PH_QUOTES_*`).
- **Tabler (`tabler/`):** Menu cài đặt chi tiết (`app_device_settings.c`), bảng công cụ đọc sách (`app_book.c`), Quick Menu (`ui_quick_menu.c`), Trợ Lý Đọc AI (`TB_SPARKLES`), Không Gian Mực (`TB_FLAG`, `TB_TRASH`, `TB_SEND`), Kho Tệp & Khám Phá.
- **Pixelarticons (`pixelarticons/`, Nearest-Neighbor 1-bit không AA, `ui_icon_is_pixelart()`):** Hộp thoại nguồn (`ui_power_dialog.c`), huy hiệu khóa (`ui_lock_feedback.c`), thông báo tiết kiệm pin / cảnh báo (`PX_POWER`, `PX_RELOAD`, `PX_CLOSE`, `PX_LOCK`, `PX_MOON`, `PX_BATTERY_CHARGING`, `PX_ALERT`, `PX_CHECK`).

## zOnhand Control Deck (`app_device_settings.c` — `Hệ Thống Control`)
- **Band 1 — Khởi Động Nhanh (`y=168..272`):** 3 ô ngoặc góc `"L"` (`Sách Nói TTS`, `Trợ Lý AI`, `Đèn Nền & Rung`) truy cập trực tiếp không qua menu lồng.
- **Band 2 — Lưới Bento 2×3 (`y=290..850`):** `01 Giấy & Ánh Sáng`, `02 Pin & Bảo Mật`, `03 Mạng & Đồng Bộ`, `04 Diện Mạo & Kệ`, `05 Phím & Cử Chỉ` (mở thẳng trang gán phím `SETTINGS_CONTROLS`), `06 Bảo Trì & ROM`.
- **Band 3 — Telemetry & Bảo Trì (`y=868..1064`):** Hộp thông số sống + 2 nút ngoặc góc `"L"` (`Tẩy bóng mờ`, `Cập nhật OS`). Tất cả viền trong màn monochrome giữ ngưỡng `<= 0x60` (`display_monochrome_content()` cắt tại `0x80`).

## Architectural Radii & Rules
- `UI_PRESS_RADIUS_SM = 6px` (cover, badges, calendar focus, epigraph block)
- `UI_PRESS_RADIUS_MD = 8px` (press buttons, icon stamps, search field, source tiles, tool strip)
- `UI_PRESS_RADIUS_LG = 10px` (folio cards, profile & Control Deck bento modules)
- `ui_press_draw_two_corners`: 2 ngoặc `"L"` chéo (`┌` trái-trên, `┘` phải-dưới) cho CTA & tab đang chọn.
- `double-rule`: `2px` `0x00` + `3px` gap + `1px` `0x60`

## Anti-Slop & Integrity Checklist
- **0 BookMuse tells:** Không vòng tròn cắt mép đen, không halftone dot, không sóng sin 4 đường, không pill bottom nav, không detached round FAB, không badge `...` trên bìa sách.
- **0 Số liệu bịa (`Gate 46`):** Toàn bộ chuỗi ngày, phút hôm nay, buổi/tuần, tổng số sách đọc từ `book_ticket` & `scan_books()`.
- **0 Emoji icon (`Gate 30`) & 0 Italic header (`Gate 38a`).**
- **100% Unified System:** Toàn bộ 10 màn hình dùng chung `ui_press_*` & `ui_tactile_*` trong `ui_zen_theme.{h,c}` + `ui_nav.c`.

## Không Gian Mực Dual-Theme & Chia Sẻ Trong Trình Đọc (`v2.6`)
- **Đổi Bottom Dock Slot 3 -> `Mực` (`app_ink_space` index 9):** Dùng icon Giọt Mực (`UI_ICON_PH_DROP_DUOTONE` / `UI_ICON_PH_DROP_FILL`); `Kho Tệp` (`app_files` index 2) vẫn mở trực tiếp từ `Tủ Sách -> Tile 0`.
- **Không Gian Mực Dual-Theme (`app_ink_space.{h,c}` + `net/zink_space_{model,api}.{h,c}`):**
  - Hỗ trợ song song cả **Mực Giấy** (Editorial Broadsheet, vạch dọc nhấn trích dẫn `3px`, thẻ mở nền trắng, hairline phân cách) và **Phím Nổi** (Tactile Mechanical Deck, thẻ bóng cứng `3px`, dải chéo Ben-Day/stripe trên tin trích dẫn, keycap CTA, nhãn gạch đầu mục `ui_tactile_draw_section_header`).
  - 5 chế độ bảng tin (`Mới | Yêu thích | Ngẫu nhiên | Chủ đề | Đã lưu`), 2 loại tin (`Tin sách` & `Tin trích dẫn`), Trang Tác Phẩm (`INK_VIEW_BOOK`), Chi tiết + 3 phản hồi đóng (`Muốn đọc | Đã đọc | Cảm ơn` — không bình luận mở), Soạn thảo + Xem trước bắt buộc + Bàn phím (`INK_VIEW_COMPOSE*`), và Quyền riêng tư & Hộp gửi ngoại tuyến (`INK_VIEW_IDENTITY`).
  - **Privacy-First & Offline-First:** Zero hồ sơ người dùng / zero tìm người / zero theo dõi / zero DM (`404` trên API), `bookmark` sách chỉ lưu trên máy, mặc định `drifting_alias`, cảnh báo bắt buộc ở chế độ `fixed_alias`, khóa đồng bộ khi đang đọc sách hoặc pin `<10%`.
  - **Hallmark Polish (`v0.0.5`):** Mọi nút chọn (`Chia sẻ` header, `♥ N`, `Đã lưu`/`Lưu sách`, `Cảm nhận`, `Cùng sách ›`, chip chủ đề, `← Trước`/`Sau →` & trang chi tiết) đều bỏ viền bo tròn và bỏ fill đen; hàng tác vụ căn cùng chân với `[TRÍCH DẪN]`, khung quote feed & detail co gọn vừa nội dung thực.
- **Hộp Kho Báu (`v0.0.5`, đổi tên từ `Thư Phòng Tàng Thư`):** Phong bì Khai Ấn kiểu thư Châu Âu kèm dấu triện sáp nổi (`ui_press_draw_blind_bag()`), mọi ô chưa mở (Lõi 100, `#20`, Mở rộng `.zpk`) được niêm phong sau `ui_press_draw_mystery_envelope()`, lược bỏ câu chữ rườm rà và thu gọn ghi chú đáy còn 3 dòng.
- **Trình Đọc `Chia sẻ Mực` (`app_book.c`, `READER_PANEL_SHARE_INK`):**
  - Thanh công cụ dưới cùng mở rộng thành 3 nút `Nghe TTS | Hỏi AI | Chia sẻ Mực`.
  - Bảng sheet chia sẻ 2 tab (**`Chia sẻ Sách`** | **`Trích dẫn hay`**) rút câu trích văn học thực từ trang đang mở (`extract_page_quote_candidates`), đọc tên sách sạch (`Dế Mèn Phiêu Lưu Ký`), **không gọi mạng trong lúc đọc**: cho phép đẩy nhanh vào Hộp gửi ngoại tuyến (`zink_space_enqueue_*`) hoặc chuyển sang `app_ink_space` biên tập trước khi đăng.

## Chuẩn Tỷ Lệ Chữ & Độ Nét 4.7" ~297 PPI (`v0.0.9` — Hallmark Ergonomic Scale `>= 1.5x`)
- **Nguyên tắc vật lý (~11.7 px/mm):** Trên màn E-Ink 4.7" (`684×1216`), mọi chữ UI `< 20px` đều gây mỏi mắt/mờ nét; toàn bộ giao diện sử dụng hệ token khóa `UI_TYPE_*` & `UI_ICON_SZ_*` trong `ui_zen_theme.h`:
  - `UI_TYPE_MICRO = 20px` (eyebrow, kicker, metadata — thay 10–14px cũ)
  - `UI_TYPE_CAPTION = 23px` (nhãn đáy nav `24px`, giờ/tác giả/mô tả ngắn — thay 14–16px)
  - `UI_TYPE_BODY = 28px` (nội dung thẻ, nút chính, danh sách — thay 17–20px)
  - `UI_TYPE_SUBHEAD = 34px` (tiêu đề thẻ, tên sách, nút hành động lớn — thay 21–25px)
  - `UI_TYPE_TITLE = 44px` (tiêu đề trang / modal — thay 28–34px)
  - `UI_TYPE_DISPLAY = 56px` (masthead tạp chí, lời chào lớn, chỉ số chính — thay 34–46px)
  - Icon tokens: `UI_ICON_SZ_SM = 28px`, `UI_ICON_SZ_MD = 36px`, `UI_ICON_SZ_LG = 44px`, `UI_ICON_SZ_NAV = 52px` (Thanh điều hướng dưới cùng).
- **Kỹ thuật chống mảnh & chống răng cưa (`ttf_aa_tone.h`, `ui_font.c`, `tools/gen_ui_icons.py`):**
  - Bảng gamma E-Ink `0.52` (`ttf_aa_coverage`) đẩy mép chống răng cưa xám nhạt thành nét mực đen chắc, giữ nguyên nền trắng sạch.
  - Bồi nét vector tự nhiên FreeType (`FT_Outline_EmboldenXY` adaptive `3..5` bước cho UI trong `ui_font.c` & `ttf_set_stroke_adjust_fine(4)` cho phông hệ thống ngoài SD).
  - Tăng bề dày nét SVG trước khi supersample `gen_ui_icons.py` (`Phosphor x1.25`, `Lucide/Tabler x1.20` `>= 2.35`, `duotone opacity 0.40`).
- **Biểu tượng Đèn Bàn Học (`UI_ICON_PH_LAMP_*`):** Thay biểu tượng đèn ngủ dây giật thành đèn bàn học gập khớp cổ điển (chân đế bàn phẳng, 2 khớp khuỷu tay, chụp đèn nón hướng chéo xuống góc phải kèm 3 tia sáng đọc sách).
