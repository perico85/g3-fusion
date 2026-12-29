/*
 * cockpit_app.c — G3 Boot Launcher & FPV Cockpit Suite ("use": ["ui"]).
 *
 * Full-screen (or translucent overlay card) console interface built with tg_ui_pane:
 *   - Tab 0 Launch:      Fly Digital (O4/O3), Analog FPV, Raven QuadFusion, PC Display,
 *                        Screen Cast, ELRS Backpack, Head Gestures, Wi-Fi, Settings.
 *   - Tab 1 Personalize: Live on-goggle switcher for all 14 UI Themes, 4 Widget Shapes,
 *                        10 OLED Wallpapers, 9 Sound Packs, 5 Boot Chimes, Buzzer Volume,
 *                        12 HD Betaflight/INAV OSD Fonts, Overlay Icons, Goggles OSD Font,
 *                        and Head Gestures settings — updates config .conf files atomically &
 *                        re-skins the launcher live in front of your eyes!
 *   - Tab 2 Lap Timer:   Interactive FPV stopwatch & split lap recorder (best/avg/delta).
 *   - Tab 3 Checklist:   Pre-flight FPV checklist with live auto-checked Battery & SD.
 *   - Tab 4 5.8G Spec:   Reads real Analog FPV scan-results.txt bars + Raceband reference.
 *   - Tab 5 Media:       MicroSD DCIM DVR clip browser (DJI_*.MOV / *.MP4 sizes & dates).
 *   - Tab 6 System:      Live hardware meters (Battery, CPU/RF Temp, Fan, RAM, SD, Uptime)
 *                        plus Reload UI & G3 Fusion Console shortcuts.
 *
 * Works with the goggles' 5-way joystick and RC Motion 3 pointer/wheel.
 * Press BACK or pick "Fly Digital" anytime to return immediately to DJI's flight screen.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

#include "tg_contract.h"
#include "tg_request.h"
#include "tg_status.h"
#include "tg_ui.h"
#include "tgc.h"
#include "launcher_logic.h"

#define MAX_ROWS 48
#define SD_DCIM "/mnt/media_rw/sdcard0/DCIM"
#define SD_ROOT "/mnt/media_rw/sdcard0"
#define ANALOG_SCAN TG_PATH_ANALOG_DIR "/scan-results.txt"
#define ANALOG_CONF TG_PATH_ANALOG_DIR "/analog.conf"

enum {
    TAB_LAUNCH = 0,
    TAB_PERSONALIZE,
    TAB_TIMER,
    TAB_CHECKLIST,
    TAB_SPECTRUM,
    TAB_MEDIA,
    TAB_SYSTEM,
    TAB_COUNT
};

enum {
    ACT_NONE = 0,
    ACT_EXIT_DJI,
    ACT_LAUNCH_MOD,
    ACT_TOGGLE_MOD,
    ACT_RELOAD_UI,
    ACT_PERS_THEME,
    ACT_PERS_SHAPE,
    ACT_PERS_WALLPAPER,
    ACT_PERS_SOUND,
    ACT_PERS_BOOT_SOUND,
    ACT_PERS_VOLUME,
    ACT_PERS_OSD_FONT,
    ACT_PERS_OSD_ICONS,
    ACT_PERS_GOGGLES_FONT,
    ACT_PERS_GEST_MODE,
    ACT_PERS_GEST_LEFT,
    ACT_PERS_GEST_RIGHT,
    ACT_PERS_GEST_ANGLE,
    ACT_PERS_GEST_INVERT,
    ACT_PERS_BOOT_OPEN,
    ACT_PERS_LAUNCH_STYLE,
    ACT_TIMER_START_LAP,
    ACT_TIMER_PAUSE,
    ACT_TIMER_RESET,
    ACT_CHECK_TOGGLE,
    ACT_CHECK_RESET,
    ACT_MEDIA_DETAIL,
};

typedef struct {
    int kind;
    int idx;
    const char *target;
} row_meta;

/* ---- String scratch pool for current frame -------------------------------- */
static char g_pool[8192];
static size_t g_pool_pos;

static void pool_reset(void) { g_pool_pos = 0; }

static const char *strf(const char *fmt, ...) {
    if (g_pool_pos >= sizeof g_pool - 64) return "";
    char *dst = g_pool + g_pool_pos;
    size_t left = sizeof g_pool - g_pool_pos;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(dst, left, fmt, ap);
    va_end(ap);
    if (n < 0) return "";
    if ((size_t)n >= left) n = (int)left - 1;
    g_pool_pos += (size_t)n + 1;
    return dst;
}

/* ---- Paths & Installed Mod Detection -------------------------------------- */

static char g_run_root[256];
static char g_cur_dir[256];
static char g_cfg_dir[256];
static char g_sd_dcim[256];
static char g_sd_root[256];
static char g_analog_scan[256];
static char g_analog_conf[256];

static struct {
    int analog, fpvos, raven, pcdisplay, cinema, screencast, backpack, head_gestures, osmo_action, music_player, kb_headphones, network;
    int themes, background, sounds, osd_fonts;
} g_has;

static int mod_installed(const char *id) {
    char p[320];
    snprintf(p, sizeof p, "%s/manifests/%s.json", g_cur_dir, id);
    if (access(p, F_OK) == 0) return 1;
    snprintf(p, sizeof p, "%s/mods/%s", g_cur_dir, id);
    return access(p, F_OK) == 0;
}

static void init_env(void) {
    const char *rr = getenv("TG_RUN_ROOT");
    const char *cd = getenv("TG_CURRENT_DIR");
    if (rr && *rr) snprintf(g_run_root, sizeof g_run_root, "%s", rr);
    else tgc_path(g_run_root, sizeof g_run_root, TG_PATH_RUN);
    if (cd && *cd) snprintf(g_cur_dir, sizeof g_cur_dir, "%s", cd);
    else tgc_path(g_cur_dir, sizeof g_cur_dir, TG_PATH_CURRENT);
    tgc_path(g_cfg_dir, sizeof g_cfg_dir, TG_PATH_CONFIG);
    tgc_path(g_sd_dcim, sizeof g_sd_dcim, SD_DCIM);
    tgc_path(g_sd_root, sizeof g_sd_root, SD_ROOT);
    tgc_path(g_analog_scan, sizeof g_analog_scan, ANALOG_SCAN);
    tgc_path(g_analog_conf, sizeof g_analog_conf, ANALOG_CONF);

    g_has.analog        = mod_installed("analog");
    g_has.fpvos         = mod_installed("fpvos");
    g_has.raven         = mod_installed("twotoz_analog");
    g_has.pcdisplay     = mod_installed("pcdisplay");
    g_has.cinema        = mod_installed("cinema_player");
    g_has.screencast    = mod_installed("screencast");
    g_has.backpack      = mod_installed("backpack");
    g_has.head_gestures = mod_installed("head_gestures");
    g_has.osmo_action   = mod_installed("osmo_action");
    g_has.music_player  = mod_installed("music_player");
    g_has.kb_headphones = mod_installed("kb_headphones");
    g_has.network       = mod_installed("network");
    g_has.themes        = mod_installed("themes");
    g_has.background    = mod_installed("background");
    g_has.sounds        = mod_installed("sounds");
    g_has.osd_fonts     = mod_installed("osd_fonts");
}

static void cfg_path(char *out, size_t n, const char *mod) {
    snprintf(out, n, "%s/%s.conf", g_cfg_dir, mod);
}

static int queue_launch(const char *cmd_line) {
    char prefix[300], req[TG_REQUEST_PATH], line[160];
    snprintf(prefix, sizeof prefix, "%s/%s", g_run_root, TG_FILE_LAUNCH);
    int n = snprintf(line, sizeof line, "%s\n", cmd_line);
    if (n <= 0 || (size_t)n >= sizeof line) return -1;
    return tg_request_put(prefix, "cockpit_launcher", line, (size_t)n, req, sizeof req);
}

static int request_reload(void) {
    char p[300];
    snprintf(p, sizeof p, "%s/%s", g_run_root, TG_FILE_RELOAD_REQ);
    return tgc_write_str(p, "cockpit_launcher\n") == 0 ? 0 : -1;
}

/* ---- Hardware Telemetry Sampler ------------------------------------------- */

typedef struct {
    int has_batt, batt_soc, batt_chg, has_batt_temp, batt_temp_c;
    int has_cpu, cpu_c;
    int has_rf, rf_c;
    int has_fan, fan_rpm, fan_pct;
    int has_ram, ram_pct;
    unsigned long long ram_avail_kb, ram_total_kb;
    int has_sd, sd_pct, sd_is_internal;
    double sd_free_gb, sd_total_gb;
    long uptime_s;
    char analog_ch[24];
    int analog_mhz;
} hw_t;

static int cmp_int(const void *a, const void *b) {
    int x = *(const int *)a, y = *(const int *)b;
    return (x > y) - (x < y);
}

