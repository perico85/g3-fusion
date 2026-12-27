/*
 * palettes — 14 curated OLED UI color themes and widget styles for tg_ui.
 * Header-only so host tests can inspect every color, contrast ratio and
 * serialized tg_style_file. SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef THEMES_PALETTES_H
#define THEMES_PALETTES_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "tg_palette.h"

#define THM_DEFAULT_THEME "Fusion Emerald"
#define THM_DEFAULT_SHAPE "Theme default"
#define THM_STOCK_NAME    "Tinkerglass"

enum thm_shape {
    THM_SHAPE_DEFAULT = 0,
    THM_SHAPE_ROUNDED = 1,
    THM_SHAPE_SHARP   = 2,
    THM_SHAPE_BEVEL   = 3,
    THM_SHAPE_COUNT
};

static const char *const THM_SHAPES[THM_SHAPE_COUNT] = {
    "Theme default",
    "Rounded",
    "Sharp",
    "Retro bevel",
};

typedef struct {
    const char *name;
    int is_stock;       /* 1 = remove palette file to restore built-in tinkerglass palette */
    tg_palette palette;
    tg_style style;
} thm_preset;

static const thm_preset THM_PRESETS[] = {
    {
        .name = "Fusion Emerald",
        .is_stock = 0,
        .palette = { .color = {
            [TG_PAL_BG_BOTTOM]  = 0xff04090au,
            [TG_PAL_LINE]       = 0x3480f0d8u,
            [TG_PAL_TEXT]       = 0xffeaf6f4u,
            [TG_PAL_MUTED]      = 0xff8db3b0u,
            [TG_PAL_ACCENT]     = 0xff2be6b3u,
            [TG_PAL_ACCENT_INK] = 0xff041c17u,
            [TG_PAL_MARK_END]   = 0xff38bdf8u,
            [TG_PAL_OFF]        = 0xff2d4547u,
            [TG_PAL_CARD]       = 0xff0a1518u,
            [TG_PAL_CARD_EDGE]  = 0xff1c4642u,
            [TG_PAL_RAIL]       = 0xff071012u,
            [TG_PAL_RAIL_ROW]   = 0xff0f2023u,
            [TG_PAL_TILE]       = 0xff102327u,
            [TG_PAL_SELECTION]  = 0xff163438u,
            [TG_PAL_CHIP]       = 0xff152e31u,
            [TG_PAL_DEEP]       = 0xff0c332du,
        } },
        .style = { .flags = 0, .square = 15 },
    },
    {
        .name = "Material You",
        .is_stock = 0,
        .palette = { .color = {
            [TG_PAL_BG_BOTTOM]  = 0xff111318u,
            [TG_PAL_LINE]       = 0x36c4c7d6u,
            [TG_PAL_TEXT]       = 0xffe8ecf4u,
            [TG_PAL_MUTED]      = 0xffa8b0c2u,
            [TG_PAL_ACCENT]     = 0xffa8c7fau,
            [TG_PAL_ACCENT_INK] = 0xff062e6fu,
            [TG_PAL_MARK_END]   = 0xffd0bcffu,
            [TG_PAL_OFF]        = 0xff3b404du,
            [TG_PAL_CARD]       = 0xff1b1f27u,
            [TG_PAL_CARD_EDGE]  = 0xff383f4fu,
            [TG_PAL_RAIL]       = 0xff151820u,
            [TG_PAL_RAIL_ROW]   = 0xff222733u,
            [TG_PAL_TILE]       = 0xff262c38u,
            [TG_PAL_SELECTION]  = 0xff2c3a54u,
            [TG_PAL_CHIP]       = 0xff293040u,
            [TG_PAL_DEEP]       = 0xff21304au,
        } },
        .style = { .flags = 0, .square = 0 },
    },
    {
        .name = "Antigravity",
        .is_stock = 0,
        .palette = { .color = {
            [TG_PAL_BG_BOTTOM]  = 0xff060913u,
            [TG_PAL_LINE]       = 0x3888b8ffu,
            [TG_PAL_TEXT]       = 0xfff0f5ffu,
            [TG_PAL_MUTED]      = 0xff9aa9ccu,
            [TG_PAL_ACCENT]     = 0xff66b2ffu,
            [TG_PAL_ACCENT_INK] = 0xff051833u,
            [TG_PAL_MARK_END]   = 0xffa78bfau,
            [TG_PAL_OFF]        = 0xff2f3a59u,
            [TG_PAL_CARD]       = 0xff0e1426u,
            [TG_PAL_CARD_EDGE]  = 0xff283b66u,
            [TG_PAL_RAIL]       = 0xff090e1cu,
            [TG_PAL_RAIL_ROW]   = 0xff141d36u,
            [TG_PAL_TILE]       = 0xff172240u,
            [TG_PAL_SELECTION]  = 0xff20315eu,
            [TG_PAL_CHIP]       = 0xff1c294du,
            [TG_PAL_DEEP]       = 0xff1b224du,
        } },
        .style = {
            .flags      = 0,
            .square     = 15,
            .title_from = 0xff121d42u,
            .title_to   = 0xff22184au,
            .title_text = 0xffdbeafeu,
        },
    },
    {
        .name = "macOS Sequoia",
        .is_stock = 0,
        .palette = { .color = {
            [TG_PAL_BG_BOTTOM]  = 0xff141518u,
            [TG_PAL_LINE]       = 0x30ffffffu,
            [TG_PAL_TEXT]       = 0xfff5f5f7u,
            [TG_PAL_MUTED]      = 0xffa6abb8u,
            [TG_PAL_ACCENT]     = 0xff409cffu,
            [TG_PAL_ACCENT_INK] = 0xff05182eu,
            [TG_PAL_MARK_END]   = 0xff64d2ffu,
            [TG_PAL_OFF]        = 0xff3c3f4au,
            [TG_PAL_CARD]       = 0xff1f2127u,
            [TG_PAL_CARD_EDGE]  = 0xff3d414du,
            [TG_PAL_RAIL]       = 0xff191b20u,
            [TG_PAL_RAIL_ROW]   = 0xff262930u,
            [TG_PAL_TILE]       = 0xff2a2d36u,
            [TG_PAL_SELECTION]  = 0xff213c5cu,
            [TG_PAL_CHIP]       = 0xff2e323du,
            [TG_PAL_DEEP]       = 0xff1a304au,
        } },
        .style = { .flags = 0, .square = 0 },
    },
    {
        .name = "PlayStation PS5",
        .is_stock = 0,
        .palette = { .color = {
            [TG_PAL_BG_BOTTOM]  = 0xff050a1cu,
            [TG_PAL_LINE]       = 0x3e6cb4ffu,
            [TG_PAL_TEXT]       = 0xfff2f6ffu,
            [TG_PAL_MUTED]      = 0xff99aedbu,
            [TG_PAL_ACCENT]     = 0xff4ca6ffu,
            [TG_PAL_ACCENT_INK] = 0xff04152eu,
            [TG_PAL_MARK_END]   = 0xff80d0ffu,
            [TG_PAL_OFF]        = 0xff253a66u,
            [TG_PAL_CARD]       = 0xff0c1736u,
            [TG_PAL_CARD_EDGE]  = 0xff1f4a99u,
            [TG_PAL_RAIL]       = 0xff081028u,
            [TG_PAL_RAIL_ROW]   = 0xff12224du,
            [TG_PAL_TILE]       = 0xff142859u,
            [TG_PAL_SELECTION]  = 0xff1b3c85u,
            [TG_PAL_CHIP]       = 0xff18316bu,
            [TG_PAL_DEEP]       = 0xff0f2b6bu,
        } },
        .style = {
            .flags      = 0,
            .square     = 25,
            .title_from = 0xff0b1e54u,
            .title_to   = 0xff153a8au,
            .title_text = 0xffffffffu,
        },
    },
    {
        .name = "VisionOS Glass",
        .is_stock = 0,
        .palette = { .color = {
            [TG_PAL_BG_BOTTOM]  = 0xff101216u,
            [TG_PAL_LINE]       = 0x40ffffffu,
            [TG_PAL_TEXT]       = 0xfff6f8fcu,
            [TG_PAL_MUTED]      = 0xffa5aebfu,
            [TG_PAL_ACCENT]     = 0xffeef3ffu,
            [TG_PAL_ACCENT_INK] = 0xff0e1218u,
            [TG_PAL_MARK_END]   = 0xffb8c7e0u,
            [TG_PAL_OFF]        = 0xff3b404cu,
            [TG_PAL_CARD]       = 0xff1b1e25u,
            [TG_PAL_CARD_EDGE]  = 0xff495264u,
            [TG_PAL_RAIL]       = 0xff15181eu,
            [TG_PAL_RAIL_ROW]   = 0xff242833u,
            [TG_PAL_TILE]       = 0xff282d38u,
            [TG_PAL_SELECTION]  = 0xff353c4cu,
            [TG_PAL_CHIP]       = 0xff2c313du,
            [TG_PAL_DEEP]       = 0xff252a36u,
        } },
        .style = { .flags = 0, .square = 0 },
    },
    {
        .name = "Steam Deck",
        .is_stock = 0,
        .palette = { .color = {
            [TG_PAL_BG_BOTTOM]  = 0xff0d1219u,
            [TG_PAL_LINE]       = 0x366ebeffu,
            [TG_PAL_TEXT]       = 0xffedf4fcu,
            [TG_PAL_MUTED]      = 0xff95aac2u,
            [TG_PAL_ACCENT]     = 0xff4db8ffu,
            [TG_PAL_ACCENT_INK] = 0xff051a2eu,
            [TG_PAL_MARK_END]   = 0xff2ce0c8u,
            [TG_PAL_OFF]        = 0xff304154u,
            [TG_PAL_CARD]       = 0xff17202cu,
            [TG_PAL_CARD_EDGE]  = 0xff2c4561u,
            [TG_PAL_RAIL]       = 0xff111822u,
            [TG_PAL_RAIL_ROW]   = 0xff1e2b3bu,
            [TG_PAL_TILE]       = 0xff223142u,
            [TG_PAL_SELECTION]  = 0xff244260u,
            [TG_PAL_CHIP]       = 0xff26374au,
            [TG_PAL_DEEP]       = 0xff183552u,
        } },
        .style = { .flags = 0, .square = 30 },
    },
    {
        .name = "Raven Crimson",
        .is_stock = 0,
        .palette = { .color = {
            [TG_PAL_BG_BOTTOM]  = 0xff090507u,
            [TG_PAL_LINE]       = 0x36ff7078u,
            [TG_PAL_TEXT]       = 0xfff7eceeu,
            [TG_PAL_MUTED]      = 0xffb89298u,
            [TG_PAL_ACCENT]     = 0xffff4d5au,
            [TG_PAL_ACCENT_INK] = 0xff1a0406u,
            [TG_PAL_MARK_END]   = 0xffff8a3du,
            [TG_PAL_OFF]        = 0xff4a3035u,
            [TG_PAL_CARD]       = 0xff140b0eu,
            [TG_PAL_CARD_EDGE]  = 0xff4c1e26u,
            [TG_PAL_RAIL]       = 0xff0f080au,
            [TG_PAL_RAIL_ROW]   = 0xff1f1014u,
            [TG_PAL_TILE]       = 0xff221116u,
            [TG_PAL_SELECTION]  = 0xff34171eu,
            [TG_PAL_CHIP]       = 0xff2c161bu,
            [TG_PAL_DEEP]       = 0xff3b1219u,
        } },
        .style = { .flags = 0, .square = 35 },
    },
    {
        .name = "Cyberpunk Neon",
        .is_stock = 0,
        .palette = { .color = {
            [TG_PAL_BG_BOTTOM]  = 0xff070512u,
            [TG_PAL_LINE]       = 0x3cff5ad2u,
            [TG_PAL_TEXT]       = 0xfff3ecffu,
            [TG_PAL_MUTED]      = 0xffa796c9u,
            [TG_PAL_ACCENT]     = 0xff22f3ffu,
            [TG_PAL_ACCENT_INK] = 0xff061924u,
            [TG_PAL_MARK_END]   = 0xffff3ea5u,
            [TG_PAL_OFF]        = 0xff3b2f57u,
            [TG_PAL_CARD]       = 0xff110c24u,
            [TG_PAL_CARD_EDGE]  = 0xff4a2370u,
            [TG_PAL_RAIL]       = 0xff0c081bu,
            [TG_PAL_RAIL_ROW]   = 0xff191233u,
            [TG_PAL_TILE]       = 0xff1d143bu,
            [TG_PAL_SELECTION]  = 0xff2c1c54u,
            [TG_PAL_CHIP]       = 0xff261948u,
            [TG_PAL_DEEP]       = 0xff31144cu,
        } },
        .style = {
            .flags = 0,
            .square = 60,
            .title_from = 0xff261248u,
            .title_to   = 0xff102c46u,
            .title_text = 0xff22f3ffu,
        },
    },
    {
        .name = "Tactical Amber",
        .is_stock = 0,
        .palette = { .color = {
            [TG_PAL_BG_BOTTOM]  = 0xff090703u,
            [TG_PAL_LINE]       = 0x38ffba42u,
            [TG_PAL_TEXT]       = 0xfff9f1dfu,
            [TG_PAL_MUTED]      = 0xffbda882u,
            [TG_PAL_ACCENT]     = 0xffffb020u,
            [TG_PAL_ACCENT_INK] = 0xff1e1302u,
            [TG_PAL_MARK_END]   = 0xffff7b00u,
            [TG_PAL_OFF]        = 0xff493b23u,
            [TG_PAL_CARD]       = 0xff141008u,
            [TG_PAL_CARD_EDGE]  = 0xff4a3717u,
            [TG_PAL_RAIL]       = 0xff0e0b05u,
            [TG_PAL_RAIL_ROW]   = 0xff1d170bu,
            [TG_PAL_TILE]       = 0xff211a0du,
            [TG_PAL_SELECTION]  = 0xff322712u,
            [TG_PAL_CHIP]       = 0xff2a2110u,
            [TG_PAL_DEEP]       = 0xff382709u,
        } },
        .style = { .flags = 0, .square = 50 },
    },
    {
        .name = "OLED Pure Black",
        .is_stock = 0,
        .palette = { .color = {
            [TG_PAL_BG_BOTTOM]  = 0xff000000u,
            [TG_PAL_LINE]       = 0x38ffffffu,
            [TG_PAL_TEXT]       = 0xfff2f7fau,
            [TG_PAL_MUTED]      = 0xff93a3aeu,
            [TG_PAL_ACCENT]     = 0xff60c5ffu,
            [TG_PAL_ACCENT_INK] = 0xff031826u,
            [TG_PAL_MARK_END]   = 0xff38f2c2u,
            [TG_PAL_OFF]        = 0xff2b3136u,
            [TG_PAL_CARD]       = 0xff06080au,
            [TG_PAL_CARD_EDGE]  = 0xff243038u,
            [TG_PAL_RAIL]       = 0xff000000u,
            [TG_PAL_RAIL_ROW]   = 0xff0c1014u,
            [TG_PAL_TILE]       = 0xff0e1318u,
            [TG_PAL_SELECTION]  = 0xff15212bu,
            [TG_PAL_CHIP]       = 0xff131a21u,
            [TG_PAL_DEEP]       = 0xff0d2230u,
        } },
        .style = { .flags = 0, .square = 20 },
    },
    {
        .name = "Arctic Blue",
        .is_stock = 0,
        .palette = { .color = {
            [TG_PAL_BG_BOTTOM]  = 0xff040914u,
            [TG_PAL_LINE]       = 0x368cc8ffu,
            [TG_PAL_TEXT]       = 0xffeef6ffu,
            [TG_PAL_MUTED]      = 0xff94adc7u,
            [TG_PAL_ACCENT]     = 0xff52b2ffu,
            [TG_PAL_ACCENT_INK] = 0xff041729u,
            [TG_PAL_MARK_END]   = 0xff7dd3fcu,
            [TG_PAL_OFF]        = 0xff2c3f57u,
            [TG_PAL_CARD]       = 0xff0a1526u,
            [TG_PAL_CARD_EDGE]  = 0xff21436bu,
            [TG_PAL_RAIL]       = 0xff07101du,
            [TG_PAL_RAIL_ROW]   = 0xff102036u,
            [TG_PAL_TILE]       = 0xff12253eu,
            [TG_PAL_SELECTION]  = 0xff1a3659u,
            [TG_PAL_CHIP]       = 0xff172f4du,
            [TG_PAL_DEEP]       = 0xff103159u,
        } },
        .style = { .flags = 0, .square = 10 },
    },
    {
        .name = "Retro 95",
        .is_stock = 0,
        .palette = { .color = {
            [TG_PAL_BG_BOTTOM]  = 0xff141c24u,
            [TG_PAL_LINE]       = 0x44c0ccd6u,
            [TG_PAL_TEXT]       = 0xfff0f4f8u,
            [TG_PAL_MUTED]      = 0xffa8b6c4u,
            [TG_PAL_ACCENT]     = 0xff5cd4ffu,
            [TG_PAL_ACCENT_INK] = 0xff071d29u,
            [TG_PAL_MARK_END]   = 0xff3b92e8u,
            [TG_PAL_OFF]        = 0xff465462u,
            [TG_PAL_CARD]       = 0xff1f2a35u,
            [TG_PAL_CARD_EDGE]  = 0xff526478u,
            [TG_PAL_RAIL]       = 0xff19222cu,
            [TG_PAL_RAIL_ROW]   = 0xff253340u,
            [TG_PAL_TILE]       = 0xff283746u,
            [TG_PAL_SELECTION]  = 0xff264e73u,
            [TG_PAL_CHIP]       = 0xff2d3e4eu,
            [TG_PAL_DEEP]       = 0xff1d3d5cu,
        } },
        .style = {
            .flags       = TG_STYLE_BEVEL | TG_STYLE_CHECKBOX | TG_STYLE_TRACKBAR,
            .square      = 100,
            .bevel_light = 0xff6f8296u,
            .bevel_dark  = 0xff0c1117u,
            .title_from  = 0xff0f3c6bu,
            .title_to    = 0xff1c668cu,
            .title_text  = 0xffffffffu,
            .field       = 0xff121920u,
            .field_edge  = 0xff6e8194u,
            .check       = 0xff5cd4ffu,
            .thumb       = 0xff8ea4b8u,
            .modal       = 0xff1c2630u,
        },
    },
    {
        .name = THM_STOCK_NAME,
        .is_stock = 1,
        .palette = { .color = {
            [TG_PAL_BG_BOTTOM]  = 0xff050a0bu,
            [TG_PAL_LINE]       = 0x30ffffffu,
            [TG_PAL_TEXT]       = 0xffe8f1f1u,
            [TG_PAL_MUTED]      = 0xffa3b5b7u,
            [TG_PAL_ACCENT]     = 0xff5fd4c4u,
            [TG_PAL_ACCENT_INK] = 0xff062320u,
            [TG_PAL_MARK_END]   = 0xff5ab4f0u,
            [TG_PAL_OFF]        = 0xff3a4b4eu,
            [TG_PAL_CARD]       = 0xff0b1315u,
            [TG_PAL_CARD_EDGE]  = 0xff1e3f3du,
            [TG_PAL_RAIL]       = 0xff091113u,
            [TG_PAL_RAIL_ROW]   = 0xff101d20u,
            [TG_PAL_TILE]       = 0xff122226u,
            [TG_PAL_SELECTION]  = 0xff1a2f33u,
            [TG_PAL_CHIP]       = 0xff1c2d30u,
            [TG_PAL_DEEP]       = 0xff123a35u,
        } },
        .style = { 0 },
    },
};

