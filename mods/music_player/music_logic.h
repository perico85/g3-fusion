// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * music_logic.h — Pure C11 header-only logic for G3 Music Player & O4 DVR Soundtrack:
 *   - Cross-mod isolated config path resolution (TG_MOD_ID validation)
 *   - Config load / atomic save (music_player.conf)
 *   - Recursive microSD /Music alphabetical audio library scanner (.m4a, .mp3, .wav, .aac)
 *   - Joystick DOWN quick-drawer trigger state machine (Down x2 / Hold 0.5 s / Down x1 / Off)
 *   - Live state serialization & DVR newest-recording finder
 *
 * Header-only so host unit tests exercise the exact code compiled for Goggles 3.
 */
#ifndef MP_MUSIC_LOGIC_H
#define MP_MUSIC_LOGIC_H

#include <ctype.h>
#include <dirent.h>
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

#define MP_MAX_TRACKS      256
#define MP_PATH_MAX        320
#define MP_TITLE_MAX       96
#define MP_CTL_SOCK_NAME   "ctl.sock"
#define MP_STATE_FILE_NAME "state"
#define MP_LOCK_FILE_NAME  "daemon.lock"
#define MP_QUICK_ENTRY     "music_player.1"
#define MP_APP_ENTRY       "music_player.0"

/* ---- Enums & Option Tables ------------------------------------------------ */

enum {
    MP_FMT_UNKNOWN = 0,
    MP_FMT_M4A = 1,
    MP_FMT_MP3 = 2,
    MP_FMT_WAV = 3,
    MP_FMT_AAC = 4
};

enum {
    MP_TRIG_DOUBLE_HOLD = 0,
    MP_TRIG_SINGLE      = 1,
    MP_TRIG_OFF         = 2
};

enum {
    MP_OUT_AUTO = 0,
    MP_OUT_BT   = 1,
    MP_OUT_USBC = 2,
    MP_OUT_DVR  = 3
};

enum {
    MP_DVR_COPY    = 0, /* DJI_nnnn_MUSIC.MP4 (keep original intact) */
    MP_DVR_REPLACE = 1  /* atomically replace DJI_nnnn.MP4 */
};

enum {
    MP_LOOP_PLAYLIST = 0,
    MP_LOOP_ONE      = 1,
    MP_LOOP_SHUFFLE  = 2
};

enum {
    MP_BTN_MUSIC_ONLY      = 0, /* Next / Prev control music tracks */
    MP_BTN_PREV_OSMO_REC   = 1, /* Prev button toggles Osmo Action 6 REC, Next skips track */
    MP_BTN_PAUSED_OSMO_REC = 2  /* Play/Pause toggles Osmo Action 6 REC when music is paused */
};

static const char *const MP_TRIG_OPTS[] = {
    "Down x2 / Hold (0.5 s)", "Down x1 (override)", "Off"
};
#define MP_NTRIG_OPTS 3

static const char *const MP_OUT_OPTS[] = {
    "Auto (BT + USB-C)", "Bluetooth Headphones", "USB-C Audio", "DVR Soundtrack Only"
};
#define MP_NOUT_OPTS 4

static const char *const MP_DVR_OPTS[] = {
    "Keep original (_MUSIC.MP4)", "Replace original"
};
#define MP_NDVR_OPTS 2

static const char *const MP_LOOP_OPTS[] = {
    "Playlist", "Repeat One", "Shuffle"
};
#define MP_NLOOP_OPTS 3

static const char *const MP_BTN_OPTS[] = {
    "Music Next / Prev", "Prev = Osmo REC, Next = Track", "Play/Pause = Osmo REC (paused)"
};
#define MP_NBTN_OPTS 3

static inline int mp_parse_bool(const char *v, int dflt)
{
    if (!v || !*v) return dflt;
    if (!strcasecmp(v, "1") || !strcasecmp(v, "true") || !strcasecmp(v, "yes") || !strcasecmp(v, "on")) return 1;
    if (!strcasecmp(v, "0") || !strcasecmp(v, "false") || !strcasecmp(v, "no") || !strcasecmp(v, "off")) return 0;
    return dflt;
}

