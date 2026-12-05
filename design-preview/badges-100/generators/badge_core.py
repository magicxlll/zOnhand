# SPDX-License-Identifier: Apache-2.0
"""Core SVG composer & E-Ink 4-tone monochrome frame system for 100 zOnhand badges.

Designed per:
- logo-design-skill: pure geometric primitives, clean 0/15/30/45/60/75/90 deg angles,
  optical centering, evenodd cutouts, zero <text>/<filter>/<gradient>/<raster>, <=2 decimals.
- zOnhand-FW-SPEC.md §3.5 & §7.5: 64x64 viewBox, 2bpp E-Ink palette, readable at 48px.
"""
from __future__ import annotations

import math

INK = "#000000"      # 2bpp level 0: Deep obsidian ink
CHARCOAL = "#555555" # 2bpp level 1: Engraved mid-dark tone
WASH = "#AAAAAA"     # 2bpp level 2: Archival hatch / soft wash
PAPER = "#FFFFFF"    # 2bpp level 3: Paper / negative space

RARITIES = ("Thường", "Tinh", "Hiếm", "Di sản", "Độc bản")

THEMES = [
    ("theme_morning_desk", "Bàn đọc buổi sớm", "01"),
    ("theme_rain_library", "Thư viện mưa", "02"),
    ("theme_old_bookshop", "Tiệm sách cũ", "03"),
    ("theme_night_train", "Chuyến tàu đêm", "04"),
    ("theme_between_pages_garden", "Khu vườn giữa trang", "05"),
]


def fmt(v: float) -> str:
    r = round(float(v), 2)
    if abs(r - round(r)) < 1e-6:
        return str(int(round(r)))
    s = f"{r:.2f}".rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


def el_path(d: str, fill: str = "none", stroke: str | None = None,
            sw: float = 2.0, cap: str = "round", join: str = "round",
            evenodd: bool = False, dash: str | None = None) -> str:
    attrs = [f'd="{d}"', f'fill="{fill}"']
    if evenodd:
        attrs.append('fill-rule="evenodd"')
    if stroke and stroke != "none":
        attrs.append(f'stroke="{stroke}"')
        attrs.append(f'stroke-width="{fmt(sw)}"')
        attrs.append(f'stroke-linecap="{cap}"')
        attrs.append(f'stroke-linejoin="{join}"')
        if dash:
            attrs.append(f'stroke-dasharray="{dash}"')
    return "  <path " + " ".join(attrs) + "/>"


def el_rect(x: float, y: float, w: float, h: float, rx: float = 0,
            fill: str = "none", stroke: str | None = None, sw: float = 2.0,
            dash: str | None = None) -> str:
    attrs = [f'x="{fmt(x)}"', f'y="{fmt(y)}"', f'width="{fmt(w)}"', f'height="{fmt(h)}"']
    if rx > 0:
        attrs.append(f'rx="{fmt(rx)}"')
    attrs.append(f'fill="{fill}"')
    if stroke and stroke != "none":
        attrs.append(f'stroke="{stroke}" stroke-width="{fmt(sw)}" stroke-linejoin="round"')
        if dash:
            attrs.append(f'stroke-dasharray="{dash}"')
    return "  <rect " + " ".join(attrs) + "/>"


def el_circle(cx: float, cy: float, r: float,
              fill: str = "none", stroke: str | None = None, sw: float = 2.0,
              dash: str | None = None) -> str:
    attrs = [f'cx="{fmt(cx)}"', f'cy="{fmt(cy)}"', f'r="{fmt(r)}"', f'fill="{fill}"']
    if stroke and stroke != "none":
        attrs.append(f'stroke="{stroke}" stroke-width="{fmt(sw)}"')
        if dash:
            attrs.append(f'stroke-dasharray="{dash}"')
    return "  <circle " + " ".join(attrs) + "/>"


def el_ellipse(cx: float, cy: float, rx: float, ry: float,
               fill: str = "none", stroke: str | None = None, sw: float = 2.0) -> str:
    attrs = [f'cx="{fmt(cx)}"', f'cy="{fmt(cy)}"', f'rx="{fmt(rx)}"', f'ry="{fmt(ry)}"', f'fill="{fill}"']
    if stroke and stroke != "none":
        attrs.append(f'stroke="{stroke}" stroke-width="{fmt(sw)}"')
    return "  <ellipse " + " ".join(attrs) + "/>"


def el_line(x1: float, y1: float, x2: float, y2: float,
            stroke: str = INK, sw: float = 2.0, cap: str = "round",
            dash: str | None = None) -> str:
    attrs = [
        f'x1="{fmt(x1)}"', f'y1="{fmt(y1)}"', f'x2="{fmt(x2)}"', f'y2="{fmt(y2)}"',
        f'stroke="{stroke}"', f'stroke-width="{fmt(sw)}"', f'stroke-linecap="{cap}"',
    ]
    if dash:
        attrs.append(f'stroke-dasharray="{dash}"')
    return "  <line " + " ".join(attrs) + "/>"


