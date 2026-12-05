# zOnhand Pre-Release Debug Version Log (`docs/DEBUG_LOG.md`)

> Quy ước mã debug nội bộ (áp dụng từ **2026-12-05** khi firmware chưa phát hành chính thức):  
> Sau **mỗi phiên debug hoặc tích hợp tính năng**, tăng tuần tự mã debug theo chuỗi `zOnhand v0.0.1`, `zOnhand v0.0.2`, `zOnhand v0.0.3`… và ghi nhận rõ phạm vi thay đổi + kết quả kiểm thử dưới đây. *(Giữ nguyên `PROJECT_NAME = "Kiikoread_Metalio_S31"` để đảm bảo tương thích nâng cấp Zero-USB OTA.)*

---

## `zOnhand v0.0.1` (`2026-12-05`)
- **Phạm vi:**
  - Nghiên cứu đối chiếu toàn diện hệ thống huy hiệu (100 item × 5 theme) & logic tính Mực giữa [zOnhand-FW-SPEC.md](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/zEink/zOnhand-FW-SPEC.md) và `zreading_awards` / `book_ticket` / `app_book.c` tại [BADGES_100_AND_INK_ANALYSIS.md](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/docs/BADGES_100_AND_INK_ANALYSIS.md).
  - Cài đặt global skill **`logo-design`** (`kaankiziltug/logo-design-skill`) vào `~/.gemini/config/plugins/logo-design-skill` và liên kết vào `~/.gemini/config/skills/logo-design` + `~/.agents/skills/logo-design`.
  - Thiết kế toàn bộ **100 huy hiệu E-Ink (5 Theme × 20 item, 5 độ hiếm)** ở dạng SVG thuần hình học + bộ xem trước [preview.html](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/design-preview/badges-100/preview.html) và 6 bảng Contact Sheet PNG (`sheet_01..sheet_06`) trong `design-preview/badges-100/` (chưa chỉnh sửa firmware C/C++, chờ duyệt trước khi tích hợp).
- **Kiểm định:**
  - `svg_audit.py`: `100/100 SVGs`, **`0 FAIL`**, trung bình **`98.9/100`**.
  - `eink_pack_stats.json`: `64×64` 2bpp PackBits RLE = **`72,383 B` (`70.69 KiB`)** cho 100 huy hiệu (`13.4%` phần dư `ota_0`).
  - Visual QA subagent: **`VISUAL_QA_STATUS: PASS (0 defects)`** trên toàn bộ 6 Contact Sheet (`#001..#100` + đa tỷ lệ `96/64/48/32/24px` + nền tối).
- **Trạng thái firmware:** Không sửa đổi file `.c/.h` trong `firmware/zonhand-os/main/`.

---

## `zOnhand v0.0.2` (`2026-12-05`)
- **Phạm vi:**
  - Tạo [gen_badges_100.py](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/firmware/zonhand-os/tools/gen_badges_100.py) nén 100 SVG (`design-preview/badges-100/`) thành [zbadges_100_pack.h](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/firmware/zonhand-os/main/assets/zbadges_100_pack.h) (`64×64` 2bpp PackBits RLE = `72,383 B` / `70.69 KiB`, `0` host `/Volumes/` paths).
  - Nâng cấp [zreading_awards.h](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/firmware/zonhand-os/main/book/zreading_awards.h) & [zreading_awards.c](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/firmware/zonhand-os/main/book/zreading_awards.c) lên **100 huy hiệu** + Spec §5.2 (`>= 8 phút` mới tính Mực `floor(m/5)+2`, trần `16/phiên` & `40/ngày`, idempotent book-hash ring `+3/chương`, `+20/cuốn`, `+5` quay lại sau 7 ngày, `+10` mục tiêu ngày, `+25` hoàn bộ 20/20, `60 Mực = 1 Khai Ấn`, `pity_sr = 5`, `pity_new = 12` chọn 1/3, Fragments chế tác `30/60`, tự mở `#20 Độc bản` ở `19/20`), **6×6 = 36 Dấu Ấn** (`Sơ Ấn -> Kỳ Tích`), và migration `state_v1 -> state_v2`.
  - Thêm blitter `ui_press_draw_badge_100()` trong [ui_zen_theme.h](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/firmware/zonhand-os/main/ui/ui_zen_theme.h) & [ui_zen_theme.c](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/firmware/zonhand-os/main/ui/ui_zen_theme.c) (1 KiB stack decode, giữ nền tối `#20 Độc bản` không double-invert, 6 bậc huy hiệu `I..VI`), mở khóa giới hạn seal `< ZBADGE_COUNT` (`100u`) trên Home, Masthead, Hero Frame và Lock Ticket ([book_ticket.c](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/firmware/zonhand-os/main/book/book_ticket.c)).
  - Đổi [app_book.c](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/firmware/zonhand-os/main/apps/app_book.c) & [book_ticket.h](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/firmware/zonhand-os/main/book/book_ticket.h) sang **Session RAM-only** trong lúc đọc (bỏ flush NVS 30 giây, siết idle 120s, turn dwell `>= 2000ms`, flush atomic 1 lần khi thoát qua `book_ticket_record_session()`).
  - Thiết kế lại **Thư Phòng Tàng Thư** (`HOME_SALON`) hỗ trợ song song **Mực Giấy** & **Phím Nổi** trong [app_dashboard.c](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/firmware/zonhand-os/main/apps/app_dashboard.c): 60 Mực Khai Ấn, 3 thẻ Pity-12 Chọn 1/3, lưới 6×6 Dấu Ấn (`X/36`), Tàng Thư 5 bộ × 3 trang (`#20 Độc bản` spotlight ở trang 3) kèm trang bị / đúc Mảnh.
