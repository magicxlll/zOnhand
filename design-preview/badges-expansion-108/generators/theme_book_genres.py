# SPDX-License-Identifier: Apache-2.0
"""Theme 01: Kệ sách thể loại (`theme_book_genres`, 24 badges per Spec §3.1)."""
from __future__ import annotations

from badge_core import (
    CHARCOAL,
    INK,
    PAPER,
    WASH,
    circle_ring_evenodd,
    diag_hatch_box,
    diamond,
    dot_grid_box,
    el_circle,
    el_ellipse,
    el_line,
    el_path,
    el_poly,
    el_rect,
    open_book_contour,
    rect_frame_evenodd,
    star4,
)


def _fg(inv: bool) -> str:
    return PAPER if inv else INK


def _mid(inv: bool) -> str:
    return WASH if inv else CHARCOAL


# 1..24 bespoke geometry builders
def _art_01(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Mép trang văn học: tall folio page + broad literary margin note tick + serif-like ruled lines
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(18, 13, 28, 38, rx=2, fill="none", stroke=fg, sw=2.2),
        el_line(26, 13, 26, 51, stroke=mid, sw=1.4, dash="3 2"),
        el_line(30, 22, 41, 22, stroke=fg, sw=2.0),
        el_line(30, 29, 41, 29, stroke=fg, sw=2.0),
        el_line(30, 36, 38, 36, stroke=fg, sw=2.0),
        diamond(22, 29, 2.2, fill=fg),
    ]


def _art_02(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Cổng tiểu thuyết: monumental arched doorway inside a chapter frame + open threshold
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 18 49 V 28 A 14 14 0 0 1 46 28 V 49 Z", fill="none", stroke=fg, sw=2.2),
        el_path("M 24 49 V 30 A 8 8 0 0 1 40 30 V 49", fill="none", stroke=mid, sw=1.6),
        el_line(14, 49, 50, 49, stroke=fg, sw=2.4),
        el_line(32, 30, 32, 49, stroke=fg, sw=1.8),
        diamond(32, 18, 2.0, fill=fg),
    ]


def _art_03(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Sợi chỉ vụ án: magnifying lens ring (evenodd) + crisp investigative thread linking 3 pins
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        circle_ring_evenodd(28, 28, 12, 8.5, fill=fg),
        el_line(36, 36, 48, 48, stroke=fg, sw=3.2),
        el_circle(21, 46, 2.4, fill=fg),
        el_circle(46, 20, 2.4, fill=fg),
        el_path("M 21 46 L 28 28 L 46 20", fill="none", stroke=mid, sw=1.6, dash="3 2"),
    ]


def _art_04(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Trái tim hai trang: symmetric open book folds shaping an abstract geometric heart notch
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 32 47 L 15 30 A 9 9 0 0 1 32 23 A 9 9 0 0 1 49 30 Z",
                fill="none", stroke=fg, sw=2.2),
        el_line(32, 23, 32, 47, stroke=fg, sw=1.8),
        el_line(20, 30, 28, 30, stroke=mid, sw=1.5),
        el_line(36, 30, 44, 30, stroke=mid, sw=1.5),
    ]


def _art_05(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Kiếm qua tầng mây: IP-safe geometric bamboo/mountain blade cutting straight through layered cloud ribbons
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(32, 12), (35, 38), (29, 38)], fill=fg),
        el_line(24, 38, 40, 38, stroke=fg, sw=2.4),
        el_line(32, 38, 32, 50, stroke=fg, sw=2.4),
        diamond(32, 51, 2.5, fill=fg),
        el_path("M 14 27 H 26 M 38 27 H 50", fill="none", stroke=mid, sw=2.0),
        el_path("M 17 33 H 25 M 39 33 H 47", fill="none", stroke=fg, sw=2.0),
    ]


def _art_06(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Ô cửa người đọc nhỏ: playful 4-pane window with crescent hill & kite diamond inside
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(17, 16, 30, 32, rx=4, fill="none", stroke=fg, sw=2.2),
        el_line(32, 16, 32, 48, stroke=mid, sw=1.5),
        el_line(17, 32, 47, 32, stroke=mid, sw=1.5),
        diamond(24, 24, 3.5, fill=fg),
        el_circle(40, 40, 3.0, fill="none", stroke=fg, sw=1.8),
    ]


