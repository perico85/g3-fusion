/* Host unit test driver for EW11 live stock DJI menu theming in mods/themes/themes.c.
 * SPDX-License-Identifier: AGPL-3.0-or-later */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <assert.h>
#include <dlfcn.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static void *fake_dlsym(void *, const char *);
static int fake_dladdr(const void *, Dl_info *);
#define dlsym fake_dlsym
#define dladdr fake_dladdr
#include "../themes.c"
#undef dlsym
#undef dladdr

static const char *g_cfg_theme = "Fusion Emerald";
static const char *g_cfg_shape = "Theme default";
static const char *g_cfg_stock = "1";
static int g_lib_base, g_ext_base;
static int g_pending_tasks, g_cleans, g_invalidations, g_pack_rgb[4];
static uint32_t g_fill_c[4];

static int fake_update(void *root) { return root == &g_lib_base; }
static int fake_flush(void *t) { assert(!t); if (!g_pending_tasks) return 0; g_pending_tasks--; return 1; }
static int fake_clean(void) { assert(!g_pending_tasks); g_cleans++; return 3; }
static void fake_invalidate(void *root, ew_rect r) {
    assert(root == &g_lib_base && !g_pending_tasks);
    assert(r.x1 == 0 && r.y1 == 0 && r.x2 == TG_SCREEN_W && r.y2 == TG_SCREEN_H);
    g_invalidations++;
}
static uint32_t fake_pack(int r, int g, int b, int a) {
    g_pack_rgb[0] = r; g_pack_rgb[1] = g; g_pack_rgb[2] = b; g_pack_rgb[3] = a;
    return 0x11223344u;
}
static void fake_fill(void *t, int idx, ew_rect c, ew_rect a,
                      uint32_t tl, uint32_t tr, uint32_t br, uint32_t bl, int blend) {
    (void)t; (void)idx; (void)c; (void)a; (void)blend;
    g_fill_c[0] = tl; g_fill_c[1] = tr; g_fill_c[2] = br; g_fill_c[3] = bl;
}
static int fake_frame(const ew_bitmap *res, int idx, ew_surface *dst) { (void)res; (void)idx; (void)dst; return 1; }
static int fake_clut(const ew_bitmap *res, ew_surface *dst) { (void)res; (void)dst; return 1; }

static void *fake_dlsym(void *handle, const char *name) {
    assert(handle == RTLD_NEXT);
    if (!strcmp(name, "EwPackColor")) return (void *)fake_pack;
    if (!strcmp(name, "EwFillRectangle")) return (void *)fake_fill;
    if (!strcmp(name, "EwBmpLoadFrame")) return (void *)fake_frame;
    if (!strcmp(name, "EwBmpLoadClut")) return (void *)fake_clut;
    if (!strcmp(name, "CoreRoot__DoesNeedUpdate")) return (void *)fake_update;
    if (!strcmp(name, "EwFlushTasks")) return (void *)fake_flush;
    if (!strcmp(name, "EwCleanSurfaceCache")) return (void *)fake_clean;
    if (!strcmp(name, "CoreGroup__InvalidateArea")) return (void *)fake_invalidate;
    if (!strcmp(name, "DuThemeTheme_GetColor")) return &g_lib_base;
    return NULL;
}

static int fake_dladdr(const void *addr, Dl_info *info) {
    memset(info, 0, sizeof *info);
    if (addr == &g_lib_base) { info->dli_fbase = &g_lib_base; return 1; }
    if ((const char *)addr >= (const char *)&g_lib_base &&
        (const char *)addr < (const char *)&g_lib_base + 4096) {
        info->dli_fbase = &g_lib_base;
        return 1;
    }
    info->dli_fbase = &g_ext_base;
    return 1;
}

static void fake_log(char lvl, const char *comp, const char *fmt, ...) { (void)lvl; (void)comp; (void)fmt; }
static int fake_cfg_get(const char *mod, const char *key, char *out, int outlen) {
    (void)mod;
    if (!strcmp(key, "theme")) return snprintf(out, (size_t)outlen, "%s", g_cfg_theme);
    if (!strcmp(key, "shape")) return snprintf(out, (size_t)outlen, "%s", g_cfg_shape);
    if (!strcmp(key, "stock_menus")) return snprintf(out, (size_t)outlen, "%s", g_cfg_stock);
    return -1;
}

int main(void) {
    tg_host host = { .sdk = "1.9.0", .mod_id = "themes", .log = fake_log, .cfg_get = fake_cfg_get };
    assert(tg_mod_init(&host) == 0);
    assert(g_ew_ready == 1);

    /* 1. EwPackColor maps stock DJI accent (0xffcc00) to Fusion Emerald accent (0x2be6b3) */
    EwPackColor(0xff, 0xcc, 0x00, 0xff);
    assert(g_pack_rgb[0] == 0x2b && g_pack_rgb[1] == 0xe6 && g_pack_rgb[2] == 0xb3 && g_pack_rgb[3] == 0xff);

    /* Non-stock color passes through untouched */
    EwPackColor(0x12, 0x34, 0x56, 0xff);
    assert(g_pack_rgb[0] == 0x12 && g_pack_rgb[1] == 0x34 && g_pack_rgb[2] == 0x56);

    /* 2. EwFillRectangle remaps translucent black selection fill to TG_PAL_SELECTION (BGRA) */
    ew_rect r = { 0, 0, 100, 40 };
    EwFillRectangle(&g_lib_base, 0, r, r, TG_THEME_STOCK_SELECTION_FILL, TG_THEME_STOCK_SELECTION_FILL,
                    TG_THEME_STOCK_SELECTION_FILL, TG_THEME_STOCK_SELECTION_FILL, 1);
    uint32_t sel = THM_PRESETS[0].palette.color[TG_PAL_SELECTION];
    uint32_t want_bgra = (sel & 0xff00ff00u) | (sel >> 16 & 255u) | (sel & 255u) << 16;
    assert(g_fill_c[0] == want_bgra && g_fill_c[3] == want_bgra);

    /* 3. Live theme switch drains pending tasks, cleans cache & invalidates full screen */
    g_cfg_theme = "PlayStation PS5";
    tg_mod_changed(TG_CHANGED_CONFIG);
    g_pending_tasks = 2;
    CoreRoot__DoesNeedUpdate(&g_lib_base);
    assert(g_pending_tasks == 0 && g_cleans == 1 && g_invalidations == 1);
    EwPackColor(0xff, 0xcc, 0x00, 0xff);
    assert(g_pack_rgb[0] == 0x4c && g_pack_rgb[1] == 0xa6 && g_pack_rgb[2] == 0xff);

    /* 4. Turning stock_menus=0 restores original DJI stock accent live */
    g_cfg_stock = "0";
    tg_mod_changed(TG_CHANGED_CONFIG);
    CoreRoot__DoesNeedUpdate(&g_lib_base);
    assert(g_cleans == 2 && g_invalidations == 2);
    EwPackColor(0xff, 0xcc, 0x00, 0xff);
    assert(g_pack_rgb[0] == 0xff && g_pack_rgb[1] == 0xcc && g_pack_rgb[2] == 0x00);

    puts("themes ew11 OK");
    return 0;
}
