/*
 * launcher_logic.h — pure C11 logic for G3 Boot Launcher (config read/write,
 * live personalization option catalogs, FPV Lap Timer, Pre-Flight Checklist,
 * 5.8 GHz Analog scan-results parser, and MicroSD DVR media scanner).
 *
 * Header-only so host unit tests exercise the exact code compiled for Goggles 3.
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef CL_LAUNCHER_LOGIC_H
#define CL_LAUNCHER_LOGIC_H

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

/* ---- Synchronized Live Option Catalogs ------------------------------------ */

static const char *const CL_THEMES[] = {
    "Fusion Emerald", "Material You", "Antigravity", "macOS Sequoia",
    "PlayStation PS5", "VisionOS Glass", "Steam Deck", "Raven Crimson",
    "Cyberpunk Neon", "Tactical Amber", "OLED Pure Black", "Arctic Blue",
    "Retro 95", "Tinkerglass",
};
#define CL_NTHEMES ((int)(sizeof CL_THEMES / sizeof CL_THEMES[0]))

static const char *const CL_SHAPES[] = {
    "Theme default", "Rounded", "Sharp", "Retro bevel",
};
#define CL_NSHAPES ((int)(sizeof CL_SHAPES / sizeof CL_SHAPES[0]))

static const char *const CL_WALLPAPERS[] = {
    "tinkerglass", "Fusion", "Cockpit", "Carbon", "Cyber", "Crimson",
    "Stealth", "Aurora", "Stars", "Contours", "My picture", "DJI picture",
};
#define CL_NWALLPAPERS ((int)(sizeof CL_WALLPAPERS / sizeof CL_WALLPAPERS[0]))

static const char *const CL_SOUNDS[] = {
    "Original", "Soft click", "Chime", "Bubble", "Wood", "Tick",
    "Fusion", "Cyber", "Retro", "Tactical", "Off",
};
#define CL_NSOUNDS ((int)(sizeof CL_SOUNDS / sizeof CL_SOUNDS[0]))

static const char *const CL_BOOT_SOUNDS[] = {
    "Off", "Fusion rise", "Raven pulse", "Retro power-up", "Cockpit ready", "Soft chime",
};
#define CL_NBOOT_SOUNDS ((int)(sizeof CL_BOOT_SOUNDS / sizeof CL_BOOT_SOUNDS[0]))

static const char *const CL_OSD_FONTS[] = {
    "auto", "dji", "inav", "betaflight", "clarity", "default",
    "bold", "digital", "large", "vision", "atkinson", "uploaded",
};
#define CL_NOSD_FONTS ((int)(sizeof CL_OSD_FONTS / sizeof CL_OSD_FONTS[0]))

static const char *const CL_OSD_ICONS[] = {
    "auto", "dji", "inav", "betaflight",
};
#define CL_NOSD_ICONS ((int)(sizeof CL_OSD_ICONS / sizeof CL_OSD_ICONS[0]))

static const char *const CL_GOGGLES_FONTS[] = {
    "dji", "inav", "atkinson", "uploaded",
};
#define CL_NGOGGLES_FONTS ((int)(sizeof CL_GOGGLES_FONTS / sizeof CL_GOGGLES_FONTS[0]))

static const char *const CL_GEST_MODES[] = {
    "Double gesture", "Hold (0.6 s)", "Single flick",
};
#define CL_NGEST_MODES ((int)(sizeof CL_GEST_MODES / sizeof CL_GEST_MODES[0]))

static const char *const CL_GEST_ACTIONS[] = {
    "Off", "Telemetry HUD", "Toggle Record", "Quick Mute", "Real View", "Open Console", "Osmo Action 6 REC", "Music Play/Pause", "Music Next Track",
};
#define CL_NGEST_ACTIONS ((int)(sizeof CL_GEST_ACTIONS / sizeof CL_GEST_ACTIONS[0]))

static const char *const CL_TABS[] = {
    "Launch", "Personalize", "Lap Timer", "Checklist", "5.8G Spectrum", "Media", "System",
};
#define CL_NTABS ((int)(sizeof CL_TABS / sizeof CL_TABS[0]))

static inline int cl_find_option(const char *const *opts, int n, const char *val, int dflt) {
    if (!val || !*val) return dflt;
    for (int i = 0; i < n; i++)
        if (!strcmp(opts[i], val)) return i;
    return dflt;
}

static inline int cl_step_wrap(int cur, int n, int dir) {
    if (n <= 0) return 0;
    return (cur + dir + n) % n;
}

static inline int cl_str_cmp_ci(const char *a, const char *b) {
    const char *sa = a ? a : "";
    const char *sb = b ? b : "";
    int c = strcasecmp(sa, sb);
    return c ? c : strcmp(sa, sb);
}

