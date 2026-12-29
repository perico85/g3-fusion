// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * fpvos_g3_logic.h — G3 Fusion enhancements for fpvOS / BetaFPV P1 (header-only C11):
 *   1. Atomic config/data helpers (fpvos.conf, data/fpvos/fpvos.conf, power, video)
 *   2. Curated 1-click BetaFPV P1 presets (Whoop 720p100, HD 1080p60, Max Range 10M, Bench 25mW)
 *   3. Non-blocking 1 Hz microSD RF/link CSV telemetry logger (/G3FUSION/FPVOS_*.CSV)
 *   4. Live RF telemetry snapshot (run/fpvos/live.state) for fpvos_quickbar & G3 Boot Launcher
 *
 * Zero changes to Sparrow2 CEVA-XC / Cortex-M7 bare-metal RF firmware.
 */
#ifndef FPVOS_G3_LOGIC_H
#define FPVOS_G3_LOGIC_H

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define FPVOS_G3_LIVE_FILE "live.state"
#define FPVOS_G3_QUICK_ENTRY "fpvos.4"
#define FPVOS_G3_CSV_DIR "/mnt/media_rw/sdcard0/G3FUSION"

/* ---- BetaFPV P1 Curated Presets ------------------------------------------- */

typedef struct {
    const char *name;
    const char *short_name;
    const char *video_mode;     /* written to data/fpvos/video (fpvos_video_parse format) */
    const char *max_bandwidth;  /* "5 MHz" | "10 MHz" | "20 MHz" | "40 MHz" */
    const char *link_profile;   /* "Balanced" | "Low latency" | "Quality" */
    const char *video_strategy; /* "Race" | "Wing" */
    int         power_mw;       /* written to data/fpvos/power */
    int         low_power;      /* 1 = 25 mW while disarmed (critical for P1 thermal safety) */
    int         refresh_sync;   /* 1 = Refresh Sync ON */
} fpvos_p1_preset;

static const fpvos_p1_preset FPVOS_P1_PRESETS[] = {
    { "Whoop 720p100 (P1)",  "Whoop 100", "1280x720@120",  "20 MHz", "Balanced",    "Race", 200, 1, 1 },
    { "HD 1080p60 (P1)",     "HD 1080p",  "1920x1080@60",  "20 MHz", "Quality",     "Race", 200, 1, 0 },
    { "Max Range 10M (P1)",  "Range 10M", "1280x720@60",   "10 MHz", "Low latency", "Wing", 200, 1, 0 },
    { "Bench Safe (25 mW)",  "Bench 25",  "1280x720@60",   "10 MHz", "Balanced",    "Race",  25, 1, 0 },
};
#define FPVOS_NP1_PRESETS ((int)(sizeof FPVOS_P1_PRESETS / sizeof FPVOS_P1_PRESETS[0]))

static const int FPVOS_P1_POWERS[] = { 25, 100, 150, 200 };
#define FPVOS_NP1_POWERS 4

static const char *const FPVOS_WIDTH_OPTS[] = { "5 MHz", "10 MHz", "20 MHz", "40 MHz" };
#define FPVOS_NWIDTH_OPTS 4

static const char *const FPVOS_EV_OPTS[] = {
    "-2.0", "-1.7", "-1.3", "-1.0", "-0.7", "-0.3",
    "0",
    "+0.3", "+0.7", "+1.0", "+1.3", "+1.7", "+2.0"
};
#define FPVOS_NEV_OPTS ((int)(sizeof FPVOS_EV_OPTS / sizeof FPVOS_EV_OPTS[0]))

/* ---- Atomic Config / Data File Helpers ------------------------------------ */

static inline int fpvos_g3_write_atomic(const char *path, const char *data, size_t len)
{
    if (!path || !*path || !data) return -1;
    char tmp[360];
    if (snprintf(tmp, sizeof tmp, "%s.%d.tmp", path, (int)getpid()) >= (int)sizeof tmp) return -1;
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return -1;
    ssize_t w = write(fd, data, len);
    int cr = close(fd);
    if (w != (ssize_t)len || cr < 0 || rename(tmp, path) < 0) {
        unlink(tmp);
        return -1;
    }
    return 0;
}

static inline int fpvos_g3_conf_get(const char *path, const char *key, char *out, size_t cap, const char *dflt)
{
    if (out && cap) snprintf(out, cap, "%s", dflt ? dflt : "");
    if (!path || !key || !out || !cap) return 0;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    char buf[8192];
    ssize_t n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0) return 0;
    buf[n] = '\0';
    size_t kl = strlen(key);
    int found = 0;
    for (const char *l = buf; l && *l; ) {
        const char *nl = strchr(l, '\n');
        size_t len = nl ? (size_t)(nl - l) : strlen(l);
        if (len && l[len - 1] == '\r') len--;
        if (len > kl && !memcmp(l, key, kl) && l[kl] == '=') {
            size_t vn = len - kl - 1;
            if (vn >= cap) vn = cap - 1;
            memcpy(out, l + kl + 1, vn);
            out[vn] = '\0';
            found = 1;
        }
        l = nl ? nl + 1 : NULL;
    }
    return found;
}

