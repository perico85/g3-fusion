// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * music_daemon.c — Background audio playback engine, Bluetooth Headphones (kb_headphones)
 *                  & USB-C ALSA streamer, AVRCP Osmo Action 6 trigger, and lossless
 *                  DJI O4 DVR MP4 soundtrack muxer.
 *
 * Usage:
 *   music_daemon start [--watch-pid <pid>]
 *   music_daemon stop
 *   music_daemon --run [--watch-pid <pid>]
 *   music_daemon play <index> | toggle-play | next | prev | stop-play | vol <0..100> | rescan | reload | osmo-rec | status
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "tg_contract.h"
#include "tg_popup.h"
#include "tg_status.h"
#include "tg_ui.h"
#include "tgc.h"
#include "../osmo_action/osmo_logic.h"

#define MINIMP3_IMPLEMENTATION
#include "kb_sound.h"
#include "music_logic.h"
#include "mp4_muxer.h"
#include "audio_decode.h"

#define TOAST_W 520
#define TOAST_H 82
#define TOAST_MS 2400

static volatile sig_atomic_t g_quit;
static void on_sig(int sig) { (void)sig; g_quit = 1; }

static char g_run_root[256];
static char g_run_dir[256];
static char g_data_dir[256];
static char g_cfg_file[256];
static char g_ctl_sock[300];
static char g_lock_path[300];
static char g_state_path[300];
static char g_daemon_state[300];
static char g_home_status[300];
static char g_kb_run_dir[300];
static char g_self_lines[64];

static pthread_mutex_t g_mux_mu = PTHREAD_MUTEX_INITIALIZER;
static volatile int g_muxing;
static char g_last_mux[96];

static pthread_mutex_t g_toast_mu = PTHREAD_MUTEX_INITIALIZER;
static int  g_toast_pending;
static char g_toast_title[64];
static char g_toast_sub[96];
static uint32_t g_toast_dot = TG_UI_DOT_BLUE;

static volatile int g_osmo_busy;

static int64_t mono_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)ts.tv_nsec / 1000000LL;
}

static void init_paths(void)
{
    const char *mod  = getenv("TG_MOD_ID");
    const char *root = getenv("TG_RUN_ROOT");
    const char *rdir = getenv("TG_RUN_DIR");
    const char *ddir = getenv("TG_DATA_DIR");
    const char *cfg  = getenv("TG_CONFIG_FILE");

    snprintf(g_run_root, sizeof g_run_root, "%s", root && *root ? root : TG_PATH_RUN);
    if (rdir && *rdir && (!mod || !*mod || !strcmp(mod, "music_player")))
        snprintf(g_run_dir, sizeof g_run_dir, "%s", rdir);
    else
        snprintf(g_run_dir, sizeof g_run_dir, "%s/music_player", g_run_root);

    if (ddir && *ddir && (!mod || !*mod || !strcmp(mod, "music_player")))
        snprintf(g_data_dir, sizeof g_data_dir, "%s", ddir);
    else
        snprintf(g_data_dir, sizeof g_data_dir, "%s/music_player", TG_PATH_DATA);

    mp_resolve_config_path(mod, cfg, TG_PATH_CONFIG, g_cfg_file, sizeof g_cfg_file);
    mkdir(g_run_dir, 0771);
    mkdir(g_data_dir, 0771);

    snprintf(g_ctl_sock, sizeof g_ctl_sock, "%s/%s", g_run_dir, MP_CTL_SOCK_NAME);
    snprintf(g_lock_path, sizeof g_lock_path, "%s/%s", g_run_dir, MP_LOCK_FILE_NAME);
    snprintf(g_state_path, sizeof g_state_path, "%s/%s", g_run_dir, MP_STATE_FILE_NAME);
    snprintf(g_daemon_state, sizeof g_daemon_state, "%s/daemon.state", g_run_dir);
    snprintf(g_home_status, sizeof g_home_status, "%s/%s", g_run_dir, TG_HOME_STATUS);
    snprintf(g_kb_run_dir, sizeof g_kb_run_dir, "%s/kb_headphones", g_run_root);
}

/* ---- Non-blocking Theme-Aware OLED Toast Publisher ------------------------ */

static void queue_toast(const char *title, const char *sub, uint32_t dot)
{
    pthread_mutex_lock(&g_toast_mu);
    snprintf(g_toast_title, sizeof g_toast_title, "%s", title ? title : "");
    snprintf(g_toast_sub, sizeof g_toast_sub, "%s", sub ? sub : "");
    g_toast_dot = dot;
    g_toast_pending = 1;
    pthread_mutex_unlock(&g_toast_mu);
}

typedef struct {
    int lock_fd;
    tg_popup_hdr *map;
    size_t map_len;
    char ovl_path[300];
    char lock_path[300];
} mp_overlay;

static void mp_ovl_init(mp_overlay *o)
{
    memset(o, 0, sizeof *o);
    o->lock_fd = -1;
    snprintf(o->ovl_path, sizeof o->ovl_path, "%s/%s", g_run_root, TG_FILE_OVERLAY);
    snprintf(o->lock_path, sizeof o->lock_path, "%s/%s", g_run_root, TG_FILE_OVERLAY_LOCK);
}

static void mp_ovl_release(mp_overlay *o)
{
    if (o->lock_fd >= 0) unlink(o->ovl_path);
    if (o->map) { munmap(o->map, o->map_len); o->map = NULL; o->map_len = 0; }
    if (o->lock_fd >= 0) { close(o->lock_fd); o->lock_fd = -1; }
}