static void hw_sample(hw_t *h) {
    memset(h, 0, sizeof *h);
    int soc = 0, chg = 0, tc10 = 0;
    int fb = tgc_battery(&soc, &chg, &tc10);
    h->has_batt = fb >= 1;
    h->has_batt_temp = fb == 2;
    if (fb >= 1) {
        h->batt_soc = soc;
        h->batt_chg = chg;
        h->batt_temp_c = (tc10 + (tc10 < 0 ? -5 : 5)) / 10;
    }

    /* CPU temp */
    char rel[TGC_PATH_MAX], p[TGC_PATH_MAX], b[512];
    tgc_join(rel, sizeof rel, TG_PATH_SOC_MONITOR, "start");
    if (tgc_read(tgc_path(p, sizeof p, rel), b, sizeof b) > 0 && atoi(b) != 0) {
        int v[8], n = 0;
        for (; n < 8; n++) {
            char f[16];
            snprintf(f, sizeof f, "temp%d", n);
            tgc_join(rel, sizeof rel, TG_PATH_SOC_MONITOR, f);
            if (tgc_read(tgc_path(p, sizeof p, rel), b, sizeof b) <= 0) break;
            v[n] = atoi(b);
        }
        if (n > 0) {
            qsort(v, (size_t)n, sizeof v[0], cmp_int);
            int med = n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
            h->cpu_c = (med + 500) / 1000;
            h->has_cpu = 1;
        }
    }

    /* RF temp & Fan */
    char line[256];
    int rft = 0;
    if (tgc_dji_report("rf_temperature_group", line, sizeof line) &&
        sscanf(line, "rf_temperature_group, %*d<-> %d", &rft) == 1 && rft != 0) {
        h->rf_c = (rft + (rft < 0 ? -5 : 5)) / 10;
        h->has_rf = 1;
    }
    if (tgc_dji_report("fan capture cnt[", line, sizeof line)) {
        const char *rp = strstr(line, "rpm[");
        int rpm = 0, tgt = -1;
        if (rp && sscanf(rp, "rpm[%d]", &rpm) == 1) {
            h->fan_rpm = rpm;
            const char *tp = strstr(line, "target[");
            h->fan_pct = (tp && sscanf(tp, "target[%d]", &tgt) == 1 && tgt >= 0 && tgt <= 100) ? tgt : -1;
            h->has_fan = 1;
        }
    }

    /* RAM & Uptime */
    if (tgc_read(tgc_path(p, sizeof p, "/proc/meminfo"), b, sizeof b) > 0 ||
        tgc_read("/proc/meminfo", b, sizeof b) > 0) {
        const char *mt = strstr(b, "MemTotal:"), *ma = strstr(b, "MemAvailable:");
        unsigned long long tot = 0, av = 0;
        if (mt && ma && sscanf(mt, "MemTotal: %llu", &tot) == 1 && sscanf(ma, "MemAvailable: %llu", &av) == 1 && tot > 0) {
            h->ram_total_kb = tot;
            h->ram_avail_kb = av;
            h->ram_pct = (int)((tot - av) * 100ULL / tot);
            h->has_ram = 1;
        }
    }
    if (tgc_read(tgc_path(p, sizeof p, "/proc/uptime"), b, sizeof b) > 0 ||
        tgc_read("/proc/uptime", b, sizeof b) > 0) {
        double up = 0;
        if (sscanf(b, "%lf", &up) == 1 && up >= 0) h->uptime_s = (long)up;
    }

    /* MicroSD / Data storage */
    struct statvfs v;
    if ((statvfs(g_sd_dcim, &v) == 0 || statvfs(g_sd_root, &v) == 0) && v.f_blocks > 0) {
        unsigned long long bs = v.f_frsize ? v.f_frsize : v.f_bsize;
        unsigned long long tot = (unsigned long long)v.f_blocks * bs;
        unsigned long long freeb = (unsigned long long)v.f_bavail * bs;
        h->sd_total_gb = (double)tot / (1024.0 * 1024.0 * 1024.0);
        h->sd_free_gb = (double)freeb / (1024.0 * 1024.0 * 1024.0);
        h->sd_pct = tot ? (int)((tot - freeb) * 100ULL / tot) : 0;
        h->has_sd = 1;
    } else if (statvfs(tgc_path(p, sizeof p, TG_PATH_DATA_ROOT), &v) == 0 && v.f_blocks > 0) {
        unsigned long long bs = v.f_frsize ? v.f_frsize : v.f_bsize;
        unsigned long long tot = (unsigned long long)v.f_blocks * bs;
        unsigned long long freeb = (unsigned long long)v.f_bavail * bs;
        h->sd_total_gb = (double)tot / (1024.0 * 1024.0 * 1024.0);
        h->sd_free_gb = (double)freeb / (1024.0 * 1024.0 * 1024.0);
        h->sd_pct = tot ? (int)((tot - freeb) * 100ULL / tot) : 0;
        h->has_sd = 1;
        h->sd_is_internal = 1;
    }

    /* Last Analog channel */
    char band[8], chs[8], mhzs[16];
    if (cl_conf_get(g_analog_conf, "band", band, sizeof band, "") &&
        cl_conf_get(g_analog_conf, "channel", chs, sizeof chs, "") &&
        cl_conf_get(g_analog_conf, "freq_mhz", mhzs, sizeof mhzs, "")) {
        int mhz = atoi(mhzs);
        if (mhz >= 5000 && mhz <= 6100) {
            snprintf(h->analog_ch, sizeof h->analog_ch, "%c%d", band[0], atoi(chs) + 1);
            h->analog_mhz = mhz;
        }
    }
}

/* ---- Personalization State ------------------------------------------------ */

typedef struct {
    int theme, shape, wallpaper;
    int sound, boot_sound, volume;
    int osd_font, osd_icons, goggles_font;
    int gest_mode, gest_left, gest_right, gest_angle, gest_invert;
    int boot_open, launch_fullscreen;
    int needs_reload;
} pers_t;

static void pers_load(pers_t *p) {
    char fp[300], v[64];
    cfg_path(fp, sizeof fp, "themes");
    cl_conf_get(fp, "theme", v, sizeof v, "Fusion Emerald");
    p->theme = cl_find_option(CL_THEMES, CL_NTHEMES, v, 0);
    cl_conf_get(fp, "shape", v, sizeof v, "Theme default");
    p->shape = cl_find_option(CL_SHAPES, CL_NSHAPES, v, 0);

    cfg_path(fp, sizeof fp, "background");
    cl_conf_get(fp, "picture", v, sizeof v, "Fusion");
    p->wallpaper = cl_find_option(CL_WALLPAPERS, CL_NWALLPAPERS, v, 1);

    cfg_path(fp, sizeof fp, "sounds");
    cl_conf_get(fp, "sound", v, sizeof v, "Wood");
    p->sound = cl_find_option(CL_SOUNDS, CL_NSOUNDS, v, 4);
    cl_conf_get(fp, "boot_sound", v, sizeof v, "Fusion rise");
    p->boot_sound = cl_find_option(CL_BOOT_SOUNDS, CL_NBOOT_SOUNDS, v, 1);
    cl_conf_get(fp, "volume", v, sizeof v, "50");
    p->volume = atoi(v);
    if (p->volume < 10) p->volume = 10;
    if (p->volume > 200) p->volume = 200;

    cfg_path(fp, sizeof fp, "osd_fonts");
    cl_conf_get(fp, "font", v, sizeof v, "auto");
    p->osd_font = cl_find_option(CL_OSD_FONTS, CL_NOSD_FONTS, v, 0);
    cl_conf_get(fp, "icons", v, sizeof v, "auto");
    p->osd_icons = cl_find_option(CL_OSD_ICONS, CL_NOSD_ICONS, v, 0);
    cl_conf_get(fp, "goggles_font", v, sizeof v, "dji");
    p->goggles_font = cl_find_option(CL_GOGGLES_FONTS, CL_NGOGGLES_FONTS, v, 0);

    cfg_path(fp, sizeof fp, "head_gestures");
    cl_conf_get(fp, "trigger_mode", v, sizeof v, "Double gesture");
    p->gest_mode = cl_find_option(CL_GEST_MODES, CL_NGEST_MODES, v, 0);
    cl_conf_get(fp, "left_action", v, sizeof v, "Telemetry HUD");
    p->gest_left = cl_find_option(CL_GEST_ACTIONS, CL_NGEST_ACTIONS, v, 1);
    cl_conf_get(fp, "right_action", v, sizeof v, "Toggle Record");
    p->gest_right = cl_find_option(CL_GEST_ACTIONS, CL_NGEST_ACTIONS, v, 2);
    cl_conf_get(fp, "angle_deg", v, sizeof v, "35");
    p->gest_angle = atoi(v);
    if (p->gest_angle < 20) p->gest_angle = 20;
    if (p->gest_angle > 55) p->gest_angle = 55;
    cl_conf_get(fp, "invert_yaw", v, sizeof v, "0");
    p->gest_invert = !strcmp(v, "1") || !strcmp(v, "true") || !strcmp(v, "on");

    cfg_path(fp, sizeof fp, "cockpit_launcher");
    cl_conf_get(fp, "open_on_boot", v, sizeof v, "1");
    p->boot_open = strcmp(v, "0") && strcmp(v, "false") && strcmp(v, "off");
    cl_conf_get(fp, "launch_style", v, sizeof v, "Overlay card");
    p->launch_fullscreen = !strcmp(v, "Fullscreen");
}

