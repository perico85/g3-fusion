/*
 * cockpit_launcher.c — minimal dji_glasses preload for G3 Boot Launcher.
 *
 * When open_on_boot=1, waits briefly for dji_glasses to render its first frames
 * (keeping DJI's thermal, battery, OLED, and O4 services completely intact), checks
 * that no O4 aircraft is armed (if skip_when_armed=1), and queues one launch request
 * (`cockpit_launcher --boot`) through core.menu.
 *
 * Never intercepts buttons or DJI rendering; if the user presses BACK or selects
 * "Fly Digital", the launcher exits cleanly and DJI's stock UI is immediately back.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "tg.h"
#include "tg_request.h"

TG_MOD("cockpit_launcher");

static const tg_host *H;
static const tg_display_api *g_display;
static volatile int g_armed;
static volatile int g_checked;

static struct {
    void *(*auto_object)(void *, void *);
    void *status, *status_class;
    int (*connected)(void *), (*motors)(void *);
} A;

static void check_armed_ui(void *arg) {
    (void)arg;
    if (A.auto_object && A.status && A.status_class && A.connected && A.motors) {
        void *s = A.auto_object(A.status, A.status_class);
        int armed = s && (A.connected(s) & 0xff) && (A.motors(s) & 0xff);
        __atomic_store_n(&g_armed, armed ? 1 : 0, __ATOMIC_RELAXED);
    }
    __atomic_store_n(&g_checked, 1, __ATOMIC_RELEASE);
}

static int cfg_bool(const char *key, int dflt) {
    char v[16];
    if (H->cfg_get(NULL, key, v, sizeof v) <= 0) return dflt;
    if (!strcmp(v, "0") || !strcmp(v, "false") || !strcmp(v, "off")) return 0;
    if (!strcmp(v, "1") || !strcmp(v, "true") || !strcmp(v, "on")) return 1;
    return dflt;
}

static void *boot_thread(void *arg) {
    (void)arg;
    /* Wait for dji_glasses GUI to push initial frames (up to 8 s) */
    for (int i = 0; i < 40; i++) {
        if (g_display && g_display->frames && g_display->frames() >= 8) break;
        usleep(200000);
    }
    /* Brief settle so core.menu's launch loop and themes preload are ready */
    usleep(600000);

    if (!cfg_bool("open_on_boot", 1)) {
        TG_LOG(H, TG_INFO, "boot auto-open disabled by config");
        return NULL;
    }

    if (cfg_bool("skip_when_armed", 1) && g_display && g_display->ui_post) {
        *(void **)&A.auto_object = dlsym(RTLD_DEFAULT, "EwGetAutoObject");
        A.status = dlsym(RTLD_DEFAULT, "DuOSDgCommonStatus");
        A.status_class = dlsym(RTLD_DEFAULT, "__vmt_DuOSDCommonStatus");
        *(void **)&A.connected = dlsym(RTLD_DEFAULT, "DuOSDCommonStatus_OnGetIsUavConnectedProp");
        *(void **)&A.motors = dlsym(RTLD_DEFAULT, "DuOSDCommonStatus_OnGetIsMotorUpProp");
        if (A.auto_object && A.status && A.status_class && A.connected && A.motors) {
            __atomic_store_n(&g_checked, 0, __ATOMIC_RELAXED);
            if (g_display->ui_post(check_armed_ui, NULL) == 0) {
                for (int i = 0; i < 20 && !__atomic_load_n(&g_checked, __ATOMIC_ACQUIRE); i++)
                    usleep(50000);
                if (__atomic_load_n(&g_armed, __ATOMIC_RELAXED)) {
                    TG_LOG(H, TG_INFO, "aircraft armed at boot: skipping Boot Launcher");
                    return NULL;
                }
            }
        }
    }

    static const char line[] = "cockpit_launcher --boot\n";
    char prefix[300], path[TG_REQUEST_PATH];
    snprintf(prefix, sizeof prefix, "%s/%s", TG_PATH_RUN, TG_FILE_LAUNCH);
    if (tg_request_put(prefix, "cockpit_launcher", line, sizeof line - 1, path, sizeof path) < 0)
        TG_LOG(H, TG_WARN, "boot launch request failed: %s", strerror(errno));
    else
        TG_LOG(H, TG_INFO, "G3 Boot Launcher requested at startup");
    return NULL;
}

__attribute__((visibility("default")))
void tg_mod_changed(int what) {
    (void)what;
}

__attribute__((visibility("default")))
int tg_mod_init(const tg_host *host) {
    H = host;
    g_display = (const tg_display_api *)H->service_get(TG_SERVICE_DISPLAY, 2);

    if (!cfg_bool("open_on_boot", 1)) {
        TG_LOG(H, TG_INFO, "loaded (open_on_boot=0)");
        return 0;
    }

    pthread_t th;
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    int r = pthread_create(&th, &a, boot_thread, NULL);
    pthread_attr_destroy(&a);
    if (r != 0) TG_LOG(H, TG_WARN, "could not start boot launcher thread");
    return 0;
}
