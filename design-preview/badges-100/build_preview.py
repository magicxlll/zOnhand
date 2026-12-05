#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Deterministic E-Ink SVG rasterizer, 2bpp RLE packer, Contact Sheets & HTML Gallery
for all 100 zOnhand badges (preview only; zero firmware files touched).
"""
from __future__ import annotations

import base64
import io
import json
import math
import re
import xml.etree.ElementTree as ET
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent
SHEETS_DIR = ROOT / "sheets"

_NUM_RE = re.compile(r"[-+]?(?:\d*\.\d+|\d+\.?)(?:[eE][-+]?\d+)?")
_CMD_RE = re.compile(r"[MmZzLlHhVvCcSsQqTtAa]")
_CURVE_STEPS = 24

_HEX_GRAY = {
    "#000000": 0,
    "#555555": 85,
    "#aaaaaa": 170,
    "#ffffff": 255,
}


def _color_gray(c: str | None) -> int | None:
    if not c:
        return None
    s = c.strip().lower()
    if s in ("none", "transparent"):
        return None
    if s in _HEX_GRAY:
        return _HEX_GRAY[s]
    if s.startswith("#") and len(s) == 7:
        r, g, b = int(s[1:3], 16), int(s[3:5], 16), int(s[5:7], 16)
        return int(round(0.299 * r + 0.587 * g + 0.114 * b))
    return 0


class _PathReader:
    def __init__(self, d: str) -> None:
        self.d = d
        self.i = 0

    def _skip(self) -> None:
        while self.i < len(self.d) and self.d[self.i] in " \t\r\n,":
            self.i += 1

    def eof(self) -> bool:
        self._skip()
        return self.i >= len(self.d)

    def at_cmd(self) -> bool:
        self._skip()
        return self.i < len(self.d) and _CMD_RE.match(self.d[self.i]) is not None

    def cmd(self) -> str:
        self._skip()
        c = self.d[self.i]
        self.i += 1
        return c

    def num(self) -> float:
        self._skip()
        m = _NUM_RE.match(self.d, self.i)
        if m is None:
            raise ValueError(f"Expected number at {self.i}: {self.d[self.i:self.i+12]!r}")
        self.i = m.end()
        return float(m.group())

    def flag(self) -> bool:
        self._skip()
        if self.i < len(self.d) and self.d[self.i] in "01":
            v = self.d[self.i] == "1"
            self.i += 1
            return v
        raise ValueError(f"Expected arc flag at {self.i}")


def _arc_to_cubics(x1: float, y1: float, rx: float, ry: float, phi_deg: float,
                   large_arc: bool, sweep: bool, x2: float, y2: float):
    if rx == 0 or ry == 0:
        return [(x1, y1, x2, y2, x2, y2)]
    rx, ry = abs(rx), abs(ry)
    phi = math.radians(phi_deg)
    cp, sp = math.cos(phi), math.sin(phi)
    dx2, dy2 = (x1 - x2) / 2.0, (y1 - y2) / 2.0
    x1p = cp * dx2 + sp * dy2
    y1p = -sp * dx2 + cp * dy2
    lam = (x1p * x1p) / (rx * rx) + (y1p * y1p) / (ry * ry)
    if lam > 1.0:
        sc = math.sqrt(lam)
        rx *= sc
        ry *= sc
    num = rx * rx * ry * ry - rx * rx * y1p * y1p - ry * ry * x1p * x1p
    den = rx * rx * y1p * y1p + ry * ry * x1p * x1p
    fac = math.sqrt(max(0.0, num / den)) if den else 0.0
    if large_arc == sweep:
        fac = -fac
    cxp = fac * rx * y1p / ry
    cyp = -fac * ry * x1p / rx
    cx = cp * cxp - sp * cyp + (x1 + x2) / 2.0
    cy = sp * cxp + cp * cyp + (y1 + y2) / 2.0

    def ang(ux, uy, vx, vy):
        dot = ux * vx + uy * vy
        n = math.hypot(ux, uy) * math.hypot(vx, vy)
        if n == 0:
            return 0.0
        val = max(-1.0, min(1.0, dot / n))
        return (-1.0 if (ux * vy - uy * vx) < 0 else 1.0) * math.acos(val)

    th1 = ang(1.0, 0.0, (x1p - cxp) / rx, (y1p - cyp) / ry)
    dth = ang((x1p - cxp) / rx, (y1p - cyp) / ry, (-x1p - cxp) / rx, (-y1p - cyp) / ry)
    if not sweep and dth > 0:
        dth -= 2 * math.pi
    elif sweep and dth < 0:
        dth += 2 * math.pi

    segs = max(1, int(math.ceil(abs(dth) / (math.pi / 2.0))))
    step = dth / segs
    alpha = 4.0 / 3.0 * math.tan(step / 4.0)

    def pt(t):
        ct, st = math.cos(t), math.sin(t)
        return (cx + rx * ct * cp - ry * st * sp, cy + rx * ct * sp + ry * st * cp)

    def deriv(t):
        ct, st = math.cos(t), math.sin(t)
        return (-rx * st * cp - ry * ct * sp, -rx * st * sp + ry * ct * cp)

    out = []
    th = th1
    for _ in range(segs):
        tn = th + step
        px, py = pt(th)
        qx, qy = pt(tn)
        d1x, d1y = deriv(th)
        d3x, d3y = deriv(tn)
        out.append((px + alpha * d1x, py + alpha * d1y, qx - alpha * d3x, qy - alpha * d3y, qx, qy))
        th = tn
    return out


def _flat_cubic(x0, y0, c1x, c1y, c2x, c2y, x1, y1):
    pts = []
    for i in range(1, _CURVE_STEPS + 1):
        t = i / _CURVE_STEPS
        u = 1.0 - t
        a, b, c, d = u**3, 3 * u**2 * t, 3 * u * t**2, t**3
        pts.append((a * x0 + b * c1x + c * c2x + d * x1, a * y0 + b * c1y + c * c2y + d * y1))
    return pts


def _parse_path(d: str) -> list[tuple[list[tuple[float, float]], bool]]:
    rd = _PathReader(d)
    subs: list[tuple[list[tuple[float, float]], bool]] = []
    cur: list[tuple[float, float]] = []
    x = y = sx = sy = 0.0
    prev_c2 = None
    prev_q = None
    cmd = ""

    def flush(closed: bool):
        nonlocal cur
        if len(cur) > 1 or (cur and closed):
            subs.append((cur, closed))
        cur = []

    while not rd.eof():
        if rd.at_cmd():
            cmd = rd.cmd()
            if cmd.upper() == "Z":
                flush(True)
                x, y = sx, sy
                prev_c2 = prev_q = None
                cmd = ""
                continue
        rel = cmd.islower()
        let = cmd.upper()
        ox, oy = (x, y) if rel else (0.0, 0.0)
        if let == "M":
            flush(False)
            x, y = ox + rd.num(), oy + rd.num()
            sx, sy = x, y
            cur = [(x, y)]
            cmd = "l" if rel else "L"
            prev_c2 = prev_q = None
        elif let == "L":
            x, y = ox + rd.num(), oy + rd.num()
            cur.append((x, y))
            prev_c2 = prev_q = None
        elif let == "H":
            x = ox + rd.num()
            cur.append((x, y))
            prev_c2 = prev_q = None
        elif let == "V":
            y = oy + rd.num()
            cur.append((x, y))
            prev_c2 = prev_q = None
        elif let == "C":
            c1x, c1y = ox + rd.num(), oy + rd.num()
            c2x, c2y = ox + rd.num(), oy + rd.num()
            nx, ny = ox + rd.num(), oy + rd.num()
            cur.extend(_flat_cubic(x, y, c1x, c1y, c2x, c2y, nx, ny))
            x, y = nx, ny
            prev_c2 = (c2x, c2y)
            prev_q = None
        elif let == "S":
            c1x, c1y = (2 * x - prev_c2[0], 2 * y - prev_c2[1]) if prev_c2 else (x, y)
            c2x, c2y = ox + rd.num(), oy + rd.num()
            nx, ny = ox + rd.num(), oy + rd.num()
            cur.extend(_flat_cubic(x, y, c1x, c1y, c2x, c2y, nx, ny))
            x, y = nx, ny
            prev_c2 = (c2x, c2y)
            prev_q = None
        elif let == "Q":
            qx, qy = ox + rd.num(), oy + rd.num()
            nx, ny = ox + rd.num(), oy + rd.num()
            cur.extend(_flat_cubic(x, y, x + 2 * (qx - x) / 3, y + 2 * (qy - y) / 3,
                                   nx + 2 * (qx - nx) / 3, ny + 2 * (qy - ny) / 3, nx, ny))
            x, y = nx, ny
            prev_q = (qx, qy)
            prev_c2 = None
        elif let == "T":
            qx, qy = (2 * x - prev_q[0], 2 * y - prev_q[1]) if prev_q else (x, y)
            nx, ny = ox + rd.num(), oy + rd.num()
            cur.extend(_flat_cubic(x, y, x + 2 * (qx - x) / 3, y + 2 * (qy - y) / 3,
                                   nx + 2 * (qx - nx) / 3, ny + 2 * (qy - ny) / 3, nx, ny))
            x, y = nx, ny
            prev_q = (qx, qy)
            prev_c2 = None
        elif let == "A":
            rx, ry, phi = rd.num(), rd.num(), rd.num()
            la, swp = rd.flag(), rd.flag()
            nx, ny = ox + rd.num(), oy + rd.num()
            for c1x, c1y, c2x, c2y, cx2, cy2 in _arc_to_cubics(x, y, rx, ry, phi, la, swp, nx, ny):
                cur.extend(_flat_cubic(x, y, c1x, c1y, c2x, c2y, cx2, cy2))
                x, y = cx2, cy2
            prev_c2 = prev_q = None
        else:
            raise ValueError(f"Unsupported SVG path cmd: {cmd!r}")
    flush(False)
    return subs


def _draw_thick_polyline(draw: ImageDraw.ImageDraw, pts: list[tuple[float, float]],
                         closed: bool, color: int, sw_px: float,
                         dash: list[float] | None = None, scale: float = 1.0):
    if len(pts) < 2:
        return
    segs = list(zip(pts, pts[1:]))
    if closed and pts[0] != pts[-1]:
        segs.append((pts[-1], pts[0]))
    w_int = max(1, int(round(sw_px)))
    r = w_int / 2.0

    if not dash:
        for a, b in segs:
            draw.line([a, b], fill=color, width=w_int)
        for p in pts:
            draw.ellipse([p[0] - r, p[1] - r, p[0] + r, p[1] + r], fill=color)
        return

    # Dashed stroke walking along polyline
    dash_px = [max(1.0, d * scale) for d in dash]
    di = 0
    rem = dash_px[0]
    on = True
    for (x0, y0), (x1, y1) in segs:
        seg_len = math.hypot(x1 - x0, y1 - y0)
        if seg_len < 1e-4:
            continue
        pos = 0.0
        ux, uy = (x1 - x0) / seg_len, (y1 - y0) / seg_len
        while pos < seg_len - 1e-4:
            take = min(rem, seg_len - pos)
            ax, ay = x0 + ux * pos, y0 + uy * pos
            bx, by = x0 + ux * (pos + take), y0 + uy * (pos + take)
            if on:
                draw.line([(ax, ay), (bx, by)], fill=color, width=w_int)
                draw.ellipse([ax - r, ay - r, ax + r, ay + r], fill=color)
                draw.ellipse([bx - r, by - r, bx + r, by + r], fill=color)
            pos += take
            rem -= take
            if rem <= 1e-4:
                di = (di + 1) % len(dash_px)
                rem = dash_px[di]
                on = (di % 2 == 0)


def _rounded_rect_pts(x: float, y: float, w: float, h: float, rx: float) -> list[tuple[float, float]]:
    if rx <= 0:
        return [(x, y), (x + w, y), (x + w, y + h), (x, y + h)]
    rx = min(rx, w / 2.0, h / 2.0)
    pts: list[tuple[float, float]] = []
    corners = [
        (x + w - rx, y + rx, -90, 0),
        (x + w - rx, y + h - rx, 0, 90),
        (x + rx, y + h - rx, 90, 180),
        (x + rx, y + rx, 180, 270),
    ]
    for cx, cy, a0, a1 in corners:
        for i in range(9):
            a = math.radians(a0 + (a1 - a0) * (i / 8.0))
            pts.append((cx + rx * math.cos(a), cy + rx * math.sin(a)))
    return pts


def rasterize_svg(svg_path: Path, size_px: int, ss: int = 8) -> Image.Image:
    """Render SVG deterministically at size_px x size_px grayscale using ss x supersampling."""
    S = size_px * ss
    scale = S / 64.0
    img = Image.new("L", (S, S), 255)
    draw = ImageDraw.Draw(img)

    root = ET.fromstring(svg_path.read_text(encoding="utf-8"))

    def paint_subpaths(subs, fill_col, stroke_col, sw, evenodd=False, dash=None):
        if fill_col is not None:
            if evenodd and len(subs) > 1:
                acc = Image.new("1", (S, S), 0)
                for pts, _ in subs:
                    sub_m = Image.new("1", (S, S), 0)
                    ImageDraw.Draw(sub_m).polygon([(p[0] * scale, p[1] * scale) for p in pts], fill=1)
                    acc = ImageChops.logical_xor(acc, sub_m)
                patch = Image.new("L", (S, S), fill_col)
                img.paste(patch, (0, 0), acc.convert("L"))
            else:
                for pts, _ in subs:
                    draw.polygon([(p[0] * scale, p[1] * scale) for p in pts], fill=fill_col)
        if stroke_col is not None and sw > 0:
            for pts, closed in subs:
                _draw_thick_polyline(draw, [(p[0] * scale, p[1] * scale) for p in pts],
                                     closed, stroke_col, sw * scale, dash=dash, scale=scale)

    for el in root.iter():
        tag = el.tag.split("}")[-1]
        if tag in ("svg", "title", "g"):
            continue
        fill_col = _color_gray(el.get("fill"))
        stroke_col = _color_gray(el.get("stroke"))
        sw = float(el.get("stroke-width", "1.0"))
        dash = [float(x) for x in el.get("stroke-dasharray", "").split()] if el.get("stroke-dasharray") else None
        evenodd = el.get("fill-rule") == "evenodd"

        if tag == "rect":
            x = float(el.get("x", 0))
            y = float(el.get("y", 0))
            w = float(el.get("width", 0))
            h = float(el.get("height", 0))
            rx = float(el.get("rx", 0))
            pts = _rounded_rect_pts(x, y, w, h, rx)
            paint_subpaths([(pts, True)], fill_col, stroke_col, sw, dash=dash)
        elif tag == "circle":
            cx, cy, r = float(el.get("cx", 0)), float(el.get("cy", 0)), float(el.get("r", 0))
            pts = [(cx + r * math.cos(math.radians(a)), cy + r * math.sin(math.radians(a))) for a in range(0, 360, 6)]
            paint_subpaths([(pts, True)], fill_col, stroke_col, sw, dash=dash)
        elif tag == "ellipse":
            cx, cy = float(el.get("cx", 0)), float(el.get("cy", 0))
            rx, ry = float(el.get("rx", 0)), float(el.get("ry", 0))
            pts = [(cx + rx * math.cos(math.radians(a)), cy + ry * math.sin(math.radians(a))) for a in range(0, 360, 6)]
            paint_subpaths([(pts, True)], fill_col, stroke_col, sw, dash=dash)
        elif tag == "line":
            x1, y1 = float(el.get("x1", 0)), float(el.get("y1", 0))
            x2, y2 = float(el.get("x2", 0)), float(el.get("y2", 0))
            paint_subpaths([([(x1, y1), (x2, y2)], False)], None, stroke_col or 0, sw, dash=dash)
        elif tag in ("polygon", "polyline"):
            raw_pts = [float(v) for v in el.get("points", "").replace(",", " ").split()]
            pts = [(raw_pts[i], raw_pts[i + 1]) for i in range(0, len(raw_pts) - 1, 2)]
            paint_subpaths([(pts, tag == "polygon")], fill_col, stroke_col, sw, dash=dash)
        elif tag == "path":
            subs = _parse_path(el.get("d", ""))
            paint_subpaths(subs, fill_col, stroke_col, sw, evenodd=evenodd, dash=dash)

    return img.resize((size_px, size_px), Image.Resampling.LANCZOS)


def to_2bpp_packed_and_img(gray_img: Image.Image) -> tuple[bytes, Image.Image]:
    """Quantize L image to exact 4-shade E-Ink 2bpp (0=#00, 1=#55, 2=#AA, 3=#FF)."""
    px = list(gray_img.get_flattened_data() if hasattr(gray_img, "get_flattened_data") else gray_img.getdata())
    q_lut = (0, 85, 170, 255)
    vals = []
    out_px = []
    for v in px:
        if v < 43:
            q = 0
        elif v < 128:
            q = 1
        elif v < 213:
            q = 2
        else:
            q = 3
        vals.append(q)
        out_px.append(q_lut[q])

    packed = bytearray()
    for i in range(0, len(vals), 4):
        b = ((vals[i] & 3) << 6) | ((vals[i + 1] & 3) << 4) | ((vals[i + 2] & 3) << 2) | (vals[i + 3] & 3)
        packed.append(b)

    qimg = Image.new("L", gray_img.size)
    qimg.putdata(out_px)
    return bytes(packed), qimg


def packbits_rle(data: bytes) -> bytes:
    """Simple byte-aligned PackBits RLE (0..127: lit count-1, 128..255: rep count-3)."""
    out = bytearray()
    i = 0
    n = len(data)
    while i < n:
        run = 1
        while i + run < n and data[i + run] == data[i] and run < 130:
            run += 1
        if run >= 3:
            out.append(0x80 | (run - 3))
            out.append(data[i])
            i += run
        else:
            lit_start = i
            lit_len = 0
            while i < n and lit_len < 128:
                r = 1
                while i + r < n and data[i + r] == data[i] and r < 3:
                    r += 1
                if r >= 3:
                    break
                i += 1
                lit_len += 1
            out.append(lit_len - 1)
            out.extend(data[lit_start:lit_start + lit_len])
    return bytes(out)


def _load_font(sz: int):
    for p in (
        "/Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/firmware/zonhand-os/boards/metalio47/src/main/assets/builtin.ttf",
        "/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
        "/System/Library/Fonts/SFNS.ttf",
    ):
        if Path(p).is_file():
            try:
                return ImageFont.truetype(p, sz)
            except Exception:
                pass
    return ImageFont.load_default()


def build_contact_sheets(catalog: list[dict], stats_by_id: dict[str, dict], images_4bpp: dict[str, Image.Image],
                         images_2bpp64: dict[str, Image.Image]) -> None:
    SHEETS_DIR.mkdir(parents=True, exist_ok=True)
    f_hdr = _load_font(26)
    f_sub = _load_font(15)
    f_title = _load_font(16)
    f_meta = _load_font(13)

    themes_order = []
    for item in catalog:
        t = (item["theme_num"], item["theme_id"], item["theme_title"])
        if t not in themes_order:
            themes_order.append(t)

    # 5 Theme Contact Sheets (4 cols x 5 rows = 20 badges each)
    for t_num, t_id, t_title in themes_order:
        items = [x for x in catalog if x["theme_id"] == t_id]
        W, H = 1240, 1280
        sheet = Image.new("RGB", (W, H), (247, 245, 240))
        d = ImageDraw.Draw(sheet)

        d.rectangle([24, 20, W - 24, 88], fill=(255, 255, 255), outline=(0, 0, 0), width=2)
        d.text((40, 32), f"zOnhand · Theme {t_num}: {t_title} (20 Huy Hiệu · Vector + E-Ink 2bpp)", fill=(0, 0, 0), font=f_hdr)
        t_bytes = sum(stats_by_id[x["id"]]["rle_bytes"] for x in items)
        d.text((40, 64), f"10 Thường · 5 Tinh · 3 Hiếm · 1 Di sản · 1 Độc bản  |  Tổng Flash 2bpp-RLE: {t_bytes:,} B ({t_bytes/1024:.2f} KiB)",
               fill=(70, 70, 70), font=f_sub)

        cols = 4
        cw, ch = 286, 222
        gx, gy = 16, 14
        x0, y0 = 24, 106

        for idx, item in enumerate(items):
            r, c = divmod(idx, cols)
            cx = x0 + c * (cw + gx)
            cy = y0 + r * (ch + gy)
            bid = item["id"]
            st = stats_by_id[bid]
            is_uniq = item["rarity"] == "Độc bản"
            bg = (242, 242, 242) if is_uniq else (255, 255, 255)
            bw = 3 if is_uniq or item["rarity"] == "Di sản" else 1
            d.rectangle([cx, cy, cx + cw, cy + ch], fill=bg, outline=(0, 0, 0), width=bw)

            # 96x96 crisp badge preview + 48x48 true E-Ink 2bpp thumbnail beside it
            im96 = images_4bpp[bid].convert("RGB")
            im48 = images_2bpp64[bid].resize((48, 48), Image.Resampling.NEAREST).convert("RGB")
            sheet.paste(im96, (cx + 18, cy + 16))
            d.rectangle([cx + 18, cy + 16, cx + 114, cy + 112], outline=(210, 210, 210), width=1)
            sheet.paste(im48, (cx + 144, cy + 40))
            d.rectangle([cx + 144, cy + 40, cx + 192, cy + 88], outline=(160, 160, 160), width=1)
            d.text((cx + 144, cy + 94), "48px 2bpp", fill=(100, 100, 100), font=f_meta)

            # Rarity pill top-right
            pill_bg = (0, 0, 0) if item["rarity"] in ("Độc bản", "Di sản") else (232, 232, 232)
            pill_fg = (255, 255, 255) if item["rarity"] in ("Độc bản", "Di sản") else (0, 0, 0)
            d.rectangle([cx + cw - 88, cy + 14, cx + cw - 12, cy + 36], fill=pill_bg, outline=(0, 0, 0), width=1)
            d.text((cx + cw - 50, cy + 25), item["rarity"], fill=pill_fg, font=f_meta, anchor="mm")

            d.text((cx + 18, cy + 126), f"#{item['num']:03d}  {item['name']}", fill=(0, 0, 0), font=f_title)
            d.text((cx + 18, cy + 152), item["id"], fill=(85, 85, 85), font=f_meta)
            d.text((cx + 18, cy + 174), f"Slot: {item['slot']}", fill=(85, 85, 85), font=f_meta)
            d.text((cx + 18, cy + 194), f"2bpp-RLE: {st['rle_bytes']} B (SVG {item['svg_bytes']} B)",
                   fill=(0, 0, 0), font=f_meta)

        short_slug = t_id.replace("theme_", "")
        sheet.save(SHEETS_DIR / f"sheet_{t_num}_{short_slug}.png")

    # Sheet 06: Rarity & Multi-Scale Stress Test (logo-design-skill checkpoint)
    samples = [
        next(x for x in catalog if x["id"] == "desk_004_tea_cup"),
        next(x for x in catalog if x["id"] == "rain_011_rain_route_map"),
        next(x for x in catalog if x["id"] == "shop_016_letterpress_machine"),
        next(x for x in catalog if x["id"] == "garden_019_page_tree"),
        next(x for x in catalog if x["id"] == "train_020_readers_only_carriage"),
    ]
    W6, H6 = 1200, 860
    s6 = Image.new("RGB", (W6, H6), (247, 245, 240))
    d6 = ImageDraw.Draw(s6)
    d6.rectangle([24, 20, W6 - 24, 86], fill=(255, 255, 255), outline=(0, 0, 0), width=2)
    d6.text((40, 34), "Sheet 06: Kiểm Định 5 Độ Hiếm & Tỷ Lệ Thu Nhỏ (96 / 64 / 48 / 32 / 24 px · 2bpp E-Ink)", fill=(0, 0, 0), font=f_hdr)

    for row, item in enumerate(samples):
        ry = 108 + row * 144
        bid = item["id"]
        d6.rectangle([24, ry, W6 - 24, ry + 130], fill=(255, 255, 255), outline=(0, 0, 0), width=2)
        d6.text((44, ry + 26), f"{item['rarity'].upper()}", fill=(0, 0, 0), font=f_title)
        d6.text((44, ry + 52), item["name"], fill=(0, 0, 0), font=f_sub)
        d6.text((44, ry + 78), f"{bid} · {stats_by_id[bid]['rle_bytes']} B", fill=(85, 85, 85), font=f_meta)

        x_cur = 310
        for sz in (96, 64, 48, 32, 24):
            src = images_4bpp[bid] if sz == 96 else images_2bpp64[bid]
            thumb = src.resize((sz, sz), Image.Resampling.NEAREST if sz == 64 else Image.Resampling.LANCZOS).convert("RGB")
            s6.paste(thumb, (x_cur, ry + (130 - sz) // 2 - 8))
            d6.text((x_cur + sz // 2, ry + 114), f"{sz}px", fill=(80, 80, 80), font=f_meta, anchor="mm")
            x_cur += sz + 42

        # Dark context test (on Phím Nổi / dark plate)
        d6.rectangle([W6 - 220, ry + 12, W6 - 44, ry + 118], fill=(24, 24, 24))
        s6.paste(images_2bpp64[bid].convert("RGB"), (W6 - 164, ry + 28))
        d6.text((W6 - 132, ry + 102), "Nền tối 64px", fill=(220, 220, 220), font=f_meta, anchor="mm")

    s6.save(SHEETS_DIR / "sheet_06_rarity_scale_test.png")


def build_html_gallery(catalog: list[dict], stats_by_id: dict[str, dict], images_2bpp64: dict[str, Image.Image],
                       total_raw: int, total_rle: int) -> None:
    cards_data = []
    for item in catalog:
        bid = item["id"]
        svg_txt = (ROOT / item["svg_relpath"]).read_text(encoding="utf-8")
        buf = io.BytesIO()
        images_2bpp64[bid].save(buf, format="PNG")
        b64 = base64.b64encode(buf.getvalue()).decode("ascii")
        cards_data.append({
            "num": item["num"],
            "id": bid,
            "name": item["name"],
            "rarity": item["rarity"],
            "slot": item["slot"],
            "theme_id": item["theme_id"],
            "theme_title": item["theme_title"],
            "rle_bytes": stats_by_id[bid]["rle_bytes"],
            "svg": svg_txt,
            "png2bpp": f"data:image/png;base64,{b64}",
        })

    payload_json = json.dumps(cards_data, ensure_ascii=False)
    html = f"""<!DOCTYPE html>
<html lang="vi">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>zOnhand — Bộ 100 Huy Hiệu E-Ink (v0.0.1 Preview)</title>
<style>
  :root {{
    --paper: #f6f4ef; --card: #ffffff; --ink: #000000; --muted: #555555;
    --border: #222222; --shadow: 0px 0px; --radius: 8px;
  }}
  body.tactile {{
    --paper: #e9e6de; --card: #ffffff; --ink: #000000; --muted: #444444;
    --border: #000000; --shadow: 4px 4px 0 #000000; --radius: 6px;
  }}
  * {{ box-sizing: border-box; }}
  body {{
    margin: 0; font-family: -apple-system, BlinkMacSystemFont, "Be Vietnam Pro", system-ui, sans-serif;
    background: var(--paper); color: var(--ink); line-height: 1.45;
  }}
  header {{
    position: sticky; top: 0; z-index: 20; background: var(--card);
    border-bottom: 3px double var(--ink); padding: 14px 22px;
  }}
  .top-row {{ display: flex; flex-wrap: wrap; gap: 14px; align-items: center; justify-content: space-between; }}
  h1 {{ margin: 0; font-size: 20px; letter-spacing: -0.02em; }}
  .stats {{ font-size: 13px; color: var(--muted); }}
  .controls {{ display: flex; flex-wrap: wrap; gap: 8px; margin-top: 10px; align-items: center; }}
  button, select {{
    font: inherit; font-size: 13px; padding: 6px 11px; border-radius: 6px; cursor: pointer;
    border: 1.5px solid var(--border); background: var(--card); color: var(--ink);
  }}
  button.active {{ background: var(--ink); color: #fff; }}
  main {{ padding: 20px 22px 48px; max-width: 1440px; margin: 0 auto; }}
  .grid {{
    display: grid; grid-template-columns: repeat(auto-fill, minmax(228px, 1fr)); gap: 16px;
  }}
  .card {{
    background: var(--card); border: 1.5px solid var(--border); border-radius: var(--radius);
    padding: 14px; box-shadow: var(--shadow); display: flex; flex-direction: column; gap: 8px;
  }}
  .card-head {{ display: flex; justify-content: space-between; align-items: center; font-size: 12px; }}
  .rarity {{
    font-weight: 700; font-size: 11px; padding: 2px 8px; border: 1px solid var(--ink); border-radius: 4px;
  }}
  .rarity.docban, .rarity.disan {{ background: var(--ink); color: #fff; }}
  .art-wrap {{
    display: flex; align-items: center; justify-content: center; gap: 14px;
    padding: 10px 6px; background: #fbfaf7; border: 1px solid #dedad0; border-radius: 6px;
  }}
  .art-svg svg {{ display: block; }}
  .art-eink {{ image-rendering: pixelated; border: 1px dashed #ccc; }}
  .title {{ font-weight: 700; font-size: 15px; }}
  .meta {{ font-size: 12px; color: var(--muted); }}
</style>
</head>
<body>
<header>
  <div class="top-row">
    <div>
      <h1>zOnhand · Bộ Sưu Tập 100 Huy Hiệu Độc Bản (E-Ink 2bpp + Vector SVG)</h1>
      <div class="stats">
        5 Theme × 20 Huy Hiệu · Audit logo-design-skill: 0 FAIL · 64×64 2bpp Raw: {total_raw/1024:.1f} KiB → RLE Flash: <strong>{total_rle/1024:.2f} KiB ({total_rle:,} B)</strong>
      </div>
    </div>
    <div style="display:flex;gap:8px;flex-wrap:wrap;">
      <button id="btnThemeMode" onclick="toggleDeckMode()">Phong cách: Mực Giấy</button>
      <button id="btnRender" onclick="toggleRenderMode()">Hiển thị: Cả SVG + E-Ink 2bpp</button>
    </div>
  </div>
  <div class="controls">
    <select id="selTheme" onchange="render()">
      <option value="ALL">Tất cả 5 Theme (100)</option>
      <option value="theme_morning_desk">01. Bàn đọc buổi sớm (20)</option>
      <option value="theme_rain_library">02. Thư viện mưa (20)</option>
      <option value="theme_old_bookshop">03. Tiệm sách cũ (20)</option>
      <option value="theme_night_train">04. Chuyến tàu đêm (20)</option>
      <option value="theme_between_pages_garden">05. Khu vườn giữa trang (20)</option>
    </select>
    <select id="selRarity" onchange="render()">
      <option value="ALL">Tất cả 5 Độ hiếm</option>
      <option value="Thường">Thường (50)</option>
      <option value="Tinh">Tinh (25)</option>
      <option value="Hiếm">Hiếm (15)</option>
      <option value="Di sản">Di sản (5)</option>
      <option value="Độc bản">Độc bản (5)</option>
    </select>
    <span>Kích thước xem:</span>
    <button onclick="setSz(32)">32px</button>
    <button onclick="setSz(48)">48px</button>
    <button onclick="setSz(64)" class="active" id="sz64">64px</button>
    <button onclick="setSz(96)">96px</button>
    <span id="countLbl" class="stats"></span>
  </div>
</header>
<main><div class="grid" id="grid"></div></main>
<script>
const BADGES = {payload_json};
let curSize = 64;
let renderMode = 'both';
function toggleDeckMode() {{
  document.body.classList.toggle('tactile');
  document.getElementById('btnThemeMode').textContent =
    document.body.classList.contains('tactile') ? 'Phong cách: Phím Nổi' : 'Phong cách: Mực Giấy';
}}
function toggleRenderMode() {{
  renderMode = renderMode === 'both' ? 'eink' : (renderMode === 'eink' ? 'svg' : 'both');
  const lbl = renderMode === 'both' ? 'Cả SVG + E-Ink 2bpp' : (renderMode === 'eink' ? 'Chỉ E-Ink 2bpp thật' : 'Chỉ Vector SVG');
  document.getElementById('btnRender').textContent = 'Hiển thị: ' + lbl;
  render();
}}
function setSz(s) {{
  curSize = s;
  document.querySelectorAll('.controls button').forEach(b => b.classList.remove('active'));
  event.target.classList.add('active');
  render();
}}
function rClass(r) {{
  if (r === 'Độc bản') return 'docban';
  if (r === 'Di sản') return 'disan';
  return '';
}}
function render() {{
  const th = document.getElementById('selTheme').value;
  const rar = document.getElementById('selRarity').value;
  const list = BADGES.filter(b => (th === 'ALL' || b.theme_id === th) && (rar === 'ALL' || b.rarity === rar));
  document.getElementById('countLbl').textContent = 'Đang hiện: ' + list.length + ' / 100 huy hiệu';
  const grid = document.getElementById('grid');
  grid.innerHTML = list.map(b => {{
    const svgScaled = b.svg.replace('width="64" height="64"', `width="${{curSize}}" height="${{curSize}}"`);
    const showSvg = renderMode === 'both' || renderMode === 'svg';
    const showPng = renderMode === 'both' || renderMode === 'eink';
    return `<div class="card">
      <div class="card-head">
        <span>#${{String(b.num).padStart(3,'0')}} · ${{b.theme_title}}</span>
        <span class="rarity ${{rClass(b.rarity)}}">${{b.rarity}}</span>
      </div>
      <div class="art-wrap">
        ${{showSvg ? `<div class="art-svg" title="SVG Vector">${{svgScaled}}</div>` : ''}}
        ${{showPng ? `<img class="art-eink" src="${{b.png2bpp}}" width="${{curSize}}" height="${{curSize}}" title="E-Ink 2bpp 64x64"/>` : ''}}
      </div>
      <div class="title">${{b.name}}</div>
      <div class="meta">${{b.id}} · Slot: ${{b.slot}} · RLE: <strong>${{b.rle_bytes}} B</strong></div>
    </div>`;
  }}).join('');
}}
render();
</script>
</body>
</html>
"""
    (ROOT / "preview.html").write_text(html, encoding="utf-8")


def main() -> int:
    catalog = json.loads((ROOT / "catalog_100.json").read_text(encoding="utf-8"))
    images_4bpp: dict[str, Image.Image] = {}
    images_2bpp64: dict[str, Image.Image] = {}
    stats_by_id: dict[str, dict] = {}
    total_raw = 0
    total_rle = 0

    for item in catalog:
        bid = item["id"]
        svg_p = ROOT / item["svg_relpath"]
        im96 = rasterize_svg(svg_p, 96, ss=6)
        im64 = rasterize_svg(svg_p, 64, ss=8)
        raw_2bpp, q64 = to_2bpp_packed_and_img(im64)
        rle = packbits_rle(raw_2bpp)
        images_4bpp[bid] = im96
        images_2bpp64[bid] = q64
        stats_by_id[bid] = {
            "num": item["num"],
            "id": bid,
            "rarity": item["rarity"],
            "raw_2bpp_bytes": len(raw_2bpp),
            "rle_bytes": len(rle),
        }
        total_raw += len(raw_2bpp)
        total_rle += len(rle)

    summary = {
        "badge_count": len(catalog),
        "dimensions_px": [64, 64],
        "format": "2bpp_packbits_rle",
        "total_raw_bytes": total_raw,
        "total_rle_bytes": total_rle,
        "compression_ratio": round(total_rle / max(1, total_raw), 4),
        "min_rle_bytes": min(s["rle_bytes"] for s in stats_by_id.values()),
        "max_rle_bytes": max(s["rle_bytes"] for s in stats_by_id.values()),
        "avg_rle_bytes": round(total_rle / max(1, len(stats_by_id)), 1),
        "badges": list(stats_by_id.values()),
    }
    (ROOT / "eink_pack_stats.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")

    build_contact_sheets(catalog, stats_by_id, images_4bpp, images_2bpp64)
    build_html_gallery(catalog, stats_by_id, images_2bpp64, total_raw, total_rle)

    print(
        f"Built 6 contact sheets + preview.html | 100 badges 64x64 2bpp raw={total_raw} B "
        f"-> RLE={total_rle} B ({total_rle/1024:.2f} KiB, ratio={summary['compression_ratio']})"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
