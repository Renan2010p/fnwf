/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — signed-distance-field text.
 *
 * The atlas is generated at start-up from the pixel glyphs in
 * vg_font_data.c: each font pixel becomes `upscale` x `upscale` atlas
 * pixels, and every atlas pixel stores the distance to the nearest edge of
 * the glyph's pixel shape (128 = on the edge, higher = inside).
 */
#include "vg_font.h"
#include "vg_gfx_internal.h"
#include "vg_math.h"

#define G vg__g
#define MAX_COLS 12

static const vg_font *g_font;

typedef struct bitmap_glyph {
    uint32_t cp;
    int w;     /* columns of ink area */
    int adv;   /* advance in font pixels (without the 1 px gap) */
    int shift; /* columns the bitmap was moved right to fit an accent */
    uint16_t rows[VG_PIXEL_CELL];
} bitmap_glyph;

static const char *const mark_rows[6][2] = {
    {"..#", ".#."}, /* acute */
    {"#..", ".#."}, /* grave */
    {".#.", "#.#"}, /* circumflex */
    {".#.#", "#.#."}, /* tilde */
    {"...", "#.#"}, /* diaeresis */
    {".#.", "##."}, /* cedilla (below) */
};

static int row_bits(const char *r, uint16_t *bits)
{
    int n = 0;
    *bits = 0;
    if (!r) return 0;
    for (; r[n] && n < MAX_COLS; n++)
        if (r[n] == '#') *bits = (uint16_t)(*bits | (1u << n));
    return n;
}

static void from_def(bitmap_glyph *b, const vg_pixel_glyph *d)
{
    vg_memset(b, 0, sizeof *b);
    b->cp = d->cp;
    for (int r = 0; r < VG_PIXEL_ROWS; r++) {
        int n = row_bits(d->rows[r], &b->rows[r + 2]);
        if (n > b->w) b->w = n;
    }
    b->adv = b->w;
}

static const vg_pixel_glyph *find_def(uint32_t cp)
{
    for (int i = 0; i < vg_pixel_font_glyph_count; i++)
        if (vg_pixel_font_glyphs[i].cp == cp) return &vg_pixel_font_glyphs[i];
    return NULL;
}

static bool compose(bitmap_glyph *b, const vg_pixel_compose *c)
{
    const vg_pixel_glyph *base = find_def(c->base);
    bool upper = c->base >= 'A' && c->base <= 'Z';
    int top = c->mark == VG_MARK_CEDILLA ? 9 : (upper ? 0 : 2);
    uint16_t m0, m1;
    int mw, ox;
    if (!base || c->mark < 0 || c->mark > VG_MARK_CEDILLA) return false;
    from_def(b, base);
    b->cp = c->cp;
    mw = row_bits(mark_rows[c->mark][0], &m0);
    row_bits(mark_rows[c->mark][1], &m1);
    ox = (b->w - mw) / 2;
    if (c->mark == VG_MARK_CEDILLA) ox = (b->w - 3) / 2;
    if (ox < 0) {
        int s = -ox;
        for (int r = 0; r < VG_PIXEL_CELL; r++) b->rows[r] = (uint16_t)(b->rows[r] << s);
        b->shift = s;
        b->w += s;
        ox = 0;
    }
    b->rows[top] = (uint16_t)(b->rows[top] | (m0 << ox));
    b->rows[top + 1] = (uint16_t)(b->rows[top + 1] | (m1 << ox));
    if (ox + mw > b->w) b->w = ox + mw;
    return true;
}

static inline bool ink(const bitmap_glyph *b, int x, int y)
{
    if (x < 0 || y < 0 || x >= b->w || y >= VG_PIXEL_CELL) return false;
    return (b->rows[y] >> x) & 1u;
}

/* Distance from point (px, py) (font pixels) to the unit square at (cx, cy). */
static float dist_to_cell(float px, float py, int cx, int cy)
{
    float dx = px < (float)cx ? (float)cx - px : (px > (float)(cx + 1) ? px - (float)(cx + 1) : 0.0f);
    float dy = py < (float)cy ? (float)cy - py : (py > (float)(cy + 1) ? py - (float)(cy + 1) : 0.0f);
    return vg_sqrtf(dx * dx + dy * dy);
}