static int mp_ovl_publish(mp_overlay *o, const uint32_t *canvas, int x, int y, int w, int h)
{
    if (o->lock_fd < 0) {
        int fd = open(o->lock_path, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
        if (fd < 0) return -1;
        if (flock(fd, LOCK_EX | LOCK_NB) < 0) { close(fd); return -1; }
        o->lock_fd = fd;
    }
    tg_popup_hdr *m = o->map;
    if (m && m->x == x && m->y == y && m->w == w && m->h == h)
        return tg_popup_write_card(m, canvas, TG_UI_W, 0);

    char tmp[320];
    snprintf(tmp, sizeof tmp, "%s.mp.new", o->ovl_path);
    size_t len = sizeof(tg_popup_hdr) + (size_t)w * (size_t)h * 4u;
    int fd = open(tmp, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return -1;
    m = posix_fallocate(fd, 0, (off_t)len) == 0
        ? (tg_popup_hdr *)mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0)
        : MAP_FAILED;
    close(fd);
    if (m == MAP_FAILED) { unlink(tmp); return -1; }
    *m = (tg_popup_hdr){ .magic = TG_POPUP_MAGIC, .x = x, .y = y, .w = w, .h = h };
    tg_popup_write_card(m, canvas, TG_UI_W, 0);
    if (rename(tmp, o->ovl_path) < 0) { munmap(m, len); unlink(tmp); return -1; }
    if (o->map) munmap(o->map, o->map_len);
    o->map = m; o->map_len = len;
    return 1;
}

static void draw_toast_card(tg_ui *ui, const char *title, const char *sub, uint32_t dot)
{
    tg_ui_load_palette(ui);
    uint32_t *px = tg_ui_pixels(ui);
    for (int y = 0; y < TOAST_H; y++) memset(px + (size_t)y * TG_UI_W, 0, (size_t)TOAST_W * 4u);
    uint32_t c_card  = (tg_ui_color(ui, TG_PAL_CARD) & 0x00ffffffu) | 0xE8000000u;
    uint32_t c_edge  = (tg_ui_color(ui, TG_PAL_CARD_EDGE) & 0x00ffffffu) | 0xF0000000u;
    uint32_t c_text  = tg_ui_color(ui, TG_PAL_TEXT);
    uint32_t c_muted = tg_ui_color(ui, TG_PAL_MUTED);
    tg_ui_rect(ui, 0, 0, TOAST_W, TOAST_H, 20, c_card);
    tg_ui_outline(ui, 0, 0, TOAST_W, TOAST_H, 20, 2, c_edge);
    tg_ui_rect(ui, 22, (TOAST_H - 18) / 2, 18, 18, 9, dot);
    tg_ui_text(ui, TG_FONT_STRONG, 54, 14, title, c_text);
    if (sub && *sub) tg_ui_text(ui, TG_FONT_SMALL, 54, 46, sub, c_muted);
}

static void *toast_worker(void *arg)
{
    (void)arg;
    tg_ui *ui = tg_ui_open_canvas("music_toast");
    mp_overlay ovl;
    mp_ovl_init(&ovl);
    int64_t hide_at = 0;

    while (!g_quit) {
        char title[64] = "", sub[96] = "";
        uint32_t dot = TG_UI_DOT_BLUE;
        int show = 0;
        pthread_mutex_lock(&g_toast_mu);
        if (g_toast_pending) {
            snprintf(title, sizeof title, "%s", g_toast_title);
            snprintf(sub, sizeof sub, "%s", g_toast_sub);
            dot = g_toast_dot;
            g_toast_pending = 0;
            show = 1;
        }
        pthread_mutex_unlock(&g_toast_mu);

        if (show && ui) {
            draw_toast_card(ui, title, sub, dot);
            int x = (TG_SCREEN_W - TOAST_W) / 2;
            int y = 44;
            if (mp_ovl_publish(&ovl, tg_ui_pixels(ui), x, y, TOAST_W, TOAST_H) >= 0)
                hide_at = mono_ms() + TOAST_MS;
        }
        if (hide_at > 0 && mono_ms() >= hide_at) {
            mp_ovl_release(&ovl);
            hide_at = 0;
        }
        usleep(100000);
    }
    mp_ovl_release(&ovl);
    if (ui) tg_ui_close(ui);
    return NULL;
}

/* ---- Isolated Helpers: Connect kb_headphones & Trigger Osmo Action 6 ------ */

static void spawn_kb_connect(void)
{
    const char *cur = getenv("TG_CURRENT_DIR");
    char bin[320], devs[320];
    snprintf(bin, sizeof bin, "%s/mods/kb_headphones/bin/headphones",
             cur && *cur ? cur : TG_PATH_CURRENT);
    snprintf(devs, sizeof devs, "%s/kb_headphones/devices", TG_PATH_DATA);
    if (access(bin, X_OK) != 0 || access(devs, F_OK) != 0) return;

    pid_t pid = fork();
    if (pid == 0) {
        if (fork() != 0) _exit(0);
        setsid();
        int nul = open("/dev/null", O_RDWR);
        if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); }
        for (int fd = 3; fd < 1024; fd++) close(fd);
        char kcfg[300], krun[300], kdata[300];
        snprintf(kcfg, sizeof kcfg, "%s/kb_headphones.conf", TG_PATH_CONFIG);
        snprintf(krun, sizeof krun, "%s/kb_headphones", g_run_root);
        snprintf(kdata, sizeof kdata, "%s/kb_headphones", TG_PATH_DATA);
        mkdir(krun, 0771);
        setenv("TG_MOD_ID", "kb_headphones", 1);
        setenv("TG_CONFIG_FILE", kcfg, 1);
        setenv("TG_RUN_DIR", krun, 1);
        setenv("TG_DATA_DIR", kdata, 1);
        setenv("TG_RUN_ROOT", g_run_root, 1);
        execl(bin, "headphones", "connect", (char *)NULL);
        _exit(127);
    }
    if (pid > 0) waitpid(pid, NULL, 0);
}

