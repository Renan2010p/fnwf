/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — the office.
 *
 * The room is painted into a 1280x720 (virtual) panorama covering 180°, then
 * re-projected per column onto the screen (vg_cylinder) so panning feels like
 * turning your head. Everything that never changes is painted once into a
 * static layer; each frame copies it and adds the living parts (lamp, fan,
 * clock, halls, doors, buttons, vent).
 */
#include "fnwf_night.h"
#include "fnwf_ui.h"

/* Layout, in panorama coordinates (same as the original game). */
#define BW_L 400
#define BW_R 880
#define BW_T 80
#define BW_B 600
#define HALL_W 110
#define HALL_T 95
#define HALL_B 585
#define HALL_LX 50
#define HALL_RX 1120
#define VENT_X 580
#define VENT_Y 490
#define VENT_W 120
#define VENT_H 80
#define VX 640

static const vg_rect g_buttons[OB_COUNT] = {
    {180, 296, 92, 52},  /* door L */
    {180, 356, 92, 52},  /* light L */
    {1008, 296, 92, 52}, /* door R */
    {1008, 356, 92, 52}, /* light R */
    {712, 516, 64, 44},  /* vent light */
};

static struct {
    vg_surface stat, dyn;
    vg_cylinder cyl;
    int pw, ph;
    bool ready;
    bool full_restore; /* the whole dynamic layer must be refreshed */
} O;

/* Every part of the office that can change, in panorama coordinates. Each
 * frame only these areas are restored from the static layer instead of
 * copying the whole panorama. Anything drawn outside them must set
 * O.full_restore. */
static const vg_rect g_dirty[] = {
    {420, 0, 440, 170},   /* lamp and bulb glow */
    {752, 100, 56, 56},   /* clock hands */
    {660, 420, 342, 204}, /* CRT screen and glow */
    {266, 550, 92, 90},   /* fan */
    {40, 90, 130, 500},   /* left hall + door */
    {1110, 90, 130, 500}, /* right hall + door */
    {418, 288, 444, 304}, /* vent, Alice crawling out */
    {84, 240, 284, 224},  /* left buttons + glow */
    {912, 240, 284, 224}, /* right buttons + glow */
    {644, 470, 200, 140}, /* vent light button */
};

static void restore_rect(vg_rect r)
{
    float sx = (float)O.pw / 1280.0f, sy = (float)O.ph / 720.0f;
    int x0 = VG_CLAMP((int)((float)r.x * sx), 0, O.pw), x1 = VG_CLAMP((int)((float)(r.x + r.w) * sx) + 1, 0, O.pw);
    int y0 = VG_CLAMP((int)((float)r.y * sy), 0, O.ph), y1 = VG_CLAMP((int)((float)(r.y + r.h) * sy) + 1, 0, O.ph);
    for (int y = y0; y < y1; y++)
        vg_memcpy(O.dyn.px + y * O.dyn.stride + x0, O.stat.px + y * O.stat.stride + x0, (size_t)(x1 - x0) * 4u);
}

/* ── helpers ────────────────────────────────────────────────────────── */

static vg_vec2 V2(float x, float y)
{
    vg_vec2 v;
    v.x = x;
    v.y = y;
    return v;
}

static float lerpf(float a, float b, float t) { return a + (b - a) * t; }

/* ── static layer ───────────────────────────────────────────────────── */

static void paint_far_walls(void)
{
    vg_gradient_v(0, 0, 150, 720, VG_RGB(30, 28, 34), VG_RGB(18, 16, 20));
    vg_gradient_v(1130, 0, 150, 720, VG_RGB(30, 28, 34), VG_RGB(18, 16, 20));
}

static void paint_ceiling(void)
{
    vg_quad_fill(V2(150, 0), V2(1130, 0), V2(BW_R, BW_T), V2(BW_L, BW_T), VG_RGB(24, 22, 28));
    /* ceiling tiles: rows converge toward the back wall */
    for (int i = 1; i < 6; i++) {
        float t = (float)i / 6.0f;
        float y = t * BW_T;
        vg_line((int)lerpf(150, BW_L, t), (int)y, (int)lerpf(1130, BW_R, t), (int)y, VG_RGB(34, 32, 38));
    }
    for (int i = 0; i <= 10; i++) {
        float t = (float)i / 10.0f;
        vg_line((int)lerpf(150, 1130, t), 0, (int)lerpf(BW_L, BW_R, t), BW_T, VG_RGB(32, 30, 36));
    }
}