static inline int fpvos_g3_conf_set(const char *path, const char *key, const char *val)
{
    if (!path || !key || !val) return -1;
    char cur[8192];
    cur[0] = '\0';
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        ssize_t n = read(fd, cur, sizeof cur - 1);
        close(fd);
        cur[n > 0 ? n : 0] = '\0';
    }
    char out[8192 + 256];
    size_t o = 0, kl = strlen(key);
    int replaced = 0, ok = 1;
    for (const char *l = cur; ok && l && *l; ) {
        const char *nl = strchr(l, '\n');
        size_t len = nl ? (size_t)(nl - l) : strlen(l);
        if (len && l[len - 1] == '\r') len--;
        if (len == 0 && !nl) break;
        if (len > kl && !memcmp(l, key, kl) && l[kl] == '=') {
            if (!replaced) {
                int w = snprintf(out + o, sizeof out - o, "%s=%s\n", key, val);
                if (w < 0 || (size_t)w >= sizeof out - o) ok = 0;
                else { o += (size_t)w; replaced = 1; }
            }
        } else if (len > 0) {
            int w = snprintf(out + o, sizeof out - o, "%.*s\n", (int)len, l);
            if (w < 0 || (size_t)w >= sizeof out - o) ok = 0;
            else o += (size_t)w;
        }
        l = nl ? nl + 1 : NULL;
    }
    if (ok && !replaced) {
        int w = snprintf(out + o, sizeof out - o, "%s=%s\n", key, val);
        if (w < 0 || (size_t)w >= sizeof out - o) ok = 0;
        else o += (size_t)w;
    }
    return ok ? fpvos_g3_write_atomic(path, out, o) : -1;
}

/* Apply a curated BetaFPV P1 preset across fpvos.conf + data/fpvos/{power,video}. */
static inline int fpvos_g3_apply_preset(const char *cfg_path, const char *data_dir, int preset_idx)
{
    if (!cfg_path || !data_dir || preset_idx < 0 || preset_idx >= FPVOS_NP1_PRESETS) return -1;
    const fpvos_p1_preset *p = &FPVOS_P1_PRESETS[preset_idx];
    mkdir(data_dir, 0771);

    int rc = 0;
    rc |= fpvos_g3_conf_set(cfg_path, "max_bandwidth", p->max_bandwidth);
    rc |= fpvos_g3_conf_set(cfg_path, "link_profile", p->link_profile);
    rc |= fpvos_g3_conf_set(cfg_path, "video_strategy", p->video_strategy);
    rc |= fpvos_g3_conf_set(cfg_path, "low_power", p->low_power ? "1" : "0");
    rc |= fpvos_g3_conf_set(cfg_path, "refresh_sync", p->refresh_sync ? "1" : "0");

    char pfile[320], vfile[320], ptxt[32], vtxt[48];
    snprintf(pfile, sizeof pfile, "%s/power", data_dir);
    snprintf(vfile, sizeof vfile, "%s/video", data_dir);
    int pn = snprintf(ptxt, sizeof ptxt, "%d\n", p->power_mw);
    int vn = snprintf(vtxt, sizeof vtxt, "%s\n", p->video_mode);
    if (pn > 0) rc |= fpvos_g3_write_atomic(pfile, ptxt, (size_t)pn);
    if (vn > 0) rc |= fpvos_g3_write_atomic(vfile, vtxt, (size_t)vn);
    return rc ? -1 : 0;
}

/* ---- Live RF Telemetry Snapshot (run/fpvos/live.state) -------------------- */

typedef struct {
    int video;
    int mhz;
    int width_mhz;
    int mcs;
    int quality;
    int best_dbm;
    int ant_dbm[4];
    int batt_pct;
    int armed;
} fpvos_live_state;

static inline int fpvos_live_write(const char *path, const fpvos_live_state *s)
{
    char buf[256];
    int n = snprintf(buf, sizeof buf,
                     "video=%d\nmhz=%d\nwidth=%d\nmcs=%d\nquality=%d\nbest_dbm=%d\n"
                     "ant0=%d\nant1=%d\nant2=%d\nant3=%d\nbatt=%d\narmed=%d\n",
                     s->video, s->mhz, s->width_mhz, s->mcs, s->quality, s->best_dbm,
                     s->ant_dbm[0], s->ant_dbm[1], s->ant_dbm[2], s->ant_dbm[3],
                     s->batt_pct, s->armed);
    if (n <= 0 || (size_t)n >= sizeof buf) return -1;
    return fpvos_g3_write_atomic(path, buf, (size_t)n);
}