static inline int mp_find_opt(const char *const *opts, int n, const char *v, int dflt)
{
    if (!v || !*v) return dflt;
    for (int i = 0; i < n; i++)
        if (!strcasecmp(opts[i], v)) return i;
    return dflt;
}

static inline const char *mp_fmt_label(int fmt)
{
    switch (fmt) {
    case MP_FMT_M4A: return "M4A";
    case MP_FMT_MP3: return "MP3";
    case MP_FMT_WAV: return "WAV";
    case MP_FMT_AAC: return "AAC";
    default:         return "AUD";
    }
}

/* ---- Cross-Mod Isolated Config Path Resolution ---------------------------- */

/* Only trust TG_CONFIG_FILE when TG_MOD_ID is unset or explicitly "music_player".
 * Prevents inheriting another mod's TG_CONFIG_FILE when invoked from head_gestures or cockpit_launcher. */
static inline void mp_resolve_config_path(const char *env_mod_id, const char *env_cfg_file,
                                          const char *cfg_dir, char *out, size_t cap)
{
    if (env_cfg_file && *env_cfg_file &&
        (!env_mod_id || !*env_mod_id || !strcmp(env_mod_id, "music_player"))) {
        snprintf(out, cap, "%s", env_cfg_file);
        return;
    }
    const char *dir = (cfg_dir && *cfg_dir) ? cfg_dir : ".";
    snprintf(out, cap, "%s/music_player.conf", dir);
}

/* ---- Configuration -------------------------------------------------------- */

typedef struct {
    int  auto_start;
    int  quick_trigger;   /* MP_TRIG_* */
    int  audio_output;    /* MP_OUT_* */
    int  embed_dvr;
    int  dvr_file_mode;   /* MP_DVR_* */
    int  bt_button_osmo;  /* MP_BTN_* */
    int  loop_mode;       /* MP_LOOP_* */
    int  volume;          /* 0..100 */
    int  hud_toast;
    char music_folder[160];
} mp_config;

static inline void mp_config_defaults(mp_config *c)
{
    memset(c, 0, sizeof *c);
    c->auto_start = 1;
    c->quick_trigger = MP_TRIG_DOUBLE_HOLD;
    c->audio_output = MP_OUT_AUTO;
    c->embed_dvr = 1;
    c->dvr_file_mode = MP_DVR_COPY;
    c->bt_button_osmo = MP_BTN_MUSIC_ONLY;
    c->loop_mode = MP_LOOP_PLAYLIST;
    c->volume = 80;
    c->hud_toast = 1;
    c->music_folder[0] = '\0';
}