static void paint_floor(void)
{
    const int rows = 6, cols = 10;
    for (int r = 0; r < rows; r++) {
        float t0 = (float)r / (float)rows, t1 = (float)(r + 1) / (float)rows;
        /* perspective: rows get taller toward the viewer */
        float y0 = lerpf(BW_B, 720, t0 * t0), y1 = lerpf(BW_B, 720, t1 * t1);
        float l0 = lerpf(BW_L, 150, t0 * t0), r0 = lerpf(BW_R, 1130, t0 * t0);
        float l1 = lerpf(BW_L, 150, t1 * t1), r1 = lerpf(BW_R, 1130, t1 * t1);
        for (int c = 0; c < cols; c++) {
            float a = (float)c / (float)cols, b = (float)(c + 1) / (float)cols;
            bool dark = ((r + c) & 1) != 0;
            vg_color col = dark ? VG_RGB(22, 20, 22) : VG_RGB(70, 66, 64);
            col = vg_shade(col, 0.55f + 0.45f * t1);
            vg_quad_fill(V2(lerpf(l0, r0, a), y0), V2(lerpf(l0, r0, b), y0), V2(lerpf(l1, r1, b), y1),
                         V2(lerpf(l1, r1, a), y1), col);
        }
    }
}

static void paint_checker_band(int x, int y, int w, int h, int tile)
{
    for (int yy = 0; yy * tile < h; yy++)
        for (int xx = 0; xx * tile < w; xx++)
            vg_rect_fill(x + xx * tile, y + yy * tile, VG_MIN(tile, w - xx * tile), VG_MIN(tile, h - yy * tile),
                         ((xx + yy) & 1) ? VG_RGB(20, 18, 22) : VG_RGB(74, 70, 72));
}