#define THM_PRESET_COUNT ((int)(sizeof THM_PRESETS / sizeof THM_PRESETS[0]))

static inline int thm_find(const char *name) {
    if (!name) return 0;
    for (int i = 0; i < THM_PRESET_COUNT; i++)
        if (!strcmp(name, THM_PRESETS[i].name)) return i;
    return 0;
}

static inline int thm_shape_find(const char *name) {
    if (!name) return THM_SHAPE_DEFAULT;
    for (int i = 0; i < THM_SHAPE_COUNT; i++)
        if (!strcmp(name, THM_SHAPES[i])) return i;
    return THM_SHAPE_DEFAULT;
}

/* Fill `out` with the exact tg_style_file to write to TG_FILE_UI_PALETTE.
 * Returns 1 if a palette file should be written, 0 if the file should be removed
 * (stock Tinkerglass theme with default shape). */
static inline int thm_build_file(int theme_idx, int shape, tg_style_file *out) {
    if (theme_idx < 0 || theme_idx >= THM_PRESET_COUNT) theme_idx = 0;
    if (shape < 0 || shape >= THM_SHAPE_COUNT) shape = THM_SHAPE_DEFAULT;
    const thm_preset *p = &THM_PRESETS[theme_idx];
    if (p->is_stock && shape == THM_SHAPE_DEFAULT) return 0;

    memset(out, 0, sizeof *out);
    out->head.magic = TG_PALETTE_MAGIC;
    out->head.version = TG_PALETTE_VERSION_STYLED;
    out->head.palette = p->palette;
    out->style = p->style;

    if (shape == THM_SHAPE_ROUNDED) {
        out->style.flags = 0;
        out->style.square = 0;
    } else if (shape == THM_SHAPE_SHARP) {
        out->style.flags = 0;
        out->style.square = 85;
    } else if (shape == THM_SHAPE_BEVEL) {
        out->style.flags = TG_STYLE_BEVEL | TG_STYLE_CHECKBOX | TG_STYLE_TRACKBAR;
        out->style.square = 100;
        if (!out->style.bevel_light) out->style.bevel_light = p->palette.color[TG_PAL_CARD_EDGE];
        if (!out->style.bevel_dark)  out->style.bevel_dark  = p->palette.color[TG_PAL_BG_BOTTOM];
        if (!out->style.field)       out->style.field       = p->palette.color[TG_PAL_BG_BOTTOM];
        if (!out->style.field_edge)  out->style.field_edge  = p->palette.color[TG_PAL_CARD_EDGE];
        if (!out->style.check)       out->style.check       = p->palette.color[TG_PAL_ACCENT];
        if (!out->style.thumb)       out->style.thumb       = p->palette.color[TG_PAL_ACCENT];
        if (!out->style.title_from)  out->style.title_from  = p->palette.color[TG_PAL_DEEP];
        if (!out->style.title_to)    out->style.title_to    = p->palette.color[TG_PAL_CARD];
        if (!out->style.title_text)  out->style.title_text  = p->palette.color[TG_PAL_TEXT];
    }
    return 1;
}

#endif
