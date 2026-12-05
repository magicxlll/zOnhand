# SPDX-License-Identifier: Apache-2.0
"""Theme 04: Bộ vật phẩm ma thuật (`theme_magic_kit`, 12 items per Spec §3.4, §5.2, §5.3)."""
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


def _m01(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Magicbook — sách mở (Spec §5.2): symmetric open book + central negative-space spine path + bookmark notch + 4-pt star
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 15 21 L 31 24 V 44 L 15 41 Z", fill="none", stroke=fg, sw=2.2),
        el_path("M 49 21 L 33 24 V 44 L 49 41 Z", fill="none", stroke=fg, sw=2.2),
        el_path("M 29 44 V 52 L 32 49 L 35 52 V 44", fill="none", stroke=fg, sw=1.8),
        star4(32, 16, 4.2, 1.6, fill=fg),
        el_line(19, 28, 27, 29, stroke=mid, sw=1.5),
        el_line(19, 34, 27, 35, stroke=mid, sw=1.5),
        el_line(37, 29, 45, 28, stroke=mid, sw=1.5),
        el_line(37, 35, 45, 34, stroke=mid, sw=1.5),
    ]


def _m02(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Magic lock — khóa trang (Spec §5.3): shackle + geometric lock body + vertical bookmark keyway + progress tick
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 24 27 V 21 A 8 8 0 0 1 40 21 V 27", fill="none", stroke=fg, sw=2.4),
        el_rect(19, 27, 26, 22, rx=3, fill="none", stroke=fg, sw=2.4),
        el_path("M 29 31 H 35 V 43 L 32 40 L 29 43 Z", fill=fg),
        el_line(22, 34, 25, 34, stroke=mid, sw=2.0),
        el_line(39, 34, 42, 34, stroke=mid, sw=2.0),
    ]


def _m03(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Dấu trang sợi chỉ: braided geometric tassel ribbon descending through center of folded card
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(25, 14, 14, 24, rx=2, fill="none", stroke=fg, sw=2.0),
        el_line(32, 38, 32, 50, stroke=fg, sw=2.2),
        el_circle(32, 38, 2.5, fill=fg),
        el_line(29, 44, 27, 50, stroke=mid, sw=1.6),
        el_line(35, 44, 37, 50, stroke=mid, sw=1.6),
        diamond(32, 24, 3.5, fill=fg),
    ]


def _m04(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Bản đồ sao gấp: origami tri-panel chart displaying crisp star constellation nodes
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(15, 19), (26, 15), (38, 19), (49, 15), (49, 45), (38, 49), (26, 45), (15, 49)],
                closed=True, fill="none", stroke=fg, sw=2.0),
        el_line(26, 15, 26, 45, stroke=mid, sw=1.5),
        el_line(38, 19, 38, 49, stroke=mid, sw=1.5),
        star4(21, 27, 3.2, 1.2, fill=fg),
        star4(32, 33, 3.6, 1.4, fill=fg),
        star4(43, 25, 3.2, 1.2, fill=fg),
        el_line(21, 27, 32, 33, stroke=mid, sw=1.3, dash="2 2"),
        el_line(32, 33, 43, 25, stroke=mid, sw=1.3, dash="2 2"),
    ]


def _m05(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # La bàn mực: clean compass dial + evenodd compass needle with real central hole
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        circle_ring_evenodd(32, 32, 15, 12.2, fill=fg),
        el_path(
            "M 32 20 L 36 32 L 32 44 L 28 32 Z "
            "M 32 29.8 A 2.2 2.2 0 1 0 32.01 29.8 Z",
            fill=fg,
            evenodd=True,
        ),
        el_line(32, 14, 32, 17, stroke=mid, sw=2.0),
        el_line(32, 47, 32, 50, stroke=mid, sw=2.0),
    ]


def _m06(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Kẹp trang trăng: crisp U-shaped brass clip topped by clean geometric crescent finial
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 24 27 V 44 A 8 8 0 0 0 40 44 V 27", fill="none", stroke=fg, sw=2.4),
        el_path("M 28 29 V 43 A 4 4 0 0 0 36 43 V 29", fill="none", stroke=mid, sw=1.6),
        el_path("M 25 18 A 7 7 0 1 0 39 18 A 7 3.8 0 1 1 25 18 Z", fill=fg),
    ]


