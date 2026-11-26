/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — signed-distance-field text.
 *
 * The engine ships its own pixel font ("Vigia Pixel", vg_font_data.c). At
 * start-up the glyph bitmaps are turned into a signed-distance-field atlas,
 * so text stays crisp and anti-aliased at any size and any resolution, with
 * no font file and no rasteriser on the target.
 */
#ifndef VG_FONT_H
#define VG_FONT_H

#include "vg_gfx.h"

typedef struct vg_glyph {
    uint32_t cp;
    uint16_t x, y, w, h; /* atlas rectangle */
    int16_t xoff, yoff;  /* from pen position / baseline, base pixels */
    uint16_t adv16;      /* advance, 1/16 base pixels */
} vg_glyph;

typedef struct vg_font {
    int base;      /* pixel size the atlas was baked at */
    float spread;  /* SDF range, in base pixels */
    int ascent, descent, line_gap;
    int count;
    vg_glyph *glyphs; /* sorted by code point */
    int16_t ascii[128];
    const uint8_t *atlas;
    int aw, ah;
} vg_font;

enum {
    VG_ALIGN_LEFT = 0,
    VG_ALIGN_CENTER = 1,
    VG_ALIGN_RIGHT = 2,
    VG_ALIGN_MIDDLE = 4 /* y is the vertical centre of the line, not its top */
};

typedef struct vg_text_opt {
    int align;
    int weight;       /* > 0 bolder, < 0 thinner (SDF threshold bias) */
    int softness;     /* > 0 blurs the edge (glows) */
    int letter_space; /* extra virtual units between glyphs */
} vg_text_opt;

/* ── Pixel font definition (see vg_font_data.c) ── */

#define VG_PIXEL_ROWS 9 /* stored rows: cell rows 2..10 */
#define VG_PIXEL_CELL 11

typedef struct vg_pixel_glyph {
    uint32_t cp;
    const char *rows[VG_PIXEL_ROWS];
} vg_pixel_glyph;

typedef enum vg_mark {
    VG_MARK_ACUTE,
    VG_MARK_GRAVE,
    VG_MARK_CIRC,
    VG_MARK_TILDE,
    VG_MARK_DIAER,
    VG_MARK_CEDILLA
} vg_mark;

typedef struct vg_pixel_compose {
    uint32_t cp;
    uint32_t base;
    int mark;
} vg_pixel_compose;

extern const vg_pixel_glyph vg_pixel_font_glyphs[];
extern const int vg_pixel_font_glyph_count;
extern const vg_pixel_compose vg_pixel_font_compose[];
extern const int vg_pixel_font_compose_count;

/* Builds the SDF atlas of the built-in pixel font. `upscale` is how many atlas
 * pixels one font pixel becomes (8 is sharp at 1080p; 4 saves memory on
 * small consoles). */
bool vg_font_build_pixel(vg_font *f, vg_arena *arena, int upscale);

void vg_text_font(const vg_font *f);
const vg_font *vg_text_current_font(void);

/* Draws UTF-8 text; returns its width in virtual units. */
int vg_text(const char *s, int x, int y, int size, vg_color c, int align);
int vg_text_ex(const char *s, int x, int y, int size, vg_color c, const vg_text_opt *opt);
int vg_text_width(const char *s, int size);
int vg_text_line_height(int size);
void vg_text_rot(const char *s, int x, int y, int size, float angle, vg_color c, int align);

/* Word-wrapped text. Returns the number of lines. With `draw` false only
 * measures. '\n' forces a break. */
int vg_text_wrap(const char *s, int x, int y, int max_w, int size, int line_h, vg_color c, int align, bool draw);

#endif
