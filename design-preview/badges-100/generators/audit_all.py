#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Run logo-design-skill svg_audit.py across all 100 generated badge SVGs."""
from __future__ import annotations

import json
import sys
from collections import Counter
from pathlib import Path

SKILL_SCRIPTS = Path("/Volumes/ZMac1TB/Users/vietph/.gemini/config/skills/logo-design/scripts")
sys.path.insert(0, str(SKILL_SCRIPTS))
sys.dont_write_bytecode = True

import svg_audit  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]


def main() -> int:
    catalog = json.loads((ROOT / "catalog_100.json").read_text(encoding="utf-8"))
    fail_cnt = 0
    warn_codes: Counter[str] = Counter()
    info_codes: Counter[str] = Counter()
    scores = []
    warn_examples = []

    for item in catalog:
        p = ROOT / item["svg_relpath"]
        res = svg_audit.audit(str(p))
        scores.append(res["score"])
        for f in res["findings"]:
            if f["level"] == "FAIL":
                fail_cnt += 1
                print(f"FAIL {item['id']}: {f['code']} - {f['message']}")
            elif f["level"] == "WARN":
                warn_codes[f["code"]] += 1
                if len(warn_examples) < 25:
                    warn_examples.append((item["num"], item["id"], f["code"], f["message"]))
            else:
                info_codes[f["code"]] += 1

    print(f"Audited: {len(catalog)} SVGs | FAIL: {fail_cnt} | Avg score: {sum(scores)/len(scores):.1f}/100 | Min score: {min(scores)}/100")
    print("WARN summary:", dict(warn_codes))
    print("INFO summary:", dict(info_codes))
    for num, bid, code, msg in warn_examples:
        print(f"  WARN #{num:03d} {bid} [{code}]: {msg}")
    return 1 if fail_cnt > 0 else 0


if __name__ == "__main__":
    raise SystemExit(main())
