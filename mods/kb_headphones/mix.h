/*
 * mix.h — what album.c needs of sound.c.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef MIX_H
#define MIX_H
#include <errno.h>
#include <stdint.h>

int sound_open(const char *run);        /* 0: other mods can connect */
int sound_waiting(void);                /* 1: one of them wants to */
int sound_mix(int16_t *pcm, int64_t heard_us);          /* adds their block, asks for the next; 1 when one played */
int sound_status(void);                 /* SOUND_: of the one the buttons are for */
void sound_press(int key);              /* SOUND_KEY_ */
void sound_close(void);

static inline void mix(int16_t *to, const int16_t *add, int n)
{
    for (int i = 0; i < n; i++) {
        const int v = to[i] + add[i];
        to[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
}
#endif
