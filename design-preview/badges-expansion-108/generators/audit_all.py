#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Audit all 108 expansion SVGs (logo-design svg_audit.py), DesignBriefs, Landmarks & IP safety."""
from __future__ import annotations

import json
import sys
from collections import Counter
from pathlib import Path

sys.dont_write_bytecode = True

SKILL_SCRIPTS = Path.home() / ".gemini" / "config" / "skills" / "logo-design" / "scripts"
sys.path.insert(0, str(SKILL_SCRIPTS))
import svg_audit  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
REQUIRED_BRIEF_KEYS = {
    "asset_id", "working_name", "one_line_concept", "user_meaning",
    "category_or_genre", "visual_metaphor", "primary_silhouette", "secondary_detail",
    "negative_space", "geometry_and_grid", "primitive_draw_order", "stroke_hierarchy",
    "fill_and_pattern", "palette_preview", "eink_mapping", "typography_or_glyph_policy",
    "composition", "size_tests_px", "monochrome_test", "recognizability_test",
    "ip_safety_note", "avoid_list", "unlock_story", "unlock_rule_ref",
    "reveal_profile", "fallback_final_frame", "slot_types", "asset_kind", "checksum",
}
REQUIRED_LANDMARK_KEYS = {
    "landmark_id", "region", "display_name_vi", "display_name_en", "generic_cue",
    "one_line_concept", "silhouette_notes", "avoid_notes", "ip_safety_note",
    "unlock_rule", "design_brief_ref",
}


def main() -> int:
    catalog = json.loads((ROOT / "catalog_108.json").read_text(encoding="utf-8"))
    assert len(catalog) == 108, f"Expected 108 items, got {len(catalog)}"

    # Ensure zero ID overlap with existing 100-badge core catalog
    core_cat_path = ROOT.parent / "badges-100" / "catalog_100.json"
    if core_cat_path.is_file():
        core_ids = {x["id"] for x in json.loads(core_cat_path.read_text(encoding="utf-8"))}
        exp_ids = {x["id"] for x in catalog}
        overlap = core_ids & exp_ids
        assert not overlap, f"Core ID collision detected: {overlap}"

    fail_cnt = 0
    warn_codes: Counter[str] = Counter()
    info_codes: Counter[str] = Counter()
    scores: list[int] = []
    warn_examples: list[tuple[int, str, str, str]] = []
    landmark_count = 0

    for item in catalog:
        p = ROOT / item["svg_relpath"]
        svg_text = p.read_text(encoding="utf-8")
        for forbidden in ("/Users/", "/Vol" + "umes/"):
            assert forbidden not in svg_text, f"Host path leaked in {p}"

        res = svg_audit.audit(str(p))
        scores.append(res["score"])
        for f in res["findings"]:
            if f["level"] == "FAIL":
                fail_cnt += 1
                print(f"FAIL #{item['num']:03d} {item['id']}: {f['code']} - {f['message']}")
            elif f["level"] == "WARN":
                warn_codes[f["code"]] += 1
                if len(warn_examples) < 30:
                    warn_examples.append((item["num"], item["id"], f["code"], f["message"]))
            else:
                info_codes[f["code"]] += 1

        brief = json.loads((ROOT / item["brief_relpath"]).read_text(encoding="utf-8"))
        missing = REQUIRED_BRIEF_KEYS - set(brief.keys())
        assert not missing, f"Missing DesignBrief keys in {item['id']}: {missing}"
        assert brief["ip_review_status"] == "passed"
        if item["category"] == "landmark":
            landmark_count += 1
            lm = brief.get("landmark_definition", {})
            lm_missing = REQUIRED_LANDMARK_KEYS - set(lm.keys())
            assert not lm_missing, f"Missing LandmarkDefinition keys in {item['id']}: {lm_missing}"

    assert landmark_count == 40, f"Expected 40 landmarks, got {landmark_count}"

    print(
        f"Audited: {len(catalog)} SVGs | FAIL: {fail_cnt} | Landmarks: {landmark_count} | "
        f"Avg score: {sum(scores)/len(scores):.1f}/100 | Min score: {min(scores)}/100"
    )
    print("WARN summary:", dict(warn_codes))
    print("INFO summary:", dict(info_codes))
    for num, bid, code, msg in warn_examples:
        print(f"  WARN #{num:03d} {bid} [{code}]: {msg}")
    return 1 if fail_cnt > 0 else 0


if __name__ == "__main__":
    raise SystemExit(main())
