// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * fpvos_quickbar.c — Floating Quick Bar over live fpvOS / BetaFPV P1 video.
 *
 * Opened by pushing Joystick UP over a running fpvOS session (preload/guard.c), matching
 * Analog FPV's Quick Bar style: translucent glass bar at the bottom of the 1920x1080 OLED
 * via tg_ui_open_popup_at() so the live digital FPV picture stays visible above it.
 *
 * Tiles (Left/Right navigate, Up/Down choose, OK applies live to fpvos.conf / data/fpvos):
 *   P1 PRESET   Whoop 720p100 · HD 1080p60 · Range 10M · Bench 25mW (1-click BetaFPV P1)
 *   CHANNEL     AUTO · AUTO HOP · 5740 · 5770 · 5805 · 5839 MHz
 *   POWER       25 · 100 · 150 · 200 mW (low_power=1 keeps 25 mW disarmed)
 *   MAX WIDTH   5 · 10 · 20 · 40 MHz (warns that 40 MHz is experimental)
 *   CAMERA EV   -2.0 .. +2.0 live exposure bias
 *   SIGNAL      Live best dBm, MCS, current MHz & quality bars (read-only)
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "fpvos_channels.h"
#include "fpvos_g3_logic.h"
#include "tg_contract.h"
#include "tg_fpvos_contract.h"
#include "tg_ui.h"
#include "tgc.h"

#define BAR_W 1480
#define BAR_H 226
#define BAR_X ((TG_UI_W - BAR_W) / 2)
#define BAR_Y (TG_UI_H - BAR_H - 34)
#define IDLE_MS 12000
#define POLL_MS 250

enum { T_PRESET = 0, T_CHANNEL, T_POWER, T_WIDTH, T_EV, T_SIGNAL, NTILES };

static char g_cfg[320], g_data[320], g_ch_conf[320], g_pwr_file[320], g_live_file[320];

static const int CH_CHOICES[] = { FPVOS_CH_AUTO, FPVOS_CH_HOP, 23, 24, 25, 15 };
#define NCH_CHOICES 6

typedef struct {
    int preset_idx;
    int ch_idx;
    int pwr_idx;
    int width_idx;
    int ev_idx;
    int orig_ch_idx, orig_pwr_idx, orig_width_idx, orig_ev_idx;
    fpvos_live_state live;
    int has_live;
} qb_state;

static void init_paths(void)
{
    const char *rr = getenv("TG_RUN_ROOT");
    const char *dd = getenv("TG_DATA_DIR");
    const char *cf = getenv("TG_CONFIG_FILE");
    const char *mod = getenv("TG_MOD_ID");
    if (cf && *cf && (!mod || !*mod || !strcmp(mod, "fpvos")))
        snprintf(g_cfg, sizeof g_cfg, "%s", cf);
    else
        snprintf(g_cfg, sizeof g_cfg, "%s/%s", TG_PATH_CONFIG, TG_FPVOS_SETTINGS_FILE);

    if (dd && *dd && (!mod || !*mod || !strcmp(mod, "fpvos")))
        snprintf(g_data, sizeof g_data, "%s", dd);
    else
        snprintf(g_data, sizeof g_data, "%s/fpvos", TG_PATH_DATA);

    snprintf(g_ch_conf, sizeof g_ch_conf, "%s/%s", g_data, TG_FPVOS_CONF_FILE);
    snprintf(g_pwr_file, sizeof g_pwr_file, "%s/%s", g_data, TG_FPVOS_POWER_FILE);
    snprintf(g_live_file, sizeof g_live_file, "%s/fpvos/%s",
             rr && *rr ? rr : TG_PATH_RUN, FPVOS_G3_LIVE_FILE);
}

static void load_state(qb_state *s)
{
    memset(s, 0, sizeof *s);
    int ch = fpvos_ch_load(g_data);
    s->ch_idx = 0;
    for (int i = 0; i < NCH_CHOICES; i++) if (CH_CHOICES[i] == ch) { s->ch_idx = i; break; }

    char buf[64];
    int pwr = 25;
    if (tgc_read(g_pwr_file, buf, sizeof buf) > 0) pwr = atoi(buf);
    s->pwr_idx = 0;
    for (int i = 0; i < FPVOS_NP1_POWERS; i++) if (FPVOS_P1_POWERS[i] == pwr) { s->pwr_idx = i; break; }

    fpvos_g3_conf_get(g_cfg, TG_FPVOS_WIDTH_KEY, buf, sizeof buf, "20 MHz");
    s->width_idx = 2; /* 20 MHz */
    for (int i = 0; i < FPVOS_NWIDTH_OPTS; i++) if (!strcasecmp(FPVOS_WIDTH_OPTS[i], buf)) { s->width_idx = i; break; }

    fpvos_g3_conf_get(g_cfg, TG_FPVOS_EV_KEY, buf, sizeof buf, "0");
    s->ev_idx = 6; /* 0 */
    for (int i = 0; i < FPVOS_NEV_OPTS; i++) if (!strcmp(FPVOS_EV_OPTS[i], buf)) { s->ev_idx = i; break; }

    s->orig_ch_idx = s->ch_idx;
    s->orig_pwr_idx = s->pwr_idx;
    s->orig_width_idx = s->width_idx;
    s->orig_ev_idx = s->ev_idx;
    s->has_live = (fpvos_live_read(g_live_file, &s->live) == 0);
}