def _art_07(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Ngôi sao chưa đặt tên: luminous 4-point compass star flanked by charting constellation nodes
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        star4(32, 30, 14, 4.5, fill=fg),
        el_circle(16, 46, 2.4, fill=fg),
        el_circle(48, 18, 2.4, fill=fg),
        el_line(16, 46, 24, 38, stroke=mid, sw=1.5, dash="3 2"),
        el_line(40, 24, 48, 18, stroke=mid, sw=1.5, dash="3 2"),
        el_line(18, 49, 46, 49, stroke=fg, sw=2.0),
    ]


def _art_08(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Dấu trang quỹ đạo: notched vertical bookmark crossed by an elliptical planet/satellite orbit
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 24 14 H 40 V 50 L 32 42 L 24 50 Z", fill="none", stroke=fg, sw=2.2),
        el_ellipse(32, 31, 18, 7, fill="none", stroke=fg, sw=1.8),
        el_circle(48, 31, 3.0, fill=fg),
        el_circle(32, 26, 3.0, fill=mid),
    ]


def _art_09(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Con dấu sử liệu: stepped pediment seal stamp + carved pillar stripes
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(17, 42, 30, 6, rx=1, fill=fg),
        el_rect(20, 24, 24, 18, fill="none", stroke=fg, sw=2.0),
        el_line(26, 24, 26, 42, stroke=mid, sw=1.8),
        el_line(32, 24, 32, 42, stroke=fg, sw=1.8),
        el_line(38, 24, 38, 42, stroke=mid, sw=1.8),
        el_poly([(15, 24), (32, 14), (49, 24)], fill=fg),
    ]


def _art_10(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Sợi chỉ một đời: coiled spiral-free geometric timeline ribbon across 3 chapter milestones
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 16 20 H 48 V 32 H 16 V 44 H 48", fill="none", stroke=fg, sw=2.4),
        el_circle(16, 20, 3.2, fill=fg),
        el_circle(32, 32, 3.8, fill=PAPER if not inverted else INK, stroke=fg, sw=2.2),
        el_circle(48, 44, 3.2, fill=fg),
        el_line(24, 15, 24, 25, stroke=mid, sw=1.4),
        el_line(40, 39, 40, 49, stroke=mid, sw=1.4),
    ]


def _art_11(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Nhịp mực: 5 vertical poetic meter bars of rhythmic alternating height + ink drop pearl
    fg, mid = _fg(inverted), _mid(inverted)
    bars = [(20, 26, 42), (26, 18, 46), (32, 22, 44), (38, 16, 48), (44, 28, 40)]
    out = [el_line(x, y1, x, y2, stroke=fg if i % 2 == 1 else mid, sw=2.6) for i, (x, y1, y2) in enumerate(bars)]
    out.append(el_line(16, 48, 48, 48, stroke=fg, sw=1.8))
    return out


def _art_12(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Cánh cửa sân khấu: geometric proscenium arch with dual parted diagonal stage curtains
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(15, 16, 34, 32, rx=2, fill="none", stroke=fg, sw=2.2),
        el_path("M 15 16 Q 24 30 15 44", fill="none", stroke=fg, sw=2.2),
        el_path("M 49 16 Q 40 30 49 44", fill="none", stroke=fg, sw=2.2),
        el_line(15, 48, 49, 48, stroke=fg, sw=2.6),
        diamond(32, 33, 4.0, fill="none", stroke=mid, sw=1.8),
    ]


def _art_13(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Ghi chú bên lề: diagonal drafting stylus resting beside a tidy 4-line note slip
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(16, 16, 24, 32, rx=2, fill="none", stroke=fg, sw=2.0),
        el_line(21, 24, 34, 24, stroke=mid, sw=1.6),
        el_line(21, 31, 34, 31, stroke=mid, sw=1.6),
        el_line(21, 38, 30, 38, stroke=mid, sw=1.6),
        el_line(46, 18, 38, 42, stroke=fg, sw=3.0),
        el_poly([(38, 42), (35, 48), (41, 45)], fill=fg),
    ]


def _art_14(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Đèn lồng khám phá: scientific faceted prism/lantern radiating 3 crisp discovery beams
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(32, 14), (44, 26), (38, 44), (26, 44), (20, 26)], fill="none", stroke=fg, sw=2.2),
        el_circle(32, 29, 4.0, fill=fg),
        el_line(26, 48, 38, 48, stroke=fg, sw=2.4),
        el_line(14, 29, 18, 29, stroke=mid, sw=1.8),
        el_line(46, 29, 50, 29, stroke=mid, sw=1.8),
        el_line(32, 10, 32, 13, stroke=mid, sw=1.8),
    ]


