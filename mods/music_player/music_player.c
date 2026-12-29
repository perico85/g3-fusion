// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * music_player.c — Thin dji_glasses preload bridge for G3 Music Player & O4 DVR Soundtrack.
 *
 * Kept minimal inside dji_glasses for crash isolation:
 *   1. Starts music_daemon at session boot (auto_start=1) with isolated TG_* env.
 *   2. Watches DJI's verified RecordManager::getRecState() for DVR start/stop transitions
 *      and notifies music_daemon via non-blocking SOCK_DGRAM so the active song is embedded
 *      into the finished DJI O4 / goggles DVR MP4/MOV file off-thread.
 *   3. Watches Joystick DOWN (/dev/input/event3, TG_KEY_DOWN_CODE=103) using mp_down_trigger
 *      (default: Double-tap Down within 450 ms OR Hold Down >= 500 ms, leaving stock Down x1
 *      quick settings untouched!) and launches the floating Quick Music Drawer (music_player.1)
 *      via TG_FILE_LAUNCH whenever no DJI menu, fullscreen app, or popup owns the buttons.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "tg.h"
#include "tg_contract.h"
#include "tg_request.h"
#include "tg_sym.h"
#include "music_logic.h"

TG_MOD("music_player");

enum { REC_IDLE = 1, REC_STARTING = 2, REC_RECORDING = 3, REC_STOPPING = 4 };

static const tg_host *H;
static volatile int g_active;
static volatile int g_auto_start = 1;
static volatile int g_quick_trigger = MP_TRIG_DOUBLE_HOLD;
static volatile int g_cfg_dirty;

static char g_daemon_bin[300];
static char g_run_dir[256];
static char g_cfg_file[256];
static char g_ctl_sock[300];

static struct {
    int (*rec_state)(void *);
    void **rec_instance;
} D;

static int64_t mono_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)ts.tv_nsec / 1000000LL;
}

static void run_root_path(char *out, size_t n, const char *rel)
{
    const char *root = getenv("TG_RUN_ROOT");
    snprintf(out, n, "%s/%s", root && *root ? root : TG_PATH_RUN, rel);
}

static int buttons_taken(void)
{
    char p[256];
    run_root_path(p, sizeof p, TG_FILE_UI_BUSY);
    if (access(p, F_OK) == 0) return 1;
    run_root_path(p, sizeof p, TG_FILE_GUI_HIDDEN);
    if (access(p, F_OK) == 0) return 1;
    run_root_path(p, sizeof p, TG_FILE_POPUP_LOCK);
    int fd = open(p, O_RDWR | O_CLOEXEC);
    if (fd < 0) return 0;
    int held = flock(fd, LOCK_SH | LOCK_NB) != 0;
    close(fd);
    return held;
}

static void send_daemon_msg(const char *msg)
{
    int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return;
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    if (snprintf(a.sun_path, sizeof a.sun_path, "%s", g_ctl_sock) < (int)sizeof a.sun_path)
        (void)!sendto(fd, msg, strlen(msg), MSG_DONTWAIT, (struct sockaddr *)&a, sizeof a);
    close(fd);
}

static void launch_quick_drawer(void)
{
    char prefix[256], path[TG_REQUEST_PATH];
    run_root_path(prefix, sizeof prefix, TG_FILE_LAUNCH);
    static const char req[] = MP_QUICK_ENTRY "\n";
    if (tg_request_put(prefix, "music_player", req, sizeof req - 1, path, sizeof path) == 0)
        TG_LOG(H, TG_INFO, "quick music drawer requested");
    else
        TG_LOG(H, TG_WARN, "quick drawer launch failed: %s", strerror(errno));
}

