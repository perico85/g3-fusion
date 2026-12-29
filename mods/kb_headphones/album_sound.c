/*
 * album_sound — tells album.c what DJI's album plays, and starts it (Goggles 3, fw 01.00.1600).
 *
 * PlayerManager (libapp_util.so) opens clips with player_set_data_source and reports the state and the position with
 * gls_player_state_notify and gls_player_curtime_notify, all through the PLT, so these definitions are found first.
 * The buzzer's notes (gs_buzzer_playback) and whether a drone is connected (the UI's own status) go the same way.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "tg.h"
#include "follow.h"

TG_MOD("kb_headphones");

static const tg_host *g_host;
static shared *g_shared;
static player *g_player;                /* the start of g_shared */
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static sem_t g_wanted;
static char g_bin[512], g_radio[512], g_saved[512], g_env_data[512], g_env_run[512];

static int64_t now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000LL + t.tv_nsec / 1000;
}

static int radio_in_use(void)
{
    const int fd = open(g_radio, O_RDWR | O_CLOEXEC);
    if (fd < 0) return 0;
    const int held = flock(fd, LOCK_SH | LOCK_NB) != 0;
    close(fd);
    return held;
}

/* As the menu starts an app: not our child, its own session, and without our preloads */
static void start(void)
{
    struct stat st;
    if (stat(g_saved, &st) || !st.st_size || radio_in_use()) return;     /* no headphones, or it runs already */
    if (drone_state(g_shared, now_us()) == 1) return;                    /* 2.4 GHz is the drone's */
    extern char **environ;
    char *env[256], *argv[] = { g_bin, (char *)"album", NULL };
    int n = 0;
    for (int i = 0; environ[i] && n < 253; i++)
        if (strncmp(environ[i], "LD_PRELOAD=", 11) && strncmp(environ[i], "TG_", 3)) env[n++] = environ[i];
    env[n++] = g_env_data;
    env[n++] = g_env_run;
    env[n] = NULL;
    const pid_t pid = fork();
    if (pid == 0) {
        if (fork() != 0) _exit(0);
        setsid();
        const int nul = open("/dev/null", O_RDWR);
        for (int fd = 0; fd < 3 && nul >= 0; fd++) dup2(nul, fd);
        for (int fd = 3; fd < 1024; fd++) close(fd);        /* the UI's devices */
        execve(g_bin, argv, env);
        _exit(127);
    }
    if (pid > 0) waitpid(pid, NULL, 0);
}

static void *starter(void *arg)
{
    for (;;) if (!sem_wait(&g_wanted)) start();
    return arg;
}

static void make_starter(void)
{
    pthread_t t;
    if (pthread_create(&t, NULL, starter, NULL)) TG_LOG(g_host, TG_ERROR, "the album's sound is off: no thread");
    else pthread_detach(t);
}

/* DJI's player and UI threads call this: the files and the fork are for a thread of our own */
static void want(void)
{
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, make_starter);
    sem_post(&g_wanted);
}

static void put(const char *path, const int *playing, int pos_ms)
{
    pthread_mutex_lock(&g_lock);
    __atomic_store_n(&g_player->seq, g_player->seq + 1, __ATOMIC_RELAXED);
    __atomic_thread_fence(__ATOMIC_RELEASE);
    if (path) { g_player->clip++; snprintf(g_player->path, sizeof g_player->path, "%s", path); g_player->playing = 0; }
    if (playing && *playing && !g_player->playing) g_player->pos_ms = -1;       /* the position from before the pause would spoil the speed */
    if (playing) g_player->playing = *playing;
    if (path || !playing) { g_player->pos_ms = pos_ms; g_player->at_us = now_us(); }
    __atomic_store_n(&g_player->seq, g_player->seq + 1, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&g_lock);
}