static int save_conf_key(const char *mod, const char *key, const char *val) {
    char fp[300];
    cfg_path(fp, sizeof fp, mod);
    return cl_conf_set(fp, key, val);
}

/* ---- Build Rows for Each Tab ---------------------------------------------- */

static tg_ui_item g_items[MAX_ROWS];
static row_meta g_meta[MAX_ROWS];
static int g_nrows;

static void add_row(tg_ui_item it, row_meta m) {
    if (g_nrows >= MAX_ROWS) return;
    g_items[g_nrows] = it;
    g_meta[g_nrows] = m;
    g_nrows++;
}

static void sort_rows(int start, int end) {
    if (start < 0) start = 0;
    if (end > g_nrows) end = g_nrows;
    for (int i = start + 1; i < end; i++) {
        tg_ui_item it = g_items[i];
        row_meta mt = g_meta[i];
        int j = i;
        while (j > start && cl_str_cmp_ci(g_items[j - 1].label, it.label) > 0) {
            g_items[j] = g_items[j - 1];
            g_meta[j] = g_meta[j - 1];
            j--;
        }
        g_items[j] = it;
        g_meta[j] = mt;
    }
}

static int live_mod_status(const char *mod_id, char *val, size_t vcap) {
    char p[300], buf[TG_HOME_STATUS_MAX];
    snprintf(p, sizeof p, "%s/%s/%s", g_run_root, mod_id, TG_HOME_STATUS);
    if (tg_status_read(p, buf, sizeof buf) < 0) return -1;
    tg_status st;
    tg_status_parse(buf, &st);
    if (!tg_status_writer_alive(&st)) return -1;
    if (val && vcap) snprintf(val, vcap, "%s", st.value[0] ? st.value : "Active");
    return st.tone;
}

static uint32_t tone_dot(int tone) {
    switch (tone) {
    case TG_TONE_GREEN: return TG_UI_DOT_GREEN;
    case TG_TONE_AMBER: return TG_UI_DOT_AMBER;
    case TG_TONE_RED:   return TG_UI_DOT_RED;
    case TG_TONE_BLUE:  return TG_UI_DOT_BLUE;
    default:            return TG_UI_DOT_GREY;
    }
}

static void build_launch_tab(const hw_t *hw, const pers_t *pers) {
    add_row((tg_ui_item){
        .label = "Fly Digital (O4 / O3)",
        .value = "DJI Flight View",
        .detail = "Exit launcher immediately into live video",
        .kind = TG_ITEM_HERO,
        .icon = TG_ICON_HOME,
        .dot = TG_UI_DOT_GREEN,
        .keys = "OK  launch",
    }, (row_meta){ ACT_EXIT_DJI, 0, NULL });

    add_row((tg_ui_item){ .label = "COCKPIT APPS & LINKS", .kind = TG_ITEM_HEADER }, (row_meta){ ACT_NONE, 0, NULL });

    int mod_start = g_nrows;
    const char *ch_txt = hw->analog_mhz ? strf("%s · %d MHz", hw->analog_ch, hw->analog_mhz) : "5.8 GHz 4-Ant";

    if (g_has.analog) {
        add_row((tg_ui_item){
            .label = "Analog FPV · G3 Fusion",
            .value = ch_txt,
            .detail = "Open 5.8 GHz channel tuner & band scanner",
            .kind = TG_ITEM_SUBMENU,
            .icon = TG_ICON_SIGNAL,
            .level = 4,
            .dot = TG_UI_DOT_AMBER,
        }, (row_meta){ ACT_LAUNCH_MOD, 0, "analog" });
    }
    if (g_has.cinema) {
        add_row((tg_ui_item){
            .label = "Cinema Player (microSD)",
            .detail = "Play H.264/HEVC movies off microSD (2D & hardware 3D SBS)",
            .kind = TG_ITEM_SUBMENU,
            .icon = TG_ICON_DISPLAY,
        }, (row_meta){ ACT_LAUNCH_MOD, 0, "cinema_player" });
    }
    if (g_has.backpack) {
        char sv[48] = "Off";
        int tn = live_mod_status("backpack", sv, sizeof sv);
        add_row((tg_ui_item){
            .label = "ELRS Backpack (Boxer / Nomad)",
            .detail = "Toggle ESP-NOW head tracking & VTX sync",
            .value = tn >= 0 ? strf("%s", sv) : "Off",
            .kind = TG_ITEM_ACTION,
            .icon = TG_ICON_WIFI,
            .dot = tn >= 0 ? tone_dot(tn) : TG_UI_DOT_GREY,
        }, (row_meta){ ACT_TOGGLE_MOD, 0, "backpack" });
    }
    if (g_has.fpvos) {
        char sv[48] = "Ready";
        int tn = live_mod_status("fpvos", sv, sizeof sv);
        add_row((tg_ui_item){
            .label = "fpvOS (BetaFPV P1)",
            .detail = "Direct 5.8 GHz digital HD receiver (720p100 / 1080p60) + Quick Bar & CSV log",
            .value = (tn >= 0 && sv[0]) ? strf("%s", sv) : "Ready",
            .kind = TG_ITEM_SUBMENU,
            .icon = TG_ICON_SIGNAL,
            .dot = tn >= 0 ? tone_dot(tn) : TG_UI_DOT_BLUE,
        }, (row_meta){ ACT_LAUNCH_MOD, 0, "fpvos" });
    }
    if (g_has.head_gestures) {
        char sv[48] = "Off";
        int tn = live_mod_status("head_gestures", sv, sizeof sv);
        add_row((tg_ui_item){
            .label = "Head Gestures (100 Hz IMU)",
            .detail = "Toggle hands-free HUD, DVR, Osmo & Music gesture daemon",
            .value = tn >= 0 ? strf("%s", sv) : "Off",
            .kind = TG_ITEM_ACTION,
            .icon = TG_ICON_SETTINGS,
            .dot = tn >= 0 ? tone_dot(tn) : TG_UI_DOT_GREY,
        }, (row_meta){ ACT_TOGGLE_MOD, 0, "head_gestures" });
    }
    if (g_has.kb_headphones) {
        add_row((tg_ui_item){
            .label = "Bluetooth Headphones",
            .detail = "Pair AirPods / BT earbuds (A2DP + AVRCP, coexists with Osmo BLE)",
            .kind = TG_ITEM_SUBMENU,
            .icon = TG_ICON_DEVICES,
        }, (row_meta){ ACT_LAUNCH_MOD, 0, "kb_headphones" });
    }
    if (g_has.music_player) {
        char sv[48] = "Ready";
        int tn = live_mod_status("music_player", sv, sizeof sv);
        add_row((tg_ui_item){
            .label = "Music Player & O4 DVR Mix",
            .detail = "microSD /Music player (BT / USB-C) + lossless O4 DVR soundtrack",
            .value = (tn >= 0 && sv[0]) ? strf("%s", sv) : "Ready",
            .kind = TG_ITEM_SUBMENU,
            .icon = TG_ICON_DEVICES,
            .dot = tn >= 0 ? tone_dot(tn) : TG_UI_DOT_BLUE,
        }, (row_meta){ ACT_LAUNCH_MOD, 0, "music_player" });
    }
    if (g_has.osmo_action) {
        char sv[48] = "", mac[24] = "", fp[300];
        int tn = live_mod_status("osmo_action", sv, sizeof sv);
        cfg_path(fp, sizeof fp, "osmo_action");
        cl_conf_get(fp, "camera_mac", mac, sizeof mac, "");
        add_row((tg_ui_item){
            .label = "Osmo Action 6 BLE",
            .detail = mac[0] ? strf("Linked %s · Start/Stop REC over G3 BLE", mac)
                             : "Connect & control DJI Osmo Action 6 over G3 BLE",
            .value = (tn >= 0 && sv[0]) ? strf("%s", sv) : (mac[0] ? "Ready" : "Setup"),
            .kind = TG_ITEM_SUBMENU,
            .icon = TG_ICON_DEVICES,
            .dot = tn >= 0 ? tone_dot(tn) : (mac[0] ? TG_UI_DOT_GREEN : TG_UI_DOT_GREY),
        }, (row_meta){ ACT_LAUNCH_MOD, 0, "osmo_action" });
    }
    if (g_has.raven) {
        add_row((tg_ui_item){
            .label = "Raven Analog · QuadFusion",
            .value = !g_has.analog ? ch_txt : NULL,
            .detail = g_has.analog ? "Alternative 4-antenna 5.8 GHz analog receiver"
                                   : "Open 5.8 GHz channel tuner & band scanner",
            .kind = TG_ITEM_SUBMENU,
            .icon = TG_ICON_SIGNAL,
            .level = !g_has.analog ? 4 : 0,
            .dot = !g_has.analog ? TG_UI_DOT_AMBER : 0,
        }, (row_meta){ ACT_LAUNCH_MOD, 0, "twotoz_analog" });
    }
    if (g_has.pcdisplay) {
        add_row((tg_ui_item){
            .label = "Remote Display",
            .detail = "Wireless Android Cast (:4175), Phone Cinema & USB-C monitor",
            .kind = TG_ITEM_SUBMENU,
            .icon = TG_ICON_DISPLAY,
        }, (row_meta){ ACT_LAUNCH_MOD, 0, "pcdisplay" });
    }
    if (g_has.screencast) {
        char sv[48] = "Ready";
        int tn = live_mod_status("screencast", sv, sizeof sv);
        add_row((tg_ui_item){
            .label = "Screen Cast",
            .detail = "Stream live goggles view over USB or Wi-Fi",
            .value = tn >= 0 ? strf("%s", sv) : "Off",
            .kind = TG_ITEM_SUBMENU,
            .icon = TG_ICON_CAST,
            .dot = tn >= 0 ? tone_dot(tn) : 0,
        }, (row_meta){ ACT_LAUNCH_MOD, 0, "screencast" });
    }
    if (g_has.network) {
        char sv[48] = "Off";
        int tn = live_mod_status("network", sv, sizeof sv);
        add_row((tg_ui_item){
            .label = "Wi-Fi Network",
            .detail = "Toggle goggles hotspot or joined Wi-Fi link",
            .value = tn >= 0 ? strf("%s", sv) : "Off",
            .kind = TG_ITEM_ACTION,
            .icon = TG_ICON_ROUTER,
            .dot = tn >= 0 ? tone_dot(tn) : TG_UI_DOT_GREY,
        }, (row_meta){ ACT_TOGGLE_MOD, 0, "network" });
    }

    sort_rows(mod_start, g_nrows);

    add_row((tg_ui_item){
        .label = "Mod Settings (Wi-Fi, Analog, Logs)",
        .detail = strf("Theme: %s · Sound: %s", CL_THEMES[pers->theme], CL_SOUNDS[pers->sound]),
        .kind = TG_ITEM_SUBMENU,
        .icon = TG_ICON_SETTINGS,
    }, (row_meta){ ACT_LAUNCH_MOD, 0, "core.settings" });
}