static void run_daemon_ctl(const char *cmd, int watch_pid)
{
    extern char **environ;
    static char *env[256];
    char env_id[48], env_run[300], env_cfg[300], env_root[128], env_cur[128], pid_arg[32];
    int n = 0;
    for (int i = 0; environ[i] && n < 248; i++)
        if (strncmp(environ[i], "LD_PRELOAD=", 11) && strncmp(environ[i], "TG_", 3))
            env[n++] = environ[i];
    snprintf(env_id, sizeof env_id, "TG_MOD_ID=music_player");
    snprintf(env_run, sizeof env_run, "TG_RUN_DIR=%s", g_run_dir);
    snprintf(env_cfg, sizeof env_cfg, "TG_CONFIG_FILE=%s", g_cfg_file);
    snprintf(env_root, sizeof env_root, "TG_RUN_ROOT=%s", TG_PATH_RUN);
    snprintf(env_cur, sizeof env_cur, "TG_CURRENT_DIR=%s", TG_PATH_CURRENT);
    env[n++] = env_id;
    env[n++] = env_run;
    env[n++] = env_cfg;
    env[n++] = env_root;
    env[n++] = env_cur;
    env[n] = NULL;

    snprintf(pid_arg, sizeof pid_arg, "%d", watch_pid);
    char *argv_start[] = { g_daemon_bin, (char *)cmd, (char *)"--watch-pid", pid_arg, NULL };
    char *argv_stop[]  = { g_daemon_bin, (char *)cmd, NULL };
    char **argv = watch_pid > 0 ? argv_start : argv_stop;

    pid_t pid = fork();
    if (pid == 0) {
        if (fork() != 0) _exit(0);
        setsid();
        int nul = open("/dev/null", O_RDWR);
        if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); }
        for (int fd = 3; fd < 1024; fd++) close(fd);
        execve(g_daemon_bin, argv, env);
        _exit(127);
    }
    if (pid > 0) waitpid(pid, NULL, 0);
}

static void reload_cfg_from_host(void)
{
    char v[64];
    if (H->cfg_get(NULL, "auto_start", v, sizeof v) > 0)
        __atomic_store_n(&g_auto_start, mp_parse_bool(v, 1), __ATOMIC_RELAXED);
    if (H->cfg_get(NULL, "quick_trigger", v, sizeof v) > 0)
        __atomic_store_n(&g_quick_trigger, mp_find_opt(MP_TRIG_OPTS, MP_NTRIG_OPTS, v, MP_TRIG_DOUBLE_HOLD), __ATOMIC_RELAXED);
}

/* Watches Joystick DOWN for Down x2 / Hold 0.5 s (or Down x1 if configured) */
static void *key_watcher(void *arg)
{
    (void)arg;
    char dev[64];
    snprintf(dev, sizeof dev, "%s/%s", TG_PATH_INPUT_DIR, TG_KEY_DOWN_DEV);
    int fd = -1;
    for (int i = 0; i < 40 && fd < 0; i++) {
        fd = open(dev, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) usleep(250000);
    }
    if (fd < 0) {
        TG_LOG(H, TG_WARN, "key watcher: cannot open %s (%s)", dev, strerror(errno));
        return NULL;
    }

    mp_down_trigger trig;
    mp_trigger_reset(&trig);

    for (;;) {
        struct pollfd p = { fd, POLLIN, 0 };
        int r = poll(&p, 1, 50);
        int64_t now = mono_ms();
        int mode = __atomic_load_n(&g_quick_trigger, __ATOMIC_RELAXED);

        if (r > 0 && (p.revents & POLLIN)) {
            struct input_event ev[16];
            ssize_t n = read(fd, ev, sizeof ev);
            for (ssize_t i = 0; i < n / (ssize_t)sizeof ev[0]; i++) {
                if (ev[i].type != EV_KEY || ev[i].code != TG_KEY_DOWN_CODE) continue;
                if (ev[i].value != 0 && ev[i].value != 1) continue;
                if (ev[i].value == 1 && buttons_taken()) {
                    mp_trigger_reset(&trig);
                    continue;
                }
                if (mp_trigger_key(&trig, mode, ev[i].value, now) && !buttons_taken())
                    launch_quick_drawer();
            }
        }
        if (mp_trigger_tick(&trig, mode, now)) {
            if (!buttons_taken()) launch_quick_drawer();
            else mp_trigger_reset(&trig);
        }
    }
    close(fd);
    return NULL;
}

