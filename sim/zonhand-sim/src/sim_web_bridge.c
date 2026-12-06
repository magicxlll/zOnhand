#include "sim_web_bridge.h"

#include "cJSON.h"
#include "cst836u.h"
#include "epdiy.h"
#include "metalio_hw.h"
#include "settings.h"
#include "sim_eink.h"
#include "zonhand_audio.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>

enum {
    IPC_MSG_FRAME_GRAY8_ZLIB = 0x01,
    IPC_MSG_AUDIO_PCM16      = 0x02,
    IPC_MSG_STATE_JSON       = 0x03,
};

extern bool app_book_reader_body_visible(void);
extern void sim_hw_inject_volume(int delta);
extern void sim_hw_inject_ai(int event);
extern void sim_hw_inject_power(void);
extern void sim_hw_inject_power_long(void);
extern void sim_net_set_online(bool online);
extern bool sim_net_is_online(void);
extern void sim_display_mark_dirty(void);

static int s_sock = -1;
static pthread_mutex_t s_tx_lock = PTHREAD_MUTEX_INITIALIZER;
static uint8_t *s_zbuf = NULL;
static size_t s_zbuf_cap = 0;

static char s_rx_buf[8192];
static size_t s_rx_len = 0;

static bool s_force_frame = true;
static uint32_t s_last_state_hash = 0;

/* Virtual hardware key hold & injected tap tracking (mirrors sim_main SDL loop) */
static int s_hold_btn = 0; /* 0=none, 1=home, 2=ai, 3=power, 4=vol_up, 5=vol_down, 6=prev, 7=next */
static uint64_t s_hold_start_ms = 0;
static uint64_t s_hold_repeat_ms = 0;
static bool s_hold_fired = false;

static bool s_inj_active = false;
static uint16_t s_inj_x = 0;
static uint16_t s_inj_y = 0;
static int s_inj_ticks = 0;

/* Audio pacing state so Web Audio playback stays 1:1 synced with E-Ink TTS progress */
static uint64_t s_audio_anchor_ms = 0;
static uint64_t s_audio_samples_sent = 0;
static int s_audio_anchor_rate = 0;

static uint64_t now_monotonic_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000ULL);
}

static void write_be16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)((v >> 8) & 0xFFu);
    p[1] = (uint8_t)(v & 0xFFu);
}

static void write_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xFFu);
    p[1] = (uint8_t)((v >> 16) & 0xFFu);
    p[2] = (uint8_t)((v >> 8) & 0xFFu);
    p[3] = (uint8_t)(v & 0xFFu);
}

static bool send_all_locked(const uint8_t *buf, size_t len) {
    if (s_sock < 0) return false;
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(s_sock, buf + sent, len - sent, 0);
        if (n > 0) {
            sent += (size_t)n;
            continue;
        }
        if (n < 0 && (errno == EINTR)) continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            usleep(1000);
            continue;
        }
        return false;
    }
    return true;
}

static bool send_ipc_packet(uint8_t type, const uint8_t *payload, uint32_t len) {
    if (s_sock < 0) return false;
    uint8_t hdr[5];
    hdr[0] = type;
    write_be32(hdr + 1, len);
    pthread_mutex_lock(&s_tx_lock);
    bool ok = send_all_locked(hdr, sizeof(hdr));
    if (ok && len > 0 && payload) {
        ok = send_all_locked(payload, len);
    }
    pthread_mutex_unlock(&s_tx_lock);
    if (!ok) {
        fprintf(stderr, "[WebBridge] IPC write failed, exiting cleanly.\n");
        _exit(0);
    }
    return true;
}