def el_poly(pts: list[tuple[float, float]], closed: bool = True,
            fill: str = "none", stroke: str | None = None, sw: float = 2.0,
            cap: str = "round", join: str = "round") -> str:
    tag = "polygon" if closed else "polyline"
    pstr = " ".join(f"{fmt(x)},{fmt(y)}" for x, y in pts)
    attrs = [f'points="{pstr}"', f'fill="{fill}"']
    if stroke and stroke != "none":
        attrs.append(f'stroke="{stroke}" stroke-width="{fmt(sw)}" stroke-linecap="{cap}" stroke-linejoin="{join}"')
    return f"  <{tag} " + " ".join(attrs) + "/>"


def diag_hatch_box(x: float, y: float, w: float, h: float, step: float = 4.0,
                   stroke: str = WASH, sw: float = 1.4) -> list[str]:
    """Generate clean 45-degree hatch lines clipped precisely inside axis-aligned rect."""
    lines: list[str] = []
    # x + y = c from x+y to x+w+y+h
    c_start = x + y + step * 0.75
    c_end = x + w + y + h - step * 0.5
    c = c_start
    while c <= c_end:
        pts: list[tuple[float, float]] = []
        # Intersect x + y = c with rect [x, x+w] x [y, y+h]
        cand = [
            (x, c - x),
            (x + w, c - (x + w)),
            (c - y, y),
            (c - (y + h), y + h),
        ]
        for px, py in cand:
            if x - 1e-4 <= px <= x + w + 1e-4 and y - 1e-4 <= py <= y + h + 1e-4:
                if not any(abs(px - ox) < 1e-3 and abs(py - oy) < 1e-3 for ox, oy in pts):
                    pts.append((px, py))
        if len(pts) >= 2:
            p0, p1 = pts[0], pts[1]
            if math.hypot(p1[0] - p0[0], p1[1] - p0[1]) >= 2.6:
                lines.append(el_line(p0[0], p0[1], p1[0], p1[1], stroke=stroke, sw=sw))
        c += step
    return lines


def diamond(cx: float, cy: float, r: float, fill: str = INK,
            stroke: str | None = None, sw: float = 1.4) -> str:
    return el_poly([(cx, cy - r), (cx + r, cy), (cx, cy + r), (cx - r, cy)],
                   closed=True, fill=fill, stroke=stroke, sw=sw)


def star4(cx: float, cy: float, ro: float, ri: float, fill: str = INK) -> str:
    pts: list[tuple[float, float]] = []
    for k in range(8):
        ang = math.radians(k * 45.0 - 90.0)
        rad = ro if k % 2 == 0 else ri
        pts.append((cx + rad * math.cos(ang), cy + rad * math.sin(ang)))
    return el_poly(pts, closed=True, fill=fill)


def circle_ring_evenodd(cx: float, cy: float, r_out: float, r_in: float,
                        fill: str = INK) -> str:
    d = (
        f"M {fmt(cx)} {fmt(cy - r_out)} "
        f"A {fmt(r_out)} {fmt(r_out)} 0 1 1 {fmt(cx - 0.01)} {fmt(cy - r_out)} Z "
        f"M {fmt(cx)} {fmt(cy - r_in)} "
        f"A {fmt(r_in)} {fmt(r_in)} 0 1 0 {fmt(cx + 0.01)} {fmt(cy - r_in)} Z"
    )
    return el_path(d, fill=fill, evenodd=True)


def rect_frame_evenodd(x: float, y: float, w: float, h: float, border: float,
                       fill: str = INK) -> str:
    ix, iy, iw, ih = x + border, y + border, w - 2 * border, h - 2 * border
    d = (
        f"M {fmt(x)} {fmt(y)} H {fmt(x + w)} V {fmt(y + h)} H {fmt(x)} Z "
        f"M {fmt(ix)} {fmt(iy)} V {fmt(iy + ih)} H {fmt(ix + iw)} V {fmt(iy)} Z"
    )
    return el_path(d, fill=fill, evenodd=True)


def open_book_base(cx: float = 32.0, cy: float = 36.0, w: float = 32.0, h: float = 16.0,
                   stroke: str = INK, page_fill: str = PAPER, sw: float = 2.0) -> list[str]:
    hw = w / 2.0
    hh = h / 2.0
    spine_drop = 2.5
    return [
        el_path(
            f"M {fmt(cx - hw)} {fmt(cy - hh)} L {fmt(cx)} {fmt(cy - hh + spine_drop)} "
            f"L {fmt(cx + hw)} {fmt(cy - hh)} V {fmt(cy + hh)} "
            f"L {fmt(cx)} {fmt(cy + hh + spine_drop)} L {fmt(cx - hw)} {fmt(cy + hh)} Z",
            fill=page_fill, stroke=stroke, sw=sw,
        ),
        el_line(cx, cy - hh + spine_drop, cx, cy + hh + spine_drop, stroke=stroke, sw=max(1.4, sw - 0.3)),
    ]


