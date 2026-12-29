/*
 * The radio through the kernel's own interfaces. DJI's BlueZ is not used: its scan finds nothing and it rejects the
 * AirPods' capabilities.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdarg.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include "bt.h"
#include "tgc.h"

#define DRIVER "/system/lib/modules/sprdbt_tty.ko"
#define HCI0 "/sys/class/bluetooth/hci0"

enum { MGMT_POWERED = 0x05, MGMT_BONDABLE = 0x09, MGMT_SSP = 0x0b, MGMT_LE = 0x0d, MGMT_LOAD_KEYS = 0x12,
       MGMT_PIN_REPLY = 0x16, MGMT_IO_CAP = 0x18, MGMT_PAIR = 0x19, MGMT_CANCEL_PAIR = 0x1a, MGMT_UNPAIR = 0x1b,
       MGMT_CONFIRM = 0x1c };
enum { EV_COMPLETE = 1, EV_STATUS = 2, EV_NEW_KEY = 9, EV_CONNECTED = 0x0b, EV_PIN = 0x0e, EV_CONFIRM = 0x0f };
enum { ST_BUSY = 0x0a, ST_BAD_INDEX = 0x11, NO_ANSWER = -1 };

struct hci_addr { uint16_t family, dev, channel; };

atomic_int bt_stop;
int (*bt_barred)(void);
int bt_ended(void) { return bt_stop || (bt_barred && bt_barred()); }
static int g_mgmt = -1;

int bt_fail(char *err, size_t en, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, en, fmt, ap);
    va_end(ap);
    return -1;
}

int bt_wait(int fd, short events, int ms)
{
    const int64_t end = tgc_mono_ms() + ms;
    while (!bt_ended()) {
        const int64_t left = end - tgc_mono_ms();
        struct pollfd p = { fd, events, 0 };
        const int r = poll(&p, 1, left <= 0 ? 0 : left < 100 ? (int)left : 100);
        if (r > 0) return 1;
        if ((r < 0 && errno != EINTR) || left <= 0) return 0;
    }
    return 0;
}

static int mgmt_send(int op, const void *arg, int len)
{
    uint8_t b[512] = { (uint8_t)op, (uint8_t)(op >> 8), 0, 0, (uint8_t)len, (uint8_t)(len >> 8) };
    if (len > (int)sizeof b - 6) return -1;
    memcpy(b + 6, arg, (size_t)len);
    return write(g_mgmt, b, (size_t)len + 6) == len + 6 ? 0 : -1;
}

/* The kernel asks a device for its name on connecting and tells it here */
static int name_from(const uint8_t *b, ssize_t n, device *d)
{
    if (n < 6 + 13 || (b[0] | b[1] << 8) != EV_CONNECTED || memcmp(b + 6, d->addr, 6)) return 0;
    int len = b[17] | b[18] << 8;
    if (len > n - 19) len = (int)n - 19;
    char name[DEV_NAME];
    if (!dev_eir_name(name, b + 19, len)) return 0;
    memcpy(d->name, name, sizeof name);
    return 1;
}

int bt_name(device *d)
{
    uint8_t b[1024];
    int got = 0;
    for (struct pollfd p = { g_mgmt, POLLIN, 0 }; g_mgmt >= 0 && poll(&p, 1, 0) > 0;) {
        const ssize_t n = read(g_mgmt, b, sizeof b);
        if (n <= 0) break;
        got |= name_from(b, n, d);
    }
    return got;
}

