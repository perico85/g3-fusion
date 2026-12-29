/*
 * fpvos_again.h — a burst that could not be read: have the air unit send it again.
 *
 * Its radio sends a block again until a reply comes that it can read. The replies go out by the clock, and are ordered up to 2 ms ahead,
 * before the burst is over. So the one that belongs to such a burst is spoilt while it is on the air, just before its header.
 * What the air unit then sends is not that burst again, but the second half of the one before it and its first half (measured in flight
 * 2026-12-25: of 40 bursts that were copies only, all 40). So a second half comes again if the reply to the burst after it is spoilt, and
 * there is time to know of it. Before that was known, 6 of 7 single first halves came back and 2 of 8 second ones.
 * What came right and comes again is thrown away by its number (fpvos_rx.c).
 * For a first half that is often too late: one that cannot be read takes all the passes there are, and at 40 MHz, with the samples kept first,
 * its correction only begins as the header goes out. In the flights up to 2026-12-28 1 of 9 came again there where the whole burst was damaged, 10 of 42
 * at 20 MHz. So the bridge asks at the first pair that fails, and once the header is out the rest of the reply is blanked: its data is one
 * code word of rate 1/2 over 12 symbols, and with 7 of them gone nobody can read it. That the air unit takes such a reply for a missing one
 * is not shown yet.
 *
 * Pure logic with no I/O, shared with the host test.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef FPVOS_AGAIN_H
#define FPVOS_AGAIN_H

#include <stdint.h>

/* us after the burst's begin, at 5 to 20 MHz; at 40 the reply and with it all of this is 1,311 us sooner (fpvos_width_shift), which the
 * caller adds. The reply is on the air from 3,285 on, its header from 3,560; by 2,600 the L1C has taken it */
#define FPVOS_AGAIN_FROM    2600
#define FPVOS_AGAIN_TO      3500
#define FPVOS_AGAIN_SYM0    3560    /* the header's first symbol; two of the header, then the data's */
#define FPVOS_AGAIN_SYM_NS  97143   /* 544 samples at 5.6 MS/s */
#define FPVOS_AGAIN_SYMS    14u
#define FPVOS_AGAIN_LAST    7u      /* the last symbol to begin at: 7 of the data's 12 are left */
#define FPVOS_AGAIN_MOST    8u      /* in a row, 45 ms: without any reply the air unit gives the link up after 1 s */

typedef struct {
    uint32_t bad[2], at[2];         /* the reply to the burst at `at` is still to be spoilt: for its own first half; for the second half of the one before */
    uint32_t row, times;            /* so many in a row; ever */
    uint32_t have, last;            /* the reply to the burst at `last` was spoilt last */
} fpvos_again;

/* `half` of the burst at `at` could not be read; the next burst is at `next` */
static inline void fpvos_again_bad(fpvos_again *a, uint32_t half, uint32_t at, uint32_t next) {
    a->bad[half & 1u] = 1u;
    a->at[half & 1u] = half & 1u ? next : at;
}
static inline void fpvos_again_good(fpvos_again *a) { a->row = a->have = 0u; }
static inline void fpvos_again_none(fpvos_again *a) { a->bad[0] = a->bad[1] = a->row = a->have = 0u; }

/* `us` since the burst at at[i] began. 0: nothing to do; else spoil the reply that is on its way, now: from its symbol n - 1 on */
static inline uint32_t fpvos_again_due(fpvos_again *a, uint32_t i, int32_t us, uint32_t playing) {
    if (!a->bad[i] || us < FPVOS_AGAIN_FROM) return 0u;
    if (us <= FPVOS_AGAIN_TO && !playing) return 0u;
    a->bad[i] = 0u;
    if (a->have && a->last == a->at[i]) return 0u; /* it has been, for the other half */
    uint32_t sym = 0u;
    if (us > FPVOS_AGAIN_TO) { /* the next one that is as far off as the header is at the window's end */
        const int32_t late = us - FPVOS_AGAIN_TO;
        if (!playing || late > (int32_t)(FPVOS_AGAIN_LAST * FPVOS_AGAIN_SYM_NS / 1000u)) return 0u;
        sym = ((uint32_t)late * 1000u + FPVOS_AGAIN_SYM_NS - 1u) / FPVOS_AGAIN_SYM_NS;
        if (sym > FPVOS_AGAIN_LAST) return 0u;
    }
    if (a->bad[i ^ 1u] && a->at[i ^ 1u] == a->at[i]) a->bad[i ^ 1u] = 0u; /* it is for both */
    if (a->row >= FPVOS_AGAIN_MOST) return 0u;
    a->have = 1u;
    a->last = a->at[i];
    a->row++;
    a->times++;
    return 1u + sym;
}

#endif /* FPVOS_AGAIN_H */
