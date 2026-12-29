/*
 * sound.h — sound of other mods in the headphones. Copy this file into your mod to use it.
 *
 * Connect to SOUND_FILE in this mod's run folder. The headphones ask for each block with a sound_ask that says when
 * it will be heard, and which button was pressed meanwhile; answer with one sound_block. Nothing is asked before
 * the headphones are connected. A late answer is a gap, never a queue. End of file: they are gone (a drone
 * connected, they left, or Bluetooth was turned off).
 * The program "headphones connect" connects them when nothing listens on the socket.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef KB_SOUND_H
#define KB_SOUND_H
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define SOUND_FILE "sound.sock"
#define SOUND_VERSION 1
enum { SOUND_FRAMES = 640 };                                    /* 14.5 ms at 44.1 kHz */
enum { SOUND_STOPPED, SOUND_PLAYING, SOUND_PAUSED };
enum { SOUND_KEY_NONE, SOUND_KEY_PLAY, SOUND_KEY_PAUSE, SOUND_KEY_STOP, SOUND_KEY_NEXT, SOUND_KEY_PREV };

typedef struct {
    uint32_t version;
    int32_t key;                        /* SOUND_KEY_. Some headphones always send "play": then it means play or pause */
    int64_t heard_us;                   /* when the first sample is heard, CLOCK_MONOTONIC */
} sound_ask;

typedef struct {
    int32_t status;                     /* SOUND_: the headphones are told, and Bluetooth stays on while it is PLAYING */
    int16_t pcm[SOUND_FRAMES * 2];      /* 44.1 kHz, stereo */
} sound_block;

/* run: this mod's run folder. The socket, or -1 (nothing listens, or too many wait); never blocks */
static inline int sound_connect(const char *run)
{
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    if (snprintf(a.sun_path, sizeof a.sun_path, "%s/" SOUND_FILE, run) >= (int)sizeof a.sun_path) return -1;
    const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd >= 0 && !fcntl(fd, F_SETFL, O_NONBLOCK) && !connect(fd, (struct sockaddr *)&a, sizeof a) && !fcntl(fd, F_SETFL, 0)) return fd;
    if (fd >= 0) close(fd);
    return -1;
}

/* Waits for the next question. 0, or -1 when the headphones are gone */
static inline int sound_wait(int fd, sound_ask *q)
{
    return recv(fd, q, sizeof *q, MSG_WAITALL) == (ssize_t)sizeof *q && q->version == SOUND_VERSION ? 0 : -1;
}
#endif
