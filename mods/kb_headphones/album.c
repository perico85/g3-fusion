/*
 * album — sends the sound of the clip that DJI's album plays to the headphones, in step with the picture.
 * album_sound.c starts it with the first clip; it stays connected until the headphones leave, a drone
 * connects or the goggles go off, or ends 30 s after the last one ("Stay connected" off).
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <math.h>
#include <sys/mman.h>
#include <time.h>
#include "tgc.h"
#include "album.h"
#include "bt.h"
#include "clip.h"
#include "follow.h"
#include "mix.h"
#include "sound.h"

/* From a packet's sending to its sound, for headphones that do not report their delay; ours: the way to them */
enum { DELAY_MS = 150, OURS_MS = 30, DELAY_MAX_MS = 1000 };
#define BLOCK_US (SOUND_FRAMES * 1000000LL / 44100)
#define IDLE_US 30000000

/* DJI's libAACdec.so (Fraunhofer) */
typedef struct { int rate, frame, channels; } aac_info;         /* the start of its CStreamInfo */
static void *(*aac_open)(int transport, unsigned layers);
static int (*aac_config)(void *, uint8_t **, const unsigned *);
static int (*aac_fill)(void *, uint8_t **, const unsigned *, unsigned *left);
static int (*aac_decode)(void *, int16_t *, int size, unsigned flags);
static const aac_info *(*aac_stream)(void *);
static void (*aac_close)(void *);
static int (*aac_param)(void *, int param, int value);          /* may be missing */

static shared *g_shared;
static beeper g_beeper;
static void (*g_up)(void);
static int g_connected, g_sounds;
static player g_now;
static clip g_clip = { .fd = -1 };
static uint32_t g_id;
static follow g_follow;
static int64_t g_used;                  /* when sound was last wanted */
static int64_t g_played;                /* when the clip last ran */
static int g_shut;                      /* the clip is closed: an open file on the card gets us killed when USB is plugged in */
static atomic_int g_melody;
static int g_at = -1;                   /* in the melody */

static void *g_aac;
static int g_rate, g_len;               /* of a decoded frame */
static int16_t g_pcm[2][2048 * 2];      /* the last two frames, stereo */
static int g_have[2] = { -1, -1 }, g_last = -2;

static int64_t now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000LL + t.tv_nsec / 1000;
}

static int aac_load(void)
{
    void *l = dlopen("libAACdec.so", RTLD_NOW);
    if (!l) return -1;
    *(void **)&aac_open = dlsym(l, "aacDecoder_Open");
    *(void **)&aac_config = dlsym(l, "aacDecoder_ConfigRaw");
    *(void **)&aac_fill = dlsym(l, "aacDecoder_Fill");
    *(void **)&aac_decode = dlsym(l, "aacDecoder_DecodeFrame");
    *(void **)&aac_stream = dlsym(l, "aacDecoder_GetStreamInfo");
    *(void **)&aac_close = dlsym(l, "aacDecoder_Close");
    *(void **)&aac_param = dlsym(l, "aacDecoder_SetParam");
    return aac_open && aac_config && aac_fill && aac_decode && aac_stream && aac_close ? 0 : -1;
}

static void decode(int k)
{
    static int16_t raw[2048 * 8];
    uint8_t b[CLIP_FRAME_BYTES], *bp = b;
    int16_t *out = g_pcm[k & 1];
    const int n = clip_frame(&g_clip, k, b);
    unsigned size = (unsigned)n, left = (unsigned)n;
    g_have[k & 1] = g_last = k;
    memset(out, 0, sizeof g_pcm[0]);
    if (n <= 0 || aac_fill(g_aac, &bp, &size, &left) || aac_decode(g_aac, raw, sizeof raw / sizeof *raw, 0)) return;
    const aac_info *i = aac_stream(g_aac);
    if (!i || i->rate < 8000 || i->frame < 1 || i->frame > 2048 || i->channels < 1 || i->channels > 8) return;
    g_rate = i->rate;
    g_len = i->frame;
    for (int s = 0; s < i->frame; s++) {
        out[2 * s] = raw[s * i->channels];
        out[2 * s + 1] = raw[s * i->channels + (i->channels > 1)];
    }
}

static const int16_t *sample(int64_t at)
{
    static const int16_t none[2];
    if (at < 0 || at / g_len >= g_clip.n) return none;
    const int k = (int)(at / g_len);
    if (g_have[k & 1] != k) {
        if (g_last != k - 1 && k) decode(k - 1);        /* a frame needs the one before it */
        decode(k);
    }
    return g_pcm[k & 1] + 2 * (at % g_len);
}

