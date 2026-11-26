/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — software renderer.
 */
#include "vg_gfx_internal.h"
#include "vg_math.h"

vg_gfx_state vg__g;
const vg_gpu *vg__gpu;

#define G vg__g
#define GPU VG__GPU_TARGET

void vg_gpu_install(const vg_gpu *gpu) { vg__gpu = gpu; }
const vg_gpu *vg_gpu_installed(void) { return vg__gpu; }

/* ── Colours ────────────────────────────────────────────────────────── */

vg_color vg_shade(vg_color c, float f)
{
    int r = (int)((float)VG_R(c) * f);
    int g = (int)((float)VG_G(c) * f);
    int b = (int)((float)VG_B(c) * f);
    return VG_RGBA(VG_CLAMP(r, 0, 255), VG_CLAMP(g, 0, 255), VG_CLAMP(b, 0, 255), VG_A(c));
}

vg_color vg_mix(vg_color a, vg_color b, float t)
{
    int u = (int)(vg_saturate(t) * 256.0f);
    int iu = 256 - u;
    return VG_RGBA((VG_R(a) * iu + VG_R(b) * u) >> 8, (VG_G(a) * iu + VG_G(b) * u) >> 8,
                   (VG_B(a) * iu + VG_B(b) * u) >> 8, (VG_A(a) * iu + VG_A(b) * u) >> 8);
}

/* ── Surfaces ───────────────────────────────────────────────────────── */

bool vg_surface_alloc(vg_surface *s, vg_arena *arena, int w, int h)
{
    s->w = w;
    s->h = h;
    s->stride = w;
    s->gpu = NULL;
    s->gen = 0;
    s->px = VG_NEW_ARRAY(arena, uint32_t, (size_t)w * (size_t)h);
    return s->px != NULL;
}

bool vg_surface_alloc_target(vg_surface *s, vg_arena *arena, int w, int h)
{
    if (!vg__gpu) return vg_surface_alloc(s, arena, w, h);
    s->w = w;
    s->h = h;
    s->stride = w;
    s->px = NULL;
    s->gpu = NULL;
    s->gen = 0;
    return vg__gpu->target_alloc(s, w, h) && s->gpu != NULL;
}

void vg_surface_restore(vg_surface *dst, const vg_surface *src, int x0, int y0, int x1, int y1)
{
    if (src->gpu) return; /* reading a target back is not supported */
    x0 = VG_MAX(x0, 0);
    y0 = VG_MAX(y0, 0);
    x1 = VG_MIN(x1, VG_MIN(dst->w, src->w));
    y1 = VG_MIN(y1, VG_MIN(dst->h, src->h));
    if (x1 <= x0 || y1 <= y0) return;
    if (dst->gpu) {
        vg__gpu->restore(dst, src, x0, y0, x1, y1);
        return;
    }
    dst->gen++;
    for (int y = y0; y < y1; y++)
        vg_memcpy(dst->px + y * dst->stride + x0, src->px + y * src->stride + x0, (size_t)(x1 - x0) * 4u);
}

void vg_surface_copy(vg_surface *dst, const vg_surface *src)
{
    int h = VG_MIN(dst->h, src->h);
    int w = VG_MIN(dst->w, src->w);
    if (dst->gpu || src->gpu) {
        vg_surface_restore(dst, src, 0, 0, w, h);
        return;
    }
    dst->gen++;
    if (dst->stride == src->stride && w == dst->w && w == src->w) {
        vg_memcpy(dst->px, src->px, (size_t)w * (size_t)h * 4u);
        return;
    }
    for (int y = 0; y < h; y++) vg_memcpy(dst->px + y * dst->stride, src->px + y * src->stride, (size_t)w * 4u);
}

vg_image vg_surface_image(const vg_surface *s)
{
    vg_image img;
    img.w = s->w;
    img.h = s->h;
    img.px = s->px; /* opaque pixels are valid premultiplied pixels */
    return img;
}

/* ── Target / transform ─────────────────────────────────────────────── */

void vg_target(vg_surface *s, int vw, int vh)
{
    G.t = s;
    G.vw = vw;
    G.vh = vh;
    G.sx = (float)s->w / (float)vw;
    G.sy = (float)s->h / (float)vh;
    G.tx = 0;
    G.ty = 0;
    G.desat = 0;
    if (s->gpu)
        vg__gpu->bind(s);
    else
        s->gen++; /* anything cached from its pixels is now stale */
    vg_clip_reset();
}

vg_surface *vg_target_surface(void) { return G.t; }
float vg_scale_x(void) { return G.sx; }
float vg_scale_y(void) { return G.sy; }

void vg_translate(int dx, int dy)
{
    G.tx = dx;
    G.ty = dy;
}

void vg_translation(int *dx, int *dy)
{
    *dx = G.tx;
    *dy = G.ty;
}

void vg_clip_reset(void)
{
    G.cx0 = 0;
    G.cy0 = 0;
    G.cx1 = G.t ? G.t->w : 0;
    G.cy1 = G.t ? G.t->h : 0;
    if (GPU) vg__gpu->clip(G.cx0, G.cy0, G.cx1, G.cy1);
}

void vg_clip(int x, int y, int w, int h)
{
    int x0 = vg__px((float)x, G.sx, G.tx), y0 = vg__px((float)y, G.sy, G.ty);
    int x1 = vg__px((float)(x + w), G.sx, G.tx), y1 = vg__px((float)(y + h), G.sy, G.ty);
    G.cx0 = VG_CLAMP(x0, 0, G.t->w);
    G.cy0 = VG_CLAMP(y0, 0, G.t->h);
    G.cx1 = VG_CLAMP(x1, G.cx0, G.t->w);
    G.cy1 = VG_CLAMP(y1, G.cy0, G.t->h);
    if (GPU) vg__gpu->clip(G.cx0, G.cy0, G.cx1, G.cy1);
}

