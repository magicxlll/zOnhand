# Gemini / Antigravity Context — zOnhand

- Read `AGENTS.md`, `Project_memory.md`, and `.claude/rules/project-rules.md` first before inspecting or editing code.
- On session start (or `"đọc memory dự án và <yêu cầu>"`), run Git Drift Guard (`git branch --show-current`, `git status --short`, `git rev-list --left-right --count origin/main...HEAD`) and read `Project_memory.md`.
- Always query shared zApp ecosystem standards, UI DNA, TTS/audio patterns, and cross-app lessons cleanly with:
  `zapp-brain query "<topic>" --budget 1500`
  (Use `zapp-brain read <slug>` only when you need the full atomic note.)
- Never hardcode secrets, tokens, or absolute machine paths into repo files or brain notes.
- Never break existing Git hooks, simulator Makefiles (`sim/dpReader-sim/Makefile`), or read-only `vendor/` rules.
- **4-Family E-Ink Icon Law:** Whenever updating icons or firmware UI/UX, enforce strict zone classification: **Lucide** (Status bar: Pin, Wi-Fi, BT, Clock), **Phosphor Fill/Duotone** (Bottom Nav, Library, Reading, Achievements), **Tabler** (Detailed Settings & Reader Layout: Font, Margins, Frontlight, Refresh), **Pixelarticons** (Small Popups/Dialogs/Lock & Power-saving/Power states; rasterized Nearest-Neighbor 1-bit with zero AA), and regenerate via `python3 firmware/zonhand-os/tools/gen_ui_icons.py --board all`.
- **Golden Real-Device Build & Flash Law (`Project_memory.md` §9):** Always build with `ESP-IDF v6.1` (`16 MB DIO @ 80 MHz`, `PROJECT_NAME="Kiikoread_Metalio_S31"`), keep **`256 KiB NVS @ 0xFB0000`**, forbid stack buffers `> 512 B`, pass `verify_zonhand_release.py` + RISC-V ELF full-prologue stack audit (`boot < 10 KB`, `per-fn < 4 KB`), and keep Web Serial default **`115,200 baud (Stub)`** (`460,800` fails on real Metalio 4.7 Plus).
- Assign a sequential pre-release debug version after every debug/dev session starting at **`zOnhand v0.0.1`** (`v0.0.2`, `v0.0.3`…), log it in `docs/DEBUG_LOG.md`, and report `Debug Build: zOnhand vX.Y.Z` (keep `PROJECT_NAME = "Kiikoread_Metalio_S31"` for OTA).
- After every debug fix, milestone, or session end:
  1. Record the root cause and fix in `docs/LESSONS_LEARNED.md` (add `[GLOBAL:uiux|audio|git|security]` for cross-app lessons) and update `Project_memory.md`.
  2. Sync to `$HOME/.zapp-brain/05-Apps-Knowledge/zonhand/` via `bash scripts/sync_to_brain.sh` (or `zapp-brain learn --app zonhand --promote-global ...` for shared lessons).
