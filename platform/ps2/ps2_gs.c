/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — Vigia hardware rasteriser for the PS2 Graphics Synthesizer.
 *
 * Implements vg_gpu (engine/vg_gpu.h) on top of gsKit: gsKit owns the video
 * mode, the VRAM allocator, the DMA queue and the flip; every primitive is
 * written here as raw A+D register packets into gsKit's oneshot queue.
 *
 * VRAM (4 MB), NTSC 4:3:
 *   2 x 640x336 CT32 framebuffers (the canvas is the back buffer)  1.8 MB
 *   1024x336 CT32 office panorama target                            1.4 MB
 *   font coverage atlas, PSMT8, 4 mip levels                       ~0.4 MB
 *   640x32 scratch strip, noise, glow and vignette textures        ~0.2 MB
 *
 * The panorama is restored each frame from its CPU-baked copy: that copy is
 * kept in RAM already converted and cut into 64x32 tiles (one GS page each), so a dirty
 * rectangle is a handful of DMA REF uploads with no CPU copy.
 */
#include <kernel.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>

#include <dmaKit.h>
#include <gsKit.h>
#include <gsInline.h>

#include "ps2_gs.h"
#include "vg_math.h"

/* ── GS registers (GS User's Manual) ────────────────────────────────── */

#define R_PRIM 0x00
#define R_RGBAQ 0x01
#define R_UV 0x03
#define R_XYZ2 0x05
#define R_TEX0_1 0x06
#define R_CLAMP_1 0x08
#define R_TEX1_1 0x14
#define R_XYOFFSET_1 0x18
#define R_MIPTBP1_1 0x34
#define R_TEXFLUSH 0x3f
#define R_SCISSOR_1 0x40
#define R_ALPHA_1 0x42
#define R_DTHE 0x45
#define R_COLCLAMP 0x46
#define R_TEST_1 0x47
#define R_PABE 0x49
#define R_FBA_1 0x4a
#define R_FRAME_1 0x4c
#define R_BITBLTBUF 0x50
#define R_TRXPOS 0x51
#define R_TRXREG 0x52
#define R_TRXDIR 0x53
#define R_FINISH 0x61

#define P_LINE 1
#define P_TRI_STRIP 4
#define P_SPRITE 6
#define PRIM(type, iip, tme, abe, fst) \
    ((u64)(type) | ((u64)(iip) << 3) | ((u64)(tme) << 4) | ((u64)(abe) << 6) | ((u64)(fst) << 8))

#define PSM_CT32 0x00
#define PSM_T8 0x13

#define TFX_MODULATE 0
#define TFX_DECAL 1

static u64 tex0(u32 tbp_bytes, int tbw, int psm, int tw, int th, int tcc, int tfx, u32 cbp_bytes, int cld)
{
    return (u64)(tbp_bytes / 256u) | ((u64)tbw << 14) | ((u64)psm << 20) | ((u64)tw << 26) | ((u64)th << 30) |
           ((u64)tcc << 34) | ((u64)tfx << 35) | ((u64)(cbp_bytes / 256u) << 37) | ((u64)PSM_CT32 << 51) |
           ((u64)0 << 55) /* CSM1 */ | ((u64)cld << 61);
}
/* lcm: 0 = LOD from Q, 1 = fixed K. k: LOD in 1/16. */
static u64 tex1(int lcm, int mxl, int mmag, int mmin, int k)
{
    return (u64)lcm | ((u64)mxl << 2) | ((u64)mmag << 5) | ((u64)mmin << 6) | ((u64)(k & 0xFFF) << 32);
}
#define CLAMP_REPEAT 0
#define CLAMP_CLAMP 1
#define CLAMP_REGION 2
static u64 clamp_reg(int wm, int minu, int maxu, int minv, int maxv)
{
    return (u64)wm | ((u64)wm << 2) | ((u64)minu << 4) | ((u64)maxu << 14) | ((u64)minv << 24) | ((u64)maxv << 34);
}
static u64 alpha_reg(int a, int b, int c, int d, int fix)
{
    return (u64)a | ((u64)b << 2) | ((u64)c << 4) | ((u64)d << 6) | ((u64)(fix & 0xFF) << 32);
}
/* blend operands */
#define CS 0
#define CD 1
#define ZERO 2
#define AS 0
#define FIX 2

static u64 rgbaq(u32 r, u32 g, u32 b, u32 a)
{
    const float q = 1.0f;
    u32 qb;
    memcpy(&qb, &q, 4);
    return (u64)r | ((u64)g << 8) | ((u64)b << 16) | ((u64)a << 24) | ((u64)qb << 32);
}
/* vg_color (straight alpha 0..255) → GS RGBAQ (alpha 0..128). */
static u64 col(vg_color c) { return rgbaq(VG_R(c), VG_G(c), VG_B(c), (VG_A(c) + 1u) >> 1); }

/* Window coordinates are offset by 2048 so primitives may start off-screen. */
#define XY_OFS 2048
static u64 xyf(float x, float y)
{
    int ix = (int)((x + (float)XY_OFS) * 16.0f), iy = (int)((y + (float)XY_OFS) * 16.0f);
    ix = VG_CLAMP(ix, 0, 0xFFFF);
    iy = VG_CLAMP(iy, 0, 0xFFFF);
    return (u64)ix | ((u64)iy << 16);
}
static u64 xyi(int x, int y) { return xyf((float)x, (float)y); }
static u64 uvf(float u, float v)
{
    int iu = VG_CLAMP((int)(u * 16.0f), 0, 0x3FFF), iv = VG_CLAMP((int)(v * 16.0f), 0, 0x3FFF);
    return (u64)iu | ((u64)iv << 16);
}

