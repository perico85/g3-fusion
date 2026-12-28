// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * gen_waiting.c — host tool for gen_waiting.sh: renders the G3 Fusion Remote
 * Display waiting screen (same 5x7 font as fbtext.c) as one raw 1920x1080 BGRA
 * frame on stdout. Argument: 1 = with the "press Back" hint.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

int fbtext_width(const char *s, int scale);
void fbtext_draw(uint8_t *slot, int fw, int fh, int x, int y, int scale, const char *s, uint32_t bgra);

static void fill_rect(uint32_t *px, int w, int h, int x0, int y0, int rw, int rh, uint32_t col) {
    for (int y = y0; y < y0 + rh; y++) {
        if (y < 0 || y >= h) continue;
        for (int x = x0; x < x0 + rw; x++) {
            if (x < 0 || x >= w) continue;
            px[(size_t)y * (size_t)w + (size_t)x] = col;
        }
    }
}

static void draw_centered(uint8_t *s, int w, int h, int y, int scale, const char *txt, uint32_t col) {
    if (!txt || !txt[0]) return;
    int tw = fbtext_width(txt, scale);
    fbtext_draw(s, w, h, (w - tw) / 2, y, scale, txt, col);
}

int main(int argc, char **argv) {
    const int w = 1920, h = 1080;
    int back = argc > 1 && atoi(argv[1]);

    /* Little-endian BGRA packed as 0xAARRGGBB -> bytes [B, G, R, A] for ffmpeg -pix_fmt bgra */
    const uint32_t C_BLACK  = 0xff000000u;
    const uint32_t C_CARD   = 0xff081115u;
    const uint32_t C_BORDER = 0xff1c363eu;
    const uint32_t C_CYAN   = 0xff4be3d2u;
    const uint32_t C_AMBER  = 0xfff5b855u;
    const uint32_t C_WHITE  = 0xfff2fafcu;
    const uint32_t C_SILVER = 0xffb8ccd1u;

    uint32_t *px = calloc((size_t)w * (size_t)h, 4);
    if (!px) return 1;
    for (size_t i = 0; i < (size_t)w * (size_t)h; i++) px[i] = C_BLACK;

    /* Sleek OLED-safe centered cockpit card */
    const int cx0 = 180, cy0 = 240, cw = w - 360, ch = 600;
    fill_rect(px, w, h, cx0 - 2, cy0 - 2, cw + 4, ch + 4, C_BORDER);
    fill_rect(px, w, h, cx0, cy0, cw, ch, C_CARD);

    /* Dual-tone top signature bar (left electric cyan, right warm amber) */
    fill_rect(px, w, h, cx0, cy0, (cw * 2) / 3, 8, C_CYAN);
    fill_rect(px, w, h, cx0 + (cw * 2) / 3, cy0, cw - (cw * 2) / 3, 8, C_AMBER);

    uint8_t *s = (uint8_t *)px;

    /* Eyebrow + Title + Connection instructions (only glyphs present in fbtext.c) */
    draw_centered(s, w, h, cy0 + 62, 5, "G3 FUSION", C_CYAN);
    draw_centered(s, w, h, cy0 + 132, 9, "REMOTE DISPLAY", C_WHITE);

    /* Thin horizontal divider */
    fill_rect(px, w, h, cx0 + 120, cy0 + 236, cw - 240, 2, C_BORDER);

    draw_centered(s, w, h, cy0 + 280, 5, "WI-FI 5GHZ (:4175)  /  USB-C DIRECT", C_CYAN);
    draw_centered(s, w, h, cy0 + 362, 4, "ANDROID: G3 FUSION CAST  -  PC: G3 FUSION DESKTOP", C_SILVER);
    draw_centered(s, w, h, cy0 + 426, 3, "G3FUSION.PEDRITAPPS.COM", C_SILVER);

    if (back) {
        draw_centered(s, w, h, cy0 + 506, 4, "PRESS BACK TO EXIT", C_AMBER);
    }

    fwrite(px, 4, (size_t)w * (size_t)h, stdout);
    free(px);
    return 0;
}
