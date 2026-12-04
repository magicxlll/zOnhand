/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 */

#include "app_comic.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "app_registry.h"
#include "book_cover.h"
#include "display.h"
#include "e0470_epaper_waveform.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "read_pico_sd.h"
#include "ui_gesture.h"
#include "ui_kit.h"
#include "ui_menu.h"
#include "ui_nav.h"
#include "../net/zhub_client.h"
#include "../ui/ui_zen_theme.h"
#include "zip_reader.h"

static const char *TAG = "app_comic";

#define COMIC_W           UI_LOCK_WIDTH
#define COMIC_H           UI_LOCK_HEIGHT
#define COMIC_4BPP_BYTES  ((size_t)COMIC_W * COMIC_H / 2u)
#define COMIC_LOOKAHEAD_MIN_PSRAM (2u * 1024u * 1024u)
#define COMIC_GC16_EVERY  8
#define COMIC_FILES_MAX   64
#define COMIC_ROWS_PER_PAGE 7
#define COMIC_PATH_MAX    288
#define COMIC_RAW_MAX     (6u * 1024u * 1024u)

typedef enum {
    COMIC_SRC_NONE = 0,
    COMIC_SRC_CBZ,
    COMIC_SRC_ONLINE,
} comic_source_kind_t;

typedef struct {
    char name[128];
    char path[COMIC_PATH_MAX];
} comic_file_item_t;

typedef struct {
    int zip_index;
    const char *name;
} cbz_entry_ref_t;

typedef struct {
    int page_index;
    bool fit_width;
    uint8_t *packed_4bpp; /* COMIC_4BPP_BYTES in PSRAM */
} comic_page_buf_t;

/* Pending open requests */
static comic_source_kind_t s_req_kind = COMIC_SRC_NONE;
static char s_req_path[COMIC_PATH_MAX];
static char s_req_title[128];
static char s_req_source[64];
static char s_req_url[256];

/* Active session state */
static bool s_viewing = false;
static bool s_hud_visible = false;
static bool s_fit_width = false;
static comic_source_kind_t s_active_kind = COMIC_SRC_NONE;
static char s_title[128];
static char s_status_msg[128];
static int s_cur_idx = 0;
static int s_total_pages = 0;
static int s_turns_since_gc16 = 0;
static bool s_force_gc16_next = false;

/* CBZ browser list */
static comic_file_item_t *s_cbz_files = NULL;
static int s_cbz_file_count = 0;
static int s_cbz_list_page = 0;

/* CBZ reader handles */
static zip_reader_t *s_zip = NULL;
static cbz_entry_ref_t *s_cbz_entries = NULL;

/* Online comic chapter */
static zhub_comic_chapter_t s_online_ch = {0};

/* Decoded 4bpp page buffers */
static comic_page_buf_t s_cur_buf = { .page_index = -1 };
static comic_page_buf_t s_next_buf = { .page_index = -1 };