static int log2_ceil(int v)
{
    int n = 0;
    while ((1 << n) < v) n++;
    return n;
}

/* ── state ──────────────────────────────────────────────────────────── */

typedef struct gs_target {
    u32 vram; /* bytes */
    int fbw;  /* in 64-pixel units */
    int w, h; /* allocated size */
    bool screen;
} gs_target;

#define TILE_W 64
#define TILE_H 32 /* one GS page: PCSX2's hardware renderer mishandles partial-page uploads */
#define TEMP_H 32
#define FONT_LEVELS 4

static struct {
    GSGLOBAL *gs;
    gs_target targets[4];
    int ntargets;
    gs_target *screen;
    gs_target *bound;
    u32 frame;

    /* cached register values (GS state persists between packets) */
    u64 r_alpha, r_tex0, r_tex1, r_clamp, r_scissor, r_frame;
    bool have_alpha, have_tex0, have_tex1, have_clamp, have_scissor, have_frame;

    u32 temp_vram;
    u32 stage_vram; /* STAGE_COLS x STAGE_ROWS tiles of plain texture memory */
    int clip[4];    /* last clip rectangle of the bound target */
    int temp_w;
    u32 noise_vram, glow_vram, vig_vram;
    u32 ramp_clut_vram, grey_clut_vram;

    const vg_font *font;
    u32 font_vram[FONT_LEVELS];
    int font_w[FONT_LEVELS], font_h[FONT_LEVELS];
    int font_th;

    /* tiled, GS-format copy of the CPU surface restored into the panorama */
    const vg_surface *mir_src;
    uint32_t mir_gen;
    int mir_w, mir_h, mir_cols, mir_rows;
    u32 *mir_tiles;  /* TILE_W*TILE_H pixels each */
    u32 *mir_stamp; /* frame when a tile was last uploaded */
    size_t mir_cap;

    bool warned_desat;
} S;

/* textures that must outlive the DMA that reads them */
static u8 tex_noise[256 * 256] __attribute__((aligned(128)));
static u32 tex_glow[64 * 64] __attribute__((aligned(128)));
static u32 tex_vig[64 * 64] __attribute__((aligned(128)));
static u32 g_ramp_clut[256] __attribute__((aligned(128)));
static u32 g_grey_clut[256] __attribute__((aligned(128)));

/* ── packet helpers ─────────────────────────────────────────────────── */

static void queue_guard(int qwords)
{
    GSQUEUE *q = S.gs->Os_Queue;
    u8 *cur = (u8 *)q->pool_cur, *max = (u8 *)q->pool_max[q->dbuf];
    if (cur + (qwords + 64) * 16 < max) return;
    /* the queue is full mid-frame: send what we have and keep going */
    FlushCache(0);
    gsKit_queue_exec(S.gs);
}

/* Room for n A+D register writes; returns where to write (data, reg) pairs. */
static u64 *ad(int n)
{
    u64 *p;
    queue_guard(n + 1);
    p = gsKit_heap_alloc(S.gs, n, n * 16, GIF_AD);
    *p++ = GIF_TAG_AD(n);
    *p++ = GIF_AD;
    return p;
}
#define PUT(p, reg, val)       \
    do {                       \
        *(p)++ = (u64)(val);   \
        *(p)++ = (u64)(reg);   \
    } while (0)

static void set_reg(int reg, u64 v, u64 *cache, bool *have)
{
    u64 *p;
    if (*have && *cache == v) return;
    *cache = v;
    *have = true;
    p = ad(1);
    PUT(p, reg, v);
}
static void set_alpha(u64 v) { set_reg(R_ALPHA_1, v, &S.r_alpha, &S.have_alpha); }
static void set_tex0(u64 v)
{
    /* CLD=1 reloads the CLUT on every write, so never skip those */
    if ((v >> 61) & 7) S.have_tex0 = false;
    set_reg(R_TEX0_1, v, &S.r_tex0, &S.have_tex0);
}
static void set_tex1(u64 v) { set_reg(R_TEX1_1, v, &S.r_tex1, &S.have_tex1); }
static void set_clamp(u64 v) { set_reg(R_CLAMP_1, v, &S.r_clamp, &S.have_clamp); }
static void set_scissor(int x0, int y0, int x1, int y1)
{
    u64 v;
    if (x1 <= x0 || y1 <= y0) v = (u64)1 | ((u64)0 << 16) | ((u64)1 << 32) | ((u64)0 << 48); /* empty */
    else v = (u64)x0 | ((u64)(x1 - 1) << 16) | ((u64)y0 << 32) | ((u64)(y1 - 1) << 48);
    set_reg(R_SCISSOR_1, v, &S.r_scissor, &S.have_scissor);
}
static void texflush(void)
{
    u64 *p = ad(1);
    PUT(p, R_TEXFLUSH, 0);
}

#define BLEND_ALPHA alpha_reg(CS, CD, AS, CD, 0)
#define BLEND_ADD alpha_reg(CS, ZERO, AS, CD, 0)

/* Upload w x h pixels at (dx, dy) of a VRAM buffer straight from EE memory
 * (DMA REF: the memory must stay untouched until the frame has been drawn). */