static void *osmo_toggle_worker(void *arg)
{
    int show_toast = (int)(intptr_t)arg;
    const char *cur = getenv("TG_CURRENT_DIR");
    char cli[320];
    snprintf(cli, sizeof cli, "%s/mods/osmo_action/bin/osmo_action_cli",
             cur && *cur ? cur : TG_PATH_CURRENT);
    if (access(cli, X_OK) != 0) {
        if (show_toast) queue_toast("OSMO ACTION 6", "Osmo BLE mod not installed", TG_UI_DOT_AMBER);
        __atomic_store_n(&g_osmo_busy, 0, __ATOMIC_RELEASE);
        return NULL;
    }
    if (show_toast) queue_toast("OSMO ACTION 6", "Sending BLE REC toggle...", TG_UI_DOT_BLUE);

    int pfd[2];
    if (pipe(pfd) < 0) {
        __atomic_store_n(&g_osmo_busy, 0, __ATOMIC_RELEASE);
        return NULL;
    }
    pid_t pid = fork();
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        dup2(pfd[1], STDERR_FILENO);
        close(pfd[1]);
        char ocfg[300], orun[300];
        const char *slash = strrchr(g_cfg_file, '/');
        if (slash && slash > g_cfg_file)
            snprintf(ocfg, sizeof ocfg, "%.*s/osmo_action.conf", (int)(slash - g_cfg_file), g_cfg_file);
        else
            snprintf(ocfg, sizeof ocfg, "%s/osmo_action.conf", TG_PATH_CONFIG);
        snprintf(orun, sizeof orun, "%s/osmo_action", g_run_root);
        setenv("TG_MOD_ID", "osmo_action", 1);
        setenv("TG_CONFIG_FILE", ocfg, 1);
        setenv("TG_RUN_DIR", orun, 1);
        execl(cli, "osmo_action_cli", "toggle", (char *)NULL);
        _exit(127);
    }
    close(pfd[1]);
    char out[512];
    size_t pos = 0;
    int64_t end = mono_ms() + 14000;
    while (pos + 1 < sizeof out && mono_ms() < end) {
        struct pollfd p = { pfd[0], POLLIN, 0 };
        if (poll(&p, 1, 200) <= 0) continue;
        ssize_t r = read(pfd[0], out + pos, sizeof out - 1 - pos);
        if (r <= 0) break;
        pos += (size_t)r;
    }
    out[pos] = '\0';
    close(pfd[0]);
    int st = 0;
    if (waitpid(pid, &st, WNOHANG) == 0) { kill(pid, SIGKILL); waitpid(pid, &st, 0); }

    osmo_cli_res_t res;
    osmo_parse_cli_output(out, &res);
    if (show_toast) {
        if (res.ok) {
            char sub[96];
            if (res.battery_pct >= 0)
                snprintf(sub, sizeof sub, "%s · Battery %d%%", res.recording == 1 ? "Recording started" : "Recording stopped", res.battery_pct);
            else
                snprintf(sub, sizeof sub, "%s", res.recording == 1 ? "Recording started" : "Recording stopped");
            queue_toast(res.recording == 1 ? "OSMO ACTION 6 REC" : "OSMO STOPPED",
                        sub, res.recording == 1 ? TG_UI_DOT_RED : TG_UI_DOT_GREEN);
        } else {
            queue_toast("OSMO ACTION 6", res.detail[0] ? res.detail : "BLE command failed", TG_UI_DOT_AMBER);
        }
    }
    __atomic_store_n(&g_osmo_busy, 0, __ATOMIC_RELEASE);
    return NULL;
}

static void trigger_osmo_async(int show_toast)
{
    if (__atomic_exchange_n(&g_osmo_busy, 1, __ATOMIC_ACQ_REL)) return;
    pthread_t th;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&th, &attr, osmo_toggle_worker, (void *)(intptr_t)show_toast) != 0)
        __atomic_store_n(&g_osmo_busy, 0, __ATOMIC_RELEASE);
    pthread_attr_destroy(&attr);
}

/* ---- Background O4 DVR Soundtrack Muxer Thread ---------------------------- */

typedef struct {
    time_t   rec_start_wall;
    uint64_t rec_dur_ms;
    uint64_t start_offset_ms;
    int      track_fmt;
    int      file_mode;
    int      show_toast;
    char     track_path[MP_PATH_MAX];
    char     track_title[MP_TITLE_MAX];
} mux_job_t;