- **Kiểm định:**
  - `zreading_awards_host_test`, `zink_space_host_test`, `ui_icon_generator_host_test.py`, `ink_space.test.mjs` (`3/3`), `load_500.mjs`: **PASS 100%**.
  - Release ESP32-S31 (`build_zonhand.py` + `verify_zonhand_release.py`): **PASS** (`size=4,791,952 B`, `ota_slot_free_bytes=450,928 B`, `sha256=8d974249adab694c72ae8e0efa5b31f9507680ee85a1ba14293a7dadccf56712`, `zero_usb_ota_compatible=true`, `binary_zero_pii_verified=true`).
  - `bash sim/test_zonhand.sh`: **PASS 100%** (`31/31` BMP→PNG, `tts_capture.wav rms=1723.4`, `pico_ota_inspect -> ready=1`).
  - Visual QA subagent 2 vòng (vá UTF-8 `%.Ns` ở `DANH HIỆU`, trùng mũi tên phân trang, tương phản huy hiệu khóa & wrap thumbnail): **`Final Verdict: PASS (0 defects)`**.

---

## `zOnhand v0.0.3` (`2026-12-05`)
- **Phạm vi (Preview & DesignBriefs ONLY — zero firmware `.c/.h` changes):**
  - Áp dụng quy trình **`logo-design` skill** theo [.orca/drops/zOnhand-AI-IMPLEMENTATION-PROMPT.md](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/.orca/drops/zOnhand-AI-IMPLEMENTATION-PROMPT.md) và [.orca/drops/zOnhand-Content-Pack-Spec.md](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/.orca/drops/zOnhand-Content-Pack-Spec.md), dựng trọn bộ **108 huy hiệu & vật phẩm mở rộng** (6 collection: `theme_book_genres` 24, `theme_reading_rituals` 16, `theme_original_arcana` 16, `theme_magic_kit` 12 gồm `magicbook` & `magic_lock`, `theme_vietnam_landmarks` 20, `theme_world_landmarks` 20) trong [design-preview/badges-expansion-108/](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/design-preview/badges-expansion-108/preview.html).
  - Sinh đầy đủ **108 SVG 64×64**, **108 file DesignBrief JSON** (`design-briefs/*.json` theo Spec §5 kèm checksum SHA-256 & `LandmarkDefinition` cho cả 40 địa danh Spec §4), `catalog_108.json` (zero trùng ID với `catalog_100.json`), `eink_pack_stats.json`, **7 Contact Sheet PNGs** (`sheets/sheet_01..sheet_07`), và trang [preview.html](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/design-preview/badges-expansion-108/preview.html) tương tác offline.
- **Kiểm định:**
  - `audit_all.py` (`logo-design/scripts/svg_audit.py`): `108/108 SVGs`, **`0 FAIL`**, trung bình **`97.2/100`**, min **`91/100`**, `40/40` Landmarks, zero `white-knockout`, `ip_review_status = passed`.
  - `build_preview.py`: **1bpp PackBits RLE = `45,812 B` (`44.74 KiB`)** · **2bpp PackBits RLE = `79,765 B` (`77.90 KiB`)** (đóng gói SD external pack, `0` phình core firmware).
  - Visual QA subagent 2 vòng trên toàn bộ 7 Contact Sheets (`80px` SVG / `48px` 2bpp / `48px & 32px` 1bpp Mono / Dark Ground; vá 4 đường cung trăng khuyết dây cung `== 2*r_outer` & căn tọa độ lẻ 32px cho khung `Common`/`Unique`/`open_book`): **`FINAL_VERDICT: PASS (0 defects)`**.
- **Trạng thái firmware:** Chưa chỉnh sửa bất kỳ file nào trong `firmware/` hay `sim/` (chờ user duyệt `preview.html`).