static void upload(const void *mem, int w, int h, u32 dst_vram, int dbw, int psm, int dx, int dy)
{
    int bpp = psm == PSM_T8 ? 1 : 4;
    int qwc = (w * h * bpp + 15) / 16;
    int packets = qwc / GS_GIF_BLOCKSIZE, remain = qwc % GS_GIF_BLOCKSIZE;
    int dmasize = (packets + (remain ? 1 : 0)) * 3;
    const u8 *src = (const u8 *)mem;
    u64 *p;

    queue_guard(8 + dmasize);
    p = ad(4);
    PUT(p, R_BITBLTBUF, ((u64)(dst_vram / 256u) << 32) | ((u64)dbw << 48) | ((u64)psm << 56));
    PUT(p, R_TRXPOS, ((u64)dx << 32) | ((u64)dy << 48));
    PUT(p, R_TRXREG, (u64)w | ((u64)h << 32));
    PUT(p, R_TRXDIR, 0);

    p = gsKit_heap_alloc_dma(S.gs, dmasize, dmasize * 16);
    while (packets-- > 0) {
        *p++ = DMA_TAG(1, 0, DMA_CNT, 0, 0, 0);
        *p++ = 0;
        *p++ = GIF_TAG(GS_GIF_BLOCKSIZE, 0, 0, 0, GSKIT_GIF_FLG_IMAGE, 0);
        *p++ = 0;
        *p++ = DMA_TAG(GS_GIF_BLOCKSIZE, 0, DMA_REF, 0, (u32)src, 0);
        *p++ = 0;
        src += GS_GIF_BLOCKSIZE * 16;
    }
    if (remain) {
        *p++ = DMA_TAG(1, 0, DMA_CNT, 0, 0, 0);
        *p++ = 0;
        *p++ = GIF_TAG(remain, 0, 0, 0, GSKIT_GIF_FLG_IMAGE, 0);
        *p++ = 0;
        *p++ = DMA_TAG(remain, 0, DMA_REF, 0, (u32)src, 0);
        *p++ = 0;
    }
}

/* VRAM → VRAM copy of a CT32 rectangle. */
static void copy_rect(u32 src_vram, int sbw, int sx, int sy, u32 dst_vram, int dbw, int dx, int dy, int w, int h)
{
    u64 *p = ad(4);
    PUT(p, R_BITBLTBUF, (u64)(src_vram / 256u) | ((u64)sbw << 16) | ((u64)PSM_CT32 << 24) | ((u64)(dst_vram / 256u) << 32) |
                            ((u64)dbw << 48) | ((u64)PSM_CT32 << 56));
    PUT(p, R_TRXPOS, (u64)sx | ((u64)sy << 16) | ((u64)dx << 32) | ((u64)dy << 48));
    PUT(p, R_TRXREG, (u64)w | ((u64)h << 32));
    PUT(p, R_TRXDIR, 2);
}

static u32 vram_alloc(int w, int h, int psm, bool fb)
{
    u32 a;
    /* FRAME addresses VRAM in 8 KB units, and gsKit only rounds the *size*
     * of an allocation, not where it starts. */
    if (fb) S.gs->CurrentPointer = (S.gs->CurrentPointer + 8191u) & ~8191u;
    a = gsKit_vram_alloc(S.gs, gsKit_texture_size(w, h, psm), fb ? GSKIT_ALLOC_SYSBUFFER : GSKIT_ALLOC_USERBUFFER);
    if (a == GSKIT_ALLOC_ERROR) printf("fnwf: VRAM full (%dx%d psm %d)\n", w, h, psm);
    return a;
}

/* ── targets ────────────────────────────────────────────────────────── */

static void emit_frame(void)
{
    gs_target *t = S.bound;
    u64 v = (u64)(t->vram / 8192u) | ((u64)t->fbw << 16) | ((u64)PSM_CT32 << 24);
    set_reg(R_FRAME_1, v, &S.r_frame, &S.have_frame);
}

static bool g_target_alloc(vg_surface *s, int w, int h)
{
    gs_target *t;
    if (S.ntargets >= (int)VG_ARRAY_LEN(S.targets)) return false;
    t = &S.targets[S.ntargets];
    memset(t, 0, sizeof *t);
    t->w = w;
    t->h = h;
    t->fbw = (w + 63) / 64;
    if (!S.screen && w == S.gs->Width && h == S.gs->Height) {
        /* the canvas is the back buffer itself */
        t->screen = true;
        t->vram = S.gs->ScreenBuffer[S.gs->ActiveBuffer & 1];
        S.screen = t;
    } else {
        t->vram = vram_alloc(w, h, PSM_CT32, true);
        if (t->vram == GSKIT_ALLOC_ERROR) return false;
    }
    S.ntargets++;
    s->gpu = t;
    printf("fnwf: gs target %dx%d at 0x%06x%s\n", w, h, (unsigned)t->vram, t->screen ? " (screen)" : "");
    return true;
}

static void g_bind(vg_surface *s)
{
    S.bound = (gs_target *)s->gpu;
    emit_frame();
}

static void g_clip(int x0, int y0, int x1, int y1)
{
    S.clip[0] = x0;
    S.clip[1] = y0;
    S.clip[2] = x1;
    S.clip[3] = y1;
    set_scissor(x0, y0, x1, y1);
}

/* ── primitives ─────────────────────────────────────────────────────── */

