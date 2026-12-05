# SPDX-License-Identifier: Apache-2.0
"""Theme 3: Tiệm sách cũ (theme_old_bookshop) — Badges #41..#60."""
from __future__ import annotations

from badge_core import (
    INK, CHARCOAL, WASH, PAPER,
    el_path, el_rect, el_circle, el_ellipse, el_line, el_poly,
    diag_hatch_box, diamond, circle_ring_evenodd,
)


def _pal(inverted: bool) -> tuple[str, str, str, str]:
    return (PAPER, WASH, CHARCOAL, INK) if inverted else (INK, CHARCOAL, WASH, PAPER)


def art_41_rubber_stamp(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    # Turned wooden stamp handle + ink pad base + round Z impression
    return [
        el_circle(32, 18, 5.5, fill=ink),
        el_poly([(27, 23), (37, 23), (35, 34), (29, 34)], fill=mid, stroke=ink, sw=1.8),
        el_rect(17, 34, 30, 7, rx=2, fill=bg, stroke=ink, sw=2.2),
        el_rect(17, 41, 30, 4, fill=ink),
        el_circle(44, 48, 4.5, fill="none", stroke=mid, sw=1.6),
    ]


def art_42_catalogue_card(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(14, 18, 36, 28, rx=2, fill=bg, stroke=ink, sw=2.2),
        el_line(14, 26, 50, 26, stroke=ink, sw=1.6),
        el_line(22, 18, 22, 46, stroke=mid, sw=1.4),
        el_line(26, 31, 44, 31, stroke=ink, sw=1.8),
        el_line(26, 36, 40, 36, stroke=mid, sw=1.6),
        # Classic bottom rod punch hole
        el_circle(32, 42, 2.5, fill=ink),
    ]


def art_43_twine_bundle(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_circle(32, 32, 14, fill=bg, stroke=ink, sw=2.2),
        el_circle(32, 32, 10, fill="none", stroke=mid, sw=1.6),
        el_circle(32, 32, 6, fill=wash, stroke=ink, sw=1.8),
        el_path("M 42 40 Q 48 45 45 51", fill="none", stroke=ink, sw=2.2),
    ]


def art_44_wrapping_paper(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(16, 17, 32, 30, rx=2, fill=bg, stroke=ink, sw=2.2),
        el_line(32, 17, 32, 47, stroke=ink, sw=2.2),
        el_line(16, 32, 48, 32, stroke=ink, sw=2.2),
        el_path("M 32 32 C 26 26 24 23 28 23 C 31 23 32 28 32 32 Z", fill=wash, stroke=ink, sw=1.6),
        el_path("M 32 32 C 38 26 40 23 36 23 C 33 23 32 28 32 32 Z", fill=wash, stroke=ink, sw=1.6),
        el_circle(32, 32, 2.8, fill=ink),
    ]


def art_45_fountain_pen(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Tilted calligraphic gold/ink nib + curved signature stroke
        el_poly([(20, 44), (23.75, 30), (38, 16), (48, 26), (34, 40.25)], fill=bg, stroke=ink, sw=2.2),
        el_line(20, 44, 31, 33, stroke=ink, sw=1.8),
        el_circle(32, 32, 2.2, fill=ink),
        el_line(34, 20, 44, 30, stroke=mid, sw=2.0),
        el_path("M 17 48 Q 30 46 46 49", fill="none", stroke=ink, sw=1.8),
    ]


def art_46_ledger_book(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(16, 15, 32, 34, rx=3, fill=bg, stroke=ink, sw=2.2),
        el_rect(16, 15, 7, 34, rx=2, fill=ink),
        el_rect(27, 21, 16, 5, rx=1, fill=wash, stroke=ink, sw=1.4),
        el_line(27, 31, 43, 31, stroke=mid, sw=1.6),
        el_line(27, 36, 43, 36, stroke=mid, sw=1.6),
        el_line(27, 41, 37, 41, stroke=mid, sw=1.6),
    ]


def art_47_low_bookcase(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    out = [
        el_rect(13, 21, 38, 26, rx=2, fill=bg, stroke=ink, sw=2.2),
        el_line(13, 34, 51, 34, stroke=ink, sw=2.0),
    ]
    for idx, x in enumerate((17, 23, 29, 36)):
        out.append(el_rect(x, 24, 4.5, 10, fill=ink if idx % 2 == 0 else mid))
    for idx, x in enumerate((21, 27, 33, 41)):
        out.append(el_rect(x, 37, 4.5, 10, fill=mid if idx % 2 == 0 else ink))
    out.append(el_line(17, 47, 17, 50, stroke=ink, sw=2.4))
    out.append(el_line(47, 47, 47, 50, stroke=ink, sw=2.4))
    return out


def art_48_magnifying_glass(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_circle(28, 27, 12, fill=bg, stroke=ink, sw=2.4),
        el_circle(28, 27, 8.5, fill="none", stroke=wash, sw=1.4),
        # Bold serif letter 'A' outline inside loupe
        el_poly([(24, 32), (28, 21), (32, 32)], fill="none", stroke=ink, sw=2.0),
        el_line(25.5, 29, 30.5, 29, stroke=ink, sw=1.8),
        el_line(36.5, 35.5, 48, 47, stroke=ink, sw=3.6),
    ]


def art_49_brass_door_handle(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Vertical vintage brass escutcheon plate + keyhole + lever bar
        el_rect(22, 14, 14, 36, rx=4, fill=bg, stroke=ink, sw=2.2),
        el_circle(29, 25, 4.5, fill=mid, stroke=ink, sw=1.6),
        el_rect(27, 23, 19, 5, rx=2.5, fill=ink),
        el_circle(29, 38, 2.5, fill=ink),
        el_poly([(28, 39), (30, 39), (31, 45), (27, 45)], fill=ink),
    ]


def art_50_handwritten_sale_tag(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_path("M 42 15 Q 48 15 48 21", fill="none", stroke=mid, sw=1.6),
        el_poly([(17, 34), (35, 16), (48, 16), (48, 29), (30, 47)],
                fill=bg, stroke=ink, sw=2.2),
        el_circle(42, 22, 2.4, fill=ink),
        el_line(26, 33, 36, 23, stroke=ink, sw=2.0),
        el_line(30, 38, 39, 29, stroke=mid, sw=1.8),
    ]


def art_51_old_cash_register(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Pop-up price flag
        el_rect(24, 13, 16, 8, rx=1.5, fill=ink),
        el_line(32, 21, 32, 25, stroke=ink, sw=2.2),
        # Bell-shaped mechanical body + wooden drawer base
        el_poly([(18, 25), (46, 25), (49, 40), (15, 40)], fill=bg, stroke=ink, sw=2.2),
        el_circle(26, 33, 2.0, fill=mid),
        el_circle(32, 33, 2.0, fill=mid),
        el_circle(38, 33, 2.0, fill=mid),
        el_rect(14, 40, 36, 8, rx=1.5, fill=wash, stroke=ink, sw=2.0),
        el_circle(32, 44, 2.2, fill=ink),
    ]


def art_52_tin_book_box(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Hinged metal lid open at 30 deg revealing bookmark inside
        el_poly([(16, 29), (22.4, 18), (48, 18), (41.6, 29)], fill=wash, stroke=ink, sw=2.0),
        el_rect(16, 29, 32, 18, rx=3, fill=bg, stroke=ink, sw=2.2),
        el_rect(26, 23, 8, 10, rx=1, fill=ink),
        el_line(22, 38, 42, 38, stroke=mid, sw=1.8),
        diamond(32, 38, 3.0, fill=ink),
    ]


def art_53_ceiling_fan(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_line(32, 12, 32, 24, stroke=ink, sw=2.6),
        el_circle(32, 27, 4.5, fill=ink),
        # Swept vintage fan blades
        el_poly([(28, 26), (13, 21), (13, 27), (28, 29)], fill=wash, stroke=ink, sw=1.8),
        el_poly([(36, 26), (51, 21), (51, 27), (36, 29)], fill=wash, stroke=ink, sw=1.8),
        el_rect(29, 31, 6, 12, rx=2, fill=bg, stroke=ink, sw=1.8),
        el_circle(32, 45, 4.0, fill=mid, stroke=ink, sw=1.6),
    ]


def art_54_wooden_stool(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(16, 22, 32, 6, rx=3, fill=bg, stroke=ink, sw=2.2),
        el_rect(19, 28, 26, 4, fill=mid),
        el_line(22, 32, 17.4, 49, stroke=ink, sw=2.4),
        el_line(42, 32, 46.6, 49, stroke=ink, sw=2.4),
        el_line(32, 32, 32, 47, stroke=mid, sw=2.0),
        el_line(19, 41, 45, 41, stroke=ink, sw=2.0),
    ]


def art_55_postcard_rack(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Wire stand with 3 overlapping display postcards
        el_rect(17, 17, 14, 17, rx=1.5, fill=bg, stroke=ink, sw=1.8),
        el_rect(33, 17, 14, 17, rx=1.5, fill=wash, stroke=ink, sw=1.8),
        el_rect(25, 27, 14, 17, rx=1.5, fill=bg, stroke=ink, sw=2.0),
        el_line(15, 36, 49, 36, stroke=ink, sw=2.0),
        el_line(22, 44, 18, 50, stroke=ink, sw=2.0),
        el_line(42, 44, 46, 50, stroke=ink, sw=2.0),
        el_circle(32, 35, 2.5, fill=mid),
    ]


def art_56_letterpress_machine(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Heavy platen press screw wheel & frame + letter type block
        el_line(22, 16, 42, 16, stroke=ink, sw=2.8),
        el_line(32, 16, 32, 27, stroke=ink, sw=2.6),
        el_rect(17, 27, 30, 6, rx=1, fill=ink),
        el_rect(23, 35, 18, 6, rx=1, fill=bg, stroke=ink, sw=1.8),
        el_rect(14, 41, 36, 7, rx=2, fill=mid, stroke=ink, sw=2.0),
    ]


def art_57_handwritten_catalogue(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(16, 15, 28, 34, rx=2, fill=bg, stroke=ink, sw=2.2),
        # Spiral binding rings on left margin
        el_circle(16, 21, 2.2, fill=ink),
        el_circle(16, 32, 2.2, fill=ink),
        el_circle(16, 43, 2.2, fill=ink),
        el_line(22, 23, 39, 23, stroke=ink, sw=1.8),
        el_line(22, 30, 36, 30, stroke=mid, sw=1.6),
        el_line(22, 37, 39, 37, stroke=mid, sw=1.6),
        # Pencil beside notebook
        el_line(48, 20, 48, 46, stroke=ink, sw=3.0),
    ]


def art_58_ladder_to_shelf(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    out = [
        # Tall bookshelf frame behind angled rolling library ladder
        el_rect(16, 14, 32, 35, rx=1, fill=wash, stroke=ink, sw=2.0),
        el_line(16, 26, 48, 26, stroke=mid, sw=1.6),
        el_line(16, 38, 48, 38, stroke=mid, sw=1.6),
        el_line(27, 14, 21, 50, stroke=ink, sw=2.4),
        el_line(40, 14, 34, 50, stroke=ink, sw=2.4),
    ]
    for y in (22, 31, 40):
        dx = (y - 14) * (-6.0 / 36.0)
        out.append(el_line(27 + dx, y, 40 + dx, y, stroke=ink, sw=2.0))
    return out


def art_59_owner_notebook(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Leatherbound field journal with elastic strap & brass emblem plaque
        el_rect(17, 14, 30, 36, rx=3, fill=bg, stroke=ink, sw=2.4),
        el_line(41, 14, 41, 50, stroke=ink, sw=2.2),
        el_rect(22, 22, 14, 10, rx=2, fill=ink),
        diamond(29, 27, 3.0, fill=wash),
        el_poly([(24, 50), (29, 50), (29, 55), (26.5, 52.5), (24, 55)], fill=ink),
    ]


def art_60_key_to_back_room(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    # Độc bản (#60): Ornate skeleton key carved in white inside obsidian square
    return [
        el_path(
            "M 24 14 A 10 10 0 1 1 23.9 14 Z M 24 20 A 4 4 0 1 0 24.1 20 Z",
            fill=ink, evenodd=True,
        ),
        diamond(24, 15, 2.2, fill=mid),
        # Vertical shaft & antique ward teeth
        el_rect(22, 33, 4, 17, rx=1.5, fill=ink),
        el_rect(26, 40, 12, 3.5, rx=1, fill=ink),
        el_rect(26, 46, 9, 3.5, rx=1, fill=ink),
        el_circle(45, 26, 5.5, fill="none", stroke=mid, sw=1.6),
    ]


BADGES_OLD_BOOKSHOP = [
    (41, "shop_001_rubber_stamp",         "Con dấu cao su",          "Thường",  "desk_small",         art_41_rubber_stamp),
    (42, "shop_002_catalogue_card",       "Thẻ mục lục",             "Thường",  "desk_small",         art_42_catalogue_card),
    (43, "shop_003_twine_bundle",         "Cuộn dây buộc sách",      "Thường",  "desk_surface",       art_43_twine_bundle),
    (44, "shop_004_wrapping_paper",       "Giấy gói nâu",            "Thường",  "desk_surface",       art_44_wrapping_paper),
    (45, "shop_005_fountain_pen",         "Bút máy",                 "Thường",  "desk_surface",       art_45_fountain_pen),
    (46, "shop_006_ledger_book",          "Sổ nợ của tiệm",          "Thường",  "desk_surface_large", art_46_ledger_book),
    (47, "shop_007_low_bookcase",         "Kệ sách thấp",            "Thường",  "room_furniture",     art_47_low_bookcase),
    (48, "shop_008_magnifying_glass",     "Kính lúp",                "Thường",  "desk_surface",       art_48_magnifying_glass),
    (49, "shop_009_brass_door_handle",    "Tay nắm cửa đồng",        "Thường",  "entry_corner",       art_49_brass_door_handle),
    (50, "shop_010_handwritten_sale_tag", "Nhãn giảm giá viết tay",  "Thường",  "wall_small",         art_50_handwritten_sale_tag),
    (51, "shop_011_old_cash_register",    "Máy tính tiền cơ",        "Tinh",    "desk_surface_large", art_51_old_cash_register),
    (52, "shop_012_tin_book_box",         "Hộp thiếc đựng sách nhỏ", "Tinh",    "desk_surface",       art_52_tin_book_box),
    (53, "shop_013_ceiling_fan",          "Quạt trần đứng yên",      "Tinh",    "ceiling_overlay",    art_53_ceiling_fan),
    (54, "shop_014_wooden_stool",         "Ghế đẩu gỗ",              "Tinh",    "room_furniture",     art_54_wooden_stool),
    (55, "shop_015_postcard_rack",        "Giá bưu thiếp",           "Tinh",    "wall_large",         art_55_postcard_rack),
    (56, "shop_016_letterpress_machine",  "Máy in chữ thủ công",     "Hiếm",    "room_furniture_large",art_56_letterpress_machine),
    (57, "shop_017_handwritten_catalogue","Catalogue viết tay",      "Hiếm",    "desk_surface_large", art_57_handwritten_catalogue),
    (58, "shop_018_ladder_to_shelf",      "Thang tựa vào kệ cao",    "Hiếm",    "room_furniture",     art_58_ladder_to_shelf),
    (59, "shop_019_owner_notebook",       "Sổ tay của chủ tiệm",     "Di sản",  "desk_surface_large", art_59_owner_notebook),
    (60, "shop_020_key_to_back_room",     "Chìa khóa căn phòng sau", "Độc bản", "entry_corner",       art_60_key_to_back_room),
]