int album_load(const char *path)
{
    unsigned n;
    uint8_t *asc = g_clip.asc;
    if (g_aac) aac_close(g_aac);
    g_aac = NULL;
    clip_close(&g_clip);
    g_have[0] = g_have[1] = -1;
    g_last = -2;
    g_rate = g_len = 0;
    if (clip_open(&g_clip, path)) return -1;
    n = (unsigned)g_clip.asc_len;
    g_aac = aac_open(0, 1);
    if (g_aac && aac_param) { aac_param(g_aac, 0x0004, 0); aac_param(g_aac, 0x0100, 1); }      /* no limiter, simple concealment: both delay the sound */
    if (!g_aac || aac_config(g_aac, &asc, &n)) { clip_close(&g_clip); return -1; }
    for (int k = 0; k < 4 && k < g_clip.n && !g_len; k++) decode(k);
    if (!g_len) { clip_close(&g_clip); return -1; }
    return 0;
}

/* n samples of 44.1 kHz stereo from second *cur on, which moves along */
void album_render(int16_t *pcm, int n, double *cur, double speed)
{
    const double step = speed / 44100;
    for (int i = 0; i < n; i++, *cur += step) {         /* shortcut: linear; a filter if the treble sounds rough */
        const double x = *cur * g_rate, base = floor(x), f = x - base;
        const int16_t *a = sample((int64_t)base);
        const int l = a[0], r = a[1];
        const int16_t *b = sample((int64_t)base + 1);
        pcm[2 * i] = (int16_t)(l + (b[0] - l) * f);
        pcm[2 * i + 1] = (int16_t)(r + (b[1] - r) * f);
    }
}

/* Follows the player; 1 while there is a clip with sound */
static int look(void)
{
    if (player_read(&g_shared->p, &g_now)) return g_clip.fd >= 0;
    if (g_now.playing) g_played = now_us();
    if (g_now.clip != g_id || (g_shut && g_now.playing)) {
        g_shut = 0;
        g_played = now_us();
        g_id = g_now.clip;
        g_follow = (follow){ 0 };
        const int rc = album_load(g_now.path);
        tgc_log('I', "kb_headphones", "%s: %s", g_now.path, rc ? "no sound in it" : "has sound");
        g_used = now_us();
    }
    if (g_clip.fd >= 0 && now_us() - g_played > 2000000) { clip_close(&g_clip); g_shut = 1; }
    return g_clip.fd >= 0;
}

void album_melody(void) { g_melody = 1; }

/* Adds it to pcm; 1 while it runs */
static int melody_mix(int16_t *pcm)
{
    static const int notes[] = { 0, 4, 7, 12, 16, 12, 7, 4, -3, 0, 4, 9, 12, 9, 4, 0, 5, 9, 12, 17, 21, 17, 12, 9, 7, 11, 14, 19, 12, 12, 12, 12 };
    const int step = 11025, all = step * (int)(sizeof notes / sizeof *notes);
    if (atomic_exchange(&g_melody, 0)) g_at = 0;
    if (g_at < 0) return 0;
    for (int i = 0; i < 640 && g_at < all; i++, g_at++) {
        const int n = g_at / step;
        const double t = g_at % step / 44100.0, f = 261.63 * pow(2, notes[n] / 12.0);
        const double v = 4000 * fmin(1, t / 0.005) * fmin(1, (0.25 - t) / 0.01) * exp(-6 * t) * sin(2 * M_PI * f * t);
        for (int c = 0; c < 2; c++) pcm[2 * i + c] = (int16_t)fmax(-32768, fmin(32767, pcm[2 * i + c] + v * (n % 2 == c ? 1 : 0.6)));
    }
    if (g_at >= all) g_at = -1;
    return 1;
}

_Static_assert((int)SOUND_KEY_PREV == (int)AVRCP_KEY_PREV && (int)SOUND_PAUSED == (int)AVRCP_PAUSED && (int)SOUND_PLAYING == (int)AVRCP_PLAYING, "sound.h has the values of avrcp.h");

/* The buttons are for another mod that plays, else for the clip, else for another mod in a pause */
static int pressed(int key)
{
    const int state = __atomic_load_n(&g_shared->state, __ATOMIC_ACQUIRE), other = sound_status();
    if (other == SOUND_PLAYING || (other && state != STATE_STARTED && state != STATE_PAUSED)) {
        if (key && key <= AVRCP_KEY_PREV) sound_press(key);
        return other;
    }
    const int play = key ? button_play(key, state) : -1;
    if (key) tgc_log('I', "kb_headphones", "button %d in state %d: %s", key, state, play < 0 ? "nothing" : play ? "play" : "pause");
    if (play >= 0) {
        __atomic_store_n(&g_shared->play, play, __ATOMIC_RELAXED);
        __atomic_store_n(&g_shared->presses, g_shared->presses + 1, __ATOMIC_RELEASE);
    }
    return state == STATE_STARTED ? AVRCP_PLAYING : state == STATE_PAUSED ? AVRCP_PAUSED : AVRCP_STOPPED;
}

