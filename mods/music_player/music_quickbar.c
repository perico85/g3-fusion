// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * music_quickbar.c — Dual-mode UI for G3 Music Player & O4 DVR Soundtrack:
 *
 *   1. Floating Quick Music Drawer (`music_quickbar --quick`, menu entry music_player.1):
 *      Summoned over the live FPV view by Double-tap Joystick DOWN or Hold DOWN (0.5 s).
 *      Rendered via tg_ui_open_popup_at() at the bottom of the 1920x1080 OLED so the live
 *      FPV feed remains unobstructed above it. Lists detected songs from microSD /Music
 *      alphabetically; press OK to play immediately, RIGHT for quick controls (Play/Pause,
 *      Next, DVR Mix ON/OFF, Bluetooth, Full App), BACK to dismiss.
 *
 *   2. Full App (`music_quickbar`, menu entry music_player.0 "Music Player"):
 *      3-tab tg_ui_pane() interface (Songs / Controls / DVR & Setup) for browsing the full
 *      library, adjusting volume, connecting Bluetooth headphones, triggering Osmo Action 6
 *      REC, and toggling O4 DVR lossless MP4 soundtrack embedding.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "tg_contract.h"
#include "tg_request.h"
#include "tg_ui.h"
#include "tgc.h"
#include "music_logic.h"

#define DRAWER_W 1160
#define DRAWER_H 432
#define DRAWER_X ((TG_UI_W - DRAWER_W) / 2)
#define DRAWER_Y (TG_UI_H - DRAWER_H - 34)
#define DRAWER_IDLE_MS 18000
#define DRAWER_VISIBLE_ROWS 5

static char g_run_root[256];
static char g_run_dir[256];
static char g_data_dir[256];
static char g_cfg_file[256];
static char g_ctl_sock[300];
static char g_state_path[300];
static char g_daemon_bin[320];

static void init_paths(void)
{
    const char *mod  = getenv("TG_MOD_ID");
    const char *root = getenv("TG_RUN_ROOT");
    const char *rdir = getenv("TG_RUN_DIR");
    const char *ddir = getenv("TG_DATA_DIR");
    const char *cfg  = getenv("TG_CONFIG_FILE");
    const char *cur  = getenv("TG_CURRENT_DIR");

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
    snprintf(g_ctl_sock, sizeof g_ctl_sock, "%s/%s", g_run_dir, MP_CTL_SOCK_NAME);
    snprintf(g_state_path, sizeof g_state_path, "%s/%s", g_run_dir, MP_STATE_FILE_NAME);
    snprintf(g_daemon_bin, sizeof g_daemon_bin, "%s/mods/music_player/bin/music_daemon",
             cur && *cur ? cur : TG_PATH_CURRENT);
}

static void ensure_daemon_and_send(const char *cmd)
{
    int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd >= 0) {
        struct sockaddr_un a;
        memset(&a, 0, sizeof a);
        a.sun_family = AF_UNIX;
        if (snprintf(a.sun_path, sizeof a.sun_path, "%s", g_ctl_sock) < (int)sizeof a.sun_path) {
            if (sendto(fd, cmd, strlen(cmd), 0, (struct sockaddr *)&a, sizeof a) == (ssize_t)strlen(cmd)) {
                close(fd);
                return;
            }
        }
        close(fd);
    }
    /* Daemon wasn't running yet -> invoke music_daemon CLI which auto-starts it cleanly */
    if (access(g_daemon_bin, X_OK) != 0) return;
    pid_t pid = fork();
    if (pid == 0) {
        int nul = open("/dev/null", O_RDWR);
        if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); }
        for (int f = 3; f < 256; f++) close(f);
        setenv("TG_MOD_ID", "music_player", 1);
        setenv("TG_CONFIG_FILE", g_cfg_file, 1);
        setenv("TG_RUN_DIR", g_run_dir, 1);
        setenv("TG_DATA_DIR", g_data_dir, 1);
        setenv("TG_RUN_ROOT", g_run_root, 1);
        char c1[32] = "", c2[32] = "";
        if (sscanf(cmd, "%31s %31s", c1, c2) == 2)
            execl(g_daemon_bin, "music_daemon", c1, c2, (char *)NULL);
        else
            execl(g_daemon_bin, "music_daemon", cmd, (char *)NULL);
        _exit(127);
    }
    if (pid > 0) waitpid(pid, NULL, 0);
}

