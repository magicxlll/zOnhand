#if defined(KIIKO_LOCAL_LATENCY) || KIIKO_BOARD_METALIO47
#if KIIKO_BOARD_METALIO47
#include "metalio_hw.h"
#endif
#include "esp_timer.h"
#endif
#include "esp_log.h"
/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 用户修订：快刷只保留 1 位封面，转码后立即释放灰阶；切换模式或对比度清理旧格式。
 * User revision: fast Home retains only a 1-bit cover, releases gray after conversion, and drops stale formats on mode/contrast changes.
 * 用户修订：首页原比例点阵独立落卡，复用灰阶缩略图；普通/水波纹复用灰阶缓存，始终预留内存。
 * User revision: persist proportional Home monochrome separately and reuse gray thumbnail files; ordinary/water reuse gray caches with a memory reserve.
 * 中文：首页使用真实续读、完整缓存书摘、可选书夹/时钟与月阅读记录；绘图不读卡。
 * English: Home uses real resume data, cached complete sentences, selectable folder/clock and monthly records; painting never reads media.
 * 用户修订：缓存原位换位，只用一个条目的栈空间；保留复用速度，避免启动时复制七条占用半个主任务栈。
 * User revision: reorder the cache in place with one stack entry, retaining hot reuse without copying seven entries into half the main stack at boot.
 * 用户最新修订：续读书名复用已加载系统字体，按原40px直接生成字形；不加载阅读字体或增加内建字库。
 * Latest user revision: resume titles reuse the loaded system face at the original 40px, without loading the reader face or adding built-in fonts.
 * 用户修订：首页静止时按分钟局部更新时间，不扫描图书或重画整页；保留快刷白底。
 * User revision: locally advance the idle clock by minute without scanning books or repainting the page; retain the fast white background.
 * 用户修订：普通/水波纹续读卡有浅灰底，三模式结构边线加粗；快刷组件预先二值化且不增加补刷。
 * User revision: ordinary/water resume cards have a light-gray fill and thicker rules in all modes; fast widgets are pre-binarized without an extra refresh.
 * 用户修订：Kehai秒针保持未变化的表盘像素，避免灰底形成矩形黑闪；快刷只驱动黑白圆点差分。
 * User revision: Kehai seconds hold unchanged face pixels to avoid rectangular gray-background flashes; fast mode drives binary dot differences only.
 * 用户修订：首页题头与书架、文件和设置共用左侧起点、顶边及52px名义字号，仍使用当前系统字体。
 * User revision: Home's title matches the shelf/files/settings left edge, top and nominal 52px size in the active system face.
 */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>

#include "app.h"
#include "app_content_open.h"
#include "app_tts_player.h"
#include "app_ztruyen.h"
#include "boot_state.h"
#include "app_registry.h"
#include "zquote_daily.h"
#include "zrecap_chapter.h"
#include "zreading_awards.h"
#include "zpack_manager.h"
#include "zbook_taxonomy.h"
#include "ui_zen_theme.h"
#include "book_cover.h"
#if KIIKO_BOARD_METALIO47
#include "metalio_cover_cache.h"
#else
#endif
#include "book_cover_jobs.h"
#include "ui_image_dither.h"
#include "book_epub.h"
#include "book_progress.h"
#include "book_store.h"
#include "book_file_path.h"
#include "book_title.h"
#include "book_ticket.h"
#include "book_excerpt.h"
#include "ui_home_widget.h"
#include "ui_home_clock.h"
#include "ui_wallpaper.h"
#include "ui_avatar.h"
#include "read_pico_pmu.h"
#include "read_pico_crashlog.h"
#include <math.h>
#include "display.h"
#include "display_main_waveform.h"
#include "e0470_epaper_waveform.h"
#include "esp_heap_caps.h"
#include "esp_attr.h"
#include "read_pico_sd.h"
#include "settings.h"
#include "ttf_font.h"
#include "ui_gesture.h"
#include "ui_kit.h"
#include "ui_nav.h"

typedef struct {
    char path[BOOK_STORE_PATH_MAX];
    char title[128];
    char author[128];
    uint8_t *cover;
    bool cover_fast;
    uint16_t cover_width,cover_height;
    off_t file_size;
    time_t modified;
    book_progress_t progress;
    bool has_progress;
} home_book_t;

// 首页冷数据不参与DMA或中断，在PSRAM保留原静态生命周期和零初始化。
// Home cold data is never used by DMA/ISRs; retain static lifetime and zero initialization in PSRAM.
static EXT_RAM_BSS_ATTR home_book_t s_current, s_recent[6];
typedef struct {
    char path[BOOK_STORE_PATH_MAX];
    char title[128];
    char author[128];
    off_t size;
    time_t modified;
    uint8_t *pixels;
    bool fast;
    uint16_t width,height;
} home_cover_cache_t;
static EXT_RAM_BSS_ATTR home_cover_cache_t s_cover_cache[7];
#define HOME_COVER_RESERVE (512u * 1024u)
static int s_cover_next;
static bool s_scan_pending;
static bool s_books_cache_valid;
static bool s_cached_sd_present;
static bool s_cached_sd_mounted;
static unsigned s_cached_store_revision;
static char s_cached_books_dir[128];
static char s_cached_last_path[BOOK_STORE_PATH_MAX];
static EpdRect s_area;
static bool s_clock_pending;
static int64_t s_clock_minute=-2;
static uint32_t s_reading_days[31];
static struct tm s_date;
typedef enum { BAG_SEALED = 0, BAG_TEARING = 1, BAG_REVEALED = 2 } bag_stage_t;
static enum { HOME_ROOT,HOME_COMPONENT,HOME_GOAL,HOME_TIME,HOME_SALON,HOME_RECAP } s_view;
static int s_recap_page, s_recap_pages;
static int s_salon_tab;
static uint8_t s_salon_theme;
static uint8_t s_salon_page;
static bool s_salon_ext_mode;
static uint8_t s_salon_ext_pack;
static char s_pack_status_msg[192];
static bag_stage_t s_bag_stage;
static int64_t s_bag_tear_until_ms;
static zaward_pull_result_t s_last_pull;
static bool s_has_last_pull;
static app_home_component_t s_component_browse;
static bool s_component_pending;
static EpdRect s_component_dirty;
static const app_home_component_t s_components[]={APP_HOME_MOON,APP_HOME_CLOCK,APP_HOME_KEHAI,APP_HOME_CAT,APP_HOME_DALI,APP_HOME_ASTERISK,APP_HOME_HOUSE,APP_HOME_FOLDER};
#define HOME_COMPONENT_OPTIONS (sizeof(s_components)/sizeof(s_components[0]))
static bool s_time_pending;
static struct tm s_time_date;
static int64_t s_time_stamp=-1;
static bool s_widget_pending;
static struct tm s_widget_date,s_widget_shown;
static int64_t s_widget_stamp=-1;
static unsigned s_widget_phase,s_widget_phase_shown,s_time_phase,s_time_phase_shown;
static int64_t s_motion_ms=-100;
typedef struct {unsigned start,last,steps;int64_t stamp;int view;bool valid;} clock_trail_t;
static clock_trail_t s_widget_trail,s_time_trail;
static uint8_t s_goal_draft;
static bool s_save_error,s_folder_attempted;
static uint8_t *s_folder;
static bool s_folder_fast;
static uint32_t s_folder_key;
static EXT_RAM_BSS_ATTR char s_excerpt[BOOK_EXCERPT_CAP];
static EXT_RAM_BSS_ATTR uint8_t s_avatar[60*60];
static bool s_avatar_ready,s_avatar_pending;
static char s_avatar_path[288];
static unsigned s_scanned_book_count;
static EpdRect s_pressed;
static bool s_press_pending;
static EpdRect week_strip_rect(void) {
    return ui_theme_is_tactile() ? (EpdRect){36, 634, 612, 90} : (EpdRect){252, 68, 396, 76};
}
static EpdRect epigraph_card_rect(void) {
    return ui_theme_is_tactile() ? (EpdRect){220, 366, 412, 66} : (EpdRect){250, 146, 398, 84};
}
static EpdRect hero_cover_rect(void) {
    return ui_theme_is_tactile() ? (EpdRect){52, 214, 152, 212} : (EpdRect){63, 246, 344, 462};
}
static EpdRect continue_card_hit_rect(void) {
    return ui_theme_is_tactile() ? (EpdRect){36, 162, 612, 272} : (EpdRect){36, 244, 402, 594};
}
static EpdRect hero_summary_btn_rect(void) {
    return ui_theme_is_tactile() ? (EpdRect){52, 446, 168, 54} : (EpdRect){32, 784, 124, 54};
}
static EpdRect continue_read_btn_rect(void) {
    return ui_theme_is_tactile() ? (EpdRect){230, 446, 200, 54} : (EpdRect){160, 784, 132, 54};
}
static EpdRect continue_listen_pill_rect(void) {
    return ui_theme_is_tactile() ? (EpdRect){442, 446, 190, 54} : (EpdRect){296, 784, 144, 54};
}
static EpdRect telemetry_rank_hit_rect(void) {
    return ui_theme_is_tactile() ? (EpdRect){416, 74, 232, 68} : (EpdRect){450, 244, 198, 134};
}
static EpdRect telemetry_goal_hit_rect(void) {
    return ui_theme_is_tactile() ? (EpdRect){36, 524, 408, 102} : (EpdRect){450, 382, 198, 342};
}
static EpdRect salon_entry_hit_rect(void) {
    return ui_theme_is_tactile() ? (EpdRect){444, 524, 204, 102} : (EpdRect){450, 730, 198, 114};
}
static EpdRect bottom_shelf_rect(void) {
    return ui_theme_is_tactile() ? (EpdRect){36, 730, 612, 352} : (EpdRect){36, 848, 612, 236};
}
static EpdRect pick_all_link_rect(void) {
    return ui_theme_is_tactile() ? (EpdRect){496, 730, 152, 38} : (EpdRect){496, 850, 152, 36};
}
static EpdRect pick_cover_hit_rect(void) {
    return ui_theme_is_tactile() ? (EpdRect){36, 772, 186, 304} : (EpdRect){52, 888, 170, 186};
}
static EpdRect deck_card_rect(int idx) {
    static const int xs[3] = {268, 384, 500};
    if (idx < 0) idx = 0;
    if (idx > 2) idx = 2;
    if (ui_theme_is_tactile()) {
        return (EpdRect){236, 772 + idx * 104, 412, 96};
    }
    return (EpdRect){xs[idx], 888, 132, 184};
}
static EpdRect salon_tabs_rect(void) { return (EpdRect){36, 160, 612, 54}; }
static EpdRect recap_refresh_btn_rect(void) { return (EpdRect){590, 80, 58, 58}; }
static EpdRect recap_read_cta_rect(void) { return (EpdRect){116, 996, 452, 68}; }
static bool continue_card_pressed(void) {
    return s_press_pending && (s_pressed.width == 344 || s_pressed.width == 152);
}
static EpdRect control_feedback_area(EpdRect control) {
    return (control.width == 344 || control.width == 152) ? hero_cover_rect() : control;
}
static bool s_reading_days_valid;
static bool s_home_force_full_once;
static uint32_t s_cached_progress_revision=UINT32_MAX;
static uint8_t *s_clock_base_cache;
static bool s_clock_base_attempted;
#if KIIKO_BOARD_METALIO47
static int64_t s_component_warm_after_ms;
#endif
void app_home_release_clock_cache(void) {
    ui_home_clock_bind_base_cache(NULL,0);
    free(s_clock_base_cache);s_clock_base_cache=NULL;s_clock_base_attempted=false;
}
static void clock_base_prepare(void){
    app_home_component_t component=s_view==HOME_COMPONENT?s_component_browse:app_settings_home_component();
    bool eligible=component!=APP_HOME_FOLDER;
    if(s_clock_base_cache||s_clock_base_attempted||!eligible)return;
    s_clock_base_attempted=true;
    if(heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)<UI_HOME_CLOCK_BASE_CACHE_BYTES+2u*1024u*1024u)return;
    s_clock_base_cache=heap_caps_malloc(UI_HOME_CLOCK_BASE_CACHE_BYTES,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    ui_home_clock_bind_base_cache(s_clock_base_cache,s_clock_base_cache?UI_HOME_CLOCK_BASE_CACHE_BYTES:0);
}

static home_book_t *book_at(int index);

static bool is_book(const char *name) {
    if (!name[0] || name[0] == '.' || !strncmp(name, "._", 2)) return false;
    return book_file_path_supported(name);
}
static void copy_title(char *dst, size_t cap, const char *src) {
    size_t n = strlen(src);
    if (n >= cap) {
        n = cap - 1;
        while (n && ((unsigned char)src[n] & 0xc0) == 0x80) --n;
    }
    memcpy(dst, src, n);
    dst[n] = 0;
}

static void title_for(home_book_t *item) {
    if (!book_title_from_path(item->path, item->title, sizeof(item->title)))
        copy_title(item->title, sizeof(item->title), "Chưa đặt tên");
}

static bool same_book_file(const home_book_t *a, const char *path, const struct stat *st) {
    if (!a || !a->path[0]) return false;
    if (!strcmp(path, a->path)) return true;
    if (st && st->st_size > 0 && a->file_size == st->st_size && a->modified == st->st_mtime) return true;
    return false;
}

static void consider_book(const char *path, const struct stat *st) {
    if (same_book_file(&s_current, path, st)) return;
    book_progress_t progress = {0};
    bool has_progress = st->st_size >= 0 && (uint64_t)st->st_size <= UINT32_MAX &&
                        book_progress_load(path, (uint32_t)st->st_size, &progress);
    for (int i=0;i<6;++i) if (same_book_file(&s_recent[i], path, st)) return;
    uint64_t score = has_progress ? (UINT64_C(1) << 32) + progress.last_open_s : (uint64_t)st->st_mtime;
    int slot = -1;
    for (int i = 0; i < 6; ++i) {
        uint64_t other = s_recent[i].has_progress ?
            (UINT64_C(1) << 32) + s_recent[i].progress.last_open_s : (uint64_t)s_recent[i].modified;
        if (!s_recent[i].path[0] || score > other) { slot = i; break; }
    }
    if (slot < 0) return;
    for (int i = 5; i > slot; --i) s_recent[i] = s_recent[i - 1];
    memset(&s_recent[slot], 0, sizeof(s_recent[slot]));
    snprintf(s_recent[slot].path, sizeof(s_recent[slot].path), "%s", path);
    s_recent[slot].file_size = st->st_size;
    s_recent[slot].modified = st->st_mtime;
    s_recent[slot].has_progress = has_progress;
    if (has_progress) s_recent[slot].progress = progress;
}

static void scan_root(const char *root) {
    DIR *dir = opendir(root);
    if (!dir) return;
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        if (!is_book(entry->d_name)) continue;
        char path[BOOK_STORE_PATH_MAX];
        if (snprintf(path, sizeof(path), "%s/%s", root, entry->d_name) >= sizeof(path)) continue;
        struct stat st;
        if (!stat(path, &st) && S_ISREG(st.st_mode)) {
            ++s_scanned_book_count;
            consider_book(path, &st);
        }
    }
    closedir(dir);
}

static bool recent_visit(const char *path,const book_progress_t *progress,void *ctx) {
    (void)ctx;
    struct stat st;
    if (is_book(path) && !stat(path,&st) && S_ISREG(st.st_mode) && st.st_size>=0 && (uint64_t)st.st_size==progress->file_size)
        consider_book(path,&st);
    return true;
}
static void scan_books(void) {
    s_scanned_book_count = 0;
    char last[BOOK_STORE_PATH_MAX];
    // 不支持的恢复记录只跳过，不删除其他固件的缓存和阅读位置。
    // Ignore unsupported resume records without deleting another firmware's cache or progress.
    if (book_progress_last_path(last, sizeof(last)) && book_file_path_supported(last)) {
        struct stat st;
        if (!stat(last, &st) && S_ISREG(st.st_mode) && st.st_size >= 0 && (uint64_t)st.st_size <= UINT32_MAX) {
            snprintf(s_current.path, sizeof(s_current.path), "%s", last);
            s_current.file_size = st.st_size;
            s_current.modified = st.st_mtime;
            s_current.has_progress = book_progress_load(last, (uint32_t)st.st_size, &s_current.progress);
            title_for(&s_current);
        }
    }
    (void)book_progress_list(recent_visit,NULL);
    read_pico_sd_info_t sd = {0};
    read_pico_sd_get_info(&sd);
    if (sd.mounted) {
        if (!strcmp(app_settings_books_dir(), "/sdcard/books")) scan_root("/sdcard/book");
        scan_root(app_settings_books_dir());
    }
    if (book_store_flash_ready()) scan_root("/flash/books");
    for (int i=0;i<7;++i) {
        home_book_t *b=book_at(i);
        if (!b->path[0]) continue;
        title_for(b);
        char metadata_title[128];
        if (book_epub_metadata_cached(b->path,metadata_title,sizeof(metadata_title),b->author,sizeof(b->author))==ESP_OK && metadata_title[0])
            copy_title(b->title,sizeof(b->title),metadata_title);
    }
    home_book_t *featured = s_current.path[0] ? &s_current : &s_recent[0];
    const char *ext = strrchr(featured->path, '.');
    if (ext && !strcasecmp(ext, ".epub") && pico_boot_asset_allowed(featured->path)) {
        char metadata_title[256];
        if (book_epub_metadata(featured->path, metadata_title, sizeof(metadata_title),
                               featured->author, sizeof(featured->author)) != ESP_OK)
            featured->author[0] = 0;
        else if (metadata_title[0]) copy_title(featured->title,sizeof(featured->title),metadata_title);
    }
}

static void refresh_progress(void) {
    for (int i = 0; i < 7; ++i) {
        home_book_t *item = book_at(i);
        struct stat st;
        if (!item->path[0] || stat(item->path, &st) || !S_ISREG(st.st_mode) ||
            st.st_size < 0 || (uint64_t)st.st_size > UINT32_MAX) continue;
        item->has_progress = book_progress_load(item->path, (uint32_t)st.st_size, &item->progress);
    }
}

static void remember_scan_state(const read_pico_sd_info_t *sd) {
    s_books_cache_valid = true;
    s_cached_store_revision = book_store_revision();
    s_cached_sd_present = sd->present;
    s_cached_sd_mounted = sd->mounted;
    snprintf(s_cached_books_dir, sizeof(s_cached_books_dir), "%s", app_settings_books_dir());
    s_cached_last_path[0] = 0;
    (void)book_progress_last_path(s_cached_last_path, sizeof(s_cached_last_path));
}

static home_book_t *book_at(int index) { return index ? &s_recent[index - 1] : &s_current; }
static void clear_cover_cache(void) {
    free(s_folder);s_folder=NULL;s_folder_key=0;s_folder_attempted=false;
    for (int i = 0; i < 7; ++i) {
        free(s_cover_cache[i].pixels);
        memset(&s_cover_cache[i], 0, sizeof(s_cover_cache[i]));
    }
    s_current.cover = NULL;
    for (int i = 0; i < 6; ++i) s_recent[i].cover = NULL;
}

void app_home_cover_mode_changed(void) {
    clear_cover_cache();
    s_cover_next = 0;
}
static void restore_cover_cache(void) {
    bool used[7] = {0};
    int match[7];
    for (int i = 0; i < 7; ++i) {
        home_book_t *book = book_at(i);
        struct stat st;
        book->cover = NULL;
        match[i] = -1;
        if (!book->path[0] || stat(book->path, &st) || !S_ISREG(st.st_mode)) continue;
        for (int j = 0; j < 7; ++j) {
            home_cover_cache_t *cached = &s_cover_cache[j];
            if (used[j] || !cached->pixels || strcmp(book->path, cached->path) ||
                strcmp(book->title, cached->title) || strcmp(book->author, cached->author) ||
                st.st_size != cached->size || st.st_mtime != cached->modified) continue;
            match[i] = j;
            used[j] = true;
            break;
        }
    }
    for (int j = 0; j < 7; ++j) if (!used[j]) {
        free(s_cover_cache[j].pixels);
        memset(&s_cover_cache[j], 0, sizeof(s_cover_cache[j]));
    }
    for (int i = 0; i < 7; ++i) {
        int j = match[i];
        if (j < 0) {
            for (j = i; j < 7 && s_cover_cache[j].pixels; ++j) {}
        }
        if (j < 7 && j != i) {
            home_cover_cache_t swap = s_cover_cache[i];
            s_cover_cache[i] = s_cover_cache[j];
            s_cover_cache[j] = swap;
            for (int k = i + 1; k < 7; ++k) {
                if (match[k] == i) match[k] = j;
                else if (match[k] == j) match[k] = i;
            }
        }
        book_at(i)->cover = s_cover_cache[i].pixels;
        book_at(i)->cover_fast = s_cover_cache[i].fast;
        book_at(i)->cover_width=s_cover_cache[i].width;
        book_at(i)->cover_height=s_cover_cache[i].height;
    }
}

static unsigned s_cover_generation;
static bool s_cover_waiting;
static bool load_cover(home_book_t *item,int slot) {
    s_cover_waiting=false;
    if(!pico_boot_asset_allowed(item->path))return false;
    book_cover_job_t request={.list=(slot>0),.natural=(slot>0),.hero=(slot==0),
        .artwork_only=(slot==0),.fast=false,
        .width=(slot==0)?344u:0u,.height=(slot==0)?462u:0u,
        .contrast=app_settings_system_contrast(),.phase=17};
    snprintf(request.path,sizeof(request.path),"%s",item->path);
    snprintf(request.title,sizeof(request.title),"%s",item->title);
    snprintf(request.author,sizeof(request.author),"%s",item->author);
    if(!s_cover_generation)s_cover_generation=book_cover_jobs_begin();
    if(!book_cover_jobs_submit(s_cover_generation,slot,&request)){
        s_cover_generation=book_cover_jobs_begin();
        if(!book_cover_jobs_submit(s_cover_generation,slot,&request))return false;
    }
    book_cover_result_t result={0};int state=book_cover_jobs_take(s_cover_generation,slot,&result);
    if(!state){s_cover_waiting=true;return false;}if(state<0)return false;
    home_cover_cache_t *cached=&s_cover_cache[slot];free(cached->pixels);
    snprintf(cached->path,sizeof(cached->path),"%s",item->path);
    snprintf(cached->title,sizeof(cached->title),"%s",item->title);
    snprintf(cached->author,sizeof(cached->author),"%s",item->author);
    cached->size=result.size;cached->modified=result.modified;cached->pixels=result.pixels;
    cached->fast=result.fast;cached->width=result.width;cached->height=result.height;
    item->cover=result.pixels;item->cover_fast=result.fast;item->cover_width=result.width;item->cover_height=result.height;
    return true;
}

