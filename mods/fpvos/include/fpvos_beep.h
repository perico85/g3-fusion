/*
 * fpvos_beep.h — the tones of a session on the goggles' buzzer: how each sounds, and when the aircraft's battery gives one.
 *
 * On/off times and the battery's rules are those of fpvOS (gehee/kestrel-gnd), by behaviour; from the N3 fork. Pure: no I/O.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef FPVOS_BEEP_H
#define FPVOS_BEEP_H

#include <stdint.h>
#include <string.h>

#include "ar8030_osd.h"

enum { FPVOS_TONE_NONE, FPVOS_TONE_REC_START, FPVOS_TONE_REC_STOP, FPVOS_TONE_REC_FAIL, FPVOS_TONE_PAIRED, FPVOS_TONE_LOW_BATT, FPVOS_TONE_CRIT_BATT,
       FPVOS_TONES };

typedef struct { uint16_t hz, duty, ms; } fpvos_note; /* duty, in percent, is the loudness; 0: a pause */

#define FPVOS_BEEP_ON(t)  { 2730, 7, (t) } /* where the buzzer is loud; DJI's own click has 8 % */
#define FPVOS_BEEP_OFF(t) { 0, 0, (t) }
#define FPVOS_BEEP_THREE  { FPVOS_BEEP_ON(200), FPVOS_BEEP_OFF(100), FPVOS_BEEP_ON(200), FPVOS_BEEP_OFF(100), FPVOS_BEEP_ON(200) }

/* The notes of `tone`, up to one of 0 ms */
static inline const fpvos_note *fpvos_tone_notes(int tone) {
    static const fpvos_note notes[FPVOS_TONES][6] = {
        [FPVOS_TONE_REC_START] = { FPVOS_BEEP_ON(150) },
        [FPVOS_TONE_REC_STOP] = { FPVOS_BEEP_ON(150), FPVOS_BEEP_OFF(120), FPVOS_BEEP_ON(150) },
        [FPVOS_TONE_REC_FAIL] = FPVOS_BEEP_THREE,
        [FPVOS_TONE_PAIRED] = { FPVOS_BEEP_ON(1500) },
        [FPVOS_TONE_LOW_BATT] = { FPVOS_BEEP_ON(200) },
        [FPVOS_TONE_CRIT_BATT] = FPVOS_BEEP_THREE,
    };
    return notes[tone > FPVOS_TONE_NONE && tone < FPVOS_TONES ? tone : FPVOS_TONE_NONE];
}

/* What the flight controller's OSD says of the battery: 0 nothing, 1 low, 2 critical. By Betaflight's words, or the voltage blinking */
static inline int fpvos_osd_batt(const ar8030_osd_screen *s) {
    int is = 0;
    for (int r = 0; r < AR8030_OSD_ROWS; r++) {
        char line[AR8030_OSD_COLS + 1] = { 0 };
        for (int c = 0; c < AR8030_OSD_COLS; c++) {
            const uint8_t ch = s->cell[r][c], attr = s->attr[r][c];
            line[c] = ch >= 32u && ch <= 126u ? (char)ch : ' ';
            if (ch != 0x06u || !(attr & 0x40u)) continue; /* the volts' sign, blinking */
            const int w = (attr & 3u) == 3u ? 2 : 1;
            if (w > is) is = w;
        }
        if (strstr(line, "LAND NOW")) is = 2;
        else if (is < 1 && strstr(line, "LOW BATTERY")) is = 1;
    }
    return is;
}

#define FPVOS_BATT_REARM_US 10000000u /* it sounds again only after it has been gone this long: the warnings blink */
typedef struct { int level; uint64_t seen_us; } fpvos_batt_tone;

/* `is`: fpvos_osd_batt() now. The tone if it got worse, else none */
static inline int fpvos_batt_step(fpvos_batt_tone *b, int is, uint64_t now) {
    if (is && is >= b->level) {
        const int worse = is > b->level;
        b->level = is;
        b->seen_us = now;
        return !worse ? FPVOS_TONE_NONE : is == 2 ? FPVOS_TONE_CRIT_BATT : FPVOS_TONE_LOW_BATT;
    }
    if (b->level && now - b->seen_us >= FPVOS_BATT_REARM_US) {
        b->level = is;
        b->seen_us = now;
    }
    return FPVOS_TONE_NONE;
}

#endif /* FPVOS_BEEP_H */
