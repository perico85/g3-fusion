// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * Host test for G3 Fusion Analog SD Card CSV Flight Logger (view/flight_log.h).
 * Tests SD card detection, header creation, 1s telemetry rows, event rows (start,
 * channel, lock_lost, lock_back, settings, rec_start, rec_stop, end), DVR filename
 * matching immune to RTC clock rollbacks, and clean flush on socket close.
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static char g_mounts[256];
static char g_thermal[256];
#define FL_MOUNTS  g_mounts
#define FL_THERMAL g_thermal
#include "../view/flight_log.h"

static int fails;
#define CHECK(c, msg) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, msg); } } while (0)

static int read_csv(const char *dir, char *out, size_t cap)
{
    char gdir[320];
    snprintf(gdir, sizeof gdir, "%s/G3FUSION", dir);
    DIR *d = opendir(gdir);
    if (!d) return -1;
    struct dirent *e;
    int got = -1;
    while ((e = readdir(d))) {
        if (strncmp(e->d_name, "FUSION_", 7) || !strstr(e->d_name, ".CSV")) continue;
        char p[600];
        snprintf(p, sizeof p, "%s/%s", gdir, e->d_name);
        int fd = open(p, O_RDONLY);
        if (fd >= 0) {
            ssize_t n = read(fd, out, cap - 1);
            close(fd);
            if (n >= 0) { out[n] = 0; got = (int)n; }
        }
        break;
    }
    closedir(d);
    return got;
}

static void touch_old(const char *path, time_t mtime)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) close(fd);
    struct timespec ts[2] = { { mtime, 0 }, { mtime, 0 } };
    utimensat(AT_FDCWD, path, ts, 0);
}

