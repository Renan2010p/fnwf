/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — 6 AM, paycheck, newspaper and game over.
 */
#include "../fnwf_ui.h"

static float g_t;

/* ── 6 AM ───────────────────────────────────────────────────────────── */

static bool g_chimed;

static void sixam_enter(void)
{
    g_t = 0.0f;
    g_chimed = false;
}

static void sixam_next(void)
{
    int n = FG->args.night;
    if (FG->args.mode == MODE_STORY && (n == 5 || n == 6)) {
        fnwf_goto(ST_PAYCHECK);
    } else if (FG->args.mode == MODE_STORY && (n == 1 || n == 2)) {
        FG->args.transition = true;
        FG->args.night = n + 1;
        fnwf_goto(ST_CHAT);
    } else {
        fnwf_goto(ST_MENU);
    }
}

static void sixam_update(float dt)
{
    g_t += dt;
    if (!g_chimed && g_t > 1.8f) {
        g_chimed = true;
        fnwf_sfx(SFX_CHIME, 1.0f, 0.0f);
    }
    if (FG->switching) return;
    if ((g_t > 2.5f && ui_any()) || g_t > 9.0f) sixam_next();
}

static void sixam_draw(void)
{
    float roll = vg_ease_out_cubic(vg_saturate((g_t - 1.4f) / 0.8f));
    int cx = VW / 2 - 70, cy = VH / 2;
    char buf[64];
    vg_clear(VG_BLACK);
    vg_clip(cx - 80, cy - 80, 160, 160);
    vg_text("5", cx, cy - (int)(150.0f * roll), 140, VG_WHITE, VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    vg_text("6", cx, cy + 150 - (int)(150.0f * roll), 140, VG_WHITE, VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    vg_clip_reset();
    vg_text(T(S_AM), cx + 140, cy + 10, 70, VG_WHITE, VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    if (g_t > 2.0f) {
        /* confetti */
        for (int i = 0; i < 90; i++) {
            uint32_t h = vg_hash32((uint32_t)i * 977u);
            float x = (float)(h % (uint32_t)VW) + vg_sinf(g_t * 2.0f + (float)i) * 20.0f;
            float y = vg_fmodf((float)((h >> 10) % 720u) + (g_t - 2.0f) * (80.0f + (float)(h % 90u)), (float)VH + 20.0f) - 20.0f;
            static const vg_color cols[5] = {VG_RGB(255, 80, 80), VG_RGB(80, 200, 255), VG_RGB(255, 220, 60), VG_RGB(120, 255, 140),
                                             VG_RGB(255, 120, 220)};
            vg_rect_fill((int)x, (int)y, 6, 10, vg_fade(cols[i % 5], (int)(255.0f * vg_saturate((g_t - 2.0f) * 2.0f))));
        }
        if (FG->args.mode == MODE_CUSTOM) {
            vg_strlcpy(buf, T(S_CUSTOM_NIGHT), sizeof buf);
        } else {
            char n[32];
            vg_fmt(n, sizeof n, "%s %d", T(S_NIGHT_UP), FG->args.night);
            vg_fmt_template(buf, sizeof buf, T(S_NIGHT_COMPLETE), n, 0);
        }
        vg_text(buf, VW / 2, cy + 140, 28, VG_RGBA(220, 220, 220, (int)(255.0f * vg_saturate(g_t - 2.0f))), VG_ALIGN_CENTER);
    }
    if (g_t > 3.0f && vg_fmodf(g_t, 1.0f) < 0.6f) vg_text(T(S_PRESS_ANY), VW / 2, VH - 50, 16, VG_RGB(120, 120, 130), VG_ALIGN_CENTER);
}

const fnwf_state st_sixam = {"six_am", sixam_enter, sixam_update, sixam_draw, NULL};

/* ── Paycheck ───────────────────────────────────────────────────────── */

static void pay_enter(void) { g_t = 0.0f; }

static void pay_update(float dt)
{
    g_t += dt;
    if (FG->switching) return;
    if (g_t > 1.2f && ui_any()) {
        if (FG->args.night == 5) {
            FG->args.won = true;
            fnwf_goto(ST_NEWSPAPER);
        } else {
            fnwf_goto(ST_MENU);
        }
    }
}

static void pay_draw(void)
{
    float in = vg_ease_out_cubic(vg_saturate(g_t * 1.5f));
    int w = 900, h = 380;
    int x = VW / 2 - w / 2, y = VH / 2 - h / 2 - 30 + (int)((1.0f - in) * 300.0f);
    bool ot = FG->args.night == 6;
    vg_clear(VG_RGB(10, 10, 12));
    vg_rect_fill(x + 10, y + 12, w, h, VG_RGBA(0, 0, 0, 140));
    vg_gradient_v(x, y, w, h, VG_RGB(226, 236, 222), VG_RGB(204, 218, 200));
    for (int i = 0; i < 40; i++) vg_line(x, y + i * 10, x + w, y + i * 10 - 20, VG_RGBA(150, 190, 150, 40));
    vg_rect_frame(x + 10, y + 10, w - 20, h - 20, 2, VG_RGB(90, 130, 90));
    vg_text(T(S_COMPANY), x + 30, y + 30, 18, VG_RGB(40, 60, 40), 0);
    vg_text(T(ot ? S_PAY_OVERTIME : S_PAY_SERVICES), x + 30, y + 62, 14, VG_RGB(70, 90, 70), 0);
    vg_rect_fill(x + w - 260, y + 30, 230, 44, VG_RGB(250, 250, 244));
    vg_rect_line(x + w - 260, y + 30, 230, 44, VG_RGB(90, 110, 90));
    vg_text(T(ot ? S_PAY_AMOUNT_OT : S_PAY_AMOUNT), x + w - 145, y + 52, 24, VG_BLACK, VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    vg_text(T(S_PAY_TO), x + 30, y + 130, 16, VG_RGB(70, 90, 70), 0);
    vg_text("Renan Lucas", x + 60, y + 160, 40, VG_RGB(20, 30, 60), 0);
    vg_line(x + 50, y + 212, x + 560, y + 212, VG_RGB(90, 110, 90));
    vg_text(T(S_PAY_DATE), x + 30, y + 250, 16, VG_RGB(70, 90, 70), 0);
    vg_text("06/06", x + 110, y + 250, 16, VG_RGB(20, 30, 60), 0);
    vg_text(T(S_PAY_SIGNED), x + w - 330, y + 270, 14, VG_RGB(70, 90, 70), 0);
    vg_text_rot("Cedro", x + w - 170, y + 300, 36, -6.0f * VG_DEG2RAD, VG_RGB(30, 30, 110), VG_ALIGN_CENTER);
    vg_line(x + w - 330, y + 320, x + w - 40, y + 320, VG_RGB(90, 110, 90));
    vg_text("(Big Boss)", x + w - 185, y + 336, 13, VG_RGB(70, 90, 70), VG_ALIGN_CENTER);
    vg_circle_line(x + 120, y + h - 70, 40, VG_RGBA(170, 30, 30, 160));
    vg_text("PAGO", x + 120, y + h - 70, 18, VG_RGBA(170, 30, 30, 180), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    if (!ot) vg_text(T(S_PAY_CONGRATS), VW / 2, y + h + 60, 24, VG_RGB(255, 220, 100), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    if (g_t > 1.2f && vg_fmodf(g_t, 1.0f) < 0.6f) vg_text(T(S_PRESS_ANY), VW / 2, VH - 40, 16, VG_RGB(120, 120, 130), VG_ALIGN_CENTER);
}

const fnwf_state st_paycheck = {"paycheck", pay_enter, pay_update, pay_draw, NULL};

/* ── Newspaper ──────────────────────────────────────────────────────── */

static void news_enter(void) { g_t = 0.0f; }

static void news_update(float dt)
{
    g_t += dt;
    if (FG->switching) return;
    if (g_t > 1.5f && ui_any()) fnwf_goto(ST_MENU);
}

static void news_draw(void)
{
    float in = vg_ease_out_cubic(vg_saturate(g_t * 1.2f));
    int w = (int)(760.0f * (0.6f + 0.4f * in)), h = (int)(640.0f * (0.6f + 0.4f * in));
    int x = VW / 2 - w / 2, y = VH / 2 - h / 2;
    bool won = FG->args.won;
    fnwf_look look;
    char body[512];
    vg_clear(VG_RGB(8, 8, 10));
    vg_rect_fill(x + 12, y + 14, w, h, VG_RGBA(0, 0, 0, 150));
    vg_rect_fill(x, y, w, h, VG_RGB(222, 214, 192));
    for (int i = 0; i < 30; i++) {
        uint32_t k = vg_hash32((uint32_t)i);
        vg_rect_fill(x + (int)(k % (uint32_t)w), y + (int)((k >> 12) % (uint32_t)h), 3, 3, VG_RGBA(120, 100, 70, 60));
    }
    vg_text(T(S_NEWS_NAME), VW / 2, y + h * 6 / 100, h / 20, VG_RGB(30, 26, 22), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    vg_rect_fill(x + 30, y + h * 11 / 100, w - 60, 3, VG_RGB(30, 26, 22));
    vg_text(T(won ? S_NEWS_WIN_H1 : S_NEWS_LOSS_H1), VW / 2, y + h * 19 / 100, h / 14, VG_RGB(20, 18, 16), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    vg_text(T(won ? S_NEWS_WIN_H2 : S_NEWS_LOSS_H2), VW / 2, y + h * 28 / 100, h / (won ? 24 : 12),
            won ? VG_RGB(40, 36, 30) : VG_RGB(150, 20, 20), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    /* the photo */
    {
        int pw = w * 36 / 100, ph = h * 36 / 100, px = x + 40, py = y + h * 36 / 100;
        vg_memset(&look, 0, sizeof look);
        look.light = 0.8f;
        look.t = 3.0f;
        vg_fx_grade_begin(1.0f);
        vg_rect_fill(px, py, pw, ph, VG_RGB(60, 58, 54));
        vg_clip(px, py, pw, ph);
        fnwf_draw_head(won ? CHAR_RENAN : (FG->args.killer >= 0 && FG->args.killer < 4 ? (fnwf_char)FG->args.killer : CHAR_CEDRO), px,
                       py + ph / 10, pw, ph, &look);
        vg_fx_grade(px, py, pw, ph, 1.0f, VG_RGB(240, 226, 200), 1.2f);
        vg_clip_reset();
        vg_rect_line(px, py, pw, ph, VG_RGB(30, 26, 22));
        if (won) {
            vg_fmt(body, sizeof body, "%s", T(S_NEWS_WIN_BODY));
        } else {
            char n[32];
            vg_fmt(n, sizeof n, "%s %d", T(S_NIGHT), FG->args.night == FNWF_CUSTOM_NIGHT ? 7 : FG->args.night);
            vg_fmt_template(body, sizeof body, T(S_NEWS_LOSS_BODY), n, 0);
        }
        vg_text_wrap(body, px + pw + 26, py, w - pw - 106, VG_MAX(10, h / 40), VG_MAX(14, h / 28), VG_RGB(40, 36, 30), 0, true);
    }
    if (g_t > 1.5f && vg_fmodf(g_t, 1.0f) < 0.6f) vg_text(T(S_PRESS_ANY), VW / 2, VH - 30, 16, VG_RGB(120, 120, 130), VG_ALIGN_CENTER);
}

const fnwf_state st_newspaper = {"newspaper", news_enter, news_update, news_draw, NULL};

/* ── Game over ──────────────────────────────────────────────────────── */

static void over_enter(void)
{
    g_t = 0.0f;
    fnwf_loop(SFX_STATIC, CH_STATIC, 0.7f, VG_BUS_SFX);
}

static void over_leave(void) { fnwf_loop_stop(CH_STATIC); }

static void over_update(float dt)
{
    g_t += dt;
    if (FG->switching) return;
    if ((g_t > 2.0f && ui_any()) || g_t > 8.0f) {
        if (FG->args.mode == MODE_ARCADE) {
            fnwf_goto(ST_MENU);
        } else {
            FG->args.won = false;
            fnwf_goto(ST_NEWSPAPER);
        }
    }
}

static void over_draw(void)
{
    float fade = vg_saturate(1.0f - g_t / 3.0f);
    vg_clear(VG_RGB(6, 6, 8));
    if (FG->args.killer >= 0 && FG->args.killer < 4 && g_t < 3.0f) {
        fnwf_look look;
        vg_memset(&look, 0, sizeof look);
        look.t = g_t;
        look.eyes_only = true;
        fnwf_draw_head((fnwf_char)FG->args.killer, VW / 2 - 300, VH / 2 - 300, 600, 600, &look);
    }
    vg_fx_noise(0, 0, VW, VH, 0.35f + 0.4f * fade, fnwf_frame_seed());
    vg_fx_scanlines(0, 0, VW, VH, 60);
    if (FG->args.mode == MODE_ARCADE) {
        char buf[64];
        int s = (int)FG->args.score, b = (int)FG->progress.arcade_best;
        fnwf_text_shadow(T(S_ARCADE_OVER), VW / 2, VH / 2 - 90, 30, VG_RGB(220, 220, 220), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
        vg_fmt(buf, sizeof buf, "%d:%02d", s / 60, s % 60);
        fnwf_text_shadow(buf, VW / 2, VH / 2, 90, VG_WHITE, VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
        vg_fmt(buf, sizeof buf, "%s %d:%02d", T(S_ARCADE_BEST), b / 60, b % 60);
        fnwf_text_shadow(buf, VW / 2, VH / 2 + 90, 24, VG_RGB(255, 210, 80), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    } else {
        fnwf_text_shadow(T(S_GAME_OVER), VW / 2, VH / 2, 80, VG_RGB(230, 230, 230), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    }
}

const fnwf_state st_gameover = {"gameover", over_enter, over_update, over_draw, over_leave};
