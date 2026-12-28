// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * cinema_app.c — Native microSD Cinema Player for DJI Goggles 3 (zv902, fw 01.00.1600)
 *
 * 1. tg_ui Theater Browser: scans /Movies, /Cinema, /DCIM/100MEDIA, and SD root for
 *    H.264/HEVC .mp4/.mov/.m4v movies, displaying codec, resolution, duration, and size.
 * 2. Playback Engine: acquires core.display gui_hide lease, decodes via VC8000D hardware
 *    (cinema_vdec.h) zero-copy onto VIDEO0 in 2D Cinema (1920x1080) or hardware 3D SBS
 *    (2560x720 dual-VOP), paced to exact stts PTS timestamps.
 * 3. Joystick controls during playback (gpio_keys + omc_keys):
 *      OK         Pause / Resume
 *      LEFT/RIGHT Seek -/+ 10s (or 30s) snapping to nearest IDR keyframe
 *      UP         Restart from 0:00
 *      BACK       Stop movie and return cleanly to Movie Browser (restores DJI GUI)
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "cinema_scan.h"
#include "cinema_vdec.h"
#include "tg_contract.h"
#include "tg_ui.h"
#include "tgc.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#ifndef TG_HOST
#include <linux/input.h>
#include <sys/ioctl.h>
#endif

static volatile sig_atomic_t g_quit = 0;
static void on_sig(int s) { (void)s; g_quit = 1; }

#ifndef TG_HOST
static uint64_t mono_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)ts.tv_nsec / 1000ULL;
}
#endif

static char g_pool[32][160];
static int g_pi;
static const char *strf(const char *fmt, ...)
{
    char *b = g_pool[g_pi++ & 31];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, 160, fmt, ap);
    va_end(ap);
    return b;
}

typedef struct {
    int stereo_3d;      /* 0 = 2D Cinema, 1 = 3D SBS (Hardware) */
    int seek_sec;       /* 10 or 30 */
    int loop_video;     /* 0 or 1 */
} cinema_cfg_t;

static void cfg_load(cinema_cfg_t *c)
{
    c->stereo_3d = 0;
    c->seek_sec = 10;
    c->loop_video = 0;
    char p[256];
    tgc_path(p, sizeof p, TG_PATH_CONFIG "/cinema_player.conf");
    FILE *fp = fopen(p, "r");
    if (!fp) return;
    char line[128];
    while (fgets(line, sizeof line, fp)) {
        line[strcspn(line, "\r\n")] = 0;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq++ = 0;
        if (!strcmp(line, "display_mode")) c->stereo_3d = strstr(eq, "3D") != NULL;
        else if (!strcmp(line, "seek_step")) c->seek_sec = atoi(eq) >= 25 ? 30 : 10;
        else if (!strcmp(line, "loop_video")) c->loop_video = eq[0] == '1';
    }
    fclose(fp);
}

static void cfg_save(const cinema_cfg_t *c)
{
    char p[256], tmp[264];
    tgc_path(p, sizeof p, TG_PATH_CONFIG "/cinema_player.conf");
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    FILE *fp = fopen(tmp, "w");
    if (!fp) return;
    fprintf(fp, "display_mode=%s\nseek_step=%d s\nloop_video=%d\n",
            c->stereo_3d ? "3D SBS (Hardware)" : "2D Cinema",
            c->seek_sec, c->loop_video ? 1 : 0);
    fclose(fp);
    rename(tmp, p);
}