int vg_px_x(int vx) { return vg__px((float)vx, G.sx, G.tx); }
int vg_px_y(int vy) { return vg__px((float)vy, G.sy, G.ty); }
int vg_virt_x(int px) { return vg__floor_to_int((float)px / G.sx) - G.tx; }
int vg_virt_y(int py) { return vg__floor_to_int((float)py / G.sy) - G.ty; }

/* ── Spans ──────────────────────────────────────────────────────────── */

/* Fills pixels [x0, x1) on row y, already in pixel space; clips. */
static void span(int y, int x0, int x1, vg_color c)
{
    uint32_t a = VG_A(c);
    uint32_t *row;
    if (y < G.cy0 || y >= G.cy1) return;
    if (x0 < G.cx0) x0 = G.cx0;
    if (x1 > G.cx1) x1 = G.cx1;
    if (x0 >= x1 || a == 0) return;
    if (GPU) {
        vg__gpu->rect(x0, y, x1, y + 1, vg__gc(c));
        return;
    }
    row = G.t->px + y * G.t->stride;
    if (a == 255) {
        uint32_t v = c | 0xFF000000u;
        for (int x = x0; x < x1; x++) row[x] = v;
    } else {
        uint32_t a2 = vg__a256(a);
        for (int x = x0; x < x1; x++) row[x] = vg__blend(row[x], c, a2);
    }
}

static void plot(int x, int y, vg_color c)
{
    uint32_t *p;
    if (x < G.cx0 || x >= G.cx1 || y < G.cy0 || y >= G.cy1) return;
    if (GPU) {
        if (VG_A(c)) vg__gpu->rect(x, y, x + 1, y + 1, vg__gc(c));
        return;
    }
    p = G.t->px + y * G.t->stride + x;
    *p = vg__blend(*p, c, vg__a256(VG_A(c)));
}

/* ── Primitives ─────────────────────────────────────────────────────── */

void vg_clear(vg_color c)
{
    if (GPU) {
        vg__gpu->rect(G.cx0, G.cy0, G.cx1, G.cy1, vg__gc(c) | 0xFF000000u);
        return;
    }
    for (int y = G.cy0; y < G.cy1; y++) {
        uint32_t *row = G.t->px + y * G.t->stride;
        for (int x = G.cx0; x < G.cx1; x++) row[x] = c | 0xFF000000u;
    }
}

void vg_rect_fill(int x, int y, int w, int h, vg_color c)
{
    int x0, y0, x1, y1;
    if (w <= 0 || h <= 0) return;
    x0 = vg__px((float)x, G.sx, G.tx);
    y0 = vg__px((float)y, G.sy, G.ty);
    x1 = vg__px((float)(x + w), G.sx, G.tx);
    y1 = vg__px((float)(y + h), G.sy, G.ty);
    if (x1 == x0) x1 = x0 + 1; /* never let a thin rect vanish at low res */
    if (y1 == y0) y1 = y0 + 1;
    if (GPU) {
        if (VG_A(c)) vg__gpu->rect(x0, y0, x1, y1, vg__gc(c));
        return;
    }
    for (int yy = VG_MAX(y0, G.cy0); yy < VG_MIN(y1, G.cy1); yy++) span(yy, x0, x1, c);
}

void vg_rect_frame(int x, int y, int w, int h, int t, vg_color c)
{
    if (w <= 0 || h <= 0) return;
    if (t * 2 >= w || t * 2 >= h) {
        vg_rect_fill(x, y, w, h, c);
        return;
    }
    vg_rect_fill(x, y, w, t, c);
    vg_rect_fill(x, y + h - t, w, t, c);
    vg_rect_fill(x, y + t, t, h - 2 * t, c);
    vg_rect_fill(x + w - t, y + t, t, h - 2 * t, c);
}

void vg_rect_line(int x, int y, int w, int h, vg_color c)
{
    /* One *pixel* wide regardless of scale. */
    int x0 = vg__px((float)x, G.sx, G.tx), y0 = vg__px((float)y, G.sy, G.ty);
    int x1 = vg__px((float)(x + w), G.sx, G.tx) - 1, y1 = vg__px((float)(y + h), G.sy, G.ty) - 1;
    if (x1 < x0 || y1 < y0) return;
    if (GPU) {
        if (!VG_A(c)) return;
        c = vg__gc(c);
        vg__gpu->rect(x0, y0, x1 + 1, y0 + 1, c);
        if (y1 != y0) vg__gpu->rect(x0, y1, x1 + 1, y1 + 1, c);
        if (y1 - y0 > 1) {
            vg__gpu->rect(x0, y0 + 1, x0 + 1, y1, c);
            if (x1 != x0) vg__gpu->rect(x1, y0 + 1, x1 + 1, y1, c);
        }
        return;
    }
    span(y0, x0, x1 + 1, c);
    if (y1 != y0) span(y1, x0, x1 + 1, c);
    for (int yy = y0 + 1; yy < y1; yy++) {
        plot(x0, yy, c);
        if (x1 != x0) plot(x1, yy, c);
    }
}

void vg_gradient_v(int x, int y, int w, int h, vg_color top, vg_color bottom)
{
    int x0 = vg__px((float)x, G.sx, G.tx), y0 = vg__px((float)y, G.sy, G.ty);
    int x1 = vg__px((float)(x + w), G.sx, G.tx), y1 = vg__px((float)(y + h), G.sy, G.ty);
    int n = y1 - y0;
    if (n <= 0) return;
    if (GPU) {
        vg__gpu->gradient(x0, y0, x1, y1, vg__gc(top), vg__gc(top), vg__gc(bottom), vg__gc(bottom));
        return;
    }
    for (int yy = VG_MAX(y0, G.cy0); yy < VG_MIN(y1, G.cy1); yy++) {
        float t = (float)(yy - y0) / (float)(n > 1 ? n - 1 : 1);
        span(yy, x0, x1, vg_mix(top, bottom, t));
    }
}

