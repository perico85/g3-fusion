/*
 * Sound sets for the goggles' buzzer, and which stock sound each one replaces.
 *
 * The buzzer is a piezo on a PWM output, driven by DJI's BuzzerManager one
 * note at a time: a note is a frequency, a duty cycle in percent (loudness)
 * and a length in ms. Piezo physics shape the sets:
 *
 *  - it is loudest near its resonance, ~2.7 kHz (stock uses 2730 Hz); below
 *    ~1.5 kHz it is faint, so every set stays in 1.5–5 kHz;
 *  - loudness follows the duty: the stock click uses 8 %, 50 % is the
 *    loudest; the sets stay at or below 18 %, decays step the duty down;
 *  - DJI's player switches the output off and on around every note (about
 *    6 ms of silence), so glides and decays use steps of 8 ms or more.
 *
 * What a set replaces is chosen by the sound the UI asks for (a WAV name;
 * DJI maps them all to a few buzzer patterns): the navigation clicks (move,
 * select, back) and the "connected" chime. Everything else, warnings above
 * all, keeps its stock pattern in every choice. Repeating sounds (count > 0)
 * stay with DJI's player too, since only it can stop them.
 *
 * Volume scales the duty of every note we play (snd_duty), so it covers the
 * sets and, below or above 100 %, Original's clicks too: they are then played
 * from DJI's own patterns (buzzer.json) by us. At 100 % Original is the
 * untouched stock path.
 *
 * "Apply to all sounds" (on by default) carries volume and Off over to every note
 * DJI's player plays: warnings, recording, repeating sounds, all at the same
 * volume, and with Off all silent. Turned off, those keep the stock volume
 * and always sound, so a low battery is never silent (snd_note_duty).
 *
 * Header-only so a host test can drive it. SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef SOUNDS_PATTERNS_H
#define SOUNDS_PATTERNS_H

#include <math.h>
#include <stddef.h>
#include <string.h>

typedef struct {
    unsigned short hz;
    unsigned char duty;      /* percent; 0 = rest */
    unsigned char ms;
} snd_note;

typedef struct {
    const snd_note *n;
    int count;
} snd_pattern;

enum snd_kind { SND_MOVE, SND_SELECT, SND_BACK, SND_DONE, SND_KINDS };

typedef struct {
    const char *name;        /* as in mod.json's options */
    snd_pattern p[SND_KINDS];
} snd_set;

#define SND_P(a) { a, (int)(sizeof a / sizeof a[0]) }

/* Soft click: the stock click, rounder and quieter; back a little lower. */
static const snd_note soft_move[] = { { 2730, 4, 8 } };
static const snd_note soft_select[] = { { 2730, 7, 12 } };
static const snd_note soft_back[] = { { 2300, 6, 12 } };
static const snd_note soft_done[] = { { 2730, 7, 25 }, { 0, 0, 40 }, { 3250, 7, 35 } };

/* Chime: two notes a fourth apart, rising to go in, falling to go back. */
static const snd_note chime_move[] = { { 3136, 5, 20 } };
static const snd_note chime_select[] = { { 2637, 8, 30 }, { 3520, 8, 45 } };
static const snd_note chime_back[] = { { 3520, 8, 30 }, { 2637, 8, 45 } };
static const snd_note chime_done[] = { { 2637, 8, 30 }, { 3136, 8, 30 }, { 3951, 8, 70 } };

/* Bubble: a quick glide, up to go in, down to go back. */
static const snd_note bubble_move[] = { { 2400, 6, 8 }, { 2900, 6, 8 }, { 3400, 5, 8 } };
static const snd_note bubble_select[] = { { 1900, 8, 9 }, { 2250, 8, 9 }, { 2650, 8, 9 }, { 3100, 8, 9 }, { 3600, 7, 9 } };
static const snd_note bubble_back[] = { { 3600, 7, 9 }, { 3100, 8, 9 }, { 2650, 8, 9 }, { 2250, 8, 9 }, { 1900, 8, 9 } };
static const snd_note bubble_done[] = { { 1900, 8, 9 }, { 2400, 8, 9 }, { 3000, 8, 9 }, { 0, 0, 40 },
                                        { 2650, 8, 9 }, { 3300, 7, 9 }, { 4100, 6, 12 } };

