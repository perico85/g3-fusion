/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include <assert.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include "../sound.h"
#include "../mix.h"

static void answer(int fd, int status, int16_t v)
{
    sound_block b = { .status = status };
    for (int i = 0; i < SOUND_FRAMES * 2; i++) b.pcm[i] = v;
    assert(write(fd, &b, sizeof b) == (ssize_t)sizeof b);
}

int main(void)
{
    char dir[] = "/tmp/kbsoundXXXXXX", file[64];
    int16_t pcm[SOUND_FRAMES * 2] = { 0 };
    sound_ask q;
    signal(SIGPIPE, SIG_IGN);
    assert(mkdtemp(dir));
    assert(sound_connect(dir) < 0);
    assert(!sound_open(dir) && !sound_waiting());
    const int a = sound_connect(dir), b = sound_connect(dir);
    assert(a >= 0 && b >= 0 && sound_waiting());

    assert(!sound_mix(pcm, 1000) && !sound_waiting() && sound_status() == SOUND_STOPPED);
    assert(!sound_wait(a, &q) && q.heard_us == 1000 && q.key == 0 && !sound_wait(b, &q));
    answer(a, SOUND_PLAYING, 30000);
    answer(b, SOUND_PAUSED, 5000);
    pcm[0] = 10000; pcm[1] = -10000;
    assert(sound_mix(pcm, 2000) && pcm[0] == 32767 && pcm[1] == 20000 && pcm[2] == 30000);      /* no wrap; the paused one is silent */
    assert(sound_status() == SOUND_PLAYING);

    sound_press(SOUND_KEY_PAUSE);                           /* a has not answered: it gets the button with the next question */
    memset(pcm, 0, sizeof pcm);
    for (int i = 0; i < 1000; i++) assert(!sound_mix(pcm, 3000 + i) && !pcm[0]);                /* late: silence, no queue */
    assert(sound_status() == SOUND_STOPPED);                /* and after a second the buttons are for others */
    assert(!sound_wait(a, &q) && q.heard_us == 2000 && q.key == 0);
    answer(a, SOUND_PLAYING, 1);
    assert(sound_mix(pcm, 5000) && pcm[0] == 1);
    assert(!sound_wait(a, &q) && q.heard_us == 5000 && q.key == SOUND_KEY_PAUSE);
    assert(!sound_wait(b, &q) && q.heard_us == 2000 && q.key == 0);

    answer(b, SOUND_PAUSED, 5);                             /* b is back */
    assert(write(a, "half", 4) == 4);                       /* half a block, then gone */
    assert(!sound_mix(pcm, 6000));
    close(a);
    assert(!sound_mix(pcm, 7000) && sound_status() == SOUND_PAUSED);
    answer(b, 99, 5);                                       /* no such status */
    assert(!sound_mix(pcm, 8000) && sound_status() == SOUND_STOPPED);

    int more[6];
    for (int i = 0; i < 6; i++) more[i] = sound_connect(dir);
    sound_mix(pcm, 9000);                                   /* 4 at most, b is one: the others are told at once */
    int served = 0;
    for (int i = 0; i < 6; i++) if (more[i] >= 0 && !sound_wait(more[i], &q)) served++;
    assert(served == 3);
    for (int i = 0; i < 6; i++) if (more[i] >= 0) close(more[i]);
    close(b);
    sound_mix(pcm, 9500);
    sound_close();
    assert(sound_connect(dir) < 0);
    snprintf(file, sizeof file, "%s/" SOUND_FILE, dir);
    unlink(file);
    rmdir(dir);
    return 0;
}