void vg_gradient_h(int x, int y, int w, int h, vg_color left, vg_color right)
{
    int x0 = vg__px((float)x, G.sx, G.tx), y0 = vg__px((float)y, G.sy, G.ty);
    int x1 = vg__px((float)(x + w), G.sx, G.tx), y1 = vg__px((float)(y + h), G.sy, G.ty);
    int n = x1 - x0;
    if (n <= 0) return;
    if (GPU) {
        vg__gpu->gradient(x0, y0, x1, y1, vg__gc(left), vg__gc(right), vg__gc(left), vg__gc(right));
        return;
    }
    for (int xx = VG_MAX(x0, G.cx0); xx < VG_MIN(x1, G.cx1); xx++) {
        float t = (float)(xx - x0) / (float)(n > 1 ? n - 1 : 1);
        vg_color c = vg_mix(left, right, t);
        for (int yy = VG_MAX(y0, G.cy0); yy < VG_MIN(y1, G.cy1); yy++) plot(xx, yy, c);
    }
}

void vg_line(int vx0, int vy0, int vx1, int vy1, vg_color c)
{
    int x0 = vg__px((float)vx0, G.sx, G.tx), y0 = vg__px((float)vy0, G.sy, G.ty);
    int x1 = vg__px((float)vx1, G.sx, G.tx), y1 = vg__px((float)vy1, G.sy, G.ty);
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
    int stx = x0 < x1 ? 1 : -1, sty = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    int guard = 0;
    if (GPU) {
        if (VG_A(c)) vg__gpu->line(x0, y0, x1, y1, vg__gc(c));
        return;
    }
    for (;;) {
        plot(x0, y0, c);
        if ((x0 == x1 && y0 == y1) || ++guard > 16384) break;
        {
            int e2 = 2 * err;
            if (e2 >= dy) {
                err += dy;
                x0 += stx;
            }
            if (e2 <= dx) {
                err += dx;
                y0 += sty;
            }
        }
    }
}

void vg_line_thick(float x0, float y0, float x1, float y1, float width, vg_color c)
{
    float dx = x1 - x0, dy = y1 - y0;
    float len = vg_sqrtf(dx * dx + dy * dy);
    vg_vec2 p[4];
    if (len < 0.0001f) return;
    dx = -dy / len * width * 0.5f;
    dy = (x1 - x0) / len * width * 0.5f;
    p[0].x = x0 + dx;
    p[0].y = y0 + dy;
    p[1].x = x1 + dx;
    p[1].y = y1 + dy;
    p[2].x = x1 - dx;
    p[2].y = y1 - dy;
    p[3].x = x0 - dx;
    p[3].y = y0 - dy;
    vg_poly_fill(p, 4, c);
}

void vg_ellipse_fill(int cx, int cy, int rx, int ry, vg_color c)
{
    float pcx = ((float)(cx + G.tx)) * G.sx, pcy = ((float)(cy + G.ty)) * G.sy;
    float prx = (float)rx * G.sx, pry = (float)ry * G.sy;
    int y0, y1;
    if (prx < 0.5f) prx = 0.5f;
    if (pry < 0.5f) pry = 0.5f;
    y0 = vg__floor_to_int(pcy - pry);
    y1 = vg__floor_to_int(pcy + pry) + 1;
    for (int y = VG_MAX(y0, G.cy0); y < VG_MIN(y1, G.cy1); y++) {
        float ny = ((float)y + 0.5f - pcy) / pry;
        float k = 1.0f - ny * ny;
        float hw;
        if (k <= 0.0f) continue;
        hw = prx * vg_sqrtf(k);
        span(y, vg__floor_to_int(pcx - hw + 0.5f), vg__floor_to_int(pcx + hw + 0.5f), c);
    }
}

void vg_circle_fill(int cx, int cy, int r, vg_color c) { vg_ellipse_fill(cx, cy, r, r, c); }

void vg_circle_line(int cx, int cy, int r, vg_color c)
{
    float pcx = ((float)(cx + G.tx)) * G.sx, pcy = ((float)(cy + G.ty)) * G.sy;
    float prx = (float)r * G.sx, pry = (float)r * G.sy;
    int y0 = vg__floor_to_int(pcy - pry), y1 = vg__floor_to_int(pcy + pry) + 1;
    for (int y = VG_MAX(y0, G.cy0); y < VG_MIN(y1, G.cy1); y++) {
        float ny = ((float)y + 0.5f - pcy) / pry;
        float ko = 1.0f - ny * ny;
        float nyi = ((float)y + 0.5f - pcy) / (pry - 1.0f);
        float ki = 1.0f - nyi * nyi;
        float ho, hi;
        if (ko <= 0.0f) continue;
        ho = prx * vg_sqrtf(ko);
        hi = ki > 0.0f ? (prx - 1.0f) * vg_sqrtf(ki) : 0.0f;
        if (hi > 0.0f) {
            span(y, vg__floor_to_int(pcx - ho + 0.5f), vg__floor_to_int(pcx - hi + 0.5f), c);
            span(y, vg__floor_to_int(pcx + hi + 0.5f), vg__floor_to_int(pcx + ho + 0.5f), c);
        } else {
            span(y, vg__floor_to_int(pcx - ho + 0.5f), vg__floor_to_int(pcx + ho + 0.5f), c);
        }
    }
}

void vg_poly_fill(const vg_vec2 *pts, int n, vg_color c)
{
    vg_vec2 p[32];
    float miny, maxy;
    int y0, y1;
    if (n < 3) return;
    if (n > 32) n = 32;
    for (int i = 0; i < n; i++) {
        p[i].x = (pts[i].x + (float)G.tx) * G.sx;
        p[i].y = (pts[i].y + (float)G.ty) * G.sy;
    }
    miny = maxy = p[0].y;
    for (int i = 1; i < n; i++) {
        if (p[i].y < miny) miny = p[i].y;
        if (p[i].y > maxy) maxy = p[i].y;
    }
    y0 = VG_MAX(vg__floor_to_int(miny), G.cy0);
    y1 = VG_MIN(vg__floor_to_int(maxy) + 1, G.cy1);
    for (int y = y0; y < y1; y++) {
        float xs[32];
        int k = 0;
        float sy = (float)y + 0.5f;
        for (int i = 0, j = n - 1; i < n; j = i++) {
            float ya = p[j].y, yb = p[i].y;
            if ((ya <= sy && yb > sy) || (yb <= sy && ya > sy)) {
                float t = (sy - ya) / (yb - ya);
                xs[k++] = p[j].x + t * (p[i].x - p[j].x);
            }
        }
        /* insertion sort: k is tiny */
        for (int i = 1; i < k; i++) {
            float v = xs[i];
            int j = i - 1;
            while (j >= 0 && xs[j] > v) {
                xs[j + 1] = xs[j];
                j--;
            }
            xs[j + 1] = v;
        }
        for (int i = 0; i + 1 < k; i += 2) {
            span(y, vg__floor_to_int(xs[i] + 0.5f), vg__floor_to_int(xs[i + 1] + 0.5f), c);
        }
    }
}

