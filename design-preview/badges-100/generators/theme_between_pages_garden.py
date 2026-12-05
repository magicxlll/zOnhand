# SPDX-License-Identifier: Apache-2.0
"""Theme 5: Khu vườn giữa trang (theme_between_pages_garden) — Badges #81..#100."""
from __future__ import annotations

import math
from badge_core import (
    INK, CHARCOAL, WASH, PAPER,
    el_path, el_rect, el_circle, el_ellipse, el_line, el_poly,
    diag_hatch_box, diamond, star4, open_book_base,
)


def _pal(inverted: bool) -> tuple[str, str, str, str]:
    return (PAPER, WASH, CHARCOAL, INK) if inverted else (INK, CHARCOAL, WASH, PAPER)


def art_81_pressed_leaf(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    out = open_book_base(32, 38, 32, 15, stroke=ink, page_fill=bg, sw=2.0)
    out.append(el_path("M 32 14 C 41 18 41 30 32 34 C 23 30 23 18 32 14 Z", fill=wash, stroke=ink, sw=2.0))
    out.append(el_line(32, 16, 32, 41, stroke=ink, sw=1.8))
    return out


def art_82_seed_packet(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(19, 16, 26, 32, rx=2, fill=bg, stroke=ink, sw=2.2),
        el_line(19, 23, 45, 23, stroke=ink, sw=1.8),
        el_path("M 32 28 C 37 31 37 38 32 41 C 27 38 27 31 32 28 Z", fill=mid, stroke=ink, sw=1.6),
        el_line(32, 41, 32, 45, stroke=ink, sw=1.6),
    ]


def art_83_watering_can(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_path("M 35 24 A 7 7 0 0 1 46 29 V 38 H 39", fill="none", stroke=ink, sw=2.2),
        el_rect(22, 26, 18, 17, rx=2, fill=bg, stroke=ink, sw=2.2),
        el_poly([(22, 36), (13, 24), (16, 22), (23, 31)], fill=mid, stroke=ink, sw=1.8),
        el_circle(14, 34, 1.8, fill=ink),
        el_circle(16, 40, 1.8, fill=ink),
        el_circle(14, 46, 1.8, fill=mid),
    ]


def art_84_clay_pot(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Sprouting botanical stem inside terracotta rim pot
        el_line(32, 20, 32, 29, stroke=ink, sw=2.0),
        el_ellipse(26, 22, 5, 3, fill=mid, stroke=ink, sw=1.4),
        el_ellipse(38, 21, 5, 3, fill=wash, stroke=ink, sw=1.4),
        el_rect(19, 28, 26, 5, rx=1.5, fill=ink),
        el_poly([(21, 33), (43, 33), (40, 48), (24, 48)], fill=bg, stroke=ink, sw=2.2),
    ]


def art_85_pruning_shears(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_line(21, 47, 38.3, 17, stroke=ink, sw=2.6),
        el_line(43, 47, 25.7, 17, stroke=ink, sw=2.6),
        el_circle(32, 29, 2.5, fill=mid, stroke=ink, sw=1.6),
        el_circle(21, 47, 4.0, fill="none", stroke=ink, sw=2.0),
        el_circle(43, 47, 4.0, fill="none", stroke=ink, sw=2.0),
    ]


def art_86_hanging_string(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_line(32, 12, 32, 21, stroke=ink, sw=2.0),
        el_line(32, 21, 21, 35, stroke=mid, sw=1.8),
        el_line(32, 21, 43, 35, stroke=mid, sw=1.8),
        el_poly([(20, 35), (44, 35), (40, 47), (24, 47)], fill=bg, stroke=ink, sw=2.2),
        el_ellipse(27, 32, 4, 2.5, fill=ink),
        el_ellipse(37, 32, 4, 2.5, fill=ink),
    ]


def art_87_leaf_shadow(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    out = diag_hatch_box(16, 17, 32, 30, step=4.0, stroke=wash, sw=1.4)
    out.append(el_rect(16, 17, 32, 30, rx=2, fill="none", stroke=ink, sw=2.0))
    out.append(el_path("M 23 41 C 23 27 33 21 43 21 C 43 33 35 41 23 41 Z", fill=ink))
    out.append(el_line(20, 44, 39, 25, stroke=bg, sw=1.6))
    return out


def art_88_plant_label(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_poly([(22, 16), (42, 16), (42, 36), (32, 48), (22, 36)], fill=bg, stroke=ink, sw=2.2),
        el_line(27, 23, 37, 23, stroke=ink, sw=2.0),
        el_line(27, 29, 37, 29, stroke=mid, sw=1.8),
        el_line(32, 48, 32, 52, stroke=ink, sw=2.0),
    ]


def art_89_river_stone(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_ellipse(32, 42, 16, 6.5, fill=wash, stroke=ink, sw=2.2),
        el_ellipse(32, 33, 12, 5.5, fill=bg, stroke=ink, sw=2.0),
        el_ellipse(32, 25, 7.5, 4.0, fill=ink),
    ]


def art_90_bird_nest(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_ellipse(27, 29, 3.5, 4.5, fill=bg, stroke=ink, sw=1.8),
        el_ellipse(36, 29, 3.5, 4.5, fill=bg, stroke=ink, sw=1.8),
        el_path("M 15 32 H 49 A 17 13 0 0 1 15 32 Z", fill=wash, stroke=ink, sw=2.2),
        el_line(19, 37, 45, 37, stroke=ink, sw=1.6),
        el_line(23, 41, 41, 41, stroke=mid, sw=1.6),
    ]


def art_91_stone_bench(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(14, 28, 36, 6, rx=2, fill=bg, stroke=ink, sw=2.2),
        el_rect(20, 34, 6, 12, fill=mid, stroke=ink, sw=1.8),
        el_rect(38, 34, 6, 12, fill=mid, stroke=ink, sw=1.8),
        el_line(12, 46, 52, 46, stroke=ink, sw=2.0),
        el_rect(26, 22, 12, 6, rx=1, fill=ink),
    ]


def art_92_paper_butterfly(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_line(32, 20, 32, 44, stroke=ink, sw=2.4),
        el_poly([(32, 27), (14.7, 17), (17, 32), (32, 34)], fill=bg, stroke=ink, sw=2.0),
        el_poly([(32, 27), (49.3, 17), (47, 32), (32, 34)], fill=bg, stroke=ink, sw=2.0),
        el_poly([(32, 35), (19.6, 38.3), (21.7, 46), (32, 42)], fill=wash, stroke=ink, sw=1.8),
        el_poly([(32, 35), (44.4, 38.3), (42.3, 46), (32, 42)], fill=wash, stroke=ink, sw=1.8),
        el_circle(23, 25, 2.2, fill=ink),
        el_circle(41, 25, 2.2, fill=ink),
    ]


def art_93_wind_chime(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_path("M 20 20 A 12 7 0 0 1 44 20 Z", fill=ink),
        el_line(24, 20, 24, 41, stroke=ink, sw=2.2),
        el_line(29, 20, 29, 46, stroke=mid, sw=2.2),
        el_line(35, 20, 35, 44, stroke=ink, sw=2.2),
        el_line(40, 20, 40, 38, stroke=mid, sw=2.2),
        el_circle(32, 48, 3.0, fill=ink),
    ]


def art_94_small_wood_bridge(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_path("M 13 33 Q 32 19 51 33", fill="none", stroke=ink, sw=2.2),
        el_path("M 13 40 Q 32 26 51 40", fill="none", stroke=ink, sw=2.6),
        el_line(20, 27, 20, 36, stroke=ink, sw=2.0),
        el_line(32, 24, 32, 33, stroke=ink, sw=2.0),
        el_line(44, 27, 44, 36, stroke=ink, sw=2.0),
        el_path("M 15 46 Q 23 44 32 46 Q 41 48 49 46", fill="none", stroke=mid, sw=1.8),
    ]


def art_95_seed_box(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(14, 23, 36, 23, rx=2, fill=bg, stroke=ink, sw=2.2),
        el_line(26, 23, 26, 46, stroke=ink, sw=1.8),
        el_line(38, 23, 38, 46, stroke=ink, sw=1.8),
        # Three tabbed botanical labels rising from box dividers
        el_rect(17, 17, 6, 6, rx=1, fill=ink),
        el_rect(29, 17, 6, 6, rx=1, fill=mid),
        el_rect(41, 17, 6, 6, rx=1, fill=ink),
    ]


def art_96_book_spine_tree(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    out = open_book_base(32, 41, 30, 12, stroke=ink, page_fill=bg, sw=2.0)
    out.extend([
        el_line(32, 23, 32, 39, stroke=ink, sw=2.6),
        el_circle(32, 20, 8, fill=ink),
        el_circle(24, 24, 6, fill=mid),
        el_circle(40, 24, 6, fill=mid),
    ])
    return out


def art_97_garden_map(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(14, 17, 36, 30, rx=2, fill=bg, stroke=ink, sw=2.2),
        el_path("M 19 39 Q 32 23 44 35", fill="none", stroke=ink, sw=2.0, dash="3 2"),
        el_circle(19, 39, 3.0, fill=ink),
        el_circle(44, 35, 3.0, fill=ink),
        el_ellipse(27, 25, 4, 2.5, fill=mid),
        el_ellipse(36, 23, 4, 2.5, fill=mid),
    ]


def art_98_firefly_lamp(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_path("M 26 20 A 6 5 0 0 1 38 20", fill="none", stroke=ink, sw=2.0),
        el_rect(22, 20, 20, 26, rx=4, fill=bg, stroke=ink, sw=2.2),
        star4(28, 30, 3.8, 1.5, fill=ink),
        star4(36, 36, 3.2, 1.3, fill=ink),
        el_circle(29, 41, 2.0, fill=mid),
    ]


def art_99_page_tree(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Page tree trunk anchored in open folio + symmetrical geometric leaf branches
        el_rect(20, 39, 24, 9, rx=2, fill=wash, stroke=ink, sw=2.0),
        el_line(32, 21, 32, 39, stroke=ink, sw=2.6),
        el_line(32, 31, 22, 24, stroke=ink, sw=2.0),
        el_line(32, 31, 42, 24, stroke=ink, sw=2.0),
        el_circle(20, 22, 4.5, fill=bg, stroke=ink, sw=1.8),
        el_circle(44, 22, 4.5, fill=bg, stroke=ink, sw=1.8),
        el_circle(32, 17, 5.5, fill=ink),
    ]


def art_100_garden_never_closed(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    # Độc bản (#100): Open iron garden arch gate crowning a living book
    return [
        # Wrought-iron botanical gate arch left & right wings
        el_path("M 17 48 V 27 A 15 15 0 0 1 47 27 V 48", fill="none", stroke=ink, sw=2.4),
        el_rect(19, 28, 10, 18, rx=1, fill="none", stroke=mid, sw=1.8),
        el_rect(35, 28, 10, 18, rx=1, fill="none", stroke=mid, sw=1.8),
        # Central open pathway & glowing star at arch apex
        el_poly([(28, 48), (36, 48), (34, 34), (30, 34)], fill=ink),
        star4(32, 22, 5.0, 2.0, fill=ink),
        el_circle(17, 29, 2.2, fill=mid),
        el_circle(47, 29, 2.2, fill=mid),
        el_line(14, 49, 50, 49, stroke=ink, sw=2.0),
    ]


BADGES_GARDEN = [
    (81,  "garden_001_pressed_leaf",       "Chiếc lá ép",           "Thường",  "book_stack",          art_81_pressed_leaf),
    (82,  "garden_002_seed_packet",        "Gói hạt giống",         "Thường",  "desk_small",          art_82_seed_packet),
    (83,  "garden_003_watering_can",       "Bình tưới nhỏ",         "Thường",  "floor_small",         art_83_watering_can),
    (84,  "garden_004_clay_pot",           "Chậu đất nung",         "Thường",  "floor_small",         art_84_clay_pot),
    (85,  "garden_005_pruning_shears",     "Kéo tỉa cây",           "Thường",  "desk_small",          art_85_pruning_shears),
    (86,  "garden_006_hanging_string",     "Dây treo chậu",         "Thường",  "ceiling_overlay",     art_86_hanging_string),
    (87,  "garden_007_leaf_shadow",        "Bóng lá qua nắng",      "Thường",  "background_overlay",  art_87_leaf_shadow),
    (88,  "garden_008_plant_label",        "Nhãn tên cây",          "Thường",  "floor_small",         art_88_plant_label),
    (89,  "garden_009_river_stone",        "Viên đá bên lối nhỏ",   "Thường",  "floor_small",         art_89_river_stone),
    (90,  "garden_010_bird_nest",          "Tổ chim nhỏ",           "Thường",  "ceiling_overlay",     art_90_bird_nest),
    (91,  "garden_011_stone_bench",        "Ghế đá",                "Tinh",    "room_furniture",      art_91_stone_bench),
    (92,  "garden_012_paper_butterfly",    "Bướm giấy",             "Tinh",    "background_overlay",  art_92_paper_butterfly),
    (93,  "garden_013_wind_chime",         "Chuông gió",            "Tinh",    "ceiling_overlay",     art_93_wind_chime),
    (94,  "garden_014_small_wood_bridge",  "Cầu gỗ nhỏ",            "Tinh",    "floor_large",         art_94_small_wood_bridge),
    (95,  "garden_015_seed_box",           "Hộp hạt giống",         "Tinh",    "desk_surface",        art_95_seed_box),
    (96,  "garden_016_book_spine_tree",    "Cây mọc từ gáy sách",   "Hiếm",    "book_stack_large",    art_96_book_spine_tree),
    (97,  "garden_017_garden_map",         "Bản đồ khu vườn",       "Hiếm",    "wall_large",          art_97_garden_map),
    (98,  "garden_018_firefly_lamp",       "Đèn đom đóm",           "Hiếm",    "background_overlay",  art_98_firefly_lamp),
    (99,  "garden_019_page_tree",          "Cây trang sách",        "Di sản",  "room_furniture_large",art_99_page_tree),
    (100, "garden_020_garden_never_closed","Khu vườn đọc chưa khép","Độc bản", "background_overlay",  art_100_garden_never_closed),
]