static void g_rect(int x0, int y0, int x1, int y1, vg_color c)
{
    bool blend = VG_A(c) < 255;
    u64 *p;
    if (x1 <= x0 || y1 <= y0 || VG_A(c) == 0) return;
    if (blend) set_alpha(BLEND_ALPHA);
    p = ad(4);
    PUT(p, R_PRIM, PRIM(P_SPRITE, 0, 0, blend, 0));
    PUT(p, R_RGBAQ, col(c));
    PUT(p, R_XYZ2, xyi(x0, y0));
    PUT(p, R_XYZ2, xyi(x1, y1));
}

static void g_gradient(int x0, int y0, int x1, int y1, vg_color tl, vg_color tr, vg_color bl, vg_color br)
{
    bool blend = (VG_A(tl) & VG_A(tr) & VG_A(bl) & VG_A(br)) < 255;
    u64 *p;
    if (x1 <= x0 || y1 <= y0) return;
    if (blend) set_alpha(BLEND_ALPHA);
    p = ad(9);
    PUT(p, R_PRIM, PRIM(P_TRI_STRIP, 1, 0, blend, 0));
    PUT(p, R_RGBAQ, col(tl));
    PUT(p, R_XYZ2, xyi(x0, y0));
    PUT(p, R_RGBAQ, col(tr));
    PUT(p, R_XYZ2, xyi(x1, y0));
    PUT(p, R_RGBAQ, col(bl));
    PUT(p, R_XYZ2, xyi(x0, y1));
    PUT(p, R_RGBAQ, col(br));
    PUT(p, R_XYZ2, xyi(x1, y1));
}

static void g_line(int x0, int y0, int x1, int y1, vg_color c)
{
    bool blend = VG_A(c) < 255;
    u64 *p;
    if (blend) set_alpha(BLEND_ALPHA);
    p = ad(4);
    PUT(p, R_PRIM, PRIM(P_LINE, 0, 0, blend, 0));
    PUT(p, R_RGBAQ, col(c));
    PUT(p, R_XYZ2, xyf((float)x0 + 0.5f, (float)y0 + 0.5f));
    /* GS lines leave out the last pixel; the CPU line includes it */
    PUT(p, R_XYZ2, xyf((float)x1 + 0.5f + (x1 > x0 ? 0.5f : x1 < x0 ? -0.5f : 0.0f),
                       (float)y1 + 0.5f + (y1 > y0 ? 0.5f : y1 < y0 ? -0.5f : 0.0f)));
}

/* Textured sprite helper: TEX0/TEX1/CLAMP must already be set. */
static void tex_sprite(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, u64 color, bool blend)
{
    u64 *p = ad(6);
    PUT(p, R_PRIM, PRIM(P_SPRITE, 0, 1, blend, 1));
    PUT(p, R_RGBAQ, color);
    PUT(p, R_UV, uvf(u0, v0));
    PUT(p, R_XYZ2, xyf(x0, y0));
    PUT(p, R_UV, uvf(u1, v1));
    PUT(p, R_XYZ2, xyf(x1, y1));
}

static void g_glow(float cx, float cy, float rx, float ry, vg_color c, bool additive)
{
    set_tex0(tex0(S.glow_vram, 1, PSM_CT32, 6, 6, 1, TFX_MODULATE, 0, 0));
    set_tex1(tex1(0, 0, 1, 1, 0));
    set_clamp(clamp_reg(CLAMP_CLAMP, 0, 0, 0, 0));
    set_alpha(additive ? BLEND_ADD : BLEND_ALPHA);
    /* texel centres span the ellipse box: map [0,64] onto [cx-rx, cx+rx] */
    tex_sprite(cx - rx, cy - ry, cx + rx, cy + ry, 0.0f, 0.0f, 64.0f, 64.0f, col(c), true);
}

/* ── text ───────────────────────────────────────────────────────────── */

/* Coverage mip chain built from the engine's SDF atlas, uploaded once. */
static void font_prepare(const vg_font *f)
{
    static u8 *levels[FONT_LEVELS];
    int w = f->aw, h = f->ah;
    float m = 255.0f * f->spread / 128.0f; /* SDF slope at 1 texel per pixel */

    S.font = f;
    S.font_th = log2_ceil(h);
    for (int l = 0; l < FONT_LEVELS; l++) {
        int lw = w >> l, lh = (h + (1 << l) - 1) >> l;
        size_t sz = (size_t)lw * (size_t)lh;
        u8 *dst = memalign(128, (sz + 127) & ~(size_t)127);
        if (!dst) return;
        if (l == 0) {
            for (size_t i = 0; i < sz; i++) {
                int cov = 128 + (int)(((float)f->atlas[i] - 128.0f) * m);
                dst[i] = (u8)VG_CLAMP(cov, 0, 255);
            }
        } else {
            const u8 *s = levels[l - 1];
            int pw = w >> (l - 1), ph = (h + (1 << (l - 1)) - 1) >> (l - 1);
            for (int y = 0; y < lh; y++)
                for (int x = 0; x < lw; x++) {
                    int y0 = VG_MIN(2 * y, ph - 1), y1 = VG_MIN(2 * y + 1, ph - 1);
                    int sum = s[y0 * pw + 2 * x] + s[y0 * pw + 2 * x + 1] + s[y1 * pw + 2 * x] + s[y1 * pw + 2 * x + 1];
                    dst[y * lw + x] = (u8)((sum + 2) >> 2);
                }
        }
        levels[l] = dst;
        S.font_w[l] = lw;
        S.font_h[l] = lh;
        S.font_vram[l] = vram_alloc(lw, lh, PSM_T8, false);
        upload(dst, lw, lh, S.font_vram[l], VG_MAX(2, lw / 64), PSM_T8, 0, 0);
    }
    {
        /* only the font uses mipmaps, so MIPTBP1 is set once */
        u64 mip = (u64)(S.font_vram[1] / 256u) | ((u64)VG_MAX(2, S.font_w[1] / 64) << 14) |
                  ((u64)(S.font_vram[2] / 256u) << 20) | ((u64)VG_MAX(2, S.font_w[2] / 64) << 34) |
                  ((u64)(S.font_vram[3] / 256u) << 40) | ((u64)VG_MAX(2, S.font_w[3] / 64) << 54);
        u64 *p = ad(1);
        PUT(p, R_MIPTBP1_1, mip);
    }
    FlushCache(0);
    texflush();
    printf("fnwf: font atlas %dx%d, %d mip levels in VRAM\n", w, h, FONT_LEVELS);
}

