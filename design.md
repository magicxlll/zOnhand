# Design — zOnhand OS v2.0 (BookMuse E-Ink Studied-DNA)

/* Hallmark · genre: editorial-modern-minimal · theme: studied-DNA (source: BookMuse v1.0.22 APK + 3 screenshots, 16-gray E-Ink adaptation) · design-system: design.md · designed-as-app */
/* Hallmark · pre-emit critique: P5 H5 E5 S5 R5 V5 */
/* Hallmark · nav: N5 (floating-charcoal-pill + detached-search-FAB) · contrast: pass (40-41, 16-gray >= 4.5:1) · honest: pass (46) · tokens: pass (48) · icons: pass (30, 0 emoji) · mobile: pass (684x1216 fixed portrait) */

Hệ thống thiết kế khóa cứng (**single source of truth**) cho toàn bộ giao diện `zOnhand OS` trên máy đọc sách **Metalio E-Ink 4 Plus (`684×1216`, 4bpp 16 tông xám `0x00..0xF0`)**, kế thừa ADN của **BookMuse**.

## Genre & Macrostructure Family
- **Genre:** Editorial Geometric Minimal (`BookMuse studied-DNA` thích ứng E-Ink).
- **App Pages (`Trang chủ`, `Thư viện`, `Z-Truyện`, `Tệp tin`, `Đọc sách nói TTS`, `Trợ lý AI`, `Bạn / Cài đặt`):**
  - Header bất đối xứng với tiêu đề chính gọn trái + họa tiết Bauhaus cắt mép (`crop circle` + `thin orbital ring` + `halftone dot matrix` + `4-line sine wave`) từ `y >= 68`.
  - Bề mặt thẻ phẳng bo tròn đồng trục (`r = 20..24px`, viền mảnh sắc nét `1–2px`, tuyệt đối không bóng đổ mờ).
  - Bố cục thống nhất dùng lưới Bento 2–3 cột, thanh phân đoạn viên thuốc (`segmented pill bar`), và thẻ sách biên tập kèm bìa hình học procedural.
- **Navigation (`N5 Floating Pill + Detached FAB`):**
  - Viên thuốc than chì nổi (`x=24..548, y=1106..1200, r=47`) chứa 4 tab: `Trang chủ | Thư viện | Tệp | Bạn`. Tab đang chọn dùng pill con màu giấy trắng (`0xFF`) chữ đen.
  - Nút tròn tách rời bên phải (`cx=608, cy=1153, r=47`) mở nhanh **`Z-Truyện Online & Tìm kiếm`**.
- **Lock Screen (`book_ticket.c`):** Thẻ đọc sách biên tập kèm họa tiết sóng sin 3 đường và huy hiệu BookMuse.

## Theme Tokens (16-Tone E-Ink Grayscale + OKLCH Reference)

| Token Name | E-Ink 8-bit (`ui_zen_theme.h`) | Nibble 4bpp | OKLCH / Hex Ref | Vai trò |
|---|---|---|---|---|
| `--color-paper` | `UI_MUSE_PAPER` (`0xFF`) | `15` | `oklch(1.00 0 0)` (`#FFFFFF`) | Nền giấy chính, chữ/icon trên nền than `0x20` |
| `--color-surface` | `UI_MUSE_SURFACE` (`0xF0`) | `14` | `oklch(0.95 0 0)` (`#EFEFEF`) | Nền thẻ nổi chính (Hero, Bento, Feed card) |
| `--color-surface-alt` | `UI_MUSE_SURFACE_ALT` (`0xE0`) | `13` | `oklch(0.89 0 0)` (`#E0E0E0`) | Nền rãnh tiến độ, bề mặt phụ |
| `--color-rule` | `UI_MUSE_BORDER_LIGHT` (`0xC0`) | `12` | `oklch(0.78 0 0)` (`#C0C0C0`) | Đường kẻ phân tách hairline `1px` trong thẻ |
| `--color-border` | `UI_MUSE_BORDER` (`0x40`) | `4` | `oklch(0.35 0 0)` (`#404040`) | Viền thẻ chuẩn, vòng quỹ đạo, nét biểu tượng |
| `--color-ink-muted` | `UI_MUSE_INK_MUTED` (`0x60`) | `6` | `oklch(0.45 0 0)` (`#606060`) | Eyebrow ngày, phụ đề, họa tiết sóng & halftone |
| `--color-ink-charcoal` | `UI_MUSE_INK_CHARCOAL` (`0x20`) | `2` | `oklch(0.20 0 0)` (`#202020`) | Điểm nhấn (~5–7%): Medallion Streak, Pill Nav, Primary CTA |
| `--color-ink` | `UI_MUSE_INK_BLACK` (`0x00`) | `0` | `oklch(0.00 0 0)` (`#000000`) | Tiêu đề, chữ chính, nội dung đọc |

## Typography
- **Display Role:** Active UI geometric sans (không italic cho tiêu đề/card head — Gate 38a), cỡ `42–52px` cho tiêu đề trang, `72–76px` (chữ số tabular) cho huy hiệu Streak & Bento Hero stats.
- **Body Role:** System UI font `20–28px`, prose đọc sách giữ `28–40px`.
- **Label Role:** Eyebrow/badge cố định (`ui_text_fixed_vc`) `16–20px`, không tràn đa dòng trên nút bấm (`Gate 49`).

## Spacing & Concentric Radii (Multiples of 4px)
- `page-margin-x`: `36px` (content width `612px`) hoặc `24px` cho nav/FAB.
- `section-gap`: `16–20px` | `card-gap`: `12px` | `card-pad`: `18–22px`.
- `radius-card`: `24px` | `radius-tile`: `20px` | `radius-cover`: `14px` | `radius-pill`: `height / 2`.
- `touch-floor`: Tối thiểu `44×44px` trên mọi nút tròn, ô nguồn và pill CTA.

## E-Ink Motion & Anti-Slop Stance
- **0 Emoji làm icon (`Gate 30`):** Mọi biểu tượng dùng Lucide 4bpp mask hoặc vector nét đều `ui_muse_*`.
- **0 Bóng đổ mờ / Gradient / Blur:** Chỉ dùng mảng phẳng 16-gray, đường viền `1–2px`, halftone dot cluster và sine wave.
- **0 Số liệu bịa (`Gate 46`):** Streak ngày, số phút, số sách, số yêu thích, % đọc đều lấy từ dữ liệu thật (`book_ticket`, `book_progress`, `s_visible_count`, `s_favorite_count`).
- **Tất cả trang dùng chung `ui_muse_*` trong `ui_zen_theme.{h,c}`** để đảm bảo 100% đồng nhất đa trang (`designed-as-app`).