/* Wood: a marimba-like knock, a strong start that dies away (duty stepped
 * down), below the resonance so it sounds warmer. */
static const snd_note wood_move[] = { { 2400, 12, 8 }, { 2400, 5, 8 }, { 2400, 2, 8 } };
static const snd_note wood_select[] = { { 2100, 18, 10 }, { 2100, 9, 10 }, { 2100, 4, 12 }, { 2100, 2, 14 } };
static const snd_note wood_back[] = { { 1800, 18, 10 }, { 1800, 9, 10 }, { 1800, 4, 12 }, { 1800, 2, 14 } };
static const snd_note wood_done[] = { { 2100, 18, 10 }, { 2100, 8, 10 }, { 2100, 3, 12 }, { 0, 0, 30 },
                                      { 2800, 18, 10 }, { 2800, 8, 10 }, { 2800, 3, 14 } };

/* Tick: the quietest, a short high tick. */
static const snd_note tick_move[] = { { 3800, 2, 4 } };
static const snd_note tick_select[] = { { 3800, 3, 6 } };
static const snd_note tick_back[] = { { 3300, 3, 6 } };
static const snd_note tick_done[] = { { 3800, 3, 6 }, { 0, 0, 50 }, { 3800, 3, 6 } };

/* Fusion: crisp harmonic pulse, ascending triad on select, soft fifth down on back. */
static const snd_note fusion_move[] = { { 3000, 6, 10 } };
static const snd_note fusion_select[] = { { 2400, 9, 14 }, { 3200, 10, 18 }, { 4000, 8, 22 } };
static const snd_note fusion_back[] = { { 3600, 9, 16 }, { 2500, 8, 22 } };
static const snd_note fusion_done[] = { { 2200, 9, 18 }, { 2937, 10, 18 }, { 3520, 10, 22 }, { 0, 0, 25 }, { 4400, 9, 45 } };

/* Cyber: tight electronic arpeggio chirps. */
static const snd_note cyber_move[] = { { 3400, 5, 6 }, { 4200, 5, 6 } };
static const snd_note cyber_select[] = { { 2200, 8, 8 }, { 2900, 9, 8 }, { 3800, 9, 8 }, { 4600, 7, 12 } };
static const snd_note cyber_back[] = { { 4400, 8, 8 }, { 3400, 9, 8 }, { 2400, 8, 12 } };
static const snd_note cyber_done[] = { { 2000, 8, 10 }, { 2600, 9, 10 }, { 3400, 10, 10 }, { 4400, 9, 12 }, { 0, 0, 20 }, { 4800, 8, 30 } };

/* Retro: 8-bit console coin & fanfare intervals. */
static const snd_note retro_move[] = { { 2637, 8, 10 } };
static const snd_note retro_select[] = { { 1976, 11, 22 }, { 2637, 12, 42 } };
static const snd_note retro_back[] = { { 2349, 10, 22 }, { 1760, 10, 36 } };
static const snd_note retro_done[] = { { 2093, 10, 22 }, { 2637, 10, 22 }, { 3136, 11, 22 }, { 4186, 11, 55 } };

/* Tactical: short aviation cockpit confirmation pips. */
static const snd_note tactical_move[] = { { 3200, 4, 6 } };
static const snd_note tactical_select[] = { { 3200, 7, 10 }, { 0, 0, 15 }, { 3200, 7, 10 } };
static const snd_note tactical_back[] = { { 2100, 7, 18 } };
static const snd_note tactical_done[] = { { 2800, 8, 12 }, { 0, 0, 20 }, { 2800, 8, 12 }, { 0, 0, 20 }, { 3600, 9, 32 } };