static void web_audio_stream_cb(const int16_t *mono_samples,
                                  size_t frame_count,
                                  int sample_rate_hz,
                                  void *ctx) {
    (void)ctx;
    if (s_sock < 0 || !mono_samples || frame_count == 0 || sample_rate_hz <= 0) return;

    uint64_t now = now_monotonic_ms();
    if (s_audio_anchor_ms == 0 || s_audio_anchor_rate != sample_rate_hz) {
        s_audio_anchor_ms = now;
        s_audio_samples_sent = 0;
        s_audio_anchor_rate = sample_rate_hz;
    } else {
        uint64_t played_ms = (s_audio_samples_sent * 1000ULL) / (uint64_t)sample_rate_hz;
        int64_t ahead_ms = (int64_t)(s_audio_anchor_ms + played_ms) - (int64_t)now;
        if (ahead_ms < -500) {
            /* Long pause/new utterance -> reset pacing anchor */
            s_audio_anchor_ms = now;
            s_audio_samples_sent = 0;
        } else if (ahead_ms > 550) {
            /* Keep ~550ms headroom in Web Audio jitter buffer without outrunning wall clock */
            int64_t wait_ms = ahead_ms - 500;
            while (wait_ms > 0) {
                int64_t step = wait_ms > 20 ? 20 : wait_ms;
                usleep((useconds_t)(step * 1000));
                wait_ms -= step;
            }
        }
    }

    size_t offset = 0;
    uint8_t pkt[4 + 2048 * 2];
    while (offset < frame_count) {
        size_t chunk = frame_count - offset;
        if (chunk > 2048) chunk = 2048;
        write_be32(pkt, (uint32_t)sample_rate_hz);
        memcpy(pkt + 4, mono_samples + offset, chunk * sizeof(int16_t));
        send_ipc_packet(IPC_MSG_AUDIO_PCM16, pkt, (uint32_t)(4 + chunk * sizeof(int16_t)));
        offset += chunk;
        s_audio_samples_sent += chunk;
    }
}

static void schedule_tap(uint16_t x, uint16_t y, int ticks) {
    s_inj_active = true;
    s_inj_x = x;
    s_inj_y = y;
    s_inj_ticks = ticks > 0 ? ticks : 2;
    sim_touch_set(true, x, y);
}

static void trigger_home_short(void) {
    if (app_book_reader_body_visible()) {
        schedule_tap(100, 1600, 45);
    } else {
        schedule_tap(100, 1600, 2);
    }
    sim_display_mark_dirty();
}

static int parse_btn_id(const char *name) {
    if (!name) return 0;
    if (strcmp(name, "home") == 0) return 1;
    if (strcmp(name, "ai") == 0) return 2;
    if (strcmp(name, "power") == 0) return 3;
    if (strcmp(name, "vol_up") == 0) return 4;
    if (strcmp(name, "vol_down") == 0) return 5;
    if (strcmp(name, "prev") == 0) return 6;
    if (strcmp(name, "next") == 0) return 7;
    if (strcmp(name, "ai_long") == 0) return 8;
    if (strcmp(name, "power_long") == 0) return 9;
    return 0;
}

static void handle_key_cmd(const cJSON *root) {
    const cJSON *j_btn = cJSON_GetObjectItemCaseSensitive(root, "btn");
    const cJSON *j_down = cJSON_GetObjectItemCaseSensitive(root, "down");
    if (!cJSON_IsString(j_btn) || !j_btn->valuestring) return;

    int btn = parse_btn_id(j_btn->valuestring);
    if (btn == 0) return;

    /* One-shot shortcuts (no explicit down state) */
    if (!cJSON_IsBool(j_down)) {
        switch (btn) {
            case 1: trigger_home_short(); break;
            case 2: sim_hw_inject_ai(METALIO_AI_SHORT); break;
            case 3: sim_hw_inject_power(); break;
            case 4: sim_hw_inject_volume(1); break;
            case 5: sim_hw_inject_volume(-1); break;
            case 6:
                sim_hw_inject_volume(-1);
                schedule_tap(200, 1600, 2);
                break;
            case 7:
                sim_hw_inject_volume(1);
                schedule_tap(300, 1600, 2);
                break;
            case 8: sim_hw_inject_ai(METALIO_AI_LONG); break;
            case 9: sim_hw_inject_power_long(); break;
            default: break;
        }
        sim_display_mark_dirty();
        return;
    }

    bool down = cJSON_IsTrue(j_down);
    if (down) {
        s_hold_btn = btn;
        s_hold_start_ms = now_monotonic_ms();
        s_hold_repeat_ms = 0;
        s_hold_fired = false;
        if (btn == 1) {
            sim_touch_set(true, 100, 1600);
        } else if (btn == 6) {
            sim_hw_inject_volume(-1);
            sim_touch_set(true, 200, 1600);
        } else if (btn == 7) {
            sim_hw_inject_volume(1);
            sim_touch_set(true, 300, 1600);
        } else if (btn == 4) {
            sim_hw_inject_volume(1);
        } else if (btn == 5) {
            sim_hw_inject_volume(-1);
        } else if (btn == 8) {
            s_hold_btn = 0;
            sim_hw_inject_ai(METALIO_AI_LONG);
        } else if (btn == 9) {
            s_hold_btn = 0;
            sim_hw_inject_power_long();
        }
        sim_display_mark_dirty();
    } else {
        bool was_fired = s_hold_fired;
        s_hold_btn = 0;
        if (btn == 1) {
            sim_touch_set(false, 100, 1600);
            if (!was_fired) {
                trigger_home_short();
            }
        } else if (btn == 6) {
            sim_touch_set(false, 200, 1600);
        } else if (btn == 7) {
            sim_touch_set(false, 300, 1600);
        } else if (btn == 2 && !was_fired) {
            sim_hw_inject_ai(METALIO_AI_SHORT);
        } else if (btn == 3 && !was_fired) {
            sim_hw_inject_power();
        }
        sim_display_mark_dirty();
    }
}

