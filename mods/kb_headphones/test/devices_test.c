/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include <assert.h>
#include "../devices.h"

int main(void)
{
    device d[DEV_MAX] = { { { 6, 5, 4, 3, 2, 1 }, 7, { 0xab, 1 }, "" } }, r[DEV_MAX] = { 0 };
    char text[1024];
    dev_name(d[0].name, "My\tPods\n", 8);
    assert(!strcmp(d[0].name, "My Pods "));
    d[1] = d[0];
    d[1].addr[0] = 9;
    assert(dev_format(d, 2, text, sizeof text) > 0 && !strncmp(text, "01:02:03:04:05:06\t7\tab01", 24));
    assert(dev_parse(text, r, DEV_MAX) == 2 && !memcmp(d, r, sizeof *d) && r[1].addr[0] == 9);
    assert(dev_parse(text, r, 1) == 1);
    assert(dev_format(d, 2, text, 40) == -1);
    assert(dev_parse("junk\n01:02:03:04:05:06\t7\tabcd\tshort key\n\n", r, DEV_MAX) == 0);

    char longest[100], out[DEV_NAME];
    memset(longest, 'a', sizeof longest);
    memcpy(longest + 62, "\xe2\x82\xac", 3);          /* a character across the cut goes whole */
    dev_name(out, longest, sizeof longest);
    assert(strlen(out) == 62);
    dev_name(out, "Kim\xe2\x80\x99s \xe2\x80\x93 X", 13);
    assert(!strcmp(out, "Kim's - X"));
    dev_name(out, "", 0);
    assert(out[0]);

    const uint8_t eir[] = { 2, 1, 6, 3, 8, 'A', 'b', 5, 9, 'A', 'b', 'c', 'd', 3, 8, 'x', 'y', 0, 9 };
    assert(dev_eir_name(out, eir, sizeof eir) && !strcmp(out, "Abcd"));
    assert(dev_eir_name(out, eir, 9) && !strcmp(out, "Ab"));                  /* the complete name is cut off */
    assert(!dev_eir_name(out, eir, 5) && !dev_eir_name(out, eir, 0));
    assert(!dev_eir_name(out, (const uint8_t[]){ 1, 9, 255, 9 }, 4));

    const uint8_t pods[] = { 1, 0, 7, 6, 0, 0, 0x3f, 0xff, 2, 0x35, 8, 0 }, aac[] = { 1, 0, 7, 8, 0, 2, 0x80, 1, 4, 0, 0, 0 };
    assert(sbc_bitpool(pods, sizeof pods) == 0x35);
    assert(sbc_bitpool(pods, 8) == 0);                /* cut short */
    assert(sbc_bitpool(aac, sizeof aac) == 0);
    assert(caps_have(pods, sizeof pods, 8) && !caps_have(pods, 11, 8) && !caps_have(aac, sizeof aac, 8));
    return 0;
}
