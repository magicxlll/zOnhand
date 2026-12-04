/* SPDX-License-Identifier: Apache-2.0 */
#include "z_store.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define Z_STORE_MAGIC 0x5A494E4Bu /* 'ZINK' */
#define Z_STORE_SCHEMA_VER 1u

static char s_root_dir[256] = "/sdcard/.zonhand_ink";
static z_store_state_t s_state;
static z_store_recovery_info_t s_rec_info;

void z_store_set_root_dir(const char *dir) {
    if (dir && dir[0]) {
        snprintf(s_root_dir, sizeof(s_root_dir), "%s", dir);
    }
}

const char *z_store_root_dir(void) {
    return s_root_dir;
}

uint32_t z_store_crc32(const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= p[i];
        for (int b = 0; b < 8; ++b) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

static uint32_t hash_idem(const char *key) {
    if (!key || !key[0]) return 0u;
    uint32_t h = z_store_crc32(key, strnlen(key, Z_STORE_MAX_IDEM_KEY));
    return h ? h : 1u;
}

static void ensure_dir_exists(const char *path) {
    char tmp[256];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *p = tmp + 1; *p; ++p) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

static void init_default_state(z_store_state_t *st) {
    memset(st, 0, sizeof(*st));
    st->magic = Z_STORE_MAGIC;
    st->schema_version = Z_STORE_SCHEMA_VER;
    st->rng_state = 0x9E3779B9u;
    for (uint8_t t = 0; t < Z_THEME_COUNT; ++t) {
        for (uint8_t s = 0; s < Z_STORE_EQUIP_SLOTS; ++s) {
            st->equipped_items[t][s] = 0xFFFFu;
        }
    }
    st->theme_visited_mask = 0x01u; /* Starting theme 0 already active */
}

static bool state_crc_valid(const z_store_state_t *st) {
    if (!st || st->magic != Z_STORE_MAGIC || st->schema_version != Z_STORE_SCHEMA_VER) return false;
    uint32_t expected = z_store_crc32(st, offsetof(z_store_state_t, crc32));
    return expected == st->crc32 && st->ink >= 0 && st->sealed_tickets >= 0 && st->fragments >= 0;
}

static bool event_crc_valid(const z_store_event_t *evt) {
    if (!evt || evt->schema_version != Z_STORE_SCHEMA_VER) return false;
    uint32_t expected = z_store_crc32(evt, offsetof(z_store_event_t, crc32));
    return expected == evt->crc32;
}

bool z_store_has_idempotency(const char *key) {
    if (!key || !key[0]) return false;
    uint32_t h = hash_idem(key);
    for (size_t i = 0; i < Z_STORE_IDEMPOTENCY_HIST; ++i) {
        if (s_state.idem_hashes[i] == h) return true;
    }
    return false;
}

static void record_idempotency(z_store_state_t *st, const char *key) {
    if (!key || !key[0]) return;
    uint32_t h = hash_idem(key);
    st->idem_hashes[st->idem_head % Z_STORE_IDEMPOTENCY_HIST] = h;
    st->idem_head = (uint16_t)((st->idem_head + 1u) % Z_STORE_IDEMPOTENCY_HIST);
}

static void apply_event_to_state(z_store_state_t *st, const z_store_event_t *evt) {
    record_idempotency(st, evt->idempotency_key);
    st->event_seq++;

    switch ((z_event_type_t)evt->event_type) {
        case Z_EVT_READING_SESSION: {
            uint32_t active_mins = (uint32_t)(evt->arg_a > 0 ? evt->arg_a : 0);
            uint32_t ink_awarded = (uint32_t)(evt->arg_b > 0 ? evt->arg_b : 0);
            uint32_t day = (uint32_t)(evt->arg_c > 0 ? evt->arg_c : 0);
            st->total_sessions++;
            st->total_active_mins += active_mins;
            if (day > 0) {
                if (st->today_day != day) {
                    if (st->last_read_day + 1u == day) st->current_streak++;
                    else if (st->last_read_day != day) st->current_streak = 1u;
                    st->today_day = day;
                    st->today_time_ink = 0;
                    st->today_active_mins = 0;
                }
                st->last_read_day = day;
                st->today_active_mins += active_mins;
                st->today_time_ink += ink_awarded;
            }
            st->ink += (int32_t)ink_awarded;
            st->total_ink_earned += ink_awarded;
            break;
        }
        case Z_EVT_CHAPTER_DONE:
            st->total_chapters++;
            if (evt->arg_a > 0) {
                st->ink += evt->arg_a;
                st->total_ink_earned += (uint32_t)evt->arg_a;
            }
            break;
        case Z_EVT_BOOK_DONE:
            st->total_books_finished++;
            if (evt->arg_a > 0) {
                st->ink += evt->arg_a;
                st->total_ink_earned += (uint32_t)evt->arg_a;
            }
            break;
        case Z_EVT_RETURN_BONUS:
        case Z_EVT_THEME_BONUS:
        case Z_EVT_COLLECTION_DONE:
            if (evt->event_type == Z_EVT_THEME_BONUS && evt->arg_b >= 0 && evt->arg_b < (int32_t)Z_THEME_COUNT) {
                st->theme_visited_mask |= (uint8_t)(1u << (unsigned)evt->arg_b);
            }
            if (evt->event_type == Z_EVT_COLLECTION_DONE && evt->arg_b >= 0 && evt->arg_b < (int32_t)Z_THEME_COUNT) {
                st->collection_done_mask |= (uint8_t)(1u << (unsigned)evt->arg_b);
            }
            if (evt->arg_a > 0) {
                st->ink += evt->arg_a;
                st->total_ink_earned += (uint32_t)evt->arg_a;
            }
            break;
        case Z_EVT_ACHIEVEMENT:
            if (evt->arg_a >= 0 && evt->arg_a < Z_STORE_BADGE_COUNT && evt->arg_b > 0) {
                if (st->badge_tiers[evt->arg_a] < (uint8_t)evt->arg_b) {
                    st->badge_tiers[evt->arg_a] = (uint8_t)evt->arg_b;
                }
            }
            if (evt->arg_c > 0) {
                st->ink += evt->arg_c;
                st->total_ink_earned += (uint32_t)evt->arg_c;
            }
            break;
        case Z_EVT_MINT_TICKET:
            while (st->ink >= 60) {
                st->ink -= 60;
                st->sealed_tickets += 1;
            }
            break;
        case Z_EVT_OPEN_PACK: {
            uint16_t item_idx = (uint16_t)evt->arg_a;
            int32_t frag_gain = evt->arg_b;
            bool is_rare_plus = (evt->arg_c & 1) != 0;
            bool is_new = (evt->arg_c & 2) != 0;
            if (st->sealed_tickets > 0) st->sealed_tickets--;
            st->total_pulls++;
            if (item_idx < Z_PACK_ITEM_COUNT) {
                const z_item_def_t *def = z_content_item(item_idx);
                if (def && def->rarity == Z_RARITY_UNIQUE) {
                    if (st->item_qty[item_idx] == 0) st->item_qty[item_idx] = 1;
                } else {
                    st->item_qty[item_idx]++;
                }
            }
            if (frag_gain > 0) st->fragments += frag_gain;
            st->pity_rare = is_rare_plus ? 0u : (st->pity_rare + 1u);
            st->pity_new = is_new ? 0u : (st->pity_new + 1u);
            break;
        }
        case Z_EVT_CHOICE_PICK: {
            uint16_t item_idx = (uint16_t)evt->arg_a;
            if (item_idx < Z_PACK_ITEM_COUNT) {
                st->item_qty[item_idx]++;
            }
            st->choice_pending = false;
            st->pity_new = 0u;
            break;
        }
        case Z_EVT_CRAFT_FRAGMENT: {
            uint16_t item_idx = (uint16_t)evt->arg_a;
            int32_t cost = evt->arg_b;
            if (item_idx < Z_PACK_ITEM_COUNT && cost > 0 && st->fragments >= cost) {
                st->fragments -= cost;
                st->item_qty[item_idx]++;
            }
            break;
        }
        case Z_EVT_EQUIP_ITEM: {
            uint8_t theme = (uint8_t)evt->arg_a;
            uint8_t slot = (uint8_t)evt->arg_b;
            uint16_t item_idx = (uint16_t)evt->arg_c;
            if (theme < Z_THEME_COUNT && slot < Z_STORE_EQUIP_SLOTS) {
                st->equipped_items[theme][slot] = item_idx;
            }
            break;
        }
        case Z_EVT_SET_THEME:
            if (evt->arg_a >= 0 && evt->arg_a < (int32_t)Z_THEME_COUNT) {
                st->active_theme = (uint8_t)evt->arg_a;
            }
            break;
        case Z_EVT_PIN_BOOK:
            snprintf(st->pinned_book_path, sizeof(st->pinned_book_path), "%s", evt->text_a);
            break;
        default:
            break;
    }
    if (st->ink < 0) st->ink = 0;
    if (st->sealed_tickets < 0) st->sealed_tickets = 0;
    if (st->fragments < 0) st->fragments = 0;
}

bool z_store_save_snapshot(void) {
    ensure_dir_exists(s_root_dir);
    s_state.magic = Z_STORE_MAGIC;
    s_state.schema_version = Z_STORE_SCHEMA_VER;
    s_state.crc32 = z_store_crc32(&s_state, offsetof(z_store_state_t, crc32));

    char tmp_path[300], final_path[300];
    snprintf(tmp_path, sizeof(tmp_path), "%s/snapshot.tmp", s_root_dir);
    snprintf(final_path, sizeof(final_path), "%s/snapshot.bin", s_root_dir);

    FILE *f = fopen(tmp_path, "wb");
    if (!f) return false;
    size_t w = fwrite(&s_state, 1, sizeof(s_state), f);
    fflush(f);
    fsync(fileno(f));
    fclose(f);
    if (w != sizeof(s_state)) {
        unlink(tmp_path);
        return false;
    }
    if (rename(tmp_path, final_path) != 0) {
        unlink(tmp_path);
        return false;
    }
    return true;
}

z_store_recovery_info_t z_store_init_and_recover(void) {
    memset(&s_rec_info, 0, sizeof(s_rec_info));
    ensure_dir_exists(s_root_dir);
    init_default_state(&s_state);

    char snap_path[300], j_path[300];
    snprintf(snap_path, sizeof(snap_path), "%s/snapshot.bin", s_root_dir);
    snprintf(j_path, sizeof(j_path), "%s/journal.bin", s_root_dir);

    bool snap_exists = false;
    bool snap_valid = false;
    FILE *fs = fopen(snap_path, "rb");
    if (fs) {
        snap_exists = true;
        z_store_state_t loaded;
        if (fread(&loaded, 1, sizeof(loaded), fs) == sizeof(loaded) && state_crc_valid(&loaded)) {
            s_state = loaded;
            snap_valid = true;
            s_rec_info.snapshot_loaded = true;
        }
        fclose(fs);
    }

    bool journal_exists = false;
    bool journal_had_valid = false;
    FILE *fj = fopen(j_path, "r+b");
    if (fj) {
        journal_exists = true;
        fseek(fj, 0, SEEK_END);
        long total_bytes = ftell(fj);
        fseek(fj, 0, SEEK_SET);
        long valid_end = 0;

        z_store_event_t evt;
        while (fread(&evt, 1, sizeof(evt), fj) == sizeof(evt)) {
            if (!event_crc_valid(&evt)) {
                break;
            }
            journal_had_valid = true;
            valid_end += (long)sizeof(evt);
            if (!z_store_has_idempotency(evt.idempotency_key)) {
                apply_event_to_state(&s_state, &evt);
                s_rec_info.replayed_events++;
            }
        }

        if (total_bytes > valid_end) {
            s_rec_info.truncated_tail_bytes = (uint32_t)(total_bytes - valid_end);
            fflush(fj);
            ftruncate(fileno(fj), valid_end);
        }
        fclose(fj);
    }

    if (snap_exists && !snap_valid && (!journal_exists || !journal_had_valid)) {
        /* Both snapshot and journal corrupt: enter Recovery UI without wiping files */
        s_rec_info.recovery_needed = true;
    } else if (s_rec_info.replayed_events > 0 || !snap_exists) {
        (void)z_store_save_snapshot();
    }

    s_rec_info.initialized = true;
    return s_rec_info;
}

const z_store_state_t *z_store_state(void) {
    return &s_state;
}

z_store_state_t *z_store_mutable_state_for_commit(void) {
    return &s_state;
}

bool z_store_is_recovery_needed(void) {
    return s_rec_info.recovery_needed;
}

bool z_store_begin_event(z_store_event_t *evt, z_event_type_t type,
                         const char *source, const char *idem_key,
                         uint64_t created_at_ms, uint64_t monotonic_ms) {
    if (!evt) return false;
    memset(evt, 0, sizeof(*evt));
    evt->event_type = (uint16_t)type;
    evt->schema_version = Z_STORE_SCHEMA_VER;
    evt->created_at_ms = created_at_ms;
    evt->device_monotonic_ms = monotonic_ms;
    snprintf(evt->event_id, sizeof(evt->event_id), "evt_%08x", (unsigned)(s_state.event_seq + 1u));
    snprintf(evt->source, sizeof(evt->source), "%s", source ? source : "core");
    snprintf(evt->idempotency_key, sizeof(evt->idempotency_key), "%s", idem_key ? idem_key : "");
    return true;
}

bool z_store_commit_event(const z_store_event_t *evt_in) {
    if (!evt_in) return false;
    if (evt_in->idempotency_key[0] && z_store_has_idempotency(evt_in->idempotency_key)) {
        return false; /* Idempotent no-op */
    }

    ensure_dir_exists(s_root_dir);
    z_store_event_t evt = *evt_in;
    evt.schema_version = Z_STORE_SCHEMA_VER;
    evt.crc32 = z_store_crc32(&evt, offsetof(z_store_event_t, crc32));

    char j_path[300];
    snprintf(j_path, sizeof(j_path), "%s/journal.bin", s_root_dir);
    FILE *fj = fopen(j_path, "ab");
    if (!fj) return false;
    size_t w = fwrite(&evt, 1, sizeof(evt), fj);
    fflush(fj);
    fsync(fileno(fj));
    fclose(fj);
    if (w != sizeof(evt)) return false;

    apply_event_to_state(&s_state, &evt);
    return z_store_save_snapshot();
}

void z_store_reset_all(void) {
    ensure_dir_exists(s_root_dir);
    char snap_path[300], j_path[300];
    snprintf(snap_path, sizeof(snap_path), "%s/snapshot.bin", s_root_dir);
    snprintf(j_path, sizeof(j_path), "%s/journal.bin", s_root_dir);
    unlink(snap_path);
    unlink(j_path);
    init_default_state(&s_state);
    s_rec_info.recovery_needed = false;
    (void)z_store_save_snapshot();
}
