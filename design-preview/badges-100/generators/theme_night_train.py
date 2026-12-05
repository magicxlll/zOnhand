# SPDX-License-Identifier: Apache-2.0
"""Theme 4: Chuyến tàu đêm (theme_night_train) — Badges #61..#80."""
from __future__ import annotations

from badge_core import (
    INK, CHARCOAL, WASH, PAPER,
    el_path, el_rect, el_circle, el_ellipse, el_line, el_poly,
    diamond, star4,
)


def _pal(inverted: bool) -> tuple[str, str, str, str]:
    return (PAPER, WASH, CHARCOAL, INK) if inverted else (INK, CHARCOAL, WASH, PAPER)


def art_61_paper_ticket(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_path("M 13 22 H 51 V 29 A 3 3 0 0 0 51 35 V 42 H 13 V 35 A 3 3 0 0 0 13 29 Z",
                fill=bg, stroke=ink, sw=2.2),
        el_line(22, 22, 22, 42, stroke=mid, sw=1.6, dash="2.5 2.5"),
        el_line(27, 29, 45, 29, stroke=ink, sw=2.0),
        el_line(27, 35, 39, 35, stroke=mid, sw=1.6),
        el_circle(44, 36, 3.0, fill=wash, stroke=ink, sw=1.4),
    ]


def art_62_carriage_window(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(15, 16, 34, 32, rx=6, fill=bg, stroke=ink, sw=2.4),
        el_line(15, 26, 49, 26, stroke=ink, sw=1.6),
        # Crescent moon & stars visible outside dark carriage glass
        el_circle(39, 22, 3.5, fill=mid),
        star4(23, 21, 2.5, 1.0, fill=ink),
        el_rect(19, 31, 26, 13, rx=2, fill=wash),
        el_line(22, 37, 42, 37, stroke=ink, sw=1.8),
    ]


def art_63_reading_lamp(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Wall-mounted berth reading cone sconce
        el_rect(16, 20, 5, 20, rx=1.5, fill=ink),
        el_path("M 21 26 L 34 22.5", fill="none", stroke=ink, sw=2.4),
        el_poly([(32, 18), (44, 24), (37, 31)], fill=ink),
        el_poly([(36, 30), (43, 24), (48.9, 46), (28, 46)], fill=wash),
    ]


def art_64_neck_pillow(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Ergonomic U-shaped travel pillow
        el_path(
            "M 23 45 C 14 43 13 24 22 18 C 28 14 36 14 42 18 C 51 24 50 43 41 45 "
            "L 37 38 C 41 36 42 26 32 26 C 22 26 23 36 27 38 Z",
            fill=bg, stroke=ink, sw=2.2,
        ),
        el_line(27, 42, 37, 42, stroke=mid, sw=2.0),
    ]


def art_65_paper_cup(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        # Steaming cardboard coffee sleeve cup
        el_path("M 28 16 C 28 12 31 12 31 9", fill="none", stroke=mid, sw=1.6),
        el_rect(21, 20, 22, 4, rx=1.5, fill=ink),
        el_poly([(22, 24), (42, 24), (39, 48), (25, 48)], fill=bg, stroke=ink, sw=2.2),
        el_poly([(23, 30), (41, 30), (40, 39), (24, 39)], fill=wash, stroke=ink, sw=1.6),
        el_circle(32, 34.5, 2.2, fill=ink),
    ]


def art_66_small_suitcase(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_path("M 26 21 V 17 H 38 V 21", fill="none", stroke=ink, sw=2.2),
        el_rect(14, 21, 36, 25, rx=4, fill=bg, stroke=ink, sw=2.2),
        el_line(23, 21, 23, 46, stroke=mid, sw=2.2),
        el_line(41, 21, 41, 46, stroke=mid, sw=2.2),
        el_rect(28, 30, 8, 6, rx=1, fill=ink),
    ]


def art_67_station_clock(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_circle(32, 32, 16.5, fill=bg, stroke=ink, sw=2.4),
        el_circle(32, 32, 13, fill="none", stroke=wash, sw=1.2),
        el_line(32, 18, 32, 21, stroke=ink, sw=1.8),
        el_line(32, 43, 32, 46, stroke=ink, sw=1.8),
        el_line(18, 32, 21, 32, stroke=ink, sw=1.8),
        el_line(43, 32, 46, 32, stroke=ink, sw=1.8),
        el_line(32, 32, 32, 22, stroke=ink, sw=2.2),
        el_line(32, 32, 40, 32, stroke=ink, sw=2.0),
        el_circle(32, 32, 2.2, fill=ink),
    ]


def art_68_luggage_tag(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_line(15, 22, 23, 26.6, stroke=ink, sw=2.0),
        el_poly([(21, 24), (27, 20), (49, 28), (44.7, 44), (23, 36)],
                fill=bg, stroke=ink, sw=2.2),
        el_circle(27, 27, 2.2, fill=ink),
        el_line(31, 30, 43, 34, stroke=mid, sw=1.8),
        el_line(30, 35, 40, 38.5, stroke=wash, sw=1.8),
    ]