static void g_glyph(const vg_font *f, const vg_vec2 *q, int u0, int v0, int u1, int v1, float scale, vg_color c)
{
    float lod;
    int k;
    u64 *p;
    if (S.font != f) font_prepare(f);
    if (S.font != f) return;
    /* fixed LOD per glyph: log2(texels per pixel) */
    /* -0.5: lean to the sharper level; the pixel font tolerates a little aliasing far better than blur */
    lod = scale > 0.0f ? -vg_logf(scale) * 1.442695f - 0.5f : 0.0f;
    lod = vg_clampf(lod, 0.0f, (float)(FONT_LEVELS - 1));
    k = (int)(lod * 16.0f + 0.5f);
    set_tex0(tex0(S.font_vram[0], VG_MAX(2, S.font_w[0] / 64), PSM_T8, log2_ceil(S.font_w[0]), S.font_th, 1, TFX_MODULATE,
                  S.ramp_clut_vram, 1));
    set_tex1(tex1(1, FONT_LEVELS - 1, 1, 5, k));
    set_clamp(clamp_reg(CLAMP_CLAMP, 0, 0, 0, 0));
    set_alpha(BLEND_ALPHA);
    if (q[0].y == q[1].y && q[0].x == q[2].x) {
        tex_sprite(q[0].x, q[0].y, q[3].x, q[3].y, (float)u0, (float)v0, (float)u1, (float)v1, col(c), true);
        return;
    }
    p = ad(10);
    PUT(p, R_PRIM, PRIM(P_TRI_STRIP, 0, 1, 1, 1));
    PUT(p, R_RGBAQ, col(c));
    PUT(p, R_UV, uvf((float)u0, (float)v0));
    PUT(p, R_XYZ2, xyf(q[0].x, q[0].y));
    PUT(p, R_UV, uvf((float)u1, (float)v0));
    PUT(p, R_XYZ2, xyf(q[1].x, q[1].y));
    PUT(p, R_UV, uvf((float)u0, (float)v1));
    PUT(p, R_XYZ2, xyf(q[2].x, q[2].y));
    PUT(p, R_UV, uvf((float)u1, (float)v1));
    PUT(p, R_XYZ2, xyf(q[3].x, q[3].y));
}

/* ── effects ────────────────────────────────────────────────────────── */

static void g_noise(int x0, int y0, int x1, int y1, uint32_t a256, uint32_t ox, uint32_t oy)
{
    set_tex0(tex0(S.noise_vram, 4, PSM_T8, 8, 8, 0, TFX_DECAL, S.grey_clut_vram, 1));
    set_tex1(tex1(0, 0, 0, 0, 0));
    set_clamp(clamp_reg(CLAMP_REPEAT, 0, 0, 0, 0));
    set_alpha(alpha_reg(CS, CD, FIX, CD, (int)VG_MIN(a256 / 2u, 128u)));
    tex_sprite((float)x0, (float)y0, (float)x1, (float)y1, (float)((uint32_t)x0 + ox) + 0.5f, (float)((uint32_t)y0 + oy) + 0.5f,
               (float)((uint32_t)x1 + ox) + 0.5f, (float)((uint32_t)y1 + oy) + 0.5f, rgbaq(128, 128, 128, 128), true);
}

static void g_scanlines(int x0, int y0, int x1, int y1, int period, uint32_t keep256)
{
    int first = ((y0 + period - 1) / period) * period;
    u64 c = rgbaq(0, 0, 0, 0);
    set_alpha(alpha_reg(ZERO, CD, FIX, CD, (int)((256u - keep256) / 2u)));
    for (int y = first; y < y1; y += period) {
        u64 *p = ad(4);
        PUT(p, R_PRIM, PRIM(P_SPRITE, 0, 0, 1, 0));
        PUT(p, R_RGBAQ, c);
        PUT(p, R_XYZ2, xyi(x0, y));
        PUT(p, R_XYZ2, xyi(x1, y + 1));
    }
}

static void g_vignette(float strength)
{
    gs_target *t = S.bound;
    set_tex0(tex0(S.vig_vram, 1, PSM_CT32, 6, 6, 1, TFX_MODULATE, 0, 0));
    set_tex1(tex1(0, 0, 1, 1, 0));
    set_clamp(clamp_reg(CLAMP_CLAMP, 0, 0, 0, 0));
    set_alpha(alpha_reg(ZERO, CD, AS, CD, 0)); /* Cd * (1 - As) */
    tex_sprite(0.0f, 0.0f, (float)t->w, (float)t->h, 0.0f, 0.0f, 64.0f, 64.0f,
               rgbaq(128, 128, 128, (u32)(vg_saturate(strength) * 128.0f + 0.5f)), true);
}

