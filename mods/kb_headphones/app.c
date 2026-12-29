/*
 * headphones — the app: scans, pairs, chooses and tests. "headphones play" sends stdin (44.1 kHz stereo, 16-bit
 * little endian) to the chosen headphones, for other mods. "headphones album" sends the sound of the album's clips
 * and the beeps, and holds the connection; "stay", "connect" and "test" (with a melody) do so without waiting for a
 * clip. The app itself takes the radio only to scan, pair and forget. radio.lock tells it how the connection is.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/file.h>
#include <unistd.h>
#include "tg_ui.h"
#include "tgc.h"
#include "album.h"
#include "bt.h"
#include "sound.h"

enum { TAB_MINE, TAB_ADD, NTABS };
enum { JOB_NONE, JOB_SCAN, JOB_PAIR, JOB_TEST, JOB_FORGET, JOB_USE };
#define FOUND_MAX 16

static char g_path[TGC_PATH_MAX], g_lockfile[TGC_PATH_MAX], g_self[TGC_PATH_MAX];
static const char *g_run;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;     /* everything below; one job at a time */
static device g_mine[DEV_MAX], g_found[FOUND_MAX];
static int g_nmine, g_nfound, g_job, g_failed, g_scanned, g_paired;
static device g_target;
static char g_note[128];

static int load(void)
{
    char text[DEV_MAX * 256];
    g_nmine = tgc_read(g_path, text, sizeof text) > 0 ? dev_parse(text, g_mine, DEV_MAX) : 0;
    return g_nmine;
}

static int save(void)
{
    char text[DEV_MAX * 256];
    const int n = dev_format(g_mine, g_nmine, text, sizeof text);
    return n < 0 ? -1 : tgc_write_atomic(g_path, text, (size_t)n, 0600);
}

static void drop(const uint8_t *addr)
{
    int k = 0;
    while (k < g_nmine && memcmp(g_mine[k].addr, addr, 6)) k++;
    if (k == g_nmine) return;
    g_nmine--;
    memmove(g_mine + k, g_mine + k + 1, (size_t)(g_nmine - k) * sizeof *g_mine);
}

static int put_first(const device *d)
{
    const device copy = *d;
    drop(copy.addr);
    if (g_nmine == DEV_MAX) g_nmine--;
    memmove(g_mine + 1, g_mine, (size_t)g_nmine * sizeof *g_mine);
    g_mine[0] = copy;
    g_nmine++;
    return save();
}

/* ---- the radio is for one process: whoever has it left its pid and state in the file ------------------------- */

enum { LINK_NONE, LINK_WAIT, LINK_UP };
static int g_radio = -1;

static void tell(const char *state)
{
    char t[192] = "";                   /* always all of it: a reader never finds the file empty */
    snprintf(t, sizeof t, "album %d %s\n", (int)getpid(), state);
    if (pwrite(g_radio, t, sizeof t, 0) != sizeof t) tgc_log('W', "kb_headphones", "radio.lock: %s", strerror(errno));
}

/* How the headphones are connected; why it failed in err */
static int link_state(int *pid, char err[128])
{
    char t[192] = "", state[128] = "";
    err[0] = 0;
    const int fd = open(g_lockfile, O_RDWR | O_CLOEXEC);
    if (fd < 0) return LINK_NONE;
    const int held = flock(fd, LOCK_SH | LOCK_NB) != 0;
    const ssize_t n = pread(fd, t, sizeof t - 1, 0);
    close(fd);
    if (n <= 0 || sscanf(t, "album %d %127[^\n]", pid, state) != 2) return LINK_NONE;
    if (held) return strcmp(state, "connected") ? LINK_WAIT : LINK_UP;
    if (state[0] == '!') snprintf(err, 128, "%s", state + 1);
    return LINK_NONE;
}

/* The pid comes from a file: is it still this program? */
static int is_ours(int pid)
{
    char path[32], exe[sizeof g_self];
    snprintf(path, sizeof path, "/proc/%d/exe", pid);
    const ssize_t n = pid > 1 ? readlink(path, exe, sizeof exe - 1) : -1;
    if (n <= 0) return 0;
    exe[n] = 0;
    return !strcmp(exe, g_self);
}

