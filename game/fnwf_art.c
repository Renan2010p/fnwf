/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — the cast, drawn entirely by code. Original designs.
 */
#include "fnwf_art.h"
#include "vg_font.h"
#include "vg_math.h"

typedef struct ctx {
    float cx, top, s;  /* local (u, v) → (cx + u*s, top + v*s) */
    float shear;       /* x offset per unit above the feet (running lean) */
    float light;
    float t;
    float jaw;
    bool flip;
    bool eyes_only;
    float hx, hy;      /* head offset (twitch / bob) */
    float stride;      /* -1..1 leg swing while walking */
} ctx;

/* ── Local-space helpers ────────────────────────────────────────────── */

static vg_vec2 P(const ctx *c, float u, float v)
{
    vg_vec2 p;
    float uu = u + c->shear * (100.0f - v);
    if (c->flip) uu = -uu;
    p.x = c->cx + uu * c->s;
    p.y = c->top + v * c->s;
    return p;
}

static vg_color L(const ctx *c, vg_color col)
{
    float f = 0.06f + 0.94f * c->light;
    return vg_shade(col, f);
}

static void ell(const ctx *c, float u, float v, float ru, float rv, vg_color col)
{
    vg_vec2 p;
    if (c->eyes_only) return;
    p = P(c, u, v);
    vg_ellipse_fill((int)p.x, (int)p.y, VG_MAX(1, (int)(ru * c->s)), VG_MAX(1, (int)(rv * c->s)), L(c, col));
}

static void poly(const ctx *c, const float (*uv)[2], int n, vg_color col)
{
    vg_vec2 pts[32];
    if (c->eyes_only) return;
    if (n > 32) n = 32;
    for (int i = 0; i < n; i++) pts[i] = P(c, uv[i][0], uv[i][1]);
    vg_poly_fill(pts, n, L(c, col));
}

#define POLY(c, col, ...)                                       \
    do {                                                        \
        static const float pts_[][2] = {__VA_ARGS__};           \
        poly((c), pts_, (int)(sizeof pts_ / sizeof pts_[0]), (col)); \
    } while (0)

static void limb(const ctx *c, float u0, float v0, float u1, float v1, float w, vg_color col)
{
    vg_vec2 a, b;
    vg_color lc;
    if (c->eyes_only) return;
    a = P(c, u0, v0);
    b = P(c, u1, v1);
    lc = L(c, col);
    vg_line_thick(a.x, a.y, b.x, b.y, w * c->s, lc);
    vg_circle_fill((int)a.x, (int)a.y, VG_MAX(1, (int)(w * 0.5f * c->s)), lc);
    vg_circle_fill((int)b.x, (int)b.y, VG_MAX(1, (int)(w * 0.5f * c->s)), lc);
}

static void seg(const ctx *c, float u0, float v0, float u1, float v1, float w, vg_color col)
{
    vg_vec2 a, b;
    if (c->eyes_only) return;
    a = P(c, u0, v0);
    b = P(c, u1, v1);
    vg_line_thick(a.x, a.y, b.x, b.y, VG_MAX(1.0f, w * c->s), L(c, col));
}

/* Ellipse arc as a polygon (for half-coloured helmets, hair...). */
static void arc_fill(const ctx *c, float u, float v, float ru, float rv, float a0, float a1, vg_color col)
{
    vg_vec2 pts[24];
    int n = 22;
    if (c->eyes_only) return;
    pts[0] = P(c, u, v);
    for (int i = 0; i <= n - 2; i++) {
        float a = a0 + (a1 - a0) * (float)i / (float)(n - 2);
        pts[i + 1] = P(c, u + vg_cosf(a) * ru, v + vg_sinf(a) * rv);
    }
    vg_poly_fill(pts, n, L(c, col));
}

/* Emissive eye: soft glow + bright core + pupil. Visible in the dark. */
static void eye(const ctx *c, float u, float v, float r, vg_color glow, float intensity)
{
    vg_vec2 p = P(c, u, v);
    int pr = VG_MAX(1, (int)(r * c->s));
    float halo = intensity * (1.0f - 0.75f * c->light); /* the glow matters in the dark */
    if (intensity <= 0.0f) return;
    vg_glow((int)p.x, (int)p.y, pr * 4, pr * 3, vg_fade(glow, (int)(160.0f * halo)), true);
    vg_ellipse_fill((int)p.x, (int)p.y, pr, pr, vg_fade(vg_mix(glow, VG_WHITE, 0.25f), (int)(255.0f * intensity)));
    vg_ellipse_fill((int)p.x, (int)p.y, VG_MAX(1, pr * 2 / 5), VG_MAX(1, pr * 3 / 5),
                    vg_fade(VG_RGB(20, 10, 10), (int)(230.0f * intensity)));
    vg_ellipse_fill((int)p.x - pr / 3, (int)p.y - pr / 3, VG_MAX(1, pr / 4), VG_MAX(1, pr / 4),
                    vg_fade(VG_WHITE, (int)(220.0f * intensity)));
}