void vg_quad_fill(vg_vec2 a, vg_vec2 b, vg_vec2 c, vg_vec2 d, vg_color col)
{
    vg_vec2 p[4];
    p[0] = a;
    p[1] = b;
    p[2] = c;
    p[3] = d;
    vg_poly_fill(p, 4, col);
}

void vg_tri_fill(vg_vec2 a, vg_vec2 b, vg_vec2 c, vg_color col)
{
    vg_vec2 p[3];
    p[0] = a;
    p[1] = b;
    p[2] = c;
    vg_poly_fill(p, 3, col);
}

void vg_glow(int cx, int cy, int rx, int ry, vg_color c, bool additive)
{
    float pcx = ((float)(cx + G.tx)) * G.sx, pcy = ((float)(cy + G.ty)) * G.sy;
    float prx = (float)rx * G.sx, pry = (float)ry * G.sy;
    int x0, x1, y0, y1;
    uint32_t amax = VG_A(c);
    uint16_t lut[257];
    if (prx < 1.0f || pry < 1.0f || amax == 0) return;
    if (GPU) {
        vg__gpu->glow(pcx, pcy, prx, pry, vg__gc(c), additive);
        return;
    }
    /* alpha for t = 0..1 in 1/256 steps: (1 - t)^2 falloff */
    for (int i = 0; i <= 256; i++) {
        uint32_t f = (uint32_t)(256 - i);
        lut[i] = (uint16_t)vg__a256((f * f * amax) >> 16);
    }
    x0 = VG_MAX(vg__floor_to_int(pcx - prx), G.cx0);
    x1 = VG_MIN(vg__floor_to_int(pcx + prx) + 1, G.cx1);
    y0 = VG_MAX(vg__floor_to_int(pcy - pry), G.cy0);
    y1 = VG_MIN(vg__floor_to_int(pcy + pry) + 1, G.cy1);
    {
        float irx2 = 256.0f / (prx * prx), iry2 = 256.0f / (pry * pry);
        for (int y = y0; y < y1; y++) {
            uint32_t *row = G.t->px + y * G.t->stride;
            float dy = (float)y + 0.5f - pcy;
            float ty = dy * dy * iry2;
            float dx = (float)x0 + 0.5f - pcx;
            float t, dt, ddt;
            int xa, xb;
            if (ty >= 256.0f) continue;
            /* only the span inside the ellipse on this row */
            {
                float half = prx * vg_sqrtf(1.0f - ty / 256.0f);
                xa = VG_MAX(x0, vg__floor_to_int(pcx - half));
                xb = VG_MIN(x1, vg__floor_to_int(pcx + half) + 1);
            }
            dx = (float)xa + 0.5f - pcx;
            t = dx * dx * irx2 + ty;
            dt = (2.0f * dx + 1.0f) * irx2;
            ddt = 2.0f * irx2;
            for (int x = xa; x < xb; x++) {
                int ti = (int)t;
                t += dt;
                dt += ddt;
                if ((unsigned)ti >= 256u) continue;
                {
                    uint32_t a = lut[ti];
                    if (a == 0) continue;
                    row[x] = additive ? vg__add(row[x], c, a) : vg__blend(row[x], c, a);
                }
            }
        }
    }
}

/* ── Images ─────────────────────────────────────────────────────────── */

static inline uint32_t sample_bilinear(const vg_image *img, int32_t u, int32_t v, int sx0, int sy0, int sx1, int sy1)
{
    /* u, v in 16.16 source pixels, already offset by -0.5. */
    int x0 = (int)(u >> 16), y0 = (int)(v >> 16);
    uint32_t fx = (uint32_t)(u >> 8) & 0xFFu, fy = (uint32_t)(v >> 8) & 0xFFu;
    int x1 = x0 + 1, y1 = y0 + 1;
    uint32_t p00, p10, p01, p11, rb, ag, rb2, ag2;
    if (u < 0) {
        x0 = x1 = sx0;
        fx = 0;
    }
    if (v < 0) {
        y0 = y1 = sy0;
        fy = 0;
    }
    x0 = VG_CLAMP(x0, sx0, sx1 - 1);
    x1 = VG_CLAMP(x1, sx0, sx1 - 1);
    y0 = VG_CLAMP(y0, sy0, sy1 - 1);
    y1 = VG_CLAMP(y1, sy0, sy1 - 1);
    p00 = img->px[y0 * img->w + x0];
    p10 = img->px[y0 * img->w + x1];
    p01 = img->px[y1 * img->w + x0];
    p11 = img->px[y1 * img->w + x1];
    /* lerp in x on both rows (RB and AG lanes), then in y */
    rb = ((p00 & 0xFF00FFu) * (256u - fx) + (p10 & 0xFF00FFu) * fx) >> 8 & 0xFF00FFu;
    ag = (((p00 >> 8) & 0xFF00FFu) * (256u - fx) + ((p10 >> 8) & 0xFF00FFu) * fx) >> 8 & 0xFF00FFu;
    rb2 = ((p01 & 0xFF00FFu) * (256u - fx) + (p11 & 0xFF00FFu) * fx) >> 8 & 0xFF00FFu;
    ag2 = (((p01 >> 8) & 0xFF00FFu) * (256u - fx) + ((p11 >> 8) & 0xFF00FFu) * fx) >> 8 & 0xFF00FFu;
    rb = (rb * (256u - fy) + rb2 * fy) >> 8 & 0xFF00FFu;
    ag = (ag * (256u - fy) + ag2 * fy) >> 8 & 0xFF00FFu;
    return rb | (ag << 8);
}