static uint32_t with_alpha(uint32_t argb, uint32_t a)
{
    return (argb & 0x00ffffffu) | ((a & 0xffu) << 24);
}

static void draw_bars(tg_ui *ui, int x, int y, int level, uint32_t col, uint32_t dim)
{
    for (int i = 0; i < 5; i++) {
        int h = 8 + i * 6;
        tg_ui_rect(ui, x + i * 9, y - h, 6, h, 2, i < level ? col : dim);
    }
}

static void draw(tg_ui *ui, const qb_state *s, int focus, const char *note)
{
    tg_ui_load_palette(ui);
    uint32_t *px = tg_ui_pixels(ui);
    for (int y = BAR_Y; y < BAR_Y + BAR_H; y++)
        memset(px + (size_t)y * TG_UI_W + BAR_X, 0, (size_t)BAR_W * 4u);

    uint32_t c_card   = with_alpha(tg_ui_color(ui, TG_PAL_CARD), 0xE6);
    uint32_t c_tile   = with_alpha(tg_ui_color(ui, TG_PAL_TILE), 0xDC);
    uint32_t c_focus  = with_alpha(tg_ui_color(ui, TG_PAL_ACCENT), 0x30);
    uint32_t c_edge   = with_alpha(tg_ui_color(ui, TG_PAL_CARD_EDGE), 0xE4);
    uint32_t c_text   = tg_ui_color(ui, TG_PAL_TEXT);
    uint32_t c_muted  = tg_ui_color(ui, TG_PAL_MUTED);
    uint32_t c_accent = tg_ui_color(ui, TG_PAL_ACCENT);
    uint32_t c_aink   = tg_ui_color(ui, TG_PAL_ACCENT_INK);

    tg_ui_rect(ui, BAR_X, BAR_Y, BAR_W, BAR_H, 26, c_card);
    tg_ui_outline(ui, BAR_X, BAR_Y, BAR_W, BAR_H, 26, 2, c_edge);

    /* Top ribbon: fpvOS P1 badge + live link stats + bench thermal safety reminder */
    tg_ui_rect(ui, BAR_X + 20, BAR_Y + 14, 152, 32, 16, c_accent);
    tg_ui_text(ui, TG_FONT_SMALL, BAR_X + 34, BAR_Y + 18, "fpvOS · P1", c_aink);

    char hdr[160];
    if (note && *note) {
        snprintf(hdr, sizeof hdr, "%s", note);
    } else if (s->has_live && s->live.video) {
        snprintf(hdr, sizeof hdr, "LINK %d MHz · %d MHz BW · MCS %d · Q %d%% · CSV LOG",
                 s->live.mhz, s->live.width_mhz > 0 ? s->live.width_mhz : 5,
                 s->live.mcs >= 0 ? s->live.mcs : 0, s->live.quality);
    } else {
        snprintf(hdr, sizeof hdr, "Waiting for fpvOS / BetaFPV P1 air unit · UP/DOWN change · OK apply");
    }
    tg_ui_text(ui, TG_FONT_STRONG, BAR_X + 188, BAR_Y + 15, hdr, note && *note ? c_accent : c_text);

    const char *therm = (s->has_live && s->live.armed) ? "ARMED" : "BENCH: USE FAN · 25mW IDLE";
    uint32_t tcol = (s->has_live && s->live.armed) ? TG_UI_DOT_GREEN : TG_UI_DOT_AMBER;
    int tw_b = tg_ui_text_width(ui, TG_FONT_SMALL, therm) + 22;
    tg_ui_rect(ui, BAR_X + BAR_W - 20 - tw_b, BAR_Y + 14, tw_b, 32, 16, with_alpha(tcol, 0x38));
    tg_ui_outline(ui, BAR_X + BAR_W - 20 - tw_b, BAR_Y + 14, tw_b, 32, 16, 1, tcol);
    tg_ui_text(ui, TG_FONT_SMALL, BAR_X + BAR_W - 9 - tw_b, BAR_Y + 18, therm, tcol);

    /* 6 tiles */
    const int pad = 20, gap = 14, ty = BAR_Y + 60, th = 128;
    const int tw = (BAR_W - 2 * pad - (NTILES - 1) * gap) / NTILES;

    char ch_val[24], pwr_val[16], sig_val[16], sig_cap[32];
    int chc = CH_CHOICES[s->ch_idx];
    if (chc == FPVOS_CH_AUTO) snprintf(ch_val, sizeof ch_val, "AUTO");
    else if (chc == FPVOS_CH_HOP) snprintf(ch_val, sizeof ch_val, "HOP");
    else snprintf(ch_val, sizeof ch_val, "%d", fpvos_ch_mhz(chc));
    snprintf(pwr_val, sizeof pwr_val, "%d mW", FPVOS_P1_POWERS[s->pwr_idx]);

    int has_sig = s->has_live && s->live.video && s->live.best_dbm > -128;
    if (has_sig) snprintf(sig_val, sizeof sig_val, "%d", s->live.best_dbm);
    else snprintf(sig_val, sizeof sig_val, "--");
    snprintf(sig_cap, sizeof sig_cap, has_sig ? "SIGNAL · Q%d%%" : "SIGNAL", s->live.quality);

    const char *caps[NTILES] = {
        "P1 PRESET",
        s->ch_idx != s->orig_ch_idx ? "OK TO SET CH" : "CHANNEL",
        s->pwr_idx != s->orig_pwr_idx ? "OK TO SET PWR" : "AIR POWER",
        s->width_idx == 3 ? "WIDTH (EXP)" : (s->width_idx != s->orig_width_idx ? "OK TO SET BW" : "MAX WIDTH"),
        s->ev_idx != s->orig_ev_idx ? "OK TO SET EV" : "CAMERA EV",
        sig_cap
    };
    const char *vals[NTILES] = {
        FPVOS_P1_PRESETS[s->preset_idx].short_name,
        ch_val,
        pwr_val,
        FPVOS_WIDTH_OPTS[s->width_idx],
        FPVOS_EV_OPTS[s->ev_idx],
        sig_val
    };
    const int pending[NTILES] = {
        0,
        s->ch_idx != s->orig_ch_idx,
        s->pwr_idx != s->orig_pwr_idx,
        s->width_idx != s->orig_width_idx || s->width_idx == 3,
        s->ev_idx != s->orig_ev_idx,
        0
    };

    for (int i = 0; i < NTILES; i++) {
        int x = BAR_X + pad + i * (tw + gap);
        int is_f = (i == focus && i < T_SIGNAL);
        tg_ui_rect(ui, x, ty, tw, th, 18, is_f ? c_focus : c_tile);
        if (is_f) tg_ui_outline(ui, x, ty, tw, th, 18, 3, c_accent);

        int cw = tg_ui_text_width(ui, TG_FONT_SMALL, caps[i]);
        tg_ui_text(ui, TG_FONT_SMALL, x + (tw - cw) / 2, ty + 14, caps[i], pending[i] ? TG_UI_DOT_AMBER : c_muted);

        int font = (i == T_PRESET || i == T_WIDTH) ? TG_FONT_STRONG : TG_FONT_TITLE;
        int vw = tg_ui_text_width(ui, font, vals[i]);
        int shift = (i == T_SIGNAL) ? 34 : 0;
        uint32_t vc = pending[i] ? TG_UI_DOT_AMBER : (i == T_SIGNAL && !has_sig) ? c_muted : c_text;
        tg_ui_text(ui, font, x + shift + (tw - shift - vw) / 2, ty + (font == TG_FONT_TITLE ? 54 : 62), vals[i], vc);

        if (i == T_SIGNAL) {
            int lvl = !has_sig ? 0 : s->live.best_dbm >= -55 ? 5 : s->live.best_dbm >= -65 ? 4 :
                      s->live.best_dbm >= -75 ? 3 : s->live.best_dbm >= -85 ? 2 : 1;
            uint32_t bcol = !has_sig ? c_muted : s->live.quality >= 70 ? TG_UI_DOT_GREEN :
                            s->live.quality >= 35 ? TG_UI_DOT_AMBER : TG_UI_DOT_RED;
            draw_bars(ui, x + 16, ty + th - 26, lvl, bcol, with_alpha(c_muted, 0x66));
        }
    }

    tg_ui_text(ui, TG_FONT_SMALL, BAR_X + 24, BAR_Y + BAR_H - 30,
               "LEFT/RIGHT tile   UP/DOWN option   OK apply live   BACK close", c_muted);
    tg_ui_present(ui);
}

