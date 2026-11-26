/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — optional hardware rasteriser.
 *
 * By default every surface lives in RAM and is drawn by the CPU (vg_gfx.c).
 * A platform with a GPU that cannot afford a per-frame framebuffer upload
 * (PS2 GS, ...) installs a `vg_gpu` before vg_app_init(). Surfaces made
 * with vg_surface_alloc_target() then live in video memory (px == NULL,
 * gpu != NULL) and every drawing call on them is forwarded here, in target
 * pixels, already transformed. Surfaces made with vg_surface_alloc() stay
 * CPU surfaces, so baking (the office panorama, ...) is unchanged.
 *
 * Blending conventions (as vg_gfx.c): colours are straight alpha; alpha 255
 * means an opaque write.
 */
#ifndef VG_GPU_H
#define VG_GPU_H

#include "vg_font.h"
#include "vg_gfx.h"
#include "vg_math.h"

typedef struct vg_gpu {
    /* Creates a w x h target in video memory: fills s->gpu, leaves s->px NULL. */
    bool (*target_alloc)(vg_surface *s, int w, int h);
    /* Subsequent calls draw into s. */
    void (*bind)(vg_surface *s);
    /* Clip rectangle, pixels, half-open. */
    void (*clip)(int x0, int y0, int x1, int y1);

    void (*rect)(int x0, int y0, int x1, int y1, vg_color c);
    /* Colours at the four corners: top-left, top-right, bottom-left, bottom-right. */
    void (*gradient)(int x0, int y0, int x1, int y1, vg_color tl, vg_color tr, vg_color bl, vg_color br);
    void (*line)(int x0, int y0, int x1, int y1, vg_color c);
    /* (1 - d²)² falloff inside the ellipse, scaled by the alpha of c. */
    void (*glow)(float cx, float cy, float rx, float ry, vg_color c, bool additive);
    /* One glyph: corners tl, tr, bl, br in pixels; atlas rectangle in texels;
     * scale = screen pixels per atlas texel (for filtering). */
    void (*glyph)(const vg_font *f, const vg_vec2 *corners, int u0, int v0, int u1, int v1, float scale, vg_color c);

    /* Effects; rectangles are pixels, already clipped. a256 / keep256 are 0..256. */
    void (*noise)(int x0, int y0, int x1, int y1, uint32_t a256, uint32_t ox, uint32_t oy);
    void (*scanlines)(int x0, int y0, int x1, int y1, int period, uint32_t keep256);
    void (*vignette)(float strength);
    void (*grade)(int x0, int y0, int x1, int y1, float desaturate, vg_color grade, float contrast);
    /* Row y is shifted by shift_of(y) pixels (see vg_fx_tear). */
    void (*tear)(int x0, int y0, int x1, int y1, int max_shift, uint32_t seed);
    /* Re-projects src (a target) into the bound target. */
    void (*cylinder)(const vg_cylinder *c, const vg_surface *src, float pan, bool bilinear);
    /* Copies a rectangle of a CPU surface into a target (same coordinates). */
    void (*restore)(vg_surface *dst, const vg_surface *src, int x0, int y0, int x1, int y1);
} vg_gpu;

/* Installs (or with NULL removes) the hardware rasteriser. */
void vg_gpu_install(const vg_gpu *gpu);
const vg_gpu *vg_gpu_installed(void);

/* A render target: in video memory when a vg_gpu is installed, otherwise a
 * plain CPU surface (same as vg_surface_alloc). */
bool vg_surface_alloc_target(vg_surface *dst, vg_arena *arena, int w, int h);
/* Copies rows [y0,y1) x columns [x0,x1) of src into dst (pixels). Works for
 * CPU → CPU and CPU → target. */
void vg_surface_restore(vg_surface *dst, const vg_surface *src, int x0, int y0, int x1, int y1);

/* The shift of row y for vg_fx_tear(seed, max_shift), shared with backends. */
static inline int vg_tear_shift(uint32_t seed, int y, int max_shift)
{
    return (int)(vg_hash32(seed + (uint32_t)(y / 3)) % (uint32_t)(2 * max_shift + 1)) - max_shift;
}

#endif