/* Copies rows [y, y+h) of the bound target into the scratch strip and
 * binds the strip as the texture. */
static void grab_strip(int x0, int y, int w, int h)
{
    gs_target *t = S.bound;
    copy_rect(t->vram, t->fbw, x0, y, S.temp_vram, S.temp_w / 64, 0, 0, w, h);
    texflush();
    S.have_tex0 = false;
    set_tex0(tex0(S.temp_vram, S.temp_w / 64, PSM_CT32, log2_ceil(S.temp_w), log2_ceil(TEMP_H), 0, TFX_MODULATE, 0, 0));
    set_tex1(tex1(0, 0, 0, 0, 0));
}

static void g_grade(int x0, int y0, int x1, int y1, float desaturate, vg_color grade, float contrast)
{
    u32 m[3];
    float k = 128.0f * (contrast - 1.0f);
    u32 kk = (u32)VG_MIN(255.0f, vg_absf(k) + 0.5f);
    m[0] = VG_R(grade);
    m[1] = VG_G(grade);
    m[2] = VG_B(grade);
    for (int i = 0; i < 3; i++) {
        float f = (float)(m[i] + 1u) / 256.0f * contrast * 128.0f;
        m[i] = (u32)VG_CLAMP((int)(f + 0.5f), 0, 255);
    }
    if (desaturate > 0.0f && !S.warned_desat) {
        printf("fnwf: gs grade ignores desaturation for now\n");
        S.warned_desat = true;
    }
    for (int y = y0; y < y1; y += TEMP_H) {
        int h = VG_MIN(TEMP_H, y1 - y);
        grab_strip(x0, y, x1 - x0, h);
        set_clamp(clamp_reg(CLAMP_REGION, 0, x1 - x0 - 1, 0, h - 1));
        /* out = in * grade * contrast (opaque) ... */
        tex_sprite((float)x0, (float)y, (float)x1, (float)(y + h), 0.5f, 0.5f, (float)(x1 - x0) + 0.5f, (float)h + 0.5f,
                   rgbaq(m[0], m[1], m[2], 128), false);
        /* ... - 128 * (contrast - 1) */
        if (kk) {
            u64 *p;
            set_alpha(k > 0.0f ? alpha_reg(CD, CS, FIX, ZERO, 128) : alpha_reg(CS, ZERO, FIX, CD, 128));
            p = ad(4);
            PUT(p, R_PRIM, PRIM(P_SPRITE, 0, 0, 1, 0));
            PUT(p, R_RGBAQ, rgbaq(kk, kk, kk, 128));
            PUT(p, R_XYZ2, xyi(x0, y));
            PUT(p, R_XYZ2, xyi(x1, y + h));
        }
    }
}

static void g_tear(int x0, int y0, int x1, int y1, int max_shift, uint32_t seed)
{
    int w = x1 - x0;
    for (int y = y0; y < y1; y += TEMP_H) {
        int h = VG_MIN(TEMP_H, y1 - y);
        grab_strip(x0, y, w, h);
        set_clamp(clamp_reg(CLAMP_REGION, 0, w - 1, 0, h - 1));
        for (int r = 0; r < h; r++) {
            int shift = vg_tear_shift(seed, y + r, max_shift);
            if (!shift) continue;
            tex_sprite((float)x0, (float)(y + r), (float)x1, (float)(y + r + 1), 0.5f - (float)shift, (float)r + 0.5f,
                       (float)w + 0.5f - (float)shift, (float)r + 1.5f, rgbaq(128, 128, 128, 128), false);
        }
    }
}

static void g_cylinder(const vg_cylinder *c, const vg_surface *src, float pan, bool bilinear)
{
    const gs_target *st = (const gs_target *)src->gpu;
    gs_target *dt = S.bound;
    int w = VG_MIN(c->screen_w, dt->w), h = VG_MIN(c->screen_h, dt->h);
    float focal = ((float)c->screen_w * 0.5f) / vg_tanf(c->fov * 0.5f);
    float ppr = (float)c->src_w / VG_PI;
    float centre = (VG_PI * 0.5f + vg_clampf(pan, -1.0f, 1.0f) * c->pan_range) * ppr;
    float half_src = (float)src->h * 0.5f, ky = (float)c->src_h / (float)c->screen_h;
    int half_dst = h / 2;
    const int step = 8;
    int n = (w + step - 1) / step + 1;
    u64 *p;

    texflush();
    S.have_tex0 = false;
    set_tex0(tex0(st->vram, st->fbw, PSM_CT32, log2_ceil(st->w), log2_ceil(st->h), 0, TFX_DECAL, 0, 0));
    set_tex1(tex1(0, 0, bilinear, bilinear, 0));
    set_clamp(clamp_reg(CLAMP_REGION, 0, src->w - 1, 0, src->h - 1));

    p = ad(1 + 4 * n);
    PUT(p, R_PRIM, PRIM(P_TRI_STRIP, 0, 1, 0, 1));
    for (int i = 0; i < n; i++) {
        int x = VG_MIN(i * step, w);
        float theta = vg_atanf(((float)x + 0.5f - (float)c->screen_w * 0.5f) / focal);
        float u = centre + theta * ppr + 0.5f;
        float k = vg_cosf(theta) * ky;
        PUT(p, R_UV, uvf(u, half_src + (float)(0 - half_dst) * k + 0.5f));
        PUT(p, R_XYZ2, xyi(x, 0));
        PUT(p, R_UV, uvf(u, half_src + (float)(h - half_dst) * k + 0.5f));
        PUT(p, R_XYZ2, xyi(x, h));
    }
}