int main(void)
{
    init_paths();
    tg_ui *ui = tg_ui_open_popup_at("fpvos_quickbar", BAR_X, BAR_Y, BAR_W, BAR_H);
    if (!ui) return 1;
    tg_ui_key_sounds(ui);
    tg_ui_key_sound(ui, TG_UI_UP);

    qb_state s;
    load_state(&s);
    int focus = T_PRESET;
    int64_t last_key = tgc_mono_ms();
    char note[96] = "";
    draw(ui, &s, focus, note);

    for (;;) {
        int k = tg_ui_key(ui, POLL_MS);
        int64_t now = tgc_mono_ms();
        if (k == TG_UI_EXIT || k == TG_UI_BACK) break;
        if (k != TG_UI_NONE) { last_key = now; note[0] = '\0'; }

        if (k == TG_UI_LEFT && focus > T_PRESET) focus--;
        else if (k == TG_UI_RIGHT && focus < T_EV) focus++;
        else if (k == TG_UI_UP || k == TG_UI_DOWN) {
            int dir = (k == TG_UI_UP) ? 1 : -1;
            if (focus == T_PRESET) s.preset_idx = (s.preset_idx + dir + FPVOS_NP1_PRESETS) % FPVOS_NP1_PRESETS;
            else if (focus == T_CHANNEL) s.ch_idx = (s.ch_idx + dir + NCH_CHOICES) % NCH_CHOICES;
            else if (focus == T_POWER) s.pwr_idx = (s.pwr_idx + dir + FPVOS_NP1_POWERS) % FPVOS_NP1_POWERS;
            else if (focus == T_WIDTH) s.width_idx = (s.width_idx + dir + FPVOS_NWIDTH_OPTS) % FPVOS_NWIDTH_OPTS;
            else if (focus == T_EV) s.ev_idx = (s.ev_idx + dir + FPVOS_NEV_OPTS) % FPVOS_NEV_OPTS;
        } else if (k == TG_UI_OK) {
            if (focus == T_PRESET) {
                if (fpvos_g3_apply_preset(g_cfg, g_data, s.preset_idx) == 0) {
                    snprintf(note, sizeof note, "Applied preset: %s", FPVOS_P1_PRESETS[s.preset_idx].name);
                    int prev_p = s.preset_idx;
                    load_state(&s);
                    s.preset_idx = prev_p;
                } else {
                    snprintf(note, sizeof note, "Failed to save preset");
                }
            } else if (focus == T_CHANNEL) {
                char txt[32];
                fpvos_ch_text(CH_CHOICES[s.ch_idx], txt, sizeof txt);
                if (fpvos_g3_write_atomic(g_ch_conf, txt, strlen(txt)) == 0) {
                    s.orig_ch_idx = s.ch_idx;
                    snprintf(note, sizeof note, "Channel saved live");
                }
            } else if (focus == T_POWER) {
                char txt[16];
                int n = snprintf(txt, sizeof txt, "%d\n", FPVOS_P1_POWERS[s.pwr_idx]);
                if (n > 0 && fpvos_g3_write_atomic(g_pwr_file, txt, (size_t)n) == 0) {
                    s.orig_pwr_idx = s.pwr_idx;
                    snprintf(note, sizeof note, "Air unit power: %d mW", FPVOS_P1_POWERS[s.pwr_idx]);
                }
            } else if (focus == T_WIDTH) {
                if (fpvos_g3_conf_set(g_cfg, TG_FPVOS_WIDTH_KEY, FPVOS_WIDTH_OPTS[s.width_idx]) == 0) {
                    s.orig_width_idx = s.width_idx;
                    snprintf(note, sizeof note, "Max width: %s%s", FPVOS_WIDTH_OPTS[s.width_idx],
                             s.width_idx == 3 ? " (experimental)" : "");
                }
            } else if (focus == T_EV) {
                if (fpvos_g3_conf_set(g_cfg, TG_FPVOS_EV_KEY, FPVOS_EV_OPTS[s.ev_idx]) == 0) {
                    s.orig_ev_idx = s.ev_idx;
                    snprintf(note, sizeof note, "Camera EV: %s", FPVOS_EV_OPTS[s.ev_idx]);
                }
            }
        }

        if (now - last_key > IDLE_MS) break;
        s.has_live = (fpvos_live_read(g_live_file, &s.live) == 0);
        draw(ui, &s, focus, note);
    }

    tg_ui_close(ui);
    return 0;
}