static void handle_json_line(const char *line) {
    if (!line || !line[0]) return;
    cJSON *root = cJSON_Parse(line);
    if (!root) return;

    const cJSON *j_type = cJSON_GetObjectItemCaseSensitive(root, "t");
    const char *type = (cJSON_IsString(j_type) && j_type->valuestring) ? j_type->valuestring : "";

    if (strcmp(type, "touch") == 0) {
        bool down = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "down"));
        const cJSON *jx = cJSON_GetObjectItemCaseSensitive(root, "x");
        const cJSON *jy = cJSON_GetObjectItemCaseSensitive(root, "y");
        int w = epd_rotated_display_width();
        int h = epd_rotated_display_height();
        int x = cJSON_IsNumber(jx) ? jx->valueint : 0;
        int y = cJSON_IsNumber(jy) ? jy->valueint : 0;
        if (x < 0) x = 0; else if (x >= w) x = w - 1;
        if (y < 0) y = 0; else if (y >= h) y = h - 1;
        s_inj_active = false;
        sim_touch_set(down, (uint16_t)x, (uint16_t)y);
    } else if (strcmp(type, "key") == 0) {
        handle_key_cmd(root);
    } else if (strcmp(type, "wifi") == 0) {
        bool online = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "online"));
        sim_net_set_online(online);
        sim_display_mark_dirty();
        sim_web_bridge_push_state(true);
    } else if (strcmp(type, "frontlight") == 0) {
        const cJSON *jtog = cJSON_GetObjectItemCaseSensitive(root, "toggle");
        const cJSON *jb = cJSON_GetObjectItemCaseSensitive(root, "brightness");
        const cJSON *jw = cJSON_GetObjectItemCaseSensitive(root, "warmth");
        if (cJSON_IsTrue(jtog)) {
            metalio_frontlight_toggle();
        } else if (cJSON_IsNumber(jb) || cJSON_IsNumber(jw)) {
            unsigned b = cJSON_IsNumber(jb) ? (unsigned)jb->valueint : metalio_brightness();
            unsigned w = cJSON_IsNumber(jw) ? (unsigned)jw->valueint : metalio_warmth();
            metalio_frontlight(b, w);
        }
        sim_display_mark_dirty();
        sim_web_bridge_push_state(true);
    } else if (strcmp(type, "eink") == 0) {
        const cJSON *jg = cJSON_GetObjectItemCaseSensitive(root, "ghosting");
        const cJSON *jw = cJSON_GetObjectItemCaseSensitive(root, "waveform");
        const cJSON *js = cJSON_GetObjectItemCaseSensitive(root, "sharpness");
        if (cJSON_IsBool(jg)) sim_eink_ghosting_set(cJSON_IsTrue(jg));
        if (cJSON_IsBool(jw)) sim_eink_waveform_flash_set(cJSON_IsTrue(jw));
        if (cJSON_IsBool(js)) sim_eink_sharpness_set(cJSON_IsTrue(js));
        sim_display_mark_dirty();
        sim_web_bridge_push_state(true);
    } else if (strcmp(type, "rotate") == 0) {
        enum EpdRotation cur = epd_get_rotation();
        enum EpdRotation next = (cur == EPD_ROT_PORTRAIT) ? EPD_ROT_LANDSCAPE :
                               (cur == EPD_ROT_LANDSCAPE) ? EPD_ROT_INVERTED_PORTRAIT :
                               (cur == EPD_ROT_INVERTED_PORTRAIT) ? EPD_ROT_INVERTED_LANDSCAPE :
                               EPD_ROT_PORTRAIT;
        epd_set_rotation(next);
        app_settings_set_book_vertical(!app_settings_book_vertical());
        s_force_frame = true;
        sim_display_mark_dirty();
        sim_web_bridge_push_state(true);
    } else if (strcmp(type, "refresh") == 0 || strcmp(type, "file_added") == 0) {
        s_force_frame = true;
        sim_display_mark_dirty();
        sim_web_bridge_push_state(true);
    }

    cJSON_Delete(root);
}

