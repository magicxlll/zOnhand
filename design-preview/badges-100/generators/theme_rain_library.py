# SPDX-License-Identifier: Apache-2.0
"""Theme 2: Thư viện mưa (theme_rain_library) — Badges #21..#40."""
from __future__ import annotations

from badge_core import (
    INK, CHARCOAL, WASH, PAPER,
    el_path, el_rect, el_circle, el_ellipse, el_line, el_poly,
    diag_hatch_box, diamond, circle_ring_evenodd,
)


def _pal(inverted: bool) -> tuple[str, str, str, str]:
    return (PAPER, WASH, CHARCOAL, INK) if inverted else (INK, CHARCOAL, WASH, PAPER)


def _drop(cx: float, cy: float, r: float = 3.0, fill: str = INK) -> str:
    return el_path(
        f"M {cx} {cy - r*1.4} C {cx + r*0.9} {cy - r*0.2} {cx + r} {cy + r*0.7} {cx} {cy + r} "
        f"C {cx - r} {cy + r*0.7} {cx - r*0.9} {cy - r*0.2} {cx} {cy - r*1.4} Z",
        fill=fill,
    )


def art_21_folded_umbrella(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_line(32, 12, 32, 16, stroke=ink, sw=2.0),
        el_poly([(32, 16), (40, 39), (24, 39)], fill=bg, stroke=ink, sw=2.2),
        el_line(32, 16, 32, 39, stroke=mid, sw=1.6),
        el_path("M 32 39 V 45 A 3.5 3.5 0 0 1 25 45", fill="none", stroke=ink, sw=2.4),
    ]


def art_22_hanging_raincoat(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Brass peg & hood
        el_circle(32, 14, 2.2, fill=ink),
        el_path("M 26 21 A 6 6 0 0 1 38 21", fill="none", stroke=ink, sw=2.2),
        # Draped raglan coat silhouette
        el_poly([(26, 21), (16, 34), (21, 36), (22, 48), (42, 48), (43, 36), (48, 34), (38, 21)],
                fill=bg, stroke=ink, sw=2.2),
        el_line(32, 22, 32, 48, stroke=mid, sw=1.8),
        el_line(25, 49, 25, 52, stroke=wash, sw=1.6),
        el_line(39, 49, 39, 52, stroke=wash, sw=1.6),
    ]


def art_23_wet_shoes(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Pair of rain boots + 3 crisp puddles
        el_path("M 17 20 H 27 V 34 L 31 36 V 40 H 16 V 20 Z", fill=bg, stroke=ink, sw=2.0),
        el_path("M 35 20 H 45 V 34 L 49 36 V 40 H 34 V 20 Z", fill=wash, stroke=ink, sw=2.0),
        _drop(20, 47, 2.4, fill=mid),
        _drop(32, 48, 2.8, fill=ink),
        _drop(44, 47, 2.4, fill=mid),
    ]