static double ahead(void)
{
    const int ms = a2dp_delay_ms();
    return ((ms < 0 || ms > DELAY_MAX_MS ? DELAY_MS : ms) + OURS_MS) / 1000.0;
}

/* at: when this block is due; in a short catch-up that is before now */
static int next(int16_t *pcm, int64_t at)
{
    const int sound = look();
    const int64_t now = now_us();
    static double before;
    if (ahead() != before) { before = ahead(); g_follow.on = 0; }       /* they reported another delay: jump, do not creep */
    const double speed = sound ? follow_step(&g_follow, &g_now, at, ahead()) : 0;
    if (!(g_connected++ % 70)) g_up();                  /* about once a second */
    if (speed > 0) { album_render(pcm, 640, &g_follow.cur, speed); g_used = now; }
    else memset(pcm, 0, 640 * 4);
    if (melody_mix(pcm)) g_used = now;
    if (sound_mix(pcm, at + BLOCK_US + (int64_t)(ahead() * 1e6))) g_used = now;
    if (g_sounds != (speed > 0)) {
        g_sounds = speed > 0;
        tgc_log('I', "kb_headphones", "sound %s at %d ms (playing %d, speed %.2f, drone %d)", g_sounds ? "on" : "off", g_now.pos_ms, g_now.playing, g_follow.speed,
                drone_state(g_shared, now));
    }
    if (__atomic_load_n(&g_shared->beeps, __ATOMIC_RELAXED)) beep_mix(&g_beeper, g_shared, pcm, 640, at);
    else g_beeper = (beeper){ .seen = __atomic_load_n(&g_shared->nnotes, __ATOMIC_ACQUIRE) };
    const double v = __atomic_load_n(&g_shared->volume, __ATOMIC_RELAXED) / 100.0;
    for (int i = 0; i < 640 * 2; i++) pcm[i] = (int16_t)(pcm[i] * v * v);       /* squared: even steps to the ear */
    const int drone = drone_state(g_shared, now);
    if (drone == 1) return 0;
    if (now - g_used < IDLE_US || (!drone && __atomic_load_n(&g_shared->keep, __ATOMIC_RELAXED))) return 1;
    tgc_log('I', "kb_headphones", "30 s without sound: Bluetooth off%s", drone ? " (drone link not known)" : "");
    return 0;
}

static int drone(void) { return drone_state(g_shared, now_us()) == 1; }

int album_open(void)
{
    const int fd = open(PLAYER_FILE, O_RDWR | O_NOFOLLOW | O_CLOEXEC);
    struct stat st;
    void *m = fd >= 0 && !fstat(fd, &st) && st.st_size >= (off_t)sizeof(shared) ? mmap(NULL, sizeof(shared), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0) : MAP_FAILED;
    if (fd >= 0) close(fd);
    if (m == MAP_FAILED) return -1;
    g_shared = m;
    bt_barred = drone;
    return 0;
}

int album_follow(const char *run, const device *all, int n, int stay, void (*up)(void), char *err, size_t en)
{
    if (!g_shared) return bt_fail(err, en, "The album is not playing");
    if (aac_load()) return bt_fail(err, en, "The goggles' sound decoder is missing");
    g_up = up;
    g_used = now_us();
    g_beeper.seen = g_shared->nnotes;
    if (stay == 1 && (!g_shared->keep || drone_state(g_shared, g_used))) {
        tgc_log('I', "kb_headphones", "not staying connected: %s", g_shared->keep ? "drone connected or not known" : "off in the settings");
        return 0;
    }
    tgc_log('I', "kb_headphones", "%s", stay ? "connecting" : "waiting for sound");
    if (sound_open(run)) tgc_log('W', "kb_headphones", "no sound from other mods: %s", strerror(errno));
    while (!look() && !stay && !sound_waiting()) {                   /* the radio stays off for clips without sound */
        if (bt_ended() || now_us() - g_used > IDLE_US) return 0;
        usleep(50000);
    }
    int rc = bt_on(run, all, n, err, en) || a2dp_play(&all[0], next, pressed, err, en);
    sound_close();
    bt_off();
    if (drone()) {
        tgc_log('I', "kb_headphones", "a drone connected: Bluetooth off");
        rc = rc && stay == 2 ? bt_fail(err, en, "A drone is connected: Bluetooth stays off") : 0;
    }
    return rc ? -1 : 0;
}