static inline void mp_config_parse(const char *text, mp_config *c)
{
    mp_config_defaults(c);
    if (!text) return;
    for (const char *l = text; l && *l; ) {
        const char *nl = strchr(l, '\n');
        size_t len = nl ? (size_t)(nl - l) : strlen(l);
        if (len && l[len - 1] == '\r') len--;
        const char *eq = memchr(l, '=', len);
        if (eq && eq > l) {
            char key[48], val[180];
            size_t kl = (size_t)(eq - l);
            size_t vl = len - kl - 1;
            if (kl < sizeof key) {
                memcpy(key, l, kl); key[kl] = '\0';
                if (vl >= sizeof val) vl = sizeof val - 1;
                memcpy(val, eq + 1, vl); val[vl] = '\0';
                if (!strcmp(key, "auto_start")) c->auto_start = mp_parse_bool(val, 1);
                else if (!strcmp(key, "quick_trigger")) c->quick_trigger = mp_find_opt(MP_TRIG_OPTS, MP_NTRIG_OPTS, val, MP_TRIG_DOUBLE_HOLD);
                else if (!strcmp(key, "audio_output")) c->audio_output = mp_find_opt(MP_OUT_OPTS, MP_NOUT_OPTS, val, MP_OUT_AUTO);
                else if (!strcmp(key, "embed_dvr")) c->embed_dvr = mp_parse_bool(val, 1);
                else if (!strcmp(key, "dvr_file_mode")) c->dvr_file_mode = mp_find_opt(MP_DVR_OPTS, MP_NDVR_OPTS, val, MP_DVR_COPY);
                else if (!strcmp(key, "bt_button_osmo")) c->bt_button_osmo = mp_find_opt(MP_BTN_OPTS, MP_NBTN_OPTS, val, MP_BTN_MUSIC_ONLY);
                else if (!strcmp(key, "loop_mode")) c->loop_mode = mp_find_opt(MP_LOOP_OPTS, MP_NLOOP_OPTS, val, MP_LOOP_PLAYLIST);
                else if (!strcmp(key, "volume")) {
                    int v = atoi(val);
                    c->volume = v < 0 ? 0 : v > 100 ? 100 : v;
                } else if (!strcmp(key, "hud_toast")) c->hud_toast = mp_parse_bool(val, 1);
                else if (!strcmp(key, "music_folder")) snprintf(c->music_folder, sizeof c->music_folder, "%.159s", val);
            }
        }
        l = nl ? nl + 1 : NULL;
    }
}

static inline int mp_config_load(const char *path, mp_config *c)
{
    mp_config_defaults(c);
    if (!path || !*path) return -1;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    char buf[4096];
    ssize_t n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0) return 0;
    buf[n] = '\0';
    mp_config_parse(buf, c);
    return 0;
}

static inline int mp_config_save(const char *path, const mp_config *c)
{
    if (!path || !*path || !c) return -1;
    char buf[1024];
    int n = snprintf(buf, sizeof buf,
                     "auto_start=%s\n"
                     "quick_trigger=%s\n"
                     "audio_output=%s\n"
                     "embed_dvr=%s\n"
                     "dvr_file_mode=%s\n"
                     "bt_button_osmo=%s\n"
                     "loop_mode=%s\n"
                     "volume=%d\n"
                     "hud_toast=%s\n"
                     "music_folder=%s\n",
                     c->auto_start ? "true" : "false",
                     MP_TRIG_OPTS[c->quick_trigger % MP_NTRIG_OPTS],
                     MP_OUT_OPTS[c->audio_output % MP_NOUT_OPTS],
                     c->embed_dvr ? "true" : "false",
                     MP_DVR_OPTS[c->dvr_file_mode % MP_NDVR_OPTS],
                     MP_BTN_OPTS[c->bt_button_osmo % MP_NBTN_OPTS],
                     MP_LOOP_OPTS[c->loop_mode % MP_NLOOP_OPTS],
                     c->volume,
                     c->hud_toast ? "true" : "false",
                     c->music_folder);
    if (n <= 0 || (size_t)n >= sizeof buf) return -1;
    char tmp[MP_PATH_MAX + 32];
    if (snprintf(tmp, sizeof tmp, "%s.%d.tmp", path, (int)getpid()) >= (int)sizeof tmp) return -1;
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return -1;
    ssize_t w = write(fd, buf, (size_t)n);
    int cr = close(fd);
    if (w != n || cr < 0 || rename(tmp, path) < 0) {
        unlink(tmp);
        return -1;
    }
    return 0;
}

/* ---- Audio Track Scanner (Alphabetical A->Z) ------------------------------ */

typedef struct {
    char     title[MP_TITLE_MAX];
    char     path[MP_PATH_MAX];
    int      fmt;          /* MP_FMT_* */
    uint64_t size_bytes;
} mp_track;

typedef struct {
    int      count;
    mp_track items[MP_MAX_TRACKS];
} mp_playlist;