static void render_sdf(const bitmap_glyph *b, uint8_t *atlas, int aw, int ax, int ay, int gw, int gh, int up, int pad)
{
    float inv = 1.0f / (float)up;
    float scale = 128.0f / (float)pad; /* atlas px of distance → value */
    int reach = pad / up + 2;
    for (int y = 0; y < gh; y++) {
        for (int x = 0; x < gw; x++) {
            float fx = ((float)(x - pad) + 0.5f) * inv;
            float fy = ((float)(y - pad) + 0.5f) * inv;
            int cx = vg__floor_to_int(fx), cy = vg__floor_to_int(fy);
            bool in = ink(b, cx, cy);
            float best = 1e9f;
            int v;
            for (int yy = cy - reach; yy <= cy + reach; yy++) {
                for (int xx = cx - reach; xx <= cx + reach; xx++) {
                    if (ink(b, xx, yy) == in) continue;
                    {
                        float d = dist_to_cell(fx, fy, xx, yy);
                        if (d < best) best = d;
                    }
                }
            }
            if (best > 1e8f) best = (float)reach;
            best *= (float)up; /* atlas pixels */
            v = in ? 128 + (int)(best * scale) : 128 - (int)(best * scale);
            atlas[(ay + y) * aw + ax + x] = (uint8_t)VG_CLAMP(v, 0, 255);
        }
    }
}

bool vg_font_build_pixel(vg_font *f, vg_arena *arena, int up)
{
    int total = vg_pixel_font_glyph_count + vg_pixel_font_compose_count;
    bitmap_glyph *bm;
    int n = 0, pad, aw = 1024, ah, x = 0, y = 0, shelf = 0;
    vg_memset(f, 0, sizeof *f);
    if (up < 2) up = 2;
    pad = VG_MAX(2, up * 3 / 4);
    bm = VG_NEW_ARRAY(arena, bitmap_glyph, total);
    f->glyphs = VG_NEW_ARRAY(arena, vg_glyph, total);
    if (!bm || !f->glyphs) return false;
    for (int i = 0; i < vg_pixel_font_glyph_count; i++) from_def(&bm[n++], &vg_pixel_font_glyphs[i]);
    for (int i = 0; i < vg_pixel_font_compose_count; i++)
        if (compose(&bm[n], &vg_pixel_font_compose[i])) n++;

    /* shelf-pack to find the atlas height */
    {
        int gh = VG_PIXEL_CELL * up + 2 * pad;
        for (int i = 0; i < n; i++) {
            int gw = bm[i].w * up + 2 * pad;
            if (x + gw > aw) {
                x = 0;
                y += gh;
            }
            f->glyphs[i].x = (uint16_t)x;
            f->glyphs[i].y = (uint16_t)y;
            x += gw;
        }
        shelf = gh;
        ah = y + shelf;
    }
    {
        uint8_t *atlas = VG_NEW_ARRAY(arena, uint8_t, (size_t)aw * (size_t)ah);
        if (!atlas) return false;
        for (int i = 0; i < n; i++) {
            vg_glyph *g = &f->glyphs[i];
            int gw = bm[i].w * up + 2 * pad, gh = VG_PIXEL_CELL * up + 2 * pad;
            g->cp = bm[i].cp;
            g->w = (uint16_t)gw;
            g->h = (uint16_t)gh;
            g->xoff = (int16_t)(-pad - bm[i].shift * up);
            g->yoff = (int16_t)(-9 * up - pad);
            g->adv16 = (uint16_t)((bm[i].adv + 1) * up * 16);
            if (bm[i].cp == ' ') g->w = g->h = 0;
            else render_sdf(&bm[i], atlas, aw, g->x, g->y, gw, gh, up, pad);
        }
        f->atlas = atlas;
    }
    /* sort by code point for binary search */
    for (int i = 1; i < n; i++) {
        vg_glyph v = f->glyphs[i];
        int j = i - 1;
        while (j >= 0 && f->glyphs[j].cp > v.cp) {
            f->glyphs[j + 1] = f->glyphs[j];
            j--;
        }
        f->glyphs[j + 1] = v;
    }
    f->count = n;
    f->aw = aw;
    f->ah = ah;
    f->base = 9 * up;
    f->spread = (float)pad;
    f->ascent = 9 * up;
    f->descent = -2 * up;
    f->line_gap = up;
    for (int i = 0; i < 128; i++) f->ascii[i] = -1;
    for (int i = 0; i < n; i++)
        if (f->glyphs[i].cp < 128) f->ascii[f->glyphs[i].cp] = (int16_t)i;
    return true;
}

void vg_text_font(const vg_font *f) { g_font = f; }
const vg_font *vg_text_current_font(void) { return g_font; }