static void shadow(const ctx *c, float w)
{
    vg_vec2 p;
    if (c->eyes_only) return;
    p = P(c, 0.0f, 99.0f);
    vg_ellipse_fill((int)p.x, (int)p.y, (int)(w * c->s), VG_MAX(1, (int)(3.0f * c->s)), VG_RGBA(0, 0, 0, 120));
}

/* Teeth row between u0..u1 at v, n teeth of height h. */
static void teeth(const ctx *c, float u0, float u1, float v, float h, int n, bool down, vg_color col)
{
    float w = (u1 - u0) / (float)n;
    for (int i = 0; i < n; i++) {
        float a = u0 + w * (float)i;
        float pts[3][2];
        pts[0][0] = a;
        pts[0][1] = v;
        pts[1][0] = a + w;
        pts[1][1] = v;
        pts[2][0] = a + w * 0.5f;
        pts[2][1] = v + (down ? h : -h);
        poly(c, (const float(*)[2])pts, 3, col);
    }
}

/* ── Cedro: the bear boss ───────────────────────────────────────────── */

static const vg_color CEDRO_FUR = VG_RGB(128, 86, 52);
static const vg_color CEDRO_FUR_D = VG_RGB(92, 60, 36);
static const vg_color CEDRO_MUZZLE = VG_RGB(198, 160, 116);
static const vg_color CEDRO_SUIT = VG_RGB(54, 48, 52);
static const vg_color CEDRO_SUIT_D = VG_RGB(36, 32, 36);
static const vg_color CEDRO_HAT = VG_RGB(26, 24, 28);

static void cedro_head(const ctx *c0, bool lit_eyes)
{
    ctx cc = *c0;
    ctx *c = &cc;
    c->cx += c->hx * c->s;
    c->top += c->hy * c->s;
    /* ears */
    ell(c, -14, 10, 6.5f, 6.5f, CEDRO_FUR_D);
    ell(c, 14, 10, 6.5f, 6.5f, CEDRO_FUR_D);
    ell(c, -14, 10, 3.5f, 3.5f, VG_RGB(150, 100, 90));
    ell(c, 14, 10, 3.5f, 3.5f, VG_RGB(150, 100, 90));
    /* skull */
    ell(c, 0, 22, 18, 15.5f, CEDRO_FUR);
    ell(c, -5, 16, 8, 5, vg_shade(CEDRO_FUR, 1.12f));
    /* muzzle and jaw */
    if (c->jaw > 0.02f) {
        float j = c->jaw * 9.0f;
        ell(c, 0, 33 + j * 0.5f, 9, 4 + j * 0.6f, VG_RGB(20, 6, 6));
        teeth(c, -7, 7, 30.5f, 2.6f, 7, true, VG_RGB(225, 218, 200));
        teeth(c, -6.5f, 6.5f, 36.0f + j, 2.6f, 6, false, VG_RGB(225, 218, 200));
        ell(c, 0, 37 + j, 9, 3.5f, CEDRO_MUZZLE);
    }
    ell(c, 0, 28, 10.5f, 7, CEDRO_MUZZLE);
    ell(c, 0, 24.5f, 3.8f, 2.6f, VG_RGB(32, 22, 20));
    ell(c, -1, 23.8f, 1.2f, 0.7f, VG_RGB(120, 110, 110));
    if (c->jaw <= 0.02f) seg(c, -4, 31.5f, 4, 31.5f, 0.8f, VG_RGB(60, 40, 30));
    /* scowl */
    limb(c, -12, 14.5f, -4, 17.2f, 2.4f, VG_RGB(40, 26, 18));
    limb(c, 12, 14.5f, 4, 17.2f, 2.4f, VG_RGB(40, 26, 18));
    if (lit_eyes) {
        float blink = vg_fmodf(c->t, 4.3f) > 4.15f ? 0.15f : 1.0f;
        eye(c, -7, 19.5f, 2.5f, VG_RGB(255, 168, 40), blink);
        eye(c, 7, 19.5f, 2.5f, VG_RGB(255, 168, 40), blink);
    }
    /* fedora */
    ell(c, 0, 9.5f, 25, 4.4f, CEDRO_HAT);
    POLY(c, CEDRO_HAT, {-14, 9}, {-12, -5}, {-4, -7}, {0, -5}, {4, -7}, {12, -5}, {14, 9});
    POLY(c, VG_RGB(146, 26, 32), {-13.6f, 8.2f}, {-13.1f, 4.0f}, {13.1f, 4.0f}, {13.6f, 8.2f});
    seg(c, -11, -3.5f, -12.5f, 7, 0.8f, VG_RGB(60, 58, 64));
    /* cigar with a live ember */
    if (c->jaw <= 0.02f) {
        vg_vec2 tip = P(c, 18.0f, 33.4f);
        float flick = 0.7f + 0.3f * vg_sinf(c->t * 7.0f) * vg_sinf(c->t * 3.1f);
        limb(c, 5, 31, 17, 33, 2.8f, VG_RGB(112, 70, 40));
        seg(c, 12, 32.2f, 12.4f, 33.6f, 2.9f, VG_RGB(170, 40, 40));
        vg_glow((int)tip.x, (int)tip.y, (int)(5.0f * c->s), (int)(5.0f * c->s), VG_RGBA(255, 110, 30, (int)(200 * flick)), true);
        vg_circle_fill((int)tip.x, (int)tip.y, VG_MAX(1, (int)(1.4f * c->s)), VG_RGB(255, 170, 70));
        if (!c->eyes_only) {
            for (int i = 0; i < 6; i++) {
                float ph = vg_fmodf(c->t * 0.3f + (float)i / 6.0f, 1.0f);
                vg_vec2 sp = P(c, 18.5f + vg_sinf(ph * 7.0f + (float)i) * (1.0f + ph * 3.0f), 31.0f - ph * 22.0f);
                vg_glow((int)sp.x, (int)sp.y, (int)((1.5f + ph * 3.5f) * c->s), (int)((1.2f + ph * 2.5f) * c->s),
                        VG_RGBA(170, 170, 180, (int)(55.0f * (1.0f - ph) * (0.2f + c->light))), false);
            }
        }
    }
}

