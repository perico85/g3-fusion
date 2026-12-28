/*
 * flight_log.h — SD card CSV flight logger for G3 Fusion Analog FPV:
 * <card>/G3FUSION/FUSION_<YYYYMMDD_HHMMSS>.CSV, one file per analog session, only while a card is present.
 *
 * Adapted from Raven's flight_log.h (Twotoz, AGPL-3.0-or-later):
 * - Double-forked low-priority helper process (nice 19, no open file descriptors on the card between flushes)
 *   communicating over a non-blocking SOCK_SEQPACKET socketpair so slow or removed SD cards can NEVER block
 *   or terminate analog_view.
 * - One telemetry row per second plus instant event rows: start, end, channel, lock_lost, lock_back,
 *   rec_start, rec_stop, settings, restart.
 * - Automatically pairs every row during DVR recording with the active DCIM/<folder>/DJI_nnnn.MOV file and
 *   exact dvr_s offset via <analog_dir>/dvr.rec (name-ordered, immune to goggles RTC clock rollbacks).
 * - Reserves >= 64 MiB free space on the SD card for DJI's DVR; opens, appends, fsyncs, and immediately closes
 *   every FL_FLUSH_MS (5 s) so a sudden battery disconnect loses at most a few seconds.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef TG_ANALOG_FLIGHT_LOG_H
#define TG_ANALOG_FLIGHT_LOG_H

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../dcim.h"

#ifndef FL_MOUNTS
#define FL_MOUNTS "/proc/mounts"
#endif
#ifndef FL_THERMAL
#define FL_THERMAL "/sys/class/thermal"
#endif
#ifndef FL_DIR_NAME
#define FL_DIR_NAME "G3FUSION"
#endif
#ifndef FL_FILE_PREFIX
#define FL_FILE_PREFIX "FUSION"
#endif
#define FL_ROW_MS     1000
#define FL_FLUSH_MS   5000
#define FL_NAME_TRIES 10
#define FL_FREE_MIN   (64ull << 20)
#define FL_HEADER     "time,session_s,event,dvr_file,dvr_s,channel,mhz,standard,lock_pct,signal_db,signal_min_db," \
                      "ant1,ant2,ant3,ant4,gain_db,snr_db,clicks,fields,shown,lost_pct,bw_mhz,temp_c,info\n"

struct fl_sample {
    int32_t  mhz;
    int32_t  signal_db;
    int32_t  gain_db;
    int32_t  snr_cdb;       /* picture SNR in centi-dB (e.g. 3450 = 34.5 dB) */
    uint32_t clicks;        /* cumulative repaired FM clicks */
    uint32_t fields;        /* cumulative decoded fields */
    uint32_t shown;         /* cumulative displayed fields */
    uint32_t restarts;      /* cumulative radio stream restarts */
    uint16_t lost_bp;       /* lost samples in basis points (0..10000 = 0.00..100.00%) */
    uint8_t  lock;          /* 1 = video locked, 0 = lost */
    uint8_t  std;           /* 1 = NTSC, 2 = PAL, 0 = unknown */
    uint8_t  bw_mhz;        /* 10 or 20 */
    uint8_t  ant[4];        /* antenna share 0..100 */
    char     channel[8];    /* e.g. "R4" */
    char     settings[96];  /* compact live DSP settings string */
};

struct fl_log {
    char dvr_path[256];
    char name[64];
    char setup[160], settings[96];
    char buf[16384];
    size_t len;
    int64_t start_ms, row_ms, flush_ms;
    struct fl_sample s;
    int have, n, locked, min_db;
    int64_t rec_ms, name_ms;
    int name_tries;
    char dvr[DCIM_NAME], last_dvr[DCIM_NAME];
};