static const vg_glyph *find_glyph(const vg_font *f, uint32_t cp)
{
    int lo = 0, hi = f->count - 1;
    if (cp < 128) return f->ascii[cp] >= 0 ? &f->glyphs[f->ascii[cp]] : NULL;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (f->glyphs[mid].cp == cp) return &f->glyphs[mid];
        if (f->glyphs[mid].cp < cp)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    return NULL;
}

static const vg_glyph *glyph_or_fallback(const vg_font *f, uint32_t cp)
{
    const vg_glyph *g = find_glyph(f, cp);
    if (!g) g = find_glyph(f, '?');
    return g;
}

/* Width of one line (stops at '\n' or end), virtual units. */
static float line_width(const char *s, const char **end, float k, int letter_space)
{
    float w = 0.0f;
    const char *p = s;
    while (*p && *p != '\n') {
        uint32_t cp = vg_utf8_next(&p);
        const vg_glyph *g = glyph_or_fallback(g_font, cp);
        if (g) w += (float)g->adv16 / 16.0f * k + (float)letter_space;
    }
    if (end) *end = p;
    return w;
}

int vg_text_width(const char *s, int size)
{
    float k, best = 0.0f;
    if (!g_font || !s) return 0;
    k = (float)size / (float)g_font->base;
    while (*s) {
        const char *e;
        float w = line_width(s, &e, k, 0);
        if (w > best) best = w;
        s = *e ? e + 1 : e;
    }
    return (int)(best + 0.5f);
}

int vg_text_line_height(int size)
{
    if (!g_font) return size;
    return (int)((float)(g_font->ascent - g_font->descent + g_font->line_gap) * (float)size / (float)g_font->base + 0.5f);
}

static inline uint32_t sdf_sample(const vg_font *f, int32_t u, int32_t v, int gx, int gy, int gw, int gh)
{
    int x0 = (int)(u >> 16), y0 = (int)(v >> 16);
    uint32_t fx = (uint32_t)(u >> 8) & 0xFFu, fy = (uint32_t)(v >> 8) & 0xFFu;
    int x1 = x0 + 1, y1 = y0 + 1;
    uint32_t a, b, c, d;
    if (u < 0) {
        x0 = x1 = 0;
        fx = 0;
    }
    if (v < 0) {
        y0 = y1 = 0;
        fy = 0;
    }
    if (x0 >= gw) x0 = gw - 1;
    if (x1 >= gw) x1 = gw - 1;
    if (y0 >= gh) y0 = gh - 1;
    if (y1 >= gh) y1 = gh - 1;
    a = f->atlas[(gy + y0) * f->aw + gx + x0];
    b = f->atlas[(gy + y0) * f->aw + gx + x1];
    c = f->atlas[(gy + y1) * f->aw + gx + x0];
    d = f->atlas[(gy + y1) * f->aw + gx + x1];
    a = (a * (256u - fx) + b * fx) >> 8;
    c = (c * (256u - fx) + d * fx) >> 8;
    return (a * (256u - fy) + c * fy) >> 8;
}

/* Renders one glyph whose top-left in *pixel* space is (px, py), scaled by
 * (kx, ky) pixels per atlas pixel. */