static void draw_cedro(ctx *c, fnwf_pose pose)
{
    bool awake = pose != POSE_SLUMP;
    shadow(c, 30);
    /* legs and shoes */
    limb(c, -10, 70, -11 + c->stride * 6, 95, 11, CEDRO_SUIT_D);
    limb(c, 10, 70, 11 - c->stride * 6, 95, 11, CEDRO_SUIT_D);
    ell(c, -12 + c->stride * 6, 97, 8, 3.2f, VG_RGB(18, 16, 18));
    ell(c, 12 - c->stride * 6, 97, 8, 3.2f, VG_RGB(18, 16, 18));
    /* arms behind the jacket edges */
    limb(c, -26, 40, -32 - c->stride * 3, 61, 10, CEDRO_SUIT_D);
    limb(c, -32 - c->stride * 3, 61, -29 - c->stride * 5, 74, 9, CEDRO_SUIT_D);
    limb(c, 26, 40, 32 + c->stride * 3, 61, 10, CEDRO_SUIT_D);
    limb(c, 32 + c->stride * 3, 61, 29 + c->stride * 5, 74, 9, CEDRO_SUIT_D);
    ell(c, -29 - c->stride * 5, 77, 6, 5, CEDRO_FUR);
    ell(c, 29 + c->stride * 5, 77, 6, 5, CEDRO_FUR);
    /* jacket */
    POLY(c, CEDRO_SUIT, {-27, 36}, {27, 36}, {23, 74}, {-23, 74});
    if (!c->eyes_only) {
        for (int i = -3; i <= 3; i++) {
            float u = (float)i * 6.5f;
            seg(c, u, 37, u * 0.85f, 73, 0.5f, VG_RGB(78, 70, 76));
        }
    }
    POLY(c, VG_RGB(214, 204, 186), {-8, 36}, {8, 36}, {0, 57});
    POLY(c, VG_RGB(150, 28, 34), {-2.5f, 38}, {2.5f, 38}, {3.6f, 53}, {0, 58}, {-3.6f, 53});
    POLY(c, CEDRO_SUIT_D, {-8, 36}, {-15, 38}, {-2, 58});
    POLY(c, CEDRO_SUIT_D, {8, 36}, {15, 38}, {2, 58});
    POLY(c, VG_RGB(220, 214, 200), {14, 43}, {20, 43}, {17, 46});
    ell(c, 0, 62, 1.2f, 1.2f, VG_RGB(20, 20, 20));
    ell(c, 0, 68, 1.2f, 1.2f, VG_RGB(20, 20, 20));
    ell(c, 0, 35, 10, 4, CEDRO_FUR_D);
    if (pose == POSE_SLUMP) {
        c->hy = 6.0f;
        c->hx = -2.0f;
    }
    cedro_head(c, awake);
}

/* ── Eser: the split enforcer ───────────────────────────────────────── */

static const vg_color ESER_BLUE = VG_RGB(36, 74, 214);
static const vg_color ESER_BLACK = VG_RGB(30, 30, 36);
static const vg_color ESER_METAL = VG_RGB(96, 102, 116);
static const vg_color ESER_GLOW = VG_RGB(70, 230, 255);