static void build_personalize_tab(const pers_t *p) {
    add_row((tg_ui_item){ .label = "BOOT LAUNCHER", .kind = TG_ITEM_HEADER }, (row_meta){ ACT_NONE, 0, NULL });
    add_row((tg_ui_item){
        .label = "Auto-Open on Boot",
        .detail = "Open G3 Boot Launcher once when goggles turn on",
        .value = p->boot_open ? "On" : "Off",
        .kind = TG_ITEM_CHOICE,
        .tag = "live",
    }, (row_meta){ ACT_PERS_BOOT_OPEN, 0, NULL });
    add_row((tg_ui_item){
        .label = "Launcher Display Style",
        .detail = "Overlay card (compact) or Fullscreen (takes effect on next open)",
        .value = p->launch_fullscreen ? "Fullscreen" : "Overlay card",
        .kind = TG_ITEM_CHOICE,
    }, (row_meta){ ACT_PERS_LAUNCH_STYLE, 0, NULL });

    add_row((tg_ui_item){ .label = "LOOK & FEEL (LIVE)", .kind = TG_ITEM_HEADER }, (row_meta){ ACT_NONE, 0, NULL });
    if (g_has.themes) {
        add_row((tg_ui_item){
            .label = "UI Theme",
            .detail = "14 live OLED interfaces (OK for full list)",
            .value = CL_THEMES[p->theme],
            .kind = TG_ITEM_PICKER,
            .tag = "live",
        }, (row_meta){ ACT_PERS_THEME, 0, NULL });
        add_row((tg_ui_item){
            .label = "Widget Shape",
            .detail = "Corners & Retro 95 3D bevel override",
            .value = CL_SHAPES[p->shape],
            .kind = TG_ITEM_CHOICE,
            .tag = "live",
        }, (row_meta){ ACT_PERS_SHAPE, 0, NULL });
    }
    if (g_has.background) {
        add_row((tg_ui_item){
            .label = "Wallpaper",
            .detail = "10 OLED dark backgrounds or uploaded photo",
            .value = CL_WALLPAPERS[p->wallpaper],
            .kind = TG_ITEM_PICKER,
            .tag = "live",
        }, (row_meta){ ACT_PERS_WALLPAPER, 0, NULL });
    }

    if (g_has.sounds) {
        add_row((tg_ui_item){ .label = "PIEZO SOUNDS & CHIMES (LIVE)", .kind = TG_ITEM_HEADER }, (row_meta){ ACT_NONE, 0, NULL });
        add_row((tg_ui_item){
            .label = "Button Sound Pack",
            .detail = "Plays a live preview on change",
            .value = CL_SOUNDS[p->sound],
            .kind = TG_ITEM_PICKER,
            .tag = "live",
        }, (row_meta){ ACT_PERS_SOUND, 0, NULL });
        add_row((tg_ui_item){
            .label = "Startup Boot Chime",
            .detail = "Melody played when G3 Fusion finishes booting",
            .value = CL_BOOT_SOUNDS[p->boot_sound],
            .kind = TG_ITEM_CHOICE,
            .tag = "live",
        }, (row_meta){ ACT_PERS_BOOT_SOUND, 0, NULL });
        add_row((tg_ui_item){
            .label = "Buzzer Volume",
            .value = strf("%d %%", p->volume),
            .kind = TG_ITEM_SLIDER,
            .pos = p->volume,
            .min = 10,
            .max = 200,
            .tag = "live",
        }, (row_meta){ ACT_PERS_VOLUME, 0, NULL });
    }

    if (g_has.osd_fonts) {
        add_row((tg_ui_item){ .label = "HD OSD FONTS (BETAFLIGHT / INAV)", .kind = TG_ITEM_HEADER }, (row_meta){ ACT_NONE, 0, NULL });
        add_row((tg_ui_item){
            .label = "Flight Controller Font",
            .detail = "Betaflight / INAV DisplayPort bitmap font",
            .value = CL_OSD_FONTS[p->osd_font],
            .kind = TG_ITEM_PICKER,
            .tag = "live",
        }, (row_meta){ ACT_PERS_OSD_FONT, 0, NULL });
        add_row((tg_ui_item){
            .label = "Overlay Symbols",
            .detail = "Battery, arrows & horizon icon set",
            .value = CL_OSD_ICONS[p->osd_icons],
            .kind = TG_ITEM_CHOICE,
            .tag = "live",
        }, (row_meta){ ACT_PERS_OSD_ICONS, 0, NULL });
        add_row((tg_ui_item){
            .label = "Goggles Readout Font",
            .detail = "Voltage, timer & bitrate font (needs UI reload)",
            .value = CL_GOGGLES_FONTS[p->goggles_font],
            .kind = TG_ITEM_CHOICE,
        }, (row_meta){ ACT_PERS_GOGGLES_FONT, 0, NULL });
        if (p->needs_reload) {
            add_row((tg_ui_item){
                .label = "Reload Goggles UI Now",
                .detail = "Applies Goggles Readout Font change (~1 s)",
                .kind = TG_ITEM_ACTION,
                .icon = TG_ICON_REBOOT,
            }, (row_meta){ ACT_RELOAD_UI, 0, NULL });
        }
    }

    if (g_has.osmo_action) {
        char sv[48] = "", mac[24] = "", fp[300];
        int tn = live_mod_status("osmo_action", sv, sizeof sv);
        cfg_path(fp, sizeof fp, "osmo_action");
        cl_conf_get(fp, "camera_mac", mac, sizeof mac, "");
        add_row((tg_ui_item){
            .label = "Osmo Action 6 BLE",
            .detail = mac[0] ? strf("Linked %s · Start/Stop REC over G3 BLE", mac)
                             : "Connect & control DJI Osmo Action 6 over G3 BLE",
            .value = (tn >= 0 && sv[0]) ? strf("%s", sv) : (mac[0] ? "Ready" : "Setup"),
            .kind = TG_ITEM_SUBMENU,
            .icon = TG_ICON_DEVICES,
            .dot = tn >= 0 ? tone_dot(tn) : (mac[0] ? TG_UI_DOT_GREEN : TG_UI_DOT_GREY),
        }, (row_meta){ ACT_LAUNCH_MOD, 0, "osmo_action" });
    }
    if (g_has.fpvos) {
        char sv[48] = "Ready";
        int tn = live_mod_status("fpvos", sv, sizeof sv);
        add_row((tg_ui_item){
            .label = "fpvOS (BetaFPV P1)",
            .detail = "Direct 5.8 GHz digital HD receiver (720p100 / 1080p60) + Quick Bar & CSV log",
            .value = (tn >= 0 && sv[0]) ? strf("%s", sv) : "Ready",
            .kind = TG_ITEM_SUBMENU,
            .icon = TG_ICON_SIGNAL,
            .dot = tn >= 0 ? tone_dot(tn) : TG_UI_DOT_BLUE,
        }, (row_meta){ ACT_LAUNCH_MOD, 0, "fpvos" });
    }
    if (g_has.head_gestures) {
        add_row((tg_ui_item){ .label = "HEAD GESTURES (100 HZ IMU)", .kind = TG_ITEM_HEADER }, (row_meta){ ACT_NONE, 0, NULL });
        add_row((tg_ui_item){
            .label = "Trigger Mode",
            .value = CL_GEST_MODES[p->gest_mode],
            .kind = TG_ITEM_CHOICE,
            .tag = "live",
        }, (row_meta){ ACT_PERS_GEST_MODE, 0, NULL });
        add_row((tg_ui_item){
            .label = "Turn Left Action",
            .value = CL_GEST_ACTIONS[p->gest_left],
            .kind = TG_ITEM_CHOICE,
            .tag = "live",
        }, (row_meta){ ACT_PERS_GEST_LEFT, 0, NULL });
        add_row((tg_ui_item){
            .label = "Turn Right Action",
            .value = CL_GEST_ACTIONS[p->gest_right],
            .kind = TG_ITEM_CHOICE,
            .tag = "live",
        }, (row_meta){ ACT_PERS_GEST_RIGHT, 0, NULL });
        add_row((tg_ui_item){
            .label = "Trigger Angle",
            .value = strf("%d °", p->gest_angle),
            .kind = TG_ITEM_SLIDER,
            .pos = p->gest_angle,
            .min = 20,
            .max = 55,
            .tag = "live",
        }, (row_meta){ ACT_PERS_GEST_ANGLE, 0, NULL });
        add_row((tg_ui_item){
            .label = "Invert Left / Right",
            .detail = "Swap left and right yaw turn directions",
            .value = p->gest_invert ? "On" : "Off",
            .kind = TG_ITEM_CHOICE,
            .tag = "live",
        }, (row_meta){ ACT_PERS_GEST_INVERT, 0, NULL });
        add_row((tg_ui_item){
            .label = "Calibrate Head Center",
            .detail = "Set your current head pose as neutral 0° center",
            .value = "Zero now",
            .kind = TG_ITEM_ACTION,
            .icon = TG_ICON_SETTINGS,
        }, (row_meta){ ACT_TOGGLE_MOD, 0, "head_gestures.1" });
    }
}

