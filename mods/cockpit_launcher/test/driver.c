/* Host unit tests for mods/cockpit_launcher/launcher_logic.h. SPDX-License-Identifier: AGPL-3.0-or-later */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include "../launcher_logic.h"

static void test_conf_atomic_rw(void) {
    char dir[] = "/tmp/tg-cl-conf-XXXXXX";
    assert(mkdtemp(dir) != NULL);
    char p[256];
    snprintf(p, sizeof p, "%s/themes.conf", dir);

    char v[64];
    assert(cl_conf_get(p, "theme", v, sizeof v, "Fusion Emerald") == 0);
    assert(!strcmp(v, "Fusion Emerald"));

    assert(cl_conf_set(p, "theme", "PlayStation PS5") == 0);
    assert(cl_conf_set(p, "shape", "Sharp") == 0);
    assert(cl_conf_set(p, "extra_keep", "hello world") == 0);
    assert(cl_conf_set(p, "theme", "Antigravity") == 0);

    assert(cl_conf_get(p, "theme", v, sizeof v, "") == 1 && !strcmp(v, "Antigravity"));
    assert(cl_conf_get(p, "shape", v, sizeof v, "") == 1 && !strcmp(v, "Sharp"));
    assert(cl_conf_get(p, "extra_keep", v, sizeof v, "") == 1 && !strcmp(v, "hello world"));

    unlink(p);
    rmdir(dir);
}

static void test_lap_timer(void) {
    cl_timer t;
    cl_timer_reset(&t);
    assert(!t.running && t.nlaps == 0 && cl_timer_best_idx(&t) == -1);

    /* Start at 1000 ms */
    cl_timer_start_or_lap(&t, 1000);
    assert(t.running);
    assert(cl_timer_current_ms(&t, 2500) == 1500);

    /* Lap 1: 12.34 s */
    cl_timer_start_or_lap(&t, 13340);
    assert(t.nlaps == 1 && t.laps[0] == 12340);

    /* Lap 2: 10.50 s (best) */
    cl_timer_start_or_lap(&t, 23840);
    assert(t.nlaps == 2 && t.laps[1] == 10500);
    assert(cl_timer_best_idx(&t) == 1);
    assert(cl_timer_avg_ms(&t) == (12340 + 10500) / 2);

    /* Pause / resume preserves elapsed */
    cl_timer_toggle_pause(&t, 25000);
    assert(!t.running && cl_timer_current_ms(&t, 30000) == 1160);
    cl_timer_toggle_pause(&t, 30000);
    assert(t.running && cl_timer_current_ms(&t, 31000) == 2160);

    char buf[24];
    cl_fmt_lap(buf, sizeof buf, 65430);
    assert(!strcmp(buf, "01:05.43"));
}

static void test_checklist(void) {
    cl_checklist c;
    memset(&c, 0, sizeof c);
    assert(cl_checklist_done_count(&c, 0, 0) == 0);
    assert(cl_checklist_done_count(&c, 1, 1) == 2);
    for (int i = 0; i < CL_CHECK_MANUAL; i++) c.manual[i] = 1;
    assert(cl_checklist_done_count(&c, 1, 1) == CL_CHECK_TOTAL);
}

static void test_scan_parser(void) {
    const char *sample =
        "# header\n"
        "R 1 5658 -92 1.20 -88 0\n"
        "R 4 5769 -90 8.50 8.4 10.1 11.2 -54 1\n"
        "F 2 5760 -91 4.10 4.0 5.2 6.0 -68 1\n"
        "R 8 5917 -92 1.10 -91 0\n"
        "R 4 5769 -90 9.10 9.0 10.5 11.8 -50 1\n"; /* duplicate updates R4 */
    cl_scan_list s;
    cl_scan_parse(sample, &s);
    assert(s.n == 4);
    assert(s.hits == 2);
    /* Sorted: hits first, strongest dBm first */
    assert(s.e[0].band == 'R' && s.e[0].ch == 4 && s.e[0].dbm == -50 && s.e[0].hit == 1);
    assert(s.e[1].band == 'F' && s.e[1].ch == 2 && s.e[1].dbm == -68 && s.e[1].hit == 1);
    assert(s.e[2].band == 'R' && s.e[2].ch == 1 && s.e[2].hit == 0);
    assert(cl_dbm_to_pct(-40) == 100 && cl_dbm_to_pct(-95) == 5);
}