/* DJI's own function, looked up at the first call: dji_glasses' children have this preloaded too */
#define REAL(type, name) \
    static type found; \
    type real = __atomic_load_n(&found, __ATOMIC_ACQUIRE); \
    if (!real) { real = (type)dlsym(RTLD_NEXT, name); __atomic_store_n(&found, real, __ATOMIC_RELEASE); }

typedef int (*source_fn)(void *, const char *);
typedef long (*notify_fn)(int);

__attribute__((visibility("default"))) int player_set_data_source(void *handle, const char *path)
{
    REAL(source_fn, "player_set_data_source")
    if (g_player && path) { put(path, NULL, -1); want(); }
    return real ? real(handle, path) : -1;
}

__attribute__((visibility("default"))) long gls_player_curtime_notify(int ms)
{
    REAL(notify_fn, "gls_player_curtime_notify")
    if (g_player) put(NULL, NULL, ms);
    return real ? real(ms) : 0;
}

__attribute__((visibility("default"))) long gls_player_state_notify(int state)
{
    REAL(notify_fn, "gls_player_state_notify")
    const int playing = state == STATE_STARTED;
    if (g_player) { __atomic_store_n(&g_shared->state, state, __ATOMIC_RELEASE); put(NULL, &playing, 0); if (playing) want(); }
    return real ? real(state) : 0;
}

typedef int (*note_fn)(void *, unsigned, unsigned, int);

__attribute__((visibility("default"))) int gs_buzzer_playback(void *buzzer, unsigned hz, unsigned duty, int ms)    /* lasts as long as the note */
{
    REAL(note_fn, "gs_buzzer_playback")
    if (g_shared) {
        pthread_mutex_lock(&g_lock);
        g_shared->ring[g_shared->nnotes % NOTES] = (note){ now_us(), (int32_t)hz, (int32_t)duty, ms };
        __atomic_store_n(&g_shared->nnotes, g_shared->nnotes + 1, __ATOMIC_RELEASE);
        pthread_mutex_unlock(&g_lock);
    }
    return real ? real(buzzer, hz, duty, ms) : -1;
}

/* UI thread, 4 times a second. The status object may only be asked for once the UI has its OSD view. */
static void watch_drone(void *root)
{
    static int64_t next;
    static int looked, (*count)(void *), (*connected)(void *);
    static void *(*at)(void *, int), *(*object)(void *, void *), *osd, *status, *status_class;
    const int64_t now = now_us();
    if (now < next) return;
    next = now + 250000;
    if (!looked) {
        looked = 1;
        *(void **)&count = dlsym(RTLD_DEFAULT, "CoreGroup_CountViews");
        *(void **)&at = dlsym(RTLD_DEFAULT, "CoreGroup_GetViewAtIndex");
        *(void **)&object = dlsym(RTLD_DEFAULT, "EwGetAutoObject");
        *(void **)&connected = dlsym(RTLD_DEFAULT, "DuOSDCommonStatus_OnGetIsUavConnectedProp");
        osd = dlsym(RTLD_DEFAULT, "__vmt_DuOSDView");
        status = dlsym(RTLD_DEFAULT, "DuOSDgCommonStatus");
        status_class = dlsym(RTLD_DEFAULT, "__vmt_DuOSDCommonStatus");
        if (!count || !at || !object || !osd || !status || !status_class) connected = NULL;
        if (!connected) TG_LOG(g_host, TG_WARN, "this UI does not tell whether a drone is connected");
    }
    if (!connected || !root) return;
    int i = 0;
    const int n = count(root);
    for (void *v; i < n && (!(v = at(root, i)) || *(void **)v != osd); i++) ;
    void *s = i < n ? object(status, status_class) : NULL;
    if (!s) return;
    const int is = (connected(s) & 0xff) != 0;
    if (is != g_shared->drone) TG_LOG(g_host, TG_INFO, "drone %s", is ? "connected" : "not connected");
    __atomic_store_n(&g_shared->drone, is, __ATOMIC_RELAXED);
    __atomic_store_n(&g_shared->drone_us, now, __ATOMIC_RELEASE);
}

