/* SPDX-License-Identifier: AGPL-3.0-or-later
 * No arguments: a clip built here. With a clip and its sound as ADTS (ffmpeg -c copy): the frames have to be the same. */
#include <assert.h>
#include <stdio.h>
#include "../clip.h"
#include "../follow.h"

static uint8_t g[4096];
static size_t n;
static void u32(uint32_t v) { for (int i = 24; i >= 0; i -= 8) g[n++] = (uint8_t)(v >> i); }
static size_t open_box(const char *t) { const size_t at = n; u32(0); memcpy(g + n, t, 4); n += 4; return at; }
static void end_box(size_t at) { const size_t e = n; n = at; u32((uint32_t)(e - at)); n = e; }
static void words(const char *t, int k, const uint32_t *v) { const size_t b = open_box(t); while (k--) u32(*v++); end_box(b); }

static void build(void)
{
    const size_t free_box = open_box("mdat");
    memcpy(g + n, "aabbbcdddd", 10); n += 10;                 /* at 8: frames of 2, 3, 1 and 4 bytes */
    end_box(free_box);
    const size_t moov = open_box("moov");
    for (int k = 0; k < 2; k++) {
        const size_t trak = open_box("trak"), mdia = open_box("mdia"), hdlr = open_box("hdlr");
        u32(0); u32(0); memcpy(g + n, k ? "soun" : "vide", 4); n += 4;
        end_box(hdlr);
        const size_t minf = open_box("minf"), stbl = open_box("stbl"), stsd = open_box("stsd");
        u32(0); u32(1);
        const size_t e = open_box(k ? "mp4a" : "hvc1");
        memset(g + n, 0, 28); n += 28;
        const size_t esds = open_box("esds");
        memcpy(g + n, "\0\0\0\0\x03\x80\x80\x80\x19\0\1\0\x04\x11\x40\x15\0\0\0\0\0\0\0\0\0\0\0\x05\2\x11\x90", 31); n += 31;
        end_box(esds); end_box(e); end_box(stsd);
        words("stsz", 7, (uint32_t[]){ 0, 0, 4, 2, 3, 1, 4 });
        words("stsc", 8, (uint32_t[]){ 0, 2, 1, 2, 1, 2, 1, 1 });
        words("stco", 5, (uint32_t[]){ 0, 3, 8, 13, 14 });
        end_box(stbl); end_box(minf); end_box(mdia); end_box(trak);
    }
    end_box(moov);
}

static int load(clip *c)
{
    char path[] = "/tmp/clipXXXXXX";
    const int fd = mkstemp(path);
    assert(fd >= 0 && write(fd, g, n) == (ssize_t)n);
    close(fd);
    const int rc = clip_open(c, path);
    unlink(path);
    return rc;
}

static void follows(void)
{
    follow f = { 0 };
    player p = { .playing = 1, .pos_ms = -1 };
    int64_t t = 1000000;
    assert(follow_step(&f, &p, t, 0.2) == 0);
    int jumps = 0;
    double last = 0, worst = 0;
    for (int i = 0; i < 20000; i++, t += 14512) {             /* 290 s; the picture runs 0.1 % slow, positions every ~50 ms jitter */
        const int ms = (int)((double)(t - 1000000) * 0.999 / 1000) / 50 * 50;
        if (ms != p.pos_ms) { p.pos_ms = ms; p.at_us = t + (i * 7919) % 15000 - 15000; }
        const double r = follow_step(&f, &p, t, 0.2), off = f.cur - ((double)(t - 1000000) * 0.999e-6 + 0.2);
        assert(r > 0.99 && r < 1.01);
        if (i && fabs(f.cur - last) > 1e-9) jumps++;
        if (i > 1000 && fabs(off) > worst) worst = fabs(off);
        f.cur += r * 640 / 44100;
        last = f.cur;
    }
    printf("sync: %d jumps, worst %.0f ms off\n", jumps, worst * 1000);
    assert(jumps <= 1 && worst < 0.06);
    p.pos_ms += 90000; p.at_us = t;                           /* a seek is followed at once */
    assert(follow_step(&f, &p, t, 0.2) == 1 && fabs(f.cur - p.pos_ms / 1000.0 - 0.2) < 1e-6);
    double r = 1;
    for (int i = 0; i < 100; i++) { t += 50000; p.pos_ms += 100; p.at_us = t; r = follow_step(&f, &p, t, 0.2); }
    assert(r == 0);                                           /* double speed */
    for (int i = 0; i < 30; i++) { t += 50000; p.pos_ms += 50; p.at_us = t; r = follow_step(&f, &p, t, 0.2); }
    assert(r > 0);                                            /* and back */
    assert(follow_step(&f, &p, t + 1500000, 0.2) == 0);       /* it hangs */
    p.playing = 0;
    assert(follow_step(&f, &p, t, 0.2) == 0);
}

static int loud(const int16_t *p, int from, int to)
{
    int m = 0;
    for (int i = 2 * from; i < 2 * to; i++) if (abs(p[i]) > m) m = abs(p[i]);
    return m;
}

