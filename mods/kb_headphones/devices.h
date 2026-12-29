/*
 * The saved headphones: one line each, "address<TAB>key type<TAB>key<TAB>name", the selected one first.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef DEVICES_H
#define DEVICES_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define DEV_MAX 8
#define DEV_NAME 64
#define DEV_UNNAMED "Unnamed headphones"
typedef struct { uint8_t addr[6]; uint8_t key_type, key[16]; char name[DEV_NAME]; } device;   /* addr as on the air: last byte first */

/* A name comes from a stranger's radio: no control characters, never empty, cut between UTF-8 characters */
static inline void dev_name(char out[DEV_NAME], const char *in, size_t len)
{
    size_t n = 0;
    for (size_t i = 0; i < len && in[i] && n < DEV_NAME - 1; i++)
        if (i + 2 < len && !memcmp(in + i, "\xe2\x80", 2) && memchr("\x93\x94\x98\x99", in[i + 2], 4)) {     /* the goggles' font has no typographic - and ' */
            out[n++] = (unsigned char)in[i + 2] < 0x98 ? '-' : '\'';
            i += 2;
        } else out[n++] = (unsigned char)in[i] < 0x20 || in[i] == 0x7f ? ' ' : in[i];
    if (n == DEV_NAME - 1) {
        while (n && ((unsigned char)out[n - 1] & 0xc0) == 0x80) n--;
        if (n && ((unsigned char)out[n - 1] & 0x80)) n--;
    }
    out[n] = 0;
    if (!n) snprintf(out, DEV_NAME, DEV_UNNAMED);
}

/* The name in what a device says about itself (EIR: length, type, data): 1 when there is one. The complete one wins. */
static inline int dev_eir_name(char out[DEV_NAME], const uint8_t *eir, int n)
{
    int got = 0;
    for (int i = 0; i + 1 < n && eir[i] && i + 1 + eir[i] <= n; i += 1 + eir[i])
        if (eir[i] > 1 && (eir[i + 1] == 9 || (eir[i + 1] == 8 && !got))) {
            dev_name(out, (const char *)eir + i + 2, eir[i] - 1u);
            got = 1;
        }
    return got && strcmp(out, DEV_UNNAMED) != 0;
}

static inline int dev_parse(const char *text, device *d, int max)
{
    int n = 0;
    while (*text && n < max) {
        const char *end = strchr(text, '\n');
        const size_t len = end ? (size_t)(end - text) : strlen(text);
        char line[256], hex[33] = "";
        unsigned type;
        int at = 0;
        if (len < sizeof line) {
            memcpy(line, text, len);
            line[len] = 0;
            device *v = &d[n];
            uint8_t *a = v->addr;
            int ok = sscanf(line, "%2hhx:%2hhx:%2hhx:%2hhx:%2hhx:%2hhx\t%u\t%32[0-9a-f]\t%n", a + 5, a + 4, a + 3, a + 2, a + 1, a,
                            &type, hex, &at) == 8 && at && type < 256 && strlen(hex) == 32;
            for (int i = 0; ok && i < 16; i++) sscanf(hex + 2 * i, "%2hhx", &v->key[i]);
            if (ok) { v->key_type = (uint8_t)type; dev_name(v->name, line + at, strlen(line + at)); n++; }
        }
        text += len + (end != NULL);
    }
    return n;
}

static inline int dev_format(const device *d, int n, char *out, size_t size)
{
    size_t at = 0;
    for (int k = 0; k < n; k++) {
        const uint8_t *a = d[k].addr;
        char hex[33];
        for (int i = 0; i < 16; i++) snprintf(hex + 2 * i, 3, "%02x", d[k].key[i]);
        const int w = snprintf(out + at, size - at, "%02x:%02x:%02x:%02x:%02x:%02x\t%u\t%s\t%s\n", a[5], a[4], a[3], a[2], a[1], a[0],
                               d[k].key_type, hex, d[k].name);
        if (w < 0 || (size_t)w >= size - at) return -1;
        at += (size_t)w;
    }
    return (int)at;
}

/* 1 when an AVDTP capability answer names the service category */
static inline int caps_have(const uint8_t *caps, int n, int category)
{
    for (int i = 0; i + 1 < n; i += 2 + caps[i + 1]) if (caps[i] == category) return 1;
    return 0;
}

/* The SBC block of an AVDTP capability answer: its highest bitpool, 0 when there is none */
static inline int sbc_bitpool(const uint8_t *caps, int n)
{
    for (int i = 0; i + 1 < n; i += 2 + caps[i + 1])
        if (caps[i] == 7 && caps[i + 1] >= 6 && i + 8 <= n && caps[i + 2] == 0 && caps[i + 3] == 0)
            return (caps[i + 4] & 0x22) == 0x22 && (caps[i + 5] & 0x15) == 0x15 ? caps[i + 7] : 0;
    return 0;
}
#endif
