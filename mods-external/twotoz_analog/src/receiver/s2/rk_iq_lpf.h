/* SPDX-License-Identifier: AGPL-3.0-or-later
 * Pre-discriminator 5-tap symmetric complex IQ low-pass filter for Sparrow2 AP (Cortex-M7).
 *
 * Taps in Q7 (sum = 128, unity DC): h = [-7, 22, 98, 22, -7] / 128.
 * At 15.36 MS/s: flat passband to 3.6 MHz (~0 dB at 2 MHz, -0.8 dB at 3.58 MHz),
 * -10.1 dB at Nyquist (7.68 MHz), reducing wideband pre-discriminator IQ noise power by
 * ~1.86 dB with linear phase (zero group delay distortion). Runs in-place on packed IQ16
 * output slots (int16 I low, int16 Q high) seamlessly across chunk boundaries. */
#ifndef RK_IQ_LPF_H
#define RK_IQ_LPF_H
#include <stdint.h>

#define RK_IQ_LPF_H0  98
#define RK_IQ_LPF_H1  22
#define RK_IQ_LPF_H2 (-7)

struct rk_iq_lpf {
    uint32_t hist[4];   /* last 4 raw IQ16 samples before the current chunk */
    uint8_t  have;
};

static inline void rk_iq_lpf_reset(struct rk_iq_lpf *s)
{
    s->hist[0] = s->hist[1] = s->hist[2] = s->hist[3] = 0u;
    s->have = 0u;
}

static inline int16_t rk_iq_lpf_sat16(int32_t v)
{
    return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
}

static inline uint32_t rk_iq_lpf_sample(uint32_t xm2, uint32_t xm1, uint32_t x0,
                                        uint32_t xp1, uint32_t xp2)
{
    const int32_t i0 = (int16_t)x0, q0 = (int16_t)(x0 >> 16);
    const int32_t i1 = (int16_t)xm1 + (int16_t)xp1;
    const int32_t q1 = (int16_t)(xm1 >> 16) + (int16_t)(xp1 >> 16);
    const int32_t i2 = (int16_t)xm2 + (int16_t)xp2;
    const int32_t q2 = (int16_t)(xm2 >> 16) + (int16_t)(xp2 >> 16);
    const int32_t yi = (RK_IQ_LPF_H0 * i0 + RK_IQ_LPF_H1 * i1 + RK_IQ_LPF_H2 * i2 + 64) >> 7;
    const int32_t yq = (RK_IQ_LPF_H0 * q0 + RK_IQ_LPF_H1 * q1 + RK_IQ_LPF_H2 * q2 + 64) >> 7;
    return (uint32_t)(uint16_t)rk_iq_lpf_sat16(yi) | ((uint32_t)(uint16_t)rk_iq_lpf_sat16(yq) << 16);
}

/* Filter `count` packed IQ16 samples in place with a 2-sample group delay, preserving exact
 * continuity across chunk boundaries without allocating a second buffer. */
static inline void rk_iq_lpf_apply(struct rk_iq_lpf *s, uint32_t *buf, uint32_t count)
{
    if (!count) return;
    if (!s->have) {
        s->hist[0] = s->hist[1] = s->hist[2] = s->hist[3] = buf[0];
        s->have = 1u;
    }
    uint32_t w0 = s->hist[0], w1 = s->hist[1], w2 = s->hist[2], w3 = s->hist[3];
    for (uint32_t k = 0; k < count; ++k) {
        const uint32_t x = buf[k];
        buf[k] = rk_iq_lpf_sample(w0, w1, w2, w3, x);
        w0 = w1;
        w1 = w2;
        w2 = w3;
        w3 = x;
    }
    s->hist[0] = w0;
    s->hist[1] = w1;
    s->hist[2] = w2;
    s->hist[3] = w3;
}

#endif /* RK_IQ_LPF_H */
