/*
 * themes — live UI color palettes, widget shapes, and live stock DJI EW11
 * menu theming (Goggles 3 zv902 fw 01.00.1600).
 *
 * 1. Writes TG_PATH_RUN "/" TG_FILE_UI_PALETTE (tg_style_file, version 2)
 *    atomically so every tg_ui screen (Console, Boot Launcher, Settings, Logs,
 *    Analog channels, Cinema Player) redraws immediately with the active theme
 *    and widget shape on both Goggles 3 (zv902) and Goggles N3 (zv300).
 * 2. On Goggles 3 (zv902, build 10.00.67.17), when `stock_menus` is enabled,
 *    also interposes Embedded Wizard 11 drawing primitives (EwPackColor,
 *    EwFillRectangle, EwBmpLoadFrame, EwBmpLoadClut, CoreRoot__DoesNeedUpdate)
 *    so DJI's own native menus recolor live in memory without restarting.
 *    If symbols or build version do not match, falls back cleanly to tg_ui only.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

#include "tg.h"
#include "palettes.h"
#include "stock.h"

TG_MOD("themes");

static const tg_host *H;
static int g_ready;

static int write_all(int fd, const void *buf, size_t n) {
    const unsigned char *p = (const unsigned char *)buf;
    while (n > 0) {
        ssize_t w = write(fd, p, n);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        p += (size_t)w;
        n -= (size_t)w;
    }
    return 0;
}

#if TG_THEME_STOCK_ENABLED

typedef uint32_t (*ew_pack_fn)(int r, int g, int b, int a);
typedef struct { int x1, y1, x2, y2; } ew_rect;
typedef void (*ew_fill_fn)(void *, int, ew_rect, ew_rect, uint32_t, uint32_t, uint32_t, uint32_t, int);
typedef struct { uint32_t magic; int format, w, h; } ew_bitmap;
typedef struct {
    unsigned char *pixels;
    int pitch_x, pitch_y;
    void *reserved[2];
    uint32_t *clut;
} ew_surface;
typedef int (*ew_frame_fn)(const ew_bitmap *, int, ew_surface *);
typedef int (*ew_clut_fn)(const ew_bitmap *, ew_surface *);
typedef int (*ew_update_fn)(void *);
typedef int (*ew_flush_fn)(void *);
typedef int (*ew_clean_fn)(void);
typedef void (*ew_invalidate_fn)(void *, ew_rect);

static void *g_pack, *g_fill, *g_frame, *g_clut, *g_update;
static ew_flush_fn g_flush;
static ew_clean_fn g_clean;
static ew_invalidate_fn g_invalidate;
static void *g_ui_base;
static int g_ew_ready;
static int g_surface_reported;

static pthread_mutex_t g_ew_lock = PTHREAD_MUTEX_INITIALIZER;
static const tg_palette *g_palette;
static const tg_palette *g_wanted_pal;
static const tg_palette *g_applied_pal;
static char g_wanted_name[64];

static const struct { uintptr_t offset; int role; unsigned opacity; } EW_BACKGROUNDS[] = {
    { TG_THEME_STOCK_MENU_BACKGROUND_OFFSET, TG_PAL_CARD, TG_THEME_STOCK_MENU_BACKGROUND_FILL >> 24 },
    { TG_THEME_STOCK_SELECTION_BACKGROUND_OFFSET, TG_PAL_SELECTION, TG_THEME_STOCK_SELECTION_BACKGROUND_OPACITY },
};

static void *ew_resolve(void **slot, const char *name) {
    void *fn = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
    if (!fn) {
        fn = dlsym(RTLD_NEXT, name);
        if (!fn) {
            fprintf(stderr, "themes: %s unavailable\n", name);
            abort();
        }
        __atomic_store_n(slot, fn, __ATOMIC_RELEASE);
    }
    return fn;
}

static void ew_unsupported_surface(const char *what) {
    if (!__atomic_exchange_n(&g_surface_reported, 1, __ATOMIC_RELAXED) && H)
        TG_LOG(H, TG_WARN, "%s: stock art stays unthemed", what);
}

static int ew_stock_bitmap(const ew_bitmap *res) {
    Dl_info info;
    return g_ui_base && dladdr(res, &info) && info.dli_fbase == g_ui_base;
}

static void ew_set_wanted(const tg_palette *pal, const char *name) {
    pthread_mutex_lock(&g_ew_lock);
    g_wanted_pal = pal;
    snprintf(g_wanted_name, sizeof g_wanted_name, "%s", name ? name : "stock");
    pthread_mutex_unlock(&g_ew_lock);
}

__attribute__((visibility("default")))
int CoreRoot__DoesNeedUpdate(void *root) {
    ew_update_fn fn = (ew_update_fn)ew_resolve(&g_update, "CoreRoot__DoesNeedUpdate");
    if (root && __atomic_load_n(&g_ew_ready, __ATOMIC_ACQUIRE)) {
        pthread_mutex_lock(&g_ew_lock);
        const tg_palette *want = g_wanted_pal;
        char wname[64];
        snprintf(wname, sizeof wname, "%s", g_wanted_name);
        pthread_mutex_unlock(&g_ew_lock);
        if (want != g_applied_pal) {
            while (g_flush(NULL)) {}
            __atomic_store_n(&g_palette, want, __ATOMIC_RELEASE);
            int discarded = g_clean();
            g_invalidate(root, (ew_rect){ 0, 0, TG_SCREEN_W, TG_SCREEN_H });
            g_applied_pal = want;
            if (H) TG_LOG(H, TG_INFO, "stock DJI UI theme %s applied live (%d surfaces invalidated)",
                          want ? wname : "original", discarded);
        }
    }
    return fn(root);
}

__attribute__((visibility("default")))
uint32_t EwPackColor(int r, int g, int b, int a) {
    ew_pack_fn fn = (ew_pack_fn)ew_resolve(&g_pack, "EwPackColor");
    const tg_palette *p = __atomic_load_n(&g_palette, __ATOMIC_ACQUIRE);
    if (p) {
        uint32_t rgb = theme_stock_rgb(p, (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b);
        r = (rgb >> 16) & 255;
        g = (rgb >> 8) & 255;
        b = rgb & 255;
    }
    return fn(r, g, b, a);
}

__attribute__((visibility("default")))
void EwFillRectangle(void *target, int frame, ew_rect clip, ew_rect area,
                     uint32_t tl, uint32_t tr, uint32_t br, uint32_t bl, int blend) {
    ew_fill_fn fn = (ew_fill_fn)ew_resolve(&g_fill, "EwFillRectangle");
    const tg_palette *p = __atomic_load_n(&g_palette, __ATOMIC_ACQUIRE);
    if (p && tl == TG_THEME_STOCK_SELECTION_FILL && tr == tl && br == tl && bl == tl) {
        uint32_t c = p->color[TG_PAL_SELECTION];
        tl = tr = br = bl = (c & 0xff00ff00u) | (c >> 16 & 255) | (c & 255) << 16;
    }
    fn(target, frame, clip, area, tl, tr, br, bl, blend);
}

__attribute__((visibility("default")))
int EwBmpLoadFrame(const ew_bitmap *res, int frame, ew_surface *dst) {
    ew_frame_fn fn = (ew_frame_fn)ew_resolve(&g_frame, "EwBmpLoadFrame");
    int ok = fn(res, frame, dst);
    const tg_palette *p = __atomic_load_n(&g_palette, __ATOMIC_ACQUIRE);
    if (!ok || !p || !ew_stock_bitmap(res) || res->format != 1) return ok;
    if (!dst->pixels || dst->pitch_x != 4 || res->w <= 0 || res->h <= 0 ||
        dst->pitch_y < (int64_t)res->w * 4) {
        ew_unsupported_surface("unsupported surface layout");
        return ok;
    }
    int role = -1;
    unsigned opacity = 0;
    uintptr_t offset = (uintptr_t)res - (uintptr_t)g_ui_base;
    for (size_t i = 0; i < sizeof EW_BACKGROUNDS / sizeof EW_BACKGROUNDS[0]; i++) {
        if (offset == EW_BACKGROUNDS[i].offset) {
            role = EW_BACKGROUNDS[i].role;
            opacity = EW_BACKGROUNDS[i].opacity;
            break;
        }
    }
    for (int y = 0; y < res->h; y++) {
        uint32_t *row = (uint32_t *)(dst->pixels + (size_t)y * dst->pitch_y);
        for (int x = 0; x < res->w; x++)
            row[x] = role >= 0 ? theme_background_pixel(p, row[x], role, opacity)
                               : theme_stock_pixel(p, row[x]);
    }
    return ok;
}

__attribute__((visibility("default")))
int EwBmpLoadClut(const ew_bitmap *res, ew_surface *dst) {
    ew_clut_fn fn = (ew_clut_fn)ew_resolve(&g_clut, "EwBmpLoadClut");
    int ok = fn(res, dst);
    const tg_palette *p = __atomic_load_n(&g_palette, __ATOMIC_ACQUIRE);
    if (!ok || !p || !ew_stock_bitmap(res)) return ok;
    if (!dst->clut) {
        ew_unsupported_surface("missing indexed palette");
        return ok;
    }
    for (int i = 0; i < TG_THEME_STOCK_CLUT_ENTRIES; i++)
        dst->clut[i] = theme_stock_pixel(p, dst->clut[i]);
    return ok;
}

static void ew_init(const tg_palette *initial, const char *name) {
#if defined(__ANDROID__)
    char build[PROP_VALUE_MAX] = {0};
    if (__system_property_get("ro.dji.build.version", build) <= 0 ||
        strcmp(build, TG_THEME_STOCK_BUILD_TESTED) != 0) {
        TG_LOG(H, TG_INFO, "themes: stock DJI UI recolor skipped on build '%s' (tested: %s)",
               build[0] ? build : "unknown", TG_THEME_STOCK_BUILD_TESTED);
        return;
    }
#endif
    void *pack = dlsym(RTLD_NEXT, "EwPackColor");
    void *fill_rect = dlsym(RTLD_NEXT, "EwFillRectangle");
    void *load_frame = dlsym(RTLD_NEXT, "EwBmpLoadFrame");
    void *load_clut = dlsym(RTLD_NEXT, "EwBmpLoadClut");
    void *update = dlsym(RTLD_NEXT, "CoreRoot__DoesNeedUpdate");
    ew_flush_fn flush = (ew_flush_fn)dlsym(RTLD_NEXT, "EwFlushTasks");
    ew_clean_fn clean = (ew_clean_fn)dlsym(RTLD_NEXT, "EwCleanSurfaceCache");
    ew_invalidate_fn invalidate = (ew_invalidate_fn)dlsym(RTLD_NEXT, "CoreGroup__InvalidateArea");
    Dl_info info;
    void *theme = dlsym(RTLD_NEXT, "DuThemeTheme_GetColor");
    if (!pack || !fill_rect || !load_frame || !load_clut || !update ||
        !flush || !clean || !invalidate || !theme || !dladdr(theme, &info)) {
        TG_LOG(H, TG_WARN, "themes: stock EW11 symbols unavailable; tg_ui palette only");
        return;
    }
    __atomic_store_n(&g_pack, pack, __ATOMIC_RELEASE);
    __atomic_store_n(&g_fill, fill_rect, __ATOMIC_RELEASE);
    __atomic_store_n(&g_frame, load_frame, __ATOMIC_RELEASE);
    __atomic_store_n(&g_clut, load_clut, __ATOMIC_RELEASE);
    __atomic_store_n(&g_update, update, __ATOMIC_RELEASE);
    g_flush = flush;
    g_clean = clean;
    g_invalidate = invalidate;
    g_ui_base = info.dli_fbase;
    g_applied_pal = initial;
    ew_set_wanted(initial, name);
    __atomic_store_n(&g_palette, initial, __ATOMIC_RELEASE);
    __atomic_store_n(&g_ew_ready, 1, __ATOMIC_RELEASE);
    TG_LOG(H, TG_INFO, "themes: stock DJI EW11 recolor active (%s)", initial ? name : "original");
}

#endif /* TG_THEME_STOCK_ENABLED */