#ifndef TG_HOST
static int open_evdev(const char *want, const char *fallback)
{
    char path[32], name[64];
    for (int n = 0; n < 10; n++) {
        snprintf(path, sizeof path, "/dev/input/event%d", n);
        int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        if (ioctl(fd, EVIOCGNAME(sizeof name), name) > 0) {
            name[sizeof(name) - 1] = 0;
            if (strcmp(name, want) == 0) return fd;
        }
        close(fd);
    }
    return open(fallback, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
}
#endif

/* Play one movie file natively on VC8000D + VIDEO0. Returns 0 when finished/exited, -1 on error. */
static int play_movie(const cinema_movie_t *mv, const cinema_cfg_t *cfg)
{
    mp4_demux_t d;
    if (mp4_open(&d, mv->path) != 0) return -1;

    uint8_t *au = (uint8_t *)malloc(2u << 20);
    if (!au) { mp4_close(&d); return -1; }

#ifdef TG_HOST
    /* Host dry-run: decode first 5 frames through demuxer to validate end-to-end path */
    int k = 0; uint64_t pts = 0;
    for (uint32_t i = 0; i < d.nsamples && i < 5u; i++) {
        (void)mp4_read_au(&d, i, au, 2u << 20, &k, &pts);
    }
    free(au);
    mp4_close(&d);
    (void)cfg;
    return 0;
#else
    if (cinema_gui_hide_begin() != 0) {
        free(au); mp4_close(&d); return -1;
    }

    cinema_vdec_t vdec;
    if (cinema_vdec_open(&vdec, d.codec, (int)d.width, (int)d.height, cfg->stereo_3d) != 0) {
        cinema_gui_hide_end();
        free(au); mp4_close(&d); return -1;
    }

    struct pollfd pf[2] = {
        { .fd = open_evdev("gpio_keys", "/dev/input/event0"), .events = POLLIN },
        { .fd = open_evdev("omc_keys",  "/dev/input/event3"), .events = POLLIN },
    };
    const nfds_t nfds = (pf[0].fd >= 0 ? 1u : 0u) + (pf[1].fd >= 0 ? 1u : 0u);
    if (pf[0].fd < 0 && pf[1].fd >= 0) { pf[0] = pf[1]; pf[1].fd = -1; }

    uint32_t idx = 0u;
    int paused = 0, exit_now = 0;
    uint64_t origin_us = mono_us();
    uint64_t base_pts = 0ULL;
    const uint64_t start_guard_us = origin_us + 800000ULL;

    while (!g_quit && !exit_now) {
        /* Poll joystick keys */
        if (nfds > 0u && poll(pf, nfds, paused ? 50 : 2) > 0) {
            struct input_event ev;
            for (nfds_t i = 0; i < nfds; i++) {
                if (!(pf[i].revents & POLLIN)) continue;
                while (read(pf[i].fd, &ev, sizeof ev) == (ssize_t)sizeof ev) {
                    if (ev.type != EV_KEY || ev.value != 1) continue;
                    if (ev.code == TG_KEY_BACK_CODE && mono_us() >= start_guard_us) {
                        exit_now = 1;
                    } else if (ev.code == TG_KEY_OK_CODE) {
                        paused = !paused;
                        if (!paused && idx < d.nsamples) {
                            origin_us = mono_us();
                            base_pts = d.sample_pts_us[idx];
                        }
                    } else if (ev.code == TG_KEY_RIGHT_CODE || ev.code == TG_KEY_LEFT_CODE) {
                        const uint64_t cur = idx < d.nsamples ? d.sample_pts_us[idx] : d.duration_us;
                        const uint64_t delta = (uint64_t)cfg->seek_sec * 1000000ULL;
                        uint64_t want = ev.code == TG_KEY_RIGHT_CODE
                            ? (cur + delta < d.duration_us ? cur + delta : d.duration_us)
                            : (cur > delta ? cur - delta : 0ULL);
                        idx = mp4_seek_us(&d, want);
                        origin_us = mono_us();
                        base_pts = d.sample_pts_us[idx];
                    } else if (ev.code == TG_KEY_UP_CODE) {
                        idx = 0u;
                        origin_us = mono_us();
                        base_pts = 0ULL;
                    }
                }
            }
        }
        if (paused || exit_now) continue;

        if (idx >= d.nsamples) {
            if (cfg->loop_video) {
                idx = 0u; origin_us = mono_us(); base_pts = 0ULL;
            } else {
                break;
            }
        }

        int is_key = 0;
        uint64_t pts = 0ULL;
        const int n = mp4_read_au(&d, idx, au, 2u << 20, &is_key, &pts);
        if (n > 0) {
            const uint64_t target = origin_us + (pts >= base_pts ? pts - base_pts : 0ULL);
            const uint64_t now = mono_us();
            if (target > now + 1000ULL) {
                uint64_t wait = target - now;
                if (wait > 100000ULL) wait = 100000ULL;
                usleep((useconds_t)wait);
            }
            (void)cinema_vdec_submit(&vdec, au, n, pts);
        }
        idx++;
    }

    for (nfds_t i = 0; i < nfds; i++) if (pf[i].fd >= 0) close(pf[i].fd);
    cinema_vdec_close(&vdec);
    cinema_gui_hide_end();
    free(au);
    mp4_close(&d);
    return 0;
#endif
}

int main(void)
{
    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);

    cinema_cfg_t cfg;
    cfg_load(&cfg);

    char sd_root[256];
    tgc_path(sd_root, sizeof sd_root, "/mnt/media_rw/sdcard0");

    cinema_library_t lib;
    cinema_scan_library(sd_root, &lib);

    tg_ui *ui = tg_ui_open("cinema_player");
    if (!ui) return 1;
    tg_ui_pointer(ui, 1);
    tg_ui_key_sounds(ui);
    tg_ui_load_palette(ui);

    int tab = 0;      /* 0 = Library, 1 = Settings */
    int focus = 1;
    int sel = 0;
    char note[80] = "";
    int note_fail = 0;

    while (!g_quit) {
        g_pi = 0;
        tg_ui_item items[64];
        int n = 0;

        if (tab == 0) {
            items[n++] = (tg_ui_item){
                .label = "MICROSD CINEMA LIBRARY",
                .kind = TG_ITEM_HEADER,
            };
            if (lib.count == 0) {
                items[n++] = (tg_ui_item){
                    .label = "No H.264 / HEVC movies found on microSD",
                    .detail = "Copy .mp4 or .mov movies into /Movies, /Cinema, or /DCIM/100MEDIA",
                    .value = "Empty",
                    .kind = TG_ITEM_ROW,
                    .icon = TG_ICON_STORAGE,
                };
            } else {
                for (int i = 0; i < lib.count && n < 56; i++) {
                    const cinema_movie_t *m = &lib.items[i];
                    char dur[24], sz[24];
                    cinema_fmt_dur(dur, sizeof dur, m->duration_us);
                    cinema_fmt_size(sz, sizeof sz, m->size_bytes);
                    items[n++] = (tg_ui_item){
                        .label = m->name,
                        .detail = strf("%s · %ux%u · %.0f fps · %s · %s",
                                       m->codec == MP4_CODEC_HEVC ? "HEVC" : "H.264",
                                       m->width, m->height, m->fps, sz, m->folder),
                        .value = strf("%s", dur),
                        .kind = TG_ITEM_ACTION,
                        .icon = TG_ICON_DISPLAY,
                        .tag = m->codec == MP4_CODEC_HEVC ? "H265" : "H264",
                    };
                }
            }
            items[n++] = (tg_ui_item){ .label = "LIBRARY ACTIONS", .kind = TG_ITEM_HEADER };
            items[n++] = (tg_ui_item){
                .label = "Rescan microSD Card",
                .detail = "Checks /Movies, /Cinema, /DCIM/100MEDIA and SD root",
                .value = strf("%d found", lib.count),
                .kind = TG_ITEM_ACTION,
                .icon = TG_ICON_REBOOT,
            };
            items[n++] = (tg_ui_item){
                .label = "Audio Note (Goggles 3 Hardware)",
                .detail = "G3 has no speaker or Bluetooth audio. Use Remote Display / G3 Fusion Cast for BT earbuds.",
                .value = "Video only",
                .kind = TG_ITEM_ROW,
                .icon = TG_ICON_INFO,
            };
        } else {
            items[n++] = (tg_ui_item){ .label = "PLAYBACK SETTINGS", .kind = TG_ITEM_HEADER };
            items[n++] = (tg_ui_item){
                .label = "Display Mode",
                .detail = "2D Cinema (1920x1080) or Hardware 3D SBS (2560x720 dual-VOP)",
                .value = cfg.stereo_3d ? "3D SBS (Hardware)" : "2D Cinema",
                .kind = TG_ITEM_CHOICE,
                .icon = TG_ICON_DISPLAY,
            };
            items[n++] = (tg_ui_item){
                .label = "Seek Step (Left / Right)",
                .detail = "Jumps to nearest IDR keyframe during movie playback",
                .value = cfg.seek_sec == 30 ? "30 s" : "10 s",
                .kind = TG_ITEM_CHOICE,
                .icon = TG_ICON_CLOCK,
            };
            items[n++] = (tg_ui_item){
                .label = "Loop Playback",
                .detail = "Restart movie automatically when it finishes",
                .value = cfg.loop_video ? "1" : "0",
                .kind = TG_ITEM_TOGGLE,
                .icon = TG_ICON_REBOOT,
            };
            items[n++] = (tg_ui_item){ .label = "IN-MOVIE CONTROLS", .kind = TG_ITEM_HEADER };
            items[n++] = (tg_ui_item){
                .label = "OK: Pause/Play · Left/Right: Seek · Up: Restart · Back: Exit",
                .detail = "Decoded natively on Goggles 3 VC8000D hardware onto VIDEO0",
                .kind = TG_ITEM_NOTE,
                .icon = TG_ICON_INFO,
            };
        }

        if (sel >= n) sel = n - 1;
        int valid = tg_ui_move(items, n, sel, 0);
        if (valid >= 0) sel = valid;

        tg_ui_tab tabs[2] = {
            { .label = "Movies",   .icon = TG_ICON_DISPLAY,  .value = lib.count ? strf("%d", lib.count) : NULL },
            { .label = "Settings", .icon = TG_ICON_SETTINGS, .value = cfg.stereo_3d ? "3D" : "2D" },
        };
        tg_ui_screen sc = {
            .tabs = tabs, .ntabs = 2, .tab = tab,
            .focus = focus,
            .head = {
                .title = tab == 0 ? "Cinema Player (microSD)" : "Cinema Settings",
                .status = cfg.stereo_3d ? "3D SBS · VC8000D" : "2D OLED · VC8000D",
                .note = note[0] ? note : NULL,
                .note_failed = note_fail,
            },
            .items = items, .n = n, .sel = sel,
            .hint = focus ? (tab == 0 ? "OK Play   BACK Rail / Exit" : "L/R Change   OK Toggle   BACK Rail")
                          : "UP/DN Tab   OK / RIGHT Open   BACK Exit",
        };
        tg_ui_pane(ui, &sc);
        tg_ui_present(ui);

        int key = tg_ui_key(ui, 1500);
        if (key == TG_UI_EXIT) break;
        if (key == TG_UI_NONE) continue;
        note[0] = 0; note_fail = 0;

        if (key == TG_UI_POINT || key == TG_UI_CLICK) {
            tg_ui_target hit = tg_ui_hit(ui);
            if (hit.zone == TG_UI_TAB && hit.index >= 0 && hit.index < 2) {
                if (tab != hit.index) { tab = hit.index; sel = 0; }
                focus = (key == TG_UI_CLICK) ? 1 : 0;
                continue;
            }
            if (hit.zone == TG_UI_ITEM && hit.index >= 0 && hit.index < n) {
                focus = 1;
                sel = hit.index;
                if (key == TG_UI_POINT) continue;
                key = (hit.part == TG_UI_PREV) ? TG_UI_LEFT : TG_UI_OK;
            } else {
                continue;
            }
        }

        if (!focus) {
            if (key == TG_UI_UP && tab > 0) { tab--; sel = 0; }
            else if (key == TG_UI_DOWN && tab < 1) { tab++; sel = 0; }
            else if (key == TG_UI_OK || key == TG_UI_RIGHT) { focus = 1; sel = 0; }
            else if (key == TG_UI_BACK) break;
            continue;
        }

        if (key == TG_UI_BACK) { focus = 0; continue; }
        if (key == TG_UI_UP || key == TG_UI_DOWN) {
            int nxt = tg_ui_move(items, n, sel, key == TG_UI_DOWN ? 1 : -1);
            if (nxt >= 0) sel = nxt;
            continue;
        }

        if (tab == 0 && key == TG_UI_OK) {
            const int rescan_idx = (lib.count == 0 ? 3 : lib.count + 2);
            if (lib.count > 0 && sel >= 1 && sel <= lib.count) {
                const cinema_movie_t mv = lib.items[sel - 1];
                tg_ui_close(ui);
                int r = play_movie(&mv, &cfg);
                ui = tg_ui_open("cinema_player");
                if (!ui) return 0;
                tg_ui_pointer(ui, 1);
                tg_ui_key_sounds(ui);
                tg_ui_load_palette(ui);
                if (r != 0) { snprintf(note, sizeof note, "Could not open VC8000D for %s", mv.name); note_fail = 1; }
                else { snprintf(note, sizeof note, "Finished: %s", mv.name); }
            } else if (sel == rescan_idx) {
                cinema_scan_library(sd_root, &lib);
                snprintf(note, sizeof note, "Scanned SD: %d movies", lib.count);
            }
        } else if (tab == 1 && (key == TG_UI_OK || key == TG_UI_LEFT || key == TG_UI_RIGHT)) {
            if (sel == 1) { cfg.stereo_3d = !cfg.stereo_3d; cfg_save(&cfg); }
            else if (sel == 2) { cfg.seek_sec = cfg.seek_sec == 10 ? 30 : 10; cfg_save(&cfg); }
            else if (sel == 3) { cfg.loop_video = !cfg.loop_video; cfg_save(&cfg); }
        }
    }

    if (ui) tg_ui_close(ui);
    return 0;
}