def _m07(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Chìa khóa kho nhỏ: vertical geometric archive key with square bow + tidy notch
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(25, 14, 14, 14, rx=3, fill="none", stroke=fg, sw=2.4),
        diamond(32, 21, 3.0, fill=fg),
        el_line(32, 28, 32, 50, stroke=fg, sw=2.6),
        el_line(32, 40, 41, 40, stroke=fg, sw=2.4),
        el_line(32, 47, 39, 47, stroke=fg, sw=2.4),
        el_circle(32, 34, 1.8, fill=mid),
    ]


def _m08(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Thấu kính thời tiết: handheld brass lens revealing clear cloud bar & rain dots inside
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        circle_ring_evenodd(29, 28, 13, 9.8, fill=fg),
        el_line(38, 37, 49, 48, stroke=fg, sw=3.2),
        el_line(23, 26, 35, 26, stroke=fg, sw=2.2),
        el_line(22, 31, 24, 34, stroke=mid, sw=1.8),
        el_line(29, 31, 31, 34, stroke=mid, sw=1.8),
        el_line(35, 31, 37, 34, stroke=mid, sw=1.8),
    ]


def _m09(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Đèn kệ huyền ảo: static table lantern casting gentle symmetric light wedge onto shelf edge
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(26, 17), (38, 17), (43, 30), (21, 30)], closed=True, fill="none", stroke=fg, sw=2.2),
        el_line(32, 30, 32, 44, stroke=fg, sw=2.4),
        el_rect(23, 44, 18, 4, rx=1, fill=fg),
        star4(32, 23, 3.5, 1.3, fill=fg),
        el_line(19, 36, 26, 32, stroke=mid, sw=1.5, dash="2 2"),
        el_line(45, 36, 38, 32, stroke=mid, sw=1.5, dash="2 2"),
    ]


def _m10(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Gáy sách chuyển động: crisp vertical spine framed by subtle 3-beat motion arcs (static reveal fallback)
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(26, 15, 12, 34, rx=2, fill="none", stroke=fg, sw=2.4),
        el_line(29, 21, 35, 21, stroke=fg, sw=1.8),
        el_line(29, 43, 35, 43, stroke=fg, sw=1.8),
        el_path("M 20 22 A 14 14 0 0 0 20 42", fill="none", stroke=mid, sw=1.8),
        el_path("M 44 22 A 14 14 0 0 1 44 42", fill="none", stroke=mid, sw=1.8),
        el_path("M 15 26 A 18 18 0 0 0 15 38", fill="none", stroke=fg, sw=1.6),
        el_path("M 49 26 A 18 18 0 0 1 49 38", fill="none", stroke=fg, sw=1.6),
    ]


def _m11(inverted: bool = False, rarity: str = "Heirloom") -> list[str]:
    # Magicbook di sản: museum double-ruled open codex with central star seal & gilded bookmark ribbon
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 13 19 L 31 23 V 45 L 13 41 Z", fill="none", stroke=fg, sw=2.2),
        el_path("M 51 19 L 33 23 V 45 L 51 41 Z", fill="none", stroke=fg, sw=2.2),
        el_path("M 17 24 L 28 26.5 V 40.5 L 17 38 Z", fill="none", stroke=mid, sw=1.4),
        el_path("M 47 24 L 36 26.5 V 40.5 L 47 38 Z", fill="none", stroke=mid, sw=1.4),
        el_path("M 29 45 V 54 L 32 50.5 L 35 54 V 45", fill=fg),
        star4(32, 16, 4.8, 1.8, fill=fg),
    ]


def _m12(inverted: bool = False, rarity: str = "Unique") -> list[str]:
    # Khóa mở cửa kho (#12 Unique on black obsidian tile -> inverted=True):
    # Open-shackle geometric vault lock sculpted in crisp white over obsidian stone with 3 progress pips
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 24 28 V 20 A 8 8 0 0 1 40 20 V 23", fill="none", stroke=fg, sw=2.4),
        el_rect(18, 28, 28, 22, rx=3, fill="none", stroke=fg, sw=2.2),
        el_path("M 29 33 H 35 V 45 L 32 42 L 29 45 Z", fill=fg),
        el_circle(23, 39, 1.8, fill=mid),
        el_circle(41, 39, 1.8, fill=mid),
        star4(42, 18, 3.8, 1.4, fill=fg),
    ]


