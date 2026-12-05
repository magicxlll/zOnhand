#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Generate all 100 zOnhand badge SVGs + catalog_100.json inside design-preview/badges-100/."""
from __future__ import annotations

import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
OUT_ROOT = HERE.parent
sys.path.insert(0, str(HERE))

from badge_core import THEMES, render_badge_svg  # noqa: E402
from theme_morning_desk import BADGES_MORNING_DESK  # noqa: E402
from theme_rain_library import BADGES_RAIN_LIBRARY  # noqa: E402
from theme_old_bookshop import BADGES_OLD_BOOKSHOP  # noqa: E402
from theme_night_train import BADGES_NIGHT_TRAIN  # noqa: E402
from theme_between_pages_garden import BADGES_GARDEN  # noqa: E402

ALL_THEME_GROUPS = [
    (THEMES[0], BADGES_MORNING_DESK),
    (THEMES[1], BADGES_RAIN_LIBRARY),
    (THEMES[2], BADGES_OLD_BOOKSHOP),
    (THEMES[3], BADGES_NIGHT_TRAIN),
    (THEMES[4], BADGES_GARDEN),
]


def main() -> int:
    svg_dir = OUT_ROOT / "svg"
    catalog = []

    for (theme_id, theme_title, theme_num), items in ALL_THEME_GROUPS:
        tdir = svg_dir / theme_id
        tdir.mkdir(parents=True, exist_ok=True)
        for num, bid, name, rarity, slot, art_fn in items:
            svg_src = render_badge_svg(bid, name, theme_id, rarity, art_fn)
            svg_path = tdir / f"{num:03d}_{bid}.svg"
            svg_path.write_text(svg_src, encoding="utf-8")
            catalog.append({
                "num": num,
                "id": bid,
                "name": name,
                "rarity": rarity,
                "slot": slot,
                "theme_id": theme_id,
                "theme_title": theme_title,
                "theme_num": theme_num,
                "svg_relpath": str(svg_path.relative_to(OUT_ROOT)),
                "svg_bytes": len(svg_src.encode("utf-8")),
            })

    (OUT_ROOT / "catalog_100.json").write_text(
        json.dumps(catalog, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8",
    )
    print(f"Generated {len(catalog)} badges across {len(ALL_THEME_GROUPS)} themes -> {OUT_ROOT}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