static void *psram_malloc(size_t sz) {
    void *p = heap_caps_malloc(sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = malloc(sz);
    return p;
}

static void *psram_calloc(size_t n, size_t sz) {
    void *p = heap_caps_calloc(n, sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = calloc(n, sz);
    return p;
}

static void free_page_buf(comic_page_buf_t *b) {
    if (!b) return;
    free(b->packed_4bpp);
    b->packed_4bpp = NULL;
    b->page_index = -1;
}

static void close_active_comic(void) {
    free_page_buf(&s_cur_buf);
    free_page_buf(&s_next_buf);
    free(s_cbz_entries);
    s_cbz_entries = NULL;
    if (s_zip) {
        zip_close(s_zip);
        s_zip = NULL;
    }
    zhub_comic_chapter_free(&s_online_ch);
    s_active_kind = COMIC_SRC_NONE;
    s_total_pages = 0;
    s_cur_idx = 0;
    s_viewing = false;
    s_hud_visible = false;
    s_turns_since_gc16 = 0;
}

bool app_comic_open_cbz(const char *path) {
    if (!path || !path[0] || strnlen(path, sizeof(s_req_path)) >= sizeof(s_req_path)) return false;
    s_req_kind = COMIC_SRC_CBZ;
    snprintf(s_req_path, sizeof(s_req_path), "%s", path);
    const char *base = strrchr(path, '/');
    snprintf(s_req_title, sizeof(s_req_title), "%s", base ? base + 1 : path);
    s_req_source[0] = '\0';
    s_req_url[0] = '\0';
    return true;
}

bool app_comic_open_online(const char *title, const char *source, const char *chapter_url) {
    if (!chapter_url || !chapter_url[0]) return false;
    s_req_kind = COMIC_SRC_ONLINE;
    s_req_path[0] = '\0';
    snprintf(s_req_title, sizeof(s_req_title), "%s", (title && title[0]) ? title : "Truyện Tranh");
    snprintf(s_req_source, sizeof(s_req_source), "%s", (source && source[0]) ? source : "demo_ztruyen");
    snprintf(s_req_url, sizeof(s_req_url), "%s", chapter_url);
    return true;
}

/* ---- Natural Sort for CBZ Image Entries ---- */
static bool is_comic_image_entry(const char *name) {
    if (!name || !name[0]) return false;
    if (strstr(name, "__MACOSX") != NULL) return false;
    const char *slash = strrchr(name, '/');
    const char *base = slash ? slash + 1 : name;
    if (!base[0] || base[0] == '.') return false;
    const char *ext = strrchr(base, '.');
    if (!ext) return false;
    return !strcasecmp(ext, ".jpg") || !strcasecmp(ext, ".jpeg") ||
           !strcasecmp(ext, ".png") || !strcasecmp(ext, ".bmp");
}

static int natural_cmp(const char *a, const char *b) {
    while (*a && *b) {
        if (isdigit((unsigned char)*a) && isdigit((unsigned char)*b)) {
            while (*a == '0') ++a;
            while (*b == '0') ++b;
            const char *da = a, *db = b;
            while (isdigit((unsigned char)*da)) ++da;
            while (isdigit((unsigned char)*db)) ++db;
            size_t la = (size_t)(da - a), lb = (size_t)(db - b);
            if (la != lb) return (la < lb) ? -1 : 1;
            int cmp = strncmp(a, b, la);
            if (cmp != 0) return cmp;
            a = da;
            b = db;
        } else {
            int ca = tolower((unsigned char)*a);
            int cb = tolower((unsigned char)*b);
            if (ca != cb) return (ca < cb) ? -1 : 1;
            ++a;
            ++b;
        }
    }
    return (*a == '\0' && *b == '\0') ? 0 : (*a ? 1 : -1);
}

static int cmp_cbz_entry(const void *pa, const void *pb) {
    const cbz_entry_ref_t *ea = (const cbz_entry_ref_t *)pa;
    const cbz_entry_ref_t *eb = (const cbz_entry_ref_t *)pb;
    return natural_cmp(ea->name ? ea->name : "", eb->name ? eb->name : "");
}

/* ---- Windows BMP Decoder + Bilinear Scaler (1/4/8/24/32bpp) ---- */
static uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static int32_t rd_le32s(const uint8_t *p) {
    return (int32_t)rd_le32(p);
}

static bool bmp_dimensions(const uint8_t *data, size_t size, unsigned *w, unsigned *h) {
    if (!data || size < 54 || data[0] != 'B' || data[1] != 'M') return false;
    uint32_t dib_sz = rd_le32(data + 14);
    if (dib_sz < 40 || 14u + dib_sz > size) return false;
    int32_t sw = rd_le32s(data + 18);
    int32_t sh = rd_le32s(data + 22);
    if (sw <= 0 || sh == 0) return false;
    int32_t ah = sh < 0 ? -sh : sh;
    if (sw > 8192 || ah > 8192) return false;
    *w = (unsigned)sw;
    *h = (unsigned)ah;
    return true;
}

static bool bmp_decode_grayscale(const uint8_t *data, size_t size,
                                 unsigned dst_w, unsigned dst_h, uint8_t *out_gray) {
    if (!data || size < 54 || !out_gray || !dst_w || !dst_h) return false;
    if (data[0] != 'B' || data[1] != 'M') return false;
    uint32_t pix_off = rd_le32(data + 10);
    uint32_t dib_sz = rd_le32(data + 14);
    if (dib_sz < 40 || pix_off >= size) return false;

    int32_t sw_i = rd_le32s(data + 18);
    int32_t sh_i = rd_le32s(data + 22);
    uint16_t bpp = rd_le16(data + 28);
    uint32_t comp = rd_le32(data + 30);
    uint32_t clr_used = rd_le32(data + 46);
    if (sw_i <= 0 || sh_i == 0 || comp != 0) return false;
    if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32) return false;

    unsigned sw = (unsigned)sw_i;
    bool top_down = sh_i < 0;
    unsigned sh = (unsigned)(top_down ? -sh_i : sh_i);
    if (sw > 8192 || sh > 8192) return false;

    size_t row_stride = (((size_t)sw * bpp + 31u) / 32u) * 4u;
    if (pix_off + row_stride * sh > size) return false;

    uint8_t pal_gray[256];
    if (bpp <= 8) {
        unsigned ncolors = clr_used ? clr_used : (1u << bpp);
        if (ncolors > 256u) ncolors = 256u;
        size_t pal_off = 14u + dib_sz;
        for (unsigned i = 0; i < ncolors; ++i) {
            if (pal_off + i * 4u + 3u < size) {
                uint8_t b = data[pal_off + i * 4u + 0];
                uint8_t g = data[pal_off + i * 4u + 1];
                uint8_t r = data[pal_off + i * 4u + 2];
                pal_gray[i] = (uint8_t)((77u * r + 150u * g + 29u * b + 128u) >> 8);
            } else {
                pal_gray[i] = (uint8_t)(i * 255u / (ncolors > 1 ? ncolors - 1 : 1));
            }
        }
    }

    const uint8_t *pix = data + pix_off;
    for (unsigned y = 0; y < dst_h; ++y) {
        unsigned sy = (unsigned)(((uint64_t)y * sh) / dst_h);
        if (sy >= sh) sy = sh - 1;
        unsigned file_row = top_down ? sy : (sh - 1u - sy);
        const uint8_t *row = pix + (size_t)file_row * row_stride;

        for (unsigned x = 0; x < dst_w; ++x) {
            unsigned sx = (unsigned)(((uint64_t)x * sw) / dst_w);
            if (sx >= sw) sx = sw - 1;
            uint8_t lum = 255;
            if (bpp == 8) {
                lum = pal_gray[row[sx]];
            } else if (bpp == 4) {
                uint8_t byte = row[sx >> 1];
                uint8_t idx = (sx & 1) ? (byte & 0x0Fu) : ((byte >> 4) & 0x0Fu);
                lum = pal_gray[idx];
            } else if (bpp == 1) {
                uint8_t bit = (row[sx >> 3] >> (7u - (sx & 7u))) & 1u;
                lum = pal_gray[bit];
            } else if (bpp == 24) {
                const uint8_t *p = row + (size_t)sx * 3u;
                lum = (uint8_t)((77u * p[2] + 150u * p[1] + 29u * p[0] + 128u) >> 8);
            } else { /* 32bpp BGRA */
                const uint8_t *p = row + (size_t)sx * 4u;
                lum = (uint8_t)((77u * p[2] + 150u * p[1] + 29u * p[0] + 128u) >> 8);
            }
            out_gray[(size_t)y * dst_w + x] = lum;
        }
    }
    return true;
}

/* ---- Floyd-Steinberg 4bpp (16-Gray) Dithering into 684x1216 Packed Frame ---- */
static void dither_gray_to_4bpp_frame(const uint8_t *gray, unsigned img_w, unsigned img_h,
                                      uint8_t *packed_out) {
    memset(packed_out, 0xFF, COMIC_4BPP_BYTES);
    if (!gray || !img_w || !img_h) return;

    int x0 = (COMIC_W - (int)img_w) / 2;
    int y0 = (COMIC_H - (int)img_h) / 2;

    int16_t *err_cur = (int16_t *)psram_calloc(img_w + 2u, sizeof(int16_t));
    int16_t *err_nxt = (int16_t *)psram_calloc(img_w + 2u, sizeof(int16_t));

    for (unsigned y = 0; y < img_h; ++y) {
        int py = y0 + (int)y;
        bool y_vis = (py >= 0 && py < COMIC_H);
        if (err_nxt) memset(err_nxt, 0, (img_w + 2u) * sizeof(int16_t));

        for (unsigned x = 0; x < img_w; ++x) {
            int val = (int)gray[(size_t)y * img_w + x];
            if (err_cur) val += err_cur[x + 1];
            if (val < 0) val = 0;
            if (val > 255) val = 255;

            uint8_t q4;
            if (val <= 4) q4 = 0;
            else if (val >= 251) q4 = 15;
            else q4 = (uint8_t)((val * 15 + 127) / 255);

            int quant = (int)q4 * 17;
            int err = val - quant;
            if (err_cur && err_nxt) {
                err_cur[x + 2] += (int16_t)((err * 7) >> 4);
                err_nxt[x + 0] += (int16_t)((err * 3) >> 4);
                err_nxt[x + 1] += (int16_t)((err * 5) >> 4);
                err_nxt[x + 2] += (int16_t)(err >> 4);
            }

            int px = x0 + (int)x;
            if (y_vis && px >= 0 && px < COMIC_W) {
                size_t pidx = (size_t)py * COMIC_W + (size_t)px;
                unsigned shift = ((unsigned)px & 1u) * 4u;
                packed_out[pidx >> 1] = (uint8_t)((packed_out[pidx >> 1] & ~(0x0Fu << shift)) | (q4 << shift));
            }
        }
        if (err_cur && err_nxt) {
            int16_t *tmp = err_cur;
            err_cur = err_nxt;
            err_nxt = tmp;
        }
    }
    free(err_cur);
    free(err_nxt);
}

static bool decode_bytes_to_4bpp_page(const uint8_t *raw, size_t raw_size,
                                      bool fit_width, uint8_t *packed_out) {
    if (!raw || raw_size < 16 || !packed_out) return false;

    bool is_bmp = (raw[0] == 'B' && raw[1] == 'M');
    bool is_png = (raw_size >= 8 && raw[0] == 0x89 && raw[1] == 0x50 && raw[2] == 0x4E && raw[3] == 0x47);
    bool is_jpg = (raw[0] == 0xFF && raw[1] == 0xD8);
    if (!is_bmp && !is_png && !is_jpg) return false;

    unsigned src_w = 0, src_h = 0;
    bool dims_ok = is_bmp ? bmp_dimensions(raw, raw_size, &src_w, &src_h)
                          : book_image_dimensions(raw, raw_size, is_png, &src_w, &src_h);
    if (!dims_ok || !src_w || !src_h) return false;

    unsigned fit_w = COMIC_W;
    unsigned fit_h = (unsigned)((uint64_t)src_h * fit_w / src_w);
    if (!fit_width) {
        if (fit_h > COMIC_H) {
            fit_h = COMIC_H;
            fit_w = (unsigned)((uint64_t)src_w * fit_h / src_h);
        }
    } else {
        if (fit_h > COMIC_H) fit_h = COMIC_H;
    }
    if (fit_w == 0) fit_w = 1;
    if (fit_h == 0) fit_h = 1;

    uint8_t *gray = (uint8_t *)psram_malloc((size_t)fit_w * fit_h);
    if (!gray) return false;

    bool ok = is_bmp ? bmp_decode_grayscale(raw, raw_size, fit_w, fit_h, gray)
                     : book_image_grayscale(raw, raw_size, is_png, fit_w, fit_h, gray);
    if (ok) {
        dither_gray_to_4bpp_frame(gray, fit_w, fit_h, packed_out);
    }
    free(gray);
    return ok;
}

static bool load_page_into(int page_idx, bool fit_width, comic_page_buf_t *dst) {
    if (page_idx < 0 || page_idx >= s_total_pages || !dst) return false;
    if (!dst->packed_4bpp) {
        dst->packed_4bpp = (uint8_t *)psram_malloc(COMIC_4BPP_BYTES);
        if (!dst->packed_4bpp) return false;
    }

    uint8_t *raw = NULL;
    size_t raw_size = 0;
    bool got = false;

    if (s_active_kind == COMIC_SRC_CBZ && s_zip && s_cbz_entries) {
        int zidx = s_cbz_entries[page_idx].zip_index;
        size_t esz = zip_entry_size(s_zip, zidx);
        if (esz > 0 && esz <= COMIC_RAW_MAX) {
            raw = (uint8_t *)psram_malloc(esz);
            if (raw && zip_extract(s_zip, zidx, raw, esz) == ESP_OK) {
                raw_size = esz;
                got = true;
            }
        }
    } else if (s_active_kind == COMIC_SRC_ONLINE && s_online_ch.strips) {
        char err_buf[96] = {0};
        if (zhub_fetch_bytes(s_online_ch.strips[page_idx].url, &raw, &raw_size,
                             COMIC_RAW_MAX, err_buf, sizeof(err_buf)) == ESP_OK) {
            got = true;
        } else if (err_buf[0]) {
            snprintf(s_status_msg, sizeof(s_status_msg), "%s", err_buf);
        }
    }

    bool ok = got && decode_bytes_to_4bpp_page(raw, raw_size, fit_width, dst->packed_4bpp);
    free(raw);
    if (!ok) {
        free_page_buf(dst);
        return false;
    }
    dst->page_index = page_idx;
    dst->fit_width = fit_width;
    return true;
}

static void maybe_prefetch_next(void) {
    int nxt = s_cur_idx + 1;
    if (nxt >= s_total_pages) return;
    if (s_next_buf.page_index == nxt && s_next_buf.fit_width == s_fit_width && s_next_buf.packed_4bpp) return;

    size_t free_psram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (free_psram <= COMIC_LOOKAHEAD_MIN_PSRAM) {
        free_page_buf(&s_next_buf);
        return;
    }
    (void)load_page_into(nxt, s_fit_width, &s_next_buf);
}

static bool show_page(int idx) {
    if (idx < 0 || idx >= s_total_pages) return false;
    s_status_msg[0] = '\0';

    if (s_cur_buf.page_index == idx && s_cur_buf.fit_width == s_fit_width && s_cur_buf.packed_4bpp) {
        s_cur_idx = idx;
        return true;
    }

    /* Reuse lookahead cache if it matches */
    if (s_next_buf.page_index == idx && s_next_buf.fit_width == s_fit_width && s_next_buf.packed_4bpp) {
        comic_page_buf_t tmp = s_cur_buf;
        s_cur_buf = s_next_buf;
        s_next_buf = tmp;
        free_page_buf(&s_next_buf);
        s_cur_idx = idx;
        maybe_prefetch_next();
        return true;
    }

    if (!load_page_into(idx, s_fit_width, &s_cur_buf)) {
        if (!s_status_msg[0]) snprintf(s_status_msg, sizeof(s_status_msg), "Không thể giải mã trang %d", idx + 1);
        return false;
    }
    s_cur_idx = idx;
    maybe_prefetch_next();
    return true;
}

/* ---- CBZ Directory Scanner ---- */
static void scan_cbz_dir(const char *root) {
    if (!s_cbz_files || !root) return;
    DIR *d = opendir(root);
    if (!d) return;
    struct dirent *de;
    while (s_cbz_file_count < COMIC_FILES_MAX && (de = readdir(d)) != NULL) {
        if (!de->d_name[0] || de->d_name[0] == '.') continue;
        const char *ext = strrchr(de->d_name, '.');
        if (!ext || strcasecmp(ext, ".cbz") != 0) continue;
        comic_file_item_t *it = &s_cbz_files[s_cbz_file_count];
        if (snprintf(it->path, sizeof(it->path), "%s/%s", root, de->d_name) >= (int)sizeof(it->path)) continue;
        struct stat st;
        if (stat(it->path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        snprintf(it->name, sizeof(it->name), "%.127s", de->d_name);
        ++s_cbz_file_count;
    }
    closedir(d);
}

static void scan_local_cbz_library(void) {
    s_cbz_file_count = 0;
    if (!s_cbz_files) {
        s_cbz_files = (comic_file_item_t *)psram_calloc(COMIC_FILES_MAX, sizeof(comic_file_item_t));
    }
    if (!s_cbz_files) {
        snprintf(s_status_msg, sizeof(s_status_msg), "Thiếu bộ nhớ đọc danh sách CBZ");
        return;
    }
    read_pico_sd_info_t sd = {0};
    if (read_pico_sd_get_info(&sd) == ESP_OK && sd.mounted) {
        scan_cbz_dir("/sdcard/comics");
        scan_cbz_dir("/sdcard/books");
        scan_cbz_dir("/sdcard/downloads");
        scan_cbz_dir("/sdcard");
    } else {
        snprintf(s_status_msg, sizeof(s_status_msg), "Chưa gắn thẻ nhớ SD");
    }
    if (s_cbz_list_page * COMIC_ROWS_PER_PAGE >= s_cbz_file_count) s_cbz_list_page = 0;
}

static bool open_local_cbz_now(const char *path) {
    close_active_comic();
    if (zip_open(path, &s_zip) != ESP_OK || !s_zip) {
        snprintf(s_status_msg, sizeof(s_status_msg), "Không mở được tệp CBZ");
        return false;
    }
    size_t n = zip_entry_count(s_zip);
    s_cbz_entries = (cbz_entry_ref_t *)psram_calloc(n ? n : 1, sizeof(cbz_entry_ref_t));
    if (!s_cbz_entries) {
        close_active_comic();
        snprintf(s_status_msg, sizeof(s_status_msg), "Thiếu bộ nhớ đọc mục lục CBZ");
        return false;
    }
    int count = 0;
    for (size_t i = 0; i < n; ++i) {
        const char *ename = zip_entry_name(s_zip, (int)i);
        if (is_comic_image_entry(ename)) {
            s_cbz_entries[count].zip_index = (int)i;
            s_cbz_entries[count].name = ename;
            ++count;
        }
    }
    if (count == 0) {
        close_active_comic();
        snprintf(s_status_msg, sizeof(s_status_msg), "CBZ không chứa ảnh JPG/PNG/BMP");
        return false;
    }
    qsort(s_cbz_entries, (size_t)count, sizeof(cbz_entry_ref_t), cmp_cbz_entry);
    s_active_kind = COMIC_SRC_CBZ;
    s_total_pages = count;
    const char *slash = strrchr(path, '/');
    snprintf(s_title, sizeof(s_title), "%s", slash ? slash + 1 : path);
    s_viewing = true;
    s_force_gc16_next = true;
    ESP_LOGI(TAG, "Opened CBZ (%d pages)", count);
    return show_page(0);
}

static bool open_online_comic_now(const char *title, const char *source, const char *url) {
    close_active_comic();
    char err_msg[96] = {0};
    if (zhub_fetch_comic_chapter(source, url, COMIC_W, 4, &s_online_ch, err_msg, sizeof(err_msg)) != ESP_OK ||
        s_online_ch.strip_count == 0) {
        snprintf(s_status_msg, sizeof(s_status_msg), "%s",
                 err_msg[0] ? err_msg : "Không tải được danh sách trang truyện tranh");
        return false;
    }
    s_active_kind = COMIC_SRC_ONLINE;
    s_total_pages = (int)s_online_ch.strip_count;
    snprintf(s_title, sizeof(s_title), "%s",
             (title && title[0]) ? title : (s_online_ch.title[0] ? s_online_ch.title : "Truyện Tranh"));
    s_viewing = true;
    s_force_gc16_next = true;
    return show_page(0);
}

/* ---- Blit 4bpp Logical Buffer to Physical Framebuffer ---- */
static void blit_4bpp_logical_frame(const uint8_t *src_4bpp, uint8_t *fb) {
    const int pw = epd_width();
    int dx = 1, dy = pw;
    switch (epd_get_rotation()) {
        case EPD_ROT_PORTRAIT: dx = pw; dy = -1; break;
        case EPD_ROT_INVERTED_LANDSCAPE: dx = -1; dy = -pw; break;
        case EPD_ROT_INVERTED_PORTRAIT: dx = -pw; dy = 1; break;
        default: break;
    }
    EpdRect origin = ui_rotate_rect_to_fb((EpdRect){0, 0, 1, 1});
    int row_pixel = origin.y * pw + origin.x;
    for (int y = 0; y < COMIC_H; ++y, row_pixel += dy) {
        const uint8_t *srow = src_4bpp + (size_t)y * (COMIC_W / 2u);
        int pixel = row_pixel;
        for (int x = 0; x < COMIC_W; x += 2) {
            uint8_t packed = srow[x >> 1];
            uint8_t p0 = packed & 0x0Fu;
            uint8_t p1 = (packed >> 4) & 0x0Fu;

            unsigned sh0 = ((unsigned)pixel & 1u) * 4u;
            fb[pixel >> 1] = (uint8_t)((fb[pixel >> 1] & ~(0x0Fu << sh0)) | (p0 << sh0));
            pixel += dx;

            unsigned sh1 = ((unsigned)pixel & 1u) * 4u;
            fb[pixel >> 1] = (uint8_t)((fb[pixel >> 1] & ~(0x0Fu << sh1)) | (p1 << sh1));
            pixel += dx;
        }
    }
}

/* ---- Rendering & Lifecycle ---- */
static void comic_render_hud(uint8_t *fb) {
    /* Top minimal header strip (BookMuse floating rounded pill bar) */
    EpdRect top_bar = { 24, 24, COMIC_W - 48, 74 };
    ui_muse_draw_card(fb, top_bar, 24, UI_MUSE_PAPER, UI_MUSE_BORDER);
    ui_muse_draw_pill_btn(fb, (EpdRect){ 38, 39, 98, 44 }, "Quay lại", UI_MUSE_ICON_NONE, false);
    ui_text_box(fb, (EpdRect){ 146, 34, 336, 54 }, 25, s_title, EPD_DRAW_ALIGN_LEFT, false);
    ui_muse_draw_pill_btn(fb, (EpdRect){ 494, 39, 148, 44 },
                          s_fit_width ? "Vừa Rộng" : "Vừa Trang", UI_MUSE_ICON_NONE, true);

    /* Bottom control strip (BookMuse floating rounded bar) */
    EpdRect bot_bar = { 24, COMIC_H - 104, COMIC_W - 48, 80 };
    ui_muse_draw_card(fb, bot_bar, 24, UI_MUSE_PAPER, UI_MUSE_BORDER);
    ui_muse_draw_pill_btn(fb, (EpdRect){ 40, bot_bar.y + 16, 108, 48 }, "< Trước", UI_MUSE_ICON_NONE, false);
    char pg[40];
    snprintf(pg, sizeof(pg), "Trang %d / %d", s_cur_idx + 1, s_total_pages);
    ui_text_fixed_vc(fb, 260, bot_bar.y + 40, 24, pg, EPD_DRAW_ALIGN_CENTER, false);
    ui_muse_draw_pill_btn(fb, (EpdRect){ 368, bot_bar.y + 16, 128, 48 }, "Làm sạch", UI_MUSE_ICON_NONE, false);
    ui_muse_draw_pill_btn(fb, (EpdRect){ 512, bot_bar.y + 16, 128, 48 }, "Sau >", UI_MUSE_ICON_NONE, true);
}

static void comic_render(app_ctx_t *ctx, uint8_t *fb) {
    (void)ctx;
    ui_clear_page(fb);

    if (s_viewing && s_cur_buf.packed_4bpp) {
        blit_4bpp_logical_frame(s_cur_buf.packed_4bpp, fb);
        if (s_hud_visible) {
            comic_render_hud(fb);
        } else {
            /* Subtle bottom-right micro page counter */
            char micro[28];
            snprintf(micro, sizeof(micro), "%d/%d", s_cur_idx + 1, s_total_pages);
            ui_fill_round_rect(fb, (EpdRect){ COMIC_W - 104, COMIC_H - 40, 88, 28 }, 14, UI_ZEN_PAPER_WHITE);
            ui_draw_round_rect(fb, (EpdRect){ COMIC_W - 104, COMIC_H - 40, 88, 28 }, 14, UI_ZEN_INK_BLACK);
            ui_text_fixed_vc(fb, COMIC_W - 60, COMIC_H - 26, 18, micro, EPD_DRAW_ALIGN_CENTER, false);
        }
        return;
    }

    /* CBZ Library Browser View (BookMuse Edition) */
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_text_fixed_vc(fb, 114, 113, 34, "Truyện Tranh CBZ", EPD_DRAW_ALIGN_LEFT, false);
    ui_muse_draw_wave_motif(fb, 470, 113, 44, 3, UI_MUSE_INK_MUTED);
    ui_muse_draw_pill_btn(fb, (EpdRect){ 538, 88, 110, 44 }, "16-GRAY", UI_MUSE_ICON_NONE, false);

    if (s_cbz_file_count == 0) {
        ui_muse_draw_card(fb, (EpdRect){ 36, 184, COMIC_W - 72, 200 }, 24, UI_MUSE_SURFACE, UI_MUSE_BORDER);
        ui_text_vc(fb, 342, 260, 28, "Chưa có tệp .cbz trên thẻ nhớ", EPD_DRAW_ALIGN_CENTER, false);
        ui_text_vc(fb, 342, 312, 21, "Chép .cbz vào /sdcard/comics hoặc đọc từ Z-Truyện", EPD_DRAW_ALIGN_CENTER, false);
    } else {
        for (int r = 0; r < COMIC_ROWS_PER_PAGE; ++r) {
            int idx = s_cbz_list_page * COMIC_ROWS_PER_PAGE + r;
            if (idx >= s_cbz_file_count) break;
            EpdRect card = { 36, 184 + r * 112, COMIC_W - 72, 96 };
            ui_muse_draw_card(fb, card, 22, UI_MUSE_SURFACE, UI_MUSE_BORDER);
            ui_muse_draw_pill_btn(fb, (EpdRect){ card.x + 16, card.y + 28, 76, 40 }, "CBZ", UI_MUSE_ICON_NONE, true);
            ui_text_box(fb, (EpdRect){ card.x + 106, card.y + 18, card.width - 150, 60 },
                        25, s_cbz_files[idx].name, EPD_DRAW_ALIGN_LEFT, false);
            ui_muse_draw_arrow_right(fb, card.x + card.width - 54, card.y + 48, 30, UI_MUSE_INK_CHARCOAL);
        }
        int pages = (s_cbz_file_count + COMIC_ROWS_PER_PAGE - 1) / COMIC_ROWS_PER_PAGE;
        char pg_lbl[32];
        snprintf(pg_lbl, sizeof(pg_lbl), "Trang %d/%d", s_cbz_list_page + 1, pages > 0 ? pages : 1);
        ui_pager_draw_at(fb, pg_lbl, s_cbz_list_page, pages, false, UI_PAGER_NONE, 1006);
    }

    if (s_status_msg[0]) {
        ui_text_vc(fb, 342, COMIC_H - 130, 20, s_status_msg, EPD_DRAW_ALIGN_CENTER, false);
    }
    ui_nav_draw(fb, 1);
}

static bool comic_present(app_ctx_t *ctx, app_redraw_t redraw) {
    if (redraw == APP_REDRAW_NONE) return true;
    comic_render(ctx, ctx->fb);

    const bool prev_bin = display_system_binary_set(false);
    display_main_transition_cancel();
    enum EpdDrawError err;
    if (redraw == APP_REDRAW_FULL || s_force_gc16_next) {
        s_force_gc16_next = false;
        s_turns_since_gc16 = 0;
        err = update_display_full(ctx->hl);
    } else if (s_viewing) {
        err = update_display_area_full_with(ctx->hl, &E0470_FULL_WAVEFORM, MODE_GL16,
                                            (EpdRect){0, 0, COMIC_W, COMIC_H});
    } else {
        err = update_display_mode_diff(ctx->hl, MODE_GL16);
    }
    guard_draw_result(ctx->hl, err);
    display_system_binary_set(prev_bin);
    return true;
}

static app_redraw_t step_comic_page(int delta) {
    int target = s_cur_idx + delta;
    if (target < 0 || target >= s_total_pages) return APP_REDRAW_NONE;
    if (!show_page(target)) return APP_REDRAW_PAGE;
    ++s_turns_since_gc16;
    if (s_turns_since_gc16 >= COMIC_GC16_EVERY) {
        s_turns_since_gc16 = 0;
        return APP_REDRAW_FULL;
    }
    return APP_REDRAW_PAGE;
}

static void comic_on_enter(app_ctx_t *ctx) {
    (void)ctx;
    s_status_msg[0] = '\0';
    s_hud_visible = false;
    if (s_req_kind == COMIC_SRC_CBZ && s_req_path[0]) {
        char path[COMIC_PATH_MAX];
        snprintf(path, sizeof(path), "%s", s_req_path);
        s_req_kind = COMIC_SRC_NONE;
        s_req_path[0] = '\0';
        if (open_local_cbz_now(path)) return;
    } else if (s_req_kind == COMIC_SRC_ONLINE && s_req_url[0]) {
        char title[128], src[64], url[256];
        snprintf(title, sizeof(title), "%s", s_req_title);
        snprintf(src, sizeof(src), "%s", s_req_source);
        snprintf(url, sizeof(url), "%s", s_req_url);
        s_req_kind = COMIC_SRC_NONE;
        s_req_url[0] = '\0';
        if (open_online_comic_now(title, src, url)) return;
    }
    scan_local_cbz_library();
}

static void comic_on_exit(app_ctx_t *ctx) {
    (void)ctx;
    close_active_comic();
}

static void comic_on_media_lost(app_ctx_t *ctx) {
    (void)ctx;
    if (s_active_kind == COMIC_SRC_CBZ) close_active_comic();
    s_cbz_file_count = 0;
}

static app_redraw_t comic_on_key(app_ctx_t *ctx, int key) {
    if (s_viewing) {
        if (key == UI_KEY_1) return step_comic_page(-1);
        if (key == UI_KEY_3) return step_comic_page(1);
        if (key == UI_KEY_2) {
            s_hud_visible = !s_hud_visible;
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (key == UI_KEY_2) {
        ctx->request_app = app_home_page();
        return APP_REDRAW_NONE;
    }
    if (key == UI_KEY_3) {
        if ((s_cbz_list_page + 1) * COMIC_ROWS_PER_PAGE < s_cbz_file_count) {
            ++s_cbz_list_page;
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    ctx->request_return = true;
    return APP_REDRAW_NONE;
}

static app_redraw_t comic_on_key_long(app_ctx_t *ctx, int key) {
    if (key == UI_KEY_2) return APP_REDRAW_FULL;
    if (key == UI_KEY_3) {
        ctx->request_menu = true;
        return APP_REDRAW_NONE;
    }
    if (key == UI_KEY_1) {
        if (s_viewing) {
            close_active_comic();
            scan_local_cbz_library();
            return APP_REDRAW_PAGE;
        }
        ctx->request_return = true;
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t comic_on_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (!ev) return APP_REDRAW_NONE;
    if (s_viewing) {
        if (s_hud_visible && ev->type == UI_GESTURE_TAP) {
            /* Top bar actions */
            if (ui_rect_hit((EpdRect){38, 39, 94, 44}, ev->x0, ev->y0)) {
                close_active_comic();
                if (s_cbz_files == NULL) scan_local_cbz_library();
                if (s_cbz_file_count == 0) {
                    ctx->request_return = true;
                    return APP_REDRAW_NONE;
                }
                return APP_REDRAW_FULL;
            }
            if (ui_rect_hit((EpdRect){494, 39, 148, 44}, ev->x0, ev->y0)) {
                s_fit_width = !s_fit_width;
                s_cur_buf.page_index = -1;
                free_page_buf(&s_next_buf);
                show_page(s_cur_idx);
                return APP_REDRAW_PAGE;
            }
            /* Bottom bar actions */
            int bot_y = COMIC_H - 104;
            if (ui_rect_hit((EpdRect){40, bot_y + 16, 108, 48}, ev->x0, ev->y0)) return step_comic_page(-1);
            if (ui_rect_hit((EpdRect){368, bot_y + 16, 128, 48}, ev->x0, ev->y0)) return APP_REDRAW_FULL;
            if (ui_rect_hit((EpdRect){512, bot_y + 16, 128, 48}, ev->x0, ev->y0)) return step_comic_page(1);
        }

        if (ev->type == UI_GESTURE_SWIPE_L) return step_comic_page(1);
        if (ev->type == UI_GESTURE_SWIPE_R) return step_comic_page(-1);
        if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
        if (ev->x0 < COMIC_W / 3) return step_comic_page(-1);
        if (ev->x0 > COMIC_W * 2 / 3) return step_comic_page(1);
        s_hud_visible = !s_hud_visible;
        return APP_REDRAW_PAGE;
    }

    /* Browser list gestures */
    if (ev->type == UI_GESTURE_SWIPE_L && (s_cbz_list_page + 1) * COMIC_ROWS_PER_PAGE < s_cbz_file_count) {
        ++s_cbz_list_page;
        return APP_REDRAW_PAGE;
    }
    if (ev->type == UI_GESTURE_SWIPE_R && s_cbz_list_page > 0) {
        --s_cbz_list_page;
        return APP_REDRAW_PAGE;
    }
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;

    if (ev->y0 < 160 && ev->x0 < 140) {
        ctx->request_return = true;
        return APP_REDRAW_NONE;
    }
    int nav_tab = ui_nav_hit(ev->x0, ev->y0);
    if (nav_tab >= 0) {
        ui_nav_request(ctx, nav_tab);
        return APP_REDRAW_NONE;
    }
    int pager_act = ui_pager_hit_at(ev->x0, ev->y0, 1006);
    if (pager_act != UI_PAGER_NONE && s_cbz_file_count > 0) {
        int pages = (s_cbz_file_count + COMIC_ROWS_PER_PAGE - 1) / COMIC_ROWS_PER_PAGE;
        int np = ui_pager_target(pager_act, s_cbz_list_page, pages);
        if (np != s_cbz_list_page) {
            s_cbz_list_page = np;
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    for (int r = 0; r < COMIC_ROWS_PER_PAGE; ++r) {
        int idx = s_cbz_list_page * COMIC_ROWS_PER_PAGE + r;
        if (idx >= s_cbz_file_count) break;
        EpdRect card = { 36, 184 + r * 112, COMIC_W - 72, 96 };
        if (ui_rect_hit(card, ev->x0, ev->y0)) {
            open_local_cbz_now(s_cbz_files[idx].path);
            return APP_REDRAW_FULL;
        }
    }
    return APP_REDRAW_NONE;
}

static bool comic_edge_back(app_ctx_t *ctx) {
    (void)ctx;
    return !s_viewing;
}

static bool comic_menu_handle(app_ctx_t *ctx) {
    (void)ctx;
    return !s_viewing || s_hud_visible;
}

const app_desc_t app_comic = {
    .title = "Truyện Tranh",
    .detail = "Trình đọc CBZ & truyện tranh 16 mức xám",
    .enter_full = true,
    .binary_ui = false,
    .persistent_navigation = false,
    .owns_keys = true,
    .menu_handle_enabled = comic_menu_handle,
    .edge_back_enabled = comic_edge_back,
    .on_enter = comic_on_enter,
    .on_exit = comic_on_exit,
    .on_media_lost = comic_on_media_lost,
    .render = comic_render,
    .present = comic_present,
    .on_gesture = comic_on_gesture,
    .on_key = comic_on_key,
    .on_key_long = comic_on_key_long,
};
