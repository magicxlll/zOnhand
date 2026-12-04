# zOnhand_ink — Implementation Plan & Architecture Map

> **Branch:** `zOnhand_ink` (Firmware `v3.0.0-ink`)  
> **Hardware Target:** Metalio E-Ink 4 Plus (`esp32s31`, 684×1216 portrait, 16 MB Flash, dual 5 MiB OTA)  
> **Specs:** `zEink/zOnhand-FW-SPEC.md` & `zEink/zOnhand-AI-IMPLEMENTATION-PROMPT.md`

---

## 1. Inherited Proven Foundation (`firmware/zonhand-os/`)
`zOnhand_ink` forks and preserves the proven hardware/anti-brick core from `dpReader31` + `zOnhand OS v2.5`:
- **Anti-brick boot & flash layout:** Exact `boards/metalio47/partitions.csv` (two 5 MiB OTA slots `ota_0`/`ota_1`, `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`, `pico_ota_confirm_running()` only after HW/display/touch succeed, `app_boot_recovery` for interrupted books).
- **Zero-USB OTA compatibility:** `esp_app_desc.project_name = "Kiikoread_Metalio_S31"`, `chip_id = 32`, `flash_mode = DIO`.
- **Inherited zOnhand features preserved:**
  - **TTS 3-tier + Plan C (`zonhand_audio`, `ztts_engine.c`, `app_tts_player.c`)**: Edge Neural MP3 (`Z-Hub`), Gemini TTS, offline `vtts`, Studio `.mp3+.sync.json`, `BH1098G` Bluetooth audio.
  - **Z-Truyen Online & 16-Gray Comic (`zhub_client.c`, `app_ztruyen.c`, `app_comic.c`)**: Cloud/LAN gateway, `.cbz` manga/comic reader.
  - **AI Assistant & Chapter Recap (`zai_client.c`, `app_ai_assistant.c`, `zrecap_chapter.c`)**: BYOK Gemini/Groq, non-spoiler chapter recap.
  - **Display & Reading Core (`display.c`, `app_book.c`, `ttf_font.c`, `ui_zen_theme.c`)**: 11-level Zen contrast, auto warm/cool frontlight, EPUB/TXT/PDF reader, KOSync, OPDS, Wi-Fi transfer.

---

## 2. New `zOnhand_ink` Layered Modules & Attachment Points

```text
firmware/zonhand-os/main/ink/
├── platform/
│   ├── z_display_profile.h    # TargetDisplayProfile (684x1216, safe rects, budgets)
│   ├── z_display_port.{h,c}   # EpdiyDisplayPort boundary + EPDiy adapter + MockEpdiyDisplay
│   └── z_refresh_sched.{h,c}  # Dirty rect union/align, ghost counter, PowerSaver/ReducedMotion
├── renderer/
│   ├── z_renderer.{h,c}       # NativeCanvas (0 heap alloc, integer px, 1bpp/4bpp, hatch/dot/poly)
│   ├── z_font_service.{h,c}   # FontService (UTF-8, VN combining marks, bounded glyph metrics)
│   └── z_primitives.{h,c}     # Deterministic PrimitiveAsset/PackedBitmap + R0..R4 reveal frames
├── core/
│   ├── z_content_pack_data.h  # Generated .rodata 5 themes / 100 items from content/items_v1.json
│   ├── z_content_pack.{h,c}   # ContentRegistry & asset budget/checksum validator
│   ├── z_store.{h,c}          # Append-only CRC32 journal, idempotency, atomic snapshot, recovery
│   ├── z_reading_engine.{h,c} # Session state machine, monotonic guard, 120s idle, >=8m valid
│   ├── z_reward_engine.{h,c}  # Mực awards, 40/day time soft cap, 60 Mực -> 1 Phiếu niêm phong
│   ├── z_achievement.{h,c}    # Data-driven badges (Mầm..Di sản) + one-time medals
│   ├── z_luck_engine.{h,c}    # 58/27/11/4 odds, pity 5 Rare+ / 12 1-of-3 Choice, fragments, Unique
│   └── z_home_engine.{h,c}    # Hero priority, CoverPipeline (out-of-reader), 6-layer room resolver
└── ink_space/
    ├── z_ink_space_model.{h,c}# BookPost, Outbox, FeedCache <=48, privacy filter, drifting_alias
    └── z_ink_space_api.{h,c}  # HTTPS/libcurl client, bootstrap token, idempotency, offline queue

firmware/zonhand-os/main/apps/
└── app_ink_space.c            # Không gian Mực UI (/ink-space/feed, /book/<id>, /compose)

server/ink-space-worker/       # Cloudflare Worker + D1 migrations + R2 dedupe + 500-acct load test
```

### Key Attachment Boundaries
1. **Home (`main/apps/app_dashboard.c`)**: Renders native 684×1216 editorial bookplate Home (Masthead, Hero Cover without text overlay, Reading Strip, 6-layer interactive Room) + `HOME_GALLERY` (100-item 5-theme catalogue + Badges/Medals) + `HOME_LUCK_DESK` (Phiếu niêm phong, 1-of-3 Choice Pack, max 5-frame R0–R4 reveal) + preserved `HOME_RECAP`.
2. **Reader Isolation (`main/apps/app_book.c`)**: Calls `z_reading_engine_open_book()` on open, `z_reading_engine_on_activity()` (RAM-only timestamp update) on page turn, and `z_reading_engine_complete_and_settle()` ONLY on `book_on_exit()` / `free_book()`. Zero network, zero cover decode, zero LuckEngine, zero mid-reading economy flash commits during page turns.
3. **Navigation (`main/ui/ui_nav.c`, `main/app/app_registry.c`)**: 5-slot flat architectural ink rail (`Trang chủ | Thư viện | Mực | Z-Truyện | Hệ thống`), indices `0, 1, 9, 5, 3` (all existing app indices `0..8` preserved; Files reachable from Library & Settings).
4. **Flash Budget Guard**: `ota_0` limit is `5,242,880 B` (5 MiB). Target binary size for `v3.0.0-ink` must remain `< 4,800,000 B` (`> 440 KB` free headroom).

---

## 3. Risks & Mitigations
- **5 MiB `ota_0` overflow:** Keep 100-item content pack in compact `.rodata` structs (~18 KB) and reuse embedded `builtin.ttf` (758 VN glyphs) + optional SD fonts; avoid embedding additional large TTFs or RGBA assets.
- **Display scan line boundary (`UI_NAV_REFRESH_END = 1088`):** Enforce `ROOM` bottom `<= 1084` in `TargetDisplayProfile` so `display.c` `_Static_assert` and partial refresh bounds never collide.
- **Stack overflow (`24576 B` main task):** Keep `z_feed_cache_t`, `z_outbox_t`, and cover scratch buffers in static/PSRAM (`EXT_RAM_BSS_ATTR` or heap), never on stack.
- **No physical Metalio 4.7 board in dev:** Hardware timing/power gates are transparently reported as `UNVERIFIED`; all logic, renderer geometry, persistence, network idempotency, and 684×1216 visual rendering are verified via host tests, Cloudflare load tests, ESP-IDF compilation, and SDL2 simulator E2E.