static void launch_mod_entry(const char *entry)
{
    char prefix[280], path[TG_REQUEST_PATH], line[64];
    snprintf(prefix, sizeof prefix, "%s/%s", g_run_root, TG_FILE_LAUNCH);
    int n = snprintf(line, sizeof line, "%s\n", entry);
    if (n > 0) tg_request_put(prefix, "music_quickbar", line, (size_t)n, path, sizeof path);
}

static void load_library(const mp_config *cfg, mp_playlist *pl)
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

static void load_live_state(mp_live_state *st)
{
    char buf[1024];
    if (tgc_read(g_state_path, buf, sizeof buf) > 0)
        mp_state_parse(buf, st);
    else
        mp_state_parse(NULL, st);
}

static uint32_t with_alpha(uint32_t argb, uint32_t a)
{
    return (argb & 0x00ffffffu) | ((a & 0xffu) << 24);
}

static void trunc_text(tg_ui *ui, int font, const char *src, int max_w, char *out, size_t cap)
{
    snprintf(out, cap, "%s", src ? src : "");
    if (tg_ui_text_width(ui, font, out) <= max_w) return;
    size_t len = strlen(out);
    while (len > 2) {
        out[--len] = '\0';
        char tmp[128];
        snprintf(tmp, sizeof tmp, "%s…", out);
        if (tg_ui_text_width(ui, font, tmp) <= max_w) {
            snprintf(out, cap, "%s", tmp);
            return;
        }
    }
}

/* ---- Mode 1: Floating Quick Music Drawer (--quick) ------------------------ */

enum { QACT_PLAY_PAUSE = 0, QACT_NEXT, QACT_DVR_MIX, QACT_BT, QACT_FULL_APP, QACT_COUNT };