static void draw_glyph(const vg_glyph *g, float px, float py, float kx, float ky, vg_color c, int weight, int softness)
{
    const vg_font *f = g_font;
    int x0 = vg__floor_to_int(px), y0 = vg__floor_to_int(py);
    int x1 = vg__floor_to_int(px + (float)g->w * kx) + 1, y1 = vg__floor_to_int(py + (float)g->h * ky) + 1;
    int32_t du = (int32_t)(65536.0f / kx), dv = (int32_t)(65536.0f / ky);
    /* coverage = 0.5 + distance_in_dest_pixels */
    float k = (kx + ky) * 0.5f;
    float pds = 128.0f / f->spread;
    int32_t mult = (int32_t)(255.0f * k / pds * 256.0f / (float)(1 + softness));
    uint32_t ca = VG_A(c);
    int cx0 = VG_MAX(x0, G.cx0), cx1 = VG_MIN(x1, G.cx1);
    if (VG__GPU_TARGET) {
        vg_vec2 q[4];
        float w = (float)g->w * kx, h = (float)g->h * ky;
        q[0].x = q[2].x = px;
        q[1].x = q[3].x = px + w;
        q[0].y = q[1].y = py;
        q[2].y = q[3].y = py + h;
        (void)weight;
        (void)softness;
        vg__gpu->glyph(f, q, g->x, g->y, g->x + g->w, g->y + g->h, (kx + ky) * 0.5f, vg__gc(c));
        return;
    }
    int cy0 = VG_MAX(y0, G.cy0), cy1 = VG_MIN(y1, G.cy1);
    for (int y = cy0; y < cy1; y++) {
        uint32_t *row = G.t->px + y * G.t->stride;
        int32_t v = (int32_t)((((float)y + 0.5f - py) / ky) * 65536.0f) - 32768;
        int32_t u = (int32_t)((((float)cx0 + 0.5f - px) / kx) * 65536.0f) - 32768;
        if (v >= (int32_t)g->h << 16) continue;
        for (int x = cx0; x < cx1; x++, u += du) {
            int32_t d, cov;
            if (u >= (int32_t)g->w << 16) break;
            d = (int32_t)sdf_sample(f, u, v, g->x, g->y, g->w, g->h) - 128 + weight;
            cov = 128 + ((d * mult) >> 8);
            if (cov <= 0) continue;
            if (cov > 255) cov = 255;
            row[x] = vg__blend(row[x], c, vg__a256(((uint32_t)cov * ca) / 255u));
        }
    }
    (void)dv;
}

int vg_text_ex(const char *s, int x, int y, int size, vg_color c, const vg_text_opt *opt)
{
    float k, kx, ky, top, maxw = 0.0f;
    int align = opt ? opt->align : 0;
    int weight = opt ? opt->weight : 0;
    int soft = opt ? opt->softness : 0;
    int ls = opt ? opt->letter_space : 0;
    int lh;
    if (!g_font || !s || size <= 0 || VG_A(c) == 0) return 0;
    k = (float)size / (float)g_font->base;
    kx = k * G.sx;
    ky = k * G.sy;
    lh = vg_text_line_height(size);
    top = (float)y;
    if (align & VG_ALIGN_MIDDLE) {
        /* centre on the x-height band rather than the full line box */
        int lines = 1;
        for (const char *p = s; *p; p++)
            if (*p == '\n') lines++;
        top -= ((float)(g_font->ascent + g_font->descent) * k) * 0.5f + (float)(lines - 1) * (float)lh * 0.5f;
        top += (float)g_font->descent * k * 0.0f;
    }
    while (*s) {
        const char *e;
        float w = line_width(s, &e, k, ls);
        float pen = (float)x;
        float base_y = top + (float)g_font->ascent * k;
        if ((align & 3) == VG_ALIGN_CENTER) pen -= w * 0.5f;
        if ((align & 3) == VG_ALIGN_RIGHT) pen -= w;
        if (w > maxw) maxw = w;
        while (s < e) {
            uint32_t cp = vg_utf8_next(&s);
            const vg_glyph *g = glyph_or_fallback(g_font, cp);
            if (!g) continue;
            if (g->w && g->h) {
                float gx = (pen + (float)g->xoff * k + (float)G.tx) * G.sx;
                float gy = (base_y + (float)g->yoff * k + (float)G.ty) * G.sy;
                draw_glyph(g, gx, gy, kx, ky, c, weight, soft);
            }
            pen += (float)g->adv16 / 16.0f * k + (float)ls;
        }
        if (*s == '\n') s++;
        top += (float)lh;
    }
    return (int)(maxw + 0.5f);
}

int vg_text(const char *s, int x, int y, int size, vg_color c, int align)
{
    vg_text_opt o;
    o.align = align;
    o.weight = 0;
    o.softness = 0;
    o.letter_space = 0;
    return vg_text_ex(s, x, y, size, c, &o);
}