SPECS = [
    ("magic_001_magicbook_plain", "Magicbook — sách mở", "Common", "magic.first_unlock",
     "Cuốn sách mở nguyên bản với khe gáy âm bản và sao 4 cánh nhẹ nhàng, không dấu ấn thương hiệu.",
     "Nhận khi mở khóa bộ vật phẩm phép thuật đầu tiên.",
     "Sách mở cân đối kèm dấu trang xẻ V & sao nhỏ đỉnh", "Hai cánh trang tách rãnh âm trung tâm", "Dấu trang đuôi cá & sao 4 cánh",
     ["book_stack_large", "room_furniture"], _m01),
    ("magic_002_magic_lock_plain", "Magic lock — khóa trang", "Common", "pack.progress_gate",
     "Ổ khóa hình học với lỗ chìa dạng dấu trang hiển thị trạng thái tiến độ minh bạch.",
     "Hiển thị trực quan điều kiện mở khóa gói nội dung.",
     "Khóa hình học có khe dấu trang và 2 vạch tiến độ", "Thân khóa bo góc 2.4px + quai bán nguyệt", "Khe dấu trang ở giữa & vạch tiến độ hai bên",
     ["desk_small", "badge_holder"], _m02),
    ("magic_003_threaded_bookmark", "Dấu trang sợi chỉ", "Common", "magic.three_unlocked",
     "Thẻ dấu trang có tua chỉ thả ba nhánh làm cầu nối trang.",
     "Sở hữu 3 vật phẩm trong Bộ Vật Phẩm Ma Thuật.",
     "Thẻ dấu trang gắn tua sợi chỉ ba nhánh", "Thẻ đứng khung 2px có hình thoi tâm", "Sợi chỉ đứng & 2 nhánh tua đối xứng",
     ["book_stack", "desk_small"], _m03),
    ("magic_004_folded_star_map", "Bản đồ sao gấp", "Fine", "magic.five_unlocked",
     "Tờ bản đồ gấp ba nếp điểm ba ngôi sao 4 cánh dẫn hướng bộ sưu tập.",
     "Sở hữu 5 vật phẩm trong Bộ Vật Phẩm Ma Thuật.",
     "Tờ gấp 3 nếp chứa chòm sao 3 điểm", "Khung gấp zic-zac 2px", "3 sao 4 cánh nối đoạn thẳng đứt nét",
     ["wall_small", "desk_surface"], _m04),
    ("magic_005_ink_compass", "La bàn mực", "Fine", "magic.collection_direction",
     "La bàn đơn sắc với kim thoi thanh mảnh dẫn hướng người sưu tầm.",
     "Hoàn thành bộ lọc đầu tiên bằng gợi ý Bộ Sưu Tập.",
     "Mặt la bàn tròn có kim thoi cân trục", "Vòng mặt số evenodd + kim thoi đứng", "Chấm tâm khoét sạch giữ rõ ở 32px",
     ["desk_surface", "book_stack"], _m05),
    ("magic_006_moon_page_clip", "Kẹp trang trăng", "Fine", "magic.clip_unlocked",
     "Chiếc kẹp trang hình chữ U gắn vầng trăng khuyết thanh mảnh ở đầu kẹp.",
     "Trang bị tối thiểu 1 huy hiệu lên giá đọc.",
     "Kẹp trang chữ U gắn trăng khuyết nhỏ ở đỉnh", "Cung kẹp kép song song", "Trăng lưỡi liềm tối giản trên đỉnh",
     ["book_stack", "desk_small"], _m06),
    ("magic_007_small_archive_key", "Chìa khóa kho nhỏ", "Fine", "magic.hint_key",
     "Chìa khóa đầu vuông góc cạnh mở ngăn bí mật trong kho vật phẩm.",
     "Hoàn thành một nhánh điều kiện phụ của Magic Lock.",
     "Chìa khóa đầu vuông thẳng với kim cương lõi", "Đầu vuông bo góc + thân thẳng", "Hai răng chìa sắc nét",
     ["desk_small", "shelf_small"], _m07),
    ("magic_008_weather_lens", "Thấu kính thời tiết", "Rare", "magic.scene_accent",
     "Kính lúp soi ra vạch mây và ba giọt mưa hình học bên trong trang giấy.",
     "Đọc đủ 3 phiên sáng-chiều-tối khác nhau.",
     "Kính lúp tròn chứa tầng mây & hạt mưa nét chéo", "Vòng kính evenodd + cán cầm 45°", "Đường mây ngang & 3 nét mưa nghiêng",
     ["desk_surface", "window_sill"], _m08),
    ("magic_009_shelf_lantern", "Đèn kệ huyền ảo", "Rare", "magic.static_light",
     "Chiếc đèn bàn đứng chiếu chùm sáng tĩnh lặng lên mặt kệ đọc.",
     "Hoàn thành 15 phiên đọc tối với đèn nền dịu mắt.",
     "Đèn bàn chao hình thang chứa sao sáng bên trong", "Chao đèn thang + chân đế chữ nhật", "Sao sáng giữa chao & 2 tia chiếu đứt nét",
     ["room_furniture", "desk_surface"], _m09),
    ("magic_010_moving_spine", "Gáy sách chuyển động", "Rare", "magic.reveal_milestone",
     "Gáy sách trung tâm kèm bốn vòng sóng rung tiết chế biểu trưng hiệu ứng mở quà tối đa 5 khung hình.",
     "Kích hoạt thành công hiệu ứng Khai Ấn có kiểm soát.",
     "Gáy sách đứng giữa hai cặp cung sóng đối xứng", "Gáy sách đứng nét 2.4px", "4 cung sóng nhịp nhẹ hai bên",
     ["book_stack_large", "room_furniture"], _m10),
    ("magic_011_heirloom_magicbook", "Magicbook di sản", "Heirloom", "magic.eleven_unlocked",
     "Phiên bản Di sản của Magicbook với trang lồng khung kép và dải bookmark khắc nổi.",
     "Sở hữu 11/12 vật phẩm trong Bộ Vật Phẩm Ma Thuật.",
     "Sách mở kép hai lớp viền trang với sao 4 cánh lớn", "Hai lớp cánh trang đồng dạng", "Dấu trang đặc thả dài & sao đỉnh r=4.8",
     ["room_furniture_large", "book_stack_large"], _m11),
    ("magic_012_opening_lock", "Khóa mở cửa kho", "Unique", "magic.complete_collection",
     "Chiếc khóa đã bật quai khắc trắng trên nền đá đen khi toàn bộ Magic Kit hoàn tất.",
     "Hoàn thành trọn bộ 12 vật phẩm Bộ Vật Phẩm Ma Thuật.",
     "Khóa hình học đã bật quai trên nền đen đá", "Thân khóa bo góc & quai mở hẳn bên phải", "Lỗ dấu trang + sao 4 cánh tỏa sáng",
     ["room_furniture", "entry_corner"], _m12),
]

BADGES = [
    {
        "num": idx,
        "id": bid,
        "name": name,
        "rarity": rar,
        "slot": slots[0],
        "slot_types": slots,
        "theme_id": "theme_magic_kit",
        "theme_title": "Bộ vật phẩm ma thuật",
        "theme_num": "04",
        "category": "magic",
        "unlock_rule_ref": rule,
        "unlock_story": story,
        "one_line_concept": concept,
        "visual_metaphor": metaphor,
        "primary_silhouette": p_sil,
        "secondary_detail": s_det,
        "negative_space": "Dùng hoàn toàn từ hình học nguyên bản; tuyệt đối không mượn crest/rune nhượng quyền.",
        "ip_safety_note": "Generic IP-safe open-book & geometric padlock primitives per Spec §5.2 & §5.3.",
        "avoid_list": ["wand", "lightning_scar", "school_crest", "franchise_lettering", "winged_key"],
        "art_fn": fn,
    }
    for idx, (bid, name, rar, rule, concept, story, metaphor, p_sil, s_det, slots, fn) in enumerate(SPECS, start=1)
]