static void build_timer_tab(const cl_timer *tm, int64_t now_ms) {
    char cur[24], best[24], avg[24];
    cl_fmt_lap(cur, sizeof cur, cl_timer_current_ms(tm, now_ms));
    int bi = cl_timer_best_idx(tm);
    if (bi >= 0) cl_fmt_lap(best, sizeof best, tm->laps[bi]);
    else snprintf(best, sizeof best, "--:--.--");
    if (tm->nlaps > 0) cl_fmt_lap(avg, sizeof avg, cl_timer_avg_ms(tm));
    else snprintf(avg, sizeof avg, "--:--.--");

    add_row((tg_ui_item){
        .label = tm->running ? "CURRENT LAP" : "STOPWATCH",
        .value = strf("%s", cur),
        .detail = tm->running ? "Press OK to record split lap" : "Press OK to start timing",
        .kind = TG_ITEM_HERO,
        .icon = TG_ICON_CLOCK,
        .dot = tm->running ? TG_UI_DOT_GREEN : TG_UI_DOT_GREY,
        .keys = tm->running ? "OK  lap" : "OK  start",
    }, (row_meta){ ACT_TIMER_START_LAP, 0, NULL });

    add_row((tg_ui_item){
        .label = "BEST LAP",
        .value = strf("%s", best),
        .detail = strf("%d lap%s · avg %s", tm->nlaps, tm->nlaps == 1 ? "" : "s", avg),
        .kind = TG_ITEM_HERO,
        .icon = TG_ICON_TAG,
        .dot = bi >= 0 ? TG_UI_DOT_BLUE : TG_UI_DOT_GREY,
    }, (row_meta){ ACT_NONE, 0, NULL });

    add_row((tg_ui_item){
        .label = tm->running ? "Pause Stopwatch" : "Resume Stopwatch",
        .kind = TG_ITEM_ACTION,
        .icon = TG_ICON_CLOCK,
    }, (row_meta){ ACT_TIMER_PAUSE, 0, NULL });
    add_row((tg_ui_item){
        .label = "Reset Session & Laps",
        .kind = TG_ITEM_ACTION,
        .icon = TG_ICON_REBOOT,
    }, (row_meta){ ACT_TIMER_RESET, 0, NULL });

    add_row((tg_ui_item){ .label = "RECORDED LAPS", .kind = TG_ITEM_HEADER }, (row_meta){ ACT_NONE, 0, NULL });
    if (tm->nlaps == 0) {
        add_row((tg_ui_item){ .label = "No laps recorded yet — press OK on Current Lap", .kind = TG_ITEM_NOTE },
                (row_meta){ ACT_NONE, 0, NULL });
        return;
    }
    for (int i = tm->nlaps - 1; i >= 0 && g_nrows < MAX_ROWS; i--) {
        char lt[24];
        cl_fmt_lap(lt, sizeof lt, tm->laps[i]);
        const char *tag = (i == bi) ? "BEST" : NULL;
        const char *delta = (bi >= 0 && i != bi)
            ? strf("+%.2fs", (double)(tm->laps[i] - tm->laps[bi]) / 1000.0)
            : (i == bi ? "fastest" : "");
        add_row((tg_ui_item){
            .label = strf("Lap %02d  ·  %s", i + 1, delta),
            .value = strf("%s", lt),
            .kind = TG_ITEM_ROW,
            .icon = TG_ICON_CLOCK,
            .tag = tag,
        }, (row_meta){ ACT_NONE, 0, NULL });
    }
}

static void build_checklist_tab(const cl_checklist *cl, const hw_t *hw) {
    int batt_ok = hw->has_batt && hw->batt_soc >= 30;
    int sd_ok = hw->has_sd && hw->sd_free_gb >= 2.0;
    int done = cl_checklist_done_count(cl, batt_ok, sd_ok);
    int ready = done == CL_CHECK_TOTAL;

    add_row((tg_ui_item){
        .label = "FLIGHT READINESS",
        .value = ready ? "READY TO FLY" : strf("%d / %d Checked", done, CL_CHECK_TOTAL),
        .detail = ready ? "All pre-flight checks clear — select Fly Digital" : "Verify items below before arming",
        .kind = TG_ITEM_HERO,
        .icon = TG_ICON_INFO,
        .dot = ready ? TG_UI_DOT_GREEN : TG_UI_DOT_AMBER,
        .keys = ready ? "OK  fly" : NULL,
    }, (row_meta){ ready ? ACT_EXIT_DJI : ACT_NONE, 0, NULL });

    add_row((tg_ui_item){ .label = "AUTOMATIC HARDWARE CHECKS", .kind = TG_ITEM_HEADER }, (row_meta){ ACT_NONE, 0, NULL });
    add_row((tg_ui_item){
        .label = "Goggles Battery (>= 30%)",
        .value = hw->has_batt ? strf("%d%%%s", hw->batt_soc, hw->batt_chg ? " CHG" : "") : "Unknown",
        .tag = batt_ok ? "OK" : "CHECK",
        .kind = TG_ITEM_ROW,
        .icon = TG_ICON_BATTERY,
    }, (row_meta){ ACT_NONE, 0, NULL });
    add_row((tg_ui_item){
        .label = "MicroSD Free Space (>= 2 GB)",
        .value = hw->has_sd ? strf("%.1f GB free", hw->sd_free_gb) : "No card",
        .tag = sd_ok ? "OK" : "LOW",
        .kind = TG_ITEM_ROW,
        .icon = TG_ICON_STORAGE,
    }, (row_meta){ ACT_NONE, 0, NULL });

    add_row((tg_ui_item){ .label = "PILOT PRE-FLIGHT CHECKS", .kind = TG_ITEM_HEADER }, (row_meta){ ACT_NONE, 0, NULL });
    for (int i = 0; i < CL_CHECK_MANUAL; i++) {
        add_row((tg_ui_item){
            .label = CL_CHECK_LABELS[i],
            .detail = CL_CHECK_DETAILS[i],
            .value = cl->manual[i] ? "1" : "0",
            .kind = TG_ITEM_TOGGLE,
        }, (row_meta){ ACT_CHECK_TOGGLE, i, NULL });
    }
    add_row((tg_ui_item){
        .label = "Reset Checklist",
        .kind = TG_ITEM_ACTION,
        .icon = TG_ICON_REBOOT,
    }, (row_meta){ ACT_CHECK_RESET, 0, NULL });
}