void vg_text_rot(const char *s, int x, int y, int size, float angle, vg_color c, int align)
{
    /* Each glyph is placed along the rotated baseline and drawn with an
     * inverse-mapped sampler. */
    float k, cs, sn, w, pen;
    float pds;
    uint32_t ca = VG_A(c);
    if (!g_font || !s) return;
    k = (float)size / (float)g_font->base;
    cs = vg_cosf(angle);
    sn = vg_sinf(angle);
    w = line_width(s, NULL, k, 0);
    pen = ((align & 3) == VG_ALIGN_CENTER) ? -w * 0.5f : ((align & 3) == VG_ALIGN_RIGHT ? -w : 0.0f);
    pds = 128.0f / g_font->spread;
    while (*s && *s != '\n') {
        uint32_t cp = vg_utf8_next(&s);
        const vg_glyph *g = glyph_or_fallback(g_font, cp);
        if (!g) continue;
        if (g->w && g->h) {
            /* glyph box corners in local (unrotated) virtual space relative to (x,y) */
            float lx = pen + (float)g->xoff * k;
            float ly = (float)g->yoff * k + (float)g_font->ascent * k * ((align & VG_ALIGN_MIDDLE) ? 0.5f : 1.0f);
            float gw = (float)g->w * k, gh = (float)g->h * k;
            float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
            float scale = k * (G.sx + G.sy) * 0.5f;
            int32_t mult = (int32_t)(255.0f * scale / pds * 256.0f);
            vg_vec2 q[4];
            for (int i = 0; i < 4; i++) {
                float qx = lx + ((i & 1) ? gw : 0.0f), qy = ly + ((i & 2) ? gh : 0.0f);
                float rx = ((float)x + (float)G.tx + qx * cs - qy * sn) * G.sx;
                float ry = ((float)y + (float)G.ty + qx * sn + qy * cs) * G.sy;
                q[i].x = rx;
                q[i].y = ry;
                if (rx < minx) minx = rx;
                if (ry < miny) miny = ry;
                if (rx > maxx) maxx = rx;
                if (ry > maxy) maxy = ry;
            }
            if (VG__GPU_TARGET) {
                if (ca) vg__gpu->glyph(g_font, q, g->x, g->y, g->x + g->w, g->y + g->h, scale, vg__gc(c));
            } else {
                int x0 = VG_MAX(vg__floor_to_int(minx), G.cx0), x1 = VG_MIN(vg__floor_to_int(maxx) + 1, G.cx1);
                int y0 = VG_MAX(vg__floor_to_int(miny), G.cy0), y1 = VG_MIN(vg__floor_to_int(maxy) + 1, G.cy1);
                for (int py = y0; py < y1; py++) {
                    uint32_t *row = G.t->px + py * G.t->stride;
                    for (int px = x0; px < x1; px++) {
                        /* pixel → virtual, then un-rotate around (x, y) */
                        float vx = ((float)px + 0.5f) / G.sx - (float)G.tx - (float)x;
                        float vy = ((float)py + 0.5f) / G.sy - (float)G.ty - (float)y;
                        float ux = vx * cs + vy * sn - lx;
                        float uy = -vx * sn + vy * cs - ly;
                        int32_t u, v, d, cov;
                        if (ux < 0.0f || uy < 0.0f || ux >= gw || uy >= gh) continue;
                        u = (int32_t)(ux / k * 65536.0f) - 32768;
                        v = (int32_t)(uy / k * 65536.0f) - 32768;
                        d = (int32_t)sdf_sample(g_font, u, v, g->x, g->y, g->w, g->h) - 128;
                        cov = 128 + ((d * mult) >> 8);
                        if (cov <= 0) continue;
                        if (cov > 255) cov = 255;
                        row[px] = vg__blend(row[px], c, vg__a256(((uint32_t)cov * ca) / 255u));
                    }
                }
            }
        }
        pen += (float)g->adv16 / 16.0f * k;
    }
}

int vg_text_wrap(const char *s, int x, int y, int max_w, int size, int line_h, vg_color c, int align, bool draw)
{
    char line[512];
    int lines = 0;
    float k;
    if (!g_font || !s) return 0;
    k = (float)size / (float)g_font->base;
    while (*s) {
        /* Greedy: extend word by word while it fits. */
        const char *p = s, *last_break = NULL;
        float w = 0.0f;
        size_t n;
        while (*p && *p != '\n') {
            const char *q = p;
            uint32_t cp = vg_utf8_next(&q);
            const vg_glyph *g = glyph_or_fallback(g_font, cp);
            float adv = g ? (float)g->adv16 / 16.0f * k : 0.0f;
            if (cp == ' ') last_break = p;
            if (w + adv > (float)max_w && p != s) {
                if (last_break && last_break > s) p = last_break;
                break;
            }
            w += adv;
            p = q;
        }
        n = (size_t)(p - s);
        if (n >= sizeof line) n = sizeof line - 1;
        vg_memcpy(line, s, n);
        line[n] = '\0';
        if (draw) vg_text(line, x, y + lines * line_h, size, c, align & 3);
        lines++;
        s = p;
        while (*s == ' ') s++;
        if (*s == '\n') s++;
    }
    return lines;
}