static void *dvr_mux_worker(void *arg)
{
    mux_job_t *job = (mux_job_t *)arg;
    setpriority(PRIO_PROCESS, 0, 15);
    __atomic_store_n(&g_muxing, 1, __ATOMIC_RELEASE);

    /* Wait for DJI RecordManager to flush and finalize the .MP4/.MOV file on microSD */
    char video_path[MP_PATH_MAX] = "";
    for (int attempt = 0; attempt < 12 && !g_quit; attempt++) {
        usleep(500000);
        if (mp_find_newest_dvr(TG_PATH_SDCARD_DCIM, job->rec_start_wall - 4, video_path, sizeof video_path)) {
            struct stat st1, st2;
            if (stat(video_path, &st1) == 0 && st1.st_size > 16384) {
                usleep(500000);
                if (stat(video_path, &st2) == 0 && st2.st_size == st1.st_size) {
                    /* If fpvOS is active, give rec_times.c 1.2 s to finish patching MOV timestamps */
                    char flock_p[300];
                    snprintf(flock_p, sizeof flock_p, "%s/fpvos/view.lock", g_run_root);
                    if (access(flock_p, F_OK) == 0) usleep(1200000);
                    break;
                }
            }
        }
        video_path[0] = '\0';
    }

    if (!video_path[0]) {
        tgc_log('W', "music_player", "DVR mux skipped: no finished video found in %s", TG_PATH_SDCARD_DCIM);
        __atomic_store_n(&g_muxing, 0, __ATOMIC_RELEASE);
        free(job);
        return NULL;
    }

    char out_path[MP_PATH_MAX];
    int rc = -1;
    if (job->track_fmt == MP_FMT_WAV) {
        mp_build_dvr_out_path(video_path, ".WAV", out_path, sizeof out_path);
        rc = mp4_write_synced_wav(job->track_path, out_path, job->start_offset_ms,
                                  job->rec_dur_ms > 500 ? job->rec_dur_ms : 5000);
    } else {
        if (job->file_mode == MP_DVR_REPLACE) {
            snprintf(out_path, sizeof out_path, "%s", video_path);
        } else {
            const char *dot = strrchr(video_path, '.');
            const char *ext = (dot && !strcasecmp(dot, ".mov")) ? "_MUSIC.MOV" : "_MUSIC.MP4";
            mp_build_dvr_out_path(video_path, ext, out_path, sizeof out_path);
        }
        rc = mp4_mux_audio(video_path, job->track_path, out_path, job->start_offset_ms);
    }

    const char *base = strrchr(out_path, '/');
    base = base ? base + 1 : out_path;
    if (rc == 0) {
        pthread_mutex_lock(&g_mux_mu);
        snprintf(g_last_mux, sizeof g_last_mux, "%s", base);
        pthread_mutex_unlock(&g_mux_mu);
        tgc_log('I', "music_player", "DVR soundtrack muxed: %s (+%s @ %llu ms)",
                base, job->track_title, (unsigned long long)job->start_offset_ms);
        if (job->show_toast)
            queue_toast("DVR SOUNDTRACK SAVED", base, TG_UI_DOT_GREEN);
    } else {
        tgc_log('W', "music_player", "DVR soundtrack mux failed (%d) for %s", rc, video_path);
        if (job->show_toast)
            queue_toast("DVR MUX FAILED", base, TG_UI_DOT_AMBER);
    }

    __atomic_store_n(&g_muxing, 0, __ATOMIC_RELEASE);
    free(job);
    return NULL;
}

/* ---- Playlist Scan & State Publishing ------------------------------------- */

static void rescan_library(const mp_config *cfg, mp_playlist *pl)
{
    char local_music[MP_PATH_MAX];
    snprintf(local_music, sizeof local_music, "%s/music", g_data_dir);
    const char *dirs[5] = {
        TG_PATH_SDCARD_ROOT "/Music",
        TG_PATH_SDCARD_ROOT "/MUSIC",
        TG_PATH_SDCARD_ROOT "/Audio",
        local_music,
        cfg->music_folder[0] ? cfg->music_folder : NULL
    };
    mp_scan_dirs(dirs, 5, pl);
}

static void publish_state(int playing, int track_idx, const mp_playlist *pl,
                          int pos_ms, int dur_ms, const mp_config *cfg,
                          int dvr_rec, const char *out_name)
{
    static char last[1024];
    char last_mux[96];
    pthread_mutex_lock(&g_mux_mu);
    snprintf(last_mux, sizeof last_mux, "%s", g_last_mux);
    pthread_mutex_unlock(&g_mux_mu);

    const char *title = (track_idx >= 0 && track_idx < pl->count) ? pl->items[track_idx].title : "";
    const char *fmt   = (track_idx >= 0 && track_idx < pl->count) ? mp_fmt_label(pl->items[track_idx].fmt) : "";
    int muxing = __atomic_load_n(&g_muxing, __ATOMIC_RELAXED);

    char buf[1024];
    int n = snprintf(buf, sizeof buf,
                     "playing=%d\ntrack_idx=%d\ntrack_count=%d\npos_ms=%d\ndur_ms=%d\n"
                     "volume=%d\nembed_dvr=%d\ndvr_recording=%d\nmuxing=%d\n"
                     "output=%s\ntitle=%s\nfmt=%s\nlast_mux=%s\n",
                     playing, track_idx, pl->count, pos_ms, dur_ms,
                     cfg->volume, cfg->embed_dvr, dvr_rec, muxing,
                     out_name, title, fmt, last_mux);
    if (n > 0 && (size_t)n < sizeof buf && strcmp(buf, last) != 0) {
        if (tgc_write_atomic(g_state_path, buf, (size_t)n, 0644) == 0)
            memcpy(last, buf, (size_t)n + 1);

        /* Also update Home card status */
        char hbuf[TG_HOME_STATUS_MAX];
        if (!g_self_lines[0]) tg_status_self(g_self_lines, sizeof g_self_lines);
        const char *tone = muxing ? "amber" : playing == 1 ? "green" : pl->count > 0 ? "blue" : "grey";
        const char *val  = muxing ? "Muxing DVR" : playing == 1 ? title : playing == 2 ? "Paused" : "Ready";
        char det[128];
        if (playing == 1)
            snprintf(det, sizeof det, "%s · %s%s", out_name, cfg->embed_dvr ? "DVR Mix ON" : "DVR Mix OFF",
                     last_mux[0] ? "" : "");
        else if (last_mux[0])
            snprintf(det, sizeof det, "Last DVR: %s", last_mux);
        else
            snprintf(det, sizeof det, "%d song%s in /Music", pl->count, pl->count == 1 ? "" : "s");
        const char *sh = playing == 1 ? out_name : "Idle";
        int hn = snprintf(hbuf, sizeof hbuf,
                          "%stone=%s\nvalue=%.42s\ndetail=%.64s\nshort=%.12s\npill=devices %s -\n",
                          g_self_lines, tone, val, det, sh, tone);
        if (hn > 0 && (size_t)hn < sizeof hbuf) tg_status_store(g_home_status, hbuf);
    }
}