def _art_15(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Nếp gấp la bàn: tri-folded travel map zig-zag panels + compass needle pin
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(14, 20), (26, 16), (38, 20), (50, 16), (50, 44), (38, 48), (26, 44), (14, 48)],
                closed=True, fill="none", stroke=fg, sw=2.0),
        el_line(26, 16, 26, 44, stroke=mid, sw=1.5),
        el_line(38, 20, 38, 48, stroke=mid, sw=1.5),
        el_poly([(32, 22), (36, 32), (32, 42), (28, 32)], fill=fg),
    ]


def _art_16(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Năm mảnh truyện: 5 staggered index cards fanned cleanly to mark 5 short stories
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(14, 22, 16, 24, rx=2, fill="none", stroke=mid, sw=1.6),
        el_rect(19, 19, 16, 24, rx=2, fill=PAPER if not inverted else INK, stroke=fg, sw=1.8),
        el_rect(24, 16, 16, 24, rx=2, fill=PAPER if not inverted else INK, stroke=fg, sw=1.8),
        el_rect(29, 20, 16, 24, rx=2, fill=PAPER if not inverted else INK, stroke=fg, sw=1.8),
        el_rect(34, 24, 16, 24, rx=2, fill=PAPER if not inverted else INK, stroke=fg, sw=2.2),
        el_line(38, 31, 46, 31, stroke=fg, sw=1.8),
        el_line(38, 37, 46, 37, stroke=mid, sw=1.6),
    ]


def _art_17(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Cửa sổ minh họa: crisp gallery picture frame with dual mountain peaks + sun disc
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(15, 17, 34, 30, rx=2, fill="none", stroke=fg, sw=2.2),
        el_poly([(18, 44), (27, 29), (35, 39), (41, 31), (46, 44)], closed=True, fill=fg),
        el_circle(40, 24, 3.0, fill="none", stroke=mid, sw=1.8),
    ]