static inline int mp_detect_format(const char *name)
{
    if (!name) return MP_FMT_UNKNOWN;
    const char *dot = strrchr(name, '.');
    if (!dot) return MP_FMT_UNKNOWN;
    if (!strcasecmp(dot, ".m4a") || !strcasecmp(dot, ".mp4")) return MP_FMT_M4A;
    if (!strcasecmp(dot, ".mp3")) return MP_FMT_MP3;
    if (!strcasecmp(dot, ".wav")) return MP_FMT_WAV;
    if (!strcasecmp(dot, ".aac")) return MP_FMT_AAC;
    return MP_FMT_UNKNOWN;
}

static inline void mp_clean_title(const char *filename, char *out, size_t cap)
{
    if (!filename || !cap) return;
    const char *dot = strrchr(filename, '.');
    size_t len = dot && dot > filename ? (size_t)(dot - filename) : strlen(filename);
    if (len >= cap) len = cap - 1;
    size_t j = 0;
    for (size_t i = 0; i < len && j + 1 < cap; i++) {
        char ch = filename[i];
        out[j++] = (ch == '_') ? ' ' : ch;
    }
    out[j] = '\0';
}

static inline int mp_track_cmp(const void *a, const void *b)
{
    const mp_track *x = (const mp_track *)a;
    const mp_track *y = (const mp_track *)b;
    int c = strcasecmp(x->title, y->title);
    if (c != 0) return c;
    return strcmp(x->path, y->path);
}

static inline int mp_playlist_has_path(const mp_playlist *pl, const char *path)
{
    for (int i = 0; i < pl->count; i++)
        if (!strcmp(pl->items[i].path, path)) return 1;
    return 0;
}

static inline void mp_scan_dir_depth(const char *dir, mp_playlist *pl, int depth)
{
    if (!dir || !*dir || !pl || depth > 2 || pl->count >= MP_MAX_TRACKS) return;
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) && pl->count < MP_MAX_TRACKS) {
        if (e->d_name[0] == '.') continue;
        char full[MP_PATH_MAX];
        if (snprintf(full, sizeof full, "%s/%s", dir, e->d_name) >= (int)sizeof full) continue;
        struct stat st;
        if (stat(full, &st) < 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (depth < 2) mp_scan_dir_depth(full, pl, depth + 1);
            continue;
        }
        if (!S_ISREG(st.st_mode) || st.st_size < 128) continue;
        int fmt = mp_detect_format(e->d_name);
        if (fmt == MP_FMT_UNKNOWN) continue;
        if (mp_playlist_has_path(pl, full)) continue;
        mp_track *t = &pl->items[pl->count++];
        mp_clean_title(e->d_name, t->title, sizeof t->title);
        snprintf(t->path, sizeof t->path, "%s", full);
        t->fmt = fmt;
        t->size_bytes = (uint64_t)st.st_size;
    }
    closedir(d);
}

static inline void mp_scan_dirs(const char *const *dirs, int ndirs, mp_playlist *pl)
{
    memset(pl, 0, sizeof *pl);
    for (int i = 0; i < ndirs; i++)
        if (dirs[i] && *dirs[i]) mp_scan_dir_depth(dirs[i], pl, 0);
    if (pl->count > 1)
        qsort(pl->items, (size_t)pl->count, sizeof pl->items[0], mp_track_cmp);
}

/* ---- Joystick DOWN Quick-Drawer Trigger Detector -------------------------- */

#define MP_DOUBLE_TAP_MS 450
#define MP_HOLD_MS       500
#define MP_COOLDOWN_MS   900

typedef struct {
    int     down_held;
    int64_t down_since_ms;
    int     hold_fired;
    int64_t last_tap_ms;
    int64_t last_fire_ms;
} mp_down_trigger;

static inline void mp_trigger_reset(mp_down_trigger *t)
{
    memset(t, 0, sizeof *t);
}

/* Feed key press (value=1) / release (value=0) for TG_KEY_DOWN_CODE.
 * Returns 1 if the Quick Music Drawer should open now. */