/* ---- Main Daemon Loop ----------------------------------------------------- */

static int open_ctl_socket(void)
{
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    if (snprintf(a.sun_path, sizeof a.sun_path, "%s", g_ctl_sock) >= (int)sizeof a.sun_path) return -1;
    unlink(g_ctl_sock);
    int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    if (bind(fd, (struct sockaddr *)&a, sizeof a) < 0) { close(fd); return -1; }
    chmod(g_ctl_sock, 0666);
    return fd;
}

static int run_daemon(pid_t watch_pid)
{
    setpriority(PRIO_PROCESS, 0, 5);
    signal(SIGPIPE, SIG_IGN);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_sig;
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);

    int lk = open(g_lock_path, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (lk < 0) return 1;
    if (flock(lk, LOCK_EX | LOCK_NB) < 0) { close(lk); return 0; }

    tg_status_self(g_self_lines, sizeof g_self_lines);
    tg_status_store(g_daemon_state, g_self_lines);

    int ctl_fd = open_ctl_socket();
    if (ctl_fd < 0) { close(lk); return 1; }

    pthread_t toast_th;
    int has_toast_th = (pthread_create(&toast_th, NULL, toast_worker, NULL) == 0);

    mp_config cfg;
    mp_config_load(g_cfg_file, &cfg);

    mp_playlist pl;
    rescan_library(&cfg, &pl);

    mp_decoder dec;
    mp_dec_init(&dec);

    mp_usbc_alsa usbc = { .fd = -1, .card = -1, .rate = 0 };
    int bt_fd = -1;

    int playing = 0; /* 0=stopped, 1=playing, 2=paused */
    int track_idx = pl.count > 0 ? 0 : -1;
    int saved_pos_ms = 0;
    int saved_dur_ms = 0;
    int dvr_recording = 0;
    time_t dvr_start_wall = 0;
    int64_t dvr_start_mono = 0;
    int dvr_start_offset_ms = 0;
    int dvr_track_fmt = MP_FMT_UNKNOWN;
    char dvr_track_path[MP_PATH_MAX] = "";
    char dvr_track_title[MP_TITLE_MAX] = "";

    int64_t next_bt_try = 0, next_kb_spawn = 0, next_usbc_try = 0;
    int64_t last_state_pub = 0, last_parent = 0, next_virt_tick = 0;
    unsigned int rng = (unsigned int)time(NULL) ^ (unsigned int)getpid();

    publish_state(playing, track_idx, &pl, 0, 0, &cfg, 0, "Idle");

    while (!g_quit) {
        int64_t now = mono_ms();
        if (watch_pid > 1 && now - last_parent >= 1000) {
            last_parent = now;
            if (kill(watch_pid, 0) < 0 && errno != EPERM) break;
        }

        /* 1. Drain control commands from music_quickbar / preload / head_gestures */
        char cmd[256];
        for (;;) {
            ssize_t n = recv(ctl_fd, cmd, sizeof cmd - 1, MSG_DONTWAIT);
            if (n <= 0) break;
            cmd[n] = '\0';
            while (n > 0 && (cmd[n - 1] == '\n' || cmd[n - 1] == '\r')) cmd[--n] = '\0';

            if (!strncmp(cmd, "play ", 5)) {
                int idx = atoi(cmd + 5);
                if (pl.count == 0) rescan_library(&cfg, &pl);
                if (idx >= 0 && idx < pl.count) {
                    if (idx == track_idx && playing == 1) {
                        /* Already playing this track -> pause & close FD for USB safety */
                        saved_pos_ms = mp_dec_pos_ms(&dec);
                        saved_dur_ms = dec.dur_ms;
                        mp_dec_close(&dec);
                        playing = 2;
                    } else if (idx == track_idx && playing == 2) {
                        if (mp_dec_open(&dec, pl.items[idx].path, pl.items[idx].fmt) == 0) {
                            mp_dec_seek_ms(&dec, saved_pos_ms);
                            saved_dur_ms = dec.dur_ms;
                            playing = 1;
                            next_virt_tick = now;
                        }
                    } else {
                        track_idx = idx;
                        saved_pos_ms = 0;
                        if (mp_dec_open(&dec, pl.items[idx].path, pl.items[idx].fmt) == 0) {
                            saved_dur_ms = dec.dur_ms;
                            playing = 1;
                            next_virt_tick = now;
                            if (cfg.hud_toast)
                                queue_toast("NOW PLAYING", pl.items[idx].title, TG_UI_DOT_GREEN);
                        }
                    }
                    if (playing == 1 && bt_fd < 0 && (cfg.audio_output == MP_OUT_AUTO || cfg.audio_output == MP_OUT_BT) &&
                        now >= next_kb_spawn) {
                        next_kb_spawn = now + 20000;
                        spawn_kb_connect();
                    }
                }
            } else if (!strcmp(cmd, "toggle") || !strcmp(cmd, "toggle-play")) {
                if (pl.count == 0) rescan_library(&cfg, &pl);
                if (playing == 1) {
                    saved_pos_ms = mp_dec_pos_ms(&dec);
                    saved_dur_ms = dec.dur_ms;
                    mp_dec_close(&dec);
                    playing = 2;
                    if (cfg.hud_toast) queue_toast("MUSIC PAUSED", track_idx >= 0 ? pl.items[track_idx].title : "", TG_UI_DOT_AMBER);
                } else if (pl.count > 0) {
                    if (track_idx < 0 || track_idx >= pl.count) { track_idx = 0; saved_pos_ms = 0; }
                    if (mp_dec_open(&dec, pl.items[track_idx].path, pl.items[track_idx].fmt) == 0) {
                        if (playing == 2 && saved_pos_ms > 0) mp_dec_seek_ms(&dec, saved_pos_ms);
                        saved_dur_ms = dec.dur_ms;
                        playing = 1;
                        next_virt_tick = now;
                        if (cfg.hud_toast) queue_toast("NOW PLAYING", pl.items[track_idx].title, TG_UI_DOT_GREEN);
                        if (bt_fd < 0 && (cfg.audio_output == MP_OUT_AUTO || cfg.audio_output == MP_OUT_BT) &&
                            now >= next_kb_spawn) {
                            next_kb_spawn = now + 20000;
                            spawn_kb_connect();
                        }
                    }
                }
            } else if (!strcmp(cmd, "next") || !strcmp(cmd, "prev")) {
                if (pl.count == 0) rescan_library(&cfg, &pl);
                if (pl.count > 0) {
                    int dir = !strcmp(cmd, "next") ? 1 : -1;
                    if (cfg.loop_mode == MP_LOOP_SHUFFLE && pl.count > 1) {
                        rng = rng * 1103515245u + 12345u;
                        int ni = (int)((rng >> 16) % (unsigned)pl.count);
                        if (ni == track_idx) ni = (track_idx + 1) % pl.count;
                        track_idx = ni;
                    } else {
                        track_idx = (track_idx < 0) ? 0 : (track_idx + dir + pl.count) % pl.count;
                    }
                    saved_pos_ms = 0;
                    if (mp_dec_open(&dec, pl.items[track_idx].path, pl.items[track_idx].fmt) == 0) {
                        saved_dur_ms = dec.dur_ms;
                        playing = 1;
                        next_virt_tick = now;
                        if (cfg.hud_toast) queue_toast("NOW PLAYING", pl.items[track_idx].title, TG_UI_DOT_GREEN);
                    }
                }
            } else if (!strcmp(cmd, "stop") || !strcmp(cmd, "stop-play")) {
                mp_dec_close(&dec);
                mp_usbc_close(&usbc);
                playing = 0;
                saved_pos_ms = 0;
                if (cfg.hud_toast) queue_toast("MUSIC STOPPED", "Audio file closed", TG_UI_DOT_GREY);
            } else if (!strncmp(cmd, "vol ", 4)) {
                int v = atoi(cmd + 4);
                cfg.volume = v < 0 ? 0 : v > 100 ? 100 : v;
                mp_config_save(g_cfg_file, &cfg);
            } else if (!strcmp(cmd, "rescan")) {
                char prev_path[MP_PATH_MAX] = "";
                if (track_idx >= 0 && track_idx < pl.count)
                    snprintf(prev_path, sizeof prev_path, "%s", pl.items[track_idx].path);
                rescan_library(&cfg, &pl);
                track_idx = pl.count > 0 ? 0 : -1;
                for (int i = 0; i < pl.count && prev_path[0]; i++)
                    if (!strcmp(pl.items[i].path, prev_path)) { track_idx = i; break; }
            } else if (!strcmp(cmd, "reload")) {
                mp_config_load(g_cfg_file, &cfg);
                if (cfg.audio_output == MP_OUT_USBC || cfg.audio_output == MP_OUT_DVR) {
                    if (bt_fd >= 0) { close(bt_fd); bt_fd = -1; }
                }
                if (cfg.audio_output == MP_OUT_BT || cfg.audio_output == MP_OUT_DVR)
                    mp_usbc_close(&usbc);
            } else if (!strcmp(cmd, "osmo-rec")) {
                trigger_osmo_async(cfg.hud_toast);
            } else if (!strncmp(cmd, "dvr_start", 9)) {
                dvr_recording = 1;
                dvr_start_wall = (time_t)atoll(cmd + 9);
                if (dvr_start_wall <= 0) dvr_start_wall = time(NULL);
                dvr_start_mono = now;
                if (playing == 1 && track_idx >= 0 && track_idx < pl.count) {
                    dvr_start_offset_ms = mp_dec_pos_ms(&dec);
                    dvr_track_fmt = pl.items[track_idx].fmt;
                    snprintf(dvr_track_path, sizeof dvr_track_path, "%s", pl.items[track_idx].path);
                    snprintf(dvr_track_title, sizeof dvr_track_title, "%s", pl.items[track_idx].title);
                } else {
                    dvr_track_path[0] = '\0';
                }
            } else if (!strncmp(cmd, "dvr_stop", 8)) {
                if (dvr_recording && cfg.embed_dvr && dvr_track_path[0]) {
                    mux_job_t *job = (mux_job_t *)calloc(1, sizeof *job);
                    if (job) {
                        job->rec_start_wall = dvr_start_wall;
                        job->rec_dur_ms = (uint64_t)(now > dvr_start_mono ? now - dvr_start_mono : 1000);
                        job->start_offset_ms = (uint64_t)(dvr_start_offset_ms > 0 ? dvr_start_offset_ms : 0);
                        job->track_fmt = dvr_track_fmt;
                        job->file_mode = cfg.dvr_file_mode;
                        job->show_toast = cfg.hud_toast;
                        snprintf(job->track_path, sizeof job->track_path, "%s", dvr_track_path);
                        snprintf(job->track_title, sizeof job->track_title, "%s", dvr_track_title);
                        pthread_t mth;
                        pthread_attr_t attr;
                        pthread_attr_init(&attr);
                        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
                        if (pthread_create(&mth, &attr, dvr_mux_worker, job) != 0) free(job);
                        pthread_attr_destroy(&attr);
                    }
                }
                dvr_recording = 0;
                dvr_track_path[0] = '\0';
            }
            last_state_pub = 0; /* force immediate state update */
        }

        /* 2. Maintain Bluetooth (kb_headphones sound.sock) & USB-C connections */
        int want_bt   = (cfg.audio_output == MP_OUT_AUTO || cfg.audio_output == MP_OUT_BT);
        int want_usbc = (cfg.audio_output == MP_OUT_USBC || (cfg.audio_output == MP_OUT_AUTO && bt_fd < 0));

        if (want_bt && bt_fd < 0 && now >= next_bt_try) {
            next_bt_try = now + 1000;
            bt_fd = sound_connect(g_kb_run_dir);
            if (bt_fd >= 0) {
                mp_usbc_close(&usbc);
                tgc_log('I', "music_player", "connected to kb_headphones sound.sock");
            }
        }
        if (want_usbc && playing == 1 && usbc.fd < 0 && now >= next_usbc_try) {
            next_usbc_try = now + 2000;
            if (mp_usbc_open(&usbc) == 0)
                tgc_log('I', "music_player", "opened USB-C ALSA card%d @ %d Hz", usbc.card, usbc.rate);
        }
        if (playing != 1 && usbc.fd >= 0) mp_usbc_close(&usbc);

        /* 3. Advance track on EOF when playing */
        if (playing == 1 && dec.eof && dec.fifo_count == 0 && pl.count > 0) {
            if (cfg.loop_mode == MP_LOOP_ONE) {
                saved_pos_ms = 0;
            } else if (cfg.loop_mode == MP_LOOP_SHUFFLE && pl.count > 1) {
                rng = rng * 1103515245u + 12345u;
                int ni = (int)((rng >> 16) % (unsigned)pl.count);
                if (ni == track_idx) ni = (track_idx + 1) % pl.count;
                track_idx = ni;
            } else {
                track_idx = (track_idx + 1) % pl.count;
            }
            if (mp_dec_open(&dec, pl.items[track_idx].path, pl.items[track_idx].fmt) == 0) {
                saved_dur_ms = dec.dur_ms;
                if (cfg.hud_toast) queue_toast("NOW PLAYING", pl.items[track_idx].title, TG_UI_DOT_GREEN);
            } else {
                playing = 0;
            }
        }

        /* 4. Audio output pumping (BT sound.sock > USB-C ALSA > virtual DVR clock) */
        const char *out_name = bt_fd >= 0 ? "BT" : usbc.fd >= 0 ? "USB-C" : playing == 1 ? "DVR" : "Idle";

        if (bt_fd >= 0) {
            struct pollfd pfds[2] = {
                { .fd = bt_fd,  .events = POLLIN },
                { .fd = ctl_fd, .events = POLLIN }
            };
            int pr = poll(pfds, 2, 100);
            if (pr > 0 && (pfds[0].revents & (POLLIN | POLLHUP | POLLERR))) {
                sound_ask q;
                if (sound_wait(bt_fd, &q) < 0) {
                    close(bt_fd);
                    bt_fd = -1;
                    next_virt_tick = mono_ms();
                    tgc_log('I', "music_player", "kb_headphones disconnected (continuing clock/USB-C)");
                } else {
                    /* Handle Bluetooth headphone AVRCP buttons */
                    if (q.key == SOUND_KEY_PLAY || q.key == SOUND_KEY_PAUSE) {
                        if (cfg.bt_button_osmo == MP_BTN_PAUSED_OSMO_REC && playing != 1) {
                            trigger_osmo_async(cfg.hud_toast);
                        } else if (playing == 1) {
                            saved_pos_ms = mp_dec_pos_ms(&dec);
                            saved_dur_ms = dec.dur_ms;
                            mp_dec_close(&dec);
                            playing = 2;
                        } else if (pl.count > 0) {
                            if (track_idx < 0) track_idx = 0;
                            if (mp_dec_open(&dec, pl.items[track_idx].path, pl.items[track_idx].fmt) == 0) {
                                if (playing == 2 && saved_pos_ms > 0) mp_dec_seek_ms(&dec, saved_pos_ms);
                                saved_dur_ms = dec.dur_ms;
                                playing = 1;
                            }
                        }
                    } else if (q.key == SOUND_KEY_NEXT && pl.count > 0) {
                        track_idx = (track_idx + 1) % pl.count;
                        if (mp_dec_open(&dec, pl.items[track_idx].path, pl.items[track_idx].fmt) == 0) {
                            saved_dur_ms = dec.dur_ms;
                            playing = 1;
                            if (cfg.hud_toast) queue_toast("NOW PLAYING", pl.items[track_idx].title, TG_UI_DOT_GREEN);
                        }
                    } else if (q.key == SOUND_KEY_PREV) {
                        if (cfg.bt_button_osmo == MP_BTN_PREV_OSMO_REC) {
                            trigger_osmo_async(cfg.hud_toast);
                        } else if (pl.count > 0) {
                            track_idx = (track_idx - 1 + pl.count) % pl.count;
                            if (mp_dec_open(&dec, pl.items[track_idx].path, pl.items[track_idx].fmt) == 0) {
                                saved_dur_ms = dec.dur_ms;
                                playing = 1;
                                if (cfg.hud_toast) queue_toast("NOW PLAYING", pl.items[track_idx].title, TG_UI_DOT_GREEN);
                            }
                        }
                    } else if (q.key == SOUND_KEY_STOP) {
                        mp_dec_close(&dec);
                        playing = 0;
                        saved_pos_ms = 0;
                    }

                    sound_block blk;
                    memset(&blk, 0, sizeof blk);
                    if (playing == 1) {
                        blk.status = SOUND_PLAYING;
                        mp_dec_read_pcm(&dec, blk.pcm, SOUND_FRAMES, 44100, cfg.volume);
                    } else {
                        blk.status = (playing == 2) ? SOUND_PAUSED : SOUND_STOPPED;
                    }
                    if (write(bt_fd, &blk, sizeof blk) != (ssize_t)sizeof blk) {
                        close(bt_fd);
                        bt_fd = -1;
                        next_virt_tick = mono_ms();
                    }
                }
            }
        } else if (usbc.fd >= 0 && playing == 1) {
            int16_t pcm[SOUND_FRAMES * 2];
            memset(pcm, 0, sizeof pcm);
            mp_dec_read_pcm(&dec, pcm, SOUND_FRAMES, usbc.rate, cfg.volume);
            if (mp_usbc_write(&usbc, pcm, SOUND_FRAMES) < 0)
                mp_usbc_close(&usbc);
        } else if (playing == 1) {
            /* Virtual real-time flight clock (keeps exact song offset for O4 DVR muxing when BT is off!) */
            int64_t t = mono_ms();
            if (next_virt_tick == 0) next_virt_tick = t;
            if (t >= next_virt_tick) {
                int16_t sink[SOUND_FRAMES * 2];
                mp_dec_read_pcm(&dec, sink, SOUND_FRAMES, 44100, 0);
                next_virt_tick += 14;
                if (t - next_virt_tick > 200) next_virt_tick = t;
            }
            struct pollfd p = { .fd = ctl_fd, .events = POLLIN };
            poll(&p, 1, 14);
        } else {
            struct pollfd p = { .fd = ctl_fd, .events = POLLIN };
            poll(&p, 1, 120);
        }

        /* 5. Publish live state every 300 ms */
        now = mono_ms();
        if (now - last_state_pub >= 300) {
            last_state_pub = now;
            int pos = (playing == 1) ? mp_dec_pos_ms(&dec) : saved_pos_ms;
            int dur = (playing == 1) ? dec.dur_ms : saved_dur_ms;
            publish_state(playing, track_idx, &pl, pos, dur, &cfg, dvr_recording, out_name);
        }
    }

    g_quit = 1;
    if (has_toast_th) pthread_join(toast_th, NULL);
    if (bt_fd >= 0) close(bt_fd);
    mp_usbc_close(&usbc);
    mp_dec_close(&dec);
    close(ctl_fd);
    unlink(g_ctl_sock);
    unlink(g_daemon_state);
    close(lk);
    return 0;
}

