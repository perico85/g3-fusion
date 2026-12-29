/* SPDX-License-Identifier: AGPL-3.0-or-later */
#ifndef ALBUM_H
#define ALBUM_H
#include "devices.h"

int album_open(void);            /* maps what the UI tells; from then on a drone ends all Bluetooth. 0, or -1: no UI */
void album_melody(void);         /* plays the test melody; for a signal handler */
/* stay: 0 waits for a clip with sound, 1 connects if the settings say so, 2 connects because the user asked */
int album_follow(const char *run, const device *all, int n, int stay, void (*up)(void), char *err, size_t en);
int album_load(const char *path);                                                       /* 0: it has sound that decodes */
void album_render(int16_t *pcm, int n, double *cur, double speed);
#endif