/* ── restoring the panorama from its CPU copy ───────────────────────── */

static bool mirror_build(const vg_surface *src)
{
    int cols = (src->w + TILE_W - 1) / TILE_W, rows = (src->h + TILE_H - 1) / TILE_H;
    size_t need = (size_t)cols * (size_t)rows * TILE_W * TILE_H;
    if (need > S.mir_cap) {
        /* the previous frame may still be reading the old tiles */
        gsKit_finish();
        free(S.mir_tiles);
        free(S.mir_stamp);
        S.mir_tiles = memalign(128, need * 4u);
        S.mir_stamp = calloc((size_t)cols * (size_t)rows, sizeof(u32));
        S.mir_cap = S.mir_tiles && S.mir_stamp ? need : 0;
        if (!S.mir_cap) return false;
    } else {
        gsKit_finish();
        memset(S.mir_stamp, 0, (size_t)cols * (size_t)rows * sizeof(u32));
    }
    for (int ty = 0; ty < rows; ty++)
        for (int tx = 0; tx < cols; tx++) {
            u32 *tile = S.mir_tiles + ((size_t)ty * (size_t)cols + (size_t)tx) * TILE_W * TILE_H;
            int tw = VG_MIN(TILE_W, src->w - tx * TILE_W), th = VG_MIN(TILE_H, src->h - ty * TILE_H);
            for (int y = 0; y < th; y++) {
                const uint32_t *s = src->px + (size_t)(ty * TILE_H + y) * (size_t)src->stride + (size_t)(tx * TILE_W);
                u32 *d = tile + y * tw;
                for (int x = 0; x < tw; x++) {
                    u32 v = (u32)s[x];
                    d[x] = (v & 0xFF00FF00u) | ((v >> 16) & 0xFFu) | ((v & 0xFFu) << 16);
                }
            }
        }
    FlushCache(0);
    S.mir_src = src;
    S.mir_gen = src->gen;
    S.mir_w = src->w;
    S.mir_h = src->h;
    S.mir_cols = cols;
    S.mir_rows = rows;
    return true;
}

/* Tiles are not uploaded straight into the render target: they go to a
 * small staging texture and are then drawn into it. Same result on real
 * hardware, and the path PCSX2's hardware renderer handles correctly (it
 * corrupts host uploads that land inside a cached render target). */
#define STAGE_COLS 4
#define STAGE_ROWS 2

typedef struct stage_job {
    int slot, dx, dy, w, h;
} stage_job;

static void stage_flush(gs_target *t, const stage_job *jobs, int n)
{
    gs_target *prev = S.bound;
    if (n == 0) return;
    texflush();
    S.have_tex0 = false;
    set_tex0(tex0(S.stage_vram, STAGE_COLS * TILE_W / 64, PSM_CT32, log2_ceil(STAGE_COLS * TILE_W),
                  log2_ceil(STAGE_ROWS * TILE_H), 0, TFX_DECAL, 0, 0));
    set_tex1(tex1(0, 0, 0, 0, 0));
    set_clamp(clamp_reg(CLAMP_CLAMP, 0, 0, 0, 0));
    S.bound = t;
    emit_frame();
    set_scissor(0, 0, t->w, t->h);
    for (int i = 0; i < n; i++) {
        float u = (float)((jobs[i].slot % STAGE_COLS) * TILE_W), v = (float)((jobs[i].slot / STAGE_COLS) * TILE_H);
        tex_sprite((float)jobs[i].dx, (float)jobs[i].dy, (float)(jobs[i].dx + jobs[i].w), (float)(jobs[i].dy + jobs[i].h),
                   u + 0.5f, v + 0.5f, u + (float)jobs[i].w + 0.5f, v + (float)jobs[i].h + 0.5f, rgbaq(128, 128, 128, 128),
                   false);
    }
    S.bound = prev;
    if (prev) {
        emit_frame();
        set_scissor(S.clip[0], S.clip[1], S.clip[2], S.clip[3]);
    }
}

static void g_restore(vg_surface *dst, const vg_surface *src, int x0, int y0, int x1, int y1)
{
    gs_target *t = (gs_target *)dst->gpu;
    stage_job jobs[STAGE_COLS * STAGE_ROWS];
    int n = 0;
    if (S.mir_src != src || S.mir_gen != src->gen || S.mir_w != src->w || S.mir_h != src->h)
        if (!mirror_build(src)) return;
    for (int ty = y0 / TILE_H; ty <= (y1 - 1) / TILE_H && ty < S.mir_rows; ty++)
        for (int tx = x0 / TILE_W; tx <= (x1 - 1) / TILE_W && tx < S.mir_cols; tx++) {
            size_t i = (size_t)ty * (size_t)S.mir_cols + (size_t)tx;
            int tw = VG_MIN(TILE_W, S.mir_w - tx * TILE_W), th = VG_MIN(TILE_H, S.mir_h - ty * TILE_H);
            if (S.mir_stamp[i] == S.frame) continue; /* already restored this frame */
            S.mir_stamp[i] = S.frame;
            if (n == STAGE_COLS * STAGE_ROWS) {
                stage_flush(t, jobs, n);
                n = 0;
            }
            jobs[n].slot = n;
            jobs[n].dx = tx * TILE_W;
            jobs[n].dy = ty * TILE_H;
            jobs[n].w = tw;
            jobs[n].h = th;
            upload(S.mir_tiles + i * TILE_W * TILE_H, tw, th, S.stage_vram, STAGE_COLS * TILE_W / 64, PSM_CT32,
                   (n % STAGE_COLS) * TILE_W, (n / STAGE_COLS) * TILE_H);
            n++;
        }
    stage_flush(t, jobs, n);
}