/* ---- CLI Control Dispatch ------------------------------------------------- */

static int daemon_running(pid_t *out_pid)
{
    char buf[128];
    if (tg_status_read(g_daemon_state, buf, sizeof buf) < 0) return 0;
    const char *p = strstr(buf, "pid=");
    if (!p) return 0;
    pid_t pid = (pid_t)atoi(p + 4);
    if (pid <= 1) return 0;
    if (kill(pid, 0) == 0 || errno == EPERM) {
        if (out_pid) *out_pid = pid;
        return 1;
    }
    return 0;
}

static int start_daemon_bg(const char *self, const char *watch_pid_str)
{
    if (daemon_running(NULL)) return 0;
    pid_t c1 = fork();
    if (c1 < 0) return -1;
    if (c1 == 0) {
        if (fork() != 0) _exit(0);
        setsid();
        int nul = open("/dev/null", O_RDWR);
        if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); }
        for (int fd = 3; fd < 1024; fd++) close(fd);
        if (watch_pid_str && *watch_pid_str)
            execl(self, "music_daemon", "--run", "--watch-pid", watch_pid_str, (char *)NULL);
        else
            execl(self, "music_daemon", "--run", (char *)NULL);
        _exit(127);
    }
    waitpid(c1, NULL, 0);
    for (int i = 0; i < 30; i++) {
        if (access(g_ctl_sock, F_OK) == 0) return 0;
        usleep(50000);
    }
    return 0;
}