def build_rarity_frame(rarity: str) -> tuple[list[str], list[str], bool]:
    """Return (bg_elements, fg_elements, is_inverted_dark_seal)."""
    bg: list[str] = []
    fg: list[str] = []

    if rarity == "Thường":
        # Common (R0): Crisp rounded paper stamp + wash inner tick
        bg.append(el_rect(4, 4, 56, 56, rx=10, fill=PAPER, stroke=CHARCOAL, sw=1.8))
        bg.append(el_line(9, 13, 13, 9, stroke=WASH, sw=1.4))
        bg.append(el_line(51, 55, 55, 51, stroke=WASH, sw=1.4))
        return bg, fg, False

    if rarity == "Tinh":
        # Fine (R1): Crisp chamfered octagonal ticket seal + inner hairline + side pips
        bg.append(el_path(
            "M 13 4 H 51 L 60 13 V 51 L 51 60 H 13 L 4 51 V 13 Z",
            fill=PAPER, stroke=INK, sw=2.0,
        ))
        bg.append(el_path(
            "M 15 7.5 H 49 L 56.5 15 V 49 L 49 56.5 H 15 L 7.5 49 V 15 Z",
            fill="none", stroke=WASH, sw=1.2,
        ))
        fg.append(el_circle(11, 11, 1.5, fill=CHARCOAL))
        fg.append(el_circle(53, 53, 1.5, fill=CHARCOAL))
        return bg, fg, False

    if rarity == "Hiếm":
        # Rare (R2): Archival crest medallion (outer 2px ring + inner hatch band + 4 cardinal ticks)
        bg.append(el_circle(32, 32, 28.5, fill=PAPER, stroke=INK, sw=2.2))
        bg.append(el_circle(32, 32, 24.5, fill="none", stroke=CHARCOAL, sw=1.2, dash="3 2"))
        fg.append(diamond(32, 3.5, 2.2, fill=INK))
        fg.append(diamond(32, 60.5, 2.2, fill=INK))
        fg.append(el_line(3.5, 32, 7.5, 32, stroke=INK, sw=1.8))
        fg.append(el_line(56.5, 32, 60.5, 32, stroke=INK, sw=1.8))
        return bg, fg, False

    if rarity == "Di sản":
        # Heirloom (R3): Museum Ex-Libris double bookplate + corner rosettes + crown arch
        bg.append(el_rect(3.5, 3.5, 57, 57, rx=5, fill=PAPER, stroke=INK, sw=2.4))
        bg.append(el_rect(7.5, 7.5, 49, 49, rx=2, fill="none", stroke=CHARCOAL, sw=1.2))
        for cx, cy in ((8, 8), (56, 8), (8, 56), (56, 56)):
            fg.append(diamond(cx, cy, 3.0, fill=INK))
        # Subtle archival registration dots mid-top & mid-bottom
        fg.append(el_rect(26, 3, 12, 3.5, rx=1, fill=INK))
        fg.append(el_rect(26, 57.5, 12, 3.5, rx=1, fill=INK))
        return bg, fg, False

    # Unique (R4 "Độc bản"): Full obsidian grand plate (>= 0.8 canvas -> SVG audit on-tile!)
    # White carved negative-space inner frame & corner colophons
    bg.append(el_rect(2.5, 2.5, 59, 59, rx=11, fill=INK, stroke=INK, sw=1.5))
    bg.append(el_rect(6.0, 6.0, 52, 52, rx=8, fill="none", stroke=PAPER, sw=1.4))
    bg.append(el_rect(9.0, 9.0, 46, 46, rx=6, fill="none", stroke=WASH, sw=1.0, dash="2.5 2.5"))
    for cx, cy in ((10, 10), (54, 10), (10, 54), (54, 54)):
        fg.append(diamond(cx, cy, 2.0, fill=PAPER))
    return bg, fg, True


def render_badge_svg(badge_id: str, title: str, theme_id: str, rarity: str,
                     art_fn) -> str:
    """Compose a production-grade 64x64 monochrome SVG badge."""
    bg_elems, fg_elems, inverted = build_rarity_frame(rarity)
    art_elems = art_fn(inverted=inverted, rarity=rarity)
    lines = [
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64" role="img" aria-labelledby="t-{badge_id}">',
        f'  <title id="t-{badge_id}">{title} ({rarity})</title>',
        '  <g id="frame-back">',
        *bg_elems,
        '  </g>',
        f'  <g id="emblem-{badge_id}">',
        *art_elems,
        '  </g>',
        '  <g id="frame-accents">',
        *fg_elems,
        '  </g>',
        '</svg>',
        "",
    ]
    return "\n".join(lines)
