/*
 * follow.h — what DJI's player does (written by album_sound.c, read by album.c) and which part of the sound belongs to now;
 * and the buzzer's notes as tones.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef FOLLOW_H
#define FOLLOW_H
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "avrcp.h"

#define PLAYER_FILE "/tmp/kb_headphones.player"     /* mapped by both; in RAM, for it changes many times a second */

typedef struct {
    uint32_t seq;                       /* odd while it is being written */
    uint32_t clip;                      /* counts up with each clip opened */
    int32_t playing, pos_ms;            /* pos_ms -1: not known yet */
    int64_t at_us;                      /* when pos_ms was true, CLOCK_MONOTONIC */
    char path[512];
} player;

#define NOTES 32
typedef struct { int64_t at_us; int32_t hz, duty, ms; } note;       /* duty in %, 50 is the loudest */

typedef struct {
    player p;
    int32_t keep, beeps, volume;        /* the settings; volume in % */
    int32_t drone;                      /* 1 connected, 0 not, -1 not known */
    int64_t drone_us;                   /* when that was true */
    uint32_t nnotes;                    /* counts up; the last NOTES are in the ring */
    note ring[NOTES];
    int32_t state;                      /* of DJI's player */
    int32_t play;                       /* the headphones' button: 1 play, 0 pause; from album.c */
    uint32_t presses;                   /* counts up with each one */
} shared;

enum { STATE_STARTED = 5, STATE_PAUSED = 6 };       /* the others: 4 prepared, 9 stopped, 12 at the end, 14 released */

/* What a button means in this state: 1 play, 0 pause, -1 nothing. Headphones that do not follow the state always send
 * "play"; ones that come off the ear send "pause", also in a pause. */
static inline int button_play(int key, int state)
{
    if (state == STATE_PAUSED) return key == AVRCP_KEY_PLAY ? 1 : -1;
    return state == STATE_STARTED && (key == AVRCP_KEY_PLAY || key == AVRCP_KEY_PAUSE || key == AVRCP_KEY_STOP) ? 0 : -1;
}

/* An old answer is worth nothing, except "connected": that holds until the UI says otherwise */
static inline int drone_state(const shared *s, int64_t now_us)
{
    const int old = now_us - __atomic_load_n(&s->drone_us, __ATOMIC_ACQUIRE) > 5000000, is = __atomic_load_n(&s->drone, __ATOMIC_RELAXED);
    return old && is != 1 ? -1 : is;
}

static inline int player_read(const player *shared, player *out)
{
    for (int i = 0; i < 100; i++) {
        const uint32_t a = __atomic_load_n(&shared->seq, __ATOMIC_ACQUIRE);
        if (a & 1) continue;
        memcpy(out, shared, sizeof *out);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (__atomic_load_n(&shared->seq, __ATOMIC_RELAXED) == a) { out->path[sizeof out->path - 1] = 0; return 0; }
    }
    return -1;
}

typedef struct {
    double cur;                         /* second of the clip that goes out next */
    double err, speed;
    int64_t at, at0;
    int32_t pos, pos0;
    int on;
} follow;

/* How fast the sound has to run (about 1) for the next block, or 0 for silence. ahead: seconds until it is heard. */
static inline double follow_step(follow *f, const player *p, int64_t now_us, double ahead)
{
    if (!p->playing || p->pos_ms < 0 || now_us - p->at_us > 1000000) { *f = (follow){ .speed = 1 }; return 0; }
    if (!f->at0) { f->speed = 1; f->at = f->at0 = p->at_us; f->pos = f->pos0 = p->pos_ms; }
    if (p->at_us != f->at) {
        const int32_t d = p->pos_ms - f->pos;
        f->at = p->at_us;
        f->pos = p->pos_ms;
        if (d < 0 || d > 1000) { f->speed = 1; f->at0 = f->at; f->pos0 = f->pos; }      /* a seek */
        else if (f->at - f->at0 >= 500000) {
            f->speed = (f->pos - f->pos0) * 1000.0 / (double)(f->at - f->at0);
            f->at0 = f->at;
            f->pos0 = f->pos;
        }
    }
    if (fabs(f->speed - 1) > 0.3) { f->on = 0; return 0; }          /* slow motion, fast forward */
    const double want = p->pos_ms / 1000.0 + (double)(now_us - p->at_us) / 1e6 + ahead, e = want - f->cur;
    if (!f->on || fabs(e) > 0.15) { f->cur = want; f->err = 0; f->on = 1; return 1; }
    f->err += (e - f->err) * 0.02;                                  /* the positions jitter by a frame or two */
    return 1 + fmax(-0.004, fmin(0.004, f->err * 0.1));
}

#define NOTE_LAG_US 30000               /* more than a packet, so that notes keep their distances */
typedef struct { uint32_t seen; note now; int at, len; } beeper;    /* at, len: samples of the note that sounds */

/* Adds the notes to n samples of 44.1 kHz stereo that start at now_us */
static inline void beep_mix(beeper *b, const shared *s, int16_t *pcm, int n, int64_t now_us)
{
    const uint32_t have = __atomic_load_n(&s->nnotes, __ATOMIC_ACQUIRE);
    if (have - b->seen > NOTES) b->seen = have - NOTES;
    for (int i = 0; i < n; i++) {
        const int64_t t = now_us + (int64_t)i * 1000000 / 44100;
        while (b->at >= b->len && b->seen != have) {
            const note k = s->ring[b->seen % NOTES];
            if (k.at_us + NOTE_LAG_US > t) break;
            b->seen++;
            if (t - k.at_us > 1000000 || k.hz < 50 || k.hz > 16000 || k.duty < 1 || k.duty > 99 || k.ms < 1 || k.ms > 5000) continue;
            b->now = k;
            b->at = 0;
            b->len = k.ms * 441 / 10;
        }
        if (b->at >= b->len) continue;
        const int edge = b->at < b->len - b->at ? b->at : b->len - b->at;
        const double v = 8000 * sin(M_PI * b->now.duty / 100) * fmin(1, edge / 88.0) * sin(2 * M_PI * b->now.hz * b->at / 44100.0);
        b->at++;
        for (int c = 0; c < 2; c++) pcm[2 * i + c] = (int16_t)fmax(-32768, fmin(32767, pcm[2 * i + c] + v));
    }
}
#endif