static inline int mp_trigger_key(mp_down_trigger *t, int mode, int value, int64_t now_ms)
{
    if (mode == MP_TRIG_OFF) {
        t->down_held = 0;
        t->hold_fired = 0;
        return 0;
    }
    if (value == 1) {
        t->down_held = 1;
        t->down_since_ms = now_ms;
        t->hold_fired = 0;
        if (now_ms - t->last_fire_ms < MP_COOLDOWN_MS) return 0;
        if (mode == MP_TRIG_SINGLE) {
            t->last_fire_ms = now_ms;
            t->hold_fired = 1;
            return 1;
        }
        /* MP_TRIG_DOUBLE_HOLD: check if this is the 2nd tap within MP_DOUBLE_TAP_MS */
        if (t->last_tap_ms > 0 && (now_ms - t->last_tap_ms) <= MP_DOUBLE_TAP_MS) {
            t->last_tap_ms = 0;
            t->last_fire_ms = now_ms;
            t->hold_fired = 1;
            return 1;
        }
        t->last_tap_ms = now_ms;
        return 0;
    } else if (value == 0) {
        t->down_held = 0;
        t->hold_fired = 0;
        return 0;
    }
    return 0;
}

/* Call periodically (e.g. every 50 ms) while polling input to detect Hold >= 500 ms. */
static inline int mp_trigger_tick(mp_down_trigger *t, int mode, int64_t now_ms)
{
    if (mode != MP_TRIG_DOUBLE_HOLD || !t->down_held || t->hold_fired) return 0;
    if (now_ms - t->last_fire_ms < MP_COOLDOWN_MS) return 0;
    if (now_ms - t->down_since_ms >= MP_HOLD_MS) {
        t->hold_fired = 1;
        t->last_tap_ms = 0;
        t->last_fire_ms = now_ms;
        return 1;
    }
    return 0;
}

/* ---- Live State Serialization --------------------------------------------- */

typedef struct {
    int  playing;        /* 0=stopped, 1=playing, 2=paused */
    int  track_idx;
    int  track_count;
    int  pos_ms;
    int  dur_ms;
    int  volume;
    int  embed_dvr;
    int  dvr_recording;
    int  muxing;
    char output_name[24];  /* "BT", "USB-C", "DVR", "Idle" */
    char title[MP_TITLE_MAX];
    char fmt[8];
    char last_mux[96];
} mp_live_state;

static inline void mp_state_parse(const char *text, mp_live_state *s)
{
    memset(s, 0, sizeof *s);
    s->track_idx = -1;
    snprintf(s->output_name, sizeof s->output_name, "Idle");
    if (!text) return;
    for (const char *l = text; l && *l; ) {
        const char *nl = strchr(l, '\n');
        size_t len = nl ? (size_t)(nl - l) : strlen(l);
        if (len && l[len - 1] == '\r') len--;
        const char *eq = memchr(l, '=', len);
        if (eq && eq > l) {
            char k[32], v[128];
            size_t kl = (size_t)(eq - l), vl = len - kl - 1;
            if (kl < sizeof k) {
                memcpy(k, l, kl); k[kl] = '\0';
                if (vl >= sizeof v) vl = sizeof v - 1;
                memcpy(v, eq + 1, vl); v[vl] = '\0';
                if (!strcmp(k, "playing")) s->playing = atoi(v);
                else if (!strcmp(k, "track_idx")) s->track_idx = atoi(v);
                else if (!strcmp(k, "track_count")) s->track_count = atoi(v);
                else if (!strcmp(k, "pos_ms")) s->pos_ms = atoi(v);
                else if (!strcmp(k, "dur_ms")) s->dur_ms = atoi(v);
                else if (!strcmp(k, "volume")) s->volume = atoi(v);
                else if (!strcmp(k, "embed_dvr")) s->embed_dvr = atoi(v);
                else if (!strcmp(k, "dvr_recording")) s->dvr_recording = atoi(v);
                else if (!strcmp(k, "muxing")) s->muxing = atoi(v);
                else if (!strcmp(k, "output")) snprintf(s->output_name, sizeof s->output_name, "%s", v);
                else if (!strcmp(k, "title")) snprintf(s->title, sizeof s->title, "%s", v);
                else if (!strcmp(k, "fmt")) snprintf(s->fmt, sizeof s->fmt, "%s", v);
                else if (!strcmp(k, "last_mux")) snprintf(s->last_mux, sizeof s->last_mux, "%s", v);
            }
        }
        l = nl ? nl + 1 : NULL;
    }
}

