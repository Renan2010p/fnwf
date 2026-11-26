/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — splash, warning and loading screens.
 */
#include "../fnwf_ui.h"

/* ── Splash: the Vigia engine, then the author ──────────────────────── */

static float g_t;

static void splash_enter(void) { g_t = 0.0f; }

static void splash_update(float dt)
{
    g_t += dt;
    if ((g_t > 0.6f && ui_any()) || g_t > 5.2f) fnwf_goto(ST_WARNING);
}

static void draw_eye_logo(int cx, int cy, float open, float t)
{
    int rx = 90, ry = (int)(46.0f * open);
    vg_glow(cx, cy, 260, 160, VG_RGBA(60, 140, 255, (int)(60.0f * open)), true);
    if (ry > 1) {
        vg_ellipse_fill(cx, cy, rx, ry, VG_RGB(230, 236, 246));
        vg_circle_fill(cx + (int)(vg_sinf(t * 1.3f) * 14.0f), cy, VG_MIN(ry, 34), VG_RGB(40, 110, 220));
        vg_circle_fill(cx + (int)(vg_sinf(t * 1.3f) * 14.0f), cy, VG_MIN(ry, 16), VG_RGB(8, 10, 16));
        vg_circle_fill(cx + (int)(vg_sinf(t * 1.3f) * 14.0f) - 8, cy - 8, VG_MIN(ry / 3, 6), VG_WHITE);
    }
    vg_line_thick((float)(cx - rx - 20), (float)cy, (float)(cx - rx + 6), (float)(cy - 2), 4, VG_RGB(230, 236, 246));
    vg_line_thick((float)(cx + rx - 6), (float)(cy - 2), (float)(cx + rx + 20), (float)cy, 4, VG_RGB(230, 236, 246));
}

static void splash_draw(void)
{
    vg_clear(VG_RGB(4, 5, 8));
    if (g_t < 2.6f) {
        float a = vg_saturate(g_t * 2.0f) * vg_saturate((2.6f - g_t) * 2.0f);
        float open = vg_ease_out_cubic(vg_saturate((g_t - 0.2f) * 1.5f));
        draw_eye_logo(VW / 2, VH / 2 - 50, open, g_t);
        vg_text("VIGIA", VW / 2, VH / 2 + 60, 52, VG_RGBA(230, 236, 246, (int)(255 * a)), VG_ALIGN_CENTER);
        vg_text("ENGINE · C99", VW / 2, VH / 2 + 126, 18, VG_RGBA(120, 150, 200, (int)(255 * a)), VG_ALIGN_CENTER);
        vg_rect_fill(0, 0, VW, VH, VG_RGBA(0, 0, 0, (int)(255 * (1.0f - a))));
    } else {
        float t = g_t - 2.6f;
        float a = vg_saturate(t * 2.0f) * vg_saturate((2.6f - t) * 2.0f);
        vg_text("Renan Lucas", VW / 2, VH / 2 - 30, 48, VG_RGBA(240, 240, 240, (int)(255 * a)), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
        vg_text(T(S_PRESENTS), VW / 2, VH / 2 + 30, 22, VG_RGBA(150, 150, 160, (int)(255 * a)), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    }
    vg_fx_noise(0, 0, VW, VH, 0.03f, fnwf_frame_seed());
}

const fnwf_state st_splash = {"splash", splash_enter, splash_update, splash_draw, NULL};

/* ── Warning ────────────────────────────────────────────────────────── */

static void warning_enter(void) { g_t = 0.0f; }

static void warning_update(float dt)
{
    g_t += dt;
    if ((g_t > 1.0f && ui_any()) || g_t > 7.0f) {
        FG->args.after = ST_MENU;
        fnwf_goto(ST_LOADING);
    }
}

static void warning_draw(void)
{
    vg_clear(VG_BLACK);
    vg_text("⚠", VW / 2, 150, 60, VG_RGB(220, 60, 60), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    vg_text(T(S_WARNING_TITLE), VW / 2, 230, 56, VG_RGB(230, 60, 60), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    vg_text(T(S_WARNING_1), VW / 2, 330, 22, VG_RGB(220, 220, 220), VG_ALIGN_CENTER);
    vg_text(T(S_WARNING_2), VW / 2, 362, 22, VG_RGB(220, 220, 220), VG_ALIGN_CENTER);
    vg_text(T(S_WARNING_3), VW / 2, 420, 22, VG_RGB(255, 200, 120), VG_ALIGN_CENTER);
    vg_text(T(S_WARNING_4), VW / 2, 452, 22, VG_RGB(255, 200, 120), VG_ALIGN_CENTER);
    vg_text(T(S_WARNING_5), VW / 2, 520, 18, VG_RGB(140, 150, 170), VG_ALIGN_CENTER);
    if (g_t > 1.0f && vg_fmodf(g_t, 1.0f) < 0.6f) vg_text(T(S_PRESS_ANY), VW / 2, VH - 60, 16, VG_RGB(110, 110, 120), VG_ALIGN_CENTER);
}

const fnwf_state st_warning = {"warning", warning_enter, warning_update, warning_draw, NULL};

/* ── Loading, with a tip ────────────────────────────────────────────── */

static int g_tip;

static void loading_enter(void)
{
    g_t = 0.0f;
    g_tip = vg_rng_range(&FG->rng, 0, 11);
}

static void loading_update(float dt)
{
    g_t += dt;
    if (g_t > 1.6f) fnwf_goto(FG->args.after);
}

static void loading_draw(void)
{
    vg_clear(VG_RGB(4, 4, 6));
    for (int i = 0; i < 8; i++) {
        float a = g_t * 5.0f + (float)i * VG_TAU / 8.0f;
        int k = (int)(g_t * 10.0f) % 8;
        vg_circle_fill(VW - 90 + (int)(vg_cosf((float)i * VG_TAU / 8.0f) * 22.0f), VH - 90 + (int)(vg_sinf((float)i * VG_TAU / 8.0f) * 22.0f), 4,
                       i == k ? VG_WHITE : VG_RGB(70, 70, 80));
        VG_UNUSED(a);
    }
    vg_text(T(S_LOADING), VW - 130, VH - 90, 20, VG_RGB(200, 200, 210), VG_ALIGN_RIGHT | VG_ALIGN_MIDDLE);
    vg_text_wrap(T((fnwf_str)(S_TIP_1 + g_tip)), VW / 2, VH / 2 - 20, 900, 24, 34, VG_RGB(210, 210, 220), VG_ALIGN_CENTER, true);
    vg_rect_fill(VW / 2 - 200, VH / 2 + 60, 400, 4, VG_RGB(40, 40, 48));
    vg_rect_fill(VW / 2 - 200, VH / 2 + 60, (int)(400.0f * vg_saturate(g_t / 1.5f)), 4, VG_RGB(120, 180, 255));
    vg_fx_noise(0, 0, VW, VH, 0.02f, fnwf_frame_seed());
}

const fnwf_state st_loading = {"loading", loading_enter, loading_update, loading_draw, NULL};