static void process_hold_and_injected(void) {
    if (s_hold_btn != 0) {
        uint64_t elapsed = now_monotonic_ms() - s_hold_start_ms;
        if (s_hold_btn == 1) {
            sim_touch_set(true, 100, 1600);
            if (elapsed >= 800 && !s_hold_fired) {
                s_hold_fired = true;
                sim_display_mark_dirty();
            }
        } else if (s_hold_btn == 2) {
            if (elapsed >= 800 && !s_hold_fired) {
                s_hold_fired = true;
                sim_hw_inject_ai(METALIO_AI_LONG);
                sim_display_mark_dirty();
            }
        } else if (s_hold_btn == 3) {
            if (elapsed >= 1500 && !s_hold_fired) {
                s_hold_fired = true;
                sim_hw_inject_power_long();
                sim_display_mark_dirty();
            }
        } else if (s_hold_btn == 4 || s_hold_btn == 5) {
            if (elapsed > 400 && (elapsed - s_hold_repeat_ms >= 220)) {
                s_hold_repeat_ms = elapsed;
                sim_hw_inject_volume(s_hold_btn == 4 ? 1 : -1);
                sim_display_mark_dirty();
            }
        }
    }

    if (s_inj_active) {
        if (s_inj_ticks > 0) {
            s_inj_ticks--;
            sim_touch_set(true, s_inj_x, s_inj_y);
        } else {
            sim_touch_set(false, s_inj_x, s_inj_y);
            s_inj_active = false;
        }
    }
}

bool sim_web_bridge_init(int port) {
    if (port <= 0) return false;
    signal(SIGPIPE, SIG_IGN);

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("[WebBridge] socket");
        return false;
    }

    int one = 1;
    (void)setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        perror("[WebBridge] connect");
        close(fd);
        return false;
    }

    int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0) {
        (void)fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }

    s_sock = fd;
    s_force_frame = true;
    zonhand_sim_audio_set_stream_cb(web_audio_stream_cb, NULL);
    printf("[WebBridge] Connected IPC to 127.0.0.1:%d\n", port);
    sim_web_bridge_push_state(true);
    return true;
}

void sim_web_bridge_poll(void) {
    if (s_sock < 0) return;

    while (1) {
        if (s_rx_len >= sizeof(s_rx_buf) - 1) {
            s_rx_len = 0;
        }
        ssize_t n = recv(s_sock, s_rx_buf + s_rx_len, sizeof(s_rx_buf) - 1 - s_rx_len, 0);
        if (n > 0) {
            s_rx_len += (size_t)n;
            s_rx_buf[s_rx_len] = '\0';
            char *start = s_rx_buf;
            char *nl = NULL;
            while ((nl = strchr(start, '\n')) != NULL) {
                *nl = '\0';
                handle_json_line(start);
                start = nl + 1;
            }
            size_t rem = s_rx_len - (size_t)(start - s_rx_buf);
            if (rem > 0 && start != s_rx_buf) {
                memmove(s_rx_buf, start, rem);
            }
            s_rx_len = rem;
            s_rx_buf[s_rx_len] = '\0';
            continue;
        }
        if (n == 0) {
            printf("[WebBridge] IPC server closed, exiting cleanly.\n");
            _exit(0);
        }
        if (errno == EINTR) continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK) break;
        fprintf(stderr, "[WebBridge] recv error=%d, exiting.\n", errno);
        _exit(0);
    }

    process_hold_and_injected();
}