def art_69_folded_blanket(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(15, 20, 34, 9, rx=4, fill=wash, stroke=ink, sw=2.0),
        el_rect(15, 29, 34, 9, rx=4, fill=bg, stroke=ink, sw=2.0),
        el_rect(15, 38, 34, 8, rx=4, fill=wash, stroke=ink, sw=2.0),
        el_line(24, 20, 24, 46, stroke=ink, sw=2.2),
        el_line(40, 20, 40, 46, stroke=ink, sw=2.2),
    ]


def art_70_ballpoint_pen(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_poly([(18, 46), (20, 40), (41, 19), (45, 23), (24, 44)], fill=bg, stroke=ink, sw=2.0),
        el_line(37, 15, 43, 21, stroke=mid, sw=2.2),
        el_path("M 26 47 L 30 50 L 42 38", fill="none", stroke=ink, sw=2.2),
    ]


def art_71_route_map(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(14, 17, 36, 30, rx=2, fill=bg, stroke=ink, sw=2.0),
        el_path("M 19 41 L 27 33 H 37 L 45 23", fill="none", stroke=ink, sw=2.2),
        el_circle(19, 41, 2.8, fill=ink),
        el_circle(27, 33, 2.5, fill=mid),
        el_circle(37, 33, 2.5, fill=mid),
        el_circle(45, 23, 3.0, fill=ink),
    ]


def art_72_velvet_seat(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(18, 16, 28, 22, rx=4, fill=bg, stroke=ink, sw=2.2),
        el_line(25, 16, 25, 38, stroke=wash, sw=1.6),
        el_line(32, 16, 32, 38, stroke=wash, sw=1.6),
        el_line(39, 16, 39, 38, stroke=wash, sw=1.6),
        el_rect(15, 36, 34, 7, rx=2, fill=ink),
        el_line(20, 43, 20, 49, stroke=ink, sw=2.4),
        el_line(44, 43, 44, 49, stroke=ink, sw=2.4),
    ]


def art_73_vending_machine(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(19, 14, 26, 35, rx=2, fill=bg, stroke=ink, sw=2.2),
        el_rect(22, 18, 14, 16, rx=1, fill=wash, stroke=ink, sw=1.5),
        el_line(22, 24, 36, 24, stroke=ink, sw=1.4),
        el_line(22, 30, 36, 30, stroke=ink, sw=1.4),
        el_rect(38, 22, 4, 8, fill=mid),
        el_rect(22, 39, 20, 5, rx=1, fill=ink),
    ]


def art_74_last_station_postcard(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(14, 19, 36, 26, rx=2, fill=bg, stroke=ink, sw=2.2),
        el_line(32, 22, 32, 42, stroke=wash, sw=1.4),
        el_line(18, 29, 28, 29, stroke=ink, sw=1.8),
        el_line(18, 35, 28, 35, stroke=mid, sw=1.6),
        el_rect(39, 23, 7, 7, rx=1, fill=ink),
        el_line(36, 37, 46, 37, stroke=mid, sw=1.6),
    ]


def art_75_night_platform(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_circle(21, 21, 4.0, fill=ink),
        star4(44, 19, 3.0, 1.2, fill=mid),
        # Vanishing platform canopy & horizon rails
        el_line(13, 39, 51, 39, stroke=ink, sw=2.2),
        el_line(32, 39, 14.7, 49, stroke=ink, sw=1.8),
        el_line(32, 39, 49.3, 49, stroke=ink, sw=1.8),
        el_rect(18, 28, 4, 11, fill=mid),
        el_rect(42, 28, 4, 11, fill=mid),
        el_line(14, 28, 50, 28, stroke=ink, sw=2.0),
    ]


def art_76_running_lights_window(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(14, 18, 36, 28, rx=4, fill=bg, stroke=ink, sw=2.2),
        # Three motion light streaks
        el_line(19, 26, 33, 26, stroke=ink, sw=2.4),
        el_line(25, 32, 43, 32, stroke=mid, sw=2.4),
        el_line(21, 38, 37, 38, stroke=wash, sw=2.4),
    ]


def art_77_carriage_corridor(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_rect(15, 16, 34, 32, rx=2, fill=bg, stroke=ink, sw=2.0),
        el_rect(25, 22, 14, 20, rx=1, fill=wash, stroke=ink, sw=1.8),
        el_line(15, 16, 25.4, 22, stroke=mid, sw=1.6),
        el_line(49, 16, 38.6, 22, stroke=mid, sw=1.6),
        el_line(15, 48, 25.4, 42, stroke=ink, sw=1.8),
        el_line(49, 48, 38.6, 42, stroke=ink, sw=1.8),
        el_rect(29, 17, 6, 3, rx=1, fill=ink),
    ]