static void build_spectrum_tab(const cl_scan_list *scan) {
    if (scan->n > 0) {
        const cl_scan_entry *top = &scan->e[0];
        add_row((tg_ui_item){
            .label = "LAST 5.8 GHZ SCAN",
            .value = strf("%d Video Hit%s", scan->hits, scan->hits == 1 ? "" : "s"),
            .detail = strf("Peak: %c%d (%d MHz) at %d dBm", top->band, top->ch, top->freq_mhz, top->dbm),
            .kind = TG_ITEM_HERO,
            .icon = TG_ICON_SIGNAL,
            .level = 4,
            .dot = scan->hits > 0 ? TG_UI_DOT_GREEN : TG_UI_DOT_AMBER,
        }, (row_meta){ ACT_NONE, 0, NULL });
    } else {
        add_row((tg_ui_item){
            .label = "5.8 GHZ SPECTRUM",
            .value = "No scan data yet",
            .detail = "Run a band scan in Analog FPV to populate signal bars",
            .kind = TG_ITEM_HERO,
            .icon = TG_ICON_SIGNAL,
            .dot = TG_UI_DOT_GREY,
        }, (row_meta){ ACT_NONE, 0, NULL });
    }

    if (g_has.analog) {
        add_row((tg_ui_item){
            .label = "Run Live Band Scan in Analog FPV",
            .detail = "Opens Analog channel scanner and updates spectrum data",
            .kind = TG_ITEM_SUBMENU,
            .icon = TG_ICON_SIGNAL,
        }, (row_meta){ ACT_LAUNCH_MOD, 0, "analog" });
    }

    if (scan->n > 0) {
        add_row((tg_ui_item){ .label = "DETECTED CHANNELS (STRONGEST FIRST)", .kind = TG_ITEM_HEADER },
                (row_meta){ ACT_NONE, 0, NULL });
        int lim = scan->n > 14 ? 14 : scan->n;
        for (int i = 0; i < lim && g_nrows < MAX_ROWS; i++) {
            const cl_scan_entry *e = &scan->e[i];
            int pct = cl_dbm_to_pct(e->dbm);
            add_row((tg_ui_item){
                .label = strf("%c%d · %d MHz", e->band, e->ch, e->freq_mhz),
                .value = strf("%d dBm", e->dbm),
                .detail = e->hit ? "Active CVBS video carrier" : "RF noise floor",
                .kind = TG_ITEM_METER,
                .icon = TG_ICON_SIGNAL,
                .level = pct >= 75 ? 4 : pct >= 50 ? 3 : pct >= 30 ? 2 : 1,
                .pos = pct,
                .min = 0,
                .max = 100,
                .dot = e->hit ? TG_UI_DOT_GREEN : TG_UI_DOT_GREY,
            }, (row_meta){ ACT_NONE, 0, NULL });
        }
    } else {
        add_row((tg_ui_item){ .label = "RACEBAND (R) QUICK REFERENCE", .kind = TG_ITEM_HEADER },
                (row_meta){ ACT_NONE, 0, NULL });
        for (int i = 0; i < 8; i++) {
            add_row((tg_ui_item){
                .label = strf("Raceband R%d", i + 1),
                .value = strf("%d MHz", CL_RACEBAND_MHZ[i]),
                .kind = TG_ITEM_ROW,
                .icon = TG_ICON_SIGNAL,
            }, (row_meta){ ACT_NONE, 0, NULL });
        }
    }
}