void sim_web_bridge_push_frame(const uint8_t *gray, int width, int height) {
    if (s_sock < 0 || !gray || width <= 0 || height <= 0) return;

    size_t raw_len = (size_t)width * (size_t)height;
    uLongf comp_cap = compressBound((uLong)raw_len);
    size_t total_cap = 12 + (size_t)comp_cap;
    if (total_cap > s_zbuf_cap) {
        uint8_t *nb = (uint8_t *)realloc(s_zbuf, total_cap);
        if (!nb) return;
        s_zbuf = nb;
        s_zbuf_cap = total_cap;
    }

    uLongf comp_len = comp_cap;
    if (compress2(s_zbuf + 12, &comp_len, gray, (uLong)raw_len, Z_BEST_SPEED) != Z_OK) {
        return;
    }

    write_be16(s_zbuf + 0, (uint16_t)width);
    write_be16(s_zbuf + 2, (uint16_t)height);
    s_zbuf[4] = (uint8_t)epd_get_rotation();
    s_zbuf[5] = metalio_frontlight_enabled() ? 1 : 0;
    s_zbuf[6] = (uint8_t)metalio_brightness();
    s_zbuf[7] = (uint8_t)metalio_warmth();
    s_zbuf[8] = sim_net_is_online() ? 1 : 0;
    s_zbuf[9] = sim_eink_ghosting_is_enabled() ? 1 : 0;
    s_zbuf[10] = sim_eink_sharpness_is_enabled() ? 1 : 0;
    s_zbuf[11] = sim_eink_waveform_flash_is_enabled() ? 1 : 0;

    send_ipc_packet(IPC_MSG_FRAME_GRAY8_ZLIB, s_zbuf, (uint32_t)(12 + comp_len));
    sim_web_bridge_push_state(false);
}

void sim_web_bridge_push_state(bool force) {
    if (s_sock < 0) return;

    int w = epd_rotated_display_width();
    int h = epd_rotated_display_height();
    int rot = (int)epd_get_rotation();
    bool fl_on = metalio_frontlight_enabled();
    unsigned fl_b = metalio_brightness();
    unsigned fl_w = metalio_warmth();
    bool wifi = sim_net_is_online();
    bool ghost = sim_eink_ghosting_is_enabled();
    bool wave = sim_eink_waveform_flash_is_enabled();
    bool sharp = sim_eink_sharpness_is_enabled();
    bool in_reader = app_book_reader_body_visible();

    uint32_t hash = ((uint32_t)w << 20) ^ ((uint32_t)h << 8) ^
                    ((uint32_t)rot << 6) ^ (fl_on ? 1u : 0u) ^
                    ((uint32_t)fl_b << 12) ^ ((uint32_t)fl_w << 24) ^
                    (wifi ? 2u : 0u) ^ (ghost ? 4u : 0u) ^
                    (wave ? 8u : 0u) ^ (sharp ? 16u : 0u) ^
                    (in_reader ? 32u : 0u);
    if (!force && hash == s_last_state_hash) return;
    s_last_state_hash = hash;

    char json[512];
    int n = snprintf(
        json, sizeof(json),
        "{\"w\":%d,\"h\":%d,\"rotation\":%d,"
        "\"frontlight\":{\"enabled\":%s,\"brightness\":%u,\"warmth\":%u},"
        "\"wifiOnline\":%s,\"ghosting\":%s,\"waveform\":%s,\"sharpness\":%s,"
        "\"inReader\":%s,\"version\":\"2.0.0-zn\",\"debugBuild\":\"zOnhand v0.0.10\"}",
        w, h, rot,
        fl_on ? "true" : "false", fl_b, fl_w,
        wifi ? "true" : "false",
        ghost ? "true" : "false",
        wave ? "true" : "false",
        sharp ? "true" : "false",
        in_reader ? "true" : "false");
    if (n > 0 && (size_t)n < sizeof(json)) {
        send_ipc_packet(IPC_MSG_STATE_JSON, (const uint8_t *)json, (uint32_t)n);
    }
}

bool sim_web_bridge_take_force_frame(void) {
    bool v = s_force_frame;
    s_force_frame = false;
    return v;
}

void sim_web_bridge_shutdown(void) {
    zonhand_sim_audio_set_stream_cb(NULL, NULL);
    if (s_sock >= 0) {
        close(s_sock);
        s_sock = -1;
    }
    free(s_zbuf);
    s_zbuf = NULL;
    s_zbuf_cap = 0;
}
