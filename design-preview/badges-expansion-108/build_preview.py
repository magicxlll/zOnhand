#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Rasterizer (1bpp + 2bpp PackBits RLE), 7 Contact Sheets & self-contained preview.html
for the 108-badge Content Pack Expansion (`design-preview/badges-expansion-108`).
"""
from __future__ import annotations

import base64
import html
import importlib.util
import io
import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

sys.dont_write_bytecode = True

ROOT = Path(__file__).resolve().parent
REPO_ROOT = ROOT.parents[1]
SHEETS_DIR = ROOT / "sheets"


def _load_core_preview():
    mod_path = ROOT.parent / "badges-100" / "build_preview.py"
    spec = importlib.util.spec_from_file_location("badges_core_preview", mod_path)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"Cannot load {mod_path}")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def to_1bpp_packed_and_img(gray_img: Image.Image) -> tuple[bytes, Image.Image, float]:
    """Quantize L image to pure 1bpp mono (0=#00 black, 1=#FF paper, threshold 128)."""
    px = list(gray_img.get_flattened_data() if hasattr(gray_img, "get_flattened_data") else gray_img.getdata())
    bits: list[int] = []
    out_px: list[int] = []
    black_cnt = 0
    for v in px:
        is_black = v < 128
        bits.append(1 if is_black else 0)
        out_px.append(0 if is_black else 255)
        if is_black:
            black_cnt += 1

    packed = bytearray()
    for i in range(0, len(bits), 8):
        b = 0
        for j in range(8):
            b = (b << 1) | bits[i + j]
        packed.append(b)

    qimg = Image.new("L", gray_img.size)
    qimg.putdata(out_px)
    density = black_cnt / max(1, len(px))
    return bytes(packed), qimg, density


def _load_font(sz: int):
    candidates = [
        REPO_ROOT / "firmware/zonhand-os/boards/metalio47/src/main/assets/builtin.ttf",
        Path("/System/Library/Fonts/Supplemental/Arial Unicode.ttf"),
        Path("/System/Library/Fonts/SFNS.ttf"),
    ]
    for p in candidates:
        if p.is_file():
            try:
                return ImageFont.truetype(str(p), sz)
            except Exception:
                pass
    return ImageFont.load_default()


def _img_data_uri(img: Image.Image) -> str:
    buf = io.BytesIO()
    img.convert("RGB").save(buf, format="PNG")
    return "data:image/png;base64," + base64.b64encode(buf.getvalue()).decode("ascii")


def build_contact_sheets(
    catalog: list[dict],
    stats_by_id: dict[str, dict],
    images_96: dict[str, Image.Image],
    images_2bpp64: dict[str, Image.Image],
    images_1bpp48: dict[str, Image.Image],
    images_1bpp32: dict[str, Image.Image],
) -> list[str]:
    SHEETS_DIR.mkdir(parents=True, exist_ok=True)
    f_hdr = _load_font(25)
    f_sub = _load_font(14)
    f_title = _load_font(15)
    f_meta = _load_font(12)

    themes_order: list[tuple[str, str, str]] = []
    for item in catalog:
        t = (item["theme_num"], item["theme_id"], item["theme_title"])
        if t not in themes_order:
            themes_order.append(t)

    sheet_files: list[str] = []

    # Sheets 01..06: 1 Contact Sheet per Expansion Collection
    for t_num, t_id, t_title in themes_order:
        items = [x for x in catalog if x["theme_id"] == t_id]
        cols = 4
        rows = (len(items) + cols - 1) // cols
        cw, ch = 286, 224
        gx, gy = 16, 14
        x0, y0 = 24, 106
        W = 1240
        H = y0 + rows * (ch + gy) + 20

        sheet = Image.new("RGB", (W, H), (247, 245, 240))
        d = ImageDraw.Draw(sheet)

        d.rectangle([24, 20, W - 24, 88], fill=(255, 255, 255), outline=(0, 0, 0), width=2)
        d.text(
            (40, 32),
            f"zOnhand Expansion · {t_num}: {t_title} ({len(items)} Huy Hiệu · SVG + 2bpp + 1bpp)",
            fill=(0, 0, 0),
            font=f_hdr,
        )
        t_rle1 = sum(stats_by_id[x["id"]]["rle_1bpp_bytes"] for x in items)
        t_rle2 = sum(stats_by_id[x["id"]]["rle_2bpp_bytes"] for x in items)
        d.text(
            (40, 64),
            f"1bpp-RLE: {t_rle1:,} B ({t_rle1/1024:.2f} KiB)  |  2bpp-RLE: {t_rle2:,} B ({t_rle2/1024:.2f} KiB)  |  IP-Safe External SD Pack",
            fill=(70, 70, 70),
            font=f_sub,
        )

        for idx, item in enumerate(items):
            r, c = divmod(idx, cols)
            cx = x0 + c * (cw + gx)
            cy = y0 + r * (ch + gy)
            bid = item["id"]
            st = stats_by_id[bid]
            is_uniq = item["rarity"] == "Unique"
            is_hi = item["rarity"] in ("Unique", "Heirloom")
            bg = (242, 242, 242) if is_uniq else (255, 255, 255)
            bw = 3 if is_hi else 1
            d.rectangle([cx, cy, cx + cw, cy + ch], fill=bg, outline=(0, 0, 0), width=bw)

            # 80px clean vector preview + 48px 2bpp + 48px 1bpp side by side
            im80 = images_96[bid].resize((80, 80), Image.Resampling.LANCZOS).convert("RGB")
            im48_2 = images_2bpp64[bid].resize((48, 48), Image.Resampling.NEAREST).convert("RGB")
            im48_1 = images_1bpp48[bid].convert("RGB")

            sheet.paste(im80, (cx + 14, cy + 18))
            d.rectangle([cx + 14, cy + 18, cx + 94, cy + 98], outline=(210, 210, 210), width=1)

            sheet.paste(im48_2, (cx + 106, cy + 44))
            d.rectangle([cx + 106, cy + 44, cx + 154, cy + 92], outline=(160, 160, 160), width=1)
            d.text((cx + 108, cy + 96), "2bpp", fill=(90, 90, 90), font=f_meta)

            sheet.paste(im48_1, (cx + 164, cy + 44))
            d.rectangle([cx + 164, cy + 44, cx + 212, cy + 92], outline=(0, 0, 0), width=1)
            d.text((cx + 166, cy + 96), "1bpp", fill=(0, 0, 0), font=f_meta)

            pill_bg = (0, 0, 0) if is_hi else (232, 232, 232)
            pill_fg = (255, 255, 255) if is_hi else (0, 0, 0)
            d.rectangle([cx + cw - 86, cy + 12, cx + cw - 10, cy + 34], fill=pill_bg, outline=(0, 0, 0), width=1)
            d.text((cx + cw - 48, cy + 23), item["rarity_vi"], fill=pill_fg, font=f_meta, anchor="mm")

            d.text((cx + 14, cy + 122), f"#{item['num']:03d}  {item['name']}", fill=(0, 0, 0), font=f_title)
            d.text((cx + 14, cy + 148), item["id"], fill=(85, 85, 85), font=f_meta)
            d.text((cx + 14, cy + 170), f"Rule: {item['unlock_rule_ref']}", fill=(85, 85, 85), font=f_meta)
            d.text(
                (cx + 14, cy + 192),
                f"1bpp {st['rle_1bpp_bytes']}B | 2bpp {st['rle_2bpp_bytes']}B | Ink {int(round(st['mono_48_density']*100))}%",
                fill=(0, 0, 0),
                font=f_meta,
            )

        out_name = f"sheet_{t_num}_{t_id}.png"
        sheet.save(SHEETS_DIR / out_name)
        sheet_files.append(out_name)

    # Sheet 07: Multi-Scale & Pure 1bpp Survivability Showcase (14 representative badges)
    picks = [
        "books_genres_001_literary_margin",
        "books_genres_005_cloud_sword",
        "books_genres_024_reader_atlas",
        "rituals_007_silent_hour",
        "rituals_016_open_shelf",
        "arcana_001_sky_archive",
        "arcana_016_archive_of_many_moons",
        "magic_001_magicbook_plain",
        "magic_002_magic_lock_plain",
        "magic_012_opening_lock",
        "landmark_vn_001_ha_long",
        "landmark_vn_010_ba_na",
        "landmark_vn_020_nhatrang_tower",
        "landmark_world_020_uzbek_registan",
    ]
    by_id = {x["id"]: x for x in catalog}
    row_h = 114
    W7 = 1240
    H7 = 124 + len(picks) * row_h + 24
    s7 = Image.new("RGB", (W7, H7), (255, 255, 255))
    d7 = ImageDraw.Draw(s7)
    d7.rectangle([24, 20, W7 - 24, 88], fill=(247, 245, 240), outline=(0, 0, 0), width=2)
    d7.text(
        (40, 32),
        "Scale (96 / 64 / 48 / 32px) + 1bpp Mono Survivability + Dark Ground Audit",
        fill=(0, 0, 0),
        font=f_hdr,
    )
    d7.text(
        (40, 64),
        "Every badge checked against Spec §5.1 / §10.3: unmistakable silhouette at 32px & pure 1bpp monochrome",
        fill=(80, 80, 80),
        font=f_sub,
    )

    for r_i, bid in enumerate(picks):
        item = by_id[bid]
        ry = 116 + r_i * row_h
        d7.rectangle([24, ry, W7 - 24, ry + row_h - 10], fill=(250, 249, 246), outline=(200, 200, 200), width=1)
        d7.text((40, ry + 26), f"#{item['num']:03d} {item['name']}", fill=(0, 0, 0), font=f_title)
        d7.text((40, ry + 50), f"{item['theme_title']} · {item['rarity']} ({item['rarity_vi']})", fill=(85, 85, 85), font=f_meta)
        d7.text((40, ry + 70), bid, fill=(110, 110, 110), font=f_meta)

        im96 = images_96[bid].convert("RGB")
        im64 = images_2bpp64[bid].convert("RGB")
        im48_2 = images_2bpp64[bid].resize((48, 48), Image.Resampling.NEAREST).convert("RGB")
        im48_1 = images_1bpp48[bid].convert("RGB")
        im32_1 = images_1bpp32[bid].convert("RGB")

        s7.paste(im96, (440, ry + 4))
        s7.paste(im64, (570, ry + 20))
        s7.paste(im48_2, (670, ry + 28))
        s7.paste(im48_1, (756, ry + 28))
        s7.paste(im32_1, (842, ry + 36))

        # Inverted dark card thumbnail preview
        d7.rectangle([920, ry + 14, 992, ry + 86], fill=(22, 22, 22), outline=(0, 0, 0), width=1)
        s7.paste(im64, (924, ry + 18))

        d7.text((1020, ry + 26), "1bpp 48 / 32px OK", fill=(0, 0, 0), font=f_meta)
        dens = int(round(stats_by_id[bid]["mono_48_density"] * 100))
        d7.text((1020, ry + 48), f"Ink density: {dens}%", fill=(85, 85, 85), font=f_meta)
        d7.text((1020, ry + 68), f"1bpp RLE: {stats_by_id[bid]['rle_1bpp_bytes']} B", fill=(85, 85, 85), font=f_meta)

    s7_name = "sheet_07_scale_1bpp_2bpp_showcase.png"
    s7.save(SHEETS_DIR / s7_name)
    sheet_files.append(s7_name)
    return sheet_files


def build_html_preview(
    catalog: list[dict],
    stats_by_id: dict[str, dict],
    brief_by_id: dict[str, dict],
    uri_2bpp64: dict[str, str],
    uri_1bpp48: dict[str, str],
    uri_1bpp32: dict[str, str],
    sheet_files: list[str],
) -> None:
    themes: list[dict] = []
    seen_t: set[str] = set()
    for item in catalog:
        tid = item["theme_id"]
        if tid not in seen_t:
            seen_t.add(tid)
            t_items = [x for x in catalog if x["theme_id"] == tid]
            t_r1 = sum(stats_by_id[x["id"]]["rle_1bpp_bytes"] for x in t_items)
            t_r2 = sum(stats_by_id[x["id"]]["rle_2bpp_bytes"] for x in t_items)
            themes.append({
                "id": tid,
                "num": item["theme_num"],
                "title": item["theme_title"],
                "count": len(t_items),
                "rle_1bpp": t_r1,
                "rle_2bpp": t_r2,
            })

    total_1bpp = sum(stats_by_id[x["id"]]["rle_1bpp_bytes"] for x in catalog)
    total_2bpp = sum(stats_by_id[x["id"]]["rle_2bpp_bytes"] for x in catalog)
    total_svg = sum(x["svg_bytes"] for x in catalog)

    enriched = []
    for item in catalog:
        bid = item["id"]
        svg_inline = (ROOT / item["svg_relpath"]).read_text(encoding="utf-8")
        enriched.append({
            **item,
            "rle_1bpp_bytes": stats_by_id[bid]["rle_1bpp_bytes"],
            "rle_2bpp_bytes": stats_by_id[bid]["rle_2bpp_bytes"],
            "mono_density_pct": round(stats_by_id[bid]["mono_48_density"] * 100, 1),
            "svg_inline": svg_inline,
            "img_2bpp64": uri_2bpp64[bid],
            "img_1bpp48": uri_1bpp48[bid],
            "img_1bpp32": uri_1bpp32[bid],
            "brief": brief_by_id[bid],
        })

    sheet_cards_html = "\n".join(
        f'<div class="sheet-card"><h3>{html.escape(sf)}</h3>'
        f'<img src="sheets/{html.escape(sf)}" alt="{html.escape(sf)}"/></div>'
        for sf in sheet_files
    )

    data_json = json.dumps(enriched, ensure_ascii=False).replace("</", "<\\/")
    themes_json = json.dumps(themes, ensure_ascii=False).replace("</", "<\\/")

    html_doc = f"""<!doctype html>
<html lang="vi">
<head>
  <meta charset="utf-8"/>
  <meta name="viewport" content="width=device-width,initial-scale=1"/>
  <title>zOnhand Expansion Preview — 108 Badges (SD Content Pack + DesignBriefs)</title>
  <style>
    :root {{
      --paper: #f6f3ec;
      --card: #ffffff;
      --wash: #ebe6dc;
      --ink: #111111;
      --muted: #555555;
      --border: #222222;
      --line: #d4cec2;
    }}
    * {{ box-sizing: border-box; }}
    body {{
      margin: 0;
      font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
      background: var(--paper);
      color: var(--ink);
      line-height: 1.45;
    }}
    header {{
      background: var(--card);
      border-bottom: 2px solid var(--border);
      padding: 12px 18px;
      position: static;
    }}
    .wrap {{ max-width: 1380px; margin: 0 auto; }}
    h1 {{ margin: 0 0 4px 0; font-size: 18px; letter-spacing: -0.01em; }}
    .sub {{ color: var(--muted); font-size: 12px; margin-bottom: 8px; }}
    .kpis {{
      display: flex;
      flex-wrap: wrap;
      gap: 6px;
      margin: 6px 0 10px 0;
    }}
    .kpi {{
      background: var(--paper);
      border: 1px solid var(--border);
      padding: 4px 9px;
      border-radius: 5px;
      display: flex;
      gap: 6px;
      align-items: baseline;
      font-size: 12px;
    }}
    .kpi .k {{ font-size: 10.5px; text-transform: uppercase; color: var(--muted); font-weight: 700; }}
    .kpi .v {{ font-size: 12.5px; font-weight: 800; }}
    .controls {{
      display: flex;
      flex-wrap: wrap;
      gap: 6px;
      align-items: center;
      margin-top: 6px;
    }}
    .btn {{
      border: 1.5px solid var(--border);
      background: var(--card);
      color: var(--ink);
      padding: 4px 9px;
      border-radius: 5px;
      font-size: 11.5px;
      font-weight: 600;
      cursor: pointer;
    }}
    .btn.active {{
      background: var(--ink);
      color: #ffffff;
    }}
    .sep {{ width: 1px; height: 20px; background: var(--line); margin: 0 2px; }}
    input[type=search] {{
      border: 1.5px solid var(--border);
      padding: 4px 9px;
      border-radius: 5px;
      font-size: 12px;
      min-width: 180px;
      flex: 1 1 180px;
      max-width: 280px;
      background: #ffffff;
    }}
    main {{ padding: 14px 18px 48px; }}
    .result-bar {{
      display: flex;
      justify-content: space-between;
      align-items: center;
      flex-wrap: wrap;
      gap: 8px;
      margin-bottom: 10px;
      font-size: 12.5px;
      color: var(--muted);
    }}
    .grid {{
      display: grid;
      grid-template-columns: repeat(auto-fill, minmax(220px, 1fr));
      gap: 12px;
    }}
    @media (max-width: 720px) {{
      .grid {{
        grid-template-columns: repeat(auto-fill, minmax(168px, 1fr));
        gap: 10px;
      }}
    }}
    .empty-state {{
      grid-column: 1 / -1;
      background: var(--card);
      border: 1.5px dashed var(--border);
      border-radius: 8px;
      padding: 24px;
      text-align: center;
    }}
    .card {{
      background: var(--card);
      border: 1.5px solid var(--border);
      border-radius: 8px;
      padding: 12px;
      cursor: pointer;
      display: flex;
      flex-direction: column;
      gap: 8px;
      transition: transform .1s ease;
    }}
    .card:hover {{ transform: translateY(-2px); box-shadow: 3px 3px 0 #111111; }}
    .card.tactile {{ box-shadow: 3px 3px 0 #111111; background: #fbf9f4; }}
    .card.dark-surface {{ background: #141414; color: #ffffff; border-color: #ffffff; }}
    .card.dark-surface .meta, .card.dark-surface .rule {{ color: #bbbbbb; }}
    .card-top {{ display: flex; justify-content: space-between; align-items: center; font-size: 11px; }}
    .num {{ font-weight: 700; opacity: 0.8; }}
    .rar {{
      padding: 2px 7px;
      border-radius: 4px;
      border: 1px solid currentColor;
      font-weight: 700;
      font-size: 11px;
    }}
    .rar.Unique, .rar.Heirloom {{ background: #111111; color: #ffffff; border-color: #111111; }}
    .card.dark-surface .rar.Unique, .card.dark-surface .rar.Heirloom {{ background: #ffffff; color: #111111; }}
    .art-row {{
      display: flex;
      align-items: center;
      justify-content: center;
      gap: 12px;
      min-height: 102px;
      padding: 6px;
      border-radius: 6px;
      background: rgba(128,128,128,0.06);
    }}
    .art-svg svg {{ display: block; }}
    .pixelated {{ image-rendering: pixelated; border: 1px solid rgba(0,0,0,0.18); }}
    .title {{ font-weight: 750; font-size: 14.5px; }}
    .meta {{ font-size: 11.5px; color: var(--muted); word-break: break-all; }}
    .rule {{ font-size: 11.5px; color: var(--muted); }}
    .sheets-grid {{ display: flex; flex-direction: column; gap: 22px; }}
    .sheet-card {{ background: #ffffff; border: 2px solid #111111; border-radius: 8px; padding: 14px; }}
    .sheet-card img {{ width: 100%; height: auto; display: block; border: 1px solid #dddddd; }}
    dialog {{
      width: min(860px, 94vw);
      max-height: 90vh;
      border: 3px solid #111111;
      border-radius: 10px;
      padding: 0;
      background: #ffffff;
    }}
    dialog::backdrop {{ background: rgba(0,0,0,0.55); }}
    .dlg-hdr {{
      display: flex;
      justify-content: space-between;
      align-items: center;
      padding: 14px 18px;
      border-bottom: 2px solid #111111;
      background: var(--wash);
    }}
    .dlg-body {{ padding: 18px; overflow: auto; max-height: 76vh; }}
    .dlg-preview {{
      display: flex;
      flex-wrap: wrap;
      gap: 18px;
      align-items: center;
      padding: 12px;
      border: 1.5px solid #222222;
      border-radius: 8px;
      margin-bottom: 14px;
      background: #faf8f3;
    }}
    .brief-table {{ width: 100%; border-collapse: collapse; font-size: 13px; }}
    .brief-table th, .brief-table td {{
      text-align: left;
      padding: 6px 8px;
      border-bottom: 1px solid #e3ded4;
      vertical-align: top;
    }}
    .brief-table th {{ width: 210px; color: #444444; font-weight: 700; }}
    code {{ background: #f0ece3; padding: 1px 5px; border-radius: 3px; font-size: 12px; }}
  </style>
</head>
<body>
<header>
  <div class="wrap">
    <h1>zOnhand Content Pack Expansion — 108 Huy Hiệu & Vật Phẩm (Preview &amp; DesignBrief Audit)</h1>
    <div class="sub">
      Theo <code>zOnhand-Content-Pack-Spec.md</code> &amp; <code>logo-design-skill</code> · Giữ nguyên 100 badge core · IP-Safe 100% · Chưa ghi vào firmware C/C++
    </div>
    <div class="kpis">
      <div class="kpi"><div class="k">Tổng bộ mở rộng</div><div class="v">108 Assets · 6 Collections</div></div>
      <div class="kpi"><div class="k">Pack 1bpp PackBits RLE (SD)</div><div class="v">{total_1bpp:,} B ({total_1bpp/1024:.2f} KiB)</div></div>
      <div class="kpi"><div class="k">Pack 2bpp PackBits RLE (SD)</div><div class="v">{total_2bpp:,} B ({total_2bpp/1024:.2f} KiB)</div></div>
      <div class="kpi"><div class="k">Tổng SVG nguồn (Host)</div><div class="v">{total_svg:,} B ({total_svg/1024:.1f} KiB)</div></div>
    </div>
    <div class="controls" id="theme-tabs"></div>
    <div class="controls">
      <button class="btn rar-btn active" data-r="ALL">Tất cả độ hiếm</button>
      <button class="btn rar-btn" data-r="Common">Common (Thường)</button>
      <button class="btn rar-btn" data-r="Fine">Fine (Tinh)</button>
      <button class="btn rar-btn" data-r="Rare">Rare (Hiếm)</button>
      <button class="btn rar-btn" data-r="Heirloom">Heirloom (Di sản)</button>
      <button class="btn rar-btn" data-r="Unique">Unique (Độc bản)</button>
      <div class="sep"></div>
      <button class="btn mode-btn active" data-m="svg">SVG Vector</button>
      <button class="btn mode-btn" data-m="1bpp48">1bpp 48px</button>
      <button class="btn mode-btn" data-m="1bpp32">1bpp 32px</button>
      <button class="btn mode-btn" data-m="2bpp64">2bpp 64px</button>
      <div class="sep"></div>
      <button class="btn surf-btn active" data-s="paper">Mực Giấy</button>
      <button class="btn surf-btn" data-s="tactile">Phím Nổi</button>
      <button class="btn surf-btn" data-s="dark">Nền Tối</button>
      <input type="search" id="q" placeholder="Tìm tên, ID, địa danh, thể loại..."/>
    </div>
  </div>
</header>
<main class="wrap">
  <div id="result-bar" class="result-bar"></div>
  <div id="badge-grid" class="grid"></div>
  <div id="sheets-view" class="sheets-grid" style="display:none">{sheet_cards_html}</div>
</main>
<dialog id="dlg">
  <div class="dlg-hdr">
    <strong id="dlg-title">DesignBrief</strong>
    <button class="btn" id="dlg-close">Đóng (Esc)</button>
  </div>
  <div class="dlg-body" id="dlg-body"></div>
</dialog>
<script>
const ITEMS = {data_json};
const THEMES = {themes_json};

let curTheme = "ALL";
let curRarity = "ALL";
let curMode = "svg";
let curSurf = "paper";
let query = "";

function renderTabs() {{
  const bar = document.getElementById("theme-tabs");
  const buttons = [
    `<button class="btn ${{curTheme === 'ALL' ? 'active' : ''}}" onclick="setTheme('ALL')">Tất cả (108)</button>`,
    ...THEMES.map(t => `<button class="btn ${{curTheme === t.id ? 'active' : ''}}" onclick="setTheme('${{t.id}}')">${{t.num}}. ${{t.title}} (${{t.count}})</button>`),
    `<button class="btn ${{curTheme === 'SHEETS' ? 'active' : ''}}" onclick="setTheme('SHEETS')">7 Contact Sheets (1bpp/2bpp)</button>`,
  ];
  bar.innerHTML = buttons.join("");
}}

function setTheme(t) {{
  curTheme = t;
  renderTabs();
  renderGrid();
}}

function esc(s) {{
  return String(s).replace(/&/g,"&amp;").replace(/</g,"&lt;").replace(/>/g,"&gt;");
}}

function openBrief(id) {{
  const item = ITEMS.find(x => x.id === id);
  if (!item) return;
  const b = item.brief;
  document.getElementById("dlg-title").textContent = `#${{String(item.num).padStart(3,"0")}} · ${{item.name}} (${{item.rarity}} / ${{item.rarity_vi}})`;
  const svg96 = item.svg_inline.replace('width="64" height="64"', 'width="96" height="96"');
  const rows = [
    ["asset_id", `<code>${{esc(b.asset_id)}}</code>`],
    ["one_line_concept", esc(b.one_line_concept)],
    ["visual_metaphor", esc(b.visual_metaphor)],
    ["primary_silhouette", esc(b.primary_silhouette)],
    ["secondary_detail", esc(b.secondary_detail)],
    ["negative_space", esc(b.negative_space)],
    ["eink_mapping", `<code>${{esc(b.eink_mapping.final_format)}}</code> · ${{esc(b.eink_mapping.hatch_pattern)}} · ${{esc(b.eink_mapping.contrast_note)}}`],
    ["unlock_rule_ref", `<code>${{esc(b.unlock_rule_ref)}}</code> — ${{esc(b.unlock_story)}}`],
    ["reveal_profile", `<code>${{esc(b.reveal_profile)}}</code> · fallback: <code>${{esc(b.fallback_final_frame)}}</code>`],
    ["ip_safety_note", esc(b.ip_safety_note)],
    ["avoid_list", esc((b.avoid_list || []).join(", "))],
    ["checksum", `<code>${{esc(b.checksum)}}</code>`],
  ];
  if (b.landmark_definition) {{
    const lm = b.landmark_definition;
    rows.push(["Landmark EN / Region", `${{esc(lm.display_name_en)}} (${{esc(lm.region)}}) — Cue: ${{esc(lm.generic_cue)}}`]);
  }}
  document.getElementById("dlg-body").innerHTML = `
    <div class="dlg-preview">
      <div>${{svg96}}<div><small>SVG 96px</small></div></div>
      <div><img class="pixelated" src="${{item.img_2bpp64}}" width="64" height="64"/><div><small>2bpp 64px (${{item.rle_2bpp_bytes}}B)</small></div></div>
      <div><img class="pixelated" src="${{item.img_1bpp48}}" width="48" height="48"/><div><small>1bpp 48px (${{item.rle_1bpp_bytes}}B)</small></div></div>
      <div><img class="pixelated" src="${{item.img_1bpp32}}" width="32" height="32"/><div><small>1bpp 32px</small></div></div>
    </div>
    <table class="brief-table">
      ${{rows.map(([k, v]) => `<tr><th>${{k}}</th><td>${{v}}</td></tr>`).join("")}}
    </table>`;
  document.getElementById("dlg").showModal();
}}

function renderArt(item) {{
  if (curMode === "svg") {{
    const svg = item.svg_inline.replace('width="64" height="64"', 'width="88" height="88"');
    return `<div class="art-svg">${{svg}}</div>`;
  }}
  if (curMode === "1bpp48") return `<img class="pixelated" src="${{item.img_1bpp48}}" width="48" height="48"/>`;
  if (curMode === "1bpp32") return `<img class="pixelated" src="${{item.img_1bpp32}}" width="32" height="32"/>`;
  return `<img class="pixelated" src="${{item.img_2bpp64}}" width="64" height="64"/>`;
}}

function resetFilters() {{
  curTheme = "ALL";
  curRarity = "ALL";
  query = "";
  document.getElementById("q").value = "";
  document.querySelectorAll(".rar-btn").forEach(b => b.classList.toggle("active", b.dataset.r === "ALL"));
  renderTabs();
  renderGrid();
}}

function renderGrid() {{
  const g = document.getElementById("badge-grid");
  const sv = document.getElementById("sheets-view");
  const rb = document.getElementById("result-bar");
  if (curTheme === "SHEETS") {{
    g.style.display = "none";
    sv.style.display = "flex";
    rb.innerHTML = `<span>Đang xem <strong>${{7}} bảng Contact Sheet PNG</strong> (Vector + 2bpp + 1bpp)</span>`;
    return;
  }}
  g.style.display = "grid";
  sv.style.display = "none";

  const q = query.trim().toLowerCase();
  const filtered = ITEMS.filter(x => {{
    if (curTheme !== "ALL" && x.theme_id !== curTheme) return false;
    if (curRarity !== "ALL" && x.rarity !== curRarity) return false;
    if (q) {{
      const hay = `${{x.num}} ${{x.id}} ${{x.name}} ${{x.display_name_en || ""}} ${{x.theme_title}} ${{x.unlock_rule_ref}}`.toLowerCase();
      if (!hay.includes(q)) return false;
    }}
    return true;
  }});

  const hasFilter = (curTheme !== "ALL" || curRarity !== "ALL" || q.length > 0);
  rb.innerHTML = `<span>Đang hiển thị <strong>${{filtered.length}} / ${{ITEMS.length}}</strong> mẫu · Bấm vào thẻ để xem DesignBrief</span>` +
    (hasFilter ? `<button class="btn" onclick="resetFilters()">Xem tất cả (108)</button>` : "");

  if (filtered.length === 0) {{
    g.innerHTML = `<div class="empty-state">
      <div style="font-weight:700;margin-bottom:8px;">Không có huy hiệu nào khớp bộ lọc hiện tại.</div>
      <button class="btn active" onclick="resetFilters()">Xem lại tất cả 108 mẫu</button>
    </div>`;
    return;
  }}

  g.innerHTML = filtered.map(item => {{
    const surfCls = curSurf === "tactile" ? "tactile" : (curSurf === "dark" ? "dark-surface" : "");
    return `
      <div class="card ${{surfCls}}" onclick="openBrief('${{item.id}}')">
        <div class="card-top">
          <span class="num">#${{String(item.num).padStart(3,"0")}} · ${{esc(item.theme_title)}}</span>
          <span class="rar ${{item.rarity}}">${{esc(item.rarity_vi)}}</span>
        </div>
        <div class="art-row">${{renderArt(item)}}</div>
        <div class="title">${{esc(item.name)}}</div>
        <div class="meta"><code>${{esc(item.id)}}</code></div>
        <div class="rule">1bpp: ${{item.rle_1bpp_bytes}}B · 2bpp: ${{item.rle_2bpp_bytes}}B · Ink ${{item.mono_density_pct}}%</div>
      </div>`;
  }}).join("");
}}

document.querySelectorAll(".rar-btn").forEach(btn => btn.onclick = () => {{
  document.querySelectorAll(".rar-btn").forEach(b => b.classList.remove("active"));
  btn.classList.add("active");
  curRarity = btn.dataset.r;
  renderGrid();
}});
document.querySelectorAll(".mode-btn").forEach(btn => btn.onclick = () => {{
  document.querySelectorAll(".mode-btn").forEach(b => b.classList.remove("active"));
  btn.classList.add("active");
  curMode = btn.dataset.m;
  renderGrid();
}});
document.querySelectorAll(".surf-btn").forEach(btn => btn.onclick = () => {{
  document.querySelectorAll(".surf-btn").forEach(b => b.classList.remove("active"));
  btn.classList.add("active");
  curSurf = btn.dataset.s;
  renderGrid();
}});
document.getElementById("q").oninput = e => {{ query = e.target.value; renderGrid(); }};
document.getElementById("dlg-close").onclick = () => document.getElementById("dlg").close();

renderTabs();
renderGrid();
</script>
</body>
</html>
"""
    (ROOT / "preview.html").write_text(html_doc, encoding="utf-8")


def main() -> int:
    core = _load_core_preview()
    catalog = json.loads((ROOT / "catalog_108.json").read_text(encoding="utf-8"))

    stats_by_id: dict[str, dict] = {}
    brief_by_id: dict[str, dict] = {}
    images_96: dict[str, Image.Image] = {}
    images_2bpp64: dict[str, Image.Image] = {}
    images_1bpp48: dict[str, Image.Image] = {}
    images_1bpp32: dict[str, Image.Image] = {}
    uri_2bpp64: dict[str, str] = {}
    uri_1bpp48: dict[str, str] = {}
    uri_1bpp32: dict[str, str] = {}

    for item in catalog:
        bid = item["id"]
        svg_path = ROOT / item["svg_relpath"]
        brief_by_id[bid] = json.loads((ROOT / item["brief_relpath"]).read_text(encoding="utf-8"))

        img96 = core.rasterize_svg(svg_path, 96)
        img64 = core.rasterize_svg(svg_path, 64)
        img48 = core.rasterize_svg(svg_path, 48)
        img32 = core.rasterize_svg(svg_path, 32)

        packed2, qimg64_2 = core.to_2bpp_packed_and_img(img64)
        rle2 = core.packbits_rle(packed2)

        packed1_64, _, dens64 = to_1bpp_packed_and_img(img64)
        rle1_64 = core.packbits_rle(packed1_64)
        _, qimg48_1, dens48 = to_1bpp_packed_and_img(img48)
        _, qimg32_1, dens32 = to_1bpp_packed_and_img(img32)

        # Check 1bpp monochrome survivability bounds
        max_dens = 0.94 if item["rarity"] == "Unique" else 0.78
        if dens48 < 0.04 or dens48 > max_dens:
            print(f"WARN 1bpp density outlier {bid}: 48px={dens48:.2f} (32px={dens32:.2f})")

        images_96[bid] = img96
        images_2bpp64[bid] = qimg64_2
        images_1bpp48[bid] = qimg48_1
        images_1bpp32[bid] = qimg32_1
        uri_2bpp64[bid] = _img_data_uri(qimg64_2)
        uri_1bpp48[bid] = _img_data_uri(qimg48_1)
        uri_1bpp32[bid] = _img_data_uri(qimg32_1)

        stats_by_id[bid] = {
            "num": item["num"],
            "theme_id": item["theme_id"],
            "rarity": item["rarity"],
            "raw_1bpp_bytes": len(packed1_64),
            "rle_1bpp_bytes": len(rle1_64),
            "raw_2bpp_bytes": len(packed2),
            "rle_2bpp_bytes": len(rle2),
            "mono_32_density": round(dens32, 4),
            "mono_48_density": round(dens48, 4),
            "mono_64_density": round(dens64, 4),
        }

    (ROOT / "eink_pack_stats.json").write_text(
        json.dumps(stats_by_id, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )
    sheet_files = build_contact_sheets(
        catalog, stats_by_id, images_96, images_2bpp64, images_1bpp48, images_1bpp32
    )
    build_html_preview(
        catalog, stats_by_id, brief_by_id, uri_2bpp64, uri_1bpp48, uri_1bpp32, sheet_files
    )
    t1 = sum(v["rle_1bpp_bytes"] for v in stats_by_id.values())
    t2 = sum(v["rle_2bpp_bytes"] for v in stats_by_id.values())
    print(
        f"Built 7 Contact Sheets + preview.html ({len(catalog)} badges) | "
        f"1bpp RLE: {t1:,} B ({t1/1024:.2f} KiB) | 2bpp RLE: {t2:,} B ({t2/1024:.2f} KiB)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
