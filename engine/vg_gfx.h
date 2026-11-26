/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — software renderer.
 *
 * Everything is drawn on the CPU into 32-bit surfaces, so a port only has to
 * be able to show a framebuffer. Drawing calls take *virtual* coordinates
 * (the game uses 1280x720); the renderer scales them to the pixel size of
 * the current target, which can be anything from 400x240 (3DS top screen)
 * to 1920x1080.
 *
 * Pixel format: 0xAARRGGBB in a native uint32_t. Render targets are opaque.
 * Images (from the pak) are premultiplied alpha.
 */
#ifndef VG_GFX_H
#define VG_GFX_H

#include "vg_base.h"

typedef uint32_t vg_color; /* 0xAARRGGBB, straight (non-premultiplied) alpha */

#define VG_RGBA(r, g, b, a) \
    ((vg_color)(((uint32_t)(a) << 24) | ((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b)))
#define VG_RGB(r, g, b) VG_RGBA(r, g, b, 255)
#define VG_A(c) ((uint32_t)(c) >> 24)
#define VG_R(c) (((uint32_t)(c) >> 16) & 0xFFu)
#define VG_G(c) (((uint32_t)(c) >> 8) & 0xFFu)
#define VG_B(c) ((uint32_t)(c) & 0xFFu)
#define VG_WHITE VG_RGB(255, 255, 255)
#define VG_BLACK VG_RGB(0, 0, 0)

static inline vg_color vg_with_alpha(vg_color c, int a)
{
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    return (c & 0x00FFFFFFu) | ((uint32_t)a << 24);
}
/* Scales the alpha of `c` by a/255. */
static inline vg_color vg_fade(vg_color c, int a)
{
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    return (c & 0x00FFFFFFu) | (((VG_A(c) * (uint32_t)a + 127u) / 255u) << 24);
}
/* Multiplies RGB by f (0..2), keeping alpha. */
vg_color vg_shade(vg_color c, float f);
vg_color vg_mix(vg_color a, vg_color b, float t);

typedef struct vg_surface {
    int w, h;
    int stride; /* in pixels */
    uint32_t *px; /* NULL for a hardware target (see vg_gpu.h) */
    void *gpu;    /* backend handle of a hardware target */
    uint32_t gen; /* bumped whenever the CPU draws into the surface */
} vg_surface;

typedef struct vg_image {
    int w, h;
    const uint32_t *px; /* premultiplied 0xAARRGGBB */
} vg_image;

typedef struct vg_rect {
    int x, y, w, h;
} vg_rect;

typedef struct vg_vec2 {
    float x, y;
} vg_vec2;

static inline vg_rect vg_rect_make(int x, int y, int w, int h)
{
    vg_rect r;
    r.x = x;
    r.y = y;
    r.w = w;
    r.h = h;
    return r;
}
static inline bool vg_rect_contains(vg_rect r, int x, int y)
{
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

bool vg_surface_alloc(vg_surface *s, vg_arena *arena, int w, int h);
void vg_surface_copy(vg_surface *dst, const vg_surface *src);
vg_image vg_surface_image(const vg_surface *s);

/* ── Targets and transform ──────────────────────────────────────────── */

/* Binds `s` as the render target, mapping a virtual area of vw x vh onto it.
 * Resets the clip rectangle and the translation. */
void vg_target(vg_surface *s, int vw, int vh);
vg_surface *vg_target_surface(void);
/* Virtual → pixel scale of the current target (x and y). */
float vg_scale_x(void);
float vg_scale_y(void);
/* Translation applied to every virtual coordinate. */
void vg_translate(int dx, int dy);
void vg_translation(int *dx, int *dy);
/* Clip rectangle in virtual coordinates (intersected with the target). */
void vg_clip(int x, int y, int w, int h);
void vg_clip_reset(void);
/* Virtual ↔ pixel conversion for the current target. */
int vg_px_x(int vx);
int vg_px_y(int vy);
int vg_virt_x(int px);
int vg_virt_y(int py);

/* ── Primitives (virtual coordinates) ───────────────────────────────── */

void vg_clear(vg_color c);
void vg_rect_fill(int x, int y, int w, int h, vg_color c);
void vg_rect_line(int x, int y, int w, int h, vg_color c);
void vg_rect_frame(int x, int y, int w, int h, int thickness, vg_color c);
void vg_gradient_v(int x, int y, int w, int h, vg_color top, vg_color bottom);
void vg_gradient_h(int x, int y, int w, int h, vg_color left, vg_color right);
void vg_line(int x0, int y0, int x1, int y1, vg_color c);
void vg_line_thick(float x0, float y0, float x1, float y1, float width, vg_color c);
void vg_circle_fill(int cx, int cy, int r, vg_color c);
void vg_circle_line(int cx, int cy, int r, vg_color c);
void vg_ellipse_fill(int cx, int cy, int rx, int ry, vg_color c);
/* Filled polygon (any simple polygon, even-odd rule), up to 32 points. */
void vg_poly_fill(const vg_vec2 *pts, int n, vg_color c);
void vg_quad_fill(vg_vec2 a, vg_vec2 b, vg_vec2 c, vg_vec2 d, vg_color col);
void vg_tri_fill(vg_vec2 a, vg_vec2 b, vg_vec2 c, vg_color col);
/* Soft radial light: `c` at the centre fading to nothing at radius (rx,ry).
 * Additive when `additive` is true (lamps), otherwise alpha (shadows). */
void vg_glow(int cx, int cy, int rx, int ry, vg_color c, bool additive);

/* ── Images ─────────────────────────────────────────────────────────── */

enum {
    VG_IMG_BILINEAR = 1 << 0,
    VG_IMG_FLIP_X = 1 << 1,
    VG_IMG_ADDITIVE = 1 << 2,
    VG_IMG_OVAL_FADE = 1 << 3, /* alpha fades to 0 toward an inscribed ellipse */
    VG_IMG_SILHOUETTE = 1 << 4, /* draws the alpha mask in the tint colour */
    VG_IMG_GRAYSCALE = 1 << 5
};

typedef struct vg_blit {
    vg_rect src;    /* source rectangle in image pixels; w==0 → whole image */
    vg_color tint;  /* multiplies the image (0 → white). Alpha = opacity. */
    int flags;
} vg_blit;

void vg_image_draw(const vg_image *img, int x, int y, int w, int h, const vg_blit *opt);
/* Draws rotated by `angle` radians around the destination centre. */
void vg_image_draw_rot(const vg_image *img, int cx, int cy, int w, int h, float angle, vg_color tint);

/* ── Post effects (pixel space, whole target unless noted) ──────────── */

/* Overlays white/black grain. `amount` is the blend strength (0..1). */
void vg_fx_noise(int x, int y, int w, int h, float amount, uint32_t seed);
/* Darkens every other pixel row by `alpha` (0..255). */
void vg_fx_scanlines(int x, int y, int w, int h, int alpha);
/* Darkens toward the corners; strength 0..1. */
void vg_fx_vignette(float strength, vg_color c);
/* Blends `c` over everything with its alpha. */
void vg_fx_tint(vg_color c);
/* Announces a vg_fx_grade() with this desaturation over what is drawn next.
 * Optional, but a hardware target (vg_gpu.h) can only desaturate colours as
 * they are drawn, so without it the grade there is not desaturated. */
void vg_fx_grade_begin(float desaturate);
/* Mixes the area toward greyscale by `amount` and multiplies by `grade`. */
void vg_fx_grade(int x, int y, int w, int h, float desaturate, vg_color grade, float contrast);
/* Horizontal row jitter (VHS tear) on the given band. */
void vg_fx_tear(int y, int h, int max_shift, uint32_t seed);

typedef struct vg_post {
    vg_color tint;        /* alpha 0 → none */
    float vignette;       /* 0..1 */
    float noise;          /* 0..1 */
    int scanline_alpha;   /* 0..255 */
    uint32_t seed;
} vg_post;
/* One pass doing tint + vignette + noise + scanlines over the target. */
void vg_fx_post(const vg_post *p);

/* ── Cylindrical panorama ───────────────────────────────────────────── */
/* The office is a 180° panorama re-projected onto the screen per column,
 * like the classic FNAF office: the middle of the view looks flat and the
 * sides bend. This is the CPU version of the old office shader. */

typedef struct vg_cylinder {
    int screen_w, screen_h; /* destination, pixels */
    int src_w, src_h;       /* panorama, pixels */
    float fov;              /* horizontal field of view, radians */
    float pan_range;        /* how far the centre can turn each way, radians */
    int32_t *col_u;         /* per column: theta * pixels-per-radian, 16.16 */
    int32_t *col_k;         /* per column: cos(theta), 16.16 (row squeeze) */
} vg_cylinder;

/* With arena == NULL the column tables already in `c` are reused (they must
 * hold screen_w entries). */
bool vg_cylinder_init(vg_cylinder *c, vg_arena *arena, int screen_w, int screen_h, int src_w, int src_h,
                      float fov_deg, float pan_range_deg);
/* pan in [-1, 1]. */
void vg_cylinder_draw(const vg_cylinder *c, const vg_surface *src, vg_surface *dst, float pan, bool bilinear);
/* Screen pixel → panorama pixel. */
void vg_cylinder_unproject(const vg_cylinder *c, float pan, int sx, int sy, int *px, int *py);

#endif
