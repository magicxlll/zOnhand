# SPDX-License-Identifier: Apache-2.0
"""Theme 02: Nghi thức đọc (`theme_reading_rituals`, 16 badges per Spec §3.2)."""
from __future__ import annotations

from badge_core import (
    CHARCOAL,
    INK,
    PAPER,
    WASH,
    circle_ring_evenodd,
    diamond,
    el_circle,
    el_ellipse,
    el_line,
    el_path,
    el_poly,
    el_rect,
    open_book_contour,
    star4,
)


def _fg(inv: bool) -> str:
    return PAPER if inv else INK


def _mid(inv: bool) -> str:
    return WASH if inv else CHARCOAL


def _r01(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Dòng đầu tiên: nib drop touching opening horizontal baseline + single dot
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 32 14 L 40 28 L 32 37 L 24 28 Z", fill="none", stroke=fg, sw=2.2),
        el_line(32, 14, 32, 27, stroke=mid, sw=1.5),
        el_circle(32, 28, 2.0, fill=fg),
        el_line(18, 44, 46, 44, stroke=fg, sw=2.2),
        el_line(24, 49, 40, 49, stroke=mid, sw=1.6),
    ]


def _r02(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Năm buổi tối: 5 vertical dusk tally bars beneath crescent evening arc
    fg, mid = _fg(inverted), _mid(inverted)
    out = [
        el_path("M 25 22 A 7 7 0 1 0 39 22 A 7 3.8 0 1 1 25 22 Z", fill=fg),
    ]
    for i in range(5):
        x = 20 + i * 6
        out.append(el_line(x, 33, x, 47, stroke=fg if i % 2 == 0 else mid, sw=2.4))
    return out


def _r03(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Một tuần trang sách: 7 clean rounded beads in a calm week row above an open book curve
    fg, mid = _fg(inverted), _mid(inverted)
    out = [
        el_path("M 15 41 Q 32 47 49 41", fill="none", stroke=mid, sw=2.0),
        el_line(15, 41, 49, 41, stroke=fg, sw=1.8),
    ]
    for i in range(7):
        x = 17 + i * 5
        out.append(el_circle(x, 26 + (i % 2) * 3, 2.0, fill=fg if i == 6 else mid))
    return out


def _r04(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Cầu nối chương: dual arch stone bridge spanning calm horizontal water lines
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_line(14, 24, 50, 24, stroke=fg, sw=2.4),
        el_path("M 16 40 V 33 A 7 7 0 0 1 30 33 V 40", fill="none", stroke=fg, sw=2.0),
        el_path("M 34 40 V 33 A 7 7 0 0 1 48 33 V 40", fill="none", stroke=fg, sw=2.0),
        el_line(14, 46, 50, 46, stroke=mid, sw=1.6, dash="4 2"),
    ]


def _r05(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Sổ dấu sách: bound vertical ledger + 3 protruding index tabs on right edge
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(17, 15, 25, 34, rx=2, fill="none", stroke=fg, sw=2.2),
        el_line(23, 15, 23, 49, stroke=fg, sw=1.8),
        el_rect(42, 19, 6, 6, rx=1, fill=fg),
        el_rect(42, 29, 6, 6, fill=mid),
        el_rect(42, 39, 6, 6, rx=1, fill=fg),
    ]


def _r06(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Người đọc trở lại: open threshold gate + gentle welcoming arrow curve back onto page
    fg, mid = _fg(inverted), _mid(inverted)
    return open_book_contour(32, 39, 30, 14, stroke=fg, sw=2.0) + [
        el_path("M 21 25 A 11 11 0 0 1 43 25", fill="none", stroke=fg, sw=2.2),
        el_poly([(43, 19), (47, 26), (39, 26)], fill=fg),
        el_circle(32, 23, 2.2, fill=mid),
    ]


def _r07(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Một giờ tĩnh: poised clock dial (evenodd ring) showing clean 60-minute quiet marker
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        circle_ring_evenodd(32, 32, 15, 12.2, fill=fg),
        el_line(32, 32, 32, 21, stroke=fg, sw=2.2),
        el_line(32, 32, 40, 32, stroke=mid, sw=1.8),
        el_circle(32, 32, 2.4, fill=fg),
        el_line(32, 13, 32, 16, stroke=fg, sw=2.0),
    ]


def _r08(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Mép trang đêm: folded evening page corner + bold vertical-chord crescent & crisp 1bpp-safe star
    fg = _fg(inverted)
    return [
        el_path("M 18 15 H 38 L 46 23 V 49 H 18 Z", fill="none", stroke=fg, sw=2.2),
        el_path("M 38 15 V 23 H 46", fill="none", stroke=fg, sw=1.8),
        el_path("M 29 22 A 7 7 0 1 0 29 36 A 4.0 7 0 1 1 29 22 Z", fill=fg),
        star4(37, 29, 4.8, 2.0, fill=fg),
    ]


def _r09(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Mép trang sớm: folded dawn page corner + rising half-sun rays above page crease
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 18 15 H 38 L 46 23 V 49 H 18 Z", fill="none", stroke=fg, sw=2.2),
        el_path("M 38 15 V 23 H 46", fill="none", stroke=fg, sw=1.8),
        el_path("M 24 38 A 8 8 0 0 1 40 38 Z", fill=fg),
        el_line(21, 38, 43, 38, stroke=fg, sw=2.0),
        el_line(32, 25, 32, 28, stroke=mid, sw=1.8),
        el_line(24, 28, 26, 30, stroke=mid, sw=1.8),
        el_line(40, 28, 38, 30, stroke=mid, sw=1.8),
    ]


def _r10(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Người dựng kệ: 2-tier crisp shelf plank holding slanted bookend & upright books
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_line(14, 30, 50, 30, stroke=fg, sw=2.2),
        el_line(14, 48, 50, 48, stroke=fg, sw=2.2),
        el_rect(18, 17, 6, 13, fill=fg),
        el_rect(25, 19, 6, 11, fill="none", stroke=fg, sw=1.8),
        el_poly([(33, 30), (38, 18), (44, 20), (39, 30)], fill=mid),
        el_rect(22, 35, 7, 13, fill="none", stroke=fg, sw=1.8),
        el_rect(31, 33, 8, 15, fill=fg),
        el_rect(41, 37, 6, 11, fill=mid),
    ]


def _r11(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Bốn cửa ngôn ngữ: symmetric 2x2 grid of 4 cleanly distinct page portals
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(16, 16, 14, 14, rx=3, fill=fg),
        el_rect(34, 16, 14, 14, rx=3, fill="none", stroke=fg, sw=2.0),
        el_rect(16, 34, 14, 14, rx=3, fill="none", stroke=fg, sw=2.0),
        el_rect(34, 34, 14, 14, rx=3, fill=mid),
        el_line(38, 23, 44, 23, stroke=fg, sw=1.8),
        el_line(20, 41, 26, 41, stroke=fg, sw=1.8),
    ]


def _r12(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Sợi chỉ đều: serene sinusoidal reading thread weaving around 3 aligned spools
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 14 32 Q 23 18 32 32 T 50 32", fill="none", stroke=fg, sw=2.4),
        el_circle(20, 32, 3.0, fill=mid),
        el_circle(32, 32, 3.4, fill=fg),
        el_circle(44, 32, 3.0, fill=mid),
        el_line(14, 46, 50, 46, stroke=fg, sw=1.8),
    ]


def _r13(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Dấu trang chuyền tay: twin angled bookmarks handing off an ink drop pearl between them
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 17 16 H 29 V 44 L 23 38 L 17 44 Z", fill="none", stroke=fg, sw=2.0),
        el_path("M 35 20 H 47 V 48 L 41 42 L 35 48 Z", fill=fg),
        el_line(29, 30, 35, 30, stroke=mid, sw=2.0, dash="2 2"),
        diamond(32, 23, 2.5, fill=fg),
    ]


def _r14(inverted: bool = False, rarity: str = "Heirloom") -> list[str]:
    # Kho lưu tĩnh: stately 3-bay archival vault facade protecting an inner silence book
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(14, 16, 36, 32, rx=3, fill="none", stroke=fg, sw=2.4),
        el_line(14, 24, 50, 24, stroke=fg, sw=2.0),
        el_circle(32, 36, 7.5, fill="none", stroke=fg, sw=2.0),
        diamond(32, 36, 3.2, fill=fg),
        el_circle(21, 20, 1.5, fill=mid),
        el_circle(32, 20, 1.5, fill=mid),
        el_circle(43, 20, 1.5, fill=mid),
    ]


def _r15(inverted: bool = False, rarity: str = "Heirloom") -> list[str]:
    # Một năm thư viện: concentric calendar ring of 12 seasonal notch ticks encircling an open book
    fg, mid = _fg(inverted), _mid(inverted)
    import math
    out = [
        el_circle(32, 32, 17, fill="none", stroke=fg, sw=1.8),
    ] + open_book_contour(32, 32, 18, 10, stroke=fg, sw=1.8)
    for k in range(12):
        ang = math.radians(k * 30.0)
        x1, y1 = 32 + 17 * math.cos(ang), 32 + 17 * math.sin(ang)
        x2, y2 = 32 + 20.5 * math.cos(ang), 32 + 20.5 * math.sin(ang)
        out.append(el_line(x1, y1, x2, y2, stroke=fg if k % 3 == 0 else mid, sw=1.8))
    return out


def _r16(inverted: bool = False, rarity: str = "Unique") -> list[str]:
    # Kệ sách mở (#16 Unique on black obsidian tile -> inverted=True):
    # Radiant carved-white open shelf holding 3 balanced books + crowning star
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(15, 22, 34, 26, rx=3, fill="none", stroke=fg, sw=2.0),
        el_line(15, 36, 49, 36, stroke=fg, sw=2.0),
        el_rect(20, 25, 5, 11, fill=fg),
        el_rect(27, 24, 6, 12, fill="none", stroke=fg, sw=1.6),
        el_rect(35, 26, 5, 10, fill=mid),
        el_rect(22, 39, 20, 5, fill=fg),
        star4(32, 16, 4.5, 1.8, fill=fg),
    ]


SPECS = [
    ("rituals_001_first_margin", "Dòng đầu tiên", "Common", "ritual.first_session",
     "Ngòi bút chạm xuống trang giấy đầu tiên mở ra thói quen đọc điềm tĩnh.",
     "Hoàn thành phiên đọc hợp lệ đầu tiên (>= 8 phút).",
     "Ngòi bút kim cương chạm đường dòng đầu tiên", "Ngòi bút hình thoi nét 2.2px", "Hai dòng viết nền bên dưới", _r01),
    ("rituals_002_five_evenings", "Năm buổi tối", "Common", "ritual.five_days",
     "Năm dấu gạch buổi tối dưới vầng trăng khuyết ghi nhận năm ngày đọc nhẹ nhàng.",
     "Đọc sách trong 5 ngày hợp lệ (không bắt buộc liên tiếp).",
     "Trăng khuyết trên 5 dấu gạch nhật ký buổi tối", "5 vạch dọc cân đối bên dưới", "Trăng lưỡi liềm mảnh phía trên", _r02),
    ("rituals_003_week_of_pages", "Một tuần trang sách", "Fine", "ritual.seven_days",
     "Bảy hạt ngọc tuần lễ nối nhịp trên vòng cung trang sách mở.",
     "Tích lũy đủ 7 ngày đọc theo nhịp riêng.",
     "Bảy mốc tròn tuần lễ trên dải trang cung", "Dải cung trang đáy", "7 nút tròn phân nhịp đều", _r03),
    ("rituals_004_chapter_bridge", "Cầu nối chương", "Common", "ritual.ten_chapters",
     "Cây cầu hai vòm đá nối liền mười chương sách qua bờ tri thức.",
     "Hoàn thành 10 chương sách trọn vẹn.",
     "Cây cầu hai nhịp vòm soi bóng nước", "Hai vòm cong liền mặt cầu ngang", "Dòng nước nét đứt dưới chân cầu", _r04),
    ("rituals_005_bookplate_ledger", "Sổ dấu sách", "Fine", "ritual.three_books",
     "Quyển sổ gáy cứng gắn ba thẻ đánh dấu ghi chép ba tác phẩm đã khép lại.",
     "Hoàn thành trọn vẹn 3 cuốn sách.",
     "Sổ bìa đứng với 3 tai phân mục bên mép phải", "Khối chữ nhật sổ có nẹp gáy", "3 thẻ tai nổi rõ lệch lề phải", _r05),
    ("rituals_006_returning_reader", "Người đọc trở lại", "Fine", "ritual.return_7d",
     "Mũi tên cung tròn dịu dàng đón người đọc quay lại trang sách sau một quãng nghỉ.",
     "Mở lại sách đọc hợp lệ sau tối thiểu 7 ngày tạm nghỉ.",
     "Sách mở kèm cung mũi tên quay trở lại không ép buộc", "Sách mở ở nửa dưới", "Cung mũi tên quay về ôm tâm dấu tròn", _r06),
    ("rituals_007_silent_hour", "Một giờ tĩnh", "Rare", "ritual.silent_hour",
     "Mặt đồng hồ tĩnh lặng không kim giây kỷ niệm một giờ đắm chìm trang giấy.",
     "Tích lũy phiên đọc tĩnh tâm liên tục đạt mốc giờ vàng.",
     "Mặt đồng hồ phẳng chỉ kim 12 giờ-3 giờ", "Vòng mặt đồng hồ evenodd sắc cạnh", "Hai kim vuông góc 90° & chấm tâm", _r07),
    ("rituals_008_night_margin", "Mép trang đêm", "Fine", "ritual.night_sessions",
     "Trang giấy gấp góc lưu dấu vầng trăng và vì sao nhỏ lúc đọc khuya.",
     "Đọc sách trong khung giờ đêm muộn yên tĩnh.",
     "Trang sách gập mép có trăng khuyết & sao 4 cánh", "Trang gấp góc vuông góc 45°", "Trăng khuyết đặc & sao nhỏ bên trong", _r08),
    ("rituals_009_dawn_margin", "Mép trang sớm", "Fine", "ritual.dawn_sessions",
     "Trang sách gập mép đón nửa vầng mặt trời sớm mai chiếu ngang nếp trang.",
     "Đọc sách vào buổi sáng sớm tinh khôi.",
     "Trang sách gập góc có vầng dương mọc ngang", "Trang gấp góc chuẩn lưới 2px", "Bán nguyệt mặt trời & 3 tia sáng tỏa", _r09),
    ("rituals_010_shelf_builder", "Người dựng kệ", "Rare", "ritual.ten_books",
     "Hai tầng kệ gỗ xếp ngay ngắn những tập sách đã đọc xong đầy trân trọng.",
     "Hoàn thành tổng cộng 10 cuốn sách.",
     "Giá sách 2 tầng với các tập sách thẳng & nghiêng", "2 thanh kệ ngang chắc chắn", "Dãy sách đặc-rỗng tạo nhịp thị giác", _r10),
    ("rituals_011_four_languages", "Bốn cửa ngôn ngữ", "Rare", "ritual.four_languages",
     "Bốn khung cửa vuông cân xứng chào đón tri thức từ bốn hệ ngôn ngữ.",
     "Đọc sách thuộc nhiều ngôn ngữ khác nhau.",
     "Lưới 2x2 bốn ô cửa trang đối xứng", "4 ô vuông bo góc chia nhịp đều", "Vạch dòng trang bên trong từng ô", _r11),
    ("rituals_012_unbroken_thread", "Sợi chỉ đều", "Rare", "ritual.steady_cadence",
     "Sợi chỉ mềm uốn qua ba ống chỉ tượng trưng cho nhịp đọc bền bỉ không áp lực.",
     "Duy trì nhịp đọc đều đặn dài kỳ không đếm ngược gây căng thẳng.",
     "Đường sóng chỉ mượt đi qua 3 điểm nút thẳng hàng", "Đường cong sóng nhịp 2.4px", "3 điểm nút & đường đáy cố định", _r12),
    ("rituals_013_shared_bookmark", "Dấu trang chuyền tay", "Fine", "ritual.share_bookpost",
     "Hai thẻ dấu trang song hành chuyển trao cảm hứng đọc qua Không Gian Mực.",
     "Chia sẻ một cảm nhận sách vào Không Gian Mực.",
     "Hai dấu trang đứng cạnh nhau nối bằng đường chuyền", "Dấu trang rỗng & dấu trang đặc song song", "Vạch nối nét đứt & kim cương nhỏ", _r13),
    ("rituals_014_quiet_archive", "Kho lưu tĩnh", "Heirloom", "ritual.twentyfive_books",
     "Cánh cửa hầm lưu trữ tinh gọn bảo vệ hai lăm tác phẩm đã khép trang.",
     "Hoàn thành 25 cuốn sách trong thư viện.",
     "Tủ lưu trữ khóa tròn có kim cương bảo hộ tâm", "Khung cửa kho hai tầng chắc nặng", "Ổ khóa vòng tròn & 3 chấm định vị nắp", _r14),
    ("rituals_015_library_year", "Một năm thư viện", "Heirloom", "ritual.calendar_year",
     "Vòng nhật ký 12 tháng khắc quanh cuốn sách mở tròn một năm đọc sách.",
     "Gắn bó đọc sách xuyên suốt các mùa trong năm.",
     "Vòng tròn 12 vạch tháng ôm lấy sách mở trung tâm", "Vòng tròn đồng tâm + 12 tia vạch", "Cuốn sách mở gọn ở lõi tâm", _r15),
    ("rituals_016_open_shelf", "Kệ sách mở", "Unique", "ritual.complete_collection",
     "Tủ sách khắc trắng mở rộng cánh trên nền đá đen khi trọn bộ Nghi Thức hoàn thành.",
     "Hoàn thành trọn vẹn bộ huy hiệu Nghi Thức Đọc.",
     "Giá sách 2 ngăn & sao đỉnh trên nền đá đen", "Khung kệ nét trắng sắc trên nền #000", "Các tập sách âm bản & sao 4 cánh đỉnh", _r16),
]

BADGES = [
    {
        "num": idx,
        "id": bid,
        "name": name,
        "rarity": rar,
        "slot": "desk_surface",
        "slot_types": ["desk_surface", "shelf_small"],
        "theme_id": "theme_reading_rituals",
        "theme_title": "Nghi thức đọc",
        "theme_num": "02",
        "category": "ritual",
        "unlock_rule_ref": rule,
        "unlock_story": story,
        "one_line_concept": concept,
        "visual_metaphor": metaphor,
        "primary_silhouette": p_sil,
        "secondary_detail": s_det,
        "negative_space": "Khoảng thở giữa các nét đọc tối thiểu 2.5px để không bết thành khối ở 1bpp.",
        "art_fn": fn,
    }
    for idx, (bid, name, rar, rule, concept, story, metaphor, p_sil, s_det, fn) in enumerate(SPECS, start=1)
]
