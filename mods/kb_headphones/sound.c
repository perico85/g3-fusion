/*
 * sound — the side of sound.h that has the headphones: takes the blocks of other mods and mixes them in.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <fcntl.h>
#include <poll.h>
#include <string.h>
#include <sys/stat.h>
#include "sound.h"
#include "mix.h"

enum { CLIENTS = 4, LATE_MAX = 70 };    /* blocks: a second */
typedef struct {
    int fd, asked, key, status, late;
    size_t have;                        /* bytes of the answer so far */
    sound_block in;
} client;

static client g_clients[CLIENTS];
static int g_n, g_listen = -1;

int sound_open(const char *run)
{
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    if (snprintf(a.sun_path, sizeof a.sun_path, "%s/" SOUND_FILE, run) >= (int)sizeof a.sun_path) return -1;
    unlink(a.sun_path);                 /* of a run before: only who has the radio gets here */
    const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    fcntl(fd, F_SETFL, O_NONBLOCK);
    if (bind(fd, (struct sockaddr *)&a, sizeof a) || chmod(a.sun_path, 0600) || listen(fd, CLIENTS)) { close(fd); return -1; }
    g_listen = fd;
    return 0;
}

int sound_waiting(void) { return g_listen >= 0 && poll(&(struct pollfd){ g_listen, POLLIN, 0 }, 1, 0) > 0; }

/* 1 when it is still there */
static int serve(client *c, int16_t *pcm, int64_t heard_us, int *played)
{
    if (c->asked) {
        const ssize_t n = read(c->fd, (char *)&c->in + c->have, sizeof c->in - c->have);
        if (!n) return 0;
        if (n < 0) {
            if (++c->late > LATE_MAX) c->status = SOUND_STOPPED;         /* it hangs: the buttons are not for it */
            return errno == EAGAIN || errno == EINTR;
        }
        if ((c->have += (size_t)n) < sizeof c->in) return 1;
        c->late = 0;
        c->status = c->in.status == SOUND_PLAYING || c->in.status == SOUND_PAUSED ? c->in.status : SOUND_STOPPED;
        if (c->status == SOUND_PLAYING) { mix(pcm, c->in.pcm, SOUND_FRAMES * 2); *played = 1; }
    }
    const sound_ask q = { SOUND_VERSION, c->key, heard_us };
    c->asked = 1;
    c->have = 0;
    c->key = SOUND_KEY_NONE;
    return write(c->fd, &q, sizeof q) == (ssize_t)sizeof q;
}

int sound_mix(int16_t *pcm, int64_t heard_us)
{
    int played = 0;
    for (int fd; g_listen >= 0 && (fd = accept(g_listen, NULL, NULL)) >= 0;) {
        if (g_n == CLIENTS) { close(fd); continue; }
        fcntl(fd, F_SETFD, FD_CLOEXEC);
        fcntl(fd, F_SETFL, O_NONBLOCK);
        g_clients[g_n++] = (client){ .fd = fd };
    }
    for (int i = 0; i < g_n;) {
        if (serve(&g_clients[i], pcm, heard_us, &played)) { i++; continue; }
        close(g_clients[i].fd);
        g_clients[i] = g_clients[--g_n];
    }
    return played;
}

/* Who the buttons are for: the one that plays, else the one that is paused */
static client *current(void)
{
    client *p = NULL;
    for (int i = 0; i < g_n; i++) {
        if (g_clients[i].status == SOUND_PLAYING) return &g_clients[i];
        if (g_clients[i].status == SOUND_PAUSED) p = &g_clients[i];
    }
    return p;
}

int sound_status(void) { const client *c = current(); return c ? c->status : SOUND_STOPPED; }
void sound_press(int key) { client *c = current(); if (c) c->key = key; }

void sound_close(void)
{
    while (g_n) close(g_clients[--g_n].fd);
    if (g_listen >= 0) close(g_listen);
    g_listen = -1;
}
