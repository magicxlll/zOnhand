# Bundled Font & Icon Licenses (`firmware/zonhand-os`)

## Embedded Fonts (`main/assets/`)
1. **`builtin.ttf`** — Subset of **Noto Sans / Source Han Sans** (758 glyphs covering full Latin + Vietnamese diacritics `Ă Â Đ Ê Ô Ơ Ư` and combining/precomposed tones).
   - License: **SIL Open Font License 1.1** (`OFL-Noto.txt`).
2. **`Bitter-Medium.ttf`** — Editorial serif display face (977 glyphs covering Latin + Vietnamese).
   - License: **SIL Open Font License 1.1** (`OFL-Bitter.txt`).
3. **Optional SD Card Fonts (`/sdcard/fonts/`)**:
   - Supports user-placed `BeVietnamPro-*.ttf` and `Literata-*.ttf` (SIL OFL 1.1) loaded lazily via `ttf_font.c` / `z_font_service.c` with strict fallback to `builtin.ttf` so missing SD or OS fonts never break UI rendering.

## UI Icon Families (`tools/icons/`, compiled into `ui_icons.h`)
- **Lucide Icons** (`lucide/`): **ISC License** — Status bar icons (Battery, Wi-Fi, Bluetooth, Clock).
- **Phosphor Icons** (`phosphor/`): **MIT License** — Bottom navigation rail (`Fill` & `Duotone`), Library, Reading, Achievements.
- **Tabler Icons** (`tabler/`): **MIT License** — Detailed Settings & Reader Layout controls.
- **Pixelarticons** (`pixelarticons/`): **MIT License** — Popups, Dialogs, Lock badges, Power-saving/Power states (1-bit nearest-neighbor, zero AA).
- Full third-party notices: see `firmware/zonhand-os/THIRD_PARTY_NOTICES.md`.