static inline uint32_t tint_pm(uint32_t p, uint32_t tr, uint32_t tg, uint32_t tb, uint32_t ta)
{
    /* tr..ta are 0..256 */
    uint32_t a = ((p >> 24) * ta) >> 8;
    uint32_t r = ((((p >> 16) & 0xFFu) * tr >> 8) * ta) >> 8;
    uint32_t g = ((((p >> 8) & 0xFFu) * tg >> 8) * ta) >> 8;
    uint32_t b = (((p & 0xFFu) * tb >> 8) * ta) >> 8;
    return (a << 24) | (r << 16) | (g << 8) | b;
}

void vg_image_draw(const vg_image *img, int x, int y, int w, int h, const vg_blit *opt)
{
    vg_rect src;
    vg_color tint = 0;
    int flags = 0;
    int dx0, dy0, dx1, dy1, dw, dh;
    int32_t du, dv;
    uint32_t tr = 256, tg = 256, tb = 256, ta = 256;
    bool plain;

    if (!img || !img->px || w <= 0 || h <= 0 || GPU) return; /* no image path on hardware targets (unused) */
    src.x = 0;
    src.y = 0;
    src.w = img->w;
    src.h = img->h;
    if (opt) {
        if (opt->src.w > 0 && opt->src.h > 0) src = opt->src;
        tint = opt->tint;
        flags = opt->flags;
    }
    if (tint) {
        tr = vg__a256(VG_R(tint));
        tg = vg__a256(VG_G(tint));
        tb = vg__a256(VG_B(tint));
        ta = vg__a256(VG_A(tint));
        if (ta == 0) return;
    }

    dx0 = vg__px((float)x, G.sx, G.tx);
    dy0 = vg__px((float)y, G.sy, G.ty);
    dx1 = vg__px((float)(x + w), G.sx, G.tx);
    dy1 = vg__px((float)(y + h), G.sy, G.ty);
    dw = dx1 - dx0;
    dh = dy1 - dy0;
    if (dw <= 0 || dh <= 0) return;
    du = (int32_t)(((int64_t)src.w << 16) / dw);
    dv = (int32_t)(((int64_t)src.h << 16) / dh);
    plain = !(flags & ~VG_IMG_FLIP_X) && tint == 0;

    {
        int x0 = VG_MAX(dx0, G.cx0), x1 = VG_MIN(dx1, G.cx1);
        int y0 = VG_MAX(dy0, G.cy0), y1 = VG_MIN(dy1, G.cy1);
        float hw = (float)dw * 0.5f, hh = (float)dh * 0.5f;
        bool bilinear = (flags & VG_IMG_BILINEAR) != 0;
        for (int yy = y0; yy < y1; yy++) {
            uint32_t *row = G.t->px + yy * G.t->stride;
            int32_t v = (int32_t)(src.y << 16) + (yy - dy0) * dv + (bilinear ? dv / 2 - 32768 : dv / 2);
            int sy = (int)(v >> 16);
            float ny = ((float)(yy - dy0) + 0.5f - hh) / hh;
            if (!bilinear) sy = VG_CLAMP(sy, src.y, src.y + src.h - 1);
            for (int xx = x0; xx < x1; xx++) {
                int rel = (flags & VG_IMG_FLIP_X) ? (dx1 - 1 - xx) : (xx - dx0);
                int32_t u = (int32_t)(src.x << 16) + rel * du + (bilinear ? du / 2 - 32768 : du / 2);
                uint32_t p;
                if (bilinear) {
                    p = sample_bilinear(img, u, v, src.x, src.y, src.x + src.w, src.y + src.h);
                } else {
                    int sx = VG_CLAMP((int)(u >> 16), src.x, src.x + src.w - 1);
                    p = img->px[sy * img->w + sx];
                }
                if (plain) {
                    row[xx] = vg__blend_pm(row[xx], p);
                    continue;
                }
                if (flags & VG_IMG_GRAYSCALE) {
                    uint32_t l = ((((p >> 16) & 0xFFu) * 77u) + (((p >> 8) & 0xFFu) * 150u) + ((p & 0xFFu) * 29u)) >> 8;
                    p = (p & 0xFF000000u) | (l << 16) | (l << 8) | l;
                }
                if (flags & VG_IMG_SILHOUETTE) {
                    uint32_t a = p >> 24;
                    p = (a << 24) | (((VG_R(tint) * a) / 255u) << 16) | (((VG_G(tint) * a) / 255u) << 8) |
                        ((VG_B(tint) * a) / 255u);
                    if (ta < 256) p = tint_pm(p, 256, 256, 256, ta);
                } else if (tint) {
                    p = tint_pm(p, tr, tg, tb, ta);
                }
                if (flags & VG_IMG_OVAL_FADE) {
                    float nx = ((float)(xx - dx0) + 0.5f - hw) / hw;
                    float m = 1.0f - (nx * nx + ny * ny);
                    uint32_t f;
                    if (m <= 0.0f) continue;
                    f = m >= 0.45f ? 256u : (uint32_t)(vg_smoothstep(0.0f, 0.45f, m) * 256.0f);
                    p = tint_pm(p, 256, 256, 256, f);
                }
                if (flags & VG_IMG_ADDITIVE) {
                    row[xx] = vg__add(row[xx], p, 256);
                } else {
                    row[xx] = vg__blend_pm(row[xx], p);
                }
            }
        }
    }
}