static int64_t fl_ms(clockid_t clk)
{
    struct timespec ts;
    clock_gettime(clk, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static int fl_card(char *out, size_t n)
{
    static const char *const types[] = { "vfat", "exfat", "sdfat", "texfat", "fuseblk", "ntfs" };
    char line[1024], dev[256], dir[256], type[32], opt[8], dcim[300];
    int found = 0;
    FILE *f = fopen(FL_MOUNTS, "re");
    while (f && !found && fgets(line, sizeof line, f)) {
        if (sscanf(line, "%255s %255s %31s %7s", dev, dir, type, opt) != 4 || strncmp(opt, "rw", 2)) continue;
        int fat = !strcmp(dir, DCIM_CARD);
        for (size_t i = 0; i < sizeof types / sizeof types[0]; i++) fat |= !strcmp(type, types[i]);
        if (!fat) continue;
        struct stat st;
        snprintf(dcim, sizeof dcim, "%s/DCIM", dir);
        if (strcmp(dir, DCIM_CARD) && strncmp(dev, "/dev/block/vold/", 16) && (stat(dcim, &st) < 0 || !S_ISDIR(st.st_mode))) continue;
        snprintf(out, n, "%s", dir);
        found = 1;
    }
    if (f) fclose(f);
    return found;
}

static void fl_find_dvr(struct fl_log *l)
{
    char card[256], dcim[300], last[DCIM_NAME] = "";
    if (!fl_card(card, sizeof card)) return;
    snprintf(dcim, sizeof dcim, "%s/DCIM", card);
    if (dcim_list(dcim, l->last_dvr, NULL, 0, last) > 0) memcpy(l->dvr, last, sizeof l->dvr);
}

static void fl_before_dvr(struct fl_log *l)
{
    char card[256], dcim[300];
    l->last_dvr[0] = 0;
    if (!fl_card(card, sizeof card)) return;
    snprintf(dcim, sizeof dcim, "%s/DCIM", card);
    (void)dcim_list(dcim, "", NULL, 0, l->last_dvr);
}

static void fl_flush(struct fl_log *l)
{
    char card[256], path[400];
    struct statvfs vfs;
    const size_t len = l->len;
    l->flush_ms = fl_ms(CLOCK_MONOTONIC);
    l->len = 0;
    if (!len || !fl_card(card, sizeof card)) return;
    if (statvfs(card, &vfs) < 0 || (uint64_t)vfs.f_bavail * vfs.f_frsize < FL_FREE_MIN) return;
    snprintf(path, sizeof path, "%s/" FL_DIR_NAME, card);
    mkdir(path, 0775);
    snprintf(path, sizeof path, "%s/" FL_DIR_NAME "/%s", card, l->name);
    const int fd = open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0664);
    if (fd < 0) return;
    struct stat st;
    int ok = 1;
    if (fstat(fd, &st) == 0 && st.st_size == 0)
        ok = write(fd, FL_HEADER, sizeof FL_HEADER - 1) == (ssize_t)sizeof FL_HEADER - 1;
    if (ok && write(fd, l->buf, len) == (ssize_t)len) (void)fsync(fd);
    close(fd);
}

__attribute__((format(printf, 2, 3)))
static void fl_put(struct fl_log *l, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(l->buf + l->len, sizeof l->buf - l->len, fmt, ap);
    va_end(ap);
    if (n > 0) l->len += (size_t)n < sizeof l->buf - l->len ? (size_t)n : sizeof l->buf - l->len - 1;
}

static int fl_temp(void)
{
    int most = 0;
    for (int i = 0; i < 32; i++) {
        char p[320], t[24] = "";
        snprintf(p, sizeof p, "%s/thermal_zone%d/temp", FL_THERMAL, i);
        const int fd = open(p, O_RDONLY | O_CLOEXEC);
        if (fd < 0) continue;
        if (read(fd, t, sizeof t - 1) > 0) {
            int v = atoi(t);
            if (v >= 1000) v /= 1000;
            if (v > most && v < 150) most = v;
        }
        close(fd);
    }
    return most;
}

static void fl_row(struct fl_log *l, const char *event, const char *info)
{
    if (l->len > sizeof l->buf - 1024) fl_flush(l);
    const int64_t now = fl_ms(CLOCK_MONOTONIC), wall = fl_ms(CLOCK_REALTIME);
    const time_t sec = (time_t)(wall / 1000);
    struct tm tm;
    char when[32] = "";
    if (localtime_r(&sec, &tm)) strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", &tm);
    fl_put(l, "%s.%03d,%.1f,%s,%s,", when, (int)(wall % 1000), (double)(now - l->start_ms) / 1000.0, event, l->dvr);
    if (l->rec_ms) fl_put(l, "%.1f", (double)(now - l->rec_ms) / 1000.0);
    const struct fl_sample *s = &l->s;
    if (!l->have) {
        fl_put(l, ",,,,,,,,,,,,,,,,,");
    } else {
        fl_put(l, ",%.7s,%d,%s,", s->channel, s->mhz, s->std == 1 ? "NTSC" : s->std == 2 ? "PAL" : "");
        if (*event) fl_put(l, "%d,%d,", s->lock ? 100 : 0, s->signal_db);
        else if (l->n) fl_put(l, "%d,%d,%d", 100 * l->locked / l->n, s->signal_db, l->min_db);
        else fl_put(l, ",,");
        for (int i = 0; i < 4; i++) fl_put(l, ",%u", (unsigned)s->ant[i]);
        fl_put(l, ",%d,%.1f,%u,%u,%u,%.2f,%u",
               s->gain_db, (double)s->snr_cdb / 100.0, s->clicks, s->fields, s->shown,
               (double)s->lost_bp / 100.0, (unsigned)s->bw_mhz);
    }
    const int temp = *event ? 0 : fl_temp();
    if (temp) fl_put(l, ",%d,%s\n", temp, info);
    else fl_put(l, ",,%s\n", info);
    if (!*event) { l->n = l->locked = 0; l->row_ms = now; }
}

static void fl_add(struct fl_log *l, const struct fl_sample *s)
{
    const struct fl_sample was = l->s;
    const int had = l->have;
    l->s = *s;
    l->have = 1;
    if (!l->n || s->signal_db < l->min_db) l->min_db = s->signal_db;
    l->n++;
    l->locked += s->lock != 0;
    if (had && was.mhz != s->mhz) fl_row(l, "channel", "");
    if (had && !was.lock != !s->lock) fl_row(l, s->lock ? "lock_back" : "lock_lost", "");
    if (had && s->restarts != was.restarts) fl_row(l, "restart", "");
    if (s->settings[0] && strncmp(s->settings, l->settings, sizeof l->settings)) {
        snprintf(l->settings, sizeof l->settings, "%.*s", (int)(sizeof l->settings - 1), s->settings);
        fl_row(l, "settings", l->settings);
    }
}

static void fl_dvr_step(struct fl_log *l)
{
    if (!l->dvr_path[0]) return;
    char t[32] = "";
    const int fd = open(l->dvr_path, O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        if (read(fd, t, sizeof t - 1) < 0) t[0] = 0;
        close(fd);
    }
    const int64_t now = fl_ms(CLOCK_MONOTONIC);
    int64_t at = strtoll(t, NULL, 10);
    if (at > now) at = 0;
    if (at != l->rec_ms) {
        if (l->rec_ms) {
            if (!l->dvr[0]) fl_find_dvr(l);
            fl_row(l, "rec_stop", "");
            l->dvr[0] = 0;
            fl_before_dvr(l);
            l->rec_ms = 0;
            fl_flush(l);
        }
        if (at) {
            l->rec_ms = at;
            l->name_tries = 0;
            l->name_ms = 0;
            fl_find_dvr(l);
            fl_row(l, "rec_start", "");
        }
    }
    if (l->rec_ms && !l->dvr[0] && l->name_tries < FL_NAME_TRIES && now - l->name_ms >= 1000) {
        l->name_ms = now;
        l->name_tries++;
        fl_find_dvr(l);
    }
}

static void fl_run(struct fl_log *l, int fd)
{
    const time_t sec = time(NULL);
    struct tm tm = { 0 };
    localtime_r(&sec, &tm);
    strftime(l->name, sizeof l->name, FL_FILE_PREFIX "_%Y%m%d_%H%M%S.CSV", &tm);
    l->start_ms = l->row_ms = l->flush_ms = fl_ms(CLOCK_MONOTONIC);
    fl_before_dvr(l);
    fl_row(l, "start", l->setup);
    for (;;) {
        struct pollfd p = { .fd = fd, .events = POLLIN };
        if (poll(&p, 1, 200) > 0) {
            struct fl_sample s;
            const ssize_t n = recv(fd, &s, sizeof s, MSG_DONTWAIT);
            if (n == (ssize_t)sizeof s) fl_add(l, &s);
            else if (n == 0 || (errno != EAGAIN && errno != EINTR)) break;
        }
        fl_dvr_step(l);
        if (fl_ms(CLOCK_MONOTONIC) - l->row_ms >= FL_ROW_MS) fl_row(l, "", "");
        if (fl_ms(CLOCK_MONOTONIC) - l->flush_ms >= FL_FLUSH_MS) fl_flush(l);
    }
    fl_dvr_step(l);
    fl_row(l, "end", "");
    fl_flush(l);
}

/* Fork the SD CSV flight logger BEFORE creating any threads in analog_view. Returns socket fd or -1. */
static int flight_log_start(const char *dvr_path, const char *setup)
{
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv) < 0) return -1;
    const pid_t pid = fork();
    if (pid == 0) {
        if (fork() != 0) _exit(0);
        for (int fd = 3; fd < 1024; fd++) if (fd != sv[1]) close(fd);
        signal(SIGTERM, SIG_IGN);
        signal(SIGINT, SIG_IGN);
        prctl(PR_SET_NAME, "g3f-flog");
        (void)setpriority(PRIO_PROCESS, 0, 19);
        static struct fl_log l;
        snprintf(l.dvr_path, sizeof l.dvr_path, "%.*s", (int)(sizeof l.dvr_path - 1), dvr_path ? dvr_path : "");
        snprintf(l.setup, sizeof l.setup, "%.*s", (int)(sizeof l.setup - 1), setup ? setup : "");
        fl_run(&l, sv[1]);
        _exit(0);
    }
    close(sv[1]);
    if (pid > 0) while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
    else { close(sv[0]); return -1; }
    return sv[0];
}

static void flight_log_sample(int fd, const struct fl_sample *s)
{
    if (fd >= 0) (void)send(fd, s, sizeof *s, MSG_DONTWAIT | MSG_NOSIGNAL);
}

#endif
