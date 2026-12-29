/*
 * guard.c — what the session cannot do for itself:
 *
 *   an armed O4 aircraft   run/fpvos/flying exists while there is one, and the session does not take the radio
 *   a session was killed   run/fpvos/radio without its lock: starts `fpvos_view stock`, which puts DJI's firmware back
 *
 *   DJI's UI               told whether a session runs (stock_osd.c, record.c)
 *
 * After entry.c of the Analog mod and of OpenOFDM.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "fpvos_g3_logic.h"
#include "fpvos_paths.h"
#include "fpvos_session.h"
#include "osd.h"
#include "tg_contract.h"
#include "tg_fpvos_contract.h"
#include "tg_request.h"
#include "tg_status.h"

#define ROUND_MS     250
#define RETRY_ROUNDS 120 /* 30 s: a restore takes up to about 25 s */
#define TRIES        3
#define OPEN_ROUNDS  40  /* 10 s for DJI's UI to start telling; then warn that arming is not seen */

static const tg_host *H;
static char g_run[200], g_bin[300];

static int file(char *out, size_t cap, const char *name) {
    const int n = snprintf(out, cap, "%s/%s", g_run, name);
    return n > 0 && (size_t)n < cap ? 0 : -1;
}

static int read_text(const char *path, char *out, size_t cap) {
    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    const ssize_t n = read(fd, out, cap - 1);
    close(fd);
    out[n > 0 ? n : 0] = 0;
    return n > 0 ? 0 : -1;
}

/* As the menu starts a program: not our child, in its own session, without our preloads. Only exec-safe calls after
 * the fork: this process has many threads. */
static void run_stock(void) {
    extern char **environ;
    static char *env[256];
    int n = 0;
    for (int i = 0; environ[i] && n < 255; i++)
        if (strncmp(environ[i], "LD_PRELOAD=", 11)) env[n++] = environ[i];
    env[n] = NULL;
    char *argv[] = { g_bin, (char *)"stock", NULL };
    const pid_t pid = fork();
    if (pid == 0) {
        if (fork() != 0) _exit(0);
        setsid();
        const int nul = open("/dev/null", O_RDWR);
        if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); }
        for (int fd = 3; fd < 1024; fd++) close(fd); /* the UI's devices */
        execve(g_bin, argv, env);
        _exit(127);
    }
    if (pid > 0) waitpid(pid, NULL, 0);
}

static void restore_step(const char *radio, const char *lock) {
    static int wait, tries;
    char mark[64], boot[64];
    if (wait > 0) { wait--; return; }
    if (access(radio, F_OK) != 0) { tries = 0; return; }
    if (fpvos_lock_held(lock)) return;
    if (read_text(radio, mark, sizeof mark) != 0 || read_text("/proc/sys/kernel/random/boot_id", boot, sizeof boot) != 0) return;
    if (strcmp(mark, boot) != 0) { /* the goggles were restarted since, and with them the radio */
        (void)unlink(radio);
        return;
    }
    if (tries >= TRIES) return;
    if (++tries == TRIES) TG_LOG(H, TG_ERROR, "last try to put DJI's radio firmware back; if O4 stays away restart the goggles");
    else TG_LOG(H, TG_WARN, "a session was killed: putting DJI's radio firmware back");
    run_stock();
    wait = RETRY_ROUNDS;
}

static void flying_step(const char *path) {
    static int was;
    const int now = stock_osd_flying();
    if (now == was) return;
    if (now) {
        const int fd = open(path, O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
        if (fd < 0) return; /* again in the next round */
        close(fd);
    } else {
        (void)unlink(path);
    }
    was = now;
}

static volatile int g_session_on;

static int64_t quick_mono_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)ts.tv_nsec / 1000000LL;
}

static int quick_buttons_taken(void) {
    const char *root = getenv("TG_RUN_ROOT");
    const char *rr = (root && *root) ? root : TG_PATH_RUN;
    char p[256];
    snprintf(p, sizeof p, "%s/%s", rr, TG_FILE_UI_BUSY);
    if (access(p, F_OK) == 0) return 1;
    snprintf(p, sizeof p, "%s/%s", rr, TG_FILE_GUI_HIDDEN);
    if (access(p, F_OK) == 0) return 1;
    snprintf(p, sizeof p, "%s/%s", rr, TG_FILE_POPUP_LOCK);
    int fd = open(p, O_RDWR | O_CLOEXEC);
    if (fd < 0) return 0;
    int held = flock(fd, LOCK_SH | LOCK_NB) != 0;
    close(fd);
    return held;
}