static const tg_palette *resolve_stock_palette(int theme, int *out_stock_on) {
    char m[16];
    int stock_on = 1;
    if (H && H->cfg_get(NULL, "stock_menus", m, sizeof m) > 0)
        stock_on = (m[0] == '1' || m[0] == 't' || m[0] == 'T');
    if (out_stock_on) *out_stock_on = stock_on;
    if (!stock_on || THM_PRESETS[theme].is_stock) return NULL;
    return &THM_PRESETS[theme].palette;
}

static void apply(int init_ew) {
    char tbuf[64], sbuf[64];
    int theme = thm_find(H->cfg_get(NULL, "theme", tbuf, sizeof tbuf) > 0 ? tbuf : THM_DEFAULT_THEME);
    int shape = thm_shape_find(H->cfg_get(NULL, "shape", sbuf, sizeof sbuf) > 0 ? sbuf : THM_DEFAULT_SHAPE);

#if TG_THEME_STOCK_ENABLED
    int stock_on = 1;
    const tg_palette *ew_pal = resolve_stock_palette(theme, &stock_on);
    if (init_ew) ew_init(ew_pal, THM_PRESETS[theme].name);
    else if (__atomic_load_n(&g_ew_ready, __ATOMIC_ACQUIRE)) ew_set_wanted(ew_pal, THM_PRESETS[theme].name);
#else
    (void)init_ew;
    (void)resolve_stock_palette;
#endif

    char path[256], tmp[288];
    snprintf(path, sizeof path, "%s/%s", TG_PATH_RUN, TG_FILE_UI_PALETTE);
    snprintf(tmp, sizeof tmp, "%s/.palette.%d.tmp", TG_PATH_RUN_UI, (int)getpid());

    tg_style_file f;
    if (!thm_build_file(theme, shape, &f)) {
        if (unlink(path) < 0 && errno != ENOENT)
            TG_LOG(H, TG_WARN, "themes: could not remove %s: %s", path, strerror(errno));
        TG_LOG(H, TG_INFO, "theme: %s (stock palette)", THM_PRESETS[theme].name);
        return;
    }

    mkdir(TG_PATH_RUN_UI, 0771);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) {
        TG_LOG(H, TG_WARN, "themes: open %s failed: %s", tmp, strerror(errno));
        return;
    }
    int ok = write_all(fd, &f, sizeof f) == 0;
    if (close(fd) < 0) ok = 0;
    if (!ok || rename(tmp, path) < 0) {
        TG_LOG(H, TG_WARN, "themes: failed to update %s: %s", path, strerror(errno));
        unlink(tmp);
        return;
    }
    TG_LOG(H, TG_INFO, "theme: %s (shape: %s)", THM_PRESETS[theme].name, THM_SHAPES[shape]);
}

__attribute__((visibility("default")))
void tg_mod_changed(int what) {
    if (!(what & TG_CHANGED_CONFIG) || !__atomic_load_n(&g_ready, __ATOMIC_ACQUIRE)) return;
    apply(0);
}

__attribute__((visibility("default")))
int tg_mod_init(const tg_host *host) {
    H = host;
    apply(1);
    __atomic_store_n(&g_ready, 1, __ATOMIC_RELEASE);
    return 0;
}
