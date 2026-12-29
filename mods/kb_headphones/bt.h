/* SPDX-License-Identifier: AGPL-3.0-or-later */
#ifndef BT_H
#define BT_H
#include <stdatomic.h>
#include "devices.h"

extern atomic_int bt_stop;      /* set: whatever waits here gives up soon */
extern int (*bt_barred)(void);  /* the same while it returns 1: a drone is connected */
int bt_ended(void);             /* either of them */

/* All: 0 done, else -1 with a sentence for the user in err */
int bt_on(const char *run_dir, const device *known, int n, char *err, size_t en);
void bt_off(void);              /* radio off; the driver stays loaded */
int bt_scan(void (*found)(const device *d), char *err, size_t en);     /* headphones only; found: address and name */
/* Fills in the name that came with the connection: 1 when there was one */
int bt_name(device *d);
/* Starts a program. wait: returns its exit code; otherwise it goes on by itself, after this app too */
int bt_start(const char *log, int wait, char *const argv[]);
int bt_pair(device *d, char *err, size_t en);                          /* fills in the key */
void bt_forget(const device *d);

/* next: fills 640 stereo samples of 44.1 kHz audio, 0 at the end.
 * pressed: called after each block with the button they pressed (AVRCP_KEY_ of avrcp.h, mostly none); returns what
 * they are told: AVRCP_STOPPED, _PLAYING or _PAUSED. NULL: no buttons */
int a2dp_play(const device *d, int (*next)(int16_t *pcm, int64_t at_us), int (*pressed)(int key), char *err, size_t en);
int a2dp_delay_ms(void);        /* from a packet to its sound, as they report it; -1: they did not */
int bt_fail(char *err, size_t en, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
int bt_wait(int fd, short events, int ms);   /* 1 ready, 0 timeout or bt_ended() */
#endif
