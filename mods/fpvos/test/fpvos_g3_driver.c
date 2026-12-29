// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * Host test driver for G3 Fusion fpvOS enhancements (fpvos_g3_logic.h):
 *   BetaFPV P1 presets, atomic config/data writes, live RF telemetry state,
 *   and non-blocking microSD RF CSV logger.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../include/fpvos_g3_logic.h"

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    const char *dir = argv[1];
    char cfg[320], data[320], live[320], csvdir[320];
    snprintf(cfg, sizeof cfg, "%s/fpvos.conf", dir);
    snprintf(data, sizeof data, "%s/data", dir);
    snprintf(live, sizeof live, "%s/live.state", dir);
    snprintf(csvdir, sizeof csvdir, "%s/G3FUSION", dir);

    /* 1. Seed existing unrelated config key and apply Whoop 720p100 (P1) preset */
    assert(fpvos_g3_conf_set(cfg, "tones", "1") == 0);
    assert(fpvos_g3_apply_preset(cfg, data, 0) == 0);

    char v[64];
    assert(fpvos_g3_conf_get(cfg, "tones", v, sizeof v, "") == 1 && !strcmp(v, "1"));
    assert(fpvos_g3_conf_get(cfg, "max_bandwidth", v, sizeof v, "") == 1 && !strcmp(v, "20 MHz"));
    assert(fpvos_g3_conf_get(cfg, "refresh_sync", v, sizeof v, "") == 1 && !strcmp(v, "1"));
    assert(fpvos_g3_conf_get(cfg, "low_power", v, sizeof v, "") == 1 && !strcmp(v, "1"));

    char pfile[360], vfile[360];
    snprintf(pfile, sizeof pfile, "%s/power", data);
    snprintf(vfile, sizeof vfile, "%s/video", data);
    FILE *f = fopen(pfile, "r"); assert(f); assert(fgets(v, sizeof v, f) && atoi(v) == 200); fclose(f);
    f = fopen(vfile, "r"); assert(f); assert(fgets(v, sizeof v, f) && !strncmp(v, "1280x720@120", 12)); fclose(f);

    /* 2. Apply Bench Safe (25 mW) preset and verify updates */
    assert(fpvos_g3_apply_preset(cfg, data, 3) == 0);
    assert(fpvos_g3_conf_get(cfg, "max_bandwidth", v, sizeof v, "") == 1 && !strcmp(v, "10 MHz"));
    f = fopen(pfile, "r"); assert(f); assert(fgets(v, sizeof v, f) && atoi(v) == 25); fclose(f);

    /* 3. Live RF telemetry snapshot round-trip */
    fpvos_live_state out = {
        .video = 1, .mhz = 5839, .width_mhz = 20, .mcs = 6, .quality = 94,
        .best_dbm = -53, .ant_dbm = { -53, -57, -61, -55 }, .batt_pct = 84, .armed = 1
    };
    assert(fpvos_live_write(live, &out) == 0);
    fpvos_live_state in;
    assert(fpvos_live_read(live, &in) == 0);
    assert(in.video == 1 && in.mhz == 5839 && in.width_mhz == 20 && in.mcs == 6 && in.quality == 94);
    assert(in.best_dbm == -53 && in.ant_dbm[2] == -61 && in.batt_pct == 84 && in.armed == 1);

    /* 4. Non-blocking CSV logger */
    fpvos_csv_log csv;
    assert(fpvos_csv_open(&csv, csvdir, 10000) == 0);
    fpvos_csv_append(&csv, 11000, &out);
    out.mcs = 8; out.quality = 98;
    fpvos_csv_append(&csv, 12000, &out);
    char csv_path[320];
    snprintf(csv_path, sizeof csv_path, "%s", csv.path);
    fpvos_csv_close(&csv);
    assert(csv.fd == -1);

    f = fopen(csv_path, "r");
    assert(f);
    char l1[256], l2[256], l3[256];
    assert(fgets(l1, sizeof l1, f) && strstr(l1, "timestamp_ms,session_s,video,mhz,width_mhz,mcs"));
    assert(fgets(l2, sizeof l2, f) && strstr(l2, ",5839,20,6,94,-53,-57,-61,-55,-53,84,1"));
    assert(fgets(l3, sizeof l3, f) && strstr(l3, ",5839,20,8,98,-53,-57,-61,-55,-53,84,1"));
    fclose(f);

    printf("fpvos g3 driver OK\n");
    return 0;
}