static void draw_quick_drawer(tg_ui *ui, const mp_playlist *pl, const mp_live_state *st,
                              const mp_config *cfg, int col_focus, int song_sel, int scroll,
                              int act_sel, const char *flash_note)
{
    tg_ui_load_palette(ui);
    uint32_t *px = tg_ui_pixels(ui);
    for (int y = DRAWER_Y; y < DRAWER_Y + DRAWER_H; y++)
        memset(px + (size_t)y * TG_UI_W + DRAWER_X, 0, (size_t)DRAWER_W * 4u);

    uint32_t c_card   = with_alpha(tg_ui_color(ui, TG_PAL_CARD), 0xE6);
    uint32_t c_tile   = with_alpha(tg_ui_color(ui, TG_PAL_TILE), 0xDC);
    uint32_t c_focus  = with_alpha(tg_ui_color(ui, TG_PAL_ACCENT), 0x2E);
    uint32_t c_edge   = with_alpha(tg_ui_color(ui, TG_PAL_CARD_EDGE), 0xE0);
    uint32_t c_line   = with_alpha(tg_ui_color(ui, TG_PAL_LINE), 0x60);
    uint32_t c_text   = tg_ui_color(ui, TG_PAL_TEXT);
    uint32_t c_muted  = tg_ui_color(ui, TG_PAL_MUTED);
    uint32_t c_accent = tg_ui_color(ui, TG_PAL_ACCENT);
    uint32_t c_aink   = tg_ui_color(ui, TG_PAL_ACCENT_INK);

    const int X = DRAWER_X, Y = DRAWER_Y, W = DRAWER_W, H = DRAWER_H;
    tg_ui_rect(ui, X, Y, W, H, 26, c_card);
    tg_ui_outline(ui, X, Y, W, H, 26, 2, c_edge);

    /* Header row */
    tg_ui_rect(ui, X + 22, Y + 18, 126, 34, 17, c_accent);
    tg_ui_text(ui, TG_FONT_SMALL, X + 36, Y + 22, "G3 MUSIC", c_aink);

    char now_line[128];
    if (flash_note && *flash_note) {
        snprintf(now_line, sizeof now_line, "%s", flash_note);
    } else if (st->playing == 1 && st->title[0]) {
        char tm[16], dm[16];
        mp_fmt_mmss(tm, sizeof tm, st->pos_ms);
        mp_fmt_mmss(dm, sizeof dm, st->dur_ms);
        snprintf(now_line, sizeof now_line, "▶ %s  (%s / %s)", st->title, tm, dm);
    } else if (st->playing == 2 && st->title[0]) {
        snprintf(now_line, sizeof now_line, "❚❚ %s (Paused)", st->title);
    } else {
        snprintf(now_line, sizeof now_line, "%d song%s detected in /Music · OK to play",
                 pl->count, pl->count == 1 ? "" : "s");
    }
    char trimmed_now[128];
    trunc_text(ui, TG_FONT_STRONG, now_line, 640, trimmed_now, sizeof trimmed_now);
    tg_ui_text(ui, TG_FONT_STRONG, X + 164, Y + 18, trimmed_now, c_text);

    /* Right header badges: Output (BT/USB-C/DVR) + DVR Mix ON/OFF */
    uint32_t out_col = !strcmp(st->output_name, "BT") ? TG_UI_DOT_GREEN :
                       !strcmp(st->output_name, "USB-C") ? TG_UI_DOT_BLUE :
                       !strcmp(st->output_name, "DVR") ? TG_UI_DOT_AMBER : c_tile;
    uint32_t out_fg  = !strcmp(st->output_name, "Idle") ? c_muted : 0xff0a0c0eu;
    char out_lbl[32];
    snprintf(out_lbl, sizeof out_lbl, "OUT: %s", st->output_name);
    int ow = tg_ui_text_width(ui, TG_FONT_SMALL, out_lbl) + 22;
    int rx = X + W - 22 - ow;
    tg_ui_rect(ui, rx, Y + 18, ow, 34, 17, out_col);
    tg_ui_text(ui, TG_FONT_SMALL, rx + 11, Y + 22, out_lbl, out_fg);

    const char *dvr_lbl = cfg->embed_dvr ? "O4 DVR MIX: ON" : "O4 DVR MIX: OFF";
    int dw = tg_ui_text_width(ui, TG_FONT_SMALL, dvr_lbl) + 22;
    rx -= dw + 10;
    tg_ui_rect(ui, rx, Y + 18, dw, 34, 17, cfg->embed_dvr ? TG_UI_DOT_GREEN : c_tile);
    tg_ui_text(ui, TG_FONT_SMALL, rx + 11, Y + 22, dvr_lbl, cfg->embed_dvr ? 0xff0a0c0eu : c_muted);

    /* Progress hairline */
    tg_ui_rect(ui, X + 22, Y + 64, W - 44, 4, 2, c_line);
    if (st->playing && st->dur_ms > 0) {
        int pw = (int)((int64_t)(W - 44) * st->pos_ms / st->dur_ms);
        if (pw < 8) pw = 8;
        if (pw > W - 44) pw = W - 44;
        tg_ui_rect(ui, X + 22, Y + 64, pw, 4, 2, c_accent);
    }

    /* Left pane: Alphabetical song list (width 760) */
    const int list_x = X + 22, list_y = Y + 82, list_w = 770, row_h = 56, row_gap = 8;
    if (pl->count == 0) {
        tg_ui_rect(ui, list_x, list_y, list_w, 290, 18, c_tile);
        tg_ui_text(ui, TG_FONT_STRONG, list_x + 28, list_y + 76, "No songs found on microSD", c_text);
        tg_ui_text(ui, TG_FONT_BODY, list_x + 28, list_y + 122,
                   "Copy .m4a, .mp3, .aac or .wav tracks into /Music on your microSD card.", c_muted);
        tg_ui_text(ui, TG_FONT_SMALL, list_x + 28, list_y + 168,
                   "Tip: .m4a and .mp3 embed directly into DJI O4 DVR .MP4 videos with zero re-encoding.", c_accent);
    } else {
        for (int i = 0; i < DRAWER_VISIBLE_ROWS; i++) {
            int idx = scroll + i;
            if (idx >= pl->count) break;
            int ry = list_y + i * (row_h + row_gap);
            int is_sel = (col_focus == 0 && idx == song_sel);
            int is_cur = (idx == st->track_idx && st->playing > 0);
            tg_ui_rect(ui, list_x, ry, list_w, row_h, 14, is_sel ? c_focus : c_tile);
            if (is_sel) tg_ui_outline(ui, list_x, ry, list_w, row_h, 14, 2, c_accent);

            char num[12];
            if (is_cur && st->playing == 1) snprintf(num, sizeof num, "▶");
            else if (is_cur && st->playing == 2) snprintf(num, sizeof num, "❚❚");
            else snprintf(num, sizeof num, "%02d", idx + 1);
            tg_ui_text(ui, TG_FONT_MONO, list_x + 16, ry + 14, num, is_cur ? c_accent : c_muted);

            char title_fit[96];
            trunc_text(ui, TG_FONT_BODY, pl->items[idx].title, list_w - 160, title_fit, sizeof title_fit);
            tg_ui_text(ui, is_cur ? TG_FONT_STRONG : TG_FONT_BODY, list_x + 56, ry + 13, title_fit,
                       is_sel || is_cur ? c_text : with_alpha(c_text, 0xD8));

            const char *fl = mp_fmt_label(pl->items[idx].fmt);
            int fw = tg_ui_text_width(ui, TG_FONT_SMALL, fl) + 18;
            tg_ui_rect(ui, list_x + list_w - fw - 14, ry + 13, fw, 30, 10, with_alpha(c_card, 0xFF));
            tg_ui_text(ui, TG_FONT_SMALL, list_x + list_w - fw - 5, ry + 16, fl,
                       pl->items[idx].fmt == MP_FMT_WAV ? TG_UI_DOT_AMBER : c_accent);
        }
    }

    /* Right pane: 5 tactile quick actions */
    const int act_x = list_x + list_w + 18, act_w = W - 44 - list_w - 18, act_h = 56, act_gap = 8;
    const char *act_labels[QACT_COUNT] = {
        st->playing == 1 ? "Pause Music" : "Play / Resume",
        "Next Track",
        cfg->embed_dvr ? "DVR Mix: ON" : "DVR Mix: OFF",
        "Bluetooth Pairing",
        "Open Full Player"
    };
    uint32_t act_dots[QACT_COUNT] = {
        st->playing == 1 ? TG_UI_DOT_AMBER : TG_UI_DOT_GREEN,
        c_accent,
        cfg->embed_dvr ? TG_UI_DOT_GREEN : TG_UI_DOT_GREY,
        TG_UI_DOT_BLUE,
        c_muted
    };
    for (int i = 0; i < QACT_COUNT; i++) {
        int ay = list_y + i * (act_h + act_gap);
        int is_sel = (col_focus == 1 && i == act_sel);
        tg_ui_rect(ui, act_x, ay, act_w, act_h, 14, is_sel ? c_focus : c_tile);
        if (is_sel) tg_ui_outline(ui, act_x, ay, act_w, act_h, 14, 2, c_accent);
        tg_ui_rect(ui, act_x + 16, ay + 21, 14, 14, 7, act_dots[i]);
        tg_ui_text(ui, TG_FONT_BODY, act_x + 42, ay + 13, act_labels[i], c_text);
    }

    /* Footer key hint */
    char foot[128];
    snprintf(foot, sizeof foot, "UP/DOWN select   OK %s   LEFT/RIGHT switch column   BACK close",
             col_focus == 0 ? "play song" : "trigger");
    tg_ui_text(ui, TG_FONT_SMALL, X + 26, Y + H - 32, foot, c_muted);

    tg_ui_present(ui);
}

