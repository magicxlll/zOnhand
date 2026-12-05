#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Generate all 108 Content Pack Expansion SVGs, DesignBriefs & catalog_108.json."""
from __future__ import annotations

import json
import sys
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(HERE))

from badge_core import RARITY_VI, build_design_brief, render_badge_svg  # noqa: E402
import theme_book_genres  # noqa: E402
import theme_magic_kit  # noqa: E402
import theme_original_arcana  # noqa: E402
import theme_reading_rituals  # noqa: E402
import theme_vietnam_landmarks  # noqa: E402
import theme_world_landmarks  # noqa: E402


COLLECTIONS = [
    theme_book_genres,
    theme_reading_rituals,
    theme_original_arcana,
    theme_magic_kit,
    theme_vietnam_landmarks,
    theme_world_landmarks,
]


def main() -> int:
    svg_root = ROOT / "svg"
    brief_root = ROOT / "design-briefs"
    brief_root.mkdir(parents=True, exist_ok=True)

    catalog: list[dict] = []
    global_num = 0
    seen_ids: set[str] = set()

    for mod in COLLECTIONS:
        for b in mod.BADGES:
            bid = b["id"]
            if bid in seen_ids:
                raise RuntimeError(f"Duplicate badge id: {bid}")
            seen_ids.add(bid)
            global_num += 1

            svg_text = render_badge_svg(bid, b["name"], b["rarity"], b["art_fn"])
            rel_svg = f"svg/{b['theme_id']}/{global_num:03d}_{bid}.svg"
            svg_path = ROOT / rel_svg
            svg_path.parent.mkdir(parents=True, exist_ok=True)
            svg_path.write_text(svg_text, encoding="utf-8")

            brief = build_design_brief(
                asset_id=bid,
                working_name=b["name"],
                theme_id=b["theme_id"],
                rarity=b["rarity"],
                category=b["category"],
                one_line_concept=b["one_line_concept"],
                user_meaning=b["unlock_story"],
                visual_metaphor=b["visual_metaphor"],
                primary_silhouette=b["primary_silhouette"],
                secondary_detail=b["secondary_detail"],
                negative_space=b["negative_space"],
                unlock_rule_ref=b["unlock_rule_ref"],
                unlock_story=b["unlock_story"],
                slot_types=b["slot_types"],
                svg_text=svg_text,
                ip_safety_note=b.get(
                    "ip_safety_note",
                    "100% original geometric design; zero franchise logos, names, crests, or key art.",
                ),
                avoid_list=b.get("avoid_list"),
            )

            rel_brief = f"design-briefs/{bid}.json"
            if b["category"] == "landmark":
                brief["landmark_definition"] = {
                    "landmark_id": bid,
                    "region": b["region"],
                    "display_name_vi": b["display_name_vi"],
                    "display_name_en": b["display_name_en"],
                    "generic_cue": b["generic_cue"],
                    "one_line_concept": b["one_line_concept"],
                    "silhouette_notes": b["silhouette_notes"],
                    "avoid_notes": b["avoid_notes"],
                    "ip_safety_note": b["ip_safety_note"],
                    "unlock_rule": b["unlock_rule_ref"],
                    "design_brief_ref": rel_brief,
                }

            (ROOT / rel_brief).write_text(
                json.dumps(brief, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
            )

            entry = {
                "num": global_num,
                "local_num": b["num"],
                "id": bid,
                "name": b["name"],
                "rarity": b["rarity"],
                "rarity_vi": RARITY_VI[b["rarity"]],
                "slot": b["slot"],
                "slot_types": b["slot_types"],
                "category": b["category"],
                "theme_id": b["theme_id"],
                "theme_title": b["theme_title"],
                "theme_num": b["theme_num"],
                "unlock_rule_ref": b["unlock_rule_ref"],
                "unlock_story": b["unlock_story"],
                "svg_relpath": rel_svg,
                "brief_relpath": rel_brief,
                "svg_bytes": len(svg_text.encode("utf-8")),
                "checksum": brief["checksum"],
            }
            if b["category"] == "landmark":
                entry["display_name_en"] = b["display_name_en"]
                entry["region"] = b["region"]
            catalog.append(entry)

    out_cat = ROOT / "catalog_108.json"
    out_cat.write_text(json.dumps(catalog, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"Generated {len(catalog)} badges + DesignBriefs -> {out_cat}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