static void eser_head(const ctx *c0, bool lit)
{
    ctx cc = *c0;
    ctx *c = &cc;
    c->cx += c->hx * c->s;
    c->top += c->hy * c->s;
    /* crest */
    POLY(c, ESER_BLUE, {-2, 6}, {3, -6}, {9, -9}, {7, -2}, {12, -4}, {7, 7});
    /* helmet halves */
    arc_fill(c, 0, 18, 13, 13.5f, VG_PI * 0.5f, VG_PI * 1.5f, ESER_BLACK);
    arc_fill(c, 0, 18, 13, 13.5f, -VG_PI * 0.5f, VG_PI * 0.5f, ESER_BLUE);
    ell(c, 5, 11, 4, 2.4f, vg_shade(ESER_BLUE, 1.35f));
    /* jaw plate */
    {
        float j = c->jaw * 8.0f;
        if (j > 0.2f) {
            POLY(c, VG_RGB(12, 8, 10), {-8, 24}, {8, 24}, {7, 34}, {-7, 34});
            teeth(c, -7, 7, 24, 2.4f, 6, true, VG_RGB(200, 210, 220));
        }
        {
            float pts[4][2] = {{-8, 24 + j}, {8, 24 + j}, {6, 31 + j}, {-6, 31 + j}};
            poly(c, (const float(*)[2])pts, 4, ESER_METAL);
        }
        if (j > 0.2f) teeth(c, -6, 6, 24 + j, 2.4f, 5, false, VG_RGB(200, 210, 220));
        seg(c, -5, 27.5f + j, 5, 27.5f + j, 0.6f, VG_RGB(50, 54, 62));
    }
    /* visor */
    POLY(c, VG_RGB(8, 8, 12), {-12, 14}, {12, 14}, {11, 21}, {-11, 21});
    if (lit) {
        float scan = vg_sinf(c->t * 2.2f) * 7.0f;
        vg_vec2 a = P(c, -9.5f, 17.5f), b = P(c, 9.5f, 17.5f), m = P(c, scan, 17.5f);
        float k = vg_fmodf(c->t, 5.1f) > 4.95f ? 0.2f : 1.0f;
        vg_glow((int)m.x, (int)m.y, (int)(16.0f * c->s), (int)(6.0f * c->s), vg_fade(ESER_GLOW, (int)(170 * k)), true);
        vg_line_thick(a.x, a.y, b.x, b.y, VG_MAX(1.0f, 1.8f * c->s), vg_fade(ESER_GLOW, (int)(230 * k)));
        vg_circle_fill((int)m.x, (int)m.y, VG_MAX(1, (int)(1.6f * c->s)), vg_fade(VG_WHITE, (int)(255 * k)));
    }
    /* antenna with a blinking tip */
    seg(c, 8, 7, 12, -6, 0.9f, ESER_METAL);
    if (vg_fmodf(c->t, 1.2f) < 0.5f) {
        vg_vec2 tip = P(c, 12, -6);
        vg_glow((int)tip.x, (int)tip.y, (int)(4 * c->s), (int)(4 * c->s), VG_RGBA(255, 40, 40, 200), true);
    }
}

static void draw_eser(ctx *c, fnwf_pose pose)
{
    bool awake = pose != POSE_SLUMP;
    shadow(c, 24);
    limb(c, -9, 66, -10 + c->stride * 6, 95, 10, ESER_BLACK);
    limb(c, 9, 66, 10 - c->stride * 6, 95, 10, ESER_BLUE);
    ell(c, -9.5f + c->stride * 3, 81, 4, 3, ESER_METAL);
    ell(c, 9.5f - c->stride * 3, 81, 4, 3, ESER_METAL);
    ell(c, -11 + c->stride * 6, 97, 8, 3.4f, VG_RGB(20, 20, 24));
    ell(c, 11 - c->stride * 6, 97, 8, 3.4f, VG_RGB(24, 36, 90));
    POLY(c, VG_RGB(52, 56, 64), {-14, 61}, {14, 61}, {13, 70}, {-13, 70});
    /* arms: left hangs, right points down at you */
    limb(c, -27, 40, -31, 59, 8, ESER_BLACK);
    limb(c, -31, 59, -29, 74, 7, ESER_METAL);
    ell(c, -29, 77, 4.6f, 4.6f, ESER_BLACK);
    limb(c, 27, 40, 34, 57, 8, ESER_BLUE);
    limb(c, 34, 57, 40, 68, 7, ESER_METAL);
    limb(c, 40, 68, 38, 76, 2.2f, ESER_BLACK);
    limb(c, 40, 68, 43, 75, 2.0f, ESER_BLACK);
    /* torso halves */
    POLY(c, ESER_BLACK, {-24, 34}, {0, 34}, {0, 64}, {-16, 64});
    POLY(c, ESER_BLUE, {0, 34}, {24, 34}, {16, 64}, {0, 64});
    POLY(c, vg_shade(ESER_BLUE, 1.25f), {3, 37}, {20, 37}, {17, 46}, {3, 46});
    POLY(c, VG_RGB(46, 46, 54), {-20, 37}, {-3, 37}, {-3, 46}, {-17, 46});
    seg(c, 0, 34, 0, 64, 1.0f, ESER_METAL);
    for (int i = 0; i < 3; i++) seg(c, -12, 51.0f + (float)i * 4.0f, 12, 51.0f + (float)i * 4.0f, 0.6f, VG_RGB(20, 22, 30));
    if (awake) {
        vg_vec2 core = P(c, 0, 44);
        float pulse = 0.6f + 0.4f * vg_sinf(c->t * 3.0f);
        vg_glow((int)core.x, (int)core.y, (int)(7 * c->s), (int)(7 * c->s), vg_fade(ESER_GLOW, (int)(140 * pulse)), true);
        vg_circle_fill((int)core.x, (int)core.y, VG_MAX(1, (int)(1.8f * c->s)), vg_fade(ESER_GLOW, (int)(255 * pulse)));
    }
    ell(c, -25, 36, 8.5f, 6, ESER_BLACK);
    ell(c, 25, 36, 8.5f, 6, ESER_BLUE);
    POLY(c, ESER_METAL, {-4, 28}, {4, 28}, {5, 35}, {-5, 35});
    if (pose == POSE_SLUMP) {
        c->hy = 5.0f;
        c->hx = 2.0f;
    }
    eser_head(c, awake);
}