static inline int fpvos_live_read(const char *path, fpvos_live_state *s)
{
    memset(s, 0, sizeof *s);
    s->mcs = -1; s->best_dbm = -128; s->batt_pct = -1;
    for (int i = 0; i < 4; i++) s->ant_dbm[i] = -128;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    char buf[320];
    ssize_t n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0) return -1;
    buf[n] = '\0';
    for (char *l = buf; l && *l; ) {
        char *nl = strchr(l, '\n');
        if (nl) *nl = '\0';
        char *eq = strchr(l, '=');
        if (eq) {
            *eq = '\0';
            int v = atoi(eq + 1);
            if (!strcmp(l, "video")) s->video = v;
            else if (!strcmp(l, "mhz")) s->mhz = v;
            else if (!strcmp(l, "width")) s->width_mhz = v;
            else if (!strcmp(l, "mcs")) s->mcs = v;
            else if (!strcmp(l, "quality")) s->quality = v;
            else if (!strcmp(l, "best_dbm")) s->best_dbm = v;
            else if (!strcmp(l, "ant0")) s->ant_dbm[0] = v;
            else if (!strcmp(l, "ant1")) s->ant_dbm[1] = v;
            else if (!strcmp(l, "ant2")) s->ant_dbm[2] = v;
            else if (!strcmp(l, "ant3")) s->ant_dbm[3] = v;
            else if (!strcmp(l, "batt")) s->batt_pct = v;
            else if (!strcmp(l, "armed")) s->armed = v;
        }
        l = nl ? nl + 1 : NULL;
    }
    return 0;
}

/* ---- Non-blocking 1 Hz microSD RF Telemetry CSV Logger -------------------- */

typedef struct {
    int      fd;
    int      lines;
    int      buf_used;
    int64_t  start_ms;
    char     path[320];
    char     buf[4096];
} fpvos_csv_log;

static inline void fpvos_csv_init(fpvos_csv_log *l)
{
    memset(l, 0, sizeof *l);
    l->fd = -1;
}

static inline void fpvos_csv_flush(fpvos_csv_log *l)
{
    if (!l || l->fd < 0 || l->buf_used <= 0) return;
    ssize_t w = write(l->fd, l->buf, (size_t)l->buf_used);
    (void)w;
    l->buf_used = 0;
}

static inline int fpvos_csv_open(fpvos_csv_log *l, const char *dir, int64_t mono_now_ms)
{
    if (!l || !dir || !*dir) return -1;
    fpvos_csv_init(l);
    struct stat st;
    if (stat(dir, &st) != 0) {
        if (mkdir(dir, 0775) != 0 && errno != EEXIST) return -1;
    }
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    int n = snprintf(l->path, sizeof l->path, "%.240s/FPVOS_%04u%02u%02u_%02u%02u%02u.CSV",
                     dir, (unsigned)((tm.tm_year + 1900) % 10000), (unsigned)((tm.tm_mon + 1) % 100),
                     (unsigned)(tm.tm_mday % 100), (unsigned)(tm.tm_hour % 100),
                     (unsigned)(tm.tm_min % 100), (unsigned)(tm.tm_sec % 100));
    if (n <= 0 || (size_t)n >= sizeof l->path) return -1;
    l->fd = open(l->path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (l->fd < 0) return -1;
    l->start_ms = mono_now_ms;
    static const char hdr[] =
        "timestamp_ms,session_s,video,mhz,width_mhz,mcs,quality_pct,ant0_dbm,ant1_dbm,ant2_dbm,ant3_dbm,best_dbm,goggles_batt_pct,armed\n";
    memcpy(l->buf, hdr, sizeof hdr - 1);
    l->buf_used = (int)(sizeof hdr - 1);
    fpvos_csv_flush(l);
    return 0;
}

static inline void fpvos_csv_append(fpvos_csv_log *l, int64_t mono_now_ms, const fpvos_live_state *s)
{
    if (!l || l->fd < 0 || !s) return;
    int64_t rel_ms = mono_now_ms > l->start_ms ? mono_now_ms - l->start_ms : 0;
    char line[160];
    int n = snprintf(line, sizeof line, "%lld,%.1f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
                     (long long)mono_now_ms, (double)rel_ms / 1000.0,
                     s->video, s->mhz, s->width_mhz, s->mcs, s->quality,
                     s->ant_dbm[0], s->ant_dbm[1], s->ant_dbm[2], s->ant_dbm[3],
                     s->best_dbm, s->batt_pct, s->armed);
    if (n <= 0 || (size_t)n >= sizeof line) return;
    if (l->buf_used + n >= (int)sizeof l->buf) fpvos_csv_flush(l);
    memcpy(l->buf + l->buf_used, line, (size_t)n);
    l->buf_used += n;
    if (++l->lines % 10 == 0) fpvos_csv_flush(l);
}

static inline void fpvos_csv_close(fpvos_csv_log *l)
{
    if (!l || l->fd < 0) return;
    fpvos_csv_flush(l);
    close(l->fd);
    l->fd = -1;
}

#endif /* FPVOS_G3_LOGIC_H */