static void fit(char *text,int px,int width) {
    while(*text && ui_text_fixed_width_px(px,text)>width) {
        size_t n=strlen(text)-1;while(n&&((uint8_t)text[n]&0xc0)==0x80)--n;text[n]=0;
    }
}
static void fit_ellipsis(char *text, size_t cap, int px, int width) {
    if (!text || !text[0] || cap < 5 || ui_text_fixed_width_px(px, text) <= width) return;
    size_t len = strlen(text);
    while (len > 0) {
        size_t next = len - 1;
        while (next > 0 && ((uint8_t)text[next] & 0xc0) == 0x80) --next;
        text[next] = 0;
        char probe[200];
        snprintf(probe, sizeof(probe), "%s...", text);
        if (ui_text_fixed_width_px(px, probe) <= width) {
            len = next;
            break;
        }
        len = next;
    }
    char *sp = strrchr(text, ' ');
    if (sp && (size_t)(sp - text) >= len / 2u) *sp = 0;
    size_t flen = strlen(text);
    while (flen > 0 && text[flen - 1] == ' ') text[--flen] = 0;
    if (flen + 4 <= cap) strcat(text, "...");
}
static void label(uint8_t *fb,int x,int y,int px,const char *text,enum EpdFontFlags align,uint8_t gray) {
    if (gray >= 0xf0) ui_text_fixed_vc(fb,x,y,px,text,align,true);
    else ui_text_fixed_ink_vc(fb,x,y,px,text,align,gray);
}
static void label_on(uint8_t *fb,int x,int y,int px,const char *text,enum EpdFontFlags align,uint8_t gray,uint8_t background) {
    ui_text_fixed_context_aa_vc(fb,x,y,px,text,text,align,gray,background);
}
// 三像素边线均向内加粗，保持点击及局部刷新边界。/ Three-pixel rules grow inward, preserving hit and dirty bounds.
static void home_frame(uint8_t *fb,EpdRect box,int radius) {
    for(int i=0;i<3;++i)ui_draw_round_rect(fb,ui_inset_rect(box,i),radius>i?radius-i:0,0x30);
}
static void circle_frame(uint8_t *fb,int x,int y,int radius) {
    for(int i=0;i<3&&i<radius;++i)epd_draw_circle(x,y,radius-i,0x30,fb);
}
static bool date_now(struct tm *out) {
    time_t now=time(NULL);
    if(now<1704067200) { const pmu_snapshot_t *pmu=read_pico_pmu_get(); if(pmu&&pmu->time_synced)now=pmu->unix_sec; }
    if(now<1704067200) {memset(out,0,sizeof(*out));return false;}
    now+=7*3600;gmtime_r(&now,out);return true;
}
static int64_t date_stamp(const struct tm *d) {return ((int64_t)d->tm_year*366+d->tm_yday)*86400+d->tm_hour*3600+d->tm_min*60+d->tm_sec;}
static unsigned clock_phase_now(struct tm *date) {
    struct timeval now;
    if(!gettimeofday(&now,NULL)&&now.tv_sec>=1704067200){time_t local=now.tv_sec+7*3600;gmtime_r(&local,date);return date->tm_sec*10+(unsigned)now.tv_usec/100000;}
    return (unsigned)date->tm_sec*10;
}
static bool clock_motion_due(app_ctx_t *ctx){return ctx->now_ms<=0||ctx->now_ms<s_motion_ms||ctx->now_ms-s_motion_ms>=100;}
static unsigned component_index(app_home_component_t component) {
    for(unsigned i=0;i<HOME_COMPONENT_OPTIONS;++i)if(s_components[i]==component)return i;
    return 0;
}
static ui_home_clock_style_t clock_style(app_home_component_t component) {
    // 浏览顺序独立于稳定设置编号，避免旧选择错配。/ Keep browsing order separate from persisted IDs.
    switch(component){
        case APP_HOME_MOON:return UI_HOME_CLOCK_MOON;
        case APP_HOME_KEHAI:return UI_HOME_CLOCK_KEHAI;
        case APP_HOME_CAT:return UI_HOME_CLOCK_CAT;
        case APP_HOME_DALI:return UI_HOME_CLOCK_DALI;
        case APP_HOME_ASTERISK:return UI_HOME_CLOCK_ASTERISK;
        case APP_HOME_HOUSE:return UI_HOME_CLOCK_HOUSE;
        default:return UI_HOME_CLOCK_PS1995;
    }
}
static void clock_draw_region(uint8_t *fb,EpdRect bounds,const struct tm *date,bool binary,ui_home_clock_style_t style,EpdRect clip,unsigned phase){
    clock_trail_t *trail=s_view==HOME_TIME?&s_time_trail:&s_widget_trail;
    int64_t stamp=date_stamp(date);
    if(style!=UI_HOME_CLOCK_KEHAI){trail->valid=false;ui_home_clock_phase_draw_region(fb,bounds,date,binary,style,clip,phase);return;}
    if(!trail->valid||trail->view!=s_view||stamp<trail->stamp){*trail=(clock_trail_t){.start=phase,.last=phase,.stamp=stamp,.view=s_view,.valid=true};}
    else {unsigned added=(phase+600-trail->last)%600;trail->steps=stamp-trail->stamp>=60?600:trail->steps+added;if(trail->steps>600)trail->steps=600;trail->last=phase;}
    // 保留同一页面上的圆环，分钟更新只重画表盘目标；离页重新开始。
    // Retain the ring on this page through minute hand updates; start anew on a view change.
    ui_home_clock_trail_draw_region(fb,bounds,date,binary,style,clip,phase,trail->start,trail->steps);
}
static const char *component_name(app_home_component_t component) {return component==APP_HOME_FOLDER?"Ngăn sách gần đây":ui_home_clock_name(clock_style(component));}
static EpdRect time_clock_bounds(void) {return(EpdRect){122,275,460,503};}
static EpdRect component_clock_bounds(void){return s_view==HOME_COMPONENT?(EpdRect){141,294,420,460}:(EpdRect){24,640,320,350};}
static EpdRect component_clock_graphics(void){return s_view==HOME_COMPONENT?component_clock_bounds():(EpdRect){24,640,320,326};}
static bool visible_motion_clock(void){
#if KIIKO_BOARD_METALIO47
    return false;
#else
    return (s_view==HOME_COMPONENT&&ui_home_clock_has_motion(clock_style(s_component_browse)));
#endif
}
#if KIIKO_BOARD_METALIO47
static void component_prepare_neighbor(app_ctx_t *ctx) {
    if(s_view!=HOME_COMPONENT||s_component_pending||!s_clock_base_cache||ctx->consumed||
       (ctx->touch&&ctx->touch->touched)||ctx->now_ms<s_component_warm_after_ms)return;
    // 空闲时每轮只准备一个邻近样式；临时画布不接触正在显示的front/back。
    // Prepare at most one neighboring style per idle interval, leaving the displayed front/back untouched.
    s_component_warm_after_ms=ctx->now_ms+600;
    EpdRect bounds=component_clock_bounds();bool binary=app_settings_main_fast_refresh();
    unsigned current=component_index(s_component_browse);
    for(unsigned step=1;step<HOME_COMPONENT_OPTIONS;++step) {
        unsigned offset=(step+1)/2;
        unsigned index=(current+HOME_COMPONENT_OPTIONS+(step&1?offset:HOME_COMPONENT_OPTIONS-offset))%HOME_COMPONENT_OPTIONS;
        app_home_component_t component=s_components[index];
        if(component==APP_HOME_FOLDER)continue;
        ui_home_clock_style_t style=clock_style(component);
        if(ui_home_clock_preview_cached(bounds,binary,style))continue;
        const size_t bytes=(size_t)epd_width()*epd_height()/2;
        if(heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)<bytes+2u*1024u*1024u)return;
        uint8_t *scratch=heap_caps_malloc(bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if(!scratch)return;
        ui_fill_rect_fast(bounds,0xff,scratch);
        ui_home_clock_preview_draw(scratch,bounds,binary,style);
        free(scratch);return;
    }
}
#endif
static void refresh_days(void) {
    s_reading_days_valid=date_now(&s_date)&&book_ticket_month_days(s_date.tm_year+1900,s_date.tm_mon+1,s_reading_days);
    if(!s_reading_days_valid)memset(s_reading_days,0,sizeof(s_reading_days));
}
static unsigned today_seconds(void) { return s_reading_days_valid?s_reading_days[s_date.tm_mday-1]:0; }
static unsigned month_length(const struct tm *d) {
    static const uint8_t days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    unsigned year=d->tm_year+1900;
    return days[d->tm_mon]+(d->tm_mon==1&&year%4==0&&(year%100!=0||year%400==0));
}
static void ring(uint8_t *fb,int cx,int cy,int radius,int thick,uint32_t seconds,unsigned goal) {
    const float fraction=goal?fminf(1,seconds/(float)goal):0;
    for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x) {
        float r=hypotf(x,y);if(r>radius||r<radius-thick)continue;
        float a=atan2f(x,-y);if(a<0)a+=6.2831853f;
        epd_draw_pixel(cx+x,cy+y,a<=fraction*6.2831853f?0x20:0xe0,fb);
    }
    if(fraction>0&&fraction<1) {
        float angle=fraction*6.2831853f;int r=radius-thick/2;
        epd_fill_circle(cx,cy-r,thick/2,0x20,fb);
        epd_fill_circle(cx+lroundf(sinf(angle)*r),cy-lroundf(cosf(angle)*r),thick/2,0x20,fb);
    }
}
static void calendar(uint8_t *fb,int x,int y,int step_x,int step_y,int px,unsigned goal) {
    static const char *const weekdays[]={"CN","T2","T3","T4","T5","T6","T7"};
    if(!s_reading_days_valid) {label(fb,x+3*step_x,y+100,24,"Vui lòng cài đặt ngày giờ trước",EPD_DRAW_ALIGN_CENTER,0x60);return;}
    unsigned start=(s_date.tm_wday+7-(s_date.tm_mday-1)%7)%7;
    for(int i=0;i<7;++i)label(fb,x+i*step_x,y-step_y,24,weekdays[i],EPD_DRAW_ALIGN_CENTER,0x70);
    for(unsigned day=1;day<=month_length(&s_date);++day) {
        unsigned cell=start+day-1;int cx=x+(cell%7)*step_x,cy=y+(cell/7)*step_y;
        bool today=day==(unsigned)s_date.tm_mday;char value[4];snprintf(value,sizeof(value),"%u",day);
        if(today)epd_fill_circle(cx,cy,px/2+3,0x20,fb);
        label(fb,cx,cy,px,value,EPD_DRAW_ALIGN_CENTER,today?0xff:day>(unsigned)s_date.tm_mday?0x90:0x20);
        if(s_reading_days[day-1]>=goal && goal)ui_fill_rect_fast((EpdRect){cx-10,cy+px/2+9,20,2},0x30,fb);
    }
}
static home_book_t *featured(void) {return s_current.path[0]?&s_current:&s_recent[0];}
static void draw_cover(uint8_t *fb,const home_book_t *item,EpdRect bounds) {
    EpdRect box=bounds;
    if(item->cover&&item->cover_width&&item->cover_height) {
        unsigned w=item->cover_width,h=item->cover_height;
        if((uint64_t)w*box.height>(uint64_t)h*box.width)box.height=(uint64_t)box.width*h/w;
        else box.width=(uint64_t)box.height*w/h;
        box.x=bounds.x+(bounds.width-box.width)/2;box.y=bounds.y+bounds.height-box.height;
        for(int y=0;y<box.height;++y)for(int x=0;x<box.width;++x) {
            int dx=x<12?12-x:x>=box.width-12?x-(box.width-13):0;
            int dy=y<12?12-y:y>=box.height-12?y-(box.height-13):0;
            if(dx*dx+dy*dy>144)continue;
            unsigned sx=(unsigned)x*w/box.width,sy=(unsigned)y*h/box.height;
            uint8_t g=item->cover_fast?(item->cover[sy*((w+7)/8)+sx/8]&(1u<<(sx&7))?255:0):ui_image_dither_gray(ui_contrast_gray(item->cover[sy*w+sx]),box.x+x,box.y+y);
            epd_draw_pixel(box.x+x,box.y+y,g,fb);
        }
    } else ui_fill_round_rect(fb,box,12,0xe0);
    home_frame(fb,box,12);
}
static unsigned folder_books(home_book_t *books[3]) {
    unsigned n=0;
    if(s_current.path[0]&&s_current.has_progress)books[n++]=&s_current;
    for(int i=0;i<6&&n<3;++i)if(s_recent[i].path[0]&&s_recent[i].has_progress)books[n++]=&s_recent[i];
    return n;
}
static uint32_t folder_key(void) {
    home_book_t *books[3];unsigned n=folder_books(books);uint32_t hash=2166136261u;
    for(unsigned i=0;i<n;++i) {
        for(const char *p=books[i]->path;*p;++p)hash=(hash^(uint8_t)*p)*16777619u;
        struct stat st;
        if(!stat(books[i]->path,&st)) { hash=(hash^(uint32_t)st.st_size)*16777619u;hash=(hash^(uint32_t)st.st_mtime)*16777619u; }
    }
    hash=(hash^n)*16777619u;hash=(hash^app_settings_main_fast_refresh())*16777619u;
    return (hash^app_settings_system_contrast())*16777619u;
}
static bool prepare_folder(void) {
    home_book_t *books[3];unsigned n=folder_books(books);ui_home_cover_t covers[3]={0};
    for(unsigned i=0;i<n;++i) {
        covers[i]=(ui_home_cover_t){books[i]->cover,books[i]->cover_width,books[i]->cover_height,
            books[i]->cover_fast?(books[i]->cover_width+7)/8:books[i]->cover_width,books[i]->cover_fast};
    }
    const bool fast=app_settings_main_fast_refresh();
    size_t size=fast?UI_HOME_FOLDER_BW_BYTES:UI_HOME_FOLDER_GRAY_BYTES;
    s_folder_attempted=true;
    if(heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)<size+224000+768*1024)return false;
    uint8_t *out=heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    uint8_t *scratch=out?heap_caps_malloc(224000,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT):NULL;
    bool ok=out&&scratch&&ui_home_folder_compose(out,scratch,covers,n,fast);
    free(scratch);
    if(!ok){free(out);return false;}
    free(s_folder);s_folder=out;s_folder_fast=fast;s_folder_key=folder_key();return true;
}
static void avatar_prepare_state(void) {
    const char *path=app_settings_avatar_path();
    if(pico_boot_recovery()||!path[0]){ui_avatar_request("",60);s_avatar_ready=s_avatar_pending=false;s_avatar_path[0]=0;return;}
    if(strcmp(path,s_avatar_path))s_avatar_ready=false;
    snprintf(s_avatar_path,sizeof(s_avatar_path),"%s",path);
    ui_avatar_request(path,60);
    ui_avatar_state_t state=ui_avatar_poll(path,60,s_avatar);
    s_avatar_ready=state==UI_AVATAR_READY;s_avatar_pending=state==UI_AVATAR_PENDING;
}
static void header(uint8_t *fb,const char *title) {
    ui_nav_status(fb);ui_nav_back(fb,36,78);
    char t[96];snprintf(t,sizeof(t),"%s",title);int px=ui_text_title_fit(t,42,530,title);
    ui_text_title_vc(fb,120,113,px,t,title,EPD_DRAW_ALIGN_LEFT);
}
static int title_lines(uint8_t *fb,const char *text,uint8_t background) {
    char lines[2][128]={{0}};unsigned row=0;int px=40;
    for(const uint8_t *p=(const uint8_t *)text;*p&&row<2;) {
        unsigned n=*p<128?1:*p<0xe0?2:*p<0xf0?3:4;
        size_t used=strlen(lines[row]);
        if(strnlen((const char *)p,n)<n||used+n>=sizeof(lines[row]))break;
        memcpy(lines[row]+used,p,n);lines[row][used+n]=0;
        if(ui_text_fixed_context_width_px(px,lines[row],text)>358) {
            lines[row][used]=0;if(!used)break;
            bool closing=strchr(",.!?)]}",*p)!=NULL || (n==3&&p[0]==0xe3&&p[1]==0x80&&(p[2]==0x81||p[2]==0x82||p[2]==0x89||p[2]==0x91)) ||
                (n==3&&p[0]==0xef&&p[1]==0xbc&&(p[2]==0x8c||p[2]==0x89||p[2]==0x81||p[2]==0x9f));
            if(row==0&&closing) {
                size_t last=used-1;while(last&&((uint8_t)lines[0][last]&0xc0)==0x80)--last;
                memcpy(lines[1],lines[0]+last,used-last);lines[1][used-last]=0;lines[0][last]=0;
            }
            if(++row==2) {
                while(lines[1][0]&&ui_text_fixed_context_width_px(px,lines[1],text)>318) {
                    size_t len=strlen(lines[1])-1;while(len&&(lines[1][len]&0xc0)==0x80)--len;lines[1][len]=0;
                }
                strlcat(lines[1],"…",sizeof(lines[1]));break;
            }
            continue;
        }
        p+=n;
    }
    for(unsigned i=0;i<2;++i)if(lines[i][0])ui_text_fixed_context_aa_vc(fb,264,312+44*i,px,lines[i],text,EPD_DRAW_ALIGN_LEFT,0,background);
    return lines[1][0]?2:1;
}
static unsigned compute_streak_days(const uint32_t recent30[30], bool valid) {
    if (!valid) return 0;
    int idx = recent30[29] > 0 ? 29 : (recent30[28] > 0 ? 28 : -1);
    if (idx < 0) return 0;
    unsigned streak = 0;
    while (idx >= 0 && recent30[idx] > 0) {
        ++streak;
        --idx;
    }
    return streak;
}

static inline uint8_t home_contrast_gray8(uint8_t value, int contrast) {
    int v = 128 + ((int)value - 128) * contrast / 100;
    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}

static uint8_t home_sample_bilinear8(const uint8_t *cover, unsigned cw, unsigned ch,
                                      int qx, int qy) {
    int sx0 = qx >> 8;
    int sy0 = qy >> 8;
    if (sx0 < 0) sx0 = 0; else if ((unsigned)sx0 >= cw) sx0 = (int)cw - 1;
    if (sy0 < 0) sy0 = 0; else if ((unsigned)sy0 >= ch) sy0 = (int)ch - 1;
    int sx1 = ((unsigned)(sx0 + 1) < cw) ? sx0 + 1 : sx0;
    int sy1 = ((unsigned)(sy0 + 1) < ch) ? sy0 + 1 : sy0;
    int fx = qx & 0xFF;
    int fy = qy & 0xFF;
    int a = cover[(size_t)sy0 * cw + (unsigned)sx0];
    int b = cover[(size_t)sy0 * cw + (unsigned)sx1];
    int c = cover[(size_t)sy1 * cw + (unsigned)sx0];
    int d = cover[(size_t)sy1 * cw + (unsigned)sx1];
    int top = a + (((b - a) * fx + 128) >> 8);
    int bot = c + (((d - c) * fx + 128) >> 8);
    return (uint8_t)(top + (((bot - top) * fy + 128) >> 8));
}

static void draw_home_cover_crop(uint8_t *fb, const home_book_t *item, EpdRect box, bool dark_fallback) {
    int r = (box.width >= 160) ? 8 : 6;
    if (item && item->path[0] && item->cover && item->cover_width && item->cover_height) {
        unsigned w = item->cover_width, h = item->cover_height;
        book_crop_t crop = book_cover_crop(w, h, (unsigned)box.width, (unsigned)box.height);
        const int contrast = (int)app_settings_system_contrast();
        for (int y = 0; y < box.height; ++y) {
            int qy = (box.height > 1 && crop.height > 1)
                ? (int)((((int64_t)2 * y + 1) * (int64_t)crop.height - box.height) * 256 / (2 * (int64_t)box.height))
                : 0;
            if (qy < 0) qy = 0;
            qy += (int)crop.y << 8;
            for (int x = 0; x < box.width; ++x) {
                int dx = x < r ? r - x : x >= box.width - r ? x - (box.width - r - 1) : 0;
                int dy = y < r ? r - y : y >= box.height - r ? y - (box.height - r - 1) : 0;
                if (dx * dx + dy * dy > r * r) continue;
                uint8_t g;
                if (item->cover_fast) {
                    int sx = (int)crop.x + (int)((uint64_t)x * crop.width / (unsigned)box.width);
                    int sy = qy >> 8;
                    if (sx < 0) sx = 0; else if ((unsigned)sx >= w) sx = (int)w - 1;
                    if (sy < 0) sy = 0; else if ((unsigned)sy >= h) sy = (int)h - 1;
                    g = (item->cover[(unsigned)sy * ((w + 7) / 8) + (unsigned)sx / 8] & (1u << (sx & 7))) ? 255 : 0;
                } else {
                    int qx = (box.width > 1 && crop.width > 1)
                        ? (int)((((int64_t)2 * x + 1) * (int64_t)crop.width - box.width) * 256 / (2 * (int64_t)box.width))
                        : 0;
                    if (qx < 0) qx = 0;
                    qx += (int)crop.x << 8;
                    uint8_t raw8 = home_sample_bilinear8(item->cover, w, h, qx, qy);
                    uint8_t g8 = home_contrast_gray8(raw8, contrast);
                    g = ui_image_dither_gray(g8, box.x + x, box.y + y);
                }
                epd_draw_pixel(box.x + x, box.y + y, g, fb);
            }
        }
        ui_draw_round_rect(fb, box, r, UI_PRESS_BORDER);
    } else if (item && item->path[0]) {
        ui_press_draw_book_cover(fb, box, item->title, item->author,
                                 ui_press_hash_str(item->title) + (dark_fallback ? 1u : 0u));
    } else {
        ui_press_draw_book_cover(fb, box, (box.width < 80) ? "Tủ sách" : "zOnhand", "E-Ink Reader", 42u);
    }
}