def _art_18(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Giọng nói giữa trang: open book spread emitting 3 concentric acoustic wave arcs
    fg, mid = _fg(inverted), _mid(inverted)
    return open_book_contour(32, 41, 32, 14, stroke=fg, sw=2.0) + [
        el_path("M 25 25 A 8 8 0 0 1 39 25", fill="none", stroke=fg, sw=2.0),
        el_path("M 21 20 A 13 13 0 0 1 43 20", fill="none", stroke=mid, sw=1.6),
        el_circle(32, 29, 2.2, fill=fg),
    ]


def _art_19(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Gáy sách trở lại: sturdy upright spine flanked by continuous return loop arrows
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(25, 17, 14, 30, rx=2, fill="none", stroke=fg, sw=2.2),
        el_line(28, 23, 36, 23, stroke=mid, sw=1.8),
        el_line(28, 41, 36, 41, stroke=mid, sw=1.8),
        el_path("M 21 24 A 14 14 0 1 0 43 24", fill="none", stroke=fg, sw=2.0),
        el_poly([(43, 18), (47, 25), (39, 25)], fill=fg),
    ]


def _art_20(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Cánh cửa bản dịch: twin hinged facing pages bridged by balanced symmetry arrows
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(14, 18, 15, 28, rx=2, fill="none", stroke=fg, sw=2.0),
        el_rect(35, 18, 15, 28, rx=2, fill="none", stroke=fg, sw=2.0),
        el_line(29, 28, 35, 28, stroke=fg, sw=2.0),
        el_line(29, 36, 35, 36, stroke=mid, sw=2.0),
        el_line(18, 25, 25, 25, stroke=mid, sw=1.6),
        el_line(39, 39, 46, 39, stroke=mid, sw=1.6),
    ]


def _art_21(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Chương đọc chậm: minimalist hourglass silhouette with steady central sand trickle
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_line(21, 16, 43, 16, stroke=fg, sw=2.4),
        el_line(21, 48, 43, 48, stroke=fg, sw=2.4),
        el_poly([(23, 16), (41, 16), (32, 32), (41, 48), (23, 48), (32, 32)],
                closed=True, fill="none", stroke=fg, sw=2.0),
        el_poly([(26, 46), (38, 46), (32, 39)], closed=True, fill=fg),
        el_line(32, 32, 32, 39, stroke=mid, sw=1.6, dash="2 2"),
    ]


def _art_22(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Kệ sách dày: 5 tightly packed tall volumes of varied thickness bound by a bottom shelf rail
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(15, 17, 7, 30, rx=1, fill=fg),
        el_rect(23, 21, 6, 26, rx=1, fill="none", stroke=fg, sw=2.0),
        el_rect(30, 16, 8, 31, rx=1, fill=mid),
        el_rect(39, 20, 5, 27, rx=1, fill="none", stroke=fg, sw=2.0),
        el_rect(45, 24, 5, 23, rx=1, fill=fg),
        el_line(12, 48, 52, 48, stroke=fg, sw=2.4),
    ]


def _art_23(inverted: bool = False, rarity: str = "Heirloom") -> list[str]:
    # Nhiều cửa thể loại: triad of stepped archival doorways leading deeper into a sunlit hall
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 15 48 V 24 A 17 17 0 0 1 49 24 V 48", fill="none", stroke=fg, sw=2.2),
        el_path("M 21 48 V 27 A 11 11 0 0 1 43 27 V 48", fill="none", stroke=mid, sw=1.8),
        el_path("M 27 48 V 32 A 5 5 0 0 1 37 32 V 48 Z", fill=fg),
        el_line(13, 48, 51, 48, stroke=fg, sw=2.4),
    ]


def _art_24(inverted: bool = False, rarity: str = "Unique") -> list[str]:
    # Bản đồ người đọc (#24 Unique on #000 obsidian plate -> inverted=True):
    # Carved white latitude/longitude globe overlaid on an open folio atlas + compass star
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_circle(32, 31, 15, fill="none", stroke=fg, sw=2.0),
        el_ellipse(32, 31, 7, 15, fill="none", stroke=fg, sw=1.6),
        el_line(17, 31, 47, 31, stroke=fg, sw=1.6),
        el_line(20, 23, 44, 23, stroke=mid, sw=1.3),
        el_line(20, 39, 44, 39, stroke=mid, sw=1.3),
        star4(32, 31, 6.0, 2.2, fill=fg),
    ]