static void paint_back_wall(void)
{
    vg_gradient_v(BW_L, BW_T, BW_R - BW_L, 360, VG_RGB(50, 46, 58), VG_RGB(42, 38, 48));
    for (int x = BW_L + 12; x < BW_R; x += 24) vg_rect_fill(x, BW_T, 2, 360, VG_RGBA(70, 64, 80, 60));
    /* grime streaks */
    for (int i = 0; i < 9; i++) {
        int x = BW_L + 30 + (int)(vg_hash32((uint32_t)i * 77u) % 420u);
        int h = 40 + (int)(vg_hash32((uint32_t)i * 31u) % 140u);
        vg_gradient_v(x, BW_T, 6, h, VG_RGBA(20, 18, 16, 90), VG_RGBA(20, 18, 16, 0));
    }
    paint_checker_band(BW_L, 440, BW_R - BW_L, 24, 12);
    vg_gradient_v(BW_L, 464, BW_R - BW_L, BW_B - 464, VG_RGB(52, 40, 34), VG_RGB(36, 28, 24));
    for (int x = BW_L + 40; x < BW_R; x += 40) vg_rect_fill(x, 464, 2, BW_B - 464, VG_RGBA(20, 14, 12, 120));
    vg_rect_fill(BW_L, 462, BW_R - BW_L, 3, VG_RGB(80, 64, 54));

    /* poster: the boss himself */
    {
        int px = 566, py = 104, pw = 148, ph = 190;
        fnwf_look look;
        vg_memset(&look, 0, sizeof look);
        look.light = 0.85f;
        look.t = 2.0f;
        vg_rect_fill(px - 6, py - 6, pw + 12, ph + 12, VG_RGB(26, 20, 18));
        vg_clip(px, py, pw, ph);
        vg_gradient_v(px, py, pw, ph, VG_RGB(120, 30, 34), VG_RGB(40, 10, 14));
        for (int i = 0; i < 12; i++) /* sunburst */
            vg_tri_fill(V2((float)(px + pw / 2), (float)(py + 70)),
                        V2((float)(px + pw / 2) + vg_cosf((float)i * 0.52f) * 200.0f, (float)(py + 70) + vg_sinf((float)i * 0.52f) * 200.0f),
                        V2((float)(px + pw / 2) + vg_cosf((float)i * 0.52f + 0.22f) * 200.0f,
                           (float)(py + 70) + vg_sinf((float)i * 0.52f + 0.22f) * 200.0f),
                        VG_RGBA(255, 200, 80, 40));
        fnwf_draw_head(CHAR_CEDRO, px + 10, py + 6, pw - 20, 140, &look);
        vg_clip_reset();
        vg_rect_fill(px, py + ph - 44, pw, 44, VG_RGB(30, 12, 14));
        vg_text("MÁFIA", px + pw / 2, py + ph - 30, 20, VG_RGB(255, 222, 90), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
        vg_text("PIZZARIA", px + pw / 2, py + ph - 11, 12, VG_RGB(240, 200, 160), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
        /* torn corner */
        vg_tri_fill(V2((float)(px + pw), (float)py), V2((float)(px + pw - 18), (float)py), V2((float)(px + pw), (float)(py + 18)),
                    VG_RGB(44, 40, 50));
    }
    /* rules flyer */
    {
        int fx = 436, fy = 150;
        vg_rect_fill(fx, fy, 92, 112, VG_RGB(196, 188, 168));
        vg_rect_fill(fx + 40, fy - 4, 12, 8, VG_RGBA(200, 200, 170, 160)); /* tape */
        vg_text(fnwf_get_lang() == LANG_PT ? "REGRAS" : "RULES", fx + 46, fy + 18, 14, VG_RGB(120, 24, 24),
                VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
        for (int i = 0; i < 6; i++) {
            int w = 50 + (int)(vg_hash32((uint32_t)i + 9u) % 24u);
            vg_rect_fill(fx + 10, fy + 36 + i * 11, w, 3, VG_RGB(90, 84, 76));
        }
    }
    /* kids' drawings */
    for (int i = 0; i < 3; i++) {
        int dx = 742 + i * 44, dy = 200 + (i & 1) * 22;
        vg_rect_fill(dx, dy, 38, 48, VG_RGB(220, 214, 200));
        vg_circle_fill(dx + 19, dy + 18, 9, i == 0 ? VG_RGB(140, 90, 50) : (i == 1 ? VG_RGB(50, 80, 200) : VG_RGB(220, 90, 160)));
        vg_rect_fill(dx + 12, dy + 27, 14, 14, i == 0 ? VG_RGB(60, 50, 60) : (i == 1 ? VG_RGB(40, 40, 50) : VG_RGB(220, 90, 160)));
        vg_circle_fill(dx + 15, dy + 16, 2, VG_RGB(240, 40, 40));
        vg_circle_fill(dx + 23, dy + 16, 2, VG_RGB(240, 40, 40));
    }
    /* clock face (hands are dynamic) */
    vg_circle_fill(780, 128, 24, VG_RGB(30, 28, 32));
    vg_circle_fill(780, 128, 21, VG_RGB(206, 200, 184));
    for (int i = 0; i < 12; i++) {
        float a = (float)i / 12.0f * VG_TAU;
        vg_circle_fill(780 + (int)(vg_cosf(a) * 17.0f), 128 + (int)(vg_sinf(a) * 17.0f), 1, VG_RGB(40, 36, 34));
    }
    /* vent */
    vg_rect_fill(VENT_X - 8, VENT_Y - 8, VENT_W + 16, VENT_H + 16, VG_RGB(60, 60, 66));
    vg_rect_line(VENT_X - 8, VENT_Y - 8, VENT_W + 16, VENT_H + 16, VG_RGB(90, 92, 100));
    for (int i = 0; i < 4; i++) {
        int cx = i & 1 ? VENT_X + VENT_W + 3 : VENT_X - 3, cy = i & 2 ? VENT_Y + VENT_H + 3 : VENT_Y - 3;
        vg_circle_fill(cx, cy, 2, VG_RGB(120, 120, 128));
    }
}

static void paint_side_walls(void)
{
    vg_quad_fill(V2(150, 0), V2(BW_L, BW_T), V2(BW_L, BW_B), V2(150, 720), VG_RGB(40, 36, 44));
    vg_quad_fill(V2(BW_R, BW_T), V2(1130, 0), V2(1130, 720), V2(BW_R, BW_B), VG_RGB(40, 36, 44));
    /* checker band following the perspective */
    for (int side = 0; side < 2; side++) {
        for (int k = 0; k < 20; k++) {
            float t0 = (float)k / 20.0f, t1 = (float)(k + 1) / 20.0f;
            float xa = side ? lerpf(BW_R, 1130, t0) : lerpf(BW_L, 150, t0);
            float xb = side ? lerpf(BW_R, 1130, t1) : lerpf(BW_L, 150, t1);
            float ya0 = lerpf(440, 470, t0), yb0 = lerpf(440, 470, t1);
            float ya1 = lerpf(464, 500, t0), yb1 = lerpf(464, 500, t1);
            vg_quad_fill(V2(xa, ya0), V2(xb, yb0), V2(xb, (ya1 + yb1) * 0.5f - (yb1 - ya1) * 0.0f), V2(xa, ya1),
                         (k & 1) ? VG_RGB(20, 18, 22) : VG_RGB(70, 66, 68));
        }
    }
    /* wall posters: the other members of the "staff" */
    {
        fnwf_look look;
        vg_memset(&look, 0, sizeof look);
        look.light = 0.7f;
        look.t = 1.0f;
        vg_rect_fill(296, 140, 84, 108, VG_RGB(20, 20, 26));
        vg_clip(300, 144, 76, 100);
        vg_gradient_v(300, 144, 76, 100, VG_RGB(30, 50, 120), VG_RGB(10, 14, 30));
        fnwf_draw_head(CHAR_ESER, 300, 150, 76, 90, &look);
        vg_clip_reset();
        vg_rect_fill(900, 140, 84, 108, VG_RGB(20, 20, 26));
        vg_clip(904, 144, 76, 100);
        vg_gradient_v(904, 144, 76, 100, VG_RGB(140, 50, 100), VG_RGB(30, 10, 24));
        fnwf_draw_head(CHAR_ALICE, 904, 150, 76, 90, &look);
        vg_clip_reset();
    }
    /* door control plates */
    vg_rect_fill(170, 270, 112, 150, VG_RGB(28, 26, 30));
    vg_rect_line(170, 270, 112, 150, VG_RGB(70, 66, 72));
    vg_rect_fill(998, 270, 112, 150, VG_RGB(28, 26, 30));
    vg_rect_line(998, 270, 112, 150, VG_RGB(70, 66, 72));
    vg_text("CTRL", 226, 282, 11, VG_RGB(160, 150, 130), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    vg_text("CTRL", 1054, 282, 11, VG_RGB(160, 150, 130), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
}

static void paint_hall_frame(int x)
{
    vg_rect_fill(x, HALL_T, HALL_W, HALL_B - HALL_T, VG_RGB(6, 6, 8));
    /* corridor seen through the doorway */
    vg_quad_fill(V2((float)x, (float)HALL_B), V2((float)(x + HALL_W), (float)HALL_B), V2((float)(x + HALL_W - 30), 430),
                 V2((float)(x + 30), 430), VG_RGB(12, 11, 12));
    vg_rect_frame(x - 8, HALL_T - 8, HALL_W + 16, HALL_B - HALL_T + 8, 8, VG_RGB(58, 54, 52));
    for (int y = HALL_T; y < HALL_B; y += 24) {
        vg_rect_fill(x - 8, y, 8, 12, VG_RGB(170, 140, 40));
        vg_rect_fill(x + HALL_W, y + 12, 8, 12, VG_RGB(170, 140, 40));
    }
}

static void paint_desk(void)
{
    const int by = 630, fy = 686;
    vg_quad_fill(V2(VX - 230, by), V2(VX + 230, by), V2(VX + 402, fy), V2(VX - 402, fy), VG_RGB(78, 62, 52));
    for (int i = 1; i < 6; i++) {
        float t = (float)i / 6.0f;
        vg_line((int)lerpf(VX - 230, VX - 402, t), (int)lerpf(by, fy, t), (int)lerpf(VX + 230, VX + 402, t),
                (int)lerpf(by, fy, t), VG_RGBA(50, 38, 30, 120));
    }
    vg_line(VX - 230, by, VX + 230, by, VG_RGB(130, 110, 92));
    vg_gradient_v(VX - 402, fy, 804, 34, VG_RGB(60, 48, 40), VG_RGB(34, 26, 22));
    vg_rect_fill(VX + 250, 692, 96, 18, VG_RGB(70, 56, 46));
    vg_rect_fill(VX + 290, 699, 16, 4, VG_RGB(150, 130, 90));
    /* CRT monitor body (screen is dynamic) */
    vg_rect_fill(VX + 176, 462, 168, 122, VG_RGB(54, 52, 50));
    vg_rect_line(VX + 176, 462, 168, 122, VG_RGB(90, 88, 84));
    vg_rect_fill(VX + 246, 584, 28, 34, VG_RGB(44, 42, 40));
    vg_rect_fill(VX + 210, 614, 100, 14, VG_RGB(50, 48, 46));
    /* keyboard */
    vg_quad_fill(V2(VX - 120, 652), V2(VX + 120, 652), V2(VX + 130, 680), V2(VX - 130, 680), VG_RGB(40, 42, 48));
    for (int r = 0; r < 3; r++)
        for (int k = 0; k < 14; k++)
            vg_rect_fill(VX - 110 + k * 16 - r * 2, 657 + r * 7, 12, 5, VG_RGB(70, 72, 80));
    /* papers */
    vg_quad_fill(V2(VX - 300, 640), V2(VX - 220, 636), V2(VX - 210, 668), V2(VX - 296, 674), VG_RGB(190, 186, 170));
    vg_quad_fill(V2(VX - 290, 646), V2(VX - 206, 648), V2(VX - 212, 680), V2(VX - 300, 676), VG_RGB(214, 210, 196));
    for (int i = 0; i < 4; i++) vg_rect_fill(VX - 284, 654 + i * 6, 56, 2, VG_RGB(120, 116, 110));
    /* phone */
    vg_rect_fill(VX - 190, 620, 56, 22, VG_RGB(120, 26, 30));
    vg_ellipse_fill(VX - 162, 616, 32, 7, VG_RGB(140, 32, 36));
    vg_circle_fill(VX - 162, 632, 6, VG_RGB(60, 14, 16));
    /* the generator's fuel: a coxinha on a plate */
    vg_ellipse_fill(VX + 120, 664, 30, 8, VG_RGB(220, 220, 226));
    {
        vg_vec2 cx[5];
        cx[0] = V2(VX + 120, 630);
        cx[1] = V2(VX + 134, 650);
        cx[2] = V2(VX + 132, 662);
        cx[3] = V2(VX + 108, 662);
        cx[4] = V2(VX + 106, 650);
        vg_poly_fill(cx, 5, VG_RGB(214, 150, 60));
        vg_ellipse_fill(VX + 120, 656, 13, 8, VG_RGB(214, 150, 60));
        vg_ellipse_fill(VX + 116, 648, 4, 6, VG_RGB(240, 190, 100));
    }
    /* mug */
    vg_rect_fill(VX + 52, 640, 24, 28, VG_RGB(170, 40, 40));
    vg_circle_line(VX + 80, 652, 6, VG_RGB(170, 40, 40));
    vg_text("T", VX + 64, 654, 12, VG_RGB(240, 220, 180), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    /* fan base */
    vg_rect_fill(VX - 346, 660, 32, 22, VG_RGB(56, 56, 62));
    vg_rect_fill(VX - 338, 628, 16, 34, VG_RGB(62, 62, 68));
}

static void paint_ambient(void)
{
    /* the pool of lamp light on the desk never changes: baked */
    vg_glow(VX, 560, 380, 160, VG_RGBA(255, 210, 150, 22), true);
    vg_gradient_v(0, 0, 1280, 140, VG_RGBA(0, 0, 0, 120), VG_RGBA(0, 0, 0, 0));
    vg_gradient_v(0, 620, 1280, 100, VG_RGBA(0, 0, 0, 0), VG_RGBA(0, 0, 0, 80));
    vg_gradient_h(0, 0, 260, 720, VG_RGBA(0, 0, 0, 120), VG_RGBA(0, 0, 0, 0));
    vg_gradient_h(1020, 0, 260, 720, VG_RGBA(0, 0, 0, 0), VG_RGBA(0, 0, 0, 120));
}

void fnwf_office_rebuild(void)
{
    vg_surface *prev = vg_target_surface();
    if (!O.ready) return;
    vg_target(&O.stat, 1280, 720);
    vg_clear(VG_RGB(8, 7, 10));
    paint_far_walls();
    paint_ceiling();
    paint_floor();
    paint_back_wall();
    paint_side_walls();
    paint_hall_frame(HALL_LX);
    paint_hall_frame(HALL_RX);
    paint_desk();
    paint_ambient();
    O.full_restore = true;
    if (prev) vg_target(prev, VW, VH);
}

static int g_canvas_w, g_canvas_h;
static bool g_hq;

/* (Re)configures the panorama inside the buffers allocated at start-up. */
static void configure(bool hq)
{
    /* The visible 100° of a 180° panorama is magnified ~1.8x; High quality
     * renders the panorama denser than the screen so it stays sharp. */
    float density = hq ? 1.6f : 1.0f;
    O.pw = (int)((float)g_canvas_w * density);
    O.ph = g_canvas_h;
    O.stat.w = O.dyn.w = O.pw;
    O.stat.h = O.dyn.h = O.ph;
    O.stat.stride = O.dyn.stride = O.pw;
    vg_cylinder_init(&O.cyl, NULL, g_canvas_w, g_canvas_h, O.pw, O.ph, 100.0f, 45.0f);
    g_hq = hq;
}

bool fnwf_office_init(vg_arena *arena, int canvas_w, int canvas_h, bool hq)
{
    int max_w = (int)((float)canvas_w * 1.6f);
    g_canvas_w = canvas_w;
    g_canvas_h = canvas_h;
    /* allocate for the largest configuration so quality can change live */
    if (!vg_surface_alloc(&O.stat, arena, max_w, canvas_h)) return false;
    if (!vg_surface_alloc(&O.dyn, arena, max_w, canvas_h)) return false;
    O.cyl.col_u = VG_NEW_ARRAY(arena, int32_t, canvas_w);
    O.cyl.col_k = VG_NEW_ARRAY(arena, int32_t, canvas_w);
    if (!O.cyl.col_u || !O.cyl.col_k) return false;
    configure(hq);
    O.ready = true;
    O.full_restore = true;
    fnwf_office_rebuild();
    return true;
}

void fnwf_office_set_quality(bool hq)
{
    if (!O.ready || hq == g_hq) return;
    configure(hq);
    fnwf_office_rebuild();
}

/* ── dynamic layer ──────────────────────────────────────────────────── */

static void draw_lamp(const fnwf_night *n, float bright)
{
    vg_line(VX, 0, VX, 46, VG_RGB(20, 20, 22));
    vg_quad_fill(V2(VX - 10, 44), V2(VX + 10, 44), V2(VX + 34, 66), V2(VX - 34, 66), VG_RGB(46, 70, 60));
    if (bright > 0.05f) {
        vg_ellipse_fill(VX, 66, 22, 5, vg_fade(VG_RGB(255, 236, 190), (int)(255 * bright)));
        vg_glow(VX, 70, 200, 84, VG_RGBA(255, 220, 160, (int)(70 * bright)), true);
    }
    VG_UNUSED(n);
}

static void draw_clock(const fnwf_night *n)
{
    float prog = n->duration > 0.0f ? n->t / n->duration * 6.0f : 0.0f; /* hours since midnight */
    float am = (prog / 12.0f) * VG_TAU - VG_PI * 0.5f;
    float mm = vg_fmodf(prog, 1.0f) * VG_TAU - VG_PI * 0.5f;
    vg_line_thick(780, 128, 780 + vg_cosf(am) * 10.0f, 128 + vg_sinf(am) * 10.0f, 2.5f, VG_RGB(30, 26, 24));
    vg_line_thick(780, 128, 780 + vg_cosf(mm) * 16.0f, 128 + vg_sinf(mm) * 16.0f, 1.5f, VG_RGB(60, 20, 20));
    vg_circle_fill(780, 128, 2, VG_RGB(30, 26, 24));
}

static void draw_crt(const fnwf_night *n, bool powered)
{
    int sx = VX + 186, sy = 472, sw = 148, sh = 100;
    if (!powered) {
        vg_rect_fill(sx, sy, sw, sh, VG_RGB(10, 12, 12));
        return;
    }
    vg_rect_fill(sx, sy, sw, sh, VG_RGB(8, 26, 14));
    vg_fx_noise(sx, sy, sw, sh, 0.12f, fnwf_frame_seed());
    for (int y = sy; y < sy + sh; y += 4) vg_rect_fill(sx, y, sw, 1, VG_RGBA(0, 0, 0, 90));
    vg_text("CAM", sx + 10, sy + 10, 14, VG_RGB(60, 220, 110), 0);
    vg_text(fnwf_cam_code(n->cam), sx + 54, sy + 10, 14, VG_RGB(60, 220, 110), 0);
    if (vg_fmodf(n->fx_t, 1.0f) < 0.5f) vg_circle_fill(sx + sw - 16, sy + 16, 4, VG_RGB(220, 40, 40));
    vg_glow(sx + sw / 2, sy + sh / 2, sw, sh, VG_RGBA(40, 255, 120, 22), true);
}

static void draw_fan(const fnwf_night *n, bool powered)
{
    int cx = VX - 330, cy = 594;
    float a0 = powered ? n->fx_t * 14.0f : 0.3f;
    vg_circle_fill(cx, cy, 38, VG_RGB(70, 26, 26));
    vg_circle_fill(cx, cy, 33, VG_RGB(30, 30, 34));
    for (int i = 0; i < 4; i++) {
        float a = a0 + (float)i * VG_PI * 0.5f;
        vg_vec2 p[3];
        p[0] = V2((float)cx, (float)cy);
        p[1] = V2((float)cx + vg_cosf(a) * 30.0f, (float)cy + vg_sinf(a) * 30.0f);
        p[2] = V2((float)cx + vg_cosf(a + 0.5f) * 30.0f, (float)cy + vg_sinf(a + 0.5f) * 30.0f);
        vg_poly_fill(p, 3, powered ? VG_RGBA(120, 120, 128, 150) : VG_RGB(110, 110, 118));
    }
    for (int r = 12; r <= 33; r += 7) vg_circle_line(cx, cy, r, VG_RGBA(150, 150, 160, 120));
    vg_circle_fill(cx, cy, 7, VG_RGB(84, 84, 90));
}

static void draw_hall(const fnwf_night *n, int side, bool powered)
{
    int x = side == SIDE_L ? HALL_LX : HALL_RX;
    int who = fnwf_ai_at(&n->ai, side == SIDE_L ? LOC_LEFT_DOOR : LOC_RIGHT_DOOR);
    bool lit = powered && n->light[side];
    fnwf_look look;
    vg_memset(&look, 0, sizeof look);
    look.t = n->fx_t;
    vg_clip(x, HALL_T, HALL_W, HALL_B - HALL_T);
    if (lit) {
        float fl = 0.85f + 0.15f * vg_sinf(n->fx_t * 31.0f) * vg_sinf(n->fx_t * 7.0f);
        vg_gradient_v(x, HALL_T, HALL_W, HALL_B - HALL_T, vg_shade(VG_RGB(120, 112, 92), fl), vg_shade(VG_RGB(60, 54, 44), fl));
        vg_quad_fill(V2((float)x, (float)HALL_B), V2((float)(x + HALL_W), (float)HALL_B),
                     V2((float)(x + HALL_W - 30), 430), V2((float)(x + 30), 430), vg_shade(VG_RGB(80, 74, 66), fl));
        vg_rect_fill(x + 30, 250, HALL_W - 60, 180, vg_shade(VG_RGB(40, 36, 32), fl));
        /* a poster down the hall */
        vg_rect_fill(side == SIDE_L ? x + 4 : x + HALL_W - 22, 260, 18, 26, vg_shade(VG_RGB(150, 60, 60), fl));
        look.light = fl;
        look.t = n->fx_t;
    }
    if (who >= 0) {
        if (lit) {
            fnwf_draw_char((fnwf_char)who, POSE_STAND, x + HALL_W / 2, HALL_B + 10, 430, &look);
        } else if (powered) {
            /* only a glint of eyes in the dark */
            look.eyes_only = true;
            look.light = 0.0f;
            fnwf_draw_char((fnwf_char)who, POSE_STAND, x + HALL_W / 2, HALL_B + 10, 430, &look);
            vg_rect_fill(x, HALL_T, HALL_W, HALL_B - HALL_T, VG_RGBA(0, 0, 0, 150));
        }
    }
    vg_clip_reset();
}

static void draw_door(const fnwf_night *n, int side)
{
    int x = side == SIDE_L ? HALL_LX : HALL_RX;
    float a = n->door_anim[side];
    int h = (int)((float)(HALL_B - HALL_T) * vg_ease_out_cubic(a));
    if (h <= 1) return;
    vg_rect_fill(x, HALL_T, HALL_W, h, VG_RGB(84, 80, 78));
    for (int y = HALL_T + 10; y < HALL_T + h; y += 16) {
        vg_rect_fill(x, y, HALL_W, 3, VG_RGB(64, 60, 58));
        vg_rect_fill(x, y + 3, HALL_W, 1, VG_RGB(110, 106, 102));
    }
    /* hazard edge */
    vg_clip(x, HALL_T + h - 16, HALL_W, 16);
    for (int i = -2; i < 10; i++) {
        float bx = (float)(x + i * 16);
        vg_quad_fill(V2(bx, (float)(HALL_T + h - 16)), V2(bx + 8, (float)(HALL_T + h - 16)), V2(bx + 24, (float)(HALL_T + h)),
                     V2(bx + 16, (float)(HALL_T + h)), VG_RGB(200, 170, 40));
    }
    vg_clip_reset();
    if (a > 0.95f) {
        vg_rect_fill(x + HALL_W / 2 - 18, HALL_T + 60, 36, 26, VG_RGB(12, 18, 14));
        vg_rect_line(x + HALL_W / 2 - 18, HALL_T + 60, 36, 26, VG_RGB(110, 106, 100));
    }
    vg_rect_line(x, HALL_T, HALL_W, h, VG_RGB(110, 106, 100));
}

static void draw_vent(const fnwf_night *n, bool powered)
{
    bool lit = powered && n->vent_light;
    bool alice = fnwf_ai_at(&n->ai, LOC_OFFICE_VENT) == CHAR_ALICE;
    vg_clip(VENT_X, VENT_Y, VENT_W, VENT_H);
    if (lit) {
        vg_gradient_v(VENT_X, VENT_Y, VENT_W, VENT_H, VG_RGB(120, 124, 134), VG_RGB(60, 62, 70));
        vg_rect_fill(VENT_X + 30, VENT_Y + 20, VENT_W - 60, VENT_H - 36, VG_RGB(36, 38, 44));
        vg_line(VENT_X, VENT_Y, VENT_X + 30, VENT_Y + 20, VG_RGB(80, 82, 90));
        vg_line(VENT_X + VENT_W, VENT_Y, VENT_X + VENT_W - 30, VENT_Y + 20, VG_RGB(80, 82, 90));
    } else {
        vg_rect_fill(VENT_X, VENT_Y, VENT_W, VENT_H, VG_RGB(5, 5, 7));
    }
    vg_clip_reset();
    if (alice) {
        /* crawling out of the vent, toward you */
        fnwf_look look;
        float emerge = vg_minf(1.0f, n->ai.bots[CHAR_ALICE].stare_timer / 1.5f);
        vg_memset(&look, 0, sizeof look);
        look.t = n->fx_t;
        look.light = lit ? 1.0f : 0.18f;
        look.twitch = 0.6f;
        vg_clip(VENT_X - 160, VENT_Y - 200, VENT_W + 320, 300);
        fnwf_draw_char(CHAR_ALICE, POSE_CRAWL, VX, VENT_Y + VENT_H + (int)(30.0f * emerge), (int)(150.0f + 120.0f * emerge), &look);
        vg_clip_reset();
    }
    /* grate slats over the opening */
    if (!alice) {
        for (int i = 1; i < 5; i++)
            vg_rect_fill(VENT_X, VENT_Y + i * VENT_H / 5 - 2, VENT_W, 4, lit ? VG_RGB(150, 152, 160) : VG_RGB(40, 40, 46));
    }
}

static void draw_button(fnwf_office_button b, bool on, float hover, vg_color on_col, const char *label)
{
    vg_rect r = g_buttons[b];
    vg_color base = on ? on_col : VG_RGB(56, 56, 62);
    vg_rect_fill(r.x + 3, r.y + 4, r.w, r.h, VG_RGBA(0, 0, 0, 120));
    vg_rect_fill(r.x, r.y, r.w, r.h, base);
    vg_rect_fill(r.x, r.y, r.w, r.h / 3, vg_fade(VG_WHITE, on ? 50 : 18));
    vg_rect_frame(r.x, r.y, r.w, r.h, 2, vg_mix(VG_RGB(20, 20, 24), VG_RGB(230, 230, 240), hover));
    if (on) vg_glow(r.x + r.w / 2, r.y + r.h / 2, r.w, r.h, vg_fade(on_col, 90), true);
    vg_text(label, r.x + r.w / 2, r.y + r.h / 2 + 1, b == OB_VENT_LIGHT ? 12 : 15,
            on ? VG_RGB(20, 20, 20) : VG_RGB(190, 190, 196), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
}

static void draw_power_out(const fnwf_night *n)
{
    vg_rect_fill(0, 0, 1280, 720, VG_RGBA(0, 0, 0, 225));
    if (n->po_phase == 1) {
        /* Cedro at the left doorway, his face lit by his own glow, to the tune */
        fnwf_look look;
        bool on = vg_fmodf(n->po_timer * 2.3f, 1.0f) < 0.62f || vg_hash32((uint32_t)(n->po_timer * 9.0f)) % 3u == 0u;
        vg_memset(&look, 0, sizeof look);
        look.t = n->fx_t;
        look.light = on ? 0.35f : 0.0f;
        look.eyes_only = !on;
        vg_clip(HALL_LX, HALL_T, HALL_W, HALL_B - HALL_T);
        fnwf_draw_char(CHAR_CEDRO, POSE_STAND, HALL_LX + HALL_W / 2, HALL_B + 10, 430, &look);
        vg_clip_reset();
        if (on) vg_glow(HALL_LX + HALL_W / 2, 220, 120, 120, VG_RGBA(255, 160, 60, 40), true);
    }
}

void fnwf_office_draw(const fnwf_night *n)
{
    bool powered = !n->power_out;
    vg_surface *canvas = vg_target_surface();
    if (O.full_restore) {
        vg_surface_copy(&O.dyn, &O.stat);
        O.full_restore = false;
    } else {
        for (int i = 0; i < VG_ARRAY_LEN(g_dirty); i++) restore_rect(g_dirty[i]);
    }
    vg_target(&O.dyn, 1280, 720);

    draw_lamp(n, powered ? (0.75f + 0.25f * (1.0f - n->lamp_flicker)) : 0.0f);
    draw_clock(n);
    draw_crt(n, powered);
    draw_fan(n, powered);
    draw_hall(n, SIDE_L, powered);
    draw_hall(n, SIDE_R, powered);
    draw_door(n, SIDE_L);
    draw_door(n, SIDE_R);
    draw_vent(n, powered);
    if (powered) {
        draw_button(OB_DOOR_L, n->door[SIDE_L], n->hover_button_t[OB_DOOR_L], VG_RGB(220, 50, 50), T(S_DOOR));
        draw_button(OB_LIGHT_L, n->light[SIDE_L], n->hover_button_t[OB_LIGHT_L], VG_RGB(240, 230, 170), T(S_LIGHT));
        draw_button(OB_DOOR_R, n->door[SIDE_R], n->hover_button_t[OB_DOOR_R], VG_RGB(220, 50, 50), T(S_DOOR));
        draw_button(OB_LIGHT_R, n->light[SIDE_R], n->hover_button_t[OB_LIGHT_R], VG_RGB(240, 230, 170), T(S_LIGHT));
        draw_button(OB_VENT_LIGHT, n->vent_light, n->hover_button_t[OB_VENT_LIGHT], VG_RGB(170, 210, 240), "VENT");
    } else {
        draw_power_out(n);
        O.full_restore = true; /* the blackout covers everything */
    }

    vg_cylinder_draw(&O.cyl, &O.dyn, canvas, n->pan, FG->settings.high_quality);
    vg_target(canvas, VW, VH);
    /* the lamp stutter darkens the view (screen space, nothing to restore) */
    if (n->lamp_flicker > 0.5f && powered) vg_rect_fill(0, 0, VW, VH, VG_RGBA(0, 0, 0, 90));
}

fnwf_office_button fnwf_office_hit(const fnwf_night *n, int vx, int vy)
{
    int px, py, cx = vx * O.cyl.screen_w / VW, cy = vy * O.cyl.screen_h / VH;
    vg_cylinder_unproject(&O.cyl, n->pan, cx, cy, &px, &py);
    px = px * 1280 / O.pw;
    py = py * 720 / O.ph;
    for (int b = 0; b < OB_COUNT; b++)
        if (vg_rect_contains(g_buttons[b], px, py)) return (fnwf_office_button)b;
    return OB_NONE;
}