static int dvr_recording_now(void)
{
    void *rm = D.rec_instance ? *D.rec_instance : NULL;
    if (!rm || !D.rec_state) return 0;
    int st = D.rec_state(rm);
    return st == REC_STARTING || st == REC_RECORDING;
}

static void *dvr_watcher(void *arg)
{
    (void)arg;
    /* Brief settle so dji_glasses initializes RecordManager & core.menu */
    for (int i = 0; i < 12; i++) usleep(250000);

    *(void **)&D.rec_state = tg_sym("_ZN13RecordManager11getRecStateEv");
    D.rec_instance = (void **)tg_sym("_ZN13RecordManager9mInstanceE");
    TG_LOG(H, TG_INFO, "RecordManager hook ready=%d", (D.rec_state && D.rec_instance) ? 1 : 0);

    int last_auto = __atomic_load_n(&g_auto_start, __ATOMIC_RELAXED);
    if (last_auto) {
        TG_LOG(H, TG_INFO, "starting music_daemon (auto_start=1)");
        run_daemon_ctl("start", (int)getpid());
    }

    int was_rec = 0;
    for (;;) {
        usleep(250000);

        if (__atomic_exchange_n(&g_cfg_dirty, 0, __ATOMIC_ACQUIRE)) {
            int want = __atomic_load_n(&g_auto_start, __ATOMIC_RELAXED);
            if (want != last_auto) {
                last_auto = want;
                run_daemon_ctl(want ? "start" : "stop", want ? (int)getpid() : 0);
            } else if (want) {
                send_daemon_msg("reload");
            }
        }

        int rec = dvr_recording_now();
        if (rec && !was_rec) {
            char msg[64];
            snprintf(msg, sizeof msg, "dvr_start %lld", (long long)time(NULL));
            send_daemon_msg(msg);
            TG_LOG(H, TG_INFO, "DVR recording started -> notified music_daemon");
        } else if (!rec && was_rec) {
            char msg[64];
            snprintf(msg, sizeof msg, "dvr_stop %lld", (long long)time(NULL));
            send_daemon_msg(msg);
            TG_LOG(H, TG_INFO, "DVR recording stopped -> queued soundtrack mux");
        }
        was_rec = rec;
    }
    return NULL;
}

__attribute__((visibility("default")))
void tg_mod_changed(int what)
{
    if (!(what & TG_CHANGED_CONFIG) || !__atomic_load_n(&g_active, __ATOMIC_ACQUIRE)) return;
    reload_cfg_from_host();
    __atomic_store_n(&g_cfg_dirty, 1, __ATOMIC_RELEASE);
}

__attribute__((visibility("default")))
int tg_mod_init(const tg_host *host)
{
    H = host;
    char files[200];
    if (H->path(TG_PATH_KIND_FILES, NULL, files, sizeof files) < 0 ||
        H->path(TG_PATH_KIND_RUN, NULL, g_run_dir, sizeof g_run_dir) < 0 ||
        H->path(TG_PATH_KIND_CONFIG, NULL, g_cfg_file, sizeof g_cfg_file) < 0) {
        TG_LOG(H, TG_ERROR, "paths unavailable");
        return -1;
    }
    snprintf(g_daemon_bin, sizeof g_daemon_bin, "%s/bin/music_daemon", files);
    snprintf(g_ctl_sock, sizeof g_ctl_sock, "%s/%s", g_run_dir, MP_CTL_SOCK_NAME);
    reload_cfg_from_host();

    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_t t1, t2;
    int r1 = pthread_create(&t1, &attr, dvr_watcher, NULL);
    int r2 = pthread_create(&t2, &attr, key_watcher, NULL);
    pthread_attr_destroy(&attr);
    if (r1 != 0 || r2 != 0) {
        TG_LOG(H, TG_ERROR, "failed to create background threads");
        return -1;
    }
    __atomic_store_n(&g_active, 1, __ATOMIC_RELEASE);
    TG_LOG(H, TG_INFO, "music_player loaded (auto_start=%d, trigger=%d)", g_auto_start, g_quick_trigger);
    return 0;
}
