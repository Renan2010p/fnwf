/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — renderer internals shared by vg_gfx.c and vg_font.c.
 * Not part of the public API.
 */
#ifndef VG_GFX_INTERNAL_H
#define VG_GFX_INTERNAL_H

#include "vg_gfx.h"
#include "vg_gpu.h"

typedef struct vg_gfx_state {
    vg_surface *t;
    int vw, vh;
    float sx, sy;       /* virtual → pixel */
    int tx, ty;         /* translation, virtual units */
    int cx0, cy0, cx1, cy1; /* clip, pixels, half-open */
    uint32_t desat;         /* 0..256: pending grade desaturation (hardware targets) */
} vg_gfx_state;

extern vg_gfx_state vg__g;

/* Installed hardware rasteriser (vg_gpu.h), or NULL. */
extern const vg_gpu *vg__gpu;
/* True when the bound target lives in video memory. */
#define VG__GPU_TARGET (vg__g.t && vg__g.t->gpu)

/* Colour as submitted to the hardware rasteriser: desaturated in advance when
 * a vg_fx_grade_begin() is pending (desaturation is linear, so doing it per
 * vertex equals doing it per pixel afterwards). */
static inline vg_color vg__gc(vg_color c)
{
    uint32_t d = vg__g.desat, r, g, b, l;
    if (!d) return c;
    r = (c >> 16) & 0xFFu;
    g = (c >> 8) & 0xFFu;
    b = c & 0xFFu;
    l = (r * 77u + g * 150u + b * 29u) >> 8;
    r = (r * (256u - d) + l * d) >> 8;
    g = (g * (256u - d) + l * d) >> 8;
    b = (b * (256u - d) + l * d) >> 8;
    return (c & 0xFF000000u) | (r << 16) | (g << 8) | b;
}

/* Alpha 0..255 → 0..256 so that 255 maps to a full copy. */
static inline uint32_t vg__a256(uint32_t a) { return a + (a >> 7); }

/* Straight-alpha blend of rgb (0x00RRGGBB) over an opaque pixel. a: 0..256 */
static inline uint32_t vg__blend(uint32_t d, uint32_t s, uint32_t a)
{
    uint32_t ia = 256u - a;
    uint32_t rb = (((s & 0xFF00FFu) * a + (d & 0xFF00FFu) * ia) >> 8) & 0xFF00FFu;
    uint32_t g = (((s & 0x00FF00u) * a + (d & 0x00FF00u) * ia) >> 8) & 0x00FF00u;
    return 0xFF000000u | rb | g;
}

/* Premultiplied source over an opaque pixel. */
static inline uint32_t vg__blend_pm(uint32_t d, uint32_t s)
{
    uint32_t a = s >> 24;
    uint32_t ia, rb, g;
    if (a == 0) return d;
    if (a == 255) return s | 0xFF000000u;
    ia = 256u - vg__a256(a);
    rb = (((d & 0xFF00FFu) * ia) >> 8) & 0xFF00FFu;
    g = (((d & 0x00FF00u) * ia) >> 8) & 0x00FF00u;
    return 0xFF000000u | ((s & 0xFFFFFFu) + rb + g);
}

/* Saturating add of rgb * a/256. */
static inline uint32_t vg__add(uint32_t d, uint32_t s, uint32_t a)
{
    uint32_t r = ((d >> 16) & 0xFFu) + ((((s >> 16) & 0xFFu) * a) >> 8);
    uint32_t g = ((d >> 8) & 0xFFu) + ((((s >> 8) & 0xFFu) * a) >> 8);
    uint32_t b = (d & 0xFFu) + (((s & 0xFFu) * a) >> 8);
    if (r > 255u) r = 255u;
    if (g > 255u) g = 255u;
    if (b > 255u) b = 255u;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

static inline int vg__floor_to_int(float f)
{
    int i = (int)f;
    return (f < 0.0f && (float)i != f) ? i - 1 : i;
}

/* Virtual coordinate → pixel, with translation. */
static inline int vg__px(float v, float s, int t) { return vg__floor_to_int((v + (float)t) * s + 0.5f); }

#endif