static void test_media_scanner(void) {
    char dir[] = "/tmp/tg-cl-dcim-XXXXXX";
    assert(mkdtemp(dir) != NULL);
    char sub[256], f1[300], f2[300], f3[300];
    snprintf(sub, sizeof sub, "%s/100MEDIA", dir);
    assert(mkdir(sub, 0755) == 0);
    snprintf(f1, sizeof f1, "%s/DJI_0001.MOV", sub);
    snprintf(f2, sizeof f2, "%s/DJI_0002.MP4", sub);
    snprintf(f3, sizeof f3, "%s/notes.txt", sub);

    int fd = open(f1, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    assert(fd >= 0 && write(fd, "1234567890", 10) == 10 && close(fd) == 0);
    fd = open(f2, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    assert(fd >= 0 && write(fd, "12345", 5) == 5 && close(fd) == 0);
    fd = open(f3, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    assert(fd >= 0 && write(fd, "ignore", 6) == 6 && close(fd) == 0);

    cl_media_list ml;
    cl_media_scan(dir, &ml);
    assert(ml.n == 2 && ml.total_clips == 2 && ml.total_bytes == 15);

    char sz[32];
    cl_fmt_size(sz, sizeof sz, 1536ULL * 1024ULL * 1024ULL);
    assert(!strcmp(sz, "1.5 GB"));

    unlink(f1); unlink(f2); unlink(f3);
    /* Verify >CL_MEDIA_MAX keeps the CL_MEDIA_MAX newest clips sorted descending */
    char extra[30][300];
    for (int i = 0; i < 30; i++) {
        snprintf(extra[i], sizeof extra[i], "%s/DJI_%04d.MP4", sub, i);
        int efd = open(extra[i], O_WRONLY | O_CREAT | O_TRUNC, 0644);
        assert(efd >= 0 && write(efd, "clip", 4) == 4 && close(efd) == 0);
        struct timeval tvs[2] = { { 1700000000 + i * 10, 0 }, { 1700000000 + i * 10, 0 } };
        assert(utimes(extra[i], tvs) == 0);
    }
    cl_media_scan(dir, &ml);
    assert(ml.total_clips == 30 && ml.n == CL_MEDIA_MAX);
    assert(!strcmp(ml.items[0].name, "DJI_0029.MP4"));
    assert(!strcmp(ml.items[CL_MEDIA_MAX - 1].name, "DJI_0006.MP4"));
    for (int i = 0; i < 30; i++) unlink(extra[i]);
    rmdir(sub); rmdir(dir);
}

static void test_label_sorting(void) {
    const char *labels[] = {
        "Wi-Fi Network",
        "Remote Display",
        "Analog FPV · G3 Fusion",
        "Screen Cast",
        "osmo action 6 ble",
        "Cinema Player (microSD)",
        "Head Gestures (100 Hz IMU)",
        "ELRS Backpack (Boxer / Nomad)",
        "Raven Analog · QuadFusion",
    };
    const int n = (int)(sizeof labels / sizeof labels[0]);
    for (int i = 1; i < n; i++) {
        const char *cur = labels[i];
        int j = i;
        while (j > 0 && cl_str_cmp_ci(labels[j - 1], cur) > 0) {
            labels[j] = labels[j - 1];
            j--;
        }
        labels[j] = cur;
    }
    const char *expected[] = {
        "Analog FPV · G3 Fusion",
        "Cinema Player (microSD)",
        "ELRS Backpack (Boxer / Nomad)",
        "Head Gestures (100 Hz IMU)",
        "osmo action 6 ble",
        "Raven Analog · QuadFusion",
        "Remote Display",
        "Screen Cast",
        "Wi-Fi Network",
    };
    for (int i = 0; i < n; i++) assert(!strcmp(labels[i], expected[i]));
    assert(cl_str_cmp_ci("alpha", "Alpha") > 0);
    assert(cl_str_cmp_ci(NULL, "a") < 0);
}

int main(void) {
    test_conf_atomic_rw();
    test_lap_timer();
    test_checklist();
    test_scan_parser();
    test_media_scanner();
    test_label_sorting();
    puts("cockpit_launcher driver OK");
    return 0;
}