SPECS = [
    ("books_genres_001_literary_margin", "Mép trang văn học", "Common", "genre.first_completed",
     "Trang sách văn học với lề ghi chú rộng và dấu kim cương tinh tế.",
     "Hoàn thành cuốn sách Văn học đầu tiên.",
     "Trang giấy có đường chia lề thẳng & ký hiệu chú giải", "Khung trang chữ nhật + vạch lề đứt nét", "Huy hiệu kim cương đánh dấu lề",
     ["desk_small", "shelf_small"], _art_01),
    ("books_genres_002_novel_gate", "Cổng tiểu thuyết", "Common", "genre.first_completed",
     "Cánh cổng vòm mở ra trường thiên tiểu thuyết đầu tay.",
     "Hoàn thành cuốn Tiểu thuyết đầu tiên.",
     "Cổng vòm cổ điển mở đôi cánh", "Vòm bán nguyệt đứng trên ngưỡng cửa ngang", "Đường chia cánh cửa giữa trục & điểm nhấn đỉnh vòm",
     ["entry_corner", "shelf_small"], _art_02),
    ("books_genres_003_case_thread", "Sợi chỉ vụ án", "Fine", "genre.first_completed",
     "Kính lúp rỗng ruột nối sợi chỉ điều tra qua ba dấu mốc manh mối.",
     "Hoàn thành một cuốn Trinh thám trọn vẹn.",
     "Kính lúp điều tra nối các nút manh mối", "Vòng kính lúp evenodd + tay cầm chéo 45°", "Hai chấm manh mối nối dây nét đứt",
     ["desk_surface", "wall_small"], _art_03),
    ("books_genres_004_two_page_heart", "Trái tim hai trang", "Fine", "genre.first_completed",
     "Hai nếp gấp trang sách chụm thành khối trái tim hình học tối giản.",
     "Hoàn thành một tác phẩm Tình cảm.",
     "Gáy sách mở tạo dáng trái tim hình học", "Đường viền trái tim đối xứng qua trục gáy", "Hai vạch dòng chữ cân xứng mỗi trang",
     ["desk_small", "shelf_small"], _art_04),
    ("books_genres_005_cloud_sword", "Kiếm qua tầng mây", "Rare", "genre.first_completed",
     "Thanh kiếm hình học sắc gọn cắt ngang hai dải mây bình dị không tên môn phái.",
     "Hoàn thành tác phẩm Tiên hiệp / Huyền huyễn.",
     "Lưỡi kiếm thẳng cắt ngang mây tầng tối giản", "Tam giác mũi kiếm thuôn + chuôi ngang cân", "Hai tầng mây vạch ngang cách khoảng âm",
     ["wall_large", "room_furniture"], _art_05),
    ("books_genres_006_small_reader_window", "Ô cửa người đọc nhỏ", "Common", "genre.first_completed",
     "Khung cửa sổ bốn ô mở vào thế giới trong sáng của sách thiếu nhi.",
     "Hoàn thành cuốn sách Thiếu nhi đầu tiên.",
     "Cửa sổ bốn ô có diều và mặt trời nhỏ", "Khung bo góc chia chữ thập đều", "Hình thoi cánh diều + vòng trăng nhỏ",
     ["window_sill", "wall_small"], _art_06),
    ("books_genres_007_unmapped_star", "Ngôi sao chưa đặt tên", "Fine", "genre.first_completed",
     "Ngôi sao bốn cánh nằm giữa hai tinh cầu bản đồ giả tưởng nguyên bản.",
     "Hoàn thành cuốn sách Kỳ ảo đầu tiên.",
     "Ngôi sao dẫn đường bốn cánh trên đường chân trời", "Sao 4 cánh cân tâm 1bpp sắc nét", "Hai hành tinh nhỏ nối nét đứt tinh đồ",
     ["wall_small", "ceiling_overlay"], _art_07),
    ("books_genres_008_orbit_bookmark", "Dấu trang quỹ đạo", "Rare", "genre.first_completed",
     "Dấu trang khoét rãnh kết hợp vòng quỹ đạo khoa học viễn tưởng.",
     "Hoàn thành cuốn Khoa học viễn tưởng đầu tiên.",
     "Dấu trang thẳng cắt qua quỹ đạo vệ tinh", "Dấu trang chữ nhật khoét đuôi chữ V", "Vòng ellipse nghiêng + vệ tinh tròn đặc",
     ["desk_surface", "book_stack"], _art_08),
    ("books_genres_009_archival_seal", "Con dấu sử liệu", "Fine", "genre.first_completed",
     "Mặt tiền triện đá ba cột lưu dấu lịch sử qua các triều đại.",
     "Hoàn thành một cuốn Lịch sử.",
     "Triện đài ba cột đỡ mái tam giác cổ", "Mái tam giác đặc + bệ ngang chữ nhật", "Ba cột đứng song song phân nhịp đều",
     ["shelf_small", "desk_surface"], _art_09),
    ("books_genres_010_life_thread", "Sợi chỉ một đời", "Fine", "genre.first_completed",
     "Dòng thời gian gấp khúc ba nhịp đánh dấu hồi ký một cuộc đời.",
     "Hoàn thành một cuốn Hồi ký / Tiểu sử.",
     "Đường gấp khúc liên tục qua 3 trạm dấu mốc", "Đường dẫn vuông góc zic-zac 3 tầng", "Ba nút tròn định vị đầu-giữa-cuối",
     ["wall_small", "shelf_small"], _art_10),
    ("books_genres_011_ink_rhythm", "Nhịp mực", "Common", "genre.first_completed",
     "Năm nhịp câu thơ đứng thẳng tạo tiết tấu trầm bổng trên nền giấy.",
     "Hoàn thành một tập Thơ.",
     "Năm cột nhịp thơ cao thấp khác nhau", "5 cột đứng song song nhịp đôi-lẻ", "Đường nền ngang giữ nhịp chân trang",
     ["desk_small", "wall_small"], _art_11),
    ("books_genres_012_stage_door", "Cánh cửa sân khấu", "Common", "genre.first_completed",
     "Khung vòm rạp kịch với hai dải rèm vén mở hé lộ viên kim cương giữa sàn.",
     "Hoàn thành một vở Kịch / Kịch bản.",
     "Màn vén đối xứng trên sân khấu hình chữ nhật", "Khung chữ nhật + sàn ngang dày", "Hai cung rèm cong & hình thoi sân khấu",
     ["wall_small", "entry_corner"], _art_12),
    ("books_genres_013_side_note", "Ghi chú bên lề", "Common", "genre.first_completed",
     "Trang tản văn gọn ghẽ đi cùng cây bút chì chéo ghi lại suy tư.",
     "Hoàn thành một tập Tản văn / Tiểu luận.",
     "Phiếu ghi chú có 3 dòng kèm bút vát chéo", "Khối chữ nhật trang giấy + thanh bút đậm", "Mũi bút tam giác nhọn + gạch dòng note",
     ["desk_small", "desk_surface"], _art_13),
    ("books_genres_014_small_lantern", "Đèn lồng khám phá", "Fine", "genre.first_completed",
     "Lăng kính khoa học chiếu tia sáng tìm hiểu quy luật tự nhiên.",
     "Hoàn thành một cuốn Khoa học phổ thông.",
     "Lồng kính ngũ giác chứa hạt nhân phát sáng", "Ngũ giác cân + đế ngang vững", "Chấm tròn tâm sáng + 3 tia tỏa 90°",
     ["desk_surface", "window_sill"], _art_14),
    ("books_genres_015_compass_fold", "Nếp gấp la bàn", "Fine", "genre.first_completed",
     "Tờ bản đồ gấp ba nếp cùng mũi kim la bàn chỉ hướng du ký.",
     "Hoàn thành một cuốn Du ký.",
     "Bản đồ gấp zic-zac với kim la bàn chính tâm", "Khối đa giác 3 nếp gấp đều", "Hai nếp chia dọc & kim thoi giữa bản đồ",
     ["desk_surface", "wall_small"], _art_15),
    ("books_genres_016_five_fragments", "Năm mảnh truyện", "Common", "genre.first_completed",
     "Năm tờ bản thảo xếp lệch tầng ghi nhận năm truyện ngắn trọn vẹn.",
     "Hoàn thành thể loại Truyện ngắn / Novella.",
     "Năm thẻ giấy xếp so le bậc thang", "5 khung bo góc xếp gối có nền trắng tách lớp", "2 dòng nội dung tóm gọn trên thẻ trên cùng",
     ["book_stack", "desk_small"], _art_16),
    ("books_genres_017_picture_window", "Cửa sổ minh họa", "Common", "genre.first_completed",
     "Khung tranh hai đỉnh núi và vầng nhật đơn sắc chuẩn in khắc gỗ.",
     "Hoàn thành một cuốn Sách minh họa.",
     "Khung tranh phong cảnh núi đôi & mặt trời tròn", "Khung viền vuông 2.2px cân giữa", "Hai tam giác núi đặc + vòng trăng tròn góc",
     ["wall_small", "wall_large"], _art_17),
    ("books_genres_018_voice_between_pages", "Giọng nói giữa trang", "Fine", "genre.first_completed",
     "Cuốn sách mở lan tỏa hai vòng sóng âm đều đặn giữa các trang.",
     "Hoàn thành một cuốn Sách nói (Audio).",
     "Sách mở kèm vòng cung sóng âm hướng lên", "Biên dạng sách mở đáy card", "Điểm phát âm & 2 vòng sóng âm đồng tâm",
     ["desk_surface", "room_furniture"], _art_18),
    ("books_genres_019_returning_spine", "Gáy sách trở lại", "Rare", "reading.reread",
     "Gáy sách cứng cáp đặt giữa vòng mũi tên tuần hoàn cho lần đọc lại sâu sắc.",
     "Đọc lại hoàn chỉnh một cuốn sách từng hoàn thành.",
     "Gáy sách đứng trong vòng quay trở lại", "Khối gáy chữ nhật ở tâm + dây cung 270°", "Đầu mũi tên tam giác & hai đai gáy ngang",
     ["book_stack", "shelf_small"], _art_19),
    ("books_genres_020_first_translation", "Cánh cửa bản dịch", "Fine", "facet.translation",
     "Hai trang đối chiếu song song nối nhịp cầu cân xứng giữa hai ngôn ngữ.",
     "Hoàn thành cuốn sách thuộc bản dịch quốc tế.",
     "Hai khung trang đối xứng nối bằng nhịp cầu kép", "Hai chữ nhật trang cách khe âm 6px", "Hai vạch cầu nối giữa + dòng chữ đối chiếu",
     ["shelf_small", "desk_surface"], _art_20),
    ("books_genres_021_slow_chapter", "Chương đọc chậm", "Common", "cadence.slow_chapter",
     "Đồng hồ cát thong thả tôn vinh nhịp đọc sâu không vội vã.",
     "Hoàn thành chương dài theo nhịp đọc trầm tĩnh.",
     "Đồng hồ cát cân trục trên nền phẳng", "Hai thanh ngang đỉnh-đáy + hai tam giác nối mũi", "Khối cát đáy đầy + hạt rơi nét đứt",
     ["desk_small", "window_sill"], _art_21),
    ("books_genres_022_deep_shelf", "Kệ sách dày", "Rare", "genre.five",
     "Năm gáy sách dày xếp san sát minh chứng chiều sâu một thể loại yêu thích.",
     "Hoàn thành 5 cuốn cùng thể loại Tiểu thuyết hoặc Văn học.",
     "Hàng 5 gáy sách độ dày khác nhau đứng trên kệ", "5 cột chữ nhật xen đặc-rỗng-xám", "Thanh giá kệ ngang chịu lực bên dưới",
     ["room_furniture", "book_stack_large"], _art_22),
    ("books_genres_023_many_doors", "Nhiều cửa thể loại", "Heirloom", "genre.broad_reader",
     "Ba lớp vòm đồng tâm mở sâu cho người đọc đi qua năm thể loại.",
     "Hoàn thành sách ở ít nhất 5 thể loại khác nhau.",
     "Ba lớp vòm lồng nhau tạo chiều sâu tri thức", "Ba cung vòm thu dần 17->11->5px", "Cửa tâm đặc + sàn ngang kết khối",
     ["entry_corner", "wall_large"], _art_23),
    ("books_genres_024_reader_atlas", "Bản đồ người đọc", "Unique", "genre.seasoned_reader",
     "Quả địa cầu kinh tuyến khắc trắng trên nền đá đen kèm sao bắc đẩu.",
     "Hoàn thành 3 thể loại, mỗi thể loại từ 3 cuốn trở lên.",
     "Địa cầu kinh vĩ tuyến & ngôi sao 4 cánh chính tâm", "Vòng tròn r=15px nét trắng sắc trên nền đen", "Kinh tuyến ellipse, vĩ tuyến & sao 4 cánh tâm",
     ["wall_large", "room_furniture_large"], _art_24),
]

BADGES = [
    {
        "num": idx,
        "id": bid,
        "name": name,
        "rarity": rar,
        "slot": slots[0],
        "slot_types": slots,
        "theme_id": "theme_book_genres",
        "theme_title": "Kệ sách thể loại",
        "theme_num": "01",
        "category": "genre",
        "unlock_rule_ref": rule,
        "unlock_story": story,
        "one_line_concept": concept,
        "visual_metaphor": metaphor,
        "primary_silhouette": p_sil,
        "secondary_detail": s_det,
        "negative_space": "Khe trang và lỗ vòm giữ độ thoáng >=2px để sắc nét ở 32px 1bpp.",
        "art_fn": fn,
    }
    for idx, (bid, name, rar, rule, concept, story, metaphor, p_sil, s_det, slots, fn) in enumerate(SPECS, start=1)
]