static inline void mp_fmt_mmss(char *out, size_t n, int ms)
{
    if (ms < 0) ms = 0;
    int s = ms / 1000;
    snprintf(out, n, "%02d:%02d", s / 60, s % 60);
}

/* ---- Find Newest DJI DVR Video in DCIM ------------------------------------ */

static inline int mp_is_dvr_video(const char *name)
{
    size_t l = strlen(name);
    if (l < 5) return 0;
    if (strstr(name, "_MUSIC.") || strstr(name, "_music.")) return 0;
    const char *ext = name + l - 4;
    return !strcasecmp(ext, ".mp4") || !strcasecmp(ext, ".mov");
}

/* Finds the newest regular .MP4/.MOV inside dcim_root (or 1-level subfolders like DJI_001)
 * whose mtime >= min_mtime. Returns 1 if found, 0 otherwise. */
static inline int mp_find_newest_dvr(const char *dcim_root, time_t min_mtime,
                                     char *out_path, size_t out_cap)
{
    if (!dcim_root || !*dcim_root || !out_path || !out_cap) return 0;
    out_path[0] = '\0';
    time_t best_t = 0;
    int found = 0;

    DIR *top = opendir(dcim_root);
    if (!top) return 0;
    struct dirent *d;
    while ((d = readdir(top))) {
        if (d->d_name[0] == '.') continue;
        char sub[MP_PATH_MAX];
        if (snprintf(sub, sizeof sub, "%s/%s", dcim_root, d->d_name) >= (int)sizeof sub) continue;
        struct stat st;
        if (stat(sub, &st) < 0) continue;
        if (S_ISREG(st.st_mode) && mp_is_dvr_video(d->d_name)) {
            if (st.st_size > 4096 && st.st_mtime >= min_mtime && (!found || st.st_mtime >= best_t)) {
                best_t = st.st_mtime;
                snprintf(out_path, out_cap, "%s", sub);
                found = 1;
            }
            continue;
        }
        if (!S_ISDIR(st.st_mode)) continue;
        DIR *sd = opendir(sub);
        if (!sd) continue;
        struct dirent *e;
        while ((e = readdir(sd))) {
            if (e->d_name[0] == '.' || !mp_is_dvr_video(e->d_name)) continue;
            char fp[MP_PATH_MAX];
            if (snprintf(fp, sizeof fp, "%s/%s", sub, e->d_name) >= (int)sizeof fp) continue;
            struct stat fst;
            if (stat(fp, &fst) < 0 || !S_ISREG(fst.st_mode) || fst.st_size <= 4096) continue;
            if (fst.st_mtime >= min_mtime && (!found || fst.st_mtime >= best_t)) {
                best_t = fst.st_mtime;
                snprintf(out_path, out_cap, "%s", fp);
                found = 1;
            }
        }
        closedir(sd);
    }
    closedir(top);
    return found;
}

/* Build output path: /path/DJI_0042.MP4 -> /path/DJI_0042_MUSIC.MP4 (or .WAV for wav fallback). */
static inline void mp_build_dvr_out_path(const char *video_path, const char *suffix_ext,
                                         char *out, size_t cap)
{
    const char *slash = strrchr(video_path, '/');
    const char *dot = strrchr(video_path, '.');
    if (dot && (!slash || dot > slash)) {
        size_t base_len = (size_t)(dot - video_path);
        snprintf(out, cap, "%.*s%s", (int)base_len, video_path, suffix_ext);
    } else {
        snprintf(out, cap, "%s%s", video_path, suffix_ext);
    }
}

#endif /* MP_MUSIC_LOGIC_H */