void vg_image_draw_rot(const vg_image *img, int cx, int cy, int w, int h, float angle, vg_color tint)
{
    float pcx = ((float)(cx + G.tx)) * G.sx, pcy = ((float)(cy + G.ty)) * G.sy;
    float pw = (float)w * G.sx, ph = (float)h * G.sy;
    if (!img || !img->px || pw < 1.0f || ph < 1.0f || GPU) return;
    {
    float cs = vg_cosf(angle), sn = vg_sinf(angle);
    float ext_x = (vg_absf(cs) * pw + vg_absf(sn) * ph) * 0.5f;
    float ext_y = (vg_absf(sn) * pw + vg_absf(cs) * ph) * 0.5f;
    int x0 = VG_MAX(vg__floor_to_int(pcx - ext_x), G.cx0), x1 = VG_MIN(vg__floor_to_int(pcx + ext_x) + 1, G.cx1);
    int y0 = VG_MAX(vg__floor_to_int(pcy - ext_y), G.cy0), y1 = VG_MIN(vg__floor_to_int(pcy + ext_y) + 1, G.cy1);
    float kx = (float)img->w / pw, ky = (float)img->h / ph;
    uint32_t ta = tint ? vg__a256(VG_A(tint)) : 256u;
    uint32_t tr = tint ? vg__a256(VG_R(tint)) : 256u, tg = tint ? vg__a256(VG_G(tint)) : 256u,
             tb = tint ? vg__a256(VG_B(tint)) : 256u;
    for (int y = y0; y < y1; y++) {
        uint32_t *row = G.t->px + y * G.t->stride;
        float ry = (float)y + 0.5f - pcy;
        for (int x = x0; x < x1; x++) {
            float rx = (float)x + 0.5f - pcx;
            /* inverse rotation */
            float lx = rx * cs + ry * sn + pw * 0.5f;
            float ly = -rx * sn + ry * cs + ph * 0.5f;
            int sx, sy;
            uint32_t p;
            if (lx < 0.0f || ly < 0.0f || lx >= pw || ly >= ph) continue;
            sx = (int)(lx * kx);
            sy = (int)(ly * ky);
            if (sx >= img->w) sx = img->w - 1;
            if (sy >= img->h) sy = img->h - 1;
            p = img->px[sy * img->w + sx];
            if (tint) p = tint_pm(p, tr, tg, tb, ta);
            row[x] = vg__blend_pm(row[x], p);
        }
    }
    }
}

/* ── Effects ────────────────────────────────────────────────────────── */

/* A 256x256 tile of grain, built once; effects sample it at a random offset
 * per frame instead of hashing every pixel. */
static uint8_t g_noise_tex[256 * 256];
static bool g_noise_ready;

static const uint8_t *noise_tex(void)
{
    if (!g_noise_ready) {
        for (uint32_t i = 0; i < 256u * 256u; i++) g_noise_tex[i] = (uint8_t)(vg_hash32(i * 0x9E3779B9u + 7u) & 0xFFu);
        g_noise_ready = true;
    }
    return g_noise_tex;
}

static void px_rect(int x, int y, int w, int h, int *x0, int *y0, int *x1, int *y1)
{
    *x0 = VG_MAX(vg__px((float)x, G.sx, G.tx), G.cx0);
    *y0 = VG_MAX(vg__px((float)y, G.sy, G.ty), G.cy0);
    *x1 = VG_MIN(vg__px((float)(x + w), G.sx, G.tx), G.cx1);
    *y1 = VG_MIN(vg__px((float)(y + h), G.sy, G.ty), G.cy1);
}

void vg_fx_noise(int x, int y, int w, int h, float amount, uint32_t seed)
{
    int x0, y0, x1, y1;
    uint32_t a = (uint32_t)(vg_saturate(amount) * 256.0f);
    const uint8_t *tex = noise_tex();
    uint32_t ox = seed & 255u, oy = (seed >> 8) & 255u;
    if (a == 0) return;
    px_rect(x, y, w, h, &x0, &y0, &x1, &y1);
    if (GPU) {
        if (x1 > x0 && y1 > y0) vg__gpu->noise(x0, y0, x1, y1, a, ox, oy);
        return;
    }
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = G.t->px + yy * G.t->stride;
        const uint8_t *trow = tex + (((uint32_t)yy + oy) & 255u) * 256u;
        for (int xx = x0; xx < x1; xx++) {
            uint32_t v = trow[((uint32_t)xx + ox) & 255u];
            row[xx] = vg__blend(row[xx], v * 0x010101u, a);
        }
    }
}

static int scan_period(void) { return G.sy >= 0.75f ? 3 : 2; }

void vg_fx_scanlines(int x, int y, int w, int h, int alpha)
{
    int x0, y0, x1, y1;
    int per = scan_period();
    uint32_t keep = 256u - vg__a256((uint32_t)VG_CLAMP(alpha, 0, 255));
    px_rect(x, y, w, h, &x0, &y0, &x1, &y1);
    if (GPU) {
        if (x1 > x0 && y1 > y0 && keep < 256u) vg__gpu->scanlines(x0, y0, x1, y1, per, keep);
        return;
    }
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row;
        if (yy % per != 0) continue;
        row = G.t->px + yy * G.t->stride;
        for (int xx = x0; xx < x1; xx++) {
            uint32_t d = row[xx];
            uint32_t rb = ((d & 0xFF00FFu) * keep >> 8) & 0xFF00FFu;
            uint32_t g = ((d & 0x00FF00u) * keep >> 8) & 0x00FF00u;
            row[xx] = 0xFF000000u | rb | g;
        }
    }
}

void vg_fx_tint(vg_color c)
{
    uint32_t a = vg__a256(VG_A(c));
    if (a == 0) return;
    if (GPU) {
        vg__gpu->rect(G.cx0, G.cy0, G.cx1, G.cy1, vg__gc(c));
        return;
    }
    for (int yy = G.cy0; yy < G.cy1; yy++) {
        uint32_t *row = G.t->px + yy * G.t->stride;
        for (int xx = G.cx0; xx < G.cx1; xx++) row[xx] = vg__blend(row[xx], c, a);
    }
}