/* UI thread, as the goggles' own OK button: a press on the headphones plays or pauses the clip */
static void buttons(void)
{
    static void (*set)(int);
    static uint32_t seen;
    static int looked;
    const uint32_t have = __atomic_load_n(&g_shared->presses, __ATOMIC_ACQUIRE);
    if (!looked) { looked = 1; seen = have; *(void **)&set = dlsym(RTLD_DEFAULT, "gls_player_set_play_pause"); }
    if (have == seen) return;
    seen = have;
    const int play = __atomic_load_n(&g_shared->play, __ATOMIC_RELAXED), state = __atomic_load_n(&g_shared->state, __ATOMIC_ACQUIRE);
    if (!set || state != (play ? STATE_PAUSED : STATE_STARTED)) return;     /* closed, or done already */
    set(play);
}

__attribute__((visibility("default"))) int CoreRoot__DoesNeedUpdate(void *root)      /* every round of the UI's loop */
{
    typedef int (*update_fn)(void *);
    REAL(update_fn, "CoreRoot__DoesNeedUpdate")
    if (g_shared) { watch_drone(root); buttons(); }
    return real ? real(root) : 0;
}

static int setting(const char *key, int none, int max)
{
    char v[16];
    if (g_host->cfg_get(NULL, key, v, sizeof v) <= 0) return none;
    const int x = atoi(v);
    return x < 0 ? 0 : x > max ? max : x;
}

static void read_settings(void)
{
    __atomic_store_n(&g_shared->keep, setting("keep", 1, 1), __ATOMIC_RELAXED);
    __atomic_store_n(&g_shared->beeps, setting("beeps", 1, 1), __ATOMIC_RELAXED);
    __atomic_store_n(&g_shared->volume, setting("volume", 100, 100), __ATOMIC_RELAXED);
}

__attribute__((visibility("default"))) void tg_mod_changed(int what)
{
    if ((what & TG_CHANGED_CONFIG) && g_shared) read_settings();
}

__attribute__((visibility("default"))) int tg_mod_init(const tg_host *host)
{
    char files[400], run[400], data[400];
    if (host->path(TG_PATH_KIND_FILES, NULL, files, sizeof files) < 0 || host->path(TG_PATH_KIND_RUN, NULL, run, sizeof run) < 0 ||
        host->path(TG_PATH_KIND_DATA, NULL, data, sizeof data) < 0) return -1;
    snprintf(g_bin, sizeof g_bin, "%s/bin/headphones", files);
    snprintf(g_radio, sizeof g_radio, "%s/radio.lock", run);
    snprintf(g_saved, sizeof g_saved, "%s/devices", data);
    snprintf(g_env_data, sizeof g_env_data, "TG_DATA_DIR=%s", data);
    snprintf(g_env_run, sizeof g_env_run, "TG_RUN_DIR=%s", run);
    const int fd = open(PLAYER_FILE, O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
    void *m = fd >= 0 && !posix_fallocate(fd, 0, sizeof(shared)) ? mmap(NULL, sizeof(shared), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0) : MAP_FAILED;
    if (fd >= 0) close(fd);
    if (m == MAP_FAILED) { TG_LOG(host, TG_ERROR, "the album's sound is off: " PLAYER_FILE " cannot be mapped"); return 0; }
    shared *s = m;
    s->p.seq &= ~1u;                    /* the UI was killed while writing */
    s->p.playing = 0;
    s->state = 0;
    if (s->drone != 1) s->drone = -1;   /* "connected" also holds when the UI restarts */
    g_host = host;
    sem_init(&g_wanted, 0, 0);
    g_player = &s->p;
    __atomic_store_n(&g_shared, s, __ATOMIC_RELEASE);
    read_settings();                    /* not tg_mod_changed(): every mod has one, and the first mod's would be called */
    return 0;
}