static const snd_set SND_SETS[] = {
    { "Soft click", { SND_P(soft_move), SND_P(soft_select), SND_P(soft_back), SND_P(soft_done) } },
    { "Chime", { SND_P(chime_move), SND_P(chime_select), SND_P(chime_back), SND_P(chime_done) } },
    { "Bubble", { SND_P(bubble_move), SND_P(bubble_select), SND_P(bubble_back), SND_P(bubble_done) } },
    { "Wood", { SND_P(wood_move), SND_P(wood_select), SND_P(wood_back), SND_P(wood_done) } },
    { "Tick", { SND_P(tick_move), SND_P(tick_select), SND_P(tick_back), SND_P(tick_done) } },
    { "Fusion", { SND_P(fusion_move), SND_P(fusion_select), SND_P(fusion_back), SND_P(fusion_done) } },
    { "Cyber", { SND_P(cyber_move), SND_P(cyber_select), SND_P(cyber_back), SND_P(cyber_done) } },
    { "Retro", { SND_P(retro_move), SND_P(retro_select), SND_P(retro_back), SND_P(retro_done) } },
    { "Tactical", { SND_P(tactical_move), SND_P(tactical_select), SND_P(tactical_back), SND_P(tactical_done) } },
};
#define SND_NSETS ((int)(sizeof SND_SETS / sizeof SND_SETS[0]))

/* Startup / boot chimes played asynchronously once tinkerglass loads. */
typedef struct {
    const char *name;
    snd_pattern p;
} snd_boot_set;

static const snd_note boot_fusion[]  = { { 1976, 8, 30 }, { 2637, 9, 30 }, { 3296, 10, 35 }, { 3951, 9, 65 } };
static const snd_note boot_raven[]   = { { 1850, 11, 22 }, { 0, 0, 25 }, { 2400, 12, 22 }, { 0, 0, 25 }, { 3100, 10, 55 } };
static const snd_note boot_retro[]   = { { 1568, 9, 20 }, { 2093, 10, 20 }, { 2637, 10, 20 }, { 3136, 11, 24 }, { 4186, 10, 60 } };
static const snd_note boot_cockpit[] = { { 2800, 8, 16 }, { 0, 0, 28 }, { 2800, 8, 16 }, { 0, 0, 28 }, { 3800, 9, 45 } };
static const snd_note boot_soft[]    = { { 2349, 6, 35 }, { 3136, 7, 55 } };

static const snd_boot_set SND_BOOT_SETS[] = {
    { "Fusion rise",    SND_P(boot_fusion) },
    { "Raven pulse",    SND_P(boot_raven) },
    { "Retro power-up", SND_P(boot_retro) },
    { "Cockpit ready",  SND_P(boot_cockpit) },
    { "Soft chime",     SND_P(boot_soft) },
};
#define SND_NBOOT ((int)(sizeof SND_BOOT_SETS / sizeof SND_BOOT_SETS[0]))
#define SND_BOOT_OFF 0
#define SND_BOOT_DEFAULT "Fusion rise"

static inline const char *snd_boot_name(int b) {
    if (b == SND_BOOT_OFF) return "Off";
    return b > 0 && b <= SND_NBOOT ? SND_BOOT_SETS[b - 1].name : NULL;
}

static inline int snd_boot_choice(const char *name) {
    for (int b = 0; name && b <= SND_NBOOT; b++)
        if (!strcmp(snd_boot_name(b), name)) return b;
    return SND_BOOT_OFF;
}

static inline const snd_pattern *snd_boot_pattern(int b) {
    return b > 0 && b <= SND_NBOOT ? &SND_BOOT_SETS[b - 1].p : NULL;
}

/* Original's clicks as DJI's buzzer.json has them: B_DI for move, select and
 * back, B_DIDI for connected. Played by us only when the volume is not 100 %. */
static const snd_note stock_click[] = { { 2730, 8, 50 } };
static const snd_note stock_done[] = { { 2730, 8, 50 }, { 0, 0, 30 }, { 2730, 8, 50 } };
static const snd_set SND_STOCK = { "Original", { SND_P(stock_click), SND_P(stock_click), SND_P(stock_click), SND_P(stock_done) } };

/* Volume in percent of the designed loudness. */
#define SND_VOL_MIN 10
#define SND_VOL_MAX 200
#define SND_VOL_DEFAULT 50      /* the shipped default (mod.json) */
#define SND_CHOICE_DEFAULT "Wood"