/* Per-column vignette weights, reused between calls. */
static uint16_t g_vig_col[4096];
static uint16_t g_vig_sq[513];

void vg_fx_post(const vg_post *p)
{
    int w = G.t->w, h = G.t->h;
    uint32_t tint_a = VG_A(p->tint);
    uint32_t noise_a = (uint32_t)(vg_saturate(p->noise) * 256.0f);
    int per = scan_period();
    uint32_t scan_keep = 256u - vg__a256((uint32_t)VG_CLAMP(p->scanline_alpha, 0, 255));
    uint32_t vs = (uint32_t)(vg_saturate(p->vignette) * 256.0f);
    const uint8_t *tex = noise_tex();
    uint32_t ox = p->seed & 255u, oy = (p->seed >> 8) & 255u;
    int x0 = G.cx0, x1 = VG_MIN(G.cx1, 4096);

    if (GPU) {
        if (tint_a) vg_fx_tint(p->tint);
        if (vs) vg__gpu->vignette(vg_saturate(p->vignette));
        if (p->scanline_alpha > 0) vg__gpu->scanlines(G.cx0, G.cy0, G.cx1, G.cy1, per, scan_keep);
        if (noise_a) vg__gpu->noise(G.cx0, G.cy0, G.cx1, G.cy1, noise_a, ox, oy);
        return;
    }
    if (!g_vig_sq[512]) {
        for (uint32_t i = 0; i <= 512u; i++) g_vig_sq[i] = (uint16_t)VG_MIN(i * i >> 8, 1024u);
    }
    for (int x = x0; x < x1; x++) {
        float nx = ((float)x + 0.5f) / (float)w * 2.0f - 1.0f;
        g_vig_col[x] = (uint16_t)(nx * nx * 128.0f);
    }
    if (tint_a) vg_fx_tint(p->tint);
    for (int y = G.cy0; y < G.cy1; y++) {
        uint32_t *row = G.t->px + y * G.t->stride;
        float ny = ((float)y + 0.5f) / (float)h * 2.0f - 1.0f;
        uint32_t vy = (uint32_t)(ny * ny * 128.0f);
        uint32_t row_keep = (p->scanline_alpha > 0 && (y % per) == 0) ? scan_keep : 256u;
        const uint8_t *trow = tex + (((uint32_t)y + oy) & 255u) * 256u;
        /* one multiply + one grey add per pixel:
         *   out = in * keep(vignette, scanline, noise) + grain */
        for (int x = x0; x < x1; x++) {
            uint32_t d = row[x];
            uint32_t dark = vs ? (g_vig_sq[g_vig_col[x] + vy] * vs) >> 8 : 0u;
            uint32_t keep = dark >= 256u ? 0u : 256u - dark;
            uint32_t grain = 0;
            keep = (keep * row_keep) >> 8;
            if (noise_a) {
                grain = ((uint32_t)trow[((uint32_t)x + ox) & 255u] * noise_a) >> 8;
                keep = (keep * (256u - noise_a)) >> 8;
            }
            row[x] = 0xFF000000u + ((((d & 0xFF00FFu) * keep) >> 8) & 0xFF00FFu) + ((((d & 0x00FF00u) * keep) >> 8) & 0x00FF00u) +
                     grain * 0x010101u;
        }
    }
}

void vg_fx_vignette(float strength, vg_color c)
{
    vg_post p;
    VG_UNUSED(c);
    vg_memset(&p, 0, sizeof p);
    p.vignette = strength;
    vg_fx_post(&p);
}

void vg_fx_grade_begin(float desaturate)
{
    /* only hardware targets need the colours desaturated up front */
    G.desat = GPU ? (uint32_t)(vg_saturate(desaturate) * 256.0f) : 0u;
}

void vg_fx_grade(int x, int y, int w, int h, float desaturate, vg_color grade, float contrast)
{
    /* grade + contrast are per-channel curves: bake them into tables */
    static uint8_t lut[3][256];
    int x0, y0, x1, y1;
    int ds = (int)(vg_saturate(desaturate) * 256.0f);
    int gm[3];
    int ct = (int)(contrast * 256.0f);
    if (GPU) {
        /* whatever vg_fx_grade_begin() already applied is not done twice */
        float left = vg_saturate(desaturate) - (float)G.desat / 256.0f;
        G.desat = 0;
        px_rect(x, y, w, h, &x0, &y0, &x1, &y1);
        if (x1 > x0 && y1 > y0) vg__gpu->grade(x0, y0, x1, y1, left > 0.004f ? left : 0.0f, grade, contrast);
        return;
    }
    gm[0] = (int)VG_R(grade) + 1;
    gm[1] = (int)VG_G(grade) + 1;
    gm[2] = (int)VG_B(grade) + 1;
    for (int c = 0; c < 3; c++) {
        for (int v = 0; v < 256; v++) {
            int o = 128 + ((((v * gm[c]) >> 8) - 128) * ct >> 8);
            lut[c][v] = (uint8_t)VG_CLAMP(o, 0, 255);
        }
    }
    px_rect(x, y, w, h, &x0, &y0, &x1, &y1);
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = G.t->px + yy * G.t->stride;
        for (int xx = x0; xx < x1; xx++) {
            uint32_t d = row[xx];
            int r = (int)((d >> 16) & 0xFFu), g = (int)((d >> 8) & 0xFFu), b = (int)(d & 0xFFu);
            int l = (r * 77 + g * 150 + b * 29) >> 8;
            r += ((l - r) * ds) >> 8;
            g += ((l - g) * ds) >> 8;
            b += ((l - b) * ds) >> 8;
            row[xx] = 0xFF000000u | ((uint32_t)lut[0][r] << 16) | ((uint32_t)lut[1][g] << 8) | (uint32_t)lut[2][b];
        }
    }
}