/* Sends a command and answers what the kernel asks meanwhile. Returns its status, or NO_ANSWER. */
static int mgmt(int op, const void *arg, int len, int ms, device *pairing)
{
    uint8_t b[1024];
    const int64_t end = tgc_mono_ms() + ms;
    if (mgmt_send(op, arg, len)) {
        tgc_log('W', "kb_headphones", "Bluetooth command %#x not sent: %s", op, strerror(errno));
        return NO_ANSWER;
    }
    while (bt_wait(g_mgmt, POLLIN, (int)(end - tgc_mono_ms()))) {
        const ssize_t n = read(g_mgmt, b, sizeof b);
        if (n < 6) {
            tgc_log('W', "kb_headphones", "Bluetooth command %#x: %s", op, n < 0 ? strerror(errno) : "short answer");
            return NO_ANSWER;
        }
        const int ev = b[0] | b[1] << 8;
        const uint8_t *p = b + 6;
        if ((ev == EV_COMPLETE || ev == EV_STATUS) && n >= 9 && (p[0] | p[1] << 8) == op) return p[2];
        if (!pairing) continue;
        name_from(b, n, pairing);
        if (ev == EV_NEW_KEY && n >= 6 + 26 && !memcmp(p + 1, pairing->addr, 6)) {
            pairing->key_type = p[8];
            memcpy(pairing->key, p + 9, 16);
        } else if (ev == EV_CONFIRM && n >= 6 + 7 && !memcmp(p, pairing->addr, 6)) mgmt_send(MGMT_CONFIRM, p, 7);
        else if (ev == EV_PIN && n >= 6 + 7 && !memcmp(p, pairing->addr, 6)) {
            uint8_t r[24] = { 0 };
            memcpy(r, p, 7);
            r[7] = 4;
            memcpy(r + 8, "0000", 4);      /* what old headphones without a keypad use */
            mgmt_send(MGMT_PIN_REPLY, r, sizeof r);
        }
    }
    return NO_ANSWER;
}

static int running(const char *prefix)
{
    DIR *d = opendir("/proc");
    int hit = 0;
    for (struct dirent *e; d && !hit && (e = readdir(d));) {
        char path[300], comm[32];
        if (!isdigit((unsigned char)e->d_name[0])) continue;
        snprintf(path, sizeof path, "/proc/%s/comm", e->d_name);
        hit = tgc_read(path, comm, sizeof comm) > 0 && !strncmp(comm, prefix, strlen(prefix));
    }
    if (d) closedir(d);
    return hit;
}