def art_24_window_drops(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    out = [
        el_rect(16, 15, 32, 34, rx=2, fill=bg, stroke=ink, sw=2.2),
        el_line(32, 15, 32, 49, stroke=ink, sw=1.8),
        el_line(16, 32, 48, 32, stroke=ink, sw=1.8),
        _drop(24, 24, 2.6, fill=ink),
        _drop(40, 41, 2.8, fill=ink),
    ]
    out.extend(diag_hatch_box(35, 18, 10, 11, step=3.8, stroke=wash, sw=1.3))
    return out


def art_25_glass_cloth(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    out = diag_hatch_box(16, 17, 32, 30, step=4.2, stroke=wash, sw=1.2)
    out.append(el_rect(16, 17, 32, 30, rx=2, fill="none", stroke=ink, sw=2.2))
    out.append(el_poly([(18, 43), (39, 22), (46, 22), (24, 44)], fill=bg, stroke=ink, sw=1.8))
    out.append(el_poly([(32, 32), (48, 27.7), (45, 45), (30, 47)], fill=mid, stroke=ink, sw=2.0))
    return out


def art_26_water_kettle(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_path("M 23 23 A 9 8 0 0 1 41 23", fill="none", stroke=ink, sw=2.4),
        # Kettle body + spout + lid knob
        el_poly([(22, 26), (42, 26), (46, 46), (18, 46)], fill=bg, stroke=ink, sw=2.2),
        el_path("M 20 38 L 13 28 L 17 26 L 22 33", fill=wash, stroke=ink, sw=1.8),
        el_circle(32, 23, 2.4, fill=ink),
        el_line(23, 42, 41, 42, stroke=mid, sw=1.6),
    ]


def art_27_small_radio(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    out = [
        el_line(20, 22, 44, 13, stroke=ink, sw=2.0),
        el_rect(15, 22, 34, 24, rx=3, fill=bg, stroke=ink, sw=2.2),
        el_rect(19, 26, 26, 7, rx=1, fill=wash, stroke=ink, sw=1.5),
        el_line(29, 26, 29, 33, stroke=ink, sw=1.8),
    ]
    # Grille slots & tuner dial
    for y in (37, 41):
        out.append(el_line(19, y, 33, y, stroke=mid, sw=1.6))
    out.append(el_circle(41, 39, 3.5, fill=ink))
    return out


def art_28_library_card(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(14, 18, 36, 28, rx=3, fill=bg, stroke=ink, sw=2.2),
        el_rect(14, 18, 36, 7, rx=2, fill=ink),
        el_rect(18, 30, 12, 3, fill=mid),
        el_rect(18, 36, 16, 3, fill=wash),
        el_circle(42, 36, 5.5, fill="none", stroke=ink, sw=1.8),
        el_line(39, 36, 45, 36, stroke=mid, sw=1.4),
    ]


def art_29_drain_tray(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    out = [
        _drop(24, 20, 2.6, fill=ink),
        _drop(40, 22, 2.6, fill=mid),
        el_poly([(14, 34), (50, 34), (46.8, 46), (17.2, 46)], fill=bg, stroke=ink, sw=2.2),
    ]
    for x in (22, 27, 32, 37, 42):
        out.append(el_line(x, 36, x, 44, stroke=mid, sw=1.6))
    return out


def art_30_wool_scarf(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Wrapped scarf loop + hanging tail + fringe lines
        el_rect(20, 18, 24, 10, rx=5, fill=bg, stroke=ink, sw=2.2),
        el_rect(29, 28, 12, 17, rx=2, fill=wash, stroke=ink, sw=2.0),
        el_line(29, 34, 41, 34, stroke=ink, sw=1.6),
        el_line(29, 40, 41, 40, stroke=ink, sw=1.6),
        el_line(31, 45, 31, 50, stroke=ink, sw=1.6),
        el_line(35, 45, 35, 50, stroke=ink, sw=1.6),
        el_line(39, 45, 39, 50, stroke=ink, sw=1.6),
    ]


def art_31_rain_route_map(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    # Tri-fold paper map snapped to exact 15 deg folds + dashed travel route + pin
    return [
        el_poly([(13, 19), (26, 15.5), (38, 21.5), (51, 18), (51, 44), (38, 47.5), (26, 41.5), (13, 45)],
                fill=bg, stroke=ink, sw=2.2),
        el_line(26, 15.5, 26, 41.5, stroke=wash, sw=1.4),
        el_line(38, 21.5, 38, 47.5, stroke=wash, sw=1.4),
        el_path("M 18 37 Q 28 24 44 33", fill="none", stroke=ink, sw=2.0, dash="3 2"),
        el_circle(44, 32, 3.0, fill=ink),
    ]


def art_32_door_bell(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_circle(32, 16, 2.5, fill=ink),
        el_path("M 20 39 L 23 23 A 9 9 0 0 1 41 23 L 44 39 Z", fill=bg, stroke=ink, sw=2.2),
        el_line(17, 39, 47, 39, stroke=ink, sw=2.4),
        el_circle(32, 44, 3.5, fill=mid),
        # Static silent tilt arc marks outside bell
        el_path("M 14 26 A 19 19 0 0 1 17 19", fill="none", stroke=wash, sw=1.6),
        el_path("M 50 26 A 19 19 0 0 0 47 19", fill="none", stroke=wash, sw=1.6),
    ]


def art_33_dark_wood_shelf(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    out = [
        el_rect(14, 15, 36, 34, rx=2, fill=bg, stroke=ink, sw=2.2),
        el_line(14, 32, 50, 32, stroke=ink, sw=2.4),
        el_rect(18, 19, 6, 13, fill=ink),
        el_rect(25, 21, 5, 11, fill=wash, stroke=ink, sw=1.6),
        el_rect(31, 18, 6, 14, fill=mid, stroke=ink, sw=1.6),
        el_rect(22, 35, 6, 12, fill=wash, stroke=ink, sw=1.6),
        el_poly([(29, 36), (34, 35), (39, 46), (34, 47)], fill=ink),
    ]
    return out


def art_34_glass_jar(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(24, 15, 16, 4, rx=1, fill=mid, stroke=ink, sw=1.8),
        el_rect(20, 19, 24, 28, rx=4, fill=bg, stroke=ink, sw=2.2),
        el_rect(22, 33, 20, 12, rx=2, fill=wash),
        el_line(24, 33, 40, 33, stroke=ink, sw=1.8),
        el_line(23, 27, 29, 27, stroke=mid, sw=1.5),
        _drop(32, 26, 2.4, fill=ink),
    ]


def art_35_boot_scraper(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Iron scraper posts & horizontal blade + bristle hatch
        el_circle(19, 23, 2.8, fill=ink),
        el_circle(45, 23, 2.8, fill=ink),
        el_line(19, 26, 19, 44, stroke=ink, sw=2.4),
        el_line(45, 26, 45, 44, stroke=ink, sw=2.4),
        el_rect(19, 31, 26, 4, fill=mid, stroke=ink, sw=1.6),
        el_rect(14, 44, 36, 4, rx=1, fill=ink),
        el_line(24, 38, 40, 38, stroke=wash, sw=2.0, dash="2 2"),
    ]


def art_36_footprints_floor(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    # Two alternating rainy footprints leading toward open doorway frame
    return [
        el_ellipse(24, 24, 4.5, 6.5, fill=ink),
        el_ellipse(24, 33, 3.2, 3.0, fill=ink),
        el_ellipse(39, 31, 4.5, 6.5, fill=mid),
        el_ellipse(39, 40, 3.2, 3.0, fill=mid),
        el_ellipse(24, 44, 4.0, 5.0, fill=wash, stroke=ink, sw=1.4),
        el_line(15, 16, 49, 16, stroke=ink, sw=1.8, dash="4 3"),
    ]


def art_37_bus_stop_at_dusk(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Dusk shelter canopy + lamp globe + bench silhouette
        el_poly([(14, 21), (50, 17), (50, 23), (14, 25)], fill=ink),
        el_line(20, 24, 20, 48, stroke=ink, sw=2.4),
        el_line(44, 22, 44, 48, stroke=ink, sw=2.4),
        el_circle(41, 29, 4.0, fill=bg, stroke=ink, sw=1.8),
        el_rect(24, 39, 16, 4, rx=1, fill=mid),
        el_line(12, 48, 52, 48, stroke=ink, sw=2.0),
    ]


def art_38_lit_umbrella(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    # Rain canopy shielding glowing warm cone beneath
    return [
        el_poly([(15, 32), (32, 22.2), (49, 32)], fill=wash),
        el_path("M 15 32 A 17 15 0 0 1 49 32 Z", fill=ink),
        el_line(32, 14, 32, 18, stroke=ink, sw=2.0),
        el_path("M 32 32 V 45 A 3.5 3.5 0 0 1 25 45", fill="none", stroke=ink, sw=2.4),
        el_circle(32, 35, 3.5, fill=bg, stroke=ink, sw=1.6),
    ]


def art_39_july_window(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    # Arch Gothic rain window with angled rain streaks & deep hatch
    out = [
        el_path("M 17 48 V 28 A 15 15 0 0 1 47 28 V 48 Z", fill=bg, stroke=ink, sw=2.4),
        el_line(32, 13, 32, 48, stroke=ink, sw=1.8),
        el_line(17, 32, 47, 32, stroke=ink, sw=1.8),
    ]
    for x in (22, 28, 37, 43):
        out.append(el_line(x, 22, x - 3, 29, stroke=mid, sw=1.4))
        out.append(el_line(x, 37, x - 3, 44, stroke=mid, sw=1.4))
    out.append(el_rect(14, 48, 36, 4, rx=1, fill=ink))
    return out


def art_40_library_that_stays_lit(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    # Độc bản (#40): Towering glowing facade in rain-swept dark night
    return [
        el_rect(15, 22, 34, 27, rx=2, fill=bg, stroke=ink, sw=2.2),
        el_poly([(13, 22), (32, 13), (51, 22)], fill=ink),
        # Illuminated arched library windows in bright white carved negative space
        el_path("M 19 44 V 33 A 3 3 0 0 1 25 33 V 44 Z", fill=ink),
        el_path("M 29 44 V 31 A 3 3 0 0 1 35 31 V 44 Z", fill=ink),
        el_path("M 39 44 V 33 A 3 3 0 0 1 45 33 V 44 Z", fill=ink),
        el_circle(32, 18, 2.2, fill=mid),
        el_line(14, 50, 50, 50, stroke=ink, sw=2.0),
    ]


BADGES_RAIN_LIBRARY = [
    (21, "rain_001_folded_umbrella",        "Ô gấp",                    "Thường",  "entry_corner",       art_21_folded_umbrella),
    (22, "rain_002_hanging_raincoat",       "Áo mưa treo cửa",          "Thường",  "entry_corner",       art_22_hanging_raincoat),
    (23, "rain_003_wet_shoes",              "Đôi giày còn ướt",         "Thường",  "floor_small",        art_23_wet_shoes),
    (24, "rain_004_window_drops",           "Ô cửa có giọt mưa",        "Thường",  "window_overlay",     art_24_window_drops),
    (25, "rain_005_glass_cloth",            "Khăn lau kính",            "Thường",  "window_sill",        art_25_glass_cloth),
    (26, "rain_006_water_kettle",           "Ấm nước",                  "Thường",  "desk_surface",       art_26_water_kettle),
    (27, "rain_007_small_radio",            "Radio nhỏ",                "Thường",  "shelf_small",        art_27_small_radio),
    (28, "rain_008_library_card",           "Thẻ thư viện",             "Thường",  "desk_small",         art_28_library_card),
    (29, "rain_009_drain_tray",             "Khay hứng nước",           "Thường",  "floor_small",        art_29_drain_tray),
    (30, "rain_010_wool_scarf",             "Khăn len vắt ghế",         "Thường",  "room_furniture",     art_30_wool_scarf),
    (31, "rain_011_rain_route_map",         "Bản đồ đường mưa",         "Tinh",    "wall_large",         art_31_rain_route_map),
    (32, "rain_012_door_bell",              "Chuông cửa",               "Tinh",    "entry_corner",       art_32_door_bell),
    (33, "rain_013_dark_wood_shelf",        "Kệ gỗ sẫm",                "Tinh",    "room_furniture",     art_33_dark_wood_shelf),
    (34, "rain_014_glass_jar",              "Lọ thủy tinh hứng mưa",    "Tinh",    "window_sill",        art_34_glass_jar),
    (35, "rain_015_boot_scraper",           "Thanh gạt bùn trước cửa",  "Tinh",    "entry_corner",       art_35_boot_scraper),
    (36, "rain_016_footprints_floor",       "Dấu chân trên sàn",        "Hiếm",    "floor_large",        art_36_footprints_floor),
    (37, "rain_017_bus_stop_at_dusk",       "Trạm xe buýt lúc chạng vạng","Hiếm",  "window_overlay",     art_37_bus_stop_at_dusk),
    (38, "rain_018_lit_umbrella",           "Chiếc ô dưới ánh đèn",     "Hiếm",    "window_overlay",     art_38_lit_umbrella),
    (39, "rain_019_july_window",            "Cửa sổ mưa tháng Bảy",     "Di sản",  "background_overlay", art_39_july_window),
    (40, "rain_020_library_that_stays_lit", "Thư viện không tắt đèn",   "Độc bản", "background_overlay", art_40_library_that_stays_lit),
]