void vg_fx_tear(int y, int h, int max_shift, uint32_t seed)
{
    int x0, y0, x1, y1;
    int ms = (int)((float)max_shift * G.sx);
    static uint32_t tmp[4096];
    px_rect(0, y, G.vw, h, &x0, &y0, &x1, &y1);
    if (ms <= 0 || x1 - x0 > 4096) return;
    if (GPU) {
        if (y1 > y0) vg__gpu->tear(x0, y0, x1, y1, ms, seed);
        return;
    }
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = G.t->px + yy * G.t->stride;
        int shift = vg_tear_shift(seed, yy, ms);
        int n = x1 - x0;
        if (!shift) continue;
        vg_memcpy(tmp, row + x0, (size_t)n * 4u);
        for (int i = 0; i < n; i++) {
            int s = i - shift;
            row[x0 + i] = tmp[VG_CLAMP(s, 0, n - 1)];
        }
    }
}

/* ── Cylinder ───────────────────────────────────────────────────────── */

bool vg_cylinder_init(vg_cylinder *c, vg_arena *arena, int screen_w, int screen_h, int src_w, int src_h,
                      float fov_deg, float pan_range_deg)
{
    float focal, ppr;
    c->screen_w = screen_w;
    c->screen_h = screen_h;
    c->src_w = src_w;
    c->src_h = src_h;
    c->fov = fov_deg * VG_DEG2RAD;
    c->pan_range = pan_range_deg * VG_DEG2RAD;
    if (arena) { /* NULL arena: reuse the tables already in c */
        c->col_u = VG_NEW_ARRAY(arena, int32_t, screen_w);
        c->col_k = VG_NEW_ARRAY(arena, int32_t, screen_w);
    }
    if (!c->col_u || !c->col_k) return false;
    focal = ((float)screen_w * 0.5f) / vg_tanf(c->fov * 0.5f);
    ppr = (float)src_w / VG_PI; /* the panorama spans 180° */
    for (int x = 0; x < screen_w; x++) {
        float theta = vg_atanf(((float)x + 0.5f - (float)screen_w * 0.5f) / focal);
        c->col_u[x] = (int32_t)(theta * ppr * 65536.0f);
        c->col_k[x] = (int32_t)(vg_cosf(theta) * ((float)src_h / (float)screen_h) * 65536.0f);
    }
    return true;
}

void vg_cylinder_draw(const vg_cylinder *c, const vg_surface *src, vg_surface *dst, float pan, bool bilinear)
{
    /* The source column of each screen column depends only on the pan, so it
     * is resolved once per frame; the row squeeze cos(theta) <= 1 keeps every
     * sample inside the panorama vertically. */
    static int32_t ucol[4096];
    static uint32_t fcol[4096];
    float ppr = (float)c->src_w / VG_PI;
    int32_t centre = (int32_t)((VG_PI * 0.5f + vg_clampf(pan, -1.0f, 1.0f) * c->pan_range) * ppr * 65536.0f);
    int w = VG_MIN(VG_MIN(c->screen_w, dst->w), 4096), h = VG_MIN(c->screen_h, dst->h);
    int32_t half_src = (int32_t)(src->h << 15);
    int half_dst = h / 2;
    int maxu = src->w - 1, maxv = src->h - 1;
    if (dst->gpu) {
        if (!src->gpu) return; /* the panorama must be a target too */
        vg__gpu->bind(dst);
        vg__gpu->clip(0, 0, dst->w, dst->h);
        vg__gpu->cylinder(c, src, pan, bilinear);
        if (GPU) { /* back to whatever was bound */
            vg__gpu->bind(G.t);
            vg__gpu->clip(G.cx0, G.cy0, G.cx1, G.cy1);
        }
        return;
    }
    for (int x = 0; x < w; x++) {
        int32_t uf = centre + c->col_u[x];
        int u = (int)(uf >> 16);
        uint32_t f = (uint32_t)(uf >> 8) & 0xFFu;
        if (u < 0) {
            u = 0;
            f = 0;
        }
        if (u >= maxu) {
            u = maxu - 1;
            f = 255;
        }
        ucol[x] = u;
        fcol[x] = bilinear ? f : (f >= 128 ? 256u : 0u);
    }
    /* Tiles of 64 columns: within a tile neighbouring pixels read neighbouring
     * panorama rows, so the source stays in cache. */
    for (int tx = 0; tx < w; tx += 64) {
        int tx1 = VG_MIN(tx + 64, w);
        for (int y = 0; y < h; y++) {
            uint32_t *out = dst->px + y * dst->stride;
            int rel = y - half_dst;
            for (int x = tx; x < tx1; x++) {
                int v = (int)((half_src + rel * c->col_k[x]) >> 16);
                const uint32_t *sp;
                uint32_t fx = fcol[x], a, b;
                if ((unsigned)v > (unsigned)maxv) v = v < 0 ? 0 : maxv;
                sp = src->px + v * src->stride + ucol[x];
                a = sp[0];
                if (fx == 0) {
                    out[x] = a;
                    continue;
                }
                b = sp[1];
                if (fx >= 256u) {
                    out[x] = b;
                    continue;
                }
                out[x] = 0xFF000000u | ((((a & 0xFF00FFu) * (256u - fx) + (b & 0xFF00FFu) * fx) >> 8) & 0xFF00FFu) |
                         ((((a & 0x00FF00u) * (256u - fx) + (b & 0x00FF00u) * fx) >> 8) & 0x00FF00u);
            }
        }
    }
}

void vg_cylinder_unproject(const vg_cylinder *c, float pan, int sx, int sy, int *px, int *py)
{
    float focal = ((float)c->screen_w * 0.5f) / vg_tanf(c->fov * 0.5f);
    float ppr = (float)c->src_w / VG_PI;
    float theta = vg_atanf(((float)sx + 0.5f - (float)c->screen_w * 0.5f) / focal);
    float centre = VG_PI * 0.5f + vg_clampf(pan, -1.0f, 1.0f) * c->pan_range;
    *px = (int)((centre + theta) * ppr);
    *py = (int)((float)c->src_h * 0.5f +
                ((float)sy - (float)c->screen_h * 0.5f) * vg_cosf(theta) * ((float)c->src_h / (float)c->screen_h));
}