static int run_quick_drawer(void)
{
    tg_ui *ui = tg_ui_open_popup_at("music_quickbar", DRAWER_X, DRAWER_Y, DRAWER_W, DRAWER_H);
    if (!ui) return 1;
    tg_ui_key_sounds(ui);
    tg_ui_key_sound(ui, TG_UI_DOWN);

    mp_config cfg;
    mp_config_load(g_cfg_file, &cfg);
    mp_playlist pl;
    load_library(&cfg, &pl);
    mp_live_state st;
    load_live_state(&st);

    int col_focus = pl.count > 0 ? 0 : 1;
    int song_sel  = (st.track_idx >= 0 && st.track_idx < pl.count) ? st.track_idx : 0;
    int scroll    = 0;
    if (song_sel >= DRAWER_VISIBLE_ROWS) scroll = song_sel - DRAWER_VISIBLE_ROWS + 1;
    int act_sel = 0;
    int64_t last_key = tgc_mono_ms();
    char flash[80] = "";

    draw_quick_drawer(ui, &pl, &st, &cfg, col_focus, song_sel, scroll, act_sel, flash);

    for (;;) {
        int k = tg_ui_key(ui, 300);
        int64_t now = tgc_mono_ms();
        if (k == TG_UI_EXIT || k == TG_UI_BACK) break;
        if (k != TG_UI_NONE) { last_key = now; flash[0] = '\0'; }

        if (k == TG_UI_LEFT && pl.count > 0) {
            col_focus = 0;
        } else if (k == TG_UI_RIGHT) {
            col_focus = 1;
        } else if (k == TG_UI_UP || k == TG_UI_DOWN) {
            int dir = (k == TG_UI_DOWN) ? 1 : -1;
            if (col_focus == 0 && pl.count > 0) {
                song_sel = (song_sel + dir + pl.count) % pl.count;
                if (song_sel < scroll) scroll = song_sel;
                else if (song_sel >= scroll + DRAWER_VISIBLE_ROWS) scroll = song_sel - DRAWER_VISIBLE_ROWS + 1;
            } else {
                act_sel = (act_sel + dir + QACT_COUNT) % QACT_COUNT;
            }
        } else if (k == TG_UI_OK) {
            if (col_focus == 0 && pl.count > 0) {
                char cmd[32];
                snprintf(cmd, sizeof cmd, "play %d", song_sel);
                ensure_daemon_and_send(cmd);
                snprintf(flash, sizeof flash, "▶ %s", pl.items[song_sel].title);
            } else {
                if (act_sel == QACT_PLAY_PAUSE) {
                    ensure_daemon_and_send("toggle-play");
                } else if (act_sel == QACT_NEXT) {
                    ensure_daemon_and_send("next");
                } else if (act_sel == QACT_DVR_MIX) {
                    cfg.embed_dvr = !cfg.embed_dvr;
                    mp_config_save(g_cfg_file, &cfg);
                    ensure_daemon_and_send("reload");
                    snprintf(flash, sizeof flash, "O4 DVR Soundtrack %s", cfg.embed_dvr ? "ENABLED" : "OFF");
                } else if (act_sel == QACT_BT) {
                    tg_ui_hide(ui);
                    launch_mod_entry("kb_headphones.0");
                    break;
                } else if (act_sel == QACT_FULL_APP) {
                    tg_ui_hide(ui);
                    launch_mod_entry(MP_APP_ENTRY);
                    break;
                }
            }
        }

        if (now - last_key > DRAWER_IDLE_MS) break;
        load_live_state(&st);
        draw_quick_drawer(ui, &pl, &st, &cfg, col_focus, song_sel, scroll, act_sel, flash);
    }

    tg_ui_close(ui);
    return 0;
}

