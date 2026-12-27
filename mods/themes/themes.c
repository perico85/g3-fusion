/*
 * themes — live UI color palettes and widget shapes for the goggles' tg_ui.
 *
 * Writes TG_PATH_RUN "/" TG_FILE_UI_PALETTE (tg_style_file, version 2)
 * atomically via temp file + rename at init and whenever config changes.
 * Every tg_ui screen (console, Settings, Logs, Analog channels, dialogs)
 * polls inode+size+mtime on that file and redraws immediately with the new
 * theme. Works identically on DJI Goggles 3 (zv902) and Goggles N3 (zv300)
 * without any firmware symbol hooks.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "tg.h"
#include "palettes.h"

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

static void apply(void) {
    char tbuf[64], sbuf[64];
    int theme = thm_find(H->cfg_get(NULL, "theme", tbuf, sizeof tbuf) > 0 ? tbuf : THM_DEFAULT_THEME);
    int shape = thm_shape_find(H->cfg_get(NULL, "shape", sbuf, sizeof sbuf) > 0 ? sbuf : THM_DEFAULT_SHAPE);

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
    apply();
}

__attribute__((visibility("default")))
int tg_mod_init(const tg_host *host) {
    H = host;
    apply();
    __atomic_store_n(&g_ready, 1, __ATOMIC_RELEASE);
    return 0;
}