/* ── Alice: the porcelain hacker ────────────────────────────────────── */

static const vg_color ALICE_DRESS = VG_RGB(214, 96, 160);
static const vg_color ALICE_SKIN = VG_RGB(238, 228, 228);
static const vg_color ALICE_HAIR = VG_RGB(72, 46, 100);
static const vg_color ALICE_PHONES = VG_RGB(70, 210, 232);
static const vg_color ALICE_GLOW = VG_RGB(255, 80, 190);

static void alice_head(const ctx *c0, bool lit)
{
    ctx cc = *c0;
    ctx *c = &cc;
    c->cx += c->hx * c->s;
    c->top += c->hy * c->s;
    ell(c, 0, 21, 17.5f, 18.5f, ALICE_HAIR);           /* back hair */
    POLY(c, ALICE_HAIR, {-17, 22}, {-19, 40}, {-11, 34}, {-9, 22});
    POLY(c, ALICE_HAIR, {17, 22}, {19, 40}, {11, 34}, {9, 22});
    ell(c, 0, 23, 13.5f, 14.5f, ALICE_SKIN);           /* face */
    ell(c, -8, 28, 3, 2, VG_RGBA(255, 130, 170, 160)); /* cheeks */
    ell(c, 8, 28, 3, 2, VG_RGBA(255, 130, 170, 160));
    /* marionette seams */
    seg(c, -4.5f, 30.5f, -5, 36, 0.5f, VG_RGB(150, 130, 140));
    seg(c, 4.5f, 30.5f, 5, 36, 0.5f, VG_RGB(150, 130, 140));
    if (c->jaw > 0.02f) {
        float j = c->jaw * 7.0f;
        ell(c, 0, 31 + j * 0.5f, 6, 2 + j * 0.7f, VG_RGB(40, 0, 14));
        teeth(c, -5, 5, 29.5f, 1.8f, 6, true, VG_RGB(250, 246, 240));
        teeth(c, -4.5f, 4.5f, 32.5f + j, 1.8f, 5, false, VG_RGB(250, 246, 240));
    } else {
        ell(c, 0, 31, 2.2f, 1.0f, VG_RGB(170, 40, 90));
    }
    /* big doll eyes */
    ell(c, -6, 23, 4.2f, 4.8f, VG_RGB(250, 250, 255));
    ell(c, 6, 23, 4.2f, 4.8f, VG_RGB(250, 250, 255));
    if (lit) {
        eye(c, -6, 23.5f, 2.6f, ALICE_GLOW, 1.0f);
        eye(c, 6, 23.5f, 2.6f, ALICE_GLOW, 1.0f);
    }
    seg(c, -10, 18, -3, 17.5f, 0.6f, VG_RGB(40, 20, 50));
    seg(c, 10, 18, 3, 17.5f, 0.6f, VG_RGB(40, 20, 50));
    /* bangs */
    POLY(c, ALICE_HAIR, {-14.5f, 18}, {-13, 9}, {-6, 5.5f}, {6, 5.5f}, {13, 9}, {14.5f, 18}, {10, 12.5f}, {5, 15.5f},
         {0, 12}, {-5, 15.5f}, {-10, 12.5f});
    /* headphones */
    if (!c->eyes_only) {
        for (int i = 0; i < 10; i++) {
            float a0 = VG_PI + VG_PI * (float)i / 10.0f, a1 = VG_PI + VG_PI * (float)(i + 1) / 10.0f;
            seg(c, vg_cosf(a0) * 16.5f, 21 + vg_sinf(a0) * 18.0f, vg_cosf(a1) * 16.5f, 21 + vg_sinf(a1) * 18.0f, 2.4f,
                VG_RGB(40, 44, 56));
        }
    }
    ell(c, -16.5f, 23, 4, 6, ALICE_PHONES);
    ell(c, 16.5f, 23, 4, 6, ALICE_PHONES);
    ell(c, -16.5f, 23, 2, 3.5f, VG_RGB(30, 60, 70));
    ell(c, 16.5f, 23, 2, 3.5f, VG_RGB(30, 60, 70));
    /* bow */
    POLY(c, VG_RGB(240, 84, 150), {-9, 5}, {-17, -1}, {-16, 9});
    POLY(c, VG_RGB(240, 84, 150), {-9, 5}, {-2, -2}, {-3, 9});
    ell(c, -9, 5, 2, 2, VG_RGB(200, 50, 110));
}

