# SPDX-License-Identifier: Apache-2.0
"""Theme 1: Bàn đọc buổi sớm (theme_morning_desk) — Badges #01..#20."""
from __future__ import annotations

import math
from badge_core import (
    INK, CHARCOAL, WASH, PAPER,
    fmt, el_path, el_rect, el_circle, el_ellipse, el_line, el_poly,
    diag_hatch_box, diamond, star4, circle_ring_evenodd, open_book_base,
)


def _pal(inverted: bool) -> tuple[str, str, str, str]:
    if inverted:
        return PAPER, WASH, CHARCOAL, INK
    return INK, CHARCOAL, WASH, PAPER


def art_01_blunt_pencil(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    # 45-degree diagonal blunt wooden pencil + short pencil stroke line
    out: list[str] = []
    out.extend(diag_hatch_box(20, 42, 24, 6, step=4, stroke=wash, sw=1.2))
    out.append(el_poly([(22, 46), (17, 47), (18, 42), (40, 20), (44, 24)], fill=bg, stroke=ink, sw=2.0))
    out.append(el_poly([(17, 47), (19.5, 46.5), (17.5, 44.5)], fill=ink))
    out.append(el_line(37, 23, 41, 27, stroke=ink, sw=1.8))
    out.append(el_line(40, 20, 44, 16, stroke=mid, sw=2.2))
    out.append(el_line(44, 24, 48, 20, stroke=mid, sw=2.2))
    out.append(el_line(44, 16, 48, 20, stroke=ink, sw=2.0))
    out.append(el_line(24, 48, 46, 48, stroke=ink, sw=1.8, dash="4 3"))
    return out


def art_02_white_eraser(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    out = diag_hatch_box(16, 42, 32, 6, step=4.0, stroke=wash, sw=1.2)
    # Rectangular angled eraser with paper sleeve band
    out.append(el_poly([(18, 34), (36, 18), (48, 26), (30, 42)], fill=bg, stroke=ink, sw=2.0))
    out.append(el_poly([(18, 34), (30, 42), (30, 48), (18, 40)], fill=wash, stroke=ink, sw=1.8))
    out.append(el_poly([(30, 42), (48, 26), (48, 32), (30, 48)], fill=mid, stroke=ink, sw=1.8))
    out.append(el_line(28, 25, 40, 33, stroke=ink, sw=2.0))
    return out


def art_03_paper_clip(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_circle(32, 32, 16, fill="none", stroke=wash, sw=1.2, dash="3 3"),
        # Architectural trombones paperclip rotated 45 deg
        el_path(
            "M 24 41 L 39 26 A 6 6 0 0 0 30.5 17.5 L 18 30 A 9 9 0 0 0 30.7 42.7 L 45 28.4",
            fill="none", stroke=ink, sw=2.6,
        ),
        el_circle(45, 28.4, 2.0, fill=mid),
    ]


def art_04_tea_cup(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Soft static steam plumes
        el_path("M 24 23 C 24 19 27 19 27 15", fill="none", stroke=mid, sw=1.6),
        el_path("M 31 22 C 31 18 34 18 34 14", fill="none", stroke=ink, sw=1.8),
        # Handle
        el_path("M 42 30 H 46 A 4.5 4.5 0 0 1 46 39 H 41", fill="none", stroke=ink, sw=2.2),
        # Cup body + tea rim
        el_path("M 18 28 H 42 V 37 A 12 12 0 0 1 18 37 Z", fill=bg, stroke=ink, sw=2.2),
        el_ellipse(30, 28, 12, 3, fill=wash, stroke=ink, sw=1.6),
        # Saucer
        el_line(14, 49, 46, 49, stroke=ink, sw=2.4),
    ]


def art_05_lamp_knob(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    out = [
        # Brass lamp collar base
        el_rect(22, 42, 20, 8, rx=2, fill=wash, stroke=ink, sw=1.8),
        el_circle(32, 29, 13, fill=bg, stroke=ink, sw=2.2),
        circle_ring_evenodd(32, 29, 8.5, 4.5, fill=mid),
        # Knurled notch grip across rotary dimmer
        el_rect(29.5, 16, 5, 26, rx=2, fill=ink),
    ]
    return out


def art_06_open_notebook(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    out = [
        el_rect(14, 17, 36, 30, rx=3, fill=bg, stroke=ink, sw=2.2),
        el_line(32, 17, 32, 47, stroke=ink, sw=2.0),
        el_rect(16, 44, 32, 3, fill=wash),
    ]
    for y in (23, 29, 35, 40):
        out.append(el_line(18, y, 28, y, stroke=mid, sw=1.4))
        out.append(el_line(36, y, 46, y, stroke=ink if y == 23 else wash, sw=1.4))
    out.append(el_poly([(36, 47), (40, 47), (40, 52), (38, 49.5), (36, 52)], fill=ink))
    return out


def art_07_wood_ruler(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    out = [
        el_rect(13, 24, 38, 16, rx=2, fill=bg, stroke=ink, sw=2.2),
        el_rect(13, 34, 38, 6, fill=wash),
    ]
    # Crisp millimeter graduation ticks along top edge
    for idx, x in enumerate((18, 22, 26, 30, 34, 38, 42, 46)):
        h = 7 if idx % 2 == 0 else 4
        out.append(el_line(x, 24, x, 24 + h, stroke=ink, sw=1.6))
    return out


def art_08_fabric_bookmark(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Embroidered bookmark ribbon with swallowtail cut & top eyelet + tassel cords
        el_circle(32, 15, 2.5, fill=ink),
        el_path("M 24 18 H 40 V 46 L 32 39 L 24 46 Z", fill=bg, stroke=ink, sw=2.2),
        el_line(28, 23, 36, 23, stroke=mid, sw=1.8),
        diamond(32, 30, 4.5, fill=mid),
        # Three tassel strands
        el_line(28, 46, 26, 51, stroke=ink, sw=1.6),
        el_line(32, 43, 32, 51, stroke=ink, sw=1.8),
        el_line(36, 46, 38, 51, stroke=ink, sw=1.6),
    ]


def art_09_bus_ticket(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    # Double-folded perforated vintage paper ticket
    return [
        el_path(
            "M 15 21 H 49 V 29 A 3 3 0 0 0 49 35 V 43 H 15 V 35 A 3 3 0 0 0 15 29 Z",
            fill=bg, stroke=ink, sw=2.0,
        ),
        el_line(25, 21, 25, 43, stroke=mid, sw=1.6, dash="2.5 2.5"),
        el_rect(29, 26, 15, 4, rx=1, fill=ink),
        el_line(29, 34, 43, 34, stroke=mid, sw=1.8),
        el_line(29, 38, 39, 38, stroke=wash, sw=1.8),
    ]


def art_10_wooden_tray(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    # Shallow bevel wooden tray holding a fountain pen & pocket book
    return [
        el_rect(22, 19, 13, 17, rx=2, fill=bg, stroke=ink, sw=1.8),
        el_circle(42, 26, 6, fill=wash, stroke=ink, sw=1.8),
        el_poly([(12, 35), (52, 35), (48, 46), (16, 46)], fill=bg, stroke=ink, sw=2.2),
        el_line(18, 40.5, 46, 40.5, stroke=mid, sw=1.6),
    ]


def art_11_window_postcard(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(14, 19, 36, 26, rx=2, fill=bg, stroke=ink, sw=2.2),
        # Rising sun + distant mountain horizon
        el_circle(25, 29, 4.5, fill=mid),
        el_poly([(16, 42), (24, 34), (32, 42)], fill=ink),
        el_poly([(26, 42), (37, 31), (48, 42)], fill=wash, stroke=ink, sw=1.6),
        el_rect(40, 22, 7, 6, rx=1, fill=bg, stroke=ink, sw=1.4),
    ]


def art_12_pocket_watch(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(28, 12, 8, 5, rx=1.5, fill=ink),
        el_circle(32, 12, 3.5, fill="none", stroke=ink, sw=1.6),
        el_circle(32, 35, 16, fill=bg, stroke=ink, sw=2.4),
        el_circle(32, 35, 12, fill="none", stroke=wash, sw=1.4),
        # Minute/hour hands at 10:10
        el_line(32, 35, 32, 26, stroke=ink, sw=2.0),
        el_line(32, 35, 39, 39, stroke=mid, sw=2.0),
        el_circle(32, 35, 2.0, fill=ink),
    ]


def art_13_reading_glasses(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_circle(22, 33, 8.5, fill=bg, stroke=ink, sw=2.4),
        el_circle(42, 33, 8.5, fill=bg, stroke=ink, sw=2.4),
        # Nasal bridge arc & crisp 45-deg lens reflection slashes
        el_path("M 30.5 31 A 3 3 0 0 1 33.5 31", fill="none", stroke=ink, sw=2.2),
        el_line(18, 30, 22, 26, stroke=mid, sw=1.6),
        el_line(38, 30, 42, 26, stroke=mid, sw=1.6),
        el_line(14, 31, 18, 20, stroke=mid, sw=1.8),
        el_line(50, 31, 46, 20, stroke=mid, sw=1.8),
    ]


def art_14_ink_bottle(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Cap
        el_rect(26, 15, 12, 6, rx=1.5, fill=ink),
        el_rect(28, 21, 8, 4, fill=mid),
        # Faceted octagonal bottle body + ink level inside
        el_poly([(24, 25), (40, 25), (46, 33), (46, 48), (18, 48), (18, 33)],
                fill=bg, stroke=ink, sw=2.2),
        el_rect(20, 36, 24, 10, rx=1, fill=ink),
        diamond(32, 41, 3.0, fill=wash),
    ]


def art_15_wicker_chair(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Peacock/wicker curved fan backrest
        el_path("M 18 33 V 24 A 14 14 0 0 1 46 24 V 33 Z", fill=wash, stroke=ink, sw=2.0),
        el_line(32, 12, 32, 33, stroke=ink, sw=1.4),
        el_line(25, 14, 26, 33, stroke=mid, sw=1.4),
        el_line(39, 14, 38, 33, stroke=mid, sw=1.4),
        # Cushion seat & flared legs
        el_rect(16, 33, 32, 6, rx=2, fill=bg, stroke=ink, sw=2.2),
        el_line(20, 39, 17.3, 49, stroke=ink, sw=2.2),
        el_line(44, 39, 46.7, 49, stroke=ink, sw=2.2),
        el_line(21, 44, 43, 44, stroke=mid, sw=1.6),
    ]


def art_16_silent_typewriter(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    out = [
        # Upright paper sheet with lines
        el_rect(22, 13, 20, 14, rx=1, fill=bg, stroke=ink, sw=1.8),
        el_line(25, 18, 39, 18, stroke=mid, sw=1.6),
        el_line(25, 22, 35, 22, stroke=wash, sw=1.6),
        # Carriage roller
        el_rect(14, 25, 36, 5, rx=2, fill=ink),
        # Trapezoidal typewriter chassis (exact 75 deg taper)
        el_poly([(18.6, 30), (45.4, 30), (50, 47), (14, 47)], fill=bg, stroke=ink, sw=2.2),
    ]
    # Two rows of crisp round keys
    for kx in (20, 26, 32, 38, 44):
        out.append(el_circle(kx, 37, 1.8, fill=mid))
    for kx in (23, 29, 35, 41):
        out.append(el_circle(kx, 42, 1.8, fill=ink))
    return out


def art_17_pressed_flower(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    out = open_book_base(32, 38, 34, 16, stroke=ink, page_fill=bg, sw=2.0)
    # Pressed flower stem & 5-petal blossom tucked above book spine
    out.append(el_line(32, 25, 32, 41, stroke=ink, sw=2.0))
    for k in range(5):
        a = math.radians(k * 72.0 - 90.0)
        out.append(el_circle(32 + 5.5 * math.cos(a), 20 + 5.5 * math.sin(a), 3.4, fill=mid, stroke=ink, sw=1.4))
    out.append(el_circle(32, 20, 2.8, fill=ink))
    return out


def art_18_paper_music_box(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Open tilted lid
        el_poly([(18, 30), (24, 18), (46, 18), (40, 30)], fill=wash, stroke=ink, sw=2.0),
        # Box body + winding crank handle
        el_rect(18, 30, 28, 17, rx=2, fill=bg, stroke=ink, sw=2.2),
        el_line(46, 38, 50, 38, stroke=ink, sw=2.0),
        el_circle(51, 38, 2.2, fill=ink),
        # Rising musical eighth notes
        el_circle(29, 25, 2.4, fill=ink),
        el_line(31, 25, 31, 15, stroke=ink, sw=1.8),
        el_line(31, 15, 37, 17, stroke=ink, sw=2.0),
        el_circle(35.5, 26, 2.2, fill=ink),
        el_line(37.5, 26, 37.5, 17, stroke=ink, sw=1.8),
    ]


def art_19_green_reading_lamp(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Three tonal gray light cone below classic banker's shade
        el_poly([(20, 29), (44, 29), (49.1, 48), (14.9, 48)], fill=wash),
        # Banker's trapezoidal glass shade
        el_poly([(21, 17), (43, 17), (47, 29), (17, 29)], fill=ink),
        el_rect(20, 25, 24, 2.5, fill=mid),
        # Brass stand neck & heavy pedestal
        el_line(32, 29, 32, 45, stroke=ink, sw=2.8),
        el_rect(21, 45, 22, 5, rx=2, fill=ink),
        # Pull chain
        el_line(38, 29, 38, 36, stroke=ink, sw=1.5),
        el_circle(38, 37.5, 1.8, fill=ink),
    ]


def art_20_seasoned_reading_table(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    # Độc bản (#20): carved white silhouette on solid obsidian tile!
    return [
        # Rising sun / crest over reading workbench
        el_path("M 23 23 A 9 9 0 0 1 41 23", fill="none", stroke=ink, sw=2.0),
        el_line(32, 11, 32, 14, stroke=mid, sw=1.6),
        el_line(21, 16, 24, 18, stroke=mid, sw=1.6),
        el_line(43, 16, 40, 18, stroke=mid, sw=1.6),
        # Book stack + small tea mug sitting atop broad table slab
        el_rect(16, 26, 16, 5, rx=1, fill=ink),
        el_rect(18, 21, 12, 4, rx=1, fill=mid),
        el_rect(40, 24, 8, 7, rx=1.5, fill=ink),
        el_path("M 48 25 H 50.5 A 2 2 0 0 1 50.5 29 H 48", fill="none", stroke=ink, sw=1.6),
        # Heavy wooden table & tapered trestle legs
        el_rect(12, 32, 40, 4.5, rx=1.5, fill=ink),
        el_line(17, 36.5, 15, 50, stroke=ink, sw=2.6),
        el_line(47, 36.5, 49, 50, stroke=ink, sw=2.6),
        el_line(16.5, 43, 47.5, 43, stroke=mid, sw=1.8),
    ]


BADGES_MORNING_DESK = [
    (1,  "desk_001_blunt_pencil",          "Bút chì đã cùn",       "Thường",  "desk_surface",       art_01_blunt_pencil),
    (2,  "desk_002_white_eraser",          "Cục tẩy trắng",        "Thường",  "desk_surface",       art_02_white_eraser),
    (3,  "desk_003_paper_clip",            "Kẹp giấy",             "Thường",  "desk_small",         art_03_paper_clip),
    (4,  "desk_004_tea_cup",               "Tách trà còn ấm",      "Thường",  "desk_surface",       art_04_tea_cup),
    (5,  "desk_005_lamp_knob",             "Núm vặn đèn bàn",      "Thường",  "desk_surface",       art_05_lamp_knob),
    (6,  "desk_006_open_notebook",         "Sổ tay đang mở",       "Thường",  "desk_surface",       art_06_open_notebook),
    (7,  "desk_007_wood_ruler",            "Thước gỗ",             "Thường",  "desk_surface",       art_07_wood_ruler),
    (8,  "desk_008_fabric_bookmark",       "Dấu trang vải",        "Thường",  "book_stack",         art_08_fabric_bookmark),
    (9,  "desk_009_bus_ticket",            "Vé xe buýt gấp đôi",   "Thường",  "desk_small",         art_09_bus_ticket),
    (10, "desk_010_wooden_tray",           "Khay gỗ nhỏ",          "Thường",  "desk_surface",       art_10_wooden_tray),
    (11, "desk_011_window_postcard",       "Bưu thiếp bên cửa sổ", "Tinh",    "wall_small",         art_11_window_postcard),
    (12, "desk_012_pocket_watch",          "Đồng hồ quả quýt",     "Tinh",    "desk_surface",       art_12_pocket_watch),
    (13, "desk_013_reading_glasses",       "Kính đọc sách",        "Tinh",    "desk_surface",       art_13_reading_glasses),
    (14, "desk_014_ink_bottle",            "Lọ mực nhỏ",           "Tinh",    "desk_surface",       art_14_ink_bottle),
    (15, "desk_015_wicker_chair",          "Ghế mây",              "Tinh",    "room_furniture",     art_15_wicker_chair),
    (16, "desk_016_silent_typewriter",     "Máy đánh chữ im lặng", "Hiếm",    "desk_surface_large", art_16_silent_typewriter),
    (17, "desk_017_pressed_flower",        "Hoa ép trong sách",    "Hiếm",    "book_stack",         art_17_pressed_flower),
    (18, "desk_018_paper_music_box",       "Hộp nhạc bằng giấy",   "Hiếm",    "desk_surface",       art_18_paper_music_box),
    (19, "desk_019_green_reading_lamp",    "Đèn đọc màu xanh cũ",  "Di sản",  "desk_surface_large", art_19_green_reading_lamp),
    (20, "desk_020_seasoned_reading_table","Bàn đọc qua nhiều mùa","Độc bản", "room_furniture",     art_20_seasoned_reading_table),
]