/* Starts a program; wait: returns its exit code. Otherwise it stays, in a session of its own, after this app. */
int bt_start(const char *log, int wait, char *const argv[])
{
    const pid_t pid = fork();
    if (pid == 0) {
        if (!wait && (setsid() < 0 || fork())) _exit(0);
        const int in = open("/dev/null", O_RDONLY), out = open(log, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        dup2(in, 0); dup2(out, 1); dup2(out, 2);
        for (int fd = 3; fd < 256; fd++) close(fd);
        execvp(argv[0], argv);
        _exit(127);
    }
    int st = -1;
    if (pid < 0 || waitpid(pid, &st, 0) < 0) return -1;
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

int bt_on(const char *run_dir, const device *known, int n, char *err, size_t en)
{
    char log[TGC_PATH_MAX];
    tgc_join(log, sizeof log, run_dir, "headphones.log");
    if (bt_barred && bt_barred()) return bt_fail(err, en, "A drone is connected");
    if (running("bluetoothd")) return bt_fail(err, en, "DJI's phone link is using Bluetooth. Restart the goggles.");
    if (access(HCI0, F_OK)) {
        if (access("/dev/ttyBT0", F_OK) && bt_start(log, 1, (char *[]){ "insmod", DRIVER, NULL }))
            return bt_fail(err, en, "The Bluetooth driver did not load");
        if (!running("hciattach")) bt_start("/dev/null", 0, (char *[]){ "hciattach", "-n", "-s", "1500000", "/dev/ttyBT0", "sprd", NULL });
        for (int i = 0; access(HCI0, F_OK); i++) {
            if (bt_ended() || i == 150) return bt_fail(err, en, "The Bluetooth chip did not start");
            tgc_sleep_ms(100);
        }
    }
    if (g_mgmt < 0) {
        const struct hci_addr a = { AF_BLUETOOTH, 0xffff, 3 };   /* no device, control channel */
        g_mgmt = socket(AF_BLUETOOTH, SOCK_RAW | SOCK_CLOEXEC, 1);
        if (g_mgmt < 0 || bind(g_mgmt, (const struct sockaddr *)&a, sizeof a)) {
            if (g_mgmt >= 0) close(g_mgmt);
            g_mgmt = -1;
            return bt_fail(err, en, "Bluetooth control: %s", strerror(errno));
        }
    }
    uint8_t keys[3 + DEV_MAX * 25] = { 0, (uint8_t)n };
    for (int i = 0; i < n; i++) {
        uint8_t *k = keys + 3 + i * 25;
        memcpy(k, known[i].addr, 6);
        k[7] = known[i].key_type;
        memcpy(k + 8, known[i].key, 16);
    }
    int st = NO_ANSWER;
    const int64_t end = tgc_mono_ms() + 10000;
    for (int go = 0; st == NO_ANSWER && !bt_ended() && (!go || tgc_mono_ms() < end); go++) {        /* the first ones after a restart may fail */
        if (go) tgc_sleep_ms(500);
        for (int i = 0; (st = mgmt(MGMT_SSP, "\1", 1, 3000, NULL)) == ST_BAD_INDEX && i < 50 && !bt_ended(); i++) tgc_sleep_ms(200);
        if (!st) st = mgmt(MGMT_BONDABLE, "\1", 1, 3000, NULL);
        if (!st) st = mgmt(MGMT_IO_CAP, "\3", 1, 3000, NULL);        /* no display, no keys */
        if (!st) st = mgmt(MGMT_LOAD_KEYS, keys, 3 + n * 25, 3000, NULL);
        if (!st) (void)mgmt(MGMT_LE, "\1", 1, 3000, NULL);          /* keep BLE enabled alongside A2DP (Osmo Action 6) */
        if (!st) st = mgmt(MGMT_POWERED, "\1", 1, 10000, NULL);
    }
    return st ? bt_fail(err, en, "Bluetooth did not turn on (%d)", st) : 0;
}

void bt_off(void)
{
    if (g_mgmt < 0) return;
    int (*const barred)(void) = bt_barred;
    bt_barred = NULL;
    bt_stop = 0;                /* the radio goes off also when the user left in the middle, or for a drone */
    const int64_t end = tgc_mono_ms() + 2000;       /* tinkerglass kills a program 3 s after asking it to end */
    int st;
    while ((st = mgmt(MGMT_POWERED, "\0", 1, (int)(end - tgc_mono_ms()), NULL)) == ST_BUSY && tgc_mono_ms() < end) tgc_sleep_ms(50);   /* it is still turning on */
    if (st) tgc_log('W', "kb_headphones", "Bluetooth did not turn off (%d)", st);
    bt_barred = barred;
    close(g_mgmt);
    g_mgmt = -1;
}

struct inquiry_req { uint16_t dev, flags; uint8_t lap[3], length, num; };
struct inquiry_info { uint8_t addr[6], rep, period, mode, cls[3]; uint16_t clock; } __attribute__((packed));
#define HCIINQUIRY _IOR('H', 240, int)

/* Remote Name Request: 0, its error, or -1 without an answer */
static int ask_name(int fd, const struct inquiry_info *f, char out[DEV_NAME])
{
    uint8_t c[14] = { 1, 0x19, 0x04, 10 }, b[300];
    memcpy(c + 4, f->addr, 6);
    c[10] = f->rep;
    c[12] = (uint8_t)f->clock;
    c[13] = (uint8_t)(f->clock >> 8) | 0x80;
    if (write(fd, c, sizeof c) != sizeof c) return -1;
    const int64_t end = tgc_mono_ms() + 6000;
    while (bt_wait(fd, POLLIN, (int)(end - tgc_mono_ms()))) {
        const ssize_t n = read(fd, b, sizeof b);
        if (n < 10) { if (n <= 0) return -1; continue; }
        if (b[0] != 4 || b[1] != 7 || memcmp(b + 4, f->addr, 6)) continue;
        if (!b[3]) dev_name(out, (const char *)b + 10, (size_t)n - 10);
        return b[3];
    }
    return -1;
}

/* The names that came with the inquiry's answers (Extended Inquiry Result) */
static void read_names(int fd, device *seen, int n)
{
    uint8_t b[300];
    for (struct pollfd p = { fd, POLLIN, 0 }; poll(&p, 1, 0) > 0;) {
        const ssize_t len = read(fd, b, sizeof b);
        if (len <= 0) return;
        if (len < 19 || b[0] != 4 || b[1] != 0x2f) continue;
        for (int k = 0; k < n; k++)
            if (!memcmp(seen[k].addr, b + 4, 6)) { dev_eir_name(seen[k].name, b + 18, (int)len - 18); break; }
    }
}

int bt_scan(void (*found)(const device *d), char *err, size_t en)
{
    const struct hci_addr a = { AF_BLUETOOTH, 0, 0 };
    const struct { uint32_t types, events[2]; uint16_t op; } filter = { 1u << 4, { 1u << 7, 1u << (0x2f - 32) }, 0 };   /* names only */
    device seen[32] = { 0 };
    struct inquiry_info from[32];
    int asked[32] = { 0 };
    int nseen = 0, fd = socket(AF_BLUETOOTH, SOCK_RAW | SOCK_CLOEXEC, 1), rc = -1;
    if (fd < 0 || setsockopt(fd, 0, 2, &filter, sizeof filter) || bind(fd, (const struct sockaddr *)&a, sizeof a)) {
        bt_fail(err, en, "Scan: %s", strerror(errno));
        goto out;
    }
    for (int round = 0; round < 10 && !bt_ended(); round++) {
        struct { struct inquiry_req req; uint8_t pad; struct inquiry_info info[255]; } q;
        memset(&q, 0, sizeof q);
        q.req = (struct inquiry_req){ 0, 1, { 0x33, 0x8b, 0x9e }, 1, 255 };     /* 1.28 s, fresh: nothing can stop it meanwhile */
        if (ioctl(fd, HCIINQUIRY, &q) < 0) { bt_fail(err, en, "Scan: %s", strerror(errno)); goto out; }
        const uint8_t *at = (const uint8_t *)&q + sizeof q.req;
        for (int i = 0; i < q.req.num && nseen < 32 && !bt_ended(); i++) {
            struct inquiry_info f;
            memcpy(&f, at + (size_t)i * sizeof f, sizeof f);
            int k = 0;
            while (k < nseen && memcmp(seen[k].addr, f.addr, 6)) k++;
            const int minor = f.cls[0] >> 2;
            if ((f.cls[1] & 0x1f) != 4 || minor == 9 || minor > 10) continue;   /* audio, but no TVs, cameras or toys */
            from[k] = f;
            if (k < nseen) continue;
            memcpy(seen[nseen].addr, f.addr, 6);
            dev_name(seen[nseen++].name, "", 0);
        }
        read_names(fd, seen, nseen);
        for (int k = 0; k < nseen; k++) found(&seen[k]);
        for (int k = 0; k < nseen && !bt_ended(); k++) {
            if (strcmp(seen[k].name, DEV_UNNAMED) || asked[k] == 2) continue;
            const int st = ask_name(fd, &from[k], seen[k].name);
            tgc_log('I', "kb_headphones", "scan: device %d sent no name; asked: %d", k + 1, st);
            asked[k]++;
            found(&seen[k]);
        }
    }
    rc = 0;
out:
    if (fd >= 0) close(fd);
    return rc;
}

int bt_pair(device *d, char *err, size_t en)
{
    uint8_t arg[8] = { 0 };
    bt_forget(d);
    memcpy(arg, d->addr, 6);
    arg[7] = 3;
    memset(d->key, 0, sizeof d->key);
    const int st = mgmt(MGMT_PAIR, arg, sizeof arg, 40000, d);
    if (st == NO_ANSWER) mgmt_send(MGMT_CANCEL_PAIR, arg, 7);
    static const uint8_t none[16];
    if (!st && memcmp(d->key, none, 16)) return 0;
    if (!st) return bt_fail(err, en, "Paired, but no key came. Try again.");
    return bt_fail(err, en, st == 4 || st == NO_ANSWER ? "They did not answer. Are they in pairing mode?" : "They refused to pair (%d)", st);
}

void bt_forget(const device *d)
{
    uint8_t arg[8] = { 0 };
    memcpy(arg, d->addr, 6);
    arg[7] = 1;                 /* and disconnect */
    if (g_mgmt >= 0) mgmt(MGMT_UNPAIR, arg, sizeof arg, 5000, NULL);
}