/* ---- Atomic key=value Config Helpers -------------------------------------- */

static inline int cl_conf_get(const char *path, const char *key, char *out, size_t cap, const char *dflt) {
    if (out && cap) snprintf(out, cap, "%s", dflt ? dflt : "");
    if (!path || !key || !out || !cap) return 0;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    char buf[8192];
    ssize_t n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0) return 0;
    buf[n] = 0;
    size_t klen = strlen(key);
    int found = 0;
    for (const char *l = buf; l && *l; ) {
        const char *nl = strchr(l, '\n');
        size_t len = nl ? (size_t)(nl - l) : strlen(l);
        if (len && l[len - 1] == '\r') len--;
        if (len > klen && !memcmp(l, key, klen) && l[klen] == '=') {
            size_t vn = len - klen - 1;
            if (vn >= cap) vn = cap - 1;
            memcpy(out, l + klen + 1, vn);
            out[vn] = 0;
            found = 1;
        }
        l = nl ? nl + 1 : NULL;
    }
    return found;
}

/* Atomically replace or append key=value in a .conf file, preserving all other lines. */
static inline int cl_conf_set(const char *path, const char *key, const char *val) {
    if (!path || !key || !val) return -1;
    char cur[8192];
    cur[0] = 0;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        ssize_t n = read(fd, cur, sizeof cur - 1);
        close(fd);
        cur[n > 0 ? n : 0] = 0;
    }

    char out[8192 + 256];
    size_t o = 0, klen = strlen(key);
    int replaced = 0, ok = 1;

    for (const char *l = cur; ok && l && *l; ) {
        const char *nl = strchr(l, '\n');
        size_t len = nl ? (size_t)(nl - l) : strlen(l);
        if (len && l[len - 1] == '\r') len--;
        if (len == 0 && !nl) break;
        if (len > klen && !memcmp(l, key, klen) && l[klen] == '=') {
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
    if (!ok) return -1;

    char tmp[320];
    if (snprintf(tmp, sizeof tmp, "%s.%d.tmp", path, (int)getpid()) >= (int)sizeof tmp) return -1;
    int wfd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (wfd < 0) return -1;
    ssize_t wr = write(wfd, out, o);
    int cr = close(wfd);
    if (wr != (ssize_t)o || cr < 0 || rename(tmp, path) < 0) {
        unlink(tmp);
        return -1;
    }
    return 0;
}

/* ---- FPV Lap Timer State Machine ------------------------------------------ */

#define CL_MAX_LAPS 32

typedef struct cl_timer {
    int running;
    int64_t lap_start_ms;
    int64_t paused_elapsed_ms;
    int64_t total_ms;
    int nlaps;
    int64_t laps[CL_MAX_LAPS];
} cl_timer;

static inline void cl_timer_reset(cl_timer *t) {
    memset(t, 0, sizeof *t);
}

static inline int64_t cl_timer_current_ms(const cl_timer *t, int64_t now_ms) {
    if (!t->running) return t->paused_elapsed_ms;
    int64_t d = now_ms - t->lap_start_ms;
    return t->paused_elapsed_ms + (d > 0 ? d : 0);
}

static inline void cl_timer_start_or_lap(cl_timer *t, int64_t now_ms) {
    if (!t->running) {
        t->running = 1;
        t->lap_start_ms = now_ms;
        return;
    }
    int64_t lap = cl_timer_current_ms(t, now_ms);
    if (lap < 50) return; /* debounce double click < 50 ms */
    if (t->nlaps < CL_MAX_LAPS) {
        t->laps[t->nlaps++] = lap;
    } else {
        memmove(&t->laps[0], &t->laps[1], (CL_MAX_LAPS - 1) * sizeof t->laps[0]);
        t->laps[CL_MAX_LAPS - 1] = lap;
    }
    t->total_ms += lap;
    t->paused_elapsed_ms = 0;
    t->lap_start_ms = now_ms;
}

static inline void cl_timer_toggle_pause(cl_timer *t, int64_t now_ms) {
    if (t->running) {
        t->paused_elapsed_ms = cl_timer_current_ms(t, now_ms);
        t->running = 0;
    } else if (t->paused_elapsed_ms > 0 || t->nlaps > 0) {
        t->running = 1;
        t->lap_start_ms = now_ms;
    }
}

static inline int cl_timer_best_idx(const cl_timer *t) {
    int best = -1;
    for (int i = 0; i < t->nlaps; i++)
        if (best < 0 || t->laps[i] < t->laps[best]) best = i;
    return best;
}

static inline int64_t cl_timer_avg_ms(const cl_timer *t) {
    if (t->nlaps <= 0) return 0;
    int64_t sum = 0;
    for (int i = 0; i < t->nlaps; i++) sum += t->laps[i];
    return sum / t->nlaps;
}

static inline void cl_fmt_lap(char *out, size_t n, int64_t ms) {
    if (ms < 0) ms = 0;
    int64_t cs = (ms / 10) % 100;
    int64_t sec = (ms / 1000) % 60;
    int64_t min = ms / 60000;
    snprintf(out, n, "%02lld:%02lld.%02lld", (long long)min, (long long)sec, (long long)cs);
}

/* ---- Pre-Flight FPV Checklist --------------------------------------------- */

#define CL_CHECK_MANUAL 6
#define CL_CHECK_TOTAL  8 /* 2 auto HW checks + 6 manual checks */

static const char *const CL_CHECK_LABELS[CL_CHECK_MANUAL] = {
    "LiPo battery & straps",
    "Props & motor nuts tight",
    "VTX & RX antennas seated",
    "VTX band, channel & power",
    "Arm & failsafe switches",
    "DVR & OSD ready",
};

static const char *const CL_CHECK_DETAILS[CL_CHECK_MANUAL] = {
    "Cell voltage balanced, XT60 & balance lead clear of props",
    "Correct spin direction, zero cracked blades",
    "Never power VTX without SMA/UFL antenna connected",
    "Confirm clean frequency and race/freestyle output power",
    "Radio linked, pre-arm / arm switch verified disarmed",
    "Recording mode verified and camera lens clean",
};

typedef struct cl_checklist {
    int manual[CL_CHECK_MANUAL];
} cl_checklist;

static inline int cl_checklist_done_count(const cl_checklist *c, int batt_ok, int sd_ok) {
    int n = (batt_ok ? 1 : 0) + (sd_ok ? 1 : 0);
    for (int i = 0; i < CL_CHECK_MANUAL; i++) n += c->manual[i] ? 1 : 0;
    return n;
}

/* ---- 5.8 GHz Analog Scan Results Parser ----------------------------------- */

#define CL_SCAN_MAX 88

typedef struct cl_scan_entry {
    char band;
    int ch;
    int freq_mhz;
    int dbm;
    int hit;
} cl_scan_entry;

typedef struct cl_scan_list {
    int n;
    int hits;
    cl_scan_entry e[CL_SCAN_MAX];
} cl_scan_list;

static inline int cl_scan_cmp(const void *a, const void *b) {
    const cl_scan_entry *x = (const cl_scan_entry *)a;
    const cl_scan_entry *y = (const cl_scan_entry *)b;
    if (x->hit != y->hit) return y->hit - x->hit;
    if (x->dbm != y->dbm) return y->dbm - x->dbm;
    return x->freq_mhz - y->freq_mhz;
}

/* Parse mods/analog scan-results.txt:
 * "band ch freq nf rms [rms3 pk2 pk3] est_dbm hit" (last two cols are always est_dbm & hit). */
static inline void cl_scan_parse(const char *text, cl_scan_list *out) {
    memset(out, 0, sizeof *out);
    if (!text) return;
    for (const char *l = text; l && *l; ) {
        const char *nl = strchr(l, '\n');
        size_t len = nl ? (size_t)(nl - l) : strlen(l);
        if (len > 4 && len < 160 && l[0] != '#') {
            char line[164];
            memcpy(line, l, len);
            line[len] = 0;
            char *toks[12];
            int nt = 0;
            char *save = NULL;
            for (char *p = strtok_r(line, " \t\r", &save); p && nt < 12; p = strtok_r(NULL, " \t\r", &save))
                toks[nt++] = p;
            if (nt >= 7 && strlen(toks[0]) == 1 && toks[0][0] >= 'A' && toks[0][0] <= 'Z') {
                int ch = atoi(toks[1]);
                int freq = atoi(toks[2]);
                int dbm = atoi(toks[nt - 2]);
                int hit = atoi(toks[nt - 1]) != 0;
                if (ch >= 1 && ch <= 8 && freq >= 5000 && freq <= 6100) {
                    int idx = -1;
                    for (int i = 0; i < out->n; i++)
                        if (out->e[i].band == toks[0][0] && out->e[i].ch == ch) { idx = i; break; }
                    if (idx < 0 && out->n < CL_SCAN_MAX) idx = out->n++;
                    if (idx >= 0) {
                        out->e[idx] = (cl_scan_entry){ toks[0][0], ch, freq, dbm, hit };
                    }
                }
            }
        }
        l = nl ? nl + 1 : NULL;
    }
    for (int i = 0; i < out->n; i++) out->hits += out->e[i].hit;
    if (out->n > 1) qsort(out->e, (size_t)out->n, sizeof out->e[0], cl_scan_cmp);
}

static inline int cl_dbm_to_pct(int dbm) {
    if (dbm <= -95) return 5;
    if (dbm >= -40) return 100;
    return 5 + (dbm + 95) * 95 / 55;
}

/* Standard Raceband 5.8 GHz channels for reference when no scan exists */
static const int CL_RACEBAND_MHZ[8] = { 5658, 5695, 5732, 5769, 5806, 5843, 5880, 5917 };

/* ---- MicroSD DVR Media Scanner -------------------------------------------- */

#define CL_MEDIA_MAX 24

typedef struct cl_media_item {
    char name[64];
    char folder[32];
    char full_path[256];
    unsigned long long bytes;
    time_t mtime;
} cl_media_item;

typedef struct cl_media_list {
    int n;
    int total_clips;
    unsigned long long total_bytes;
    cl_media_item items[CL_MEDIA_MAX];
} cl_media_list;

static inline int cl_media_cmp(const void *a, const void *b) {
    const cl_media_item *x = (const cl_media_item *)a;
    const cl_media_item *y = (const cl_media_item *)b;
    if (x->mtime != y->mtime) return x->mtime < y->mtime ? 1 : -1;
    return strcmp(y->name, x->name);
}

static inline int cl_has_video_ext(const char *name) {
    size_t l = strlen(name);
    if (l < 5) return 0;
    const char *e = name + l - 4;
    return !strcasecmp(e, ".mov") || !strcasecmp(e, ".mp4");
}

static inline void cl_media_insert(cl_media_list *out, const char *name, const char *folder,
                                   const char *full_path, unsigned long long bytes, time_t mtime) {
    out->total_clips++;
    out->total_bytes += bytes;
    int slot = -1;
    if (out->n < CL_MEDIA_MAX) {
        slot = out->n++;
    } else {
        int oldest = 0;
        for (int i = 1; i < out->n; i++) {
            if (out->items[i].mtime < out->items[oldest].mtime ||
                (out->items[i].mtime == out->items[oldest].mtime &&
                 strcmp(out->items[i].name, out->items[oldest].name) < 0)) {
                oldest = i;
            }
        }
        if (mtime > out->items[oldest].mtime ||
            (mtime == out->items[oldest].mtime && strcmp(name, out->items[oldest].name) > 0)) {
            slot = oldest;
        }
    }
    if (slot < 0) return;
    cl_media_item *it = &out->items[slot];
    snprintf(it->name, sizeof it->name, "%.63s", name);
    snprintf(it->folder, sizeof it->folder, "%.31s", folder);
    snprintf(it->full_path, sizeof it->full_path, "%.255s", full_path);
    it->bytes = bytes;
    it->mtime = mtime;
}

static inline void cl_media_scan(const char *dcim_root, cl_media_list *out) {
    memset(out, 0, sizeof *out);
    if (!dcim_root || !*dcim_root) return;
    DIR *top = opendir(dcim_root);
    if (!top) return;
    struct dirent *d;
    while ((d = readdir(top))) {
        if (d->d_name[0] == '.') continue;
        char sub[220];
        snprintf(sub, sizeof sub, "%.160s/%.50s", dcim_root, d->d_name);
        struct stat sst;
        if (stat(sub, &sst) < 0) continue;
        if (S_ISREG(sst.st_mode) && cl_has_video_ext(d->d_name)) {
            cl_media_insert(out, d->d_name, "DCIM", sub, (unsigned long long)sst.st_size, sst.st_mtime);
            continue;
        }
        if (!S_ISDIR(sst.st_mode)) continue;
        DIR *sd = opendir(sub);
        if (!sd) continue;
        struct dirent *e;
        while ((e = readdir(sd))) {
            if (e->d_name[0] == '.' || !cl_has_video_ext(e->d_name)) continue;
            char fp[256];
            snprintf(fp, sizeof fp, "%.185s/%.63s", sub, e->d_name);
            struct stat fst;
            if (stat(fp, &fst) < 0 || !S_ISREG(fst.st_mode)) continue;
            cl_media_insert(out, e->d_name, d->d_name, fp, (unsigned long long)fst.st_size, fst.st_mtime);
        }
        closedir(sd);
    }
    closedir(top);
    if (out->n > 1) qsort(out->items, (size_t)out->n, sizeof out->items[0], cl_media_cmp);
}

static inline void cl_fmt_size(char *out, size_t n, unsigned long long bytes) {
    static const char *const u[] = { "B", "KB", "MB", "GB", "TB" };
    double v = (double)bytes;
    int i = 0;
    while (v >= 1024.0 && i < 4) { v /= 1024.0; i++; }
    snprintf(out, n, i && v < 10.0 ? "%.1f %s" : "%.0f %s", v, u[i]);
}

#endif /* CL_LAUNCHER_LOGIC_H */