/* ── setup ──────────────────────────────────────────────────────────── */

static const vg_gpu k_gpu = {
    g_target_alloc, g_bind, g_clip, g_rect, g_gradient, g_line, g_glow, g_glyph,
    g_noise, g_scanlines, g_vignette, g_grade, g_tear, g_cylinder, g_restore,
};

static int clut_pos(int i) { return (i & ~0x18) | ((i & 0x08) << 1) | ((i & 0x10) >> 1); } /* CSM1 order */

const vg_gpu *ps2_gs_init(GSGLOBAL *gs)
{
    u64 *p;
    memset(&S, 0, sizeof S);
    S.gs = gs;
    S.frame = 1;

    /* static textures */
    for (u32 i = 0; i < 256u * 256u; i++) tex_noise[i] = (u8)(vg_hash32(i * 0x9E3779B9u + 7u) & 0xFFu);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float nx = ((float)x + 0.5f) / 32.0f - 1.0f, ny = ((float)y + 0.5f) / 32.0f - 1.0f;
            float t = nx * nx + ny * ny, g = t < 1.0f ? (1.0f - t) * (1.0f - t) : 0.0f;
            float v = t * t * 0.25f; /* vignette darkness: r^4 / 4, see vg_fx_post */
            tex_glow[y * 64 + x] = 0x808080u | ((u32)(g * 128.0f + 0.5f) << 24);
            tex_vig[y * 64 + x] = (u32)(vg_minf(v, 1.0f) * 128.0f + 0.5f) << 24;
        }
    for (int i = 0; i < 256; i++) {
        g_ramp_clut[clut_pos(i)] = 0x808080u | ((u32)((i * 128 + 127) / 255) << 24);
        g_grey_clut[clut_pos(i)] = (u32)i | ((u32)i << 8) | ((u32)i << 16) | 0x80000000u;
    }
    FlushCache(0);

    S.temp_w = 640;
    S.temp_vram = vram_alloc(S.temp_w, TEMP_H, PSM_CT32, true);
    S.stage_vram = vram_alloc(STAGE_COLS * TILE_W, STAGE_ROWS * TILE_H, PSM_CT32, false);
    S.noise_vram = vram_alloc(256, 256, PSM_T8, false);
    S.glow_vram = vram_alloc(64, 64, PSM_CT32, false);
    S.vig_vram = vram_alloc(64, 64, PSM_CT32, false);
    S.ramp_clut_vram = vram_alloc(16, 16, PSM_CT32, false);
    S.grey_clut_vram = vram_alloc(16, 16, PSM_CT32, false);
    upload(tex_noise, 256, 256, S.noise_vram, 4, PSM_T8, 0, 0);
    upload(tex_glow, 64, 64, S.glow_vram, 1, PSM_CT32, 0, 0);
    upload(tex_vig, 64, 64, S.vig_vram, 1, PSM_CT32, 0, 0);
    upload(g_ramp_clut, 16, 16, S.ramp_clut_vram, 1, PSM_CT32, 0, 0);
    upload(g_grey_clut, 16, 16, S.grey_clut_vram, 1, PSM_CT32, 0, 0);

    /* fixed state: no Z, no dithering, clamped colours, window offset */
    p = ad(6);
    PUT(p, R_XYOFFSET_1, ((u64)(XY_OFS * 16)) | ((u64)(XY_OFS * 16) << 32));
    PUT(p, R_TEST_1, (u64)1 << 16 | (u64)1 << 17); /* ZTE on, ZTST always */
    PUT(p, R_DTHE, 0);
    PUT(p, R_COLCLAMP, 1);
    PUT(p, R_PABE, 0);
    PUT(p, R_FBA_1, 0);
    texflush();
    return &k_gpu;
}

void ps2_gs_begin_frame(void)
{
    S.frame++;
    if (S.screen) S.screen->vram = S.gs->ScreenBuffer[S.gs->ActiveBuffer & 1];
    /* gsKit_sync_flip wrote FRAME and SCISSOR behind our back */
    S.have_frame = false;
    S.have_scissor = false;
}

void ps2_gs_end_frame(void)
{
    FlushCache(0);
    gsKit_queue_exec(S.gs);
    gsKit_finish(); /* never show a half-drawn buffer */
}

u32 ps2_gs_screen_vram(void) { return S.screen ? S.screen->vram : 0; }

bool ps2_gs_target_info(int i, u32 *vram, int *fbw, int *w, int *h)
{
    if (i < 0 || i >= S.ntargets) return false;
    *vram = S.targets[i].vram;
    *fbw = S.targets[i].fbw;
    *w = S.targets[i].w;
    *h = S.targets[i].h;
    return true;
}