static void build_media_tab(const cl_media_list *ml, const hw_t *hw) {
    char tsz[24];
    cl_fmt_size(tsz, sizeof tsz, ml->total_bytes);
    add_row((tg_ui_item){
        .label = hw->sd_is_internal ? "INTERNAL DATA" : "MICROSD STORAGE",
        .value = hw->has_sd ? strf("%.1f GB free", hw->sd_free_gb) : "No SD card",
        .detail = strf("%d DVR clip%s (%s total)", ml->total_clips, ml->total_clips == 1 ? "" : "s", tsz),
        .kind = TG_ITEM_METER,
        .icon = TG_ICON_STORAGE,
        .pos = hw->has_sd ? hw->sd_pct : 0,
        .min = 0,
        .max = 100,
        .dot = hw->sd_pct >= 90 ? TG_UI_DOT_RED : hw->sd_pct >= 75 ? TG_UI_DOT_AMBER : 0,
    }, (row_meta){ ACT_NONE, 0, NULL });

    add_row((tg_ui_item){ .label = "RECENT DVR RECORDINGS (DCIM)", .kind = TG_ITEM_HEADER },
            (row_meta){ ACT_NONE, 0, NULL });
    if (ml->n == 0) {
        add_row((tg_ui_item){
            .label = "No .MOV / .MP4 recordings found in /mnt/media_rw/sdcard0/DCIM",
            .kind = TG_ITEM_NOTE,
        }, (row_meta){ ACT_NONE, 0, NULL });
        return;
    }
    for (int i = 0; i < ml->n && g_nrows < MAX_ROWS; i++) {
        const cl_media_item *it = &ml->items[i];
        char sz[24], dt[32];
        cl_fmt_size(sz, sizeof sz, it->bytes);
        struct tm tm;
        localtime_r(&it->mtime, &tm);
        snprintf(dt, sizeof dt, "%04d-%02d-%02d %02d:%02d",
                 tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
        add_row((tg_ui_item){
            .label = strf("%s/%s", it->folder, it->name),
            .detail = strf("%s · %s (OK for info)", sz, dt),
            .value = strf("%s", sz),
            .kind = TG_ITEM_SUBMENU,
            .icon = TG_ICON_PICTURE,
        }, (row_meta){ ACT_MEDIA_DETAIL, i, NULL });
    }
}

static void build_system_tab(const hw_t *hw) {
    add_row((tg_ui_item){ .label = "LIVE GOGGLES TELEMETRY", .kind = TG_ITEM_HEADER }, (row_meta){ ACT_NONE, 0, NULL });
    add_row((tg_ui_item){
        .label = "Battery",
        .value = hw->has_batt ? strf("%d%%", hw->batt_soc) : "Unknown",
        .detail = hw->has_batt_temp ? strf("%d °C%s", hw->batt_temp_c, hw->batt_chg ? " · charging" : "")
                                    : (hw->batt_chg ? "Charging" : "Pack MCU"),
        .kind = TG_ITEM_METER,
        .icon = TG_ICON_BATTERY,
        .pos = hw->has_batt ? hw->batt_soc : 0,
        .min = 0,
        .max = 100,
        .dot = hw->has_batt && hw->batt_soc <= 20 ? TG_UI_DOT_RED : hw->has_batt && hw->batt_soc <= 35 ? TG_UI_DOT_AMBER : TG_UI_DOT_GREEN,
    }, (row_meta){ ACT_NONE, 0, NULL });

    add_row((tg_ui_item){
        .label = "CPU / RF Temp",
        .value = hw->has_cpu ? strf("%d °C", hw->cpu_c) : "Unknown",
        .detail = hw->has_rf ? strf("RF radio: %d °C", hw->rf_c) : "On-chip monitor",
        .kind = TG_ITEM_METER,
        .icon = TG_ICON_THERMOMETER,
        .pos = hw->has_cpu ? hw->cpu_c : 0,
        .min = 20,
        .max = 95,
        .dot = hw->cpu_c >= 80 ? TG_UI_DOT_RED : hw->cpu_c >= 68 ? TG_UI_DOT_AMBER : 0,
    }, (row_meta){ ACT_NONE, 0, NULL });

    add_row((tg_ui_item){
        .label = "Cooling Fan",
        .value = hw->has_fan ? strf("%d rpm", hw->fan_rpm) : "Unknown",
        .detail = hw->has_fan && hw->fan_pct >= 0 ? strf("Target %d%%", hw->fan_pct) : "Fan tachometer",
        .kind = TG_ITEM_METER,
        .icon = TG_ICON_FAN,
        .pos = hw->has_fan && hw->fan_pct >= 0 ? hw->fan_pct : 0,
        .min = 0,
        .max = 100,
    }, (row_meta){ ACT_NONE, 0, NULL });

    char ram_free[24] = "Unknown";
    if (hw->has_ram) cl_fmt_size(ram_free, sizeof ram_free, hw->ram_avail_kb * 1024ULL);
    add_row((tg_ui_item){
        .label = "Memory (RAM)",
        .value = hw->has_ram ? strf("%s free", ram_free) : "Unknown",
        .detail = strf("Uptime %ldm %lds", hw->uptime_s / 60, hw->uptime_s % 60),
        .kind = TG_ITEM_METER,
        .icon = TG_ICON_MEMORY,
        .pos = hw->has_ram ? hw->ram_pct : 0,
        .min = 0,
        .max = 100,
    }, (row_meta){ ACT_NONE, 0, NULL });

    add_row((tg_ui_item){ .label = "SYSTEM ACTIONS", .kind = TG_ITEM_HEADER }, (row_meta){ ACT_NONE, 0, NULL });
    add_row((tg_ui_item){
        .label = "Open G3 Fusion Console",
        .detail = "Full mod settings, live logs, reboot & power off",
        .kind = TG_ITEM_SUBMENU,
        .icon = TG_ICON_SETTINGS,
    }, (row_meta){ ACT_LAUNCH_MOD, 0, "core.settings" });
    add_row((tg_ui_item){
        .label = "Reload Goggles UI",
        .detail = "Restarts dji_glasses cleanly with active mods (~2 s)",
        .kind = TG_ITEM_ACTION,
        .icon = TG_ICON_REBOOT,
    }, (row_meta){ ACT_RELOAD_UI, 0, NULL });
    add_row((tg_ui_item){
        .label = "Exit to DJI Flight View",
        .detail = "Close Boot Launcher and return to stock HUD",
        .kind = TG_ITEM_ACTION,
        .icon = TG_ICON_HOME,
    }, (row_meta){ ACT_EXIT_DJI, 0, NULL });
}

/* ---- Main Event Loop ------------------------------------------------------ */

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    init_env();

    /* Read our own display style & start tab */
    char my_cfg[300], style_v[32], tab_v[32];
    cfg_path(my_cfg, sizeof my_cfg, "cockpit_launcher");
    cl_conf_get(my_cfg, "launch_style", style_v, sizeof style_v, "Overlay card");
    cl_conf_get(my_cfg, "default_tab", tab_v, sizeof tab_v, "Launch");

    int use_popup = !strcmp(style_v, "Overlay card");
    tg_ui *ui = use_popup ? tg_ui_open_popup("cockpit_launcher") : tg_ui_open("cockpit_launcher");
    if (!ui) return 1;

    tg_ui_pointer(ui, 1);
    tg_ui_key_sounds(ui);
    tg_ui_load_palette(ui);

    int tab = cl_find_option(CL_TABS, CL_NTABS, tab_v, TAB_LAUNCH);
    int focus = 1; /* start directly on content pane so OK launches immediately! */
    int sel = 0;

    hw_t hw;
    pers_t pers;
    memset(&pers, 0, sizeof pers);
    cl_timer timer;
    cl_timer_reset(&timer);
    cl_checklist check;
    memset(&check, 0, sizeof check);
    cl_scan_list scan;
    memset(&scan, 0, sizeof scan);
    cl_media_list media;
    memset(&media, 0, sizeof media);

    hw_sample(&hw);
    pers_load(&pers);
    char scan_buf[16384];
    if (tgc_read(g_analog_scan, scan_buf, sizeof scan_buf) > 0) cl_scan_parse(scan_buf, &scan);
    cl_media_scan(g_sd_dcim, &media);

    char note[64] = "";
    int note_fail = 0;
    int64_t note_until = 0;
    int64_t last_hw = tgc_mono_ms();
    int64_t last_pal = last_hw;

    static const int TAB_ICONS[TAB_COUNT] = {
        TG_ICON_HOME, TG_ICON_PICTURE, TG_ICON_CLOCK, TG_ICON_INFO,
        TG_ICON_SIGNAL, TG_ICON_STORAGE, TG_ICON_CPU,
    };
    static const char *const RAIL_LABELS[TAB_COUNT] = {
        "Launch", "Personalize", "Timer", "Checks", "Spectrum", "Media", "System",
    };

    for (;;) {
        int64_t now = tgc_mono_ms();
        if (now - last_hw >= 2000) {
            last_hw = now;
            hw_sample(&hw);
        }
        if (now - last_pal >= 250) {
            last_pal = now;
            tg_ui_load_palette(ui); /* live theme recolor while open! */
        }
        if (note[0] && now >= note_until) note[0] = 0;

        pool_reset();
        g_nrows = 0;
        switch (tab) {
        case TAB_LAUNCH:      build_launch_tab(&hw, &pers); break;
        case TAB_PERSONALIZE: build_personalize_tab(&pers); break;
        case TAB_TIMER:       build_timer_tab(&timer, now); break;
        case TAB_CHECKLIST:   build_checklist_tab(&check, &hw); break;
        case TAB_SPECTRUM:    build_spectrum_tab(&scan); break;
        case TAB_MEDIA:       build_media_tab(&media, &hw); break;
        case TAB_SYSTEM:      build_system_tab(&hw); break;
        }
        if (g_nrows > 0) {
            if (sel < 0 || sel >= g_nrows) sel = 0;
            int valid = tg_ui_move(g_items, g_nrows, sel, 0);
            if (valid >= 0) sel = valid;
        }

        tg_ui_tab tabs[TAB_COUNT];
        for (int i = 0; i < TAB_COUNT; i++) {
            const char *val = NULL;
            uint32_t dot = 0;
            if (i == TAB_TIMER && timer.running) { val = "RUN"; dot = TG_UI_DOT_GREEN; }
            else if (i == TAB_CHECKLIST) {
                int d = cl_checklist_done_count(&check, hw.has_batt && hw.batt_soc >= 30, hw.has_sd && hw.sd_free_gb >= 2.0);
                val = strf("%d/%d", d, CL_CHECK_TOTAL);
                dot = d == CL_CHECK_TOTAL ? TG_UI_DOT_GREEN : TG_UI_DOT_AMBER;
            } else if (i == TAB_SPECTRUM && scan.hits > 0) {
                val = strf("%d", scan.hits);
                dot = TG_UI_DOT_GREEN;
            } else if (i == TAB_MEDIA && media.total_clips > 0) {
                val = strf("%d", media.total_clips);
            }
            tabs[i] = (tg_ui_tab){ .label = RAIL_LABELS[i], .icon = TAB_ICONS[i], .dot = dot, .value = val };
        }

        tg_ui_line live[2];
        int nlive = 0;
        if (hw.has_batt) {
            live[nlive++] = (tg_ui_line){
                .label = "Battery",
                .value = strf("%d%%%s", hw.batt_soc, hw.batt_chg ? "+" : ""),
                .dot = hw.batt_soc <= 20 ? TG_UI_DOT_RED : hw.batt_soc <= 35 ? TG_UI_DOT_AMBER : TG_UI_DOT_GREEN,
            };
        }
        if (hw.has_cpu) {
            live[nlive++] = (tg_ui_line){
                .label = "CPU Temp",
                .value = strf("%d °C", hw.cpu_c),
                .dot = hw.cpu_c >= 80 ? TG_UI_DOT_RED : hw.cpu_c >= 68 ? TG_UI_DOT_AMBER : TG_UI_DOT_BLUE,
            };
        } else if (hw.has_sd) {
            live[nlive++] = (tg_ui_line){
                .label = "SD Free",
                .value = strf("%.1f GB", hw.sd_free_gb),
                .dot = hw.sd_free_gb < 2.0 ? TG_UI_DOT_RED : TG_UI_DOT_GREEN,
            };
        }

        tg_ui_screen sc = {
            .tabs = tabs,
            .ntabs = TAB_COUNT,
            .tab = tab,
            .focus = focus,
            .head = {
                .title = tab == TAB_LAUNCH ? "G3 Fusion Cockpit" : CL_TABS[tab],
                .status = tab == TAB_LAUNCH ? "DJI Goggles 3" : NULL,
                .note = note[0] ? note : NULL,
                .note_failed = note_fail,
            },
            .live = live,
            .nlive = nlive,
            .items = g_items,
            .n = g_nrows,
            .sel = sel,
            .hint = focus ? "BACK  rail / DJI" : "BACK  DJI flight view",
        };
        tg_ui_pane(ui, &sc);
        tg_ui_present(ui);

        int timeout = (tab == TAB_TIMER && timer.running) ? 65 : 250;
        int key = tg_ui_key(ui, timeout);
        if (key == TG_UI_EXIT) break;
        if (key == TG_UI_NONE) continue;

        /* Pointer hover / click support (RC Motion 3) */
        if (key == TG_UI_POINT || key == TG_UI_CLICK) {
            tg_ui_target hit = tg_ui_hit(ui);
            if (hit.zone == TG_UI_TAB && hit.index >= 0 && hit.index < TAB_COUNT) {
                if (tab != hit.index) { tab = hit.index; sel = 0; }
                focus = (key == TG_UI_CLICK) ? 1 : 0;
                continue;
            }
            if (hit.zone == TG_UI_ITEM && hit.index >= 0 && hit.index < g_nrows) {
                focus = 1;
                sel = hit.index;
                if (key == TG_UI_POINT) continue;
                if (hit.part == TG_UI_PREV) key = TG_UI_LEFT;
                else key = TG_UI_OK;
            } else {
                continue;
            }
        }

        /* Rail navigation */
        if (!focus) {
            if (key == TG_UI_BACK) break; /* immediately returns to DJI flight view! */
            if (key == TG_UI_UP) { tab = (tab + TAB_COUNT - 1) % TAB_COUNT; sel = 0; }
            else if (key == TG_UI_DOWN) { tab = (tab + 1) % TAB_COUNT; sel = 0; }
            else if (key == TG_UI_RIGHT || key == TG_UI_OK) {
                focus = 1;
                sel = 0;
                if (tab == TAB_SPECTRUM && tgc_read(g_analog_scan, scan_buf, sizeof scan_buf) > 0)
                    cl_scan_parse(scan_buf, &scan);
                else if (tab == TAB_MEDIA)
                    cl_media_scan(g_sd_dcim, &media);
            }
            continue;
        }

        /* Content pane navigation */
        if (key == TG_UI_BACK) {
            focus = 0;
            continue;
        }
        if (key == TG_UI_UP) {
            sel = tg_ui_move(g_items, g_nrows, sel, -1);
            continue;
        }
        if (key == TG_UI_DOWN) {
            sel = tg_ui_move(g_items, g_nrows, sel, 1);
            continue;
        }

        row_meta m = (sel >= 0 && sel < g_nrows) ? g_meta[sel] : (row_meta){ ACT_NONE, 0, NULL };
        int is_adjust = (m.kind >= ACT_PERS_THEME && m.kind <= ACT_PERS_LAUNCH_STYLE);
        if (key == TG_UI_LEFT && !is_adjust && m.kind != ACT_CHECK_TOGGLE) {
            focus = 0;
            continue;
        }

        /* Dispatch actions */
        if (m.kind == ACT_EXIT_DJI && key == TG_UI_OK) {
            break;
        } else if (m.kind == ACT_TOGGLE_MOD && key == TG_UI_OK && m.target) {
            int r = queue_launch(m.target);
            note_fail = (r != 0);
            snprintf(note, sizeof note, "%s: %s", r == 0 ? "Toggled" : "Failed", m.target);
            note_until = now + 2000;
        } else if (m.kind == ACT_LAUNCH_MOD && key == TG_UI_OK && m.target) {
            tg_ui_hide(ui);
            tg_ui_close(ui);
            ui = NULL;
            queue_launch(m.target);
            break;
        } else if (m.kind == ACT_RELOAD_UI && key == TG_UI_OK) {
            int ok = tg_ui_dialog(ui, "Reload Goggles UI?",
                                  "Restarts DJI's menu cleanly with your active mods and fonts (~2 seconds).",
                                  "Reload now", "Cancel", 0);
            if (ok == 1) {
                tg_ui_close(ui);
                ui = NULL;
                request_reload();
                break;
            }
        } else if (m.kind == ACT_TIMER_START_LAP && key == TG_UI_OK) {
            cl_timer_start_or_lap(&timer, tgc_mono_ms());
        } else if (m.kind == ACT_TIMER_PAUSE && key == TG_UI_OK) {
            cl_timer_toggle_pause(&timer, tgc_mono_ms());
        } else if (m.kind == ACT_TIMER_RESET && key == TG_UI_OK) {
            cl_timer_reset(&timer);
            snprintf(note, sizeof note, "Timer reset");
            note_fail = 0;
            note_until = now + 1500;
        } else if (m.kind == ACT_CHECK_TOGGLE && (key == TG_UI_OK || key == TG_UI_LEFT || key == TG_UI_RIGHT)) {
            if (m.idx >= 0 && m.idx < CL_CHECK_MANUAL)
                check.manual[m.idx] = !check.manual[m.idx];
        } else if (m.kind == ACT_CHECK_RESET && key == TG_UI_OK) {
            memset(&check, 0, sizeof check);
            snprintf(note, sizeof note, "Checklist cleared");
            note_fail = 0;
            note_until = now + 1500;
        } else if (m.kind == ACT_MEDIA_DETAIL && key == TG_UI_OK && m.idx >= 0 && m.idx < media.n) {
            const cl_media_item *it = &media.items[m.idx];
            char sz[24], body[512];
            cl_fmt_size(sz, sizeof sz, it->bytes);
            struct tm tm;
            localtime_r(&it->mtime, &tm);
            snprintf(body, sizeof body,
                     "File: %s\nFolder: %s\nSize: %s\nDate: %04d-%02d-%02d %02d:%02d:%02d\n\nPath:\n%s\n\n"
                     "Tip: Play recordings in DJI's Album menu or copy via USB-C mass storage.",
                     it->name, it->folder, sz,
                     tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec,
                     it->full_path);
            tg_ui_detail(ui, it->name, body, 0);
        } else if (is_adjust) {
            int dir = key == TG_UI_LEFT ? -1 : 1;
            int r = -1;
            int changed = 0;

            if (m.kind == ACT_PERS_THEME) {
                int next = key == TG_UI_OK
                    ? tg_ui_dropdown(ui, "UI Theme (14 OLED interfaces)", CL_THEMES, CL_NTHEMES, pers.theme)
                    : cl_step_wrap(pers.theme, CL_NTHEMES, dir);
                if (next >= 0 && next != pers.theme) {
                    pers.theme = next;
                    r = save_conf_key("themes", "theme", CL_THEMES[pers.theme]);
                    changed = 1;
                }
            } else if (m.kind == ACT_PERS_SHAPE) {
                pers.shape = cl_step_wrap(pers.shape, CL_NSHAPES, dir);
                r = save_conf_key("themes", "shape", CL_SHAPES[pers.shape]);
                changed = 1;
            } else if (m.kind == ACT_PERS_WALLPAPER) {
                int next = key == TG_UI_OK
                    ? tg_ui_dropdown(ui, "OLED Wallpaper", CL_WALLPAPERS, CL_NWALLPAPERS, pers.wallpaper)
                    : cl_step_wrap(pers.wallpaper, CL_NWALLPAPERS, dir);
                if (next >= 0 && next != pers.wallpaper) {
                    pers.wallpaper = next;
                    r = save_conf_key("background", "picture", CL_WALLPAPERS[pers.wallpaper]);
                    changed = 1;
                }
            } else if (m.kind == ACT_PERS_SOUND) {
                int next = key == TG_UI_OK
                    ? tg_ui_dropdown(ui, "Button Sound Pack", CL_SOUNDS, CL_NSOUNDS, pers.sound)
                    : cl_step_wrap(pers.sound, CL_NSOUNDS, dir);
                if (next >= 0 && next != pers.sound) {
                    pers.sound = next;
                    r = save_conf_key("sounds", "sound", CL_SOUNDS[pers.sound]);
                    changed = 1;
                }
            } else if (m.kind == ACT_PERS_BOOT_SOUND) {
                pers.boot_sound = cl_step_wrap(pers.boot_sound, CL_NBOOT_SOUNDS, dir);
                r = save_conf_key("sounds", "boot_sound", CL_BOOT_SOUNDS[pers.boot_sound]);
                changed = 1;
            } else if (m.kind == ACT_PERS_VOLUME) {
                int nv = pers.volume + dir * 10;
                if (nv < 10) nv = 10;
                if (nv > 200) nv = 200;
                if (nv != pers.volume) {
                    pers.volume = nv;
                    char vb[16];
                    snprintf(vb, sizeof vb, "%d", pers.volume);
                    r = save_conf_key("sounds", "volume", vb);
                    changed = 1;
                }
            } else if (m.kind == ACT_PERS_OSD_FONT) {
                int next = key == TG_UI_OK
                    ? tg_ui_dropdown(ui, "HD OSD Font (Betaflight / INAV)", CL_OSD_FONTS, CL_NOSD_FONTS, pers.osd_font)
                    : cl_step_wrap(pers.osd_font, CL_NOSD_FONTS, dir);
                if (next >= 0 && next != pers.osd_font) {
                    pers.osd_font = next;
                    r = save_conf_key("osd_fonts", "font", CL_OSD_FONTS[pers.osd_font]);
                    changed = 1;
                }
            } else if (m.kind == ACT_PERS_OSD_ICONS) {
                pers.osd_icons = cl_step_wrap(pers.osd_icons, CL_NOSD_ICONS, dir);
                r = save_conf_key("osd_fonts", "icons", CL_OSD_ICONS[pers.osd_icons]);
                changed = 1;
            } else if (m.kind == ACT_PERS_GOGGLES_FONT) {
                pers.goggles_font = cl_step_wrap(pers.goggles_font, CL_NGOGGLES_FONTS, dir);
                r = save_conf_key("osd_fonts", "goggles_font", CL_GOGGLES_FONTS[pers.goggles_font]);
                if (r == 0) pers.needs_reload = 1;
                changed = 1;
            } else if (m.kind == ACT_PERS_GEST_MODE) {
                pers.gest_mode = cl_step_wrap(pers.gest_mode, CL_NGEST_MODES, dir);
                r = save_conf_key("head_gestures", "trigger_mode", CL_GEST_MODES[pers.gest_mode]);
                changed = 1;
            } else if (m.kind == ACT_PERS_GEST_LEFT) {
                pers.gest_left = cl_step_wrap(pers.gest_left, CL_NGEST_ACTIONS, dir);
                r = save_conf_key("head_gestures", "left_action", CL_GEST_ACTIONS[pers.gest_left]);
                changed = 1;
            } else if (m.kind == ACT_PERS_GEST_RIGHT) {
                pers.gest_right = cl_step_wrap(pers.gest_right, CL_NGEST_ACTIONS, dir);
                r = save_conf_key("head_gestures", "right_action", CL_GEST_ACTIONS[pers.gest_right]);
                changed = 1;
            } else if (m.kind == ACT_PERS_GEST_ANGLE) {
                int na = pers.gest_angle + dir * 5;
                if (na < 20) na = 20;
                if (na > 55) na = 55;
                if (na != pers.gest_angle) {
                    pers.gest_angle = na;
                    char ab[16];
                    snprintf(ab, sizeof ab, "%d", pers.gest_angle);
                    r = save_conf_key("head_gestures", "angle_deg", ab);
                    changed = 1;
                }
            } else if (m.kind == ACT_PERS_GEST_INVERT) {
                pers.gest_invert = !pers.gest_invert;
                r = save_conf_key("head_gestures", "invert_yaw", pers.gest_invert ? "1" : "0");
                changed = 1;
            } else if (m.kind == ACT_PERS_BOOT_OPEN) {
                pers.boot_open = !pers.boot_open;
                r = save_conf_key("cockpit_launcher", "open_on_boot", pers.boot_open ? "1" : "0");
                changed = 1;
            } else if (m.kind == ACT_PERS_LAUNCH_STYLE) {
                pers.launch_fullscreen = !pers.launch_fullscreen;
                r = save_conf_key("cockpit_launcher", "launch_style",
                                  pers.launch_fullscreen ? "Fullscreen" : "Overlay card");
                changed = 1;
            }

            if (changed) {
                note_fail = (r != 0);
                snprintf(note, sizeof note, "%s",
                         r == 0 ? (m.kind == ACT_PERS_GOGGLES_FONT ? "Saved (reload UI)" : "Applied live")
                                : "Save failed");
                note_until = now + 2200;
            }
        }
    }

    if (ui) tg_ui_close(ui);
    return 0;
}