/* ---- Mode 2: Full 3-Tab G3 Music Player App ------------------------------- */

static int run_full_app(void)
{
    tg_ui *ui = tg_ui_open("music_player");
    if (!ui) return 1;
    tg_ui_key_sounds(ui);
    tg_ui_load_palette(ui);

    mp_config cfg;
    mp_config_load(g_cfg_file, &cfg);
    mp_playlist pl;
    load_library(&cfg, &pl);
    mp_live_state st;
    load_live_state(&st);

    int tab = 0, focus = 1, sel[3] = { 0, 0, 0 };
    char note[96] = "";
    int note_err = 0;

    for (;;) {
        tg_ui_load_palette(ui);
        load_live_state(&st);

        char count_str[16], tm_str[48], vol_str[16], mux_str[112];
        snprintf(count_str, sizeof count_str, "%d", pl.count);
        if (st.playing && st.title[0]) {
            char t1[16], t2[16];
            mp_fmt_mmss(t1, sizeof t1, st.pos_ms);
            mp_fmt_mmss(t2, sizeof t2, st.dur_ms);
            snprintf(tm_str, sizeof tm_str, "%s / %s", t1, t2);
        } else {
            snprintf(tm_str, sizeof tm_str, "%s", st.playing == 2 ? "Paused" : "Idle");
        }
        snprintf(vol_str, sizeof vol_str, "%d%%", cfg.volume);
        snprintf(mux_str, sizeof mux_str, "%s", st.last_mux[0] ? st.last_mux : "None yet (record with O4 DVR)");

        tg_ui_tab tabs[3] = {
            { "Songs",       TG_ICON_DEVICES,  pl.count > 0 ? TG_UI_DOT_GREEN : TG_UI_DOT_GREY, count_str },
            { "Now Playing", TG_ICON_DISPLAY,  st.playing == 1 ? TG_UI_DOT_GREEN : TG_UI_DOT_BLUE, st.output_name },
            { "DVR & Setup", TG_ICON_SETTINGS, cfg.embed_dvr ? TG_UI_DOT_GREEN : TG_UI_DOT_AMBER, cfg.embed_dvr ? "ON" : "OFF" },
        };
        tg_ui_line live[2] = {
            { "Output", st.output_name, !strcmp(st.output_name, "BT") ? TG_UI_DOT_GREEN : TG_UI_DOT_BLUE },
            { "DVR Mix", cfg.embed_dvr ? "ON" : "OFF", cfg.embed_dvr ? TG_UI_DOT_GREEN : TG_UI_DOT_GREY },
        };

        tg_ui_item items[MP_MAX_TRACKS + 8];
        int n = 0;

        if (tab == 0) {
            items[n++] = (tg_ui_item){
                .label = "Rescan microSD /Music Folder",
                .detail = "Detects .m4a, .mp3, .aac and .wav sorted alphabetically A-Z",
                .value = count_str, .kind = TG_ITEM_ACTION
            };
            if (pl.count == 0) {
                items[n++] = (tg_ui_item){
                    .label = "No audio tracks found yet",
                    .detail = "Copy .m4a, .mp3, .aac or .wav files into /Music on your microSD card",
                    .kind = TG_ITEM_NOTE
                };
            } else {
                for (int i = 0; i < pl.count && n < MP_MAX_TRACKS + 4; i++) {
                    int is_cur = (i == st.track_idx && st.playing > 0);
                    items[n++] = (tg_ui_item){
                        .label = pl.items[i].title,
                        .detail = is_cur ? (st.playing == 1 ? "Playing now — press OK to pause" : "Paused — press OK to resume") : NULL,
                        .value = mp_fmt_label(pl.items[i].fmt),
                        .tag = is_cur ? (st.playing == 1 ? "playing" : "paused") : NULL,
                        .dot = is_cur ? TG_UI_DOT_GREEN : 0,
                        .kind = TG_ITEM_ACTION
                    };
                }
            }
        } else if (tab == 1) {
            items[n++] = (tg_ui_item){
                .label = st.title[0] ? st.title : "Nothing playing",
                .detail = st.dvr_recording ? "DJI DVR Recording — soundtrack offset locked!" : "Select a song in Songs tab or Down x2 in flight",
                .value = tm_str,
                .dot = st.playing == 1 ? TG_UI_DOT_GREEN : TG_UI_DOT_GREY,
                .kind = TG_ITEM_LIVE
            };
            items[n++] = (tg_ui_item){ .label = st.playing == 1 ? "Pause" : "Play / Resume", .kind = TG_ITEM_ACTION };
            items[n++] = (tg_ui_item){ .label = "Next Track", .kind = TG_ITEM_ACTION };
            items[n++] = (tg_ui_item){ .label = "Previous Track", .kind = TG_ITEM_ACTION };
            items[n++] = (tg_ui_item){ .label = "Stop & Release microSD File", .detail = "Safely closes file handle before plugging USB-C", .kind = TG_ITEM_ACTION };
            items[n++] = (tg_ui_item){
                .label = "Playback Volume", .value = vol_str,
                .pos = cfg.volume, .min = 0, .max = 100, .kind = TG_ITEM_SLIDER
            };
            items[n++] = (tg_ui_item){ .label = "Bluetooth Headphones", .detail = "Pair & connect AirPods or BT earbuds (kb_headphones)", .kind = TG_ITEM_SUBMENU };
            items[n++] = (tg_ui_item){ .label = "Trigger Osmo Action 6 REC", .detail = "Works simultaneously over BLE while BT headphones stay connected", .kind = TG_ITEM_ACTION };
            items[n++] = (tg_ui_item){ .label = "Last DVR Soundtrack", .value = mux_str, .kind = TG_ITEM_ROW };
        } else {
            items[n++] = (tg_ui_item){
                .label = "Embed Song in O4 DVR Video",
                .detail = "Losslessly muxes active .m4a/.mp3/.aac into finished DJI DVR (zero video re-encoding)",
                .value = cfg.embed_dvr ? "On" : "Off", .kind = TG_ITEM_TOGGLE
            };
            items[n++] = (tg_ui_item){
                .label = "DVR Output File",
                .detail = "Safe _MUSIC.MP4 copy keeps original untouched; Replace swaps atomically",
                .value = MP_DVR_OPTS[cfg.dvr_file_mode % MP_NDVR_OPTS], .kind = TG_ITEM_CHOICE
            };
            items[n++] = (tg_ui_item){
                .label = "Quick Drawer Trigger",
                .detail = "Joystick DOWN shortcut over live FPV view (Down x2 / Hold keeps DJI Down x1)",
                .value = MP_TRIG_OPTS[cfg.quick_trigger % MP_NTRIG_OPTS], .kind = TG_ITEM_CHOICE
            };
            items[n++] = (tg_ui_item){
                .label = "Audio Output",
                .detail = "Auto uses BT on ground and USB-C / silent DVR clock in flight (2.4 GHz safe)",
                .value = MP_OUT_OPTS[cfg.audio_output % MP_NOUT_OPTS], .kind = TG_ITEM_CHOICE
            };
            items[n++] = (tg_ui_item){
                .label = "Headphone AVRCP Button",
                .detail = "Optionally map your BT earbuds' Prev or Play/Pause button to trigger Osmo Action 6 REC",
                .value = MP_BTN_OPTS[cfg.bt_button_osmo % MP_NBTN_OPTS], .kind = TG_ITEM_CHOICE
            };
            items[n++] = (tg_ui_item){
                .label = "Playback Loop Mode",
                .value = MP_LOOP_OPTS[cfg.loop_mode % MP_NLOOP_OPTS], .kind = TG_ITEM_CHOICE
            };
            items[n++] = (tg_ui_item){
                .label = "OLED Status Toasts",
                .detail = "Show compact overlays on song change, Osmo REC, and DVR soundtrack saved",
                .value = cfg.hud_toast ? "On" : "Off", .kind = TG_ITEM_TOGGLE
            };
        }

        if (sel[tab] >= n) sel[tab] = n > 0 ? n - 1 : 0;
        if (n > 0 && (items[sel[tab]].kind == TG_ITEM_LIVE || items[sel[tab]].kind == TG_ITEM_ROW || items[sel[tab]].kind == TG_ITEM_NOTE))
            sel[tab] = tg_ui_move(items, n, sel[tab], 1);

        tg_ui_screen scr = {
            .tabs = tabs, .ntabs = 3, .tab = tab, .focus = focus,
            .head = { .title = "G3 Music Player", .note = note[0] ? note : NULL, .note_failed = note_err, .status = tm_str },
            .live = live, .nlive = 2,
            .items = items, .n = n, .sel = sel[tab],
            .hint = "BACK  close"
        };
        tg_ui_pane(ui, &scr);
        tg_ui_present(ui);

        int k = tg_ui_key(ui, 350);
        if (k == TG_UI_EXIT) break;
        if (k == TG_UI_BACK) {
            if (focus == 1) { focus = 0; continue; }
            break;
        }
        if (k == TG_UI_NONE) continue;
        note[0] = '\0'; note_err = 0;

        if (focus == 0) {
            if (k == TG_UI_UP) tab = (tab + 2) % 3;
            else if (k == TG_UI_DOWN) tab = (tab + 1) % 3;
            else if (k == TG_UI_RIGHT || k == TG_UI_OK) focus = 1;
            continue;
        }

        if (k == TG_UI_UP || k == TG_UI_DOWN) {
            sel[tab] = tg_ui_move(items, n, sel[tab], k == TG_UI_DOWN ? 1 : -1);
            continue;
        }

        if (tab == 1 && sel[1] == 5 && (k == TG_UI_LEFT || k == TG_UI_RIGHT)) {
            int nv = cfg.volume + (k == TG_UI_RIGHT ? 5 : -5);
            cfg.volume = nv < 0 ? 0 : nv > 100 ? 100 : nv;
            char cmd[32]; snprintf(cmd, sizeof cmd, "vol %d", cfg.volume);
            ensure_daemon_and_send(cmd);
            snprintf(note, sizeof note, "Volume %d%%", cfg.volume);
            continue;
        }

        if (tab == 2 && (k == TG_UI_LEFT || k == TG_UI_RIGHT) &&
            (items[sel[2]].kind == TG_ITEM_CHOICE || items[sel[2]].kind == TG_ITEM_TOGGLE)) {
            int dir = (k == TG_UI_RIGHT) ? 1 : -1;
            if (sel[2] == 0) cfg.embed_dvr = !cfg.embed_dvr;
            else if (sel[2] == 1) cfg.dvr_file_mode = (cfg.dvr_file_mode + dir + MP_NDVR_OPTS) % MP_NDVR_OPTS;
            else if (sel[2] == 2) cfg.quick_trigger = (cfg.quick_trigger + dir + MP_NTRIG_OPTS) % MP_NTRIG_OPTS;
            else if (sel[2] == 3) cfg.audio_output  = (cfg.audio_output  + dir + MP_NOUT_OPTS) % MP_NOUT_OPTS;
            else if (sel[2] == 4) cfg.bt_button_osmo = (cfg.bt_button_osmo + dir + MP_NBTN_OPTS) % MP_NBTN_OPTS;
            else if (sel[2] == 5) cfg.loop_mode     = (cfg.loop_mode     + dir + MP_NLOOP_OPTS) % MP_NLOOP_OPTS;
            else if (sel[2] == 6) cfg.hud_toast     = !cfg.hud_toast;
            mp_config_save(g_cfg_file, &cfg);
            ensure_daemon_and_send("reload");
            snprintf(note, sizeof note, "Saved live");
            continue;
        }

        if (k == TG_UI_LEFT) { focus = 0; continue; }

        if (k == TG_UI_OK) {
            if (tab == 0) {
                if (sel[0] == 0) {
                    load_library(&cfg, &pl);
                    ensure_daemon_and_send("rescan");
                    snprintf(note, sizeof note, "Found %d song%s", pl.count, pl.count == 1 ? "" : "s");
                } else if (sel[0] - 1 < pl.count) {
                    int idx = sel[0] - 1;
                    char cmd[32]; snprintf(cmd, sizeof cmd, "play %d", idx);
                    ensure_daemon_and_send(cmd);
                    snprintf(note, sizeof note, "▶ %.48s", pl.items[idx].title);
                }
            } else if (tab == 1) {
                if (sel[1] == 1) ensure_daemon_and_send("toggle-play");
                else if (sel[1] == 2) ensure_daemon_and_send("next");
                else if (sel[1] == 3) ensure_daemon_and_send("prev");
                else if (sel[1] == 4) { ensure_daemon_and_send("stop-play"); snprintf(note, sizeof note, "Stopped"); }
                else if (sel[1] == 6) { launch_mod_entry("kb_headphones.0"); break; }
                else if (sel[1] == 7) { ensure_daemon_and_send("osmo-rec"); snprintf(note, sizeof note, "Osmo BLE toggle sent"); }
            } else if (tab == 2) {
                if (sel[2] == 0) cfg.embed_dvr = !cfg.embed_dvr;
                else if (sel[2] == 1) cfg.dvr_file_mode = (cfg.dvr_file_mode + 1) % MP_NDVR_OPTS;
                else if (sel[2] == 2) cfg.quick_trigger = (cfg.quick_trigger + 1) % MP_NTRIG_OPTS;
                else if (sel[2] == 3) cfg.audio_output  = (cfg.audio_output  + 1) % MP_NOUT_OPTS;
                else if (sel[2] == 4) cfg.bt_button_osmo = (cfg.bt_button_osmo + 1) % MP_NBTN_OPTS;
                else if (sel[2] == 5) cfg.loop_mode     = (cfg.loop_mode     + 1) % MP_NLOOP_OPTS;
                else if (sel[2] == 6) cfg.hud_toast     = !cfg.hud_toast;
                mp_config_save(g_cfg_file, &cfg);
                ensure_daemon_and_send("reload");
                snprintf(note, sizeof note, "Saved live");
            }
        }
    }

    tg_ui_close(ui);
    return 0;
}

int main(int argc, char **argv)
{
    init_paths();
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "--quick"))
            return run_quick_drawer();
    return run_full_app();
}