int main(void)
{
    char root[] = "/tmp/tg-flog-XXXXXX";
    CHECK(mkdtemp(root) != NULL, "temp dir");
    char card[300], dcim[320], media[340], dvr_rec[320], tzone[320], tfile[340];
    snprintf(card, sizeof card, "%s/sd", root);
    snprintf(dcim, sizeof dcim, "%s/DCIM", card);
    snprintf(media, sizeof media, "%s/100MEDIA", dcim);
    snprintf(dvr_rec, sizeof dvr_rec, "%s/dvr.rec", root);
    snprintf(g_mounts, sizeof g_mounts, "%s/mounts", root);
    snprintf(g_thermal, sizeof g_thermal, "%s/thermal", root);
    snprintf(tzone, sizeof tzone, "%s/thermal_zone0", g_thermal);
    snprintf(tfile, sizeof tfile, "%s/temp", tzone);

    mkdir(card, 0755);
    mkdir(dcim, 0755);
    mkdir(media, 0755);
    mkdir(g_thermal, 0755);
    mkdir(tzone, 0755);

    /* Fake mounts file pointing at our temp SD card as vfat rw */
    FILE *mf = fopen(g_mounts, "w");
    CHECK(mf != NULL, "mounts file");
    fprintf(mf, "/dev/block/vold/public:179,1 %s vfat rw,dirsync 0 0\n", card);
    fclose(mf);

    /* Fake thermal sensor = 54 C */
    FILE *tf = fopen(tfile, "w");
    fprintf(tf, "54000\n");
    fclose(tf);

    /* Pre-existing DVR clip before session */
    char clip1[380], clip2[380];
    snprintf(clip1, sizeof clip1, "%s/DJI_0001.MOV", media);
    snprintf(clip2, sizeof clip2, "%s/DJI_0002.MOV", media);
    touch_old(clip1, time(NULL) - 3600);

    int fd = flight_log_start(dvr_rec, "g3-fusion-analog ch=R4 mhz=5769");
    CHECK(fd >= 0, "flight_log_start returned socket");

    struct fl_sample s;
    memset(&s, 0, sizeof s);
    s.mhz = 5769;
    s.signal_db = -58;
    s.gain_db = 24;
    s.snr_cdb = 3620;
    s.clicks = 12;
    s.fields = 60;
    s.shown = 60;
    s.lost_bp = 15;
    s.lock = 1;
    s.std = 1;
    s.bw_mhz = 20;
    s.ant[0] = 28; s.ant[1] = 24; s.ant[2] = 26; s.ant[3] = 22;
    snprintf(s.channel, sizeof s.channel, "R4");
    snprintf(s.settings, sizeof s.settings, "bw=20 ant=2 pq=1");
    flight_log_sample(fd, &s);

    /* Wait > 1.1 s for a periodic 1 s telemetry row */
    usleep(1150000);

    /* Simulate DVR recording start with a backdated RTC mtime (clock rollback immunity) */
    touch_old(clip2, 946684800); /* year 2000 mtime, but name > DJI_0001.MOV */
    FILE *df = fopen(dvr_rec, "w");
    fprintf(df, "%lld\n", (long long)fl_ms(CLOCK_MONOTONIC));
    fclose(df);
    usleep(350000);

    /* Signal lost -> lock_lost, channel change -> channel, lock back -> lock_back, settings change -> settings */
    s.lock = 0;
    s.signal_db = -85;
    flight_log_sample(fd, &s);
    usleep(100000);

    s.mhz = 5806;
    snprintf(s.channel, sizeof s.channel, "R5");
    s.lock = 1;
    s.signal_db = -55;
    snprintf(s.settings, sizeof s.settings, "bw=20 ant=2 pq=2");
    flight_log_sample(fd, &s);
    usleep(250000);

    /* Stop DVR recording */
    unlink(dvr_rec);
    usleep(300000);

    /* Close socket -> child writes end row and flushes */
    close(fd);

    char csv[32768] = "";
    int got = -1;
    for (int i = 0; i < 40; i++) {
        got = read_csv(card, csv, sizeof csv);
        if (got > 0 && strstr(csv, ",end,")) break;
        usleep(100000);
    }

    CHECK(got > 0, "CSV file created and readable");
    CHECK(strncmp(csv, FL_HEADER, strlen(FL_HEADER)) == 0, "CSV starts with exact header");
    CHECK(strstr(csv, ",start,") != NULL, "start event present");
    CHECK(strstr(csv, "g3-fusion-analog ch=R4 mhz=5769") != NULL, "setup info logged");
    CHECK(strstr(csv, ",settings,") != NULL && strstr(csv, "bw=20 ant=2 pq=2") != NULL, "settings change logged");
    CHECK(strstr(csv, ",rec_start,100MEDIA/DJI_0002.MOV,") != NULL, "rec_start matched DJI_0002.MOV despite year-2000 mtime");
    CHECK(strstr(csv, ",lock_lost,100MEDIA/DJI_0002.MOV,") != NULL, "lock_lost tagged with active DVR file");
    CHECK(strstr(csv, ",channel,100MEDIA/DJI_0002.MOV,") != NULL, "channel change logged");
    CHECK(strstr(csv, ",lock_back,100MEDIA/DJI_0002.MOV,") != NULL, "lock_back logged");
    CHECK(strstr(csv, ",rec_stop,100MEDIA/DJI_0002.MOV,") != NULL, "rec_stop logged");
    CHECK(strstr(csv, ",54,") != NULL, "periodic row captured 54 C thermal sensor");
    CHECK(strstr(csv, ",36.2,12,60,60,0.15,20,") != NULL, "SNR/clicks/fields/shown/lost/bw columns formatted");
    CHECK(strstr(csv, ",end,") != NULL, "end event flushed on close");

    char rm[320];
    snprintf(rm, sizeof rm, "rm -rf '%s'", root);
    CHECK(system(rm) == 0, "cleaned up");

    if (fails) return 1;
    printf("flight_log: ok (%d bytes CSV)\n", got);
    return 0;
}