def art_78_departure_bell(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_path("M 20 17.2 L 32 14 L 44 17.2", fill="none", stroke=ink, sw=2.2),
        el_path("M 21 39 L 23 23 A 9 9 0 0 1 41 23 L 43 39 Z", fill=bg, stroke=ink, sw=2.2),
        el_line(18, 39, 46, 39, stroke=ink, sw=2.4),
        el_circle(32, 44, 3.2, fill=ink),
        el_line(14, 28, 17, 26, stroke=mid, sw=1.8),
        el_line(50, 28, 47, 26, stroke=mid, sw=1.8),
    ]


def art_79_train_0017(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    return [
        el_path(
            "M 32 15.5 A 16.5 16.5 0 1 1 31.9 15.5 Z M 32 19.5 A 12.5 12.5 0 1 0 32.1 19.5 Z",
            fill=ink, evenodd=True,
        ),
        el_line(32, 22, 32, 32, stroke=ink, sw=2.4),
        el_line(32, 32, 41, 35, stroke=ink, sw=2.0),
        el_circle(32, 32, 2.2, fill=ink),
        el_line(17, 48, 47, 48, stroke=ink, sw=2.0),
    ]


def art_80_readers_only_carriage(inverted: bool = False, **_) -> list[str]:
    ink, mid, wash, bg = _pal(inverted)
    # Độc bản (#80): Front locomotive carriage silhouette carved in crisp white inside obsidian plate
    return [
        el_rect(17, 17, 30, 25, rx=5, fill=bg, stroke=ink, sw=2.2),
        # Illuminated front arched window & open book badge
        el_rect(22, 21, 20, 9, rx=2, fill=ink),
        el_circle(23, 35, 2.5, fill=ink),
        el_circle(41, 35, 2.5, fill=ink),
        el_rect(28, 34, 8, 3.5, rx=1, fill=mid),
        # Rails receding cleanly
        el_line(14, 43, 50, 43, stroke=ink, sw=2.0),
        el_line(24, 43, 19, 50, stroke=ink, sw=2.2),
        el_line(40, 43, 45, 50, stroke=ink, sw=2.2),
        el_line(21, 47, 43, 47, stroke=mid, sw=1.6),
    ]


BADGES_NIGHT_TRAIN = [
    (61, "train_001_paper_ticket",          "Vé tàu giấy",             "Thường",  "desk_small",          art_61_paper_ticket),
    (62, "train_002_carriage_window",       "Ô cửa toa tàu",           "Thường",  "window_overlay",      art_62_carriage_window),
    (63, "train_003_reading_lamp",          "Đèn đọc trên toa",        "Thường",  "desk_surface",        art_63_reading_lamp),
    (64, "train_004_neck_pillow",           "Gối cổ",                  "Thường",  "room_furniture",      art_64_neck_pillow),
    (65, "train_005_paper_cup",             "Cốc giấy",                "Thường",  "desk_surface",        art_65_paper_cup),
    (66, "train_006_small_suitcase",        "Va-li nhỏ",               "Thường",  "floor_small",         art_66_small_suitcase),
    (67, "train_007_station_clock",         "Đồng hồ nhà ga",          "Thường",  "wall_small",          art_67_station_clock),
    (68, "train_008_luggage_tag",           "Thẻ hành lý",             "Thường",  "desk_small",          art_68_luggage_tag),
    (69, "train_009_folded_blanket",        "Chăn mỏng gấp gọn",       "Thường",  "room_furniture",      art_69_folded_blanket),
    (70, "train_010_ballpoint_pen",         "Bút bi xanh",             "Thường",  "desk_surface",        art_70_ballpoint_pen),
    (71, "train_011_route_map",             "Bản đồ tuyến tàu",        "Tinh",    "wall_large",          art_71_route_map),
    (72, "train_012_velvet_seat",           "Ghế nhung toa cũ",        "Tinh",    "room_furniture",      art_72_velvet_seat),
    (73, "train_013_vending_machine",       "Máy bán nước",            "Tinh",    "wall_small",          art_73_vending_machine),
    (74, "train_014_last_station_postcard", "Bưu thiếp ga cuối",       "Tinh",    "wall_small",          art_74_last_station_postcard),
    (75, "train_015_night_platform",        "Sân ga lúc khuya",        "Tinh",    "background_overlay",  art_75_night_platform),
    (76, "train_016_running_lights_window", "Dải đèn ngoài cửa sổ",    "Hiếm",    "window_overlay",      art_76_running_lights_window),
    (77, "train_017_carriage_corridor",     "Hành lang giữa hai toa",  "Hiếm",    "background_overlay",  art_77_carriage_corridor),
    (78, "train_018_departure_bell",        "Chuông giờ khởi hành",    "Hiếm",    "wall_small",          art_78_departure_bell),
    (79, "train_019_train_0017",            "Chuyến tàu 00:17",        "Di sản",  "background_overlay",  art_79_train_0017),
    (80, "train_020_readers_only_carriage", "Toa tàu dành cho người đọc","Độc bản","room_furniture_large",art_80_readers_only_carriage),
]