static void draw_home_cover_trapezoid(uint8_t *fb, const home_book_t *item,
                                      int x0, int w, int yL0, int yL1, int yR0, int yR1,
                                      bool dark_fallback, bool white_right_cutout) {
    if (!fb || w <= 4 || yL1 <= yL0 || yR1 <= yR0) return;

    if (white_right_cutout) {
        int cut_y0 = (yL0 < yR0 ? yL0 : yR0) - 2;
        int cut_y1 = (yL1 > yR1 ? yL1 : yR1) + 2;
        ui_fill_rect_fast((EpdRect){ x0 + w, cut_y0, 2, cut_y1 - cut_y0 }, UI_PRESS_PAPER, fb);
    }

    bool has_cover = (item && item->path[0] && item->cover && item->cover_width && item->cover_height);
    bool has_book = (item && item->path[0]);
    uint8_t fill_g = has_book ? (dark_fallback ? UI_PRESS_CHARCOAL : UI_PRESS_PAPER) : UI_PRESS_WASH;
    uint8_t border_g = has_book ? UI_PRESS_CHARCOAL : UI_PRESS_RULE_LIGHT;

    if (has_cover) {
        unsigned cw = item->cover_width, ch = item->cover_height;
        book_crop_t crop = book_cover_crop(cw, ch, (unsigned)w, (unsigned)(yR1 - yR0));
        float k = (float)(yR1 - yR0) / (float)(yL1 - yL0);
        const int contrast = (int)app_settings_system_contrast();
        for (int col = 0; col < w; ++col) {
            int px = x0 + col;
            float t = (w > 1) ? ((float)col / (float)(w - 1)) : 0.0f;
            int yt = yL0 + (int)lroundf((float)(yR0 - yL0) * t);
            int yb = yL1 + (int)lroundf((float)(yR1 - yL1) * t);
            int col_h = yb - yt;
            if (col_h < 1) col_h = 1;
            float u = (t * k) / (1.0f + t * (k - 1.0f));
            int qx = ((int)crop.x << 8) + (int)lroundf(u * (float)(crop.width > 1 ? (crop.width - 1) * 256 : 0));
            for (int py = yt; py < yb; ++py) {
                uint8_t g;
                if (item->cover_fast) {
                    int sx = qx >> 8;
                    int sy = (int)crop.y + (int)((uint64_t)(py - yt) * crop.height / (unsigned)col_h);
                    if (sx < 0) sx = 0; else if ((unsigned)sx >= cw) sx = (int)cw - 1;
                    if (sy < 0) sy = 0; else if ((unsigned)sy >= ch) sy = (int)ch - 1;
                    g = (item->cover[(unsigned)sy * ((cw + 7) / 8) + (unsigned)sx / 8] & (1u << (sx & 7))) ? 255 : 0;
                } else {
                    int qy = ((int)crop.y << 8) + (col_h > 1 ? (int)((int64_t)(py - yt) * (int64_t)(crop.height > 1 ? (crop.height - 1) * 256 : 0) / col_h) : 0);
                    uint8_t raw8 = home_sample_bilinear8(item->cover, cw, ch, qx, qy);
                    uint8_t g8 = home_contrast_gray8(raw8, contrast);
                    g = ui_image_dither_gray(g8, px, py);
                }
                epd_draw_pixel(px, py, g, fb);
            }
        }
    } else {
        for (int col = 0; col < w; ++col) {
            int px = x0 + col;
            float t = (w > 1) ? ((float)col / (float)(w - 1)) : 0.0f;
            int yt = yL0 + (int)lroundf((float)(yR0 - yL0) * t);
            int yb = yL1 + (int)lroundf((float)(yR1 - yL1) * t);
            if (yb > yt) {
                ui_fill_rect_fast((EpdRect){ px, yt, 1, yb - yt }, fill_g, fb);
            }
        }
        int cx = x0 + w / 2;
        int cy = (yL0 + yL1 + yR0 + yR1) / 4;
        if (has_book) {
            char tbuf[64];
            snprintf(tbuf, sizeof(tbuf), "%.60s", item->title);
            char *dot = strrchr(tbuf, '.');
            if (dot && dot != tbuf && (!strcmp(dot, ".epub") || !strcmp(dot, ".txt") || !strcmp(dot, ".cbz"))) *dot = '\0';
            ui_press_sanitize_cover_title(tbuf, sizeof(tbuf));
            fit(tbuf, 17, w - 20);
            ui_text_fixed_vc(fb, cx, cy, 17, tbuf, EPD_DRAW_ALIGN_CENTER, dark_fallback);
        } else {
            ui_text_fixed_ink_vc(fb, cx, cy, 16, "Trống", EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
        }
    }

    /* Crisp 1px perspective trapezoid outline */
    for (int col = 0; col < w; ++col) {
        int px = x0 + col;
        float t = (w > 1) ? ((float)col / (float)(w - 1)) : 0.0f;
        int yt = yL0 + (int)lroundf((float)(yR0 - yL0) * t);
        int yb = yL1 + (int)lroundf((float)(yR1 - yL1) * t);
        epd_draw_pixel(px, yt, border_g, fb);
        if (yb > yt) epd_draw_pixel(px, yb - 1, border_g, fb);
    }
    ui_fill_rect_fast((EpdRect){ x0, yL0, 1, yL1 - yL0 }, border_g, fb);
    ui_fill_rect_fast((EpdRect){ x0 + w - 1, yR0, 1, yR1 - yR0 }, border_g, fb);
}

static void draw_wrapped_lines_press(uint8_t *fb, int x, int y, int line_h, int max_lines,
                                     int px, int max_w, const char *text, uint8_t ink, bool ellipsize_last) {
    if (!fb || !text || !text[0]) return;
    const unsigned char *p = (const unsigned char *)text;
    for (int row = 0; row < max_lines && *p; ++row) {
        while (*p == ' ') ++p;
        if (!*p) break;
        char line[160] = {0};
        size_t used = 0, last_sp = 0, last_sp_src = 0;
        bool clipped = false;
        while (p[used] && used + 5 < sizeof(line)) {
            unsigned n = p[used] < 128 ? 1 : (p[used] & 0xe0) == 0xc0 ? 2 : (p[used] & 0xf0) == 0xe0 ? 3 : 4;
            if (strnlen((const char *)p + used, n) < n) break;
            if (n == 1 && p[used] == '_') {
                line[used] = ' ';
            } else {
                memcpy(line + used, p + used, n);
            }
            line[used + n] = '\0';
            if (ui_text_fixed_width_px(px, line) > max_w && used > 0) {
                if (last_sp > 0) {
                    line[last_sp] = '\0';
                    used = last_sp_src;
                } else {
                    line[used] = '\0';
                }
                clipped = true;
                break;
            }
            if (n == 1 && (p[used] == ' ' || p[used] == '_')) {
                last_sp = used;
                last_sp_src = used + 1;
            }
            used += n;
        }
        p += used;
        while (*p == ' ') ++p;
        if (row == max_lines - 1 && (*p || clipped) && ellipsize_last) {
            int ew = ui_text_fixed_width_px(px, "...");
            while (line[0] && ui_text_fixed_width_px(px, line) + ew > max_w) {
                size_t len = strlen(line) - 1;
                while (len > 0 && ((unsigned char)line[len] & 0xC0u) == 0x80u) --len;
                line[len] = '\0';
            }
            if (strlen(line) + 4 <= sizeof(line)) strcat(line, "...");
        }
        ui_text_fixed_ink_vc(fb, x, y + row * line_h, px, line, EPD_DRAW_ALIGN_LEFT, ink);
    }
}

static void pick_home_books(home_book_t **out_hero, home_book_t **out_pick, home_book_t *out_deck[3]) {
    home_book_t *hero = featured();
    if (out_hero) *out_hero = hero;
    home_book_t *pool[6] = {0};
    int pn = 0;
    for (int i = 0; i < 6; ++i) {
        if (s_recent[i].path[0] && &s_recent[i] != hero && strcmp(s_recent[i].path, hero->path) != 0) {
            pool[pn++] = &s_recent[i];
        }
    }
    for (int d = 0; d < 3; ++d) {
        out_deck[d] = (d < pn) ? pool[d] : NULL;
    }
    if (out_pick) {
        if (pn >= 4) {
            *out_pick = pool[3];
        } else if (pn >= 1) {
            home_book_t *best = pool[pn - 1];
            for (int i = pn - 1; i >= 0; --i) {
                if (!pool[i]->has_progress ||
                    (best->has_progress && pool[i]->progress.pct < best->progress.pct)) {
                    best = pool[i];
                }
            }
            *out_pick = best;
        } else {
            *out_pick = hero->path[0] ? hero : NULL;
        }
    }
}

static void draw_stars_row(uint8_t *fb, int cx, int cy, int stars, uint8_t ink, uint8_t muted) {
    const int total = 5;
    const int spacing = 16;
    int x0 = cx - ((total - 1) * spacing) / 2;
    for (int i = 0; i < total; ++i) {
        int sx = x0 + i * spacing;
        if (i < stars) {
            for (int dy = -4; dy <= 4; ++dy) {
                int span = 4 - (dy < 0 ? -dy : dy);
                ui_fill_rect_fast((EpdRect){ sx - span, cy + dy, span * 2 + 1, 1 }, ink, fb);
            }
        } else {
            ui_press_draw_ring_clipped(fb, sx, cy, 4, 1, 0, muted);
        }
    }
}

static void salon_draw_card(uint8_t *fb, EpdRect box, uint8_t fill, uint8_t border, bool tactile) {
    if (tactile && fill != UI_PRESS_INK) {
        ui_tactile_draw_shadow_box(fb, box, UI_TACTILE_RADIUS_MD, fill, 2, 2, false);
    } else {
        ui_press_draw_folio_card(fb, box, fill, border);
    }
}

static void salon_draw_btn(uint8_t *fb, EpdRect box, const char *label, int icon, bool primary, bool tactile) {
    if (tactile) {
        ui_tactile_draw_keycap_btn(fb, box, label, icon, primary, false);
    } else {
        ui_press_draw_btn(fb, box, label, icon, primary);
    }
}

static EpdRect salon_choice_card_rect(int idx) {
    return (EpdRect){ 36 + idx * 210, 358, 192, 430 };
}

static EpdRect salon_theme_pill_rect(uint8_t t) {
    return (EpdRect){ 36 + (int)t * 123, 260, 118, 44 };
}

static EpdRect salon_badge_cell_rect(int slot_in_page) {
    int col = slot_in_page % 3;
    int row = slot_in_page / 3;
    return (EpdRect){ 36 + col * 210, 334 + row * 200, 192, 188 };
}

static EpdRect salon_prev_btn_rect(void) { return (EpdRect){ 36, 944, 184, 52 }; }
static EpdRect salon_next_btn_rect(void) { return (EpdRect){ 464, 944, 184, 52 }; }
static EpdRect salon_mode_core_rect(void) { return (EpdRect){ 396, 216, 118, 38 }; }
static EpdRect salon_mode_ext_rect(void)  { return (EpdRect){ 520, 216, 128, 38 }; }
static EpdRect salon_pack_refresh_rect(void) { return (EpdRect){ 500, 232, 136, 48 }; }
static EpdRect salon_pack_row_rect(int i) { return (EpdRect){ 36, 308 + i * 108, 612, 98 }; }
static EpdRect salon_pack_dl_rect(int i) { return (EpdRect){ 498, 308 + i * 108 + 25, 138, 48 }; }
static EpdRect salon_pack_view_rect(int i) { return (EpdRect){ 432, 308 + i * 108 + 25, 108, 48 }; }
static EpdRect salon_pack_del_rect(int i) { return (EpdRect){ 548, 308 + i * 108 + 25, 88, 48 }; }

static EpdRect salon_ext_pack_pill_rect(uint32_t idx, uint32_t count) {
    if (count == 0u) return (EpdRect){ 36, 260, 140, 44 };
    int gap = 8;
    int pw = (count == 1u) ? 220 : (612 - (int)(count - 1u) * gap) / (int)count;
    return (EpdRect){ 36 + (int)idx * (pw + gap), 260, pw, 44 };
}

static const char *salon_ext_short_name(uint8_t cat, const char *fallback) {
    switch (cat) {
        case ZPACK_CAT_GENRE: return "Thể loại";
        case ZPACK_CAT_RITUAL: return "Nghi thức";
        case ZPACK_CAT_ARCANA: return "Huyền ảo";
        case ZPACK_CAT_MAGIC: return "Ma thuật";
        case ZPACK_CAT_LANDMARK_VN: return "Đ.Danh VN";
        case ZPACK_CAT_LANDMARK_WORLD: return "Thế giới";
        default: return fallback ? fallback : "Gói";
    }
}

static const char *salon_rarity_tag(uint8_t r) {
    switch (r) {
        case 4u: return "ĐỘC BẢN";
        case 3u: return "DI SẢN";
        case 2u: return "HIẾM";
        case 1u: return "TINH";
        default: return "THƯỜNG";
    }
}

static uint32_t salon_ext_mounted_index_by_id(const char *pack_id) {
    uint32_t n = zpack_mounted_count();
    for (uint32_t i = 0u; i < n; ++i) {
        const zpack_mounted_t *p = zpack_get_mounted(i);
        if (p && strcmp(p->pack_id, pack_id) == 0) return i;
    }
    return UINT32_MAX;
}

static void render_salon(uint8_t *fb) {
    bool tactile = ui_theme_is_tactile();
    zpack_manager_init();
    ui_nav_status(fb);
    if (tactile) {
        ui_fill_rect_fast((EpdRect){0, 62, UI_LOCK_WIDTH, 1034}, UI_TACTILE_CANVAS, fb);
        ui_fill_rect_fast((EpdRect){0, 62, UI_LOCK_WIDTH, 2}, UI_TACTILE_BORDER, fb);
    }
    ui_nav_back(fb, 36, 78);
    ui_text_fixed_vc(fb, 114, 96, 40, "Hộp Kho Báu", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_ink_vc(fb, 114, 130, 27, "Tích Mực mở phong thư · Sưu tầm",
                         EPD_DRAW_ALIGN_LEFT, tactile ? UI_TACTILE_MUTED : UI_PRESS_MUTED);
    if (tactile) {
        ui_tactile_draw_kbd_chip(fb, (EpdRect){524, 84, 124, 34}, "PHÍM NỔI", false);
        ui_fill_rect_fast((EpdRect){36, 150, 612, 2}, UI_TACTILE_INK, fb);
    } else {
        ui_press_draw_double_rule(fb, 36, 150, 612);
    }

    static const char *const tabs[4] = { "Khai Ấn", "Dấu Ấn", "Kho Báu", "Kho Gói" };
    if (s_salon_tab < 0 || s_salon_tab > 3) s_salon_tab = 0;
    ui_press_draw_tab_strip(fb, salon_tabs_rect(), tabs, 4, s_salon_tab);

    zaward_state_t st;
    zreading_awards_get_state(&st);

    if (s_salon_tab == 0) {
        /* Tab 0: Khai Ấn Phong Bì (60 Mực, Pity 5 Hiếm+, Pity 12 Choice-of-3) */
        salon_draw_card(fb, (EpdRect){ 36, 224, 612, 72 }, UI_PRESS_WASH, UI_PRESS_BORDER, tactile);
        char buf[96];
        snprintf(buf, sizeof(buf), "%lu Mực · %lu Mảnh",
                 (unsigned long)st.ink_points, (unsigned long)st.fragments);
        fit(buf, 28, 204);
        ui_text_fixed_ink_vc(fb, 52, 244, 26, "NGÂN KHỐ MỰC", EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
        ui_text_fixed_vc(fb, 52, 274, 28, buf, EPD_DRAW_ALIGN_LEFT, false);

        snprintf(buf, sizeof(buf), "Bậc %lu · %.48s",
                 (unsigned long)zreading_awards_level(st.total_xp),
                 zreading_awards_rank_title(st.total_xp));
        fit(buf, 27, 198);
        ui_text_fixed_ink_vc(fb, 266, 244, 26, "DANH HIỆU", EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
        ui_text_fixed_ink_vc(fb, 266, 274, 27, buf, EPD_DRAW_ALIGN_LEFT, UI_PRESS_CHARCOAL);

        snprintf(buf, sizeof(buf), "%lu/5 · %lu/12",
                 (unsigned long)st.pity_sr, (unsigned long)st.pity_new);
        fit(buf, 27, 168);
        ui_text_fixed_ink_vc(fb, 632, 244, 26, "PITY HIẾM/MỚI", EPD_DRAW_ALIGN_RIGHT, UI_PRESS_MUTED);
        ui_text_fixed_ink_vc(fb, 632, 274, 27, buf, EPD_DRAW_ALIGN_RIGHT, UI_PRESS_INK);

        if (st.pending_choice_active && st.pending_choice_count > 0u) {
            salon_draw_card(fb, (EpdRect){ 36, 302, 612, 48 }, UI_PRESS_INK, UI_PRESS_INK, false);
            snprintf(buf, sizeof(buf), "PITY 12 — CHỌN 1 TRONG %u HUY HIỆU MỚI",
                     (unsigned)st.pending_choice_count);
            fit(buf, 24, 592);
            ui_text_fixed_vc(fb, 342, 326, 24, buf, EPD_DRAW_ALIGN_CENTER, true);

            for (uint8_t i = 0u; i < st.pending_choice_count && i < 3u; ++i) {
                uint8_t cid = st.pending_choices[i];
                EpdRect cbox = salon_choice_card_rect((int)i);
                salon_draw_card(fb, cbox, UI_PRESS_PAPER, UI_PRESS_INK, tactile);
                ui_draw_round_rect(fb, ui_inset_rect(cbox, 4), 4, UI_PRESS_BORDER);

                zaward_rarity_t cr = zreading_awards_relic_rarity(cid);
                EpdRect rpill = { cbox.x + 20, cbox.y + 14, cbox.width - 40, 32 };
                ui_fill_round_rect(fb, rpill, 4, (cr >= ZAWARD_SR) ? UI_PRESS_INK : UI_PRESS_WASH);
                ui_draw_round_rect(fb, rpill, 4, UI_PRESS_INK);
                ui_text_fixed_vc(fb, cbox.x + cbox.width / 2, rpill.y + 16, 24,
                                 zreading_awards_rarity_label(cr), EPD_DRAW_ALIGN_CENTER, (cr >= ZAWARD_SR));

                ui_press_draw_badge_100(fb, cbox.x + cbox.width / 2, cbox.y + 130, 112, cid, false, false);

                char cname[64];
                snprintf(cname, sizeof(cname), "%.44s", zreading_awards_relic_name(cid));
                fit(cname, 25, cbox.width - 18);
                ui_text_fixed_vc(fb, cbox.x + cbox.width / 2, cbox.y + 242, 25, cname, EPD_DRAW_ALIGN_CENTER, false);

                char ctheme[64];
                snprintf(ctheme, sizeof(ctheme), "%.44s", zreading_awards_theme_name(zreading_awards_relic_theme(cid)));
                fit(ctheme, 24, cbox.width - 18);
                ui_text_fixed_ink_vc(fb, cbox.x + cbox.width / 2, cbox.y + 276, 24, ctheme,
                                     EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);

                salon_draw_btn(fb, (EpdRect){ cbox.x + 12, cbox.y + cbox.height - 60, cbox.width - 24, 48 },
                               "Chọn Ấn", UI_ICON_BOOKMARK_CHECK, true, tactile);
            }
        } else if (s_bag_stage == BAG_SEALED || (s_bag_stage == BAG_REVEALED && !s_has_last_pull)) {
            EpdRect bag_box = { 146, 304, 392, 246 };
            ui_press_draw_blind_bag(fb, bag_box, false);
            ui_text_fixed_ink_vc(fb, 342, 576, 24,
                                 "Phong thư niêm sáp · Chạm để khai ấn",
                                 EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
            if (st.ink_points >= ZAWARD_PULL_COST) {
                salon_draw_btn(fb, (EpdRect){ 48, 608, 588, 66 },
                               "Khai Ấn (-60 Mực)", UI_ICON_ZAP, true, tactile);
            } else {
                snprintf(buf, sizeof(buf), "Cần %lu / 60 Mực", (unsigned long)st.ink_points);
                salon_draw_btn(fb, (EpdRect){ 48, 608, 588, 66 }, buf, UI_ICON_BOOK_OPEN, false, tactile);
            }
        } else if (s_bag_stage == BAG_TEARING) {
            EpdRect bag_box = { 146, 308, 392, 260 };
            ui_press_draw_blind_bag(fb, bag_box, true);
            ui_text_fixed_vc(fb, 342, 600, 32, "Đang khai ấn phong thư...",
                             EPD_DRAW_ALIGN_CENTER, false);
            ui_text_fixed_ink_vc(fb, 342, 636, 24, "Chạm màn hình để xem ấn phẩm ngay",
                                 EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
        } else {
            const zaward_pull_result_t *pr = &s_last_pull;
            bool dark_card = (pr->rarity >= ZAWARD_SSR);
            EpdRect card = { 76, 302, 532, 474 };
            salon_draw_card(fb, card,
                            dark_card ? UI_PRESS_INK
                            : (pr->rarity >= ZAWARD_R ? UI_PRESS_WASH : UI_PRESS_PAPER),
                            UI_PRESS_INK, tactile && !dark_card);
            if (pr->rarity >= ZAWARD_SR) {
                ui_draw_round_rect(fb, ui_inset_rect(card, 6), 6,
                                   dark_card ? UI_PRESS_PAPER : UI_PRESS_CHARCOAL);
            }

            const char *rar_lbl = zreading_awards_rarity_label(pr->rarity);
            EpdRect pill = { 202, 320, 280, 40 };
            ui_fill_round_rect(fb, pill, 6, dark_card ? UI_PRESS_PAPER : UI_PRESS_INK);
            ui_text_fixed_vc(fb, 342, 340, 26, rar_lbl, EPD_DRAW_ALIGN_CENTER, !dark_card);

            ui_press_draw_badge_100(fb, 342, 444, 132, pr->relic_id, false, dark_card);

            char rname_b[64];
            snprintf(rname_b, sizeof(rname_b), "%.44s", zreading_awards_relic_name(pr->relic_id));
            fit(rname_b, 30, 496);
            ui_text_fixed_vc(fb, 342, 548, 30, rname_b, EPD_DRAW_ALIGN_CENTER, dark_card);

            {
                char desc_c[112];
                snprintf(desc_c, sizeof(desc_c), "%.80s", zreading_awards_relic_desc(pr->relic_id));
                fit(desc_c, 25, 496);
                if (dark_card) {
                    ui_text_fixed_vc(fb, 342, 594, 25, desc_c, EPD_DRAW_ALIGN_CENTER, true);
                } else {
                    ui_text_fixed_ink_vc(fb, 342, 594, 25, desc_c, EPD_DRAW_ALIGN_CENTER, UI_PRESS_CHARCOAL);
                }
            }

            if (pr->unlocked_unique_id < ZBADGE_COUNT) {
                snprintf(buf, sizeof(buf), "HOÀN BỘ 20/20! +%lu MỰC",
                         (unsigned long)pr->bonus_ink);
            } else if (pr->is_new) {
                snprintf(buf, sizeof(buf), "KHAI ẤN MỚI · #%03u/100",
                         (unsigned)pr->relic_id + 1u);
            } else {
                snprintf(buf, sizeof(buf), "TRÙNG · TÁCH +%lu MẢNH",
                         (unsigned long)pr->refund_points);
            }
            fit(buf, 26, 496);
            ui_text_fixed_vc(fb, 342, 646, 26, buf, EPD_DRAW_ALIGN_CENTER, dark_card);
            draw_stars_row(fb, 342, 682, pr->new_stars,
                           dark_card ? UI_PRESS_PAPER : UI_PRESS_INK,
                           dark_card ? UI_PRESS_RULE_LIGHT : UI_PRESS_BORDER);

            char sub_hint[96];
            if (pr->unlocked_unique_id < ZBADGE_COUNT) {
                snprintf(sub_hint, sizeof(sub_hint), "Độc bản: %.44s",
                         zreading_awards_relic_name(pr->unlocked_unique_id));
            } else {
                snprintf(sub_hint, sizeof(sub_hint), "Mảnh: %lu · Sở hữu: %lu/100",
                         (unsigned long)st.fragments,
                         (unsigned long)zreading_awards_total_relics_owned(&st));
            }
            fit(sub_hint, 24, 496);
            if (dark_card) {
                ui_text_fixed_vc(fb, 342, 728, 24, sub_hint, EPD_DRAW_ALIGN_CENTER, true);
            } else {
                ui_text_fixed_ink_vc(fb, 342, 728, 24, sub_hint, EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
            }

            salon_draw_btn(fb, (EpdRect){ 48, 790, 284, 64 },
                           "Trang bị", UI_ICON_BOOKMARK_CHECK, true, tactile);
            salon_draw_btn(fb, (EpdRect){ 352, 790, 284, 64 },
                           (st.ink_points >= ZAWARD_PULL_COST) ? "Mở tiếp (60M)" : "Cần 60 Mực",
                           UI_ICON_ZAP, (st.ink_points >= ZAWARD_PULL_COST), tactile);
        }

        if (s_bag_stage == BAG_SEALED || s_bag_stage == BAG_TEARING) {
            salon_draw_card(fb, (EpdRect){ 36, 694, 612, 168 }, UI_PRESS_WASH, UI_PRESS_CHARCOAL, tactile);
            ui_text_fixed_ink_vc(fb, 54, 720, 27, "GHI CHÚ KHAI ẤN",
                                 EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
            ui_text_fixed_ink_vc(fb, 54, 756, 25,
                                 "· Đọc sách đều để tích Mực (60 Mực / phong thư).",
                                 EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
            ui_text_fixed_ink_vc(fb, 54, 792, 25,
                                 "· 5 lượt chắc chắn Hiếm+; 12 lượt chọn 1 trong 3.",
                                 EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
            ui_text_fixed_ink_vc(fb, 54, 828, 25,
                                 "· Ấn trùng đổi thành Mảnh để đúc mẫu thiếu.",
                                 EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
        } else {
            salon_draw_card(fb, (EpdRect){ 36, 870, 612, 144 }, UI_PRESS_WASH, UI_PRESS_CHARCOAL, tactile);
            ui_text_fixed_ink_vc(fb, 54, 896, 27, "GHI CHÚ KHO BÁU",
                                 EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
            ui_text_fixed_ink_vc(fb, 54, 934, 25,
                                 "· Trang bị ấn phẩm yêu thích lên trang chủ.",
                                 EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
            ui_text_fixed_ink_vc(fb, 54, 972, 25,
                                 "· Ấn trùng đổi thành Mảnh để đúc mẫu thiếu.",
                                 EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
        }
    } else if (s_salon_tab == 1) {
        /* Tab 1: 6 Achievement Medal Branches x 6 Tiers = 36 Dấu Ấn */
        char sum[64];
        snprintf(sum, sizeof(sum), "Dấu ấn: %lu / 36 huy hiệu",
                 (unsigned long)zreading_awards_total_medals_unlocked(&st));
        ui_text_fixed_ink_vc(fb, 36, 234, 25, sum, EPD_DRAW_ALIGN_LEFT, UI_PRESS_CHARCOAL);
        ui_text_fixed_ink_vc(fb, 648, 234, 24, "+5..+40 Mực / bậc",
                             EPD_DRAW_ALIGN_RIGHT, UI_PRESS_MUTED);

        static const char *const units[ZAWARD_MEDAL_COUNT] = {
            "ngày", "trang", "phút", "cuốn", "buổi", "huy hiệu"
        };
        static const char *const tier_r[ZAWARD_MEDAL_TIERS] = { "I", "II", "III", "IV", "V", "VI" };

        for (uint8_t m = 0; m < ZAWARD_MEDAL_COUNT; ++m) {
            int col = (int)(m % 2u);
            int row = (int)(m / 2u);
            EpdRect card = { 36 + col * 316, 256 + row * 272, 296, 258 };
            uint8_t tier = st.medal_tiers[m];
            if (tier > ZAWARD_MEDAL_TIERS) tier = ZAWARD_MEDAL_TIERS;
            salon_draw_card(fb, card,
                            tier > 0u ? UI_PRESS_WASH : UI_PRESS_PAPER,
                            tier >= 4u ? UI_PRESS_INK : UI_PRESS_BORDER, tactile);
            ui_press_draw_medal_badge(fb, card.x + 44, card.y + 52, 26, m, tier);

            ui_text_fixed_ink_vc(fb, card.x + 82, card.y + 30, 24,
                                 zreading_awards_medal_tier_name(tier),
                                 EPD_DRAW_ALIGN_LEFT, tier > 0u ? UI_PRESS_INK : UI_PRESS_MUTED);
            for (int t = 0; t < (int)ZAWARD_MEDAL_TIERS; ++t) {
                EpdRect tb = { card.x + 82 + t * 33, card.y + 52, 30, 28 };
                bool lit = ((t + 1) <= (int)tier);
                ui_fill_round_rect(fb, tb, 3, lit ? UI_PRESS_INK : UI_PRESS_PAPER);
                ui_draw_round_rect(fb, tb, 3, lit ? UI_PRESS_INK : UI_PRESS_BORDER);
                ui_text_fixed_vc(fb, tb.x + tb.width / 2, tb.y + tb.height / 2, 22,
                                 tier_r[t], EPD_DRAW_ALIGN_CENTER, lit);
            }

            char mtitle[48];
            snprintf(mtitle, sizeof(mtitle), "%s", zreading_awards_medal_name(m));
            fit(mtitle, 28, card.width - 36);
            ui_text_fixed_vc(fb, card.x + 18, card.y + 118, 28, mtitle,
                             EPD_DRAW_ALIGN_LEFT, false);

            uint32_t cur_v = zreading_awards_medal_value(&st, m);
            uint8_t next_t = tier < ZAWARD_MEDAL_TIERS ? (uint8_t)(tier + 1u) : ZAWARD_MEDAL_TIERS;
            uint32_t tgt_v = zreading_awards_medal_target(m, next_t);

            char ptxt[52];
            if (tier >= ZAWARD_MEDAL_TIERS) {
                snprintf(ptxt, sizeof(ptxt), "%lu %s (Tối đa)", (unsigned long)cur_v, units[m]);
            } else {
                snprintf(ptxt, sizeof(ptxt), "%lu / %lu %s", (unsigned long)cur_v, (unsigned long)tgt_v, units[m]);
            }
            fit(ptxt, 24, card.width - 36);
            ui_text_fixed_ink_vc(fb, card.x + 18, card.y + 156, 24, ptxt, EPD_DRAW_ALIGN_LEFT, UI_PRESS_CHARCOAL);

            EpdRect track = { card.x + 18, card.y + 182, card.width - 36, 10 };
            ui_fill_round_rect(fb, track, 5, UI_PRESS_TRACK);
            uint32_t fill_pct = (tier >= ZAWARD_MEDAL_TIERS) ? 100u : (tgt_v ? (cur_v * 100u / tgt_v) : 0u);
            if (fill_pct > 100u) fill_pct = 100u;
            if (fill_pct > 0u) {
                int fw = (int)((uint32_t)track.width * fill_pct / 100u);
                if (fw < 8) fw = 8;
                ui_fill_round_rect(fb, (EpdRect){ track.x, track.y, fw, track.height }, 5, UI_PRESS_INK);
            }

            if (tier >= ZAWARD_MEDAL_TIERS) {
                ui_text_fixed_ink_vc(fb, card.x + 18, card.y + 220, 24,
                                     "Trọn 6 bậc nhánh này", EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
            } else {
                snprintf(ptxt, sizeof(ptxt), "%.14s: +%lu Mực",
                         zreading_awards_medal_tier_name(next_t),
                         (unsigned long)zreading_awards_medal_reward(next_t));
                fit(ptxt, 24, card.width - 36);
                ui_text_fixed_ink_vc(fb, card.x + 18, card.y + 220, 24, ptxt, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
            }
        }
    } else if (s_salon_tab == 2) {
        /* Tab 2: Tàng Thư — Core 100 Badges OR Installed External Packs on microSD */
        uint32_t np = zpack_mounted_count();
        if (s_salon_ext_mode && np == 0u) s_salon_ext_mode = false;

        char sum[112];
        if (!s_salon_ext_mode) {
            snprintf(sum, sizeof(sum), "Lõi: %lu / 100 Huy Hiệu",
                     (unsigned long)zreading_awards_total_relics_owned(&st));
        } else {
            snprintf(sum, sizeof(sum), "Gói SD: %lu / %lu Huy Hiệu",
                     (unsigned long)zpack_total_mounted_owned(),
                     (unsigned long)zpack_total_mounted_items());
        }
        fit(sum, 25, 352);
        ui_text_fixed_ink_vc(fb, 36, 235, 25, sum, EPD_DRAW_ALIGN_LEFT, UI_PRESS_CHARCOAL);

        EpdRect mc = salon_mode_core_rect();
        EpdRect me = salon_mode_ext_rect();
        if (tactile) {
            ui_tactile_draw_shadow_box(fb, mc, UI_TACTILE_RADIUS_SM,
                                       !s_salon_ext_mode ? UI_PRESS_INK : UI_TACTILE_PAPER, 1, 1, !s_salon_ext_mode);
            ui_tactile_draw_shadow_box(fb, me, UI_TACTILE_RADIUS_SM,
                                       s_salon_ext_mode ? UI_PRESS_INK : UI_TACTILE_PAPER, 1, 1, s_salon_ext_mode);
        } else {
            ui_fill_round_rect(fb, mc, 4, !s_salon_ext_mode ? UI_PRESS_INK : UI_PRESS_PAPER);
            ui_draw_round_rect(fb, mc, 4, !s_salon_ext_mode ? UI_PRESS_INK : UI_PRESS_BORDER);
            ui_fill_round_rect(fb, me, 4, s_salon_ext_mode ? UI_PRESS_INK : UI_PRESS_PAPER);
            ui_draw_round_rect(fb, me, 4, s_salon_ext_mode ? UI_PRESS_INK : UI_PRESS_BORDER);
        }
        ui_text_fixed_vc(fb, mc.x + mc.width / 2, mc.y + mc.height / 2, 23,
                         "Lõi 100", EPD_DRAW_ALIGN_CENTER, !s_salon_ext_mode);
        char ext_lbl[32];
        snprintf(ext_lbl, sizeof(ext_lbl), np > 0u ? "Mở rộng (%lu)" : "Mở rộng+", (unsigned long)np);
        fit(ext_lbl, 23, me.width - 10);
        ui_text_fixed_vc(fb, me.x + me.width / 2, me.y + me.height / 2, 23,
                         ext_lbl, EPD_DRAW_ALIGN_CENTER, s_salon_ext_mode);

        if (!s_salon_ext_mode) {
            if (s_salon_theme >= ZAWARD_THEME_COUNT) s_salon_theme = 0u;
            if (s_salon_page > 2u) s_salon_page = 0u;

            static const char *const short_t[ZAWARD_THEME_COUNT] = {
                "Bàn sớm", "Mưa", "Sách cũ", "Tàu đêm", "Khu vườn"
            };
            for (uint8_t t = 0u; t < ZAWARD_THEME_COUNT; ++t) {
                EpdRect pb = salon_theme_pill_rect(t);
                bool active = (t == s_salon_theme);
                if (tactile) {
                    ui_tactile_draw_shadow_box(fb, pb, UI_TACTILE_RADIUS_SM,
                                               active ? UI_PRESS_INK : UI_TACTILE_PAPER, 2, 1, active);
                } else {
                    ui_fill_round_rect(fb, pb, 4, active ? UI_PRESS_INK : UI_PRESS_PAPER);
                    ui_draw_round_rect(fb, pb, 4, active ? UI_PRESS_INK : UI_PRESS_BORDER);
                }
                char plbl[32];
                snprintf(plbl, sizeof(plbl), "%s", short_t[t]);
                fit(plbl, 23, pb.width - 8);
                ui_text_fixed_vc(fb, pb.x + pb.width / 2, pb.y + pb.height / 2, 23,
                                 plbl, EPD_DRAW_ALIGN_CENTER, active);
            }

            uint32_t t_owned = zreading_awards_theme_owned_count(&st, s_salon_theme);
            snprintf(sum, sizeof(sum), "Bộ 0%u: %.44s (%lu/20)",
                     (unsigned)s_salon_theme + 1u,
                     zreading_awards_theme_name(s_salon_theme),
                     (unsigned long)t_owned);
            fit(sum, 24, 470);
            ui_text_fixed_ink_vc(fb, 36, 318, 24, sum, EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
            snprintf(sum, sizeof(sum), "Trang %u/3", (unsigned)s_salon_page + 1u);
            ui_text_fixed_ink_vc(fb, 648, 318, 24, sum, EPD_DRAW_ALIGN_RIGHT, UI_PRESS_MUTED);

            uint8_t start_slot = (uint8_t)(s_salon_page * 9u);
            uint8_t end_slot = (uint8_t)(start_slot + 9u);
            if (end_slot > ZAWARD_PER_THEME) end_slot = ZAWARD_PER_THEME;

            for (uint8_t s = start_slot; s < end_slot; ++s) {
                int idx_in_page = (int)(s - start_slot);
                uint8_t id = (uint8_t)(s_salon_theme * ZAWARD_PER_THEME + s);
                EpdRect cell = salon_badge_cell_rect(idx_in_page);
                bool owned = (st.relic_stars[id] > 0u);
                bool eq = (st.equipped_seal == id) && !zpack_has_equipped_item(NULL, 0u, NULL, 0u);
                zaward_rarity_t rar = zreading_awards_relic_rarity(id);
                uint32_t craft_cost = zreading_awards_craft_cost(rar);

                salon_draw_card(fb, cell,
                                eq ? UI_PRESS_WASH : UI_PRESS_PAPER,
                                eq ? UI_PRESS_INK : UI_PRESS_BORDER, tactile);
                if (eq) ui_draw_round_rect(fb, ui_inset_rect(cell, 2), UI_PRESS_RADIUS_MD, UI_PRESS_INK);

                const char *rtag = (rar == ZAWARD_UNIQUE) ? "ĐỘC BẢN"
                                 : (rar == ZAWARD_SSR) ? "DI SẢN"
                                 : (rar == ZAWARD_SR) ? "HIẾM"
                                 : (rar == ZAWARD_R) ? "TINH" : "THƯỜNG";
                char top_l[40];
                snprintf(top_l, sizeof(top_l), "#%02u · %s", (unsigned)s + 1u, rtag);
                fit(top_l, 22, cell.width - 88);
                ui_text_fixed_ink_vc(fb, cell.x + 8, cell.y + 18, 22, top_l, EPD_DRAW_ALIGN_LEFT,
                                     owned ? UI_PRESS_INK : UI_PRESS_MUTED);

                if (eq) {
                    ui_fill_round_rect(fb, (EpdRect){ cell.x + cell.width - 74, cell.y + 6, 68, 24 }, 4, UI_PRESS_INK);
                    ui_text_fixed_vc(fb, cell.x + cell.width - 40, cell.y + 18, 22,
                                     "ĐEO", EPD_DRAW_ALIGN_CENTER, true);
                } else if (!owned && craft_cost > 0u) {
                    bool can_craft = (st.fragments >= craft_cost);
                    char clbl[32];
                    snprintf(clbl, sizeof(clbl), "ĐÚC%lu", (unsigned long)craft_cost);
                    EpdRect cp = { cell.x + cell.width - 74, cell.y + 6, 68, 24 };
                    ui_fill_round_rect(fb, cp, 4, can_craft ? UI_PRESS_INK : UI_PRESS_PAPER);
                    ui_draw_round_rect(fb, cp, 4, can_craft ? UI_PRESS_INK : UI_PRESS_BORDER);
                    fit(clbl, 22, cp.width - 4);
                    ui_text_fixed_vc(fb, cp.x + 34, cp.y + 12, 22, clbl, EPD_DRAW_ALIGN_CENTER, can_craft);
                }

                if (owned) {
                    ui_press_draw_badge_100(fb, cell.x + cell.width / 2, cell.y + 82, 82, id, false, false);
                } else {
                    ui_press_draw_mystery_envelope(fb, cell.x + cell.width / 2, cell.y + 82, 56,
                                                   rar == ZAWARD_UNIQUE, false);
                }

                char rname[64];
                if (owned) {
                    snprintf(rname, sizeof(rname), "%.44s", zreading_awards_relic_name(id));
                } else {
                    snprintf(rname, sizeof(rname), "Phong thư #%02u", (unsigned)s + 1u);
                }
                fit(rname, 24, cell.width - 12);
                ui_text_fixed_ink_vc(fb, cell.x + cell.width / 2, cell.y + 142, 24, rname,
                                     EPD_DRAW_ALIGN_CENTER, owned ? UI_PRESS_INK : UI_PRESS_MUTED);

                if (owned) {
                    draw_stars_row(fb, cell.x + cell.width / 2, cell.y + 170, st.relic_stars[id],
                                   UI_PRESS_INK, UI_PRESS_RULE_LIGHT);
                } else if (rar == ZAWARD_UNIQUE) {
                    ui_text_fixed_ink_vc(fb, cell.x + cell.width / 2, cell.y + 170, 23,
                                         "19/20 tự mở", EPD_DRAW_ALIGN_CENTER, UI_PRESS_INK);
                } else if (craft_cost > 0u) {
                    ui_text_fixed_ink_vc(fb, cell.x + cell.width / 2, cell.y + 170, 23,
                                         (st.fragments >= craft_cost) ? "Chạm để đúc" : "Mảnh/Khai Ấn",
                                         EPD_DRAW_ALIGN_CENTER,
                                         (st.fragments >= craft_cost) ? UI_PRESS_INK : UI_PRESS_MUTED);
                } else {
                    ui_text_fixed_ink_vc(fb, cell.x + cell.width / 2, cell.y + 170, 23,
                                         "60 Mực", EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
                }
            }

            if (s_salon_page == 2u) {
                EpdRect spot = { 36, 542, 612, 386 };
                uint8_t uid = (uint8_t)(s_salon_theme * ZAWARD_PER_THEME + 19u);
                bool u_owned = (st.relic_stars[uid] > 0u);
                salon_draw_card(fb, spot, u_owned ? UI_PRESS_INK : UI_PRESS_WASH, UI_PRESS_INK, tactile && !u_owned);
                if (u_owned) {
                    ui_press_draw_badge_100(fb, spot.x + 114, spot.y + 194, 164, uid, false, true);
                } else {
                    ui_press_draw_mystery_envelope(fb, spot.x + 114, spot.y + 194, 108, true, false);
                }
                ui_text_fixed_vc(fb, spot.x + 220, spot.y + 68, 24,
                                 u_owned ? "BẢO VẬT ĐÃ KHAI MỞ" : "PHONG THƯ BÍ MẬT (#20)",
                                 EPD_DRAW_ALIGN_LEFT, u_owned);
                char uname[64];
                if (u_owned) {
                    snprintf(uname, sizeof(uname), "%.44s", zreading_awards_relic_name(uid));
                } else {
                    snprintf(uname, sizeof(uname), "Ấn phẩm bí mật");
                }
                fit(uname, 32, 368);
                ui_text_fixed_vc(fb, spot.x + 220, spot.y + 116, 32, uname, EPD_DRAW_ALIGN_LEFT, u_owned);

                uint32_t non_uniq = t_owned;
                if (u_owned && non_uniq > 0u) --non_uniq;
                snprintf(sum, sizeof(sum), "Tiến độ bộ: %lu / 19 huy hiệu",
                         (unsigned long)non_uniq);
                ui_text_fixed_ink_vc(fb, spot.x + 220, spot.y + 168, 25, sum, EPD_DRAW_ALIGN_LEFT,
                                     u_owned ? UI_PRESS_PAPER : UI_PRESS_CHARCOAL);
                ui_text_fixed_ink_vc(fb, spot.x + 220, spot.y + 210, 24,
                                     "· Tự mở khi đủ 19 mẫu trong bộ.",
                                     EPD_DRAW_ALIGN_LEFT, u_owned ? UI_PRESS_RULE_LIGHT : UI_PRESS_MUTED);
                ui_text_fixed_ink_vc(fb, spot.x + 220, spot.y + 244, 24,
                                     "· Kèm thưởng +25 Mực khi trọn bộ.",
                                     EPD_DRAW_ALIGN_LEFT, u_owned ? UI_PRESS_RULE_LIGHT : UI_PRESS_MUTED);

                EpdRect ptrack = { spot.x + 220, spot.y + 318, 360, 14 };
                ui_fill_round_rect(fb, ptrack, 7, u_owned ? UI_PRESS_CHARCOAL : UI_PRESS_TRACK);
                int pw = (int)(non_uniq * (uint32_t)ptrack.width / 19u);
                if (pw > ptrack.width) pw = ptrack.width;
                if (pw > 0) {
                    ui_fill_round_rect(fb, (EpdRect){ ptrack.x, ptrack.y, pw, ptrack.height }, 7,
                                       u_owned ? UI_PRESS_PAPER : UI_PRESS_INK);
                }
            }

            salon_draw_btn(fb, salon_prev_btn_rect(), "Trước", UI_ICON_CHEVRON_LEFT, s_salon_page > 0u, tactile);
            salon_draw_card(fb, (EpdRect){ 228, 944, 228, 52 }, UI_PRESS_WASH, UI_PRESS_BORDER, tactile);
            snprintf(sum, sizeof(sum), "Tr.%u/3 · %lu/20", (unsigned)s_salon_page + 1u, (unsigned long)t_owned);
            ui_text_fixed_vc(fb, 342, 970, 24, sum, EPD_DRAW_ALIGN_CENTER, false);
            salon_draw_btn(fb, salon_next_btn_rect(), "Sau", UI_ICON_CHEVRON_RIGHT, s_salon_page < 2u, tactile);
        } else {
            /* Installed External `.zpk` Packs on SD (lazy fseek + 16-slot PSRAM LRU) */
            if (s_salon_ext_pack >= np) s_salon_ext_pack = 0u;
            const zpack_mounted_t *pack = zpack_get_mounted(s_salon_ext_pack);
            uint32_t max_pages = pack ? (uint32_t)((pack->item_count + 8u) / 9u) : 1u;
            if (max_pages == 0u) max_pages = 1u;
            if (s_salon_page >= max_pages) s_salon_page = 0u;

            for (uint32_t pi = 0u; pi < np; ++pi) {
                const zpack_mounted_t *pp = zpack_get_mounted(pi);
                EpdRect pb = salon_ext_pack_pill_rect(pi, np);
                bool active = (pi == s_salon_ext_pack);
                if (tactile) {
                    ui_tactile_draw_shadow_box(fb, pb, UI_TACTILE_RADIUS_SM,
                                               active ? UI_PRESS_INK : UI_TACTILE_PAPER, 2, 1, active);
                } else {
                    ui_fill_round_rect(fb, pb, 4, active ? UI_PRESS_INK : UI_PRESS_PAPER);
                    ui_draw_round_rect(fb, pb, 4, active ? UI_PRESS_INK : UI_PRESS_BORDER);
                }
                char plbl[64];
                snprintf(plbl, sizeof(plbl), "%s",
                         pp ? salon_ext_short_name(pp->items[0].category, pp->title_vi) : "Gói");
                fit(plbl, 23, pb.width - 8);
                ui_text_fixed_vc(fb, pb.x + pb.width / 2, pb.y + pb.height / 2, 23,
                                 plbl, EPD_DRAW_ALIGN_CENTER, active);
            }

            if (pack) {
                uint32_t p_owned = zpack_pack_owned_count(pack);
                snprintf(sum, sizeof(sum), "%.36s · %lu/%u · %.0f KiB",
                         pack->title_vi, (unsigned long)p_owned, (unsigned)pack->item_count,
                         (double)pack->file_bytes / 1024.0);
                fit(sum, 24, 488);
                ui_text_fixed_ink_vc(fb, 36, 318, 24, sum, EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
                snprintf(sum, sizeof(sum), "Tr.%u/%lu",
                         (unsigned)s_salon_page + 1u, (unsigned long)max_pages);
                ui_text_fixed_ink_vc(fb, 648, 318, 24, sum, EPD_DRAW_ALIGN_RIGHT, UI_PRESS_MUTED);

                uint16_t start_slot = (uint16_t)(s_salon_page * 9u);
                uint16_t end_slot = (uint16_t)(start_slot + 9u);
                if (end_slot > pack->item_count) end_slot = pack->item_count;

                for (uint16_t s = start_slot; s < end_slot; ++s) {
                    int idx_in_page = (int)(s - start_slot);
                    const zpack_item_meta_t *it = &pack->items[s];
                    EpdRect cell = salon_badge_cell_rect(idx_in_page);
                    bool owned = zpack_is_item_owned(it->id);
                    bool eq = zpack_is_item_equipped(pack->pack_id, it->id);

                    salon_draw_card(fb, cell,
                                    eq ? UI_PRESS_WASH : UI_PRESS_PAPER,
                                    eq ? UI_PRESS_INK : UI_PRESS_BORDER, tactile);
                    if (eq) ui_draw_round_rect(fb, ui_inset_rect(cell, 2), UI_PRESS_RADIUS_MD, UI_PRESS_INK);

                    char top_l[40];
                    snprintf(top_l, sizeof(top_l), "#%02u · %s", (unsigned)s + 1u, salon_rarity_tag(it->rarity));
                    fit(top_l, 22, cell.width - 84);
                    ui_text_fixed_ink_vc(fb, cell.x + 8, cell.y + 18, 22, top_l, EPD_DRAW_ALIGN_LEFT,
                                         owned ? UI_PRESS_INK : UI_PRESS_MUTED);

                    if (eq) {
                        ui_fill_round_rect(fb, (EpdRect){ cell.x + cell.width - 70, cell.y + 6, 64, 24 }, 4, UI_PRESS_INK);
                        ui_text_fixed_vc(fb, cell.x + cell.width - 38, cell.y + 18, 22,
                                         "ĐEO", EPD_DRAW_ALIGN_CENTER, true);
                    } else if (owned) {
                        EpdRect cp = { cell.x + cell.width - 66, cell.y + 6, 60, 24 };
                        ui_draw_round_rect(fb, cp, 4, UI_PRESS_INK);
                        ui_text_fixed_ink_vc(fb, cp.x + 30, cp.y + 12, 22,
                                             "MỞ", EPD_DRAW_ALIGN_CENTER, UI_PRESS_INK);
                    }

                    if (owned) {
                        uint8_t raw[ZPACK_RAW_2BPP_BYTES];
                        if (zpack_get_sprite_2bpp(s_salon_ext_pack, s, raw)) {
                            ui_press_draw_raw2bpp_64(fb, cell.x + cell.width / 2, cell.y + 82, 82,
                                                     raw, it->rarity == 4u, false, false);
                        } else {
                            ui_press_draw_ring_clipped(fb, cell.x + cell.width / 2, cell.y + 82, 28, 2, 0, UI_PRESS_MUTED);
                        }
                    } else {
                        ui_press_draw_mystery_envelope(fb, cell.x + cell.width / 2, cell.y + 82, 56,
                                                       it->rarity == 4u, false);
                    }

                    char rname[64];
                    if (owned) {
                        snprintf(rname, sizeof(rname), "%.46s", it->name_vi);
                    } else {
                        snprintf(rname, sizeof(rname), "Phong thư #%02u", (unsigned)s + 1u);
                    }
                    fit(rname, 24, cell.width - 12);
                    ui_text_fixed_ink_vc(fb, cell.x + cell.width / 2, cell.y + 142, 24, rname,
                                         EPD_DRAW_ALIGN_CENTER, owned ? UI_PRESS_INK : UI_PRESS_MUTED);

                    char ptxt[72];
                    zbook_taxonomy_item_progress_text(pack, it, ptxt, sizeof(ptxt));
                    fit(ptxt, 23, cell.width - 12);
                    ui_text_fixed_ink_vc(fb, cell.x + cell.width / 2, cell.y + 170, 23, ptxt,
                                         EPD_DRAW_ALIGN_CENTER, owned ? UI_PRESS_INK : UI_PRESS_MUTED);
                }

                salon_draw_btn(fb, salon_prev_btn_rect(), "Trước", UI_ICON_CHEVRON_LEFT, s_salon_page > 0u, tactile);
                salon_draw_card(fb, (EpdRect){ 228, 944, 228, 52 }, UI_PRESS_WASH, UI_PRESS_BORDER, tactile);
                snprintf(sum, sizeof(sum), "Tr.%u/%lu · %lu/%u",
                         (unsigned)s_salon_page + 1u, (unsigned long)max_pages,
                         (unsigned long)p_owned, (unsigned)pack->item_count);
                ui_text_fixed_vc(fb, 342, 970, 24, sum, EPD_DRAW_ALIGN_CENTER, false);
                salon_draw_btn(fb, salon_next_btn_rect(), "Sau", UI_ICON_CHEVRON_RIGHT,
                               (uint32_t)s_salon_page + 1u < max_pages, tactile);

                salon_draw_card(fb, (EpdRect){ 36, 1006, 612, 54 }, UI_PRESS_WASH, UI_PRESS_RULE_LIGHT, tactile);
                char hint[224];
                if (s_pack_status_msg[0]) {
                    snprintf(hint, sizeof(hint), "%s", s_pack_status_msg);
                } else {
                    snprintf(hint, sizeof(hint),
                             "Chạm huy hiệu đã mở để đeo trang chủ (lưu trên SD)");
                }
                fit(hint, 24, 588);
                ui_text_fixed_ink_vc(fb, 342, 1033, 24, hint, EPD_DRAW_ALIGN_CENTER, UI_PRESS_CHARCOAL);
            }
        }
    } else {
        /* Tab 3: Kho Gói Mở Rộng (Cloud Z-Hub -> microSD, Ed25519 + SHA-256) */
        uint32_t np = zpack_mounted_count();
        uint32_t nc = zpack_catalog_count();
        bool sd_ok = zpack_sd_available();

        salon_draw_card(fb, (EpdRect){ 36, 222, 612, 74 }, UI_PRESS_WASH, UI_PRESS_BORDER, tactile);
        ui_text_fixed_ink_vc(fb, 52, 242, 24, "KHO GÓI MỞ RỘNG TRÊN THẺ NHỚ",
                             EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
        char sum[112];
        if (!sd_ok) {
            snprintf(sum, sizeof(sum), "Chưa gắn thẻ microSD");
        } else {
            snprintf(sum, sizeof(sum), "Đã cài %lu/%lu gói · %.0f KiB SD · %lu/108 mở",
                     (unsigned long)np, (unsigned long)nc,
                     (double)zpack_mounted_total_bytes() / 1024.0,
                     (unsigned long)zpack_total_inventory_owned_including_tombstones());
        }
        fit(sum, 24, 434);
        ui_text_fixed_vc(fb, 52, 274, 24, sum, EPD_DRAW_ALIGN_LEFT, false);
        salon_draw_btn(fb, salon_pack_refresh_rect(), "Đồng bộ", UI_ICON_REFRESH_CW, sd_ok, tactile);

        for (uint32_t i = 0u; i < nc && i < 6u; ++i) {
            const zpack_catalog_entry_t *ce = zpack_catalog_entry(i);
            if (!ce) continue;
            EpdRect row = salon_pack_row_rect((int)i);
            uint32_t mounted_idx = salon_ext_mounted_index_by_id(ce->pack_id);
            bool inst = (mounted_idx != UINT32_MAX);
            const zpack_mounted_t *mp = inst ? zpack_get_mounted(mounted_idx) : NULL;

            salon_draw_card(fb, row,
                            inst ? UI_PRESS_WASH : UI_PRESS_PAPER,
                            inst ? UI_PRESS_INK : UI_PRESS_BORDER, tactile);

            EpdRect icon_box = { row.x + 12, row.y + 19, 60, 60 };
            ui_fill_round_rect(fb, icon_box, 6, UI_PRESS_PAPER);
            ui_draw_round_rect(fb, icon_box, 6, inst ? UI_PRESS_INK : UI_PRESS_BORDER);
            if (inst) {
                uint8_t raw[ZPACK_RAW_2BPP_BYTES];
                if (zpack_get_sprite_2bpp(mounted_idx, 0u, raw)) {
                    ui_press_draw_raw2bpp_64(fb, icon_box.x + 30, icon_box.y + 30, 46, raw, false, false, false);
                } else {
                    ui_draw_icon(fb, icon_box.x + 30, icon_box.y + 30, 34, UI_ICON_BOOK_OPEN, UI_PRESS_INK);
                }
            } else {
                ui_draw_icon(fb, icon_box.x + 30, icon_box.y + 30, 34, UI_ICON_DOWNLOAD, UI_PRESS_CHARCOAL);
            }

            char ptitle[64];
            snprintf(ptitle, sizeof(ptitle), "%lu. %.44s", (unsigned long)i + 1u, ce->title_vi);
            fit(ptitle, 26, inst ? 304 : 374);
            ui_text_fixed_vc(fb, row.x + 84, row.y + 32, 26, ptitle, EPD_DRAW_ALIGN_LEFT, false);

            char pmeta[96];
            if (inst && mp) {
                uint32_t owned = zpack_pack_owned_count(mp);
                snprintf(pmeta, sizeof(pmeta), "%u mẫu · %.0f KiB · Đã mở %lu/%u",
                         (unsigned)mp->item_count, (double)mp->file_bytes / 1024.0,
                         (unsigned long)owned, (unsigned)mp->item_count);
            } else {
                snprintf(pmeta, sizeof(pmeta), "%u mẫu · ~%.0f KiB · Cloud Z-Hub (.zpk)",
                         (unsigned)ce->item_count, (double)ce->bytes / 1024.0);
            }
            fit(pmeta, 24, inst ? 304 : 374);
            ui_text_fixed_ink_vc(fb, row.x + 84, row.y + 66, 24, pmeta, EPD_DRAW_ALIGN_LEFT,
                                 inst ? UI_PRESS_CHARCOAL : UI_PRESS_MUTED);

            if (inst) {
                salon_draw_btn(fb, salon_pack_view_rect((int)i), "Xem", UI_ICON_BOOK_OPEN, true, tactile);
                salon_draw_btn(fb, salon_pack_del_rect((int)i), "Gỡ", UI_ICON_X, false, tactile);
            } else {
                salon_draw_btn(fb, salon_pack_dl_rect((int)i), "Tải về", UI_ICON_DOWNLOAD, sd_ok, tactile);
            }
        }

        salon_draw_card(fb, (EpdRect){ 36, 962, 612, 54 }, UI_PRESS_WASH, UI_PRESS_RULE_LIGHT, tactile);
        char fmsg[224];
        if (s_pack_status_msg[0]) {
            snprintf(fmsg, sizeof(fmsg), "%s", s_pack_status_msg);
        } else {
            snprintf(fmsg, sizeof(fmsg),
                     "Tải qua Z-Hub hoặc chép .zpk vào /sdcard/.zonhand/packs/");
        }
        fit(fmsg, 24, 588);
        ui_text_fixed_ink_vc(fb, 342, 989, 24, fmsg, EPD_DRAW_ALIGN_CENTER, UI_PRESS_CHARCOAL);
    }

    ui_nav_draw(fb, 0);
}

static void draw_recap_paginated(uint8_t *fb, const char *text, int x, int y, int line_h,
                                 int lines_per_page, int px, int max_w,
                                 int page, int *out_total_pages) {
    if (!text || !text[0]) {
        if (out_total_pages) *out_total_pages = 1;
        return;
    }
    int cur_line = 0;
    const unsigned char *p = (const unsigned char *)text;
    while (*p) {
        if (*p == '\n') {
            int row = cur_line - page * lines_per_page;
            if (fb && row >= 0 && row < lines_per_page) { /* blank paragraph break */ }
            ++cur_line;
            ++p;
            continue;
        }
        char line[192] = {0};
        size_t used = 0, last_sp = 0, last_sp_src = 0;
        while (p[used] && p[used] != '\n' && used + 5 < sizeof(line)) {
            unsigned n = p[used] < 128 ? 1 : (p[used] & 0xE0) == 0xC0 ? 2 : (p[used] & 0xF0) == 0xE0 ? 3 : 4;
            if (strnlen((const char *)p + used, n) < n) break;
            memcpy(line + used, p + used, n);
            line[used + n] = '\0';
            if (ui_text_fixed_width_px(px, line) > max_w && used > 0) {
                if (last_sp > 0) {
                    line[last_sp] = '\0';
                    used = last_sp_src;
                } else {
                    line[used] = '\0';
                }
                break;
            }
            if (n == 1 && p[used] == ' ') {
                last_sp = used;
                last_sp_src = used + 1;
            }
            used += n;
        }
        p += used;
        while (*p == ' ') ++p;
        int row = cur_line - page * lines_per_page;
        if (fb && row >= 0 && row < lines_per_page && line[0]) {
            ui_text_fixed_ink_vc(fb, x, y + row * line_h, px, line, EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
        }
        ++cur_line;
    }
    int total_pages = (cur_line + lines_per_page - 1) / lines_per_page;
    if (total_pages < 1) total_pages = 1;
    if (out_total_pages) *out_total_pages = total_pages;
}

static EXT_RAM_BSS_ATTR zrecap_view_t s_recap_draw;

static void render_recap(uint8_t *fb) {
    zrecap_chapter_get(&s_recap_draw);

    ui_nav_status(fb);
    ui_nav_back(fb, 36, 78);

    char btitle[128];
    snprintf(btitle, sizeof(btitle), "%s", s_recap_draw.book_title);
    for (size_t k = 0; btitle[k]; ++k) if (btitle[k] == '_') btitle[k] = ' ';
    fit(btitle, 30, 444);
    ui_text_fixed_vc(fb, 114, 98, 30, btitle, EPD_DRAW_ALIGN_LEFT, false);

    char sub[96];
    snprintf(sub, sizeof(sub), "Tóm tắt chương %u · Đến %u%%",
             (unsigned)s_recap_draw.chapter_no, (unsigned)s_recap_draw.pct);
    fit(sub, 24, 444);
    ui_text_fixed_ink_vc(fb, 114, 130, 24, sub, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    ui_press_draw_icon_stamp(fb, recap_refresh_btn_rect(), UI_ICON_REFRESH_CW, false);
    ui_press_draw_double_rule(fb, 36, 150, 612);

    /* Authentic E-Ink Book Page Frame */
    ui_press_draw_folio_card(fb, (EpdRect){ 36, 166, 612, 816 }, UI_PRESS_PAPER, UI_PRESS_BORDER);

    char ctitle[128];
    snprintf(ctitle, sizeof(ctitle), "%s", s_recap_draw.chapter_title[0] ? s_recap_draw.chapter_title : "Tóm Lược Chương Đọc");
    fit(ctitle, 30, 560);
    ui_text_fixed_vc(fb, 342, 198, 30, ctitle, EPD_DRAW_ALIGN_CENTER, false);
    ui_press_draw_diamond_mark(fb, 342, 228, 5, UI_PRESS_CHARCOAL);

    int total_pgs = 1;
    draw_recap_paginated(NULL, s_recap_draw.body, 54, 250, 40, 15, 29, 576, 0, &total_pgs);
    if (s_recap_page >= total_pgs) s_recap_page = total_pgs - 1;
    if (s_recap_page < 0) s_recap_page = 0;
    s_recap_pages = total_pgs;
    draw_recap_paginated(fb, s_recap_draw.body, 54, 250, 40, 15, 29, 576, s_recap_page, &total_pgs);

    if (total_pgs > 1) {
        char pg_str[32];
        snprintf(pg_str, sizeof(pg_str), "Trang %d / %d", s_recap_page + 1, total_pgs);
        ui_text_fixed_ink_vc(fb, 342, 914, 25, pg_str, EPD_DRAW_ALIGN_CENTER, UI_PRESS_CHARCOAL);
        ui_press_draw_btn(fb, (EpdRect){ 56, 888, 132, 52 }, "Trước", UI_ICON_CHEVRON_LEFT, false);
        ui_press_draw_btn(fb, (EpdRect){ 496, 888, 132, 52 }, "Sau", UI_ICON_CHEVRON_RIGHT, false);
    }

    char st_lbl[96];
    snprintf(st_lbl, sizeof(st_lbl), "%s", s_recap_draw.status);
    fit(st_lbl, 24, 576);
    ui_text_fixed_ink_vc(fb, 342, 958, 24, st_lbl, EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);

    ui_press_draw_btn(fb, recap_read_cta_rect(), "Đọc tiếp từ vị trí này", UI_ICON_BOOK_OPEN, true);
    ui_nav_draw(fb, 0);
}

static void render_epigraph_block(uint8_t *fb) {
    EpdRect ebox = epigraph_card_rect();
    ui_press_draw_quote_glyph(fb, ebox.x + 4, ebox.y + 8, UI_PRESS_CHARCOAL);

    char quote_txt[160] = {0}, quote_auth[80] = {0};
    bool is_ai = false, is_loading = false;
    zquote_daily_get(quote_txt, sizeof(quote_txt), quote_auth, sizeof(quote_auth), &is_ai, &is_loading);

    draw_wrapped_lines_press(fb, ebox.x + 28, ebox.y + 18, 28, 2, 26, ebox.width - 32,
                             quote_txt, UI_PRESS_INK, true);

    char attr[96];
    snprintf(attr, sizeof(attr), "— %.24s · %s",
             quote_auth[0] ? quote_auth : "Tuyển tập",
             is_loading ? "AI đang viết..." : "Chạm đổi câu");
    fit(attr, 25, ebox.width - 32);
    ui_text_fixed_ink_vc(fb, ebox.x + ebox.width - 4, ebox.y + ebox.height - 10, 25, attr,
                         EPD_DRAW_ALIGN_RIGHT, UI_PRESS_MUTED);
}

static void home_owner_name(char *out, size_t cap) {
    if (!out || !cap) return;
    out[0] = '\0';
    const char *raw = app_settings_device_name();
    if (raw) {
        while (*raw == ' ' || *raw == '\t') ++raw;
        snprintf(out, cap, "%s", raw);
        size_t n = strlen(out);
        while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '\t')) out[--n] = '\0';
    }
    if (!out[0] || !strcmp(out, "Pico") ||
        !strcmp(out, "kiikoread") || !strcmp(out, "Metalio S31")) {
        snprintf(out, cap, "bạn");
    }
}

static void render_root_folio(uint8_t *fb) {
#ifdef KIIKO_LOCAL_LATENCY
    int64_t probe_home = esp_timer_get_time();
#define HOME_STAGE(name) do { int64_t probe_now=esp_timer_get_time();ESP_LOGI("latency","HOME stage=%s us=%lld",name,(long long)(probe_now-probe_home));probe_home=probe_now; } while(0)
#else
#define HOME_STAGE(name) do {} while(0)
#endif
    ui_nav_status(fb);

    zaward_state_t ast;
    zreading_awards_get_state(&ast);

    /* 1. Asymmetric Clean Broadsheet Header: Left Greeting with Owner Name | Right Calendar + Borderless Quote */
    static const char *const wd_full[] = {"Chủ Nhật", "Thứ Hai", "Thứ Ba", "Thứ Tư", "Thứ Năm", "Thứ Sáu", "Thứ Bảy"};
    char date_kicker[64];
    if (s_reading_days_valid) {
        snprintf(date_kicker, sizeof(date_kicker), "%s, %d thg %d",
                 wd_full[s_date.tm_wday], s_date.tm_mday, s_date.tm_mon + 1);
    } else {
        snprintf(date_kicker, sizeof(date_kicker), "zOnhand OS");
    }
    fit(date_kicker, 27, 210);
    ui_text_fixed_ink_vc(fb, 36, 76, 27, date_kicker, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);

    const char *greet_l1 = "Chào";
    const char *greet_l2 = "buổi sáng,";
    if (s_reading_days_valid) {
        if (s_date.tm_hour >= 18 || s_date.tm_hour < 5) greet_l2 = "buổi tối,";
        else if (s_date.tm_hour >= 14) greet_l2 = "buổi chiều,";
        else if (s_date.tm_hour >= 11) greet_l2 = "buổi trưa,";
    }
    char owner[64], greet_l3[72];
    home_owner_name(owner, sizeof(owner));
    size_t olen = strlen(owner);
    bool has_punct = olen > 0 && (owner[olen - 1] == '.' || owner[olen - 1] == '!');
    snprintf(greet_l3, sizeof(greet_l3), has_punct ? "%s" : "%s.", owner);

    int gpx = 42;
    while (gpx > 30 && ui_text_fixed_width_px(gpx, greet_l2) > 184) --gpx;
    int npx = gpx;
    while (npx > 26 && ui_text_fixed_width_px(npx, greet_l3) > 184) --npx;
    fit(greet_l3, npx, 184);

    ui_text_fixed_vc(fb, 36, 110, gpx, greet_l1, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(fb, 37, 110, gpx, greet_l1, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(fb, 36, 148, gpx, greet_l2, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(fb, 37, 148, gpx, greet_l2, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(fb, 36, 190, npx, greet_l3, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(fb, 37, 190, npx, greet_l3, EPD_DRAW_ALIGN_LEFT, false);

    /* Layered Celestial Sky Emblem nestled cleanly between Greeting & Calendar + Lower Vertical Hairline */
    int sky_hour = s_reading_days_valid ? s_date.tm_hour : 9;
    ui_press_draw_time_sky_emblem(fb, 214, 106, sky_hour, UI_PRESS_PAPER);
    ui_fill_rect_fast((EpdRect){ 242, 142, 1, 82 }, UI_PRESS_RULE_LIGHT, fb);

    /* Upper Right Compact Weekly Calendar (T2..CN inside x=252..648) */
    uint32_t recent30[30] = {0};
    bool has_recent30 = book_ticket_recent_days(recent30);
    unsigned streak = compute_streak_days(recent30, has_recent30 && s_reading_days_valid);
    unsigned active_30 = 0;
    if (has_recent30 && s_reading_days_valid) {
        for (int i = 0; i < 30; ++i) if (recent30[i] > 0) ++active_30;
    }

    static const char *const wd_short[] = {"T2", "T3", "T4", "T5", "T6", "T7", "CN"};
    int today_col = s_reading_days_valid ? ((s_date.tm_wday + 6) % 7) : 0;
    time_t now_sec = time(NULL);
    if (now_sec < 1704067200) {
        const pmu_snapshot_t *pmu = read_pico_pmu_get();
        if (pmu && pmu->time_synced && pmu->unix_sec >= 1704067200) now_sec = pmu->unix_sec;
    }
    for (int col = 0; col < 7; ++col) {
        int cx = 278 + col * 57;
        bool is_today = (s_reading_days_valid && col == today_col);
        if (is_today) {
            ui_fill_round_rect(fb, (EpdRect){ cx - 25, 70, 50, 72 }, UI_PRESS_RADIUS_SM, UI_PRESS_WASH);
            ui_draw_round_rect(fb, (EpdRect){ cx - 25, 70, 50, 72 }, UI_PRESS_RADIUS_SM, UI_PRESS_INK);
            ui_fill_rect_fast((EpdRect){ cx - 16, 138, 32, 3 }, UI_PRESS_INK, fb);
        }
        ui_text_fixed_ink_vc(fb, cx, 85, 26, wd_short[col], EPD_DRAW_ALIGN_CENTER,
                             is_today ? UI_PRESS_INK : UI_PRESS_MUTED);
        char dnum[8] = "--";
        bool active_day = false;
        if (s_reading_days_valid && now_sec >= 1704067200) {
            int delta = col - today_col;
            time_t dt = now_sec + 7 * 3600 + (time_t)delta * 86400;
            struct tm dtm;
            if (gmtime_r(&dt, &dtm)) snprintf(dnum, sizeof(dnum), "%d", dtm.tm_mday);
            int ridx = 29 + delta;
            if (delta <= 0 && ridx >= 0 && ridx < 30 && recent30[ridx] > 0) active_day = true;
        }
        ui_text_fixed_ink_vc(fb, cx, 113, 30, dnum, EPD_DRAW_ALIGN_CENTER,
                             (!s_reading_days_valid || col > today_col) ? UI_PRESS_MUTED : UI_PRESS_INK);
        if (active_day) {
            ui_fill_rect_fast((EpdRect){ cx - 6, 132, 12, 4 }, UI_PRESS_CHARCOAL, fb);
        } else if (!is_today) {
            ui_fill_rect_fast((EpdRect){ cx - 4, 133, 8, 2 }, UI_PRESS_RULE_LIGHT, fb);
        }
    }

    /* Lower Right Clean Borderless Quote Strip directly beneath Calendar */
    render_epigraph_block(fb);
    /* Subtle Horizontal Gray Hairline Separating Top Header/Calendar/Quote Band From Hero Cover */
    ui_fill_rect_fast((EpdRect){ 36, 234, 612, 1 }, UI_PRESS_RULE_LIGHT, fb);
    HOME_STAGE("header");

    /* 2. Giant Unadorned Hero Showcase (Left x=36..436) + Clickable Crest & Pure Reading Ledger (Right x=456..648) */
    home_book_t *b = NULL, *rec = NULL, *deck[3] = {0};
    pick_home_books(&b, &rec, deck);

    EpdRect cov_box = hero_cover_rect();
    if (continue_card_pressed()) cov_box.y -= 3;
    if (ast.equipped_frame >= 1u) {
        ui_press_draw_hero_collector_frame(fb, cov_box, ast.equipped_frame, ast.equipped_seal);
    }
    draw_home_cover_crop(fb, b, cov_box, true);

    /* Centered Book Title + Subtle Caption + [Tóm tắt] | [Đọc tiếp] | [TTS] underneath Hero Cover */
    int hero_cx = cov_box.x + cov_box.width / 2;
    if (b->path[0]) {
        char htitle[144];
        snprintf(htitle, sizeof(htitle), "%s", b->title);
        for (size_t k = 0; htitle[k]; ++k) if (htitle[k] == '_') htitle[k] = ' ';
        fit(htitle, 30, 396);
        ui_text_fixed_vc(fb, hero_cx, 728, 30, htitle, EPD_DRAW_ALIGN_CENTER, false);

        unsigned pct = b->has_progress ? b->progress.pct : 0;
        if (pct > 100u) pct = 100u;
        char p_lbl[48];
        if (b->has_progress) snprintf(p_lbl, sizeof(p_lbl), "%u%% · Chương %u", pct, (unsigned)b->progress.chapter + 1);
        else snprintf(p_lbl, sizeof(p_lbl), "Chưa mở · 0%%");
        fit(p_lbl, 28, 396);
        ui_text_fixed_ink_vc(fb, hero_cx, 760, 28, p_lbl, EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);

        ui_press_draw_action_btn(fb, hero_summary_btn_rect(), "Tóm tắt", UI_ICON_PH_SPARKLE_DUOTONE, false);
        ui_press_draw_action_btn(fb, continue_read_btn_rect(), "Đọc tiếp", UI_ICON_PH_BOOK_OPEN_TEXT_FILL, true);
        ui_press_draw_action_btn(fb, continue_listen_pill_rect(), "Nghe sách", UI_ICON_PH_HEADPHONES_DUOTONE, false);
    } else {
        ui_text_fixed_vc(fb, hero_cx, 728, 30, "Chào mừng tới zOnhand", EPD_DRAW_ALIGN_CENTER, false);
        char empty_sub[48] = "Chép sách vào SD hoặc tải online";
        fit(empty_sub, 27, 396);
        ui_text_fixed_ink_vc(fb, hero_cx, 760, 27, empty_sub,
                             EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
        ui_press_draw_action_btn(fb, hero_summary_btn_rect(), "Tóm tắt", UI_ICON_PH_SPARKLE_DUOTONE, false);
        ui_press_draw_action_btn(fb, continue_read_btn_rect(), "Khám phá", UI_ICON_PH_COMPASS_FILL, true);
        ui_press_draw_action_btn(fb, continue_listen_pill_rect(), "Nghe sách", UI_ICON_PH_HEADPHONES_DUOTONE, false);
    }

    /* Right Column: Unboxed Vertical Hairline Divider + Clickable Ex-Libris Crest & Reading Ledger */
    ui_fill_rect_fast((EpdRect){ 446, 244, 1, 598 }, UI_PRESS_BORDER, fb);

    int tx = 456, tw = 192, cx_r = 552;
    ui_press_draw_home_crest(fb, cx_r, 280, 34, ast.equipped_seal, ast.ink_points >= ZAWARD_PULL_COST);

    char rank_lbl[48];
    snprintf(rank_lbl, sizeof(rank_lbl), "%s", zreading_awards_rank_title(ast.total_xp));
    fit(rank_lbl, 29, tw);
    ui_text_fixed_vc(fb, cx_r, 330, 29, rank_lbl, EPD_DRAW_ALIGN_CENTER, false);

    char lv_lbl[48];
    snprintf(lv_lbl, sizeof(lv_lbl), "B%lu · %lu Mực",
             (unsigned long)zreading_awards_level(ast.total_xp),
             (unsigned long)ast.ink_points);
    fit(lv_lbl, 27, tw);
    ui_text_fixed_ink_vc(fb, cx_r, 358, 27, lv_lbl, EPD_DRAW_ALIGN_CENTER, UI_PRESS_CHARCOAL);
    ui_fill_rect_fast((EpdRect){ tx, 378, tw, 1 }, UI_PRESS_BORDER, fb);

    /* Streak + Daily Habit 10-Segment Meter */
    char s_val[48];
    snprintf(s_val, sizeof(s_val), "%02u", streak);
    ui_text_fixed_vc(fb, tx, 412, 48, s_val, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_ink_vc(fb, tx + 64, 400, 26, "ngày đọc", EPD_DRAW_ALIGN_LEFT, UI_PRESS_CHARCOAL);
    unsigned best_s = ast.best_streak > streak ? ast.best_streak : streak;
    snprintf(s_val, sizeof(s_val), "Kỷ lục:%02u", best_s);
    fit(s_val, 25, tw - 64);
    ui_text_fixed_ink_vc(fb, tx + 64, 426, 25, s_val, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);

    unsigned goal_m = app_settings_home_goal_minutes();
    unsigned today_m = today_seconds() / 60u;
    unsigned goal_pct = goal_m ? (today_m * 100u / goal_m) : 0u;
    if (goal_pct > 100u) goal_pct = 100u;
    snprintf(s_val, sizeof(s_val), "Nay:%u/%up", today_m, goal_m);
    fit(s_val, 25, 132);
    ui_text_fixed_ink_vc(fb, tx, 456, 25, s_val, EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
    snprintf(s_val, sizeof(s_val), "%u%%", goal_pct);
    ui_text_fixed_ink_vc(fb, 648, 456, 25, s_val, EPD_DRAW_ALIGN_RIGHT, UI_PRESS_CHARCOAL);
    int lit_segs = (int)(goal_pct / 10u);
    for (int sg = 0; sg < 10; ++sg) {
        EpdRect sb = { tx + sg * 19, 476, 15, 10 };
        ui_fill_round_rect(fb, sb, 2, (sg < lit_segs) ? UI_PRESS_INK : UI_PRESS_BORDER);
    }
    if (goal_m > today_m) {
        snprintf(s_val, sizeof(s_val), "Còn %u ph", goal_m - today_m);
    } else {
        snprintf(s_val, sizeof(s_val), "Đạt mục tiêu!");
    }
    fit(s_val, 26, tw);
    ui_text_fixed_ink_vc(fb, tx, 506, 26, s_val, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    ui_fill_rect_fast((EpdRect){ tx, 526, tw, 1 }, UI_PRESS_BORDER, fb);

    /* 2x2 Professional Reading Telemetry Standards */
    book_ticket_totals_t totals = {0};
    (void)book_ticket_get_totals(&totals);
    ui_fill_rect_fast((EpdRect){ tx + 96, 536, 1, 184 }, UI_PRESS_BORDER, fb);
    ui_fill_rect_fast((EpdRect){ tx, 630, tw, 1 }, UI_PRESS_BORDER, fb);

    ui_text_fixed_ink_vc(fb, tx, 554, 24, "TỐC ĐỘ", EPD_DRAW_ALIGN_LEFT, UI_PRESS_CHARCOAL);
    if (totals.total_seconds >= 60u && totals.total_turns > 0u) {
        unsigned pph = (unsigned)((totals.total_turns * 3600ULL) / totals.total_seconds);
        snprintf(s_val, sizeof(s_val), "%u t/h", pph);
    } else {
        snprintf(s_val, sizeof(s_val), "— t/h");
    }
    fit(s_val, 30, 90);
    ui_text_fixed_vc(fb, tx, 592, 30, s_val, EPD_DRAW_ALIGN_LEFT, false);

    ui_text_fixed_ink_vc(fb, tx + 104, 554, 24, "ĐỀU ĐẶN", EPD_DRAW_ALIGN_LEFT, UI_PRESS_CHARCOAL);
    snprintf(s_val, sizeof(s_val), "%u%%", (unsigned)(active_30 * 100u / 30u));
    ui_text_fixed_vc(fb, tx + 104, 592, 30, s_val, EPD_DRAW_ALIGN_LEFT, false);

    ui_text_fixed_ink_vc(fb, tx, 650, 24, "TRANG", EPD_DRAW_ALIGN_LEFT, UI_PRESS_CHARCOAL);
    snprintf(s_val, sizeof(s_val), "%lu tr", (unsigned long)totals.total_turns);
    fit(s_val, 30, 90);
    ui_text_fixed_vc(fb, tx, 688, 30, s_val, EPD_DRAW_ALIGN_LEFT, false);

    ui_text_fixed_ink_vc(fb, tx + 104, 650, 24, "TỔNG", EPD_DRAW_ALIGN_LEFT, UI_PRESS_CHARCOAL);
    if (totals.total_seconds >= 3600u) {
        unsigned tenths = (unsigned)((totals.total_seconds * 10ULL) / 3600ULL);
        snprintf(s_val, sizeof(s_val), "%u.%u h", tenths / 10u, tenths % 10u);
    } else {
        snprintf(s_val, sizeof(s_val), "%lu p", (unsigned long)(totals.total_seconds / 60ULL));
    }
    fit(s_val, 30, 86);
    ui_text_fixed_vc(fb, tx + 104, 688, 30, s_val, EPD_DRAW_ALIGN_LEFT, false);
    ui_fill_rect_fast((EpdRect){ tx, 726, tw, 1 }, UI_PRESS_BORDER, fb);

    /* Next Achievement Milestone Progress (clean text-only typography, zero black progress bar) */
    uint8_t nm_id = 0, nm_tier = 1;
    uint32_t nm_cur = 0, nm_tgt = 1;
    ui_text_fixed_ink_vc(fb, tx, 750, 25, "DẤU ẤN", EPD_DRAW_ALIGN_LEFT, UI_PRESS_CHARCOAL);
    snprintf(s_val, sizeof(s_val), "%lu/36", (unsigned long)zreading_awards_total_medals_unlocked(&ast));
    ui_text_fixed_ink_vc(fb, 648, 750, 25, s_val, EPD_DRAW_ALIGN_RIGHT, UI_PRESS_INK);
    if (zreading_awards_find_next_milestone(&ast, &nm_id, &nm_tier, &nm_cur, &nm_tgt)) {
        char mname[96];
        snprintf(mname, sizeof(mname), "%s (%s)",
                 zreading_awards_medal_name(nm_id),
                 zreading_awards_medal_tier_name(nm_tier));
        fit_ellipsis(mname, sizeof(mname), 25, tw);
        ui_text_fixed_ink_vc(fb, tx, 780, 25, mname, EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
        snprintf(s_val, sizeof(s_val), "%lu/%lu · +%luM",
                 (unsigned long)nm_cur, (unsigned long)nm_tgt,
                 (unsigned long)zreading_awards_medal_reward(nm_tier));
        fit(s_val, 25, tw);
        ui_text_fixed_ink_vc(fb, tx, 810, 25, s_val, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    } else {
        ui_text_fixed_ink_vc(fb, tx, 784, 25, "Đủ 36/36 Dấu Ấn!", EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
    }
    HOME_STAGE("card_hero");

    /* 3. Bottom Bookshelf Row: 1/3 Clean Recommended Cover + 2/3 Three 3D Perspective Trapezoid Recent Covers */
    ui_fill_rect_fast((EpdRect){ 36, 848, 612, 1 }, UI_PRESS_RULE_LIGHT, fb);
    ui_text_fixed_ink_vc(fb, 36, 868, 28, "GỢI Ý", EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
    ui_fill_rect_fast((EpdRect){ 236, 858, 1, 218 }, UI_PRESS_RULE_LIGHT, fb);
    ui_text_fixed_ink_vc(fb, 252, 868, 28, "ĐỌC GẦN ĐÂY", EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
    ui_text_fixed_ink_vc(fb, 648, 868, 28, "Tất cả ›", EPD_DRAW_ALIGN_RIGHT, UI_PRESS_MUTED);

    /* Left 1/3 Unadorned Recommended Cover (no 3D page edge, no GỢI Ý sticker, no bottom shelf plank) */
    EpdRect pick_slot = { 69, 892, 134, 176 };
    if (rec && rec->path[0]) {
        draw_home_cover_crop(fb, rec, pick_slot, false);
    } else {
        ui_press_draw_book_cover(fb, pick_slot, "Z-Truyện", "Online", 77u);
    }

    /* Right 2/3 Three Standing Covers in True 3D Perspective Trapezoids (drawn back-to-front idx=2->1->0) */
    static const int s_trap_x[3] = { 268, 384, 500 };
    for (int idx = 2; idx >= 0; --idx) {
        draw_home_cover_trapezoid(fb, deck[idx], s_trap_x[idx], 132,
                                  906, 1054, 888, 1072,
                                  (idx % 2) != 0, (idx < 2));
    }
    HOME_STAGE("pick_card");

    ui_nav_draw(fb, 0);
    HOME_STAGE("nav");
#undef HOME_STAGE
}

static void render_root_tactile(uint8_t *fb) {
    ui_nav_status(fb);
    ui_fill_rect_fast((EpdRect){0, 62, UI_LOCK_WIDTH, 1034}, UI_TACTILE_CANVAS, fb);
    ui_fill_rect_fast((EpdRect){0, 62, UI_LOCK_WIDTH, 2}, UI_TACTILE_BORDER, fb);

    zaward_state_t ast;
    zreading_awards_get_state(&ast);

    /* Band 1: Tactile Command Header + Floating Ex-Libris Keycap Pill */
    static const char *const wd_full[] = {"Chủ Nhật", "Thứ Hai", "Thứ Ba", "Thứ Tư", "Thứ Năm", "Thứ Sáu", "Thứ Bảy"};
    char date_kicker[72];
    if (s_reading_days_valid) {
        snprintf(date_kicker, sizeof(date_kicker), "NHẬT KÝ ĐỌC · %s, %d/%d",
                 wd_full[s_date.tm_wday], s_date.tm_mday, s_date.tm_mon + 1);
    } else {
        snprintf(date_kicker, sizeof(date_kicker), "NHẬT KÝ ĐỌC · zOnhand OS");
    }
    fit(date_kicker, 28, 384);
    ui_text_fixed_ink_vc(fb, 36, 82, 28, date_kicker, EPD_DRAW_ALIGN_LEFT, UI_TACTILE_MUTED);

    const char *tod = "buổi sáng";
    if (s_reading_days_valid) {
        if (s_date.tm_hour >= 18 || s_date.tm_hour < 5) tod = "buổi tối";
        else if (s_date.tm_hour >= 14) tod = "buổi chiều";
        else if (s_date.tm_hour >= 11) tod = "buổi trưa";
    }
    char owner[64], greet_line[96];
    home_owner_name(owner, sizeof(owner));
    size_t olen = strlen(owner);
    bool has_punct = olen > 0 && (owner[olen - 1] == '.' || owner[olen - 1] == '!');
    snprintf(greet_line, sizeof(greet_line), has_punct ? "Chào %s, %s" : "Chào %s, %s.", tod, owner);
    int gpx = 36;
    while (gpx > 28 && ui_text_fixed_width_px(gpx, greet_line) > 304) --gpx;
    fit(greet_line, gpx, 304);
    ui_text_fixed_vc(fb, 36, 118, gpx, greet_line, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(fb, 37, 118, gpx, greet_line, EPD_DRAW_ALIGN_LEFT, false);
    ui_press_draw_time_sky_emblem(fb, 378, 108, s_reading_days_valid ? s_date.tm_hour : 9, UI_TACTILE_CANVAS);

    EpdRect pill = telemetry_rank_hit_rect();
    ui_tactile_draw_shadow_box(fb, pill, UI_TACTILE_RADIUS_MD, UI_TACTILE_PAPER, 2, 2, false);
    ui_press_draw_home_crest(fb, pill.x + 25, pill.y + pill.height / 2, 18,
                             ast.equipped_seal, ast.ink_points >= ZAWARD_PULL_COST);
    char rank_lbl[40];
    snprintf(rank_lbl, sizeof(rank_lbl), "%s", zreading_awards_rank_title(ast.total_xp));
    fit(rank_lbl, 27, pill.width - 66);
    ui_text_fixed_vc(fb, pill.x + 56, pill.y + 20, 27, rank_lbl, EPD_DRAW_ALIGN_LEFT, false);
    char lv_lbl[40];
    snprintf(lv_lbl, sizeof(lv_lbl), "B%lu · %lu Mực",
             (unsigned long)zreading_awards_level(ast.total_xp),
             (unsigned long)ast.ink_points);
    fit(lv_lbl, 25, pill.width - 66);
    ui_text_fixed_ink_vc(fb, pill.x + 56, pill.y + 48, 25, lv_lbl, EPD_DRAW_ALIGN_LEFT, UI_TACTILE_MUTED);

    /* Subtle Gray Horizontal Hairline Dividing Top Header From Tactile Workbench Hero Card */
    ui_fill_rect_fast((EpdRect){ 36, 152, 612, 1 }, UI_PRESS_MUTED, fb);

    /* Band 2: Tactile Workbench Hero Card */
    home_book_t *b = NULL, *rec = NULL, *deck[3] = {0};
    pick_home_books(&b, &rec, deck);

    EpdRect wb = {36, 162, 612, 352};
    ui_tactile_draw_shadow_box(fb, wb, UI_TACTILE_RADIUS_LG, UI_TACTILE_PAPER, 3, 3, false);
    ui_tactile_draw_diagonal_stripes(fb, (EpdRect){38, 164, 608, 40}, 8, UI_TACTILE_HATCH);
    ui_fill_rect_fast((EpdRect){36, 204, 612, 2}, UI_TACTILE_BORDER, fb);
    ui_tactile_draw_kbd_chip(fb, (EpdRect){52, 170, 146, 28},
                             (b && b->path[0]) ? "ĐANG ĐỌC" : "KHỞI ĐỘNG", false);

    unsigned pct = (b && b->path[0] && b->has_progress) ? b->progress.pct : 0u;
    if (pct > 100u) pct = 100u;
    char ch_badge[36];
    if (b && b->path[0] && b->has_progress) {
        snprintf(ch_badge, sizeof(ch_badge), "%u%% · CH.%u", pct, (unsigned)b->progress.chapter + 1u);
    } else if (b && b->path[0]) {
        snprintf(ch_badge, sizeof(ch_badge), "0%% · SẴN SÀNG");
    } else {
        snprintf(ch_badge, sizeof(ch_badge), "TRỐNG KỆ");
    }
    ui_tactile_draw_kbd_chip(fb, (EpdRect){464, 170, 168, 28}, ch_badge, true);

    EpdRect cov_box = hero_cover_rect();
    if (continue_card_pressed()) cov_box.y -= 3;
    ui_fill_rect_fast((EpdRect){cov_box.x + 3, cov_box.y + 3, cov_box.width, cov_box.height},
                      UI_TACTILE_SHADOW, fb);
    draw_home_cover_crop(fb, b, cov_box, true);
    ui_draw_round_rect(fb, cov_box, UI_TACTILE_RADIUS_SM, UI_TACTILE_BORDER);

    if (b && b->path[0]) {
        char htitle[144];
        snprintf(htitle, sizeof(htitle), "%s", b->title);
        ui_press_sanitize_cover_title(htitle, sizeof(htitle));
        draw_wrapped_lines_press(fb, 220, 232, 32, 2, 29, 412, htitle, UI_TACTILE_INK, true);

        char author[96];
        strlcpy(author, b->author[0] ? b->author : "Thư viện nội bộ", sizeof(author));
        fit(author, 27, 412);
        ui_text_fixed_ink_vc(fb, 220, 292, 27, author, EPD_DRAW_ALIGN_LEFT, UI_TACTILE_MUTED);

        char pline[48];
        if (b->has_progress) {
            snprintf(pline, sizeof(pline), "Tiến độ chương %u", (unsigned)b->progress.chapter + 1u);
        } else {
            snprintf(pline, sizeof(pline), "Sách mới chưa mở");
        }
        fit(pline, 27, 326);
        ui_text_fixed_ink_vc(fb, 220, 322, 27, pline, EPD_DRAW_ALIGN_LEFT, 0x30);
        snprintf(pline, sizeof(pline), "%u%%", pct);
        ui_text_fixed_vc(fb, 632, 322, 29, pline, EPD_DRAW_ALIGN_RIGHT, false);
        ui_tactile_draw_progress_gauge(fb, (EpdRect){220, 342, 412, 12}, pct);
    } else {
        ui_text_fixed_vc(fb, 220, 236, 30, "Chào mừng tới zOnhand", EPD_DRAW_ALIGN_LEFT, false);
        ui_text_fixed_ink_vc(fb, 220, 276, 27, "Chép sách vào SD hoặc tải online",
                             EPD_DRAW_ALIGN_LEFT, UI_TACTILE_MUTED);
        ui_tactile_draw_progress_gauge(fb, (EpdRect){220, 342, 412, 12}, 0u);
    }

    /* Compact Epigraph Strip inside Workbench */
    ui_fill_rect_fast((EpdRect){220, 362, 412, 1}, UI_TACTILE_MUTED, fb);
    EpdRect ebox = epigraph_card_rect();
    char quote_txt[160] = {0}, quote_auth[80] = {0};
    bool is_ai = false, is_loading = false;
    zquote_daily_get(quote_txt, sizeof(quote_txt), quote_auth, sizeof(quote_auth), &is_ai, &is_loading);
    fit_ellipsis(quote_txt, sizeof(quote_txt), 27, ebox.width - 8);
    ui_text_fixed_ink_vc(fb, ebox.x, ebox.y + 18, 27, quote_txt, EPD_DRAW_ALIGN_LEFT, UI_TACTILE_INK);
    char attr[80];
    snprintf(attr, sizeof(attr), "— %.22s · Chạm đổi câu", quote_auth[0] ? quote_auth : "Tuyển tập");
    fit(attr, 25, ebox.width - 8);
    ui_text_fixed_ink_vc(fb, ebox.x, ebox.y + 46, 25, attr, EPD_DRAW_ALIGN_LEFT, UI_TACTILE_MUTED);

    int btn_y = continue_read_btn_rect().y;
    bool p_sum = s_press_pending && s_pressed.y == btn_y && s_pressed.x == hero_summary_btn_rect().x;
    bool p_read = s_press_pending && s_pressed.y == btn_y && s_pressed.x == continue_read_btn_rect().x;
    bool p_tts = s_press_pending && s_pressed.y == btn_y && s_pressed.x == continue_listen_pill_rect().x;
    ui_tactile_draw_keycap_btn(fb, hero_summary_btn_rect(), "Tóm tắt", UI_ICON_PH_SPARKLE_DUOTONE, false, p_sum);
    ui_tactile_draw_keycap_btn(fb, continue_read_btn_rect(),
                               (b && b->path[0]) ? "Đọc tiếp" : "Khám phá",
                               (b && b->path[0]) ? UI_ICON_PH_BOOK_OPEN_TEXT_FILL : UI_ICON_PH_COMPASS_FILL,
                               true, p_read);
    ui_tactile_draw_keycap_btn(fb, continue_listen_pill_rect(), "Nghe sách", UI_ICON_PH_HEADPHONES_DUOTONE, false, p_tts);

    /* Band 3: 3-Column Ruled Mechanical Stat Strip */
    uint32_t recent30[30] = {0};
    bool has_recent30 = book_ticket_recent_days(recent30);
    unsigned streak = compute_streak_days(recent30, has_recent30 && s_reading_days_valid);
    unsigned active_30 = 0;
    if (has_recent30 && s_reading_days_valid) {
        for (int i = 0; i < 30; ++i) if (recent30[i] > 0) ++active_30;
    }
    unsigned best_s = ast.best_streak > streak ? ast.best_streak : streak;
    unsigned goal_m = app_settings_home_goal_minutes();
    unsigned today_m = today_seconds() / 60u;
    unsigned goal_pct = goal_m ? (today_m * 100u / goal_m) : 0u;
    if (goal_pct > 100u) goal_pct = 100u;
    book_ticket_totals_t totals = {0};
    (void)book_ticket_get_totals(&totals);

    ui_tactile_draw_shadow_box(fb, (EpdRect){36, 524, 612, 102}, UI_TACTILE_RADIUS_MD,
                               UI_TACTILE_PAPER, 2, 2, false);
    ui_fill_rect_fast((EpdRect){240, 534, 2, 82}, UI_TACTILE_BORDER, fb);
    ui_fill_rect_fast((EpdRect){444, 534, 2, 82}, UI_TACTILE_BORDER, fb);

    char stat_buf[48];
    ui_text_fixed_ink_vc(fb, 138, 544, 27, "CHUỖI ĐỌC", EPD_DRAW_ALIGN_CENTER, UI_TACTILE_MUTED);
    snprintf(stat_buf, sizeof(stat_buf), "%02u ngày", streak);
    fit(stat_buf, 32, 190);
    ui_text_fixed_vc(fb, 138, 574, 32, stat_buf, EPD_DRAW_ALIGN_CENTER, false);
    snprintf(stat_buf, sizeof(stat_buf), "Kỷ lục: %02u", best_s);
    fit(stat_buf, 25, 190);
    ui_text_fixed_ink_vc(fb, 138, 606, 25, stat_buf, EPD_DRAW_ALIGN_CENTER, UI_TACTILE_MUTED);

    ui_text_fixed_ink_vc(fb, 342, 544, 27, "MỤC TIÊU", EPD_DRAW_ALIGN_CENTER, UI_TACTILE_MUTED);
    snprintf(stat_buf, sizeof(stat_buf), "%u / %u ph", today_m, goal_m);
    fit(stat_buf, 32, 190);
    ui_text_fixed_vc(fb, 342, 574, 32, stat_buf, EPD_DRAW_ALIGN_CENTER, false);
    ui_tactile_draw_progress_gauge(fb, (EpdRect){262, 600, 160, 12}, goal_pct);

    ui_text_fixed_ink_vc(fb, 546, 544, 27, "TỔNG ĐỌC", EPD_DRAW_ALIGN_CENTER, UI_TACTILE_MUTED);
    if (totals.total_seconds >= 3600u) {
        unsigned tenths = (unsigned)((totals.total_seconds * 10ULL) / 3600ULL);
        snprintf(stat_buf, sizeof(stat_buf), "%u.%u giờ", tenths / 10u, tenths % 10u);
    } else {
        snprintf(stat_buf, sizeof(stat_buf), "%lu phút", (unsigned long)(totals.total_seconds / 60ULL));
    }
    fit(stat_buf, 32, 190);
    ui_text_fixed_vc(fb, 546, 574, 32, stat_buf, EPD_DRAW_ALIGN_CENTER, false);
    snprintf(stat_buf, sizeof(stat_buf), "%lu/36 · %u%%",
             (unsigned long)zreading_awards_total_medals_unlocked(&ast),
             (unsigned)(active_30 * 100u / 30u));
    fit(stat_buf, 25, 190);
    ui_text_fixed_ink_vc(fb, 546, 606, 25, stat_buf, EPD_DRAW_ALIGN_CENTER, UI_TACTILE_MUTED);

    /* Band 4: 7-Day Mechanical Punch Calendar */
    static const char *const wd_short[] = {"T2", "T3", "T4", "T5", "T6", "T7", "CN"};
    int today_col = s_reading_days_valid ? ((s_date.tm_wday + 6) % 7) : 0;
    time_t now_sec = time(NULL);
    if (now_sec < 1704067200) {
        const pmu_snapshot_t *pmu = read_pico_pmu_get();
        if (pmu && pmu->time_synced && pmu->unix_sec >= 1704067200) now_sec = pmu->unix_sec;
    }
    for (int col = 0; col < 7; ++col) {
        EpdRect tile = {38 + col * 88, 634, 80, 88};
        int cx = tile.x + tile.width / 2;
        bool is_today = (s_reading_days_valid && col == today_col);
        char dnum[8] = "--";
        bool active_day = false;
        if (s_reading_days_valid && now_sec >= 1704067200) {
            int delta = col - today_col;
            time_t dt = now_sec + 7 * 3600 + (time_t)delta * 86400;
            struct tm dtm;
            if (gmtime_r(&dt, &dtm)) snprintf(dnum, sizeof(dnum), "%d", dtm.tm_mday);
            int ridx = 29 + delta;
            if (delta <= 0 && ridx >= 0 && ridx < 30 && recent30[ridx] > 0) active_day = true;
        }
        uint8_t tfill = is_today ? UI_TACTILE_INK : (col > today_col ? UI_TACTILE_BADGE : UI_TACTILE_PAPER);
        ui_tactile_draw_shadow_box(fb, tile, UI_TACTILE_RADIUS_SM, tfill, 2, 2, false);
        ui_text_fixed_ink_vc(fb, cx, tile.y + 18, 27, wd_short[col], EPD_DRAW_ALIGN_CENTER,
                             is_today ? UI_TACTILE_PAPER : UI_TACTILE_MUTED);
        ui_text_fixed_ink_vc(fb, cx, tile.y + 48, 32, dnum, EPD_DRAW_ALIGN_CENTER,
                             is_today ? UI_TACTILE_PAPER : (col > today_col ? UI_TACTILE_MUTED : UI_TACTILE_INK));
        if (active_day) {
            ui_fill_rect_fast((EpdRect){cx - 10, tile.y + 72, 20, 6},
                              is_today ? UI_TACTILE_PAPER : UI_TACTILE_INK, fb);
        } else {
            ui_fill_rect_fast((EpdRect){cx - 8, tile.y + 74, 16, 2},
                              is_today ? UI_TACTILE_PAPER : UI_TACTILE_MUTED, fb);
        }
    }

    /* Band 5: Section Header + Modular Bento Index */
    ui_tactile_draw_section_header(fb, 36, 746, 612, "KỆ SÁCH · GỢI Ý", "Tất cả ›");

    EpdRect pick_box = pick_cover_hit_rect();
    ui_tactile_draw_shadow_box(fb, pick_box, UI_TACTILE_RADIUS_MD, UI_TACTILE_PAPER, 2, 2, false);
    ui_tactile_draw_kbd_chip(fb, (EpdRect){pick_box.x + 12, pick_box.y + 8, 76, 26}, "GỢI Ý", true);
    EpdRect pick_cov = {pick_box.x + 26, pick_box.y + 40, 134, 178};
    if (rec && rec->path[0]) {
        draw_home_cover_crop(fb, rec, pick_cov, false);
    } else {
        ui_press_draw_book_cover(fb, pick_cov, "Z-Truyện", "Online", 77u);
    }
    ui_draw_round_rect(fb, pick_cov, 4, UI_TACTILE_BORDER);
    char ptitle[64], pmeta[48];
    strlcpy(ptitle, (rec && rec->path[0]) ? rec->title : "Z-Truyện Online", sizeof(ptitle));
    ui_press_sanitize_cover_title(ptitle, sizeof(ptitle));
    fit(ptitle, 28, pick_box.width - 16);
    ui_text_fixed_vc(fb, pick_box.x + pick_box.width / 2, pick_box.y + 240, 28, ptitle,
                     EPD_DRAW_ALIGN_CENTER, false);
    strlcpy(pmeta, (rec && rec->path[0] && rec->author[0]) ? rec->author : "Kho đọc", sizeof(pmeta));
    fit(pmeta, 25, pick_box.width - 16);
    ui_text_fixed_ink_vc(fb, pick_box.x + pick_box.width / 2, pick_box.y + 272, 25, pmeta,
                         EPD_DRAW_ALIGN_CENTER, UI_TACTILE_MUTED);

    for (int idx = 0; idx < 3; ++idx) {
        EpdRect row = deck_card_rect(idx);
        home_book_t *db = deck[idx];
        ui_tactile_draw_shadow_box(fb, row, UI_TACTILE_RADIUS_MD, UI_TACTILE_PAPER, 2, 2, false);

        EpdRect thumb = {row.x + 10, row.y + 10, 52, 76};
        draw_home_cover_crop(fb, db, thumb, (idx % 2) != 0);
        ui_draw_round_rect(fb, thumb, 3, UI_TACTILE_BORDER);

        char ntag[8];
        snprintf(ntag, sizeof(ntag), "%02d", idx + 1);
        ui_tactile_draw_kbd_chip(fb, (EpdRect){row.x + 72, row.y + 10, 44, 28}, ntag, true);

        char dtitle[96], dsub[64];
        if (db && db->path[0]) {
            strlcpy(dtitle, db->title, sizeof(dtitle));
            ui_press_sanitize_cover_title(dtitle, sizeof(dtitle));
            fit(dtitle, 29, row.width - 134);
            ui_text_fixed_vc(fb, row.x + 124, row.y + 23, 29, dtitle, EPD_DRAW_ALIGN_LEFT, false);

            strlcpy(dsub, db->author[0] ? db->author : "Thư viện", sizeof(dsub));
            fit(dsub, 25, row.width - 84);
            ui_text_fixed_ink_vc(fb, row.x + 72, row.y + 50, 25, dsub, EPD_DRAW_ALIGN_LEFT, UI_TACTILE_MUTED);

            unsigned dpct = db->has_progress ? db->progress.pct : 0u;
            if (dpct > 100u) dpct = 100u;
            ui_tactile_draw_progress_gauge(fb, (EpdRect){row.x + 72, row.y + 72, 250, 10}, dpct);
            snprintf(dsub, sizeof(dsub), "%u%%", dpct);
            ui_text_fixed_ink_vc(fb, row.x + row.width - 12, row.y + 76, 25, dsub,
                                 EPD_DRAW_ALIGN_RIGHT, UI_TACTILE_INK);
        } else {
            ui_text_fixed_vc(fb, row.x + 124, row.y + 23, 29, "Mở thư viện", EPD_DRAW_ALIGN_LEFT, false);
            ui_text_fixed_ink_vc(fb, row.x + 72, row.y + 50, 25, "Chạm duyệt sách trên máy",
                                 EPD_DRAW_ALIGN_LEFT, UI_TACTILE_MUTED);
            ui_tactile_draw_progress_gauge(fb, (EpdRect){row.x + 72, row.y + 72, 320, 10}, 0u);
        }
    }

    ui_nav_draw(fb, 0);
}

static void render_root(uint8_t *fb) {
    if (ui_theme_is_tactile()) {
        render_root_tactile(fb);
    } else {
        render_root_folio(fb);
    }
}
static void render_goal(uint8_t *fb) {
    header(fb,"Lịch đọc trong tháng");char value[64];
    snprintf(value,sizeof(value),s_reading_days_valid?"Thg %2$d/%1$d":"Chưa đặt ngày giờ",s_date.tm_year+1900,s_date.tm_mon+1);
    label(fb,36,226,34,value,EPD_DRAW_ALIGN_LEFT,0);
    ring(fb,622,226,22,6,today_seconds(),s_goal_draft*60);
    calendar(fb,78,348,88,56,32,s_goal_draft*60);
    label(fb,36,678,29,"Hôm nay",EPD_DRAW_ALIGN_LEFT,0x50);
    snprintf(value,sizeof(value),"%u phút",today_seconds()/60);label(fb,648,678,30,value,EPD_DRAW_ALIGN_RIGHT,0);
    label(fb,36,744,30,"Mục tiêu đọc mỗi ngày",EPD_DRAW_ALIGN_LEFT,0);
    label(fb,36,784,26,"Những ngày đạt mục tiêu sẽ có gạch chân",EPD_DRAW_ALIGN_LEFT,0x60);
    ui_fill_round_rect(fb,(EpdRect){36,820,612,114},57,0xe0);
    home_frame(fb,(EpdRect){36,820,612,114},57);
    epd_fill_circle(99,877,43,0xff,fb);epd_fill_circle(585,877,43,0xff,fb);
    circle_frame(fb,99,877,43);circle_frame(fb,585,877,43);
    ui_fill_rect_fast((EpdRect){87,876,24,3},s_goal_draft==5?0xa0:0x30,fb);
    ui_fill_rect_fast((EpdRect){573,876,24,3},s_goal_draft==180?0xa0:0x30,fb);
    ui_fill_rect_fast((EpdRect){584,866,3,24},s_goal_draft==180?0xa0:0x30,fb);
    snprintf(value,sizeof(value),"%u",s_goal_draft);label(fb,342,861,46,value,EPD_DRAW_ALIGN_CENTER,0);
    label(fb,342,902,24,"phút",EPD_DRAW_ALIGN_CENTER,0x50);
    const unsigned presets[]={15,30,60};
    for(unsigned i=0;i<3;++i) {
        EpdRect box={36+i*214,920,184,56};ui_fill_round_rect(fb,box,28,s_goal_draft==presets[i]?0xe0:0xf0);home_frame(fb,box,28);
        snprintf(value,sizeof(value),"%u phút",presets[i]);label(fb,box.x+92,948,30,value,EPD_DRAW_ALIGN_CENTER,0x20);
    }
    if(s_save_error)label(fb,342,990,27,"Chưa lưu được, vui lòng thử lại",EPD_DRAW_ALIGN_CENTER,0x30);
    ui_fill_round_rect(fb,(EpdRect){36,1008,612,72},28,0x20);label(fb,342,1044,34,"Lưu",EPD_DRAW_ALIGN_CENTER,0xff);
}
static void render_component_controls(uint8_t *fb) {
    circle_frame(fb,68,504,32);circle_frame(fb,616,504,32);
    ui_draw_icon(fb,68,504,34,UI_ICON_CHEVRON_LEFT,0x30);ui_draw_icon(fb,616,504,34,UI_ICON_CHEVRON_RIGHT,0x30);
    bool current=s_component_browse==app_settings_home_component();
    bool pressed=s_press_pending&&s_pressed.y==996;
    ui_fill_round_rect(fb,(EpdRect){36,996,612,76},38,pressed?0xe0:0x20);
    label(fb,342,1034,30,current?"Về Trang chủ":"Dùng kiểu này",EPD_DRAW_ALIGN_CENTER,pressed?0x20:0xff);
}
static void render_components_body(uint8_t *fb) {
    if(s_component_browse==APP_HOME_FOLDER)ui_home_folder_draw(fb,s_folder,s_folder_fast,(EpdRect){132,282,420,459});
    else {
#if KIIKO_BOARD_METALIO47
        ui_home_clock_preview_draw(fb,(EpdRect){141,294,420,460},app_settings_main_fast_refresh(),clock_style(s_component_browse));
#else
        clock_draw_region(fb,(EpdRect){141,294,420,460},&s_date,app_settings_main_fast_refresh(),clock_style(s_component_browse),(EpdRect){141,294,420,460},s_widget_phase);
#endif
    }
    label(fb,342,787,36,component_name(s_component_browse),EPD_DRAW_ALIGN_CENTER,0);
    unsigned selected=component_index(s_component_browse);
    static const char *const details[]={"Mặt tròn cổ điển với 12 vạch chu kỳ mặt trăng","Chân đế bo tròn, mặt số rõ nét","Kim giờ ngắn, kim phút dài, chấm tròn làm kim giây","Mắt mèo liếc trái phải ngộ nghĩnh","Đường nét mềm mại với chữ số La Mã uốn cong","Họa tiết tia xám đậm, kim trắng viền mảnh","Đồng hồ mái nhọn cổ điển với 4 mốc số","Hiển thị 3 sách đọc gần đây trên giá sách mờ"};
    label(fb,342,838,27,details[selected],EPD_DRAW_ALIGN_CENTER,0x60);
    for(unsigned i=0;i<HOME_COMPONENT_OPTIONS;++i)epd_fill_circle(342-(HOME_COMPONENT_OPTIONS-1)*12+i*24,909,i==selected?6:4,i==selected?0x20:app_settings_main_fast_refresh()?0x60:0xc0,fb);
    char value[24];snprintf(value,sizeof(value),"%u / %u",selected+1,(unsigned)HOME_COMPONENT_OPTIONS);label(fb,342,953,27,value,EPD_DRAW_ALIGN_CENTER,0x60);
    bool current=s_component_browse==app_settings_home_component();
    if(s_save_error)label(fb,342,1008,27,"Chưa lưu được, vui lòng thử lại",EPD_DRAW_ALIGN_CENTER,0x30);
    else if(current)label(fb,342,1008,27,"Đang dùng",EPD_DRAW_ALIGN_CENTER,0x50);
    render_component_controls(fb);
}
static void render_components(uint8_t *fb) {
    header(fb,"Tiện ích Trang chủ");label(fb,36,195,29,"Chọn giao diện bạn yêu thích",EPD_DRAW_ALIGN_LEFT,0x60);
    render_components_body(fb);
}
static void render_time_value(uint8_t *fb,const struct tm *date) {
    char value[18];if(s_reading_days_valid)snprintf(value,sizeof(value),"%02d:%02d:%02d",date->tm_hour,date->tm_min,date->tm_sec);else snprintf(value,sizeof(value),"--:--:--");
    int px=72;while(px>36&&ui_text_fixed_width_px(px,value)>540)--px;
    ui_fill_rect_fast((EpdRect){72,840,540,98},0xff,fb);label(fb,342,884,px,value,EPD_DRAW_ALIGN_CENTER,0);
}
static void render_time(uint8_t *fb) {
    header(fb,"Thời gian");char value[64];
    if(s_reading_days_valid)snprintf(value,sizeof(value),"Ngày %3$d/%2$d/%1$d",s_date.tm_year+1900,s_date.tm_mon+1,s_date.tm_mday);else snprintf(value,sizeof(value),"Vui lòng cài đặt ngày giờ trước");
    label(fb,342,219,30,value,EPD_DRAW_ALIGN_CENTER,0x50);
    clock_draw_region(fb,time_clock_bounds(),&s_date,app_settings_main_fast_refresh(),clock_style(app_settings_home_component()),time_clock_bounds(),s_time_phase);
    label(fb,342,804,32,component_name(app_settings_home_component()),EPD_DRAW_ALIGN_CENTER,0x30);
    render_time_value(fb,&s_date);label(fb,342,975,27,"Giờ Việt Nam (GMT+7) · 24 giờ",EPD_DRAW_ALIGN_CENTER,0x60);
    bool pressed=s_press_pending&&s_pressed.y==996;
    ui_fill_round_rect(fb,(EpdRect){36,996,612,76},38,pressed?0xe0:0x20);label(fb,342,1034,30,"Đổi kiểu đồng hồ",EPD_DRAW_ALIGN_CENTER,pressed?0x20:0xff);
}
static void render(app_ctx_t *ctx,uint8_t *fb) {
    (void)ctx;ui_clear_page(fb);ui_fill_rect_fast((EpdRect){0,0,UI_LOCK_WIDTH,UI_LOCK_HEIGHT},0xff,fb);
    if(s_view==HOME_GOAL){s_widget_trail.valid=s_time_trail.valid=false;}
    s_widget_phase=s_time_phase=clock_phase_now(&s_date);
    if(s_view==HOME_ROOT)render_root(fb);else if(s_view==HOME_SALON)render_salon(fb);else if(s_view==HOME_RECAP)render_recap(fb);else if(s_view==HOME_GOAL)render_goal(fb);else if(s_view==HOME_TIME)render_time(fb);else render_components(fb);
    if(s_press_pending && !continue_card_pressed()) {
        if (s_view == HOME_ROOT && !ui_theme_is_tactile() && s_pressed.y == continue_read_btn_rect().y) {
            ui_fill_rect_fast((EpdRect){s_pressed.x + 8, s_pressed.y + s_pressed.height - 4, s_pressed.width - 16, 3},
                              UI_PRESS_INK, fb);
        } else if (s_view == HOME_ROOT && ui_theme_is_tactile() && s_pressed.y == continue_read_btn_rect().y) {
            /* Pressed state already rendered directly by render_root_tactile keycap_btn */
        } else {
            ui_draw_selected_round_rect(fb,s_pressed,s_pressed.width==60?30:s_pressed.width==64?32:s_pressed.width==86?43:s_pressed.height==76?38:10);
        }
    }
    if(s_view!=HOME_ROOT && s_view!=HOME_SALON && s_view!=HOME_RECAP)ui_nav_draw(fb,0);
}
static enum EpdDrawError present_clock_area(app_ctx_t *ctx,EpdRect area) {
    // 脏行和脏列交集包含未变化灰底，必须使用等灰保持表，不能重刷该矩形。
    // Dirty-row/column intersections include unchanged grays; hold those pairs instead of driving the rectangle.
    const bool binary=app_settings_main_fast_refresh();
    return update_display_area_diff_with(ctx->hl,
        binary?display_main_bw_waveform():display_main_gray_waveform(),binary?MODE_DU:MODE_GL16,area);
}
static enum EpdDrawError present_clock_motion(app_ctx_t *ctx,EpdRect area) {
    // 秒针只扫变化圆点的短相位；灰底等值保持，不刷框、不重排整页。
    // Short phases drive only changed dot pixels, holding the gray face without a frame or whole-page paint.
    return update_display_area_diff_with(ctx->hl,&E0470_FOLLOW_WAVEFORM,MODE_DU,area);
}
static bool present(app_ctx_t *ctx,app_redraw_t redraw) {
    if(redraw==APP_REDRAW_NONE)return true;
    int64_t minute=ui_nav_clock_minute();
    if(redraw==APP_REDRAW_AREA&&s_view==HOME_COMPONENT&&(s_component_pending||s_area.width==64||s_area.height==76)) {
        if(s_component_pending)s_area=s_component_dirty;
        ui_fill_rect_fast(s_area,0xff,ctx->fb);
        if(s_component_pending){s_widget_phase=clock_phase_now(&s_date);render_components_body(ctx->fb);}
        else render_component_controls(ctx->fb);
        if(s_press_pending)ui_draw_selected_round_rect(ctx->fb,s_pressed,s_pressed.width==64?32:38);
        enum EpdDrawError result=present_clock_area(ctx,s_area);guard_draw_result(ctx->hl,result);
#if KIIKO_BOARD_METALIO47
        s_component_warm_after_ms=esp_timer_get_time()/1000+600;
#endif
        if(result==EPD_DRAW_SUCCESS){s_component_pending=false;s_component_dirty=(EpdRect){0};if(visible_motion_clock()){s_widget_shown=s_date;s_widget_stamp=date_stamp(&s_date);s_widget_phase_shown=s_widget_phase;s_motion_ms=ctx->now_ms;}}
        return true;
    }
    if(redraw==APP_REDRAW_AREA&&s_widget_pending&&visible_motion_clock()){
        s_widget_pending=false;bool repair=s_widget_stamp<0;bool whole=repair||s_widget_date.tm_min!=s_widget_shown.tm_min||s_widget_date.tm_hour!=s_widget_shown.tm_hour;
        ui_home_clock_style_t style=clock_style(s_view==HOME_COMPONENT?s_component_browse:app_settings_home_component());
        bool skipped=style==UI_HOME_CLOCK_KEHAI&&(s_widget_phase+600-s_widget_phase_shown)%600>20;
        EpdRect box=component_clock_bounds(),dirty=whole||skipped?component_clock_graphics():ui_home_clock_motion_area(box,s_widget_phase_shown,s_widget_phase,style);
        clock_draw_region(ctx->fb,box,&s_widget_date,app_settings_main_fast_refresh(),style,dirty,s_widget_phase);
        if(minute!=s_clock_minute){ui_fill_rect_fast((EpdRect){24,18,156,44},0xff,ctx->fb);ui_nav_clock_draw(ctx->fb);dirty=ui_rect_union(dirty,(EpdRect){24,18,156,44});}
        enum EpdDrawError result=repair?present_clock_area(ctx,dirty):present_clock_motion(ctx,dirty);
        guard_draw_result(ctx->hl,result);
        if(result==EPD_DRAW_SUCCESS){s_widget_shown=s_widget_date;s_widget_stamp=date_stamp(&s_widget_date);s_widget_phase_shown=s_widget_phase;s_motion_ms=ctx->now_ms;s_clock_minute=minute;s_date=s_widget_date;}else s_widget_stamp=-1;return true;
    }
    if(redraw==APP_REDRAW_AREA&&s_time_pending&&s_view==HOME_TIME) {
        s_time_pending=false;bool repair=s_time_stamp<0;bool whole=repair||s_time_date.tm_min!=s_date.tm_min||s_time_date.tm_hour!=s_date.tm_hour;
        ui_home_clock_style_t style=clock_style(app_settings_home_component());
        EpdRect changes={0};
        if(s_time_stamp!=date_stamp(&s_time_date)){render_time_value(ctx->fb,&s_time_date);changes=(EpdRect){72,840,540,98};}
        if(whole||ui_home_clock_has_motion(style)){
            EpdRect box=time_clock_bounds();bool skipped=style==UI_HOME_CLOCK_KEHAI&&(s_time_phase+600-s_time_phase_shown)%600>20;
            EpdRect dirty=whole||skipped?box:ui_home_clock_motion_area(box,s_time_phase_shown,s_time_phase,style);
            clock_draw_region(ctx->fb,box,&s_time_date,app_settings_main_fast_refresh(),style,dirty,s_time_phase);
            changes=ui_rect_union(changes,dirty);
        }
        if(minute!=s_clock_minute){ui_fill_rect_fast((EpdRect){24,18,156,44},0xff,ctx->fb);ui_nav_clock_draw(ctx->fb);changes=ui_rect_union(changes,(EpdRect){24,18,156,44});}
        // 秒级数字与圆点合在同一次短局刷，避免数字刷新打断圆周运动。
        // Present second digits and the dot in one short partial update, avoiding a digit-induced pause in circular motion.
        enum EpdDrawError result=ui_home_clock_has_motion(style)&&!repair?present_clock_motion(ctx,changes):present_clock_area(ctx,changes);
        guard_draw_result(ctx->hl,result);
        if(result==EPD_DRAW_SUCCESS){s_date=s_time_date;s_time_stamp=date_stamp(&s_date);s_time_phase_shown=s_time_phase;s_motion_ms=ctx->now_ms;s_clock_minute=minute;}else s_time_stamp=-1;
        return true;
    }
    if(redraw==APP_REDRAW_AREA&&s_clock_pending) {
        s_clock_pending=false;
        ui_fill_rect_fast((EpdRect){24,18,156,44},0xff,ctx->fb);ui_nav_clock_draw(ctx->fb);
        enum EpdDrawError result=update_display_area_diff_with(ctx->hl,&E0470_WAVEFORM,MODE_GL16,(EpdRect){24,18,156,44});
        guard_draw_result(ctx->hl,result);if(result==EPD_DRAW_SUCCESS)s_clock_minute=minute;return true;
    }
    s_clock_pending=s_widget_pending=s_component_pending=false;render(ctx,ctx->fb);
#if KIIKO_BOARD_METALIO47
    if(s_view==HOME_ROOT && (redraw==APP_REDRAW_PAGE || redraw==APP_REDRAW_AREA)) {
        EpdRect bands[2];
        unsigned band_count = 0;
        EpdRect cov = hero_cover_rect();
        int by = (cov.y - 4) & ~1;
        int bend = (cov.y + cov.height + 3) & ~1;
        if (by >= 0 && bend <= UI_NAV_REFRESH_END && bend > by) {
            bands[band_count++] = (EpdRect){0, by, UI_LOCK_WIDTH, bend - by};
        }
        EpdRect shelf_band = ui_theme_is_tactile()
            ? (EpdRect){0, 782, UI_LOCK_WIDTH, 286}
            : (EpdRect){0, 886, UI_LOCK_WIDTH, 188};
        int prev_end = band_count ? (bands[0].y + bands[0].height) : 0;
        if (shelf_band.y >= prev_end && shelf_band.y + shelf_band.height <= UI_NAV_REFRESH_END) {
            bands[band_count++] = shelf_band;
        }
        if (band_count) {
            display_main_transition_cover_bands(bands, band_count);
        }
    }
#endif
    enum EpdDrawError result;
    if(redraw==APP_REDRAW_AREA)result=update_display_area_diff_with(ctx->hl,
        s_press_pending?&E0470_FOLLOW_WAVEFORM:&E0470_WAVEFORM,s_press_pending?MODE_DU:MODE_GL16,s_area);
    else if(redraw==APP_REDRAW_FULL||s_home_force_full_once) {s_home_force_full_once=false;result=update_display_full(ctx->hl);}
    else result=update_display_fast_page(ctx->hl);
    guard_draw_result(ctx->hl,result);
#if KIIKO_BOARD_METALIO47
    if(s_view==HOME_COMPONENT)s_component_warm_after_ms=esp_timer_get_time()/1000+600;
#endif
    if(redraw!=APP_REDRAW_AREA&&result==EPD_DRAW_SUCCESS){s_clock_minute=minute;
        if(s_view==HOME_TIME){s_time_stamp=date_stamp(&s_date);s_time_phase_shown=s_time_phase;}
        if(visible_motion_clock()){s_widget_shown=s_date;s_widget_stamp=date_stamp(&s_date);s_widget_phase_shown=s_widget_phase;}
        s_motion_ms=ctx->now_ms;
    }
    return true;
}
static void refresh_excerpt(void) {
    const home_book_t *book=featured();
    s_excerpt[0]=0;
    if(book->has_progress)book_excerpt_load(book->path,book->progress.chapter,s_excerpt);
}
static void on_enter(app_ctx_t *ctx) {
    const int64_t home_started=esp_timer_get_time();
    s_component_dirty=(EpdRect){0};
    s_cover_generation=book_cover_jobs_begin();
    const uint32_t progress_revision=book_progress_revision();
    s_clock_base_attempted=false;clock_base_prepare();
#if KIIKO_BOARD_METALIO47
    // Complete previews include font-rendered numerals; discard after returning from font/settings pages.
    ui_home_clock_preview_invalidate();
#endif
    s_widget_trail.valid=s_time_trail.valid=false;
    (void)ctx;s_view=HOME_ROOT;s_clock_pending=s_time_pending=s_widget_pending=s_component_pending=false;s_press_pending=false;s_save_error=false;s_time_stamp=s_widget_stamp=-1;s_motion_ms=-100;
    s_home_force_full_once=app_settings_home_full_refresh();refresh_days();avatar_prepare_state();
    read_pico_sd_info_t sd={0};esp_err_t error=read_pico_sd_get_info(&sd);
    bool same=s_books_cache_valid&&error!=ESP_ERR_NOT_FINISHED&&s_cached_store_revision==book_store_revision()&&
        s_cached_sd_present==sd.present&&s_cached_sd_mounted==sd.mounted&&!strcmp(s_cached_books_dir,app_settings_books_dir());
    char last[BOOK_STORE_PATH_MAX]={0};book_progress_last_path(last,sizeof(last));
    bool changed=strcmp(last,s_cached_last_path);
    if(same&&!changed){if(s_cached_progress_revision!=progress_revision)refresh_progress();s_scan_pending=false;}
    else {
        memset(&s_current,0,sizeof(s_current));memset(s_recent,0,sizeof(s_recent));s_scan_pending=!same;
        if(s_scan_pending) read_pico_sd_start_probe();
        scan_books();
        if(same||error!=ESP_ERR_NOT_FINISHED)remember_scan_state(&sd);
    }
    if(!same||changed)restore_cover_cache();
    rp_boot_mark("scan");
    s_cached_progress_revision=progress_revision;
    s_cover_next=0;
    if(app_settings_home_component()==APP_HOME_FOLDER&&(!same||changed||!s_folder_key)){uint32_t key=folder_key();
        if(key!=s_folder_key){free(s_folder);s_folder=NULL;s_folder_attempted=false;}}
    refresh_excerpt();
    zquote_daily_init();
    zquote_daily_maybe_auto_refresh(featured()->title, featured()->author);
    {
        book_ticket_totals_t totals = {0};
        (void)book_ticket_get_totals(&totals);
        uint32_t r30_sync[30] = {0};
        bool has_r30 = book_ticket_recent_days(r30_sync);
        unsigned streak_sync = compute_streak_days(r30_sync, has_r30 && s_reading_days_valid);
        unsigned lib_cnt = s_scanned_book_count ? s_scanned_book_count : (featured()->path[0] ? 1u : 0u);
        zreading_awards_sync_metrics((uint32_t)totals.total_seconds, totals.total_turns,
                                     streak_sync, lib_cnt, today_seconds(),
                                     app_settings_home_goal_minutes());
    }
    rp_boot_mark("excerpt");
    ESP_LOGI("home","home enter local elapsed_ms=%lld",(long long)((esp_timer_get_time()-home_started)/1000));
}
static void on_media_lost(app_ctx_t *ctx) {
#if KIIKO_BOARD_METALIO47
    metalio_cover_cache_clear();
#else
#endif
    app_home_release_clock_cache();
    (void)ctx;clear_cover_cache();memset(&s_current,0,sizeof(s_current));memset(s_recent,0,sizeof(s_recent));
    s_books_cache_valid=false;s_excerpt[0]=0;s_avatar_ready=s_avatar_pending=false;
}
static void on_media_ready(app_ctx_t *ctx) {(void)ctx;s_books_cache_valid=false;s_scan_pending=true;avatar_prepare_state();}
static app_redraw_t on_tick(app_ctx_t *ctx) {
    clock_base_prepare();
    if(ctx->consumed||(ctx->touch&&ctx->touch->touched))return APP_REDRAW_NONE;
    if(s_view==HOME_COMPONENT&&s_component_pending){s_area=s_component_dirty;return APP_REDRAW_AREA;}
    bool folder_preview=s_view==HOME_COMPONENT&&s_component_browse==APP_HOME_FOLDER;
    if(s_view==HOME_ROOT||folder_preview){
    if(s_scan_pending) {
        read_pico_sd_info_t info={0};if(read_pico_sd_get_info(&info)==ESP_ERR_NOT_FINISHED)return APP_REDRAW_NONE;
        s_scan_pending=false;
        if(info.mounted) {
            s_cover_generation=book_cover_jobs_begin();
            memset(&s_current,0,sizeof(s_current));memset(s_recent,0,sizeof(s_recent));s_cover_next=0;
            scan_books();restore_cover_cache();remember_scan_state(&info);refresh_excerpt();avatar_prepare_state();s_folder_attempted=false;
            free(s_folder);s_folder=NULL;return APP_REDRAW_PAGE;
        }remember_scan_state(&info);
    }
    if(s_view==HOME_ROOT&&s_avatar_pending) {
        ui_avatar_state_t state=ui_avatar_poll(s_avatar_path,60,s_avatar);
        s_avatar_pending=state==UI_AVATAR_PENDING;
        s_avatar_ready=state==UI_AVATAR_READY;
    }
    if(s_view==HOME_ROOT && zquote_daily_take_dirty()) {
        s_area = epigraph_card_rect();
        return APP_REDRAW_AREA;
    }
    if(s_view==HOME_ROOT && s_cover_next < 5) {
        home_book_t *hero_b=NULL, *pick_b=NULL, *deck_b[3]={0};
        pick_home_books(&hero_b, &pick_b, deck_b);
        home_book_t *targets[5] = { hero_b, pick_b, deck_b[0], deck_b[1], deck_b[2] };
        int idx = s_cover_next++;
        home_book_t *b = targets[idx];
        if(b && b->path[0] && !b->cover) {
            int slot = (b == &s_current) ? 0 : (int)(b - s_recent) + 1;
            if(slot >= 0 && slot < 7 && load_cover(b, slot)) {
                s_area = (idx == 0)
                             ? (ui_theme_is_tactile() ? (EpdRect){46, 210, 168, 228} : (EpdRect){46, 236, 376, 504})
                             : bottom_shelf_rect();
                return APP_REDRAW_AREA;
            }
            if(s_cover_waiting) --s_cover_next;
        }
        return APP_REDRAW_NONE;
    }
    }
    if(s_view==HOME_SALON && s_bag_stage==BAG_TEARING && ctx->now_ms >= s_bag_tear_until_ms) {
        s_bag_stage = BAG_REVEALED;
        return APP_REDRAW_PAGE;
    }
    if(s_view==HOME_RECAP && zrecap_chapter_take_dirty()) {
        return APP_REDRAW_PAGE;
    }
    if(s_view==HOME_COMPONENT&&s_component_pending){s_area=s_component_dirty;return APP_REDRAW_AREA;}
    if(s_view==HOME_TIME){
        struct tm date;if(!date_now(&date))return APP_REDRAW_NONE;
        unsigned phase=clock_phase_now(&date);
        if(date.tm_yday!=s_date.tm_yday||date.tm_year!=s_date.tm_year){refresh_days();return APP_REDRAW_PAGE;}
        if(date_stamp(&date)!=s_time_stamp||(ui_home_clock_has_motion(clock_style(app_settings_home_component()))&&phase!=s_time_phase_shown&&clock_motion_due(ctx))){s_time_date=date;s_time_phase=phase;s_time_pending=true;return APP_REDRAW_AREA;}return APP_REDRAW_NONE;
    }
    if(visible_motion_clock()){
        struct tm date;if(date_now(&date)){
            unsigned phase=clock_phase_now(&date);
            if(date.tm_yday!=s_date.tm_yday||date.tm_year!=s_date.tm_year){refresh_days();return APP_REDRAW_PAGE;}
            if(clock_motion_due(ctx)&&(date_stamp(&date)!=s_widget_stamp||phase!=s_widget_phase_shown)){s_widget_date=date;s_widget_phase=phase;s_widget_pending=true;return APP_REDRAW_AREA;}
        }
    }
    if(ui_nav_clock_minute()!=s_clock_minute) {
        struct tm date;bool valid=date_now(&date);
        if(valid&&(!s_reading_days_valid||date.tm_yday!=s_date.tm_yday||date.tm_year!=s_date.tm_year)) {refresh_days();return APP_REDRAW_PAGE;}
        if(valid)s_date=date;
        s_clock_pending=true;s_area=(EpdRect){24,18,156,44};return APP_REDRAW_AREA;
    }
    // 只为正在预览的书夹准备封面；切到时钟即停止隐藏文件处理。
    // Prepare covers only for the visible folder preview; switching to a clock stops hidden media work.
    if(s_view==HOME_COMPONENT&&!folder_preview){
#if KIIKO_BOARD_METALIO47
        component_prepare_neighbor(ctx);
#endif
        return APP_REDRAW_NONE;
    }
    if(s_view==HOME_GOAL||s_view==HOME_SALON||s_view==HOME_RECAP)return APP_REDRAW_NONE;
    home_book_t *books[3];unsigned n=folder_books(books);
    if(s_cover_next<n+1) {
        unsigned i=s_cover_next++;home_book_t *b=i?books[i-1]:featured();
        if(b->path[0]&&!b->cover) {
            int slot=b==&s_current?0:(int)(b-s_recent)+1;
            if(load_cover(b,slot)&&!i&&s_view==HOME_ROOT){s_area=ui_theme_is_tactile()?(EpdRect){46,210,168,228}:(EpdRect){46,236,376,504};return APP_REDRAW_AREA;}
            if(s_cover_waiting)--s_cover_next;
        }
        return APP_REDRAW_NONE;
    }
    bool needs_folder=(s_view==HOME_ROOT&&app_settings_home_component()==APP_HOME_FOLDER)||(s_view==HOME_COMPONENT&&s_component_browse==APP_HOME_FOLDER);
    if(needs_folder&&!s_folder&&!s_folder_attempted) {
        if(prepare_folder()){
            if(folder_preview){s_component_pending=true;s_area=s_component_dirty=(EpdRect){36,260,612,812};}
            else s_area=(EpdRect){24,604,320,350};
            return APP_REDRAW_AREA;
        }
        s_folder_attempted=true;
    }
    return APP_REDRAW_NONE;
}
static bool hit(EpdRect r,int x,int y) {return x>=r.x&&x<r.x+r.width&&y>=r.y&&y<r.y+r.height;}
static EpdRect control(int x,int y) {
    if(s_view==HOME_ROOT) {
        if(hit(hero_summary_btn_rect(),x,y))return hero_summary_btn_rect();
        if(hit(continue_listen_pill_rect(),x,y))return continue_listen_pill_rect();
        if(hit(continue_read_btn_rect(),x,y))return continue_read_btn_rect();
        if(featured()->path[0] && hit(hero_cover_rect(),x,y))return hero_cover_rect();
        if(hit(telemetry_rank_hit_rect(),x,y))return ui_theme_is_tactile() ? telemetry_rank_hit_rect() : (EpdRect){514,250,80,80};
    }else if(hit((EpdRect){36,78,60,60},x,y))return(EpdRect){0}; // 共享圆圈反馈负责题头返回，避免再叠错位框。/ Shared circle feedback owns header backs; do not add a shifted frame.
    if(s_view==HOME_RECAP) {
        if(hit(recap_read_cta_rect(),x,y))return recap_read_cta_rect();
    }
    if(s_view==HOME_SALON && s_salon_tab==0) {
        if(s_bag_stage==BAG_SEALED && hit((EpdRect){48,608,588,66},x,y))return (EpdRect){48,608,588,66};
        if(s_bag_stage==BAG_REVEALED) {
            if(hit((EpdRect){48,790,284,64},x,y))return (EpdRect){48,790,284,64};
            if(hit((EpdRect){352,790,284,64},x,y))return (EpdRect){352,790,284,64};
        }
    }
    if(s_view==HOME_COMPONENT){
        if(hit((EpdRect){36,472,64,64},x,y))return(EpdRect){36,472,64,64};
        if(hit((EpdRect){584,472,64,64},x,y))return(EpdRect){584,472,64,64};
    }
    if((s_view==HOME_COMPONENT||s_view==HOME_TIME)&&hit((EpdRect){36,996,612,76},x,y))return(EpdRect){36,996,612,76};
    if(s_view==HOME_GOAL) {
        if(hit((EpdRect){56,834,86,86},x,y))return(EpdRect){56,834,86,86};
        if(hit((EpdRect){542,834,86,86},x,y))return(EpdRect){542,834,86,86};
        if(hit((EpdRect){36,1008,612,72},x,y))return(EpdRect){36,1008,612,72};
    }
    return(EpdRect){0};
}
static app_redraw_t on_gesture(app_ctx_t *ctx,const ui_gesture_event_t *ev) {
    if(ev->type==UI_GESTURE_PRESS) {
        s_pressed=control(ev->x0,ev->y0);
#if KIIKO_BOARD_METALIO47
        s_component_warm_after_ms=ctx->now_ms+600;
        // 箭头不先推屏，松手后的新样式承担本次反馈，避免连续两次扫描。
        // Let the released arrow's new style provide feedback in one output, without a preceding press scan.
        if(s_view==HOME_COMPONENT&&s_pressed.width==64){s_press_pending=false;return APP_REDRAW_NONE;}
#endif
        s_press_pending=s_pressed.width>0;
        if(s_press_pending){s_area=control_feedback_area(s_pressed);return APP_REDRAW_AREA;}
        return APP_REDRAW_NONE;
    }
    bool restore=s_press_pending;
    if(ev->type==UI_GESTURE_MOVE) {if(s_press_pending&&!hit(continue_card_pressed()?continue_card_hit_rect():s_pressed,ev->x,ev->y)){s_press_pending=false;s_area=control_feedback_area(s_pressed);return APP_REDRAW_AREA;}return APP_REDRAW_NONE;}
    s_press_pending=false;
#if KIIKO_BOARD_METALIO47
    s_component_warm_after_ms=ctx->now_ms+600;
#endif
    if(ev->type==UI_GESTURE_LONG_PRESS&&s_view==HOME_ROOT&&hit((EpdRect){24,640,320,365},ev->x0,ev->y0)) {
        s_component_browse=app_settings_home_component();s_view=HOME_COMPONENT;s_save_error=false;return APP_REDRAW_PAGE;
    }
    if(s_view==HOME_COMPONENT&&ev->y0>=250&&ev->y0<970){
        int direction=ev->type==UI_GESTURE_SWIPE_L?1:ev->type==UI_GESTURE_SWIPE_R?-1:0;
        if(ev->type==UI_GESTURE_TAP&&hit((EpdRect){36,472,64,64},ev->x0,ev->y0))direction=-1;
        if(ev->type==UI_GESTURE_TAP&&hit((EpdRect){584,472,64,64},ev->x0,ev->y0))direction=1;
        if(direction){
            unsigned index=component_index(s_component_browse);
#if KIIKO_BOARD_METALIO47
            bool was_current=s_component_browse==app_settings_home_component(),had_error=s_save_error;
#endif
            s_component_browse=s_components[(index+HOME_COMPONENT_OPTIONS+direction)%HOME_COMPONENT_OPTIONS];
            s_save_error=false;s_widget_pending=false;
#if KIIKO_BOARD_METALIO47
            // 只有“使用此样式/返回首页”改变或清理保存错误时才包含底部按钮。
            // Include the apply button only when its label changes or a save error must be cleared.
            bool controls=had_error||was_current!=(s_component_browse==app_settings_home_component());
            EpdRect next={36,260,612,controls?812:716};
#else
            EpdRect next={36,260,612,812};
#endif
            s_area=s_component_dirty=s_component_pending?ui_rect_union(s_component_dirty,next):next;
            s_component_pending=true;
            return APP_REDRAW_AREA;
        }
    }
    if(ev->type!=UI_GESTURE_TAP) {if(restore){s_area=control_feedback_area(s_pressed);return APP_REDRAW_AREA;}return APP_REDRAW_NONE;}
    int x=ev->x0,y=ev->y0;
    if(s_view!=HOME_ROOT&&hit((EpdRect){36,78,60,60},x,y)) {s_view=HOME_ROOT;s_save_error=false;return APP_REDRAW_PAGE;}
    if(s_view==HOME_COMPONENT) {
        if(hit((EpdRect){36,996,612,76},x,y)) {
            s_save_error=s_component_browse!=app_settings_home_component()&&app_settings_set_home_component(s_component_browse)!=ESP_OK;
            if(!s_save_error) s_view=HOME_ROOT;
            return APP_REDRAW_PAGE;
        }
    }else if(s_view==HOME_TIME){
        if(hit((EpdRect){36,996,612,76},x,y)){s_view=HOME_COMPONENT;s_component_browse=app_settings_home_component();s_save_error=false;return APP_REDRAW_PAGE;}
    }else if(s_view==HOME_GOAL) {
        uint8_t old=s_goal_draft;
        if(hit((EpdRect){56,834,86,86},x,y)&&s_goal_draft>5)s_goal_draft-=5;
        else if(hit((EpdRect){542,834,86,86},x,y)&&s_goal_draft<180)s_goal_draft+=5;
        else if(hit((EpdRect){36,1008,612,72},x,y)) {
            s_save_error=app_settings_set_home_goal_minutes(s_goal_draft)!=ESP_OK;if(!s_save_error) s_view=HOME_ROOT;
            return APP_REDRAW_PAGE;
        }else {const uint8_t presets[]={15,30,60};for(int i=0;i<3;++i)if(hit((EpdRect){36+i*214,920,184,56},x,y))s_goal_draft=presets[i];}
        if(old!=s_goal_draft){s_area=(EpdRect){36,198,612,830};return APP_REDRAW_AREA;}
    }else if(s_view==HOME_RECAP) {
        int tab=ui_nav_hit(x,y);if(tab>=0){ui_nav_request(ctx,tab);return APP_REDRAW_NONE;}
        if(hit(recap_refresh_btn_rect(),x,y)) {
            home_book_t *hb = featured();
            s_recap_page = 0;
            zrecap_chapter_start(hb->path, hb->title,
                                 hb->has_progress ? hb->progress.chapter : 0u,
                                 hb->has_progress ? hb->progress.byte_off : 0u,
                                 hb->has_progress ? hb->progress.pct : 0u, true);
            return APP_REDRAW_PAGE;
        }
        if(s_recap_pages > 1) {
            if(hit((EpdRect){56,888,132,52},x,y) && s_recap_page > 0) {
                --s_recap_page; return APP_REDRAW_PAGE;
            }
            if(hit((EpdRect){496,888,132,52},x,y) && s_recap_page + 1 < s_recap_pages) {
                ++s_recap_page; return APP_REDRAW_PAGE;
            }
        }
        if(hit(recap_read_cta_rect(),x,y)) {
            home_book_t *hb = featured();
            if(hb && hb->path[0] && app_book_request_open_from_home(hb->path)) {
                ui_nav_request(ctx,1); return APP_REDRAW_NONE;
            }
            s_view = HOME_ROOT; return APP_REDRAW_PAGE;
        }
    }else if(s_view==HOME_SALON) {
        int tab=ui_nav_hit(x,y);if(tab>=0){ui_nav_request(ctx,tab);return APP_REDRAW_NONE;}
        EpdRect stabs = salon_tabs_rect();
        if(hit(stabs, x, y)) {
            int nt = (x - stabs.x) * 4 / stabs.width;
            if(nt < 0) nt = 0;
            if(nt > 3) nt = 3;
            s_salon_tab = nt;
            s_pack_status_msg[0] = '\0';
            if (s_salon_tab >= 2) {
                zpack_manager_init();
                (void)zbook_taxonomy_evaluate_packs();
            }
            return APP_REDRAW_PAGE;
        }
        if(s_salon_tab == 0) {
            zaward_state_t st_chk; zreading_awards_get_state(&st_chk);
            if(st_chk.pending_choice_active && st_chk.pending_choice_count > 0u) {
                for(uint8_t i = 0u; i < st_chk.pending_choice_count && i < 3u; ++i) {
                    if(hit(salon_choice_card_rect((int)i), x, y)) {
                        zaward_pull_result_t pr = {0};
                        if(zreading_awards_pick_choice(i, &pr)) {
                            s_last_pull = pr;
                            s_has_last_pull = true;
                            s_bag_stage = BAG_REVEALED;
                            return APP_REDRAW_PAGE;
                        }
                    }
                }
                return APP_REDRAW_NONE;
            }
            if(s_bag_stage == BAG_TEARING) {
                s_bag_stage = BAG_REVEALED;
                return APP_REDRAW_PAGE;
            }
            if(s_bag_stage == BAG_SEALED && hit((EpdRect){48,608,588,66}, x, y)) {
                zaward_pull_result_t pr = {0};
                if(zreading_awards_pull_blind_bag(&pr)) {
                    if(pr.is_choice) {
                        s_bag_stage = BAG_SEALED;
                    } else {
                        s_last_pull = pr;
                        s_has_last_pull = true;
                        s_bag_stage = BAG_TEARING;
                        s_bag_tear_until_ms = ctx->now_ms + 350;
                    }
                    return APP_REDRAW_PAGE;
                }
                return APP_REDRAW_NONE;
            }
            if(s_bag_stage == BAG_REVEALED) {
                if(hit((EpdRect){48,790,284,64}, x, y)) {
                    if(s_has_last_pull) (void)zreading_awards_equip_relic(s_last_pull.relic_id);
                    return APP_REDRAW_PAGE;
                }
                if(hit((EpdRect){352,790,284,64}, x, y)) {
                    zaward_pull_result_t pr = {0};
                    if(zreading_awards_pull_blind_bag(&pr)) {
                        if(pr.is_choice) {
                            s_bag_stage = BAG_SEALED;
                        } else {
                            s_last_pull = pr;
                            s_has_last_pull = true;
                            s_bag_stage = BAG_TEARING;
                            s_bag_tear_until_ms = ctx->now_ms + 350;
                        }
                        return APP_REDRAW_PAGE;
                    }
                    return APP_REDRAW_NONE;
                }
            }
            if(hit((EpdRect){146,304,392,246}, x, y) && s_bag_stage == BAG_SEALED) {
                zaward_pull_result_t pr = {0};
                if(zreading_awards_pull_blind_bag(&pr)) {
                    if(pr.is_choice) {
                        s_bag_stage = BAG_SEALED;
                    } else {
                        s_last_pull = pr;
                        s_has_last_pull = true;
                        s_bag_stage = BAG_TEARING;
                        s_bag_tear_until_ms = ctx->now_ms + 350;
                    }
                    return APP_REDRAW_PAGE;
                }
            }
        } else if(s_salon_tab == 2) {
            if(hit(salon_mode_core_rect(), x, y)) {
                s_salon_ext_mode = false;
                s_salon_page = 0u;
                s_pack_status_msg[0] = '\0';
                return APP_REDRAW_PAGE;
            }
            if(hit(salon_mode_ext_rect(), x, y)) {
                zpack_manager_init();
                if(zpack_mounted_count() == 0u) {
                    s_salon_tab = 3;
                    snprintf(s_pack_status_msg, sizeof(s_pack_status_msg),
                             "Chưa cài gói mở rộng nào — hãy tải gói bạn thích bên dưới");
                } else {
                    s_salon_ext_mode = true;
                    s_salon_ext_pack = 0u;
                    s_salon_page = 0u;
                    s_pack_status_msg[0] = '\0';
                    (void)zbook_taxonomy_evaluate_packs();
                }
                return APP_REDRAW_PAGE;
            }
            if(!s_salon_ext_mode) {
                for(uint8_t t = 0u; t < ZAWARD_THEME_COUNT; ++t) {
                    if(hit(salon_theme_pill_rect(t), x, y)) {
                        s_salon_theme = t;
                        s_salon_page = 0u;
                        return APP_REDRAW_PAGE;
                    }
                }
                if(hit(salon_prev_btn_rect(), x, y) && s_salon_page > 0u) {
                    --s_salon_page;
                    return APP_REDRAW_PAGE;
                }
                if(hit(salon_next_btn_rect(), x, y) && s_salon_page < 2u) {
                    ++s_salon_page;
                    return APP_REDRAW_PAGE;
                }
                if(s_salon_theme >= ZAWARD_THEME_COUNT) s_salon_theme = 0u;
                if(s_salon_page > 2u) s_salon_page = 0u;
                uint8_t start_slot = (uint8_t)(s_salon_page * 9u);
                uint8_t end_slot = (uint8_t)(start_slot + 9u);
                if(end_slot > ZAWARD_PER_THEME) end_slot = ZAWARD_PER_THEME;
                for(uint8_t s = start_slot; s < end_slot; ++s) {
                    int slot_in_page = (int)(s - start_slot);
                    uint8_t id = (uint8_t)(s_salon_theme * ZAWARD_PER_THEME + s);
                    if(hit(salon_badge_cell_rect(slot_in_page), x, y)) {
                        if(zreading_awards_equip_relic(id)) return APP_REDRAW_PAGE;
                        zaward_pull_result_t cr = {0};
                        if(zreading_awards_craft_badge(id, &cr)) {
                            s_last_pull = cr;
                            s_has_last_pull = true;
                            return APP_REDRAW_PAGE;
                        }
                        return APP_REDRAW_NONE;
                    }
                }
            } else {
                uint32_t np = zpack_mounted_count();
                if(np == 0u) {
                    s_salon_ext_mode = false;
                    return APP_REDRAW_PAGE;
                }
                for(uint32_t pi = 0u; pi < np; ++pi) {
                    if(hit(salon_ext_pack_pill_rect(pi, np), x, y)) {
                        s_salon_ext_pack = (uint8_t)pi;
                        s_salon_page = 0u;
                        s_pack_status_msg[0] = '\0';
                        return APP_REDRAW_PAGE;
                    }
                }
                if(s_salon_ext_pack >= np) s_salon_ext_pack = 0u;
                const zpack_mounted_t *pack = zpack_get_mounted(s_salon_ext_pack);
                if(!pack) return APP_REDRAW_NONE;
                uint32_t max_pages = (uint32_t)((pack->item_count + 8u) / 9u);
                if(max_pages == 0u) max_pages = 1u;
                if(hit(salon_prev_btn_rect(), x, y) && s_salon_page > 0u) {
                    --s_salon_page;
                    return APP_REDRAW_PAGE;
                }
                if(hit(salon_next_btn_rect(), x, y) && (uint32_t)s_salon_page + 1u < max_pages) {
                    ++s_salon_page;
                    return APP_REDRAW_PAGE;
                }
                uint16_t start_slot = (uint16_t)(s_salon_page * 9u);
                uint16_t end_slot = (uint16_t)(start_slot + 9u);
                if(end_slot > pack->item_count) end_slot = pack->item_count;
                for(uint16_t s = start_slot; s < end_slot; ++s) {
                    int slot_in_page = (int)(s - start_slot);
                    if(hit(salon_badge_cell_rect(slot_in_page), x, y)) {
                        const zpack_item_meta_t *it = &pack->items[s];
                        if(zpack_equip_item(pack->pack_id, it->id)) {
                            snprintf(s_pack_status_msg, sizeof(s_pack_status_msg),
                                     "Đã đeo huy hiệu mở rộng: %s", it->name_vi);
                        } else {
                            snprintf(s_pack_status_msg, sizeof(s_pack_status_msg),
                                     "%s: %s", it->name_vi, it->desc_vi);
                        }
                        return APP_REDRAW_PAGE;
                    }
                }
            }
        } else if(s_salon_tab == 3) {
            if(hit(salon_pack_refresh_rect(), x, y)) {
                (void)zpack_fetch_catalog(s_pack_status_msg, sizeof(s_pack_status_msg));
                zpack_rescan();
                (void)zbook_taxonomy_evaluate_packs();
                return APP_REDRAW_PAGE;
            }
            uint32_t nc = zpack_catalog_count();
            for(uint32_t i = 0u; i < nc && i < 6u; ++i) {
                const zpack_catalog_entry_t *ce = zpack_catalog_entry(i);
                if(!ce) continue;
                uint32_t mounted_idx = salon_ext_mounted_index_by_id(ce->pack_id);
                if(mounted_idx != UINT32_MAX) {
                    if(hit(salon_pack_view_rect((int)i), x, y)) {
                        s_salon_tab = 2;
                        s_salon_ext_mode = true;
                        s_salon_ext_pack = (uint8_t)mounted_idx;
                        s_salon_page = 0u;
                        s_pack_status_msg[0] = '\0';
                        (void)zbook_taxonomy_evaluate_packs();
                        return APP_REDRAW_PAGE;
                    }
                    if(hit(salon_pack_del_rect((int)i), x, y)) {
                        (void)zpack_uninstall(ce->pack_id, s_pack_status_msg, sizeof(s_pack_status_msg));
                        return APP_REDRAW_PAGE;
                    }
                } else if(hit(salon_pack_dl_rect((int)i), x, y) || hit(salon_pack_row_rect((int)i), x, y)) {
                    if(zpack_download_pack(ce->pack_id, s_pack_status_msg, sizeof(s_pack_status_msg))) {
                        (void)zbook_taxonomy_evaluate_packs();
                    }
                    return APP_REDRAW_PAGE;
                }
            }
        }
    }else {
        int tab=ui_nav_hit(x,y);if(tab>=0){ui_nav_request(ctx,tab);return APP_REDRAW_NONE;}
        if(hit(telemetry_rank_hit_rect(),x,y)) {
            zaward_state_t ast_chk; zreading_awards_get_state(&ast_chk);
            zpack_manager_init();
            (void)zbook_taxonomy_evaluate_packs();
            s_view=HOME_SALON;
            s_salon_tab=(ast_chk.ink_points >= ZAWARD_PULL_COST) ? 0 : 2;
            s_pack_status_msg[0]='\0';
            s_bag_stage=BAG_SEALED; s_save_error=false; return APP_REDRAW_PAGE;
        }
        if(hit(epigraph_card_rect(),x,y)) {
            if(zquote_daily_trigger_refresh(featured()->title, featured()->author)) {
                return APP_REDRAW_PAGE;
            }
            return APP_REDRAW_NONE;
        }
        if(hit(week_strip_rect(),x,y) || hit(telemetry_goal_hit_rect(),x,y)) {
            refresh_days();s_goal_draft=app_settings_home_goal_minutes();s_view=HOME_GOAL;s_save_error=false;return APP_REDRAW_PAGE;
        }
        if(hit(salon_entry_hit_rect(),x,y)) {
            zpack_manager_init();
            (void)zbook_taxonomy_evaluate_packs();
            s_pack_status_msg[0]='\0';
            s_view=HOME_SALON; s_salon_tab=1; s_bag_stage=BAG_SEALED; s_save_error=false; return APP_REDRAW_PAGE;
        }
        if(hit(pick_all_link_rect(),x,y)) {
            ui_nav_request(ctx,1);return APP_REDRAW_NONE;
        }
        home_book_t *hb=NULL,*pb=NULL,*deck[3]={0};
        pick_home_books(&hb,&pb,deck);
        if(hit(pick_cover_hit_rect(),x,y)) {
            if(pb && pb->path[0] && app_book_request_open_from_home(pb->path)) {
                ui_nav_request(ctx,1);return APP_REDRAW_NONE;
            }
            ctx->request_app=&app_ztruyen; return APP_REDRAW_NONE;
        }
        for(int idx=0;idx<3;++idx) {
            if(hit(deck_card_rect(idx),x,y)) {
                if(deck[idx] && deck[idx]->path[0] && app_book_request_open_from_home(deck[idx]->path)) {
                    ui_nav_request(ctx,1);return APP_REDRAW_NONE;
                }
                ui_nav_request(ctx,1);return APP_REDRAW_NONE;
            }
        }
        if(hit(hero_summary_btn_rect(),x,y)) {
            s_recap_page = 0;
            zrecap_chapter_start(hb ? hb->path : "", hb ? hb->title : "",
                                 (hb && hb->has_progress) ? hb->progress.chapter : 0u,
                                 (hb && hb->has_progress) ? hb->progress.byte_off : 0u,
                                 (hb && hb->has_progress) ? hb->progress.pct : 0u, false);
            s_view = HOME_RECAP;
            return APP_REDRAW_PAGE;
        }
        if(hit(continue_listen_pill_rect(),x,y)) {
            const char *txt=s_excerpt[0]?s_excerpt:(hb&&hb->title[0]?hb->title:"Xin chào zOnhand OS");
            app_tts_player_set_source(hb&&hb->title[0]?hb->title:"zOnhand",txt,true);
            ctx->request_app=&app_tts_player;
            return APP_REDRAW_NONE;
        }
        if(hit(continue_read_btn_rect(),x,y) || hit(continue_card_hit_rect(),x,y)) {
            if(hb && hb->path[0] && app_book_request_open_from_home(hb->path)){
#if KIIKO_BOARD_METALIO47
                (void)metalio_haptic_click();
#endif
                ui_nav_request(ctx,1);return APP_REDRAW_NONE;
            }
            ctx->request_app=&app_ztruyen;
            return APP_REDRAW_NONE;
        }
    }
    if(restore){s_area=control_feedback_area(s_pressed);return APP_REDRAW_AREA;}return APP_REDRAW_NONE;
}
static app_redraw_t on_key(app_ctx_t *ctx,int key) {(void)ctx;(void)key;if(s_view!=HOME_ROOT){s_view=HOME_ROOT;s_press_pending=false;return APP_REDRAW_PAGE;}return APP_REDRAW_NONE;}
static bool no_menu_handle(app_ctx_t *ctx) {(void)ctx;return false;}
static bool main_page_visible(app_ctx_t *ctx) {(void)ctx;return s_view==HOME_ROOT;}
static EpdRect area_hint(app_ctx_t *ctx) {(void)ctx;return s_area;}
static void home_exit(app_ctx_t *ctx){(void)ctx;book_cover_jobs_cancel(s_cover_generation);s_cover_generation=0;}
const app_desc_t app_dashboard={
    .title="Trang chủ Home",.detail="Đọc tiếp & Lịch đọc tháng",.enter_full=false,.owns_keys=true,.menu_handle_enabled=no_menu_handle,
    .main_page_visible=main_page_visible,.persistent_navigation=true,.on_enter=on_enter,.on_exit=home_exit,.on_media_lost=on_media_lost,.on_media_ready=on_media_ready,
    .render=render,.present=present,.on_tick=on_tick,.on_gesture=on_gesture,.on_key=on_key,.area_hint=area_hint,
};
