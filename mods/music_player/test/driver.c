// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * Host test driver for mods/music_player:
 *   exercises music_logic.h, mp4_muxer.h, and audio_decode.h directly on x86_64.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MINIMP3_IMPLEMENTATION
#include "../music_logic.h"
#include "../mp4_muxer.h"
#include "../audio_decode.h"

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    const char *cmd = argv[1];

    if (!strcmp(cmd, "resolve")) {
        char out[256];
        mp_resolve_config_path(argv[2][0] ? argv[2] : NULL,
                               argv[3][0] ? argv[3] : NULL,
                               argv[4], out, sizeof out);
        printf("%s\n", out);
        return 0;
    }

    if (!strcmp(cmd, "config")) {
        const char *path = argv[2];
        mp_config c;
        mp_config_defaults(&c);
        c.quick_trigger = MP_TRIG_SINGLE;
        c.audio_output = MP_OUT_USBC;
        c.embed_dvr = 0;
        c.dvr_file_mode = MP_DVR_REPLACE;
        c.bt_button_osmo = MP_BTN_PREV_OSMO_REC;
        c.loop_mode = MP_LOOP_SHUFFLE;
        c.volume = 65;
        c.hud_toast = 0;
        snprintf(c.music_folder, sizeof c.music_folder, "/mnt/media_rw/sdcard0/FPV_Beats");
        if (mp_config_save(path, &c) != 0) return 1;
        mp_config r;
        if (mp_config_load(path, &r) != 0) return 1;
        printf("trig=%d out=%d embed=%d dvr=%d btn=%d loop=%d vol=%d toast=%d dir=%s\n",
               r.quick_trigger, r.audio_output, r.embed_dvr, r.dvr_file_mode,
               r.bt_button_osmo, r.loop_mode, r.volume, r.hud_toast, r.music_folder);
        return 0;
    }

    if (!strcmp(cmd, "scan")) {
        mp_playlist pl;
        const char *dirs[2] = { argv[2], argc > 3 ? argv[3] : NULL };
        mp_scan_dirs(dirs, argc > 3 ? 2 : 1, &pl);
        printf("count=%d\n", pl.count);
        for (int i = 0; i < pl.count; i++)
            printf("%s|%s\n", pl.items[i].title, mp_fmt_label(pl.items[i].fmt));
        return 0;
    }

    if (!strcmp(cmd, "trigger")) {
        mp_down_trigger t;
        /* Case 1: single short tap in DOUBLE_HOLD -> must NOT fire */
        mp_trigger_reset(&t);
        int c1 = mp_trigger_key(&t, MP_TRIG_DOUBLE_HOLD, 1, 1000);
        c1 |= mp_trigger_tick(&t, MP_TRIG_DOUBLE_HOLD, 1100);
        c1 |= mp_trigger_key(&t, MP_TRIG_DOUBLE_HOLD, 0, 1120);
        c1 |= mp_trigger_tick(&t, MP_TRIG_DOUBLE_HOLD, 1700);

        /* Case 2: double tap within 300 ms -> MUST fire on 2nd press */
        mp_trigger_reset(&t);
        int c2a = mp_trigger_key(&t, MP_TRIG_DOUBLE_HOLD, 1, 2000);
        int c2b = mp_trigger_key(&t, MP_TRIG_DOUBLE_HOLD, 0, 2080);
        int c2c = mp_trigger_key(&t, MP_TRIG_DOUBLE_HOLD, 1, 2280);
        /* Immediate 3rd tap within cooldown -> must NOT fire */
        int c2d = mp_trigger_key(&t, MP_TRIG_DOUBLE_HOLD, 0, 2340);
        int c2e = mp_trigger_key(&t, MP_TRIG_DOUBLE_HOLD, 1, 2500);

        /* Case 3: hold >= 500 ms -> MUST fire at 500 ms, not before */
        mp_trigger_reset(&t);
        int c3a = mp_trigger_key(&t, MP_TRIG_DOUBLE_HOLD, 1, 5000);
        int c3b = mp_trigger_tick(&t, MP_TRIG_DOUBLE_HOLD, 5400);
        int c3c = mp_trigger_tick(&t, MP_TRIG_DOUBLE_HOLD, 5500);
        int c3d = mp_trigger_tick(&t, MP_TRIG_DOUBLE_HOLD, 5600);

        /* Case 4: SINGLE mode fires immediately; OFF never fires */
        mp_trigger_reset(&t);
        int c4 = mp_trigger_key(&t, MP_TRIG_SINGLE, 1, 8000);
        mp_trigger_reset(&t);
        int c5 = mp_trigger_key(&t, MP_TRIG_OFF, 1, 9000) | mp_trigger_tick(&t, MP_TRIG_OFF, 9800);

        printf("single_short=%d dbl=%d,%d,%d,%d,%d hold=%d,%d,%d,%d single_mode=%d off=%d\n",
               c1, c2a, c2b, c2c, c2d, c2e, c3a, c3b, c3c, c3d, c4, c5);
        return 0;
    }

    if (!strcmp(cmd, "decode")) {
        const char *path = argv[2];
        int fmt = mp_detect_format(path);
        mp_decoder d;
        mp_dec_init(&d);
        if (mp_dec_open(&d, path, fmt) != 0) { fprintf(stderr, "open failed\n"); return 1; }
        int16_t pcm[640 * 2];
        double energy = 0.0;
        int total = 0;
        for (int b = 0; b < 40; b++) {
            int n = mp_dec_read_pcm(&d, pcm, 640, 44100, 80);
            if (n <= 0) break;
            for (int i = 0; i < n * 2; i++) energy += (double)pcm[i] * (double)pcm[i];
            total += n;
        }
        double rms = total > 0 ? sqrt(energy / (double)(total * 2)) : 0.0;
        int pos1 = mp_dec_pos_ms(&d);
        mp_dec_seek_ms(&d, 1000);
        int pos2 = mp_dec_pos_ms(&d);
        printf("rate=%d ch=%d dur=%d frames=%d rms=%.1f pos1=%d pos2=%d\n",
               d.src_rate, d.src_channels, d.dur_ms, total, rms, pos1, pos2);
        mp_dec_close(&d);
        return 0;
    }

    if (!strcmp(cmd, "mux")) {
        uint64_t off_ms = argc > 5 ? (uint64_t)strtoull(argv[5], NULL, 10) : 0;
        int rc = mp4_mux_audio(argv[2], argv[3], argv[4], off_ms);
        printf("rc=%d\n", rc);
        return rc == 0 ? 0 : 1;
    }

    if (!strcmp(cmd, "wavsync")) {
        uint64_t off_ms = (uint64_t)strtoull(argv[4], NULL, 10);
        uint64_t dur_ms = (uint64_t)strtoull(argv[5], NULL, 10);
        int rc = mp4_write_synced_wav(argv[2], argv[3], off_ms, dur_ms);
        printf("rc=%d\n", rc);
        return rc == 0 ? 0 : 1;
    }

    if (!strcmp(cmd, "finddvr")) {
        char out[MP_PATH_MAX];
        int ok = mp_find_newest_dvr(argv[2], (time_t)atoll(argv[3]), out, sizeof out);
        printf("found=%d path=%s\n", ok, out);
        return 0;
    }

    return 2;
}