static void draw_alice(ctx *c, fnwf_pose pose)
{
    bool awake = pose != POSE_SLUMP;
    if (pose == POSE_CRAWL) {
        /* coming through the duct face-first: hands planted, body behind */
        ell(c, 0, 62, 20, 9, vg_shade(ALICE_DRESS, 0.6f));
        limb(c, -14, 50, -26, 70, 4.5f, ALICE_SKIN);
        limb(c, 14, 50, 26, 70, 4.5f, ALICE_SKIN);
        for (int f = -1; f <= 1; f++) {
            limb(c, -26, 70, -30.0f + (float)f * 3.0f, 75, 1.4f, ALICE_SKIN);
            limb(c, 26, 70, 30.0f + (float)f * 3.0f, 75, 1.4f, ALICE_SKIN);
        }
        ell(c, 0, 52, 11, 4, VG_RGB(235, 230, 240));
        c->top += 18.0f * c->s;
        alice_head(c, awake);
        return;
    }
    shadow(c, 20);
    /* striped stockings */
    for (int side = -1; side <= 1; side += 2) {
        float sw = -(float)side * c->stride * 5.0f; /* swing grows toward the foot */
        for (int k = 0; k < 6; k++) {
            float v0 = 70.0f + (float)k * 4.2f;
            float a = sw * (float)k / 6.0f, b = sw * (float)(k + 1) / 6.0f;
            limb(c, (float)side * 6.0f + a, v0, (float)side * 6.5f + b, v0 + 4.0f, 5, (k & 1) ? ALICE_DRESS : VG_RGB(240, 236, 244));
        }
        ell(c, (float)side * 7.0f + sw, 97, 5, 3, VG_RGB(24, 18, 26));
    }
    /* long arms */
    limb(c, -11, 42, -22, 60, 4.5f, ALICE_SKIN);
    limb(c, -22, 60, -25, 79, 4.0f, ALICE_SKIN);
    limb(c, 11, 42, 22, 60, 4.5f, ALICE_SKIN);
    limb(c, 22, 60, 25, 79, 4.0f, ALICE_SKIN);
    for (int f = -1; f <= 1; f++) {
        limb(c, -25, 79, -25.0f + (float)f * 2.0f, 85, 1.3f, ALICE_SKIN);
        limb(c, 25, 79, 25.0f + (float)f * 2.0f, 85, 1.3f, ALICE_SKIN);
    }
    ell(c, -22, 60, 2.2f, 2.2f, VG_RGB(180, 160, 170)); /* ball joints */
    ell(c, 22, 60, 2.2f, 2.2f, VG_RGB(180, 160, 170));
    /* dress */
    POLY(c, ALICE_DRESS, {-11, 39}, {11, 39}, {23, 72}, {-23, 72});
    POLY(c, VG_RGB(244, 240, 246), {-23, 72}, {-19, 75}, {-15, 72}, {-11, 75}, {-7, 72}, {-3, 75}, {1, 72}, {5, 75},
         {9, 72}, {13, 75}, {17, 72}, {21, 75}, {23, 72}, {22, 70}, {-22, 70});
    POLY(c, VG_RGB(180, 70, 130), {-3, 52}, {0, 49}, {3, 52}, {0, 56}); /* heart */
    ell(c, 0, 40, 10, 3.8f, VG_RGB(240, 236, 244));
    if (pose == POSE_SLUMP) {
        c->hy = 5.0f;
        c->hx = -3.0f;
    }
    alice_head(c, awake);
}

/* ── Sonk: the sprinting jackal ─────────────────────────────────────── */

static const vg_color SONK_FUR = VG_RGB(42, 158, 140);
static const vg_color SONK_FUR_D = VG_RGB(28, 112, 100);
static const vg_color SONK_BELLY = VG_RGB(232, 216, 172);
static const vg_color SONK_SCARF = VG_RGB(234, 122, 40);
static const vg_color SONK_SHOE = VG_RGB(204, 40, 40);