static void buttons(void)
{
    enum { PLAY = AVRCP_KEY_PLAY, PAUSE = AVRCP_KEY_PAUSE };
    assert(button_play(PLAY, STATE_PAUSED) == 1 && button_play(PAUSE, STATE_STARTED) == 0);
    assert(button_play(PLAY, STATE_STARTED) == 0);                  /* they do not follow the state */
    assert(button_play(PAUSE, STATE_PAUSED) == -1);                 /* off the ear in a pause */
    assert(button_play(PLAY, 14) == -1 && button_play(AVRCP_KEY_NEXT, STATE_STARTED) == -1);

    avrcp t;
    int key;
    uint8_t out[512];
    avrcp_init(&t);
    const uint8_t press[] = { 0x10, 0x11, 0x0e, 0, 0x48, 0x7c, 0x44, 0 }, release[] = { 0x20, 0x11, 0x0e, 0, 0x48, 0x7c, 0xc4, 0 };
    assert(avrcp_answer(&t, press, sizeof press, out, sizeof out, &key) == 8 && key == PLAY && out[0] == 0x12 && out[3] == 9);
    assert(avrcp_answer(&t, release, sizeof release, out, sizeof out, &key) == 8 && key == 0);
    /* their volume at the start is 0: raised once */
    const uint8_t volume[] = { 0x12, 0x11, 0x0e, 0x0f, 0x48, 0, 0, 0x19, 0x58, 0x31, 0, 0, 2, 0x0d, 0 };
    assert(avrcp_next(&t, out, sizeof out) == 18 && !avrcp_next(&t, out, sizeof out));
    assert(!avrcp_answer(&t, volume, sizeof volume, out, sizeof out, &key) && t.remote == 1 && t.percent == 0);
    avrcp_volume(&t, 40);
    assert(avrcp_next(&t, out, sizeof out) == 14 && out[9] == 0x50 && out[13] == 50 && !avrcp_next(&t, out, sizeof out));
    for (size_t n = 0; n < sizeof volume; n++) {                    /* cut short: nothing is read past the end */
        uint8_t *cut = malloc(n ? n : 1);
        memcpy(cut, volume, n);
        avrcp_answer(&t, cut, n, out, sizeof out, &key);
        free(cut);
    }
}

static void beeps(void)
{
    static shared s;
    static int16_t pcm[44100 * 2];
    beeper b = { 0 };
    const int64_t t = 10000000;
    s.ring[0] = (note){ t - 2000000, 1000, 50, 100 };           /* too old */
    s.ring[1] = (note){ t, 1000, 50, 100 };
    s.ring[2] = (note){ t + 200000, 0, 50, 100 };               /* a pause */
    s.ring[3] = (note){ t + 400000, 2700, 5, 100 };
    s.nnotes = 4;
    for (int i = 0; i + 640 <= 44100; i += 640) beep_mix(&b, &s, pcm + 2 * i, 640, t + i * 1000000LL / 44100);
    assert(!loud(pcm, 0, 1300) && loud(pcm, 1400, 5000) > 7000 && !loud(pcm, 6000, 18900));
    assert(loud(pcm, 19000, 23000) > 500 && loud(pcm, 19000, 23000) < 2000 && !loud(pcm, 24000, 43000));
    s.nnotes += 100;                                            /* far behind: only the ring's notes are left */
    beep_mix(&b, &s, pcm, 640, t + 90000000);
    assert(b.seen == s.nnotes);
    s.drone = 1;
    s.drone_us = t;
    assert(drone_state(&s, t + 1000000) == 1 && drone_state(&s, t + 6000000) == 1);     /* connected holds, others grow old */
    s.drone = 0;
    assert(drone_state(&s, t + 1000000) == 0 && drone_state(&s, t + 6000000) == -1);
}

int main(int argc, char **argv)
{
    beeps();
    buttons();
    clip c;
    uint8_t b[CLIP_FRAME_BYTES];
    if (argc == 3) {
        FILE *a = fopen(argv[2], "rb");
        assert(a);
        if (clip_open(&c, argv[1])) { puts("no sound"); return 3; }
        for (int k = 0; k < c.n; k++) {
            uint8_t h[7], w[CLIP_FRAME_BYTES];
            const int len = clip_frame(&c, k, b);
            assert(len > 0 && fread(h, 7, 1, a) == 1 && (((h[3] & 3) << 11) | h[4] << 3 | h[5] >> 5) == len + 7);
            assert(fread(w, (size_t)len, 1, a) == 1 && !memcmp(w, b, (size_t)len));
        }
        assert(fgetc(a) == EOF);
        printf("%d frames the same, config %02x%02x\n", c.n, c.asc[0], c.asc[1]);
        return 0;
    }
    build();
    assert(!load(&c) && c.n == 4 && c.asc_len == 2 && c.asc[0] == 0x11 && c.asc[1] == 0x90);
    static const char *const want[] = { "aa", "bbb", "c", "dddd" };
    for (int k = 0; k < 4; k++) assert(clip_frame(&c, k, b) == (int)strlen(want[k]) && !memcmp(b, want[k], strlen(want[k])));
    assert(clip_frame(&c, 4, b) == -1);
    clip_close(&c);
    uint8_t good[sizeof g];
    memcpy(good, g, sizeof g);
    const size_t all = n;
    for (size_t i = 0; i < all; i++)                          /* damage anywhere: refused or read, never a crash */
        for (int v = 0; v < 3; v++) {
            g[i] = (uint8_t[]){ 0, 0x7f, 0xff }[v];
            if (!load(&c)) { for (int k = 0; k < c.n && k < 100; k++) clip_frame(&c, k, b); clip_close(&c); }
            g[i] = good[i];
        }
    for (n = 0; n < all; n += 3) if (!load(&c)) clip_close(&c);
    follows();
    return 0;
}