/* The duty that sounds `volume` % as loud as `duty`. A piezo's sound follows
 * the PWM's fundamental, whose amplitude is sin(pi * duty) (duty 0..1): it
 * peaks at 50 %, where the scale ends. Rests stay rests; a note never drops
 * to 0 (that would be a rest). */
static inline int snd_duty(int duty, int volume) {
    if (duty <= 0) return 0;
    if (volume < SND_VOL_MIN) volume = SND_VOL_MIN;
    if (volume > SND_VOL_MAX) volume = SND_VOL_MAX;
    if (volume == 100) return duty;
    double a = sin(M_PI * duty / 100.0) * volume / 100.0;
    if (a >= 1.0) return 50;
    int d = (int)lround(asin(a) / M_PI * 100.0);
    return d < 1 ? 1 : d > 50 ? 50 : d;
}

/* Choices: 0 = Original, 1..SND_NSETS = the sets, then Off. */
#define SND_ORIGINAL 0
#define SND_OFF (SND_NSETS + 1)

static inline const char *snd_choice_name(int c) {
    if (c == SND_ORIGINAL) return "Original";
    if (c == SND_OFF) return "Off";
    return c > 0 && c <= SND_NSETS ? SND_SETS[c - 1].name : NULL;
}

/* Unknown or missing values mean Original: stock is the safe default. */
static inline int snd_choice(const char *name) {
    for (int c = 0; name && c <= SND_OFF; c++)
        if (!strcmp(snd_choice_name(c), name)) return c;
    return SND_ORIGINAL;
}

/* The UI's WAV names (/system/etc/audio) that a set replaces. */
static const struct { const char *wav; int kind; } SND_WAVS[] = {
    { "15-MoveFocus.wav", SND_MOVE },
    { "3-Selector.wav", SND_MOVE },
    { "5-SwitchSelectedBox.wav", SND_MOVE },
    { "2-ButtonAndSelectBox.wav", SND_SELECT },
    { "6-EnterMenu.wav", SND_SELECT },
    { "17-SubMenu.wav", SND_SELECT },
    { "4-Back.wav", SND_BACK },
    { "7-ExitMenu.wav", SND_BACK },
    { "16-ParentMenu.wav", SND_BACK },
    { "13-Connected.wav", SND_DONE },
};

/* kind of a WAV name (with or without a directory), -1 = not ours */
static inline int snd_kind_of(const char *wav) {
    if (!wav) return -1;
    const char *base = strrchr(wav, '/');
    base = base ? base + 1 : wav;
    for (size_t i = 0; i < sizeof SND_WAVS / sizeof SND_WAVS[0]; i++)
        if (!strcmp(SND_WAVS[i].wav, base)) return SND_WAVS[i].kind;
    return -1;
}

enum snd_action { SND_PASS, SND_MUTE, SND_PLAY };

/* The set choice c plays (Original: DJI's patterns), NULL for Off. */
static inline const snd_set *snd_set_of(int c) {
    if (c == SND_ORIGINAL) return &SND_STOCK;
    return c > 0 && c <= SND_NSETS ? &SND_SETS[c - 1] : NULL;
}

/* What to do with buzzer_play(wav, count) under choice c and volume; *out
 * gets the pattern for SND_PLAY (to be played with snd_duty(…, volume)). */
static inline int snd_decide(int c, int volume, const char *wav, unsigned count, const snd_pattern **out) {
    int kind = snd_kind_of(wav);
    if (kind < 0 || count) return SND_PASS;
    if (c == SND_ORIGINAL && volume == 100) return SND_PASS;
    if (c == SND_OFF) return kind == SND_DONE ? SND_PASS : SND_MUTE;
    const snd_set *s = snd_set_of(c);
    if (!s) return SND_PASS;
    *out = &s->p[kind];
    return SND_PLAY;
}

/* The duty to play one of DJI's own notes with (one the UI's sound passed on
 * to DJI's player), -1 to keep it silent. Our own notes never come here:
 * they are scaled once, by play(). */
static inline int snd_note_duty(int c, int volume, int all, int duty) {
    if (!all) return duty;
    if (c == SND_OFF) return -1;
    return snd_duty(duty, volume);
}

#endif