static void sonk_head(const ctx *c0, bool lit)
{
    ctx cc = *c0;
    ctx *c = &cc;
    c->cx += c->hx * c->s;
    c->top += c->hy * c->s;
    /* ears: left tall, right torn and bent */
    POLY(c, SONK_FUR_D, {-12, 16}, {-4, 11}, {-13, -10});
    POLY(c, VG_RGB(220, 130, 140), {-10.5f, 13}, {-6, 11}, {-11.5f, -4});
    POLY(c, SONK_FUR_D, {12, 16}, {4, 11}, {13, -1}, {17, 2});
    POLY(c, VG_RGB(220, 130, 140), {10.5f, 13}, {6, 11}, {12.5f, 2});
    ell(c, 0, 21, 12.5f, 11.5f, SONK_FUR);
    POLY(c, SONK_FUR_D, {-3, 11}, {0, 16}, {3, 11}); /* forehead stripe */
    POLY(c, SONK_FUR_D, {-8, 12}, {-6, 15}, {-4, 12});
    /* snout */
    POLY(c, SONK_BELLY, {-7, 23}, {7, 23}, {4, 34}, {-4, 34});
    if (c->jaw > 0.02f) {
        float j = c->jaw * 8.0f;
        POLY(c, VG_RGB(60, 6, 10), {-7, 28}, {7, 28}, {5, 32}, {-5, 32});
        {
            float pts[4][2] = {{-7, 28}, {7, 28}, {4, 34 + j}, {-4, 34 + j}};
            poly(c, (const float(*)[2])pts, 4, VG_RGB(70, 8, 14));
        }
        teeth(c, -6.5f, 6.5f, 28, 2.4f, 7, true, VG_RGB(252, 248, 236));
        teeth(c, -4, 4, 34 + j, 2.0f, 4, false, VG_RGB(252, 248, 236));
    } else {
        /* the grin */
        POLY(c, VG_RGB(60, 6, 10), {-8, 28}, {8, 28}, {5, 31}, {-5, 31});
        teeth(c, -7.5f, 7.5f, 28, 1.8f, 8, true, VG_RGB(252, 248, 236));
    }
    ell(c, 0, 33.5f, 2.4f, 1.8f, VG_RGB(20, 20, 24));
    if (lit) {
        eye(c, -5, 19, 2.3f, VG_RGB(255, 228, 70), 1.0f);
        eye(c, 5, 19, 2.3f, VG_RGB(255, 228, 70), 1.0f);
    }
    seg(c, -9, 15.5f, -2.5f, 17.5f, 1.2f, SONK_FUR_D);
    seg(c, 9, 15.5f, 2.5f, 17.5f, 1.2f, SONK_FUR_D);
}

static void draw_sonk(ctx *c, fnwf_pose pose)
{
    bool awake = pose != POSE_SLUMP;
    float stride = pose == POSE_RUN ? vg_sinf(c->t * 16.0f) : 0.0f;
    if (pose == POSE_RUN) c->shear = 0.28f;
    shadow(c, 22);
    /* tail */
    POLY(c, SONK_FUR_D, {8, 62}, {24, 56}, {33, 44}, {35, 36}, {28, 44}, {14, 54});
    POLY(c, SONK_BELLY, {33, 44}, {35, 36}, {30, 40});
    /* digitigrade legs + sneakers */
    for (int side = -1; side <= 1; side += 2) {
        float sw = (float)side * stride * 7.0f;
        float u = (float)side * 8.0f;
        limb(c, u, 66, u + (float)side * 3.0f + sw, 82, 6.5f, SONK_FUR);
        limb(c, u + (float)side * 3.0f + sw, 82, u + sw * 1.4f, 95, 5, SONK_FUR_D);
        ell(c, u + sw * 1.4f + (float)side * 1.5f, 96.5f, 8, 4, SONK_SHOE);
        seg(c, u + sw * 1.4f - 6.0f + (float)side * 1.5f, 98.5f, u + sw * 1.4f + 7.0f + (float)side * 1.5f, 98.5f, 1.4f,
            VG_RGB(240, 240, 240));
    }
    /* arms */
    limb(c, -14, 42, -20.0f - stride * 6.0f, 56, 5, SONK_FUR);
    limb(c, -20.0f - stride * 6.0f, 56, -18.0f - stride * 8.0f, 68, 4.5f, SONK_FUR_D);
    limb(c, 14, 42, 20.0f + stride * 6.0f, 56, 5, SONK_FUR);
    limb(c, 20.0f + stride * 6.0f, 56, 18.0f + stride * 8.0f, 68, 4.5f, SONK_FUR_D);
    ell(c, -18.0f - stride * 8.0f, 70, 3.4f, 3.4f, VG_RGB(240, 240, 240));
    ell(c, 18.0f + stride * 8.0f, 70, 3.4f, 3.4f, VG_RGB(240, 240, 240));
    /* torso */
    POLY(c, SONK_FUR, {-14, 37}, {14, 37}, {11, 68}, {-11, 68});
    ell(c, 0, 54, 8, 12, SONK_BELLY);
    /* scarf, fluttering */
    {
        float fl = vg_sinf(c->t * (pose == POSE_RUN ? 18.0f : 4.0f)) * 3.0f;
        float pts[5][2] = {{8, 36}, {26, 36 + fl}, {30, 42 + fl}, {24, 40 + fl * 0.5f}, {8, 40}};
        poly(c, (const float(*)[2])pts, 5, vg_shade(SONK_SCARF, 0.85f));
        ell(c, 0, 37, 12.5f, 4, SONK_SCARF);
    }
    if (pose == POSE_SLUMP) {
        c->hy = 5.0f;
        c->hx = 2.5f;
    }
    sonk_head(c, awake);
}

/* ── Renan: the night guard ─────────────────────────────────────────── */