/* Watches Joystick UP while an fpvOS session is active and opens the floating fpvos_quickbar. */
static void *quickkey_thread(void *arg) {
    (void)arg;
    char dev[64];
    snprintf(dev, sizeof dev, "%s/%s", TG_PATH_INPUT_DIR, TG_KEY_UP_DEV);
    int fd = -1;
    for (int i = 0; i < 40 && fd < 0; i++) {
        fd = open(dev, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) usleep(250000);
    }
    if (fd < 0) return NULL;

    int64_t last_fire = 0;
    for (;;) {
        struct pollfd p = { fd, POLLIN, 0 };
        if (poll(&p, 1, 250) <= 0) continue;
        struct input_event ev[16];
        ssize_t n = read(fd, ev, sizeof ev);
        if (!__atomic_load_n(&g_session_on, __ATOMIC_RELAXED)) continue;
        for (ssize_t i = 0; i < n / (ssize_t)sizeof ev[0]; i++) {
            if (ev[i].type != EV_KEY || ev[i].code != TG_KEY_UP_CODE || ev[i].value != 1) continue;
            int64_t now = quick_mono_ms();
            if (now - last_fire < 900 || quick_buttons_taken()) continue;
            last_fire = now;
            const char *root = getenv("TG_RUN_ROOT");
            char prefix[256], path[TG_REQUEST_PATH];
            snprintf(prefix, sizeof prefix, "%s/%s", (root && *root) ? root : TG_PATH_RUN, TG_FILE_LAUNCH);
            static const char line[] = FPVOS_G3_QUICK_ENTRY "\n";
            if (tg_request_put(prefix, "fpvos_quickkey", line, sizeof line - 1, path, sizeof path) == 0)
                TG_LOG(H, TG_INFO, "fpvos quick bar opened");
        }
    }
    close(fd);
    return NULL;
}

static void *guard_thread(void *arg) {
    (void)arg;
    char radio[256], lock[256], flying[256], status[256];
    if (file(radio, sizeof radio, TG_FPVOS_RADIO_FILE) || file(lock, sizeof lock, TG_FPVOS_LOCK_FILE) ||
        file(flying, sizeof flying, TG_FPVOS_FLYING_FILE) || file(status, sizeof status, TG_HOME_STATUS)) return NULL;
    (void)unlink(flying);
    if (!fpvos_lock_held(lock)) (void)unlink(status); /* why an earlier session failed */
    int ui = 0, blind = 0;
    for (;;) {
        /* The OSD and the recorder can be off for a goggles (TG_OSD_UI_ENABLED). The look for an armed aircraft
         * needs only functions by name and runs without them, as does the restore below. */
        if (!ui && stock_osd_start(H) == 0) {
            ui = 1;
            if (TG_OSD_UI_ENABLED) record_start(H);
        }
        if (!ui && blind < OPEN_ROUNDS && ++blind == OPEN_ROUNDS)
            TG_LOG(H, TG_WARN, "DJI's UI does not tell: an armed O4 aircraft will not stop a session");
        const int on = fpvos_lock_held(lock);
        __atomic_store_n(&g_session_on, on, __ATOMIC_RELAXED);
        char said[512];
        stock_osd_battery(on && read_text(status, said, sizeof said) == 0 && strstr(said, "\n" TG_FPVOS_HUD_BATTERY_LINE "\n") != NULL);
        stock_osd_session(on);
        if (ui) stock_osd_watch();
        if (ui && TG_OSD_UI_ENABLED) {
            record_step(on);
        }
        flying_step(flying);
        restore_step(radio, lock);
        usleep(ROUND_MS * 1000);
    }
    return NULL;
}

void guard_start(const tg_host *host) {
    H = host;
    char files[200];
    pthread_t t;
    if (H->path(TG_PATH_KIND_RUN, NULL, g_run, sizeof g_run) <= 0 ||
        H->path(TG_PATH_KIND_FILES, NULL, files, sizeof files) <= 0) return;
    (void)fpvos_view_bin(g_bin, sizeof g_bin, files);
    if (pthread_create(&t, NULL, guard_thread, NULL) == 0) pthread_detach(t);
    else TG_LOG(H, TG_ERROR, "no guard: a killed session would keep the radio until a restart");
    pthread_t qt;
    if (pthread_create(&qt, NULL, quickkey_thread, NULL) == 0) pthread_detach(qt);
}