static int send_ctl(const char *msg)
{
    int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    if (snprintf(a.sun_path, sizeof a.sun_path, "%s", g_ctl_sock) >= (int)sizeof a.sun_path) {
        close(fd); return -1;
    }
    ssize_t w = sendto(fd, msg, strlen(msg), 0, (struct sockaddr *)&a, sizeof a);
    close(fd);
    return w == (ssize_t)strlen(msg) ? 0 : -1;
}

int main(int argc, char **argv)
{
    init_paths();
    const char *cmd = argc >= 2 ? argv[1] : "status";
    const char *watch_str = NULL;
    for (int i = 2; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--watch-pid")) watch_str = argv[i + 1];

    if (!strcmp(cmd, "--run"))
        return run_daemon(watch_str ? (pid_t)atoi(watch_str) : 0);

    if (!strcmp(cmd, "start"))
        return start_daemon_bg(argv[0], watch_str) == 0 ? 0 : 1;

    if (!strcmp(cmd, "stop")) {
        pid_t pid = 0;
        if (daemon_running(&pid)) {
            kill(pid, SIGTERM);
            for (int i = 0; i < 30 && daemon_running(NULL); i++) usleep(50000);
        }
        return 0;
    }

    if (!strcmp(cmd, "status")) {
        char buf[1024];
        if (tgc_read(g_state_path, buf, sizeof buf) > 0) {
            fputs(buf, stdout);
            return 0;
        }
        printf("playing=0\ntrack_idx=-1\ntrack_count=0\noutput=Idle\n");
        return 0;
    }

    /* Interactive playback control commands auto-start daemon if needed */
    if (!daemon_running(NULL)) start_daemon_bg(argv[0], NULL);
    char msg[128];
    if ((!strcmp(cmd, "play") || !strcmp(cmd, "vol")) && argc >= 3)
        snprintf(msg, sizeof msg, "%s %s", cmd, argv[2]);
    else
        snprintf(msg, sizeof msg, "%s", cmd);
    return send_ctl(msg) == 0 ? 0 : 1;
}