static void draw_renan(ctx *c)
{
    const vg_color skin = VG_RGB(214, 170, 130), shirt = VG_RGB(52, 82, 150), cap = VG_RGB(28, 40, 86);
    shadow(c, 20);
    limb(c, -7, 68, -8 + c->stride * 5, 95, 8, VG_RGB(30, 32, 40));
    limb(c, 7, 68, 8 - c->stride * 5, 95, 8, VG_RGB(30, 32, 40));
    limb(c, -17, 40, -21, 70, 7, shirt);
    limb(c, 17, 40, 21, 70, 7, shirt);
    ell(c, -21, 72, 3.6f, 3.6f, skin);
    ell(c, 21, 72, 3.6f, 3.6f, skin);
    POLY(c, shirt, {-18, 36}, {18, 36}, {15, 70}, {-15, 70});
    POLY(c, VG_RGB(232, 196, 60), {7, 44}, {12, 44}, {12, 49}, {9.5f, 51}, {7, 49}); /* badge */
    seg(c, 0, 37, 0, 70, 0.6f, VG_RGB(30, 50, 100));
    ell(c, 0, 22, 11, 13, skin);
    ell(c, 0, 13, 11.5f, 5, VG_RGB(40, 26, 18)); /* hair */
    ell(c, -5, 22, 1.5f, 1.8f, VG_RGB(30, 20, 16));
    ell(c, 5, 22, 1.5f, 1.8f, VG_RGB(30, 20, 16));
    seg(c, -3, 29, 3, 29, 0.8f, VG_RGB(120, 70, 60));
    POLY(c, cap, {-12, 13}, {-10, 4}, {10, 4}, {12, 13});
    POLY(c, cap, {-12, 13}, {16, 13}, {15, 15.5f}, {-12, 15.5f});
    ell(c, 0, 8.5f, 2.2f, 2.2f, VG_RGB(232, 196, 60));
}

/* ── Public ─────────────────────────────────────────────────────────── */

static void draw_with(fnwf_char who, fnwf_pose pose, ctx *c, const fnwf_look *look)
{
    c->light = look ? vg_saturate(look->light) : 1.0f;
    c->t = look ? look->t : 0.0f;
    c->jaw = look ? look->jaw : 0.0f;
    c->flip = look ? look->flip : false;
    c->eyes_only = look ? look->eyes_only : false;
    c->shear = 0.0f;
    c->hx = 0.0f;
    c->hy = vg_sinf(c->t * 1.3f) * 0.4f;
    c->stride = 0.0f;
    if (pose == POSE_WALK) {
        /* heavy animatronic gait: legs swing, body bobs and sways */
        c->stride = vg_sinf(c->t * 6.5f);
        c->shear = 0.02f * c->stride;
        c->top += vg_absf(c->stride) * -1.4f * c->s;
        c->hx = c->stride * 0.8f;
    }
    if (look && look->twitch > 0.0f) {
        float k = look->twitch;
        c->hx += vg_sinf(c->t * 41.0f) * 1.6f * k;
        c->hy += vg_sinf(c->t * 37.0f + 1.0f) * 1.2f * k;
    }
    switch (who) {
    case CHAR_CEDRO: draw_cedro(c, pose); break;
    case CHAR_ESER: draw_eser(c, pose); break;
    case CHAR_ALICE: draw_alice(c, pose); break;
    case CHAR_SONK: draw_sonk(c, pose == POSE_WALK ? POSE_RUN : pose); break;
    default: draw_renan(c); break;
    }
}

void fnwf_draw_char(fnwf_char who, fnwf_pose pose, int cx, int feet_y, int height, const fnwf_look *look)
{
    ctx c;
    vg_memset(&c, 0, sizeof c);
    c.s = (float)height / 100.0f;
    c.cx = (float)cx;
    c.top = (float)feet_y - 100.0f * c.s;
    draw_with(who, pose, &c, look);
}

void fnwf_draw_head(fnwf_char who, int x, int y, int w, int h, const fnwf_look *look)
{
    ctx c;
    float span = 50.0f; /* hat/ears at v≈-8 down to the shoulders at v≈42 */
    vg_memset(&c, 0, sizeof c);
    c.s = vg_minf((float)h / span, (float)w / 62.0f);
    c.cx = (float)x + (float)w * 0.5f;
    c.top = (float)y + (float)h * 0.5f - 18.0f * c.s;
    draw_with(who, POSE_STAND, &c, look);
}

vg_color fnwf_char_color(fnwf_char who)
{
    switch (who) {
    case CHAR_CEDRO: return VG_RGB(140, 110, 80);
    case CHAR_ESER: return VG_RGB(60, 100, 230);
    case CHAR_ALICE: return VG_RGB(255, 105, 180);
    case CHAR_SONK: return VG_RGB(60, 190, 160);
    default: return VG_RGB(110, 160, 230);
    }
}

void fnwf_draw_portrait(fnwf_char who, int x, int y, int w, int h, float t, bool lit)
{
    fnwf_look look;
    vg_color c = fnwf_char_color(who);
    vg_memset(&look, 0, sizeof look);
    look.t = t;
    look.light = lit ? 1.0f : 0.25f;
    vg_clip(x, y, w, h);
    vg_gradient_v(x, y, w, h, vg_shade(c, 0.35f), VG_RGB(10, 10, 14));
    vg_glow(x + w / 2, y + h / 3, w / 2, h / 2, vg_fade(c, 90), true);
    fnwf_draw_head(who, x + w / 20, y + h / 12, w - w / 10, h, &look);
    vg_clip_reset();
    vg_rect_line(x, y, w, h, vg_fade(c, 200));
}
