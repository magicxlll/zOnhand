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
