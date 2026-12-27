/* Host test driver for mods/themes/palettes.h. SPDX-License-Identifier: AGPL-3.0-or-later */
#include <stdio.h>
#include <string.h>

#include "../palettes.h"

int main(void) {
    char line[256];
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\n")] = 0;
        char *tab = strchr(line, '\t');
        char *a = NULL, *b = NULL;
        if (tab) {
            *tab = 0;
            a = tab + 1;
            char *tab2 = strchr(a, '\t');
            if (tab2) { *tab2 = 0; b = tab2 + 1; }
        }
        if (!strcmp(line, "presets")) {
            for (int i = 0; i < THM_PRESET_COUNT; i++)
                printf("%s\t%d\n", THM_PRESETS[i].name, THM_PRESETS[i].is_stock);
        } else if (!strcmp(line, "shapes")) {
            for (int i = 0; i < THM_SHAPE_COUNT; i++)
                printf("%s\n", THM_SHAPES[i]);
        } else if (!strcmp(line, "build") && a && b) {
            tg_style_file f;
            int w = thm_build_file(thm_find(a), thm_shape_find(b), &f);
            if (!w) {
                printf("stock\n");
            } else {
                printf("file\t%u\t%u\t%zu\t%u\t%u", f.head.magic, f.head.version, sizeof f, f.style.flags, f.style.square);
                for (int r = 0; r < TG_PAL_COUNT; r++) printf("\t%08x", f.head.palette.color[r]);
                printf("\n");
            }
        }
        printf("--\n");
    }
    return 0;
}