/* The album's sound makes way for anything else */
static int take_radio(int is_album)
{
    char t[32] = "";
    int pid = 0;
    const int fd = open(g_lockfile, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (fd < 0) return -1;
    int got = 0;
    for (int i = 0; i < 5 && !got; i++) { if (i) usleep(10000); got = !flock(fd, LOCK_EX | LOCK_NB); }     /* others look for an instant */
    if (!got && !is_album && pread(fd, t, sizeof t - 1, 0) > 0 && sscanf(t, "album %d", &pid) == 1 && is_ours(pid) && !kill(pid, SIGTERM))
        for (int i = 0; i < 80 && !got; i++) { usleep(100000); got = !flock(fd, LOCK_EX | LOCK_NB); }
    if (!got) { close(fd); return -1; }
    g_radio = fd;                       /* open: that is the lock */
    if (is_album) tell("connecting");
    else if (ftruncate(fd, 0)) tgc_log('W', "kb_headphones", "radio.lock: %s", strerror(errno));
    return 0;
}

static void leave_radio(void) { close(g_radio); g_radio = -1; }

static atomic_int g_left;               /* maybe tinkerglass ends us: then nothing may start */
static void hold(const char *mode) { if (g_self[0] && !g_left) bt_start("/dev/null", 0, (char *[]){ g_self, (char *)mode, NULL }); }

/* ---- jobs, on a thread of their own so that Back always works --------------------------------------------- */

static void found(const device *d)
{
    pthread_mutex_lock(&g_lock);
    int k = 0;
    while (k < g_nfound && memcmp(g_found[k].addr, d->addr, 6)) k++;
    if (k < FOUND_MAX) g_found[k] = *d;
    if (k == g_nfound && k < FOUND_MAX) g_nfound++;
    pthread_mutex_unlock(&g_lock);
}

static int run(int job, device *d, char *err, size_t en)       /* has the radio */
{
    device mine[DEV_MAX];
    int rc = 0;
    pthread_mutex_lock(&g_lock);
    load();                             /* the process that had the radio may have saved a name */
    if (job == JOB_USE || job == JOB_TEST) rc = put_first(d);
    if (job == JOB_FORGET) { drop(d->addr); rc = save(); }
    if (rc) load();
    const int n = g_nmine;
    memcpy(mine, g_mine, sizeof mine);
    pthread_mutex_unlock(&g_lock);
    if (rc) return bt_fail(err, en, "Not saved");
    if (job == JOB_USE || job == JOB_TEST) return 0;

    rc = bt_on(g_run, mine, n, err, en);
    if (!rc && job == JOB_SCAN) rc = bt_scan(found, err, en);
    if (!rc && job == JOB_PAIR) rc = bt_pair(d, err, en);
    if (!rc && job == JOB_FORGET) bt_forget(d);
    bt_off();
    if ((rc || job == JOB_SCAN) && bt_barred && bt_barred()) return bt_fail(err, en, "A drone is connected: Bluetooth stays off");
    if (rc || job != JOB_PAIR) return rc;
    pthread_mutex_lock(&g_lock);
    rc = put_first(d);
    g_paired = 1;
    pthread_mutex_unlock(&g_lock);
    return rc ? bt_fail(err, en, "Paired, but not saved") : 0;
}

static void *work(void *arg)
{
    (void)arg;
    char err[128] = "", why[128];
    int pid = 0, rc = 0;
    pthread_mutex_lock(&g_lock);
    device d = g_target;
    const int job = g_job, first = g_nmine && !memcmp(g_mine[0].addr, d.addr, 6);
    pthread_mutex_unlock(&g_lock);

    if (job != JOB_TEST || !first || link_state(&pid, why) != LINK_UP || !is_ours(pid) || kill(pid, SIGUSR1)) {
        rc = take_radio(0) ? bt_fail(err, sizeof err, "Bluetooth is in use") : run(job, &d, err, sizeof err);
        if (g_radio >= 0) leave_radio();
        if (!rc && (job == JOB_USE || job == JOB_PAIR)) hold("connect");
        if (!rc && job == JOB_TEST) hold("test");
    }

    pthread_mutex_lock(&g_lock);
    if (job == JOB_SCAN) g_scanned = 1;
    g_failed = rc != 0;
    snprintf(g_note, sizeof g_note, "%s", rc ? err : job == JOB_PAIR ? "Paired" : job == JOB_FORGET ? "Forgotten" : "");
    if (rc) tgc_log('E', "kb_headphones", "%s", err);
    g_job = JOB_NONE;
    pthread_mutex_unlock(&g_lock);
    return NULL;
}

static pthread_t g_thread;
static int g_started;

static void begin(int job, const device *d)     /* g_lock held, no job running */
{
    if (g_started) pthread_join(g_thread, NULL);
    if (d) g_target = *d;
    if (job == JOB_SCAN) g_nfound = 0;
    g_note[0] = 0;
    g_failed = 0;
    g_job = job;
    g_started = !pthread_create(&g_thread, NULL, work, NULL);
    if (!g_started) { g_job = JOB_NONE; g_failed = 1; snprintf(g_note, sizeof g_note, "Could not start"); }
}

/* ---- the screen --------------------------------------------------------------------------------------------- */

static int build(int tab, int link, tg_ui_item *it)
{
    if (tab == TAB_MINE) {
        for (int i = 0; i < g_nmine; i++)
            it[i] = (tg_ui_item){ .label = g_mine[i].name, .kind = TG_ITEM_ACTION, .tag = i ? NULL : link == LINK_UP ? "connected" : link == LINK_WAIT ? "connecting" : "not connected", .detail = "OK: connect, test or forget" };
        if (g_nmine) return g_nmine;
        it[0] = (tg_ui_item){ .kind = TG_ITEM_NOTE, .label = "None yet. Go to Add." };
        return 1;
    }
    it[0] = (tg_ui_item){ .kind = TG_ITEM_ACTION, .label = g_job == JOB_SCAN ? "Scanning..." : "Scan",
        .detail = "First put them in pairing mode. AirPods: lid open, hold the button" };
    for (int i = 0; i < g_nfound; i++)
        it[i + 1] = (tg_ui_item){ .label = g_found[i].name, .kind = TG_ITEM_ACTION,
            .detail = g_job == JOB_PAIR && !memcmp(g_target.addr, g_found[i].addr, 6) ? "Pairing..." : g_job == JOB_SCAN ? "Pair when the scan ends" : "OK: pair" };
    if (g_nfound || !g_scanned || g_job) return g_nfound + 1;
    it[1] = (tg_ui_item){ .kind = TG_ITEM_NOTE, .label = "No headphones found." };
    return 2;
}

/* A press on saved headphones; 1 leaves the app. The menu runs without the lock: no job runs, so nothing changes. */
static int mine(tg_ui *ui, int i)
{
    static const char *const what[] = { "Connect", "Play a test melody", "Forget" };
    const device d = g_mine[i];
    const int k = tg_ui_dropdown(ui, d.name, what, 3, 0);
    if (k == -2) return 1;
    if (k == 2) {
        const int sure = tg_ui_dialog(ui, "Forget these headphones?", "To use them again you have to pair them again.", "Forget", "Keep", 1);
        if (sure != 1) return sure < 0;
    }
    pthread_mutex_lock(&g_lock);
    if (k >= 0) begin((const int[]){ JOB_USE, JOB_TEST, JOB_FORGET }[k], &d);
    pthread_mutex_unlock(&g_lock);
    return 0;
}

static int app(void)
{
    tg_ui *ui = tg_ui_open_popup("kb_headphones");
    if (!ui) return 1;
    tg_ui_load_palette(ui);
    tg_ui_key_sounds(ui);
    int pid;
    char why[128];
    if (g_nmine && link_state(&pid, why) == LINK_NONE) hold("stay");
    int tab = g_nmine ? TAB_MINE : TAB_ADD, focus = 1, sel[NTABS] = { 0 };
    for (;;) {
        tg_ui_item it[FOUND_MAX + 2];
        const tg_ui_tab tabs[NTABS] = { { .label = "Saved", .icon = TG_ICON_SETTINGS }, { .label = "Add", .icon = TG_ICON_SIGNAL } };
        pthread_mutex_lock(&g_lock);
        if (g_paired) { g_paired = 0; tab = TAB_MINE; sel[TAB_MINE] = 0; focus = 1; }
        if (!g_job) load();             /* the name may have come with the connection */
        const int link = link_state(&pid, why), n = build(tab, link, it), job = g_job;
        if (sel[tab] >= n) sel[tab] = n - 1;
        if (focus && tg_ui_move(it, n, sel[tab], 0) < 0) focus = 0;
        static const char *const busy[] = { NULL, "Scanning", "Pairing", "Starting", "Forgetting", "Connecting" };
        tg_ui_pane(ui, &(tg_ui_screen){ .tabs = tabs, .ntabs = NTABS, .tab = tab, .focus = focus,
            .head = { .title = tab == TAB_MINE ? "My headphones" : "Add headphones", .note = g_note[0] ? g_note : why[0] ? why : NULL, .note_failed = g_note[0] ? g_failed : 1, .status = busy[job] },
            .items = it, .n = n, .sel = focus ? sel[tab] : -1, .hint = focus ? "BACK  categories" : "BACK  close" });
        pthread_mutex_unlock(&g_lock);
        tg_ui_present(ui);

        const int k = tg_ui_key(ui, job || link == LINK_WAIT ? 300 : 1000);
        if (k == TG_UI_EXIT) { g_left = 1; break; }
        if (k == TG_UI_NONE) continue;
        if (!focus) {
            if (k == TG_UI_BACK) break;
            if (k == TG_UI_UP || k == TG_UI_DOWN) tab = !tab;
            if (k == TG_UI_OK || k == TG_UI_RIGHT) focus = 1;
        } else if (k == TG_UI_UP || k == TG_UI_DOWN) sel[tab] = tg_ui_move(it, n, sel[tab], k == TG_UI_UP ? -1 : 1);
        else if (k == TG_UI_BACK || k == TG_UI_LEFT) focus = 0;
        else if (k == TG_UI_OK && !job) {
            if (tab == TAB_MINE) { int left = mine(ui, sel[tab]); g_left = left; if (left) break; continue; }
            pthread_mutex_lock(&g_lock);
            if (sel[tab]) begin(JOB_PAIR, &g_found[sel[tab] - 1]);
            else begin(JOB_SCAN, NULL);
            pthread_mutex_unlock(&g_lock);
        }
    }
    bt_stop = 1;
    if (g_started) pthread_join(g_thread, NULL);
    if (g_nmine && link_state(&pid, why) == LINK_NONE) hold("stay");
    tg_ui_close(ui);
    return 0;
}

/* A program of another mod, or a pipe into this one: the process that holds the connection plays it */
static int play(void)
{
    static sound_block b = { .status = SOUND_PLAYING };
    sound_ask q;
    int pid = 0, asked = 0, fd, played = 0;
    char why[128] = "";
    if (!g_nmine) { fprintf(stderr, "no headphones chosen\n"); return 1; }
    for (int i = 0; (fd = sound_connect(g_run)) < 0 && i < 50; i++) {
        if (!asked && link_state(&pid, why) == LINK_NONE) { hold("connect"); asked = 1; }
        usleep(100000);
    }
    while (fd >= 0 && !sound_wait(fd, &q)) {
        if (fread(b.pcm, sizeof b.pcm, 1, stdin) != 1) { close(fd); return 0; }
        if (write(fd, &b, sizeof b) != (ssize_t)sizeof b) break;
        played = 1;
    }
    if (fd >= 0) close(fd);
    usleep(300000);                     /* it writes the reason after it closes the socket */
    link_state(&pid, why);
    fprintf(stderr, "%s\n", why[0] ? why : played ? "The headphones are gone" : "Bluetooth is in use");
    return 1;
}

static int64_t g_begun;

static void connected(void)     /* about once a second while the sound runs */
{
    if (g_begun) {
        tgc_log('I', "kb_headphones", "connected after %d ms", (int)(tgc_mono_ms() - g_begun));
        tell("connected");
    }
    g_begun = 0;
    if (bt_name(&g_mine[0]) && save()) tgc_log('W', "kb_headphones", "the name is not saved");
}

static int album(int stay)
{
    char err[128] = "", state[130];
    g_begun = tgc_mono_ms();
    if (!g_nmine || !album_follow(g_run, g_mine, g_nmine, stay, connected, err, sizeof err)) return 0;
    tgc_log('E', "kb_headphones", "album: %s", err);
    snprintf(state, sizeof state, "!%s", err);
    tell(state);
    return 1;
}

static void on_signal(int s) { if (s == SIGUSR1) album_melody(); else bt_stop = 1; }

int main(int argc, char **argv)
{
    const char *data = getenv("TG_DATA_DIR");
    g_run = getenv("TG_RUN_DIR");
    if (!data || !g_run) return 1;
    tgc_mkdirs(data, 0755);
    tgc_mkdirs(g_run, 0755);
    tgc_join(g_path, sizeof g_path, data, "devices");
    tgc_join(g_lockfile, sizeof g_lockfile, g_run, "radio.lock");
    signal(SIGPIPE, SIG_IGN);
    const ssize_t len = readlink("/proc/self/exe", g_self, sizeof g_self - 1);
    g_self[len > 0 ? len : 0] = 0;
    const char *mode = argc == 2 ? argv[1] : "";
    const int test = !strcmp(mode, "test"), stay = test || !strcmp(mode, "connect") ? 2 : !strcmp(mode, "stay");
    const int is_album = stay || !strcmp(mode, "album");
    load();
    album_open();                       /* without it: no album, and no drone to know of */
    if (!strcmp(mode, "play")) return play();
    if (is_album) {
        signal(SIGTERM, on_signal);
        signal(SIGINT, on_signal);
        signal(SIGUSR1, on_signal);
        if (take_radio(1)) { tgc_log('W', "kb_headphones", "already in use"); fprintf(stderr, "already in use\n"); return 1; }
        load();                         /* the app may have saved while it had the radio */
        if (test) album_melody();
        return album(stay);
    }
    return app();
}
