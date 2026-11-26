/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — the story, told as a chat on the Mafia's server.
 *
 * Messages arrive one by one after a "typing..." pause; ENTER (or a click)
 * skips the wait. Each night has a script; after nights 1 and 2 a short
 * recap is shown instead (args.transition).
 */
#include "../fnwf_ui.h"

#define SIDEBAR 250
#define MAX_MSG 20

enum { WHO_CEDRO = 0, WHO_RENAN = 1, WHO_TITLE = 2 };

typedef struct line {
    int who;
    fnwf_str text;
} line;

#define C(s) {WHO_CEDRO, s}
#define R(s) {WHO_RENAN, s}
#define TITLE {WHO_TITLE, S_COUNT}
#define END {-1, S_COUNT}

static const line g_n1[] = {C(S_N1_M0), C(S_N1_M1), C(S_N1_M2), R(S_N1_M3), C(S_N1_M4), TITLE, C(S_N1_M5), C(S_N1_M6),
                            R(S_N1_M7), C(S_N1_M8), C(S_N1_M9), C(S_N1_M10), R(S_N1_M11), C(S_N1_M12), R(S_N1_M13), END};
static const line g_n2[] = {C(S_N2_M0), R(S_N2_M1), C(S_N2_M2), TITLE, R(S_N2_M3), C(S_N2_M4), C(S_N2_M5), END};
static const line g_n3[] = {C(S_N3_M0), R(S_N3_M1), C(S_N3_M2), TITLE, R(S_N3_M3), C(S_N3_M4), R(S_N3_M5), END};
static const line g_n4[] = {C(S_N4_M0), R(S_N4_M1), C(S_N4_M2), TITLE, R(S_N4_M3), C(S_N4_M4), R(S_N4_M5), END};
static const line g_n5[] = {C(S_N5_M0), R(S_N5_M1), C(S_N5_M2), TITLE, R(S_N5_M3), C(S_N5_M4), R(S_N5_M5), END};
static const line g_n6[] = {C(S_N6_M0), R(S_N6_M1), C(S_N6_M2), C(S_N6_M3), R(S_N6_M4), TITLE, C(S_N6_M5), END};
static const line g_n7[] = {C(S_N7_M0), R(S_N7_M1), C(S_N7_M2), TITLE, C(S_N7_M3), R(S_N7_M4), C(S_N7_M5), END};
static const line g_t2[] = {C(S_T2_M0), C(S_T2_M1), C(S_T2_M2), R(S_T2_M3), C(S_T2_M4), C(S_T2_M5), END};
static const line g_t3[] = {C(S_T3_M0), C(S_T3_M1), C(S_T3_M2), R(S_T3_M3), C(S_T3_M4), END};

static struct {
    const line *script;
    int count;
    int shown;
    float wait;   /* until the next message appears */
    float t;
    float scroll, scroll_target;
    char title[48];
} K;

static const line *script_for(int night, bool transition)
{
    if (transition) return night == 3 ? g_t3 : g_t2;
    switch (night) {
    case 1: return g_n1;
    case 2: return g_n2;
    case 3: return g_n3;
    case 4: return g_n4;
    case 5: return g_n5;
    case 6: return g_n6;
    default: return g_n7;
    }
}

static float typing_time(int i)
{
    if (i >= K.count || K.script[i].who == WHO_TITLE) return 0.5f;
    return 0.5f + 0.012f * (float)vg_strlen(T(K.script[i].text));
}

static void enter(void)
{
    K.script = script_for(FG->args.night, FG->args.transition);
    K.count = 0;
    while (K.script[K.count].who >= 0 && K.count < MAX_MSG) K.count++;
    K.shown = 0;
    K.t = 0.0f;
    K.wait = 0.9f;
    K.scroll = K.scroll_target = 0.0f;
    if (FG->args.night == FNWF_CUSTOM_NIGHT)
        vg_strlcpy(K.title, T(S_CUSTOM_NIGHT), sizeof K.title);
    else
        vg_fmt(K.title, sizeof K.title, "%s %d", T(S_NIGHT), FG->args.night);
    fnwf_loop(SFX_MENU_AMBIENT, CH_MENU, 0.5f, VG_BUS_MUSIC);
}

static void finish(void)
{
    if (FG->args.transition) {
        fnwf_goto(ST_MENU);
        return;
    }
    FG->progress.seen_story = true;
    fnwf_progress_save();
    FG->args.after = ST_NIGHT;
    FG->args.resume = false;
    fnwf_goto(ST_LOADING);
}

static void reveal(void)
{
    if (K.shown >= K.count) return;
    K.shown++;
    if (K.script[K.shown - 1].who != WHO_TITLE) fnwf_sfx_pitch(SFX_TYPE, 0.8f, 0.0f, 0.7f);
    K.wait = typing_time(K.shown);
}

static void update(float dt)
{
    K.t += dt;
    K.scroll += (K.scroll_target - K.scroll) * vg_minf(1.0f, dt * 8.0f);
    if (FG->switching) return;
    if (K.shown < K.count) {
        K.wait -= dt;
        if (K.wait <= 0.0f) reveal();
    }
    if (ui_confirm() || vg_mouse_pressed(VG_MOUSE_LEFT)) {
        if (K.shown < K.count)
            reveal();
        else
            finish();
    }
    if (ui_back()) finish(); /* skip the whole chat */
}

static void draw_message_list(void)
{
    const int cx = SIDEBAR, cw = VW - SIDEBAR, maxw = cw - 130, lh = 28;
    int y = 76 - (int)K.scroll, total;
    int prev = -1;
    for (int i = 0; i < K.shown; i++) {
        const line *l = &K.script[i];
        if (l->who == WHO_TITLE) {
            vg_line(cx + 24, y + 14, VW - 24, y + 14, VG_RGB(74, 78, 86));
            vg_rect_fill(cx + cw / 2 - 90, y + 2, 180, 24, VG_RGB(54, 57, 63));
            vg_text(K.title, cx + cw / 2, y + 14, 16, VG_RGB(242, 100, 100), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
            y += 48;
            prev = -1;
            continue;
        }
        if (l->who != prev) {
            fnwf_look look;
            fnwf_char ch = l->who == WHO_CEDRO ? CHAR_CEDRO : CHAR_RENAN;
            if (prev != -1) y += 12;
            vg_memset(&look, 0, sizeof look);
            look.light = 1.0f;
            look.t = K.t;
            vg_circle_fill(cx + 46, y + 22, 22, l->who == WHO_CEDRO ? VG_RGB(90, 60, 40) : VG_RGB(40, 60, 110));
            vg_clip(cx + 24, y, 44, 44);
            fnwf_draw_head(ch, cx + 22, y + 2, 48, 48, &look);
            vg_clip_reset();
            vg_text(l->who == WHO_CEDRO ? "Cedro" : (fnwf_get_lang() == LANG_PT ? "Cientista" : "Scientist"), cx + 86, y + 2, 18,
                    l->who == WHO_CEDRO ? VG_RGB(214, 170, 120) : VG_RGB(120, 170, 250), 0);
            vg_text(l->who == WHO_CEDRO ? "BOSS" : "SEGURANÇA", cx + 86 + vg_text_width(l->who == WHO_CEDRO ? "Cedro" : "Cientista", 18) + 12,
                    y + 5, 11, VG_RGB(110, 120, 140), 0);
            y += 28;
        }
        vg_text_wrap(T(l->text), cx + 86, y, maxw, 20, lh, VG_RGB(220, 222, 226), 0, true);
        y += lh * vg_text_wrap(T(l->text), 0, 0, maxw, 20, lh, 0, 0, false);
        prev = l->who;
    }
    /* typing indicator */
    if (K.shown < K.count && K.script[K.shown].who != WHO_TITLE) {
        char buf[64];
        int dots = (int)(K.t * 3.0f) % 4;
        vg_fmt_template(buf, sizeof buf, T(S_TYPING), K.script[K.shown].who == WHO_CEDRO ? "Cedro" : "Cientista", 0);
        vg_text(buf, cx + 24, VH - 98, 14, VG_RGB(170, 174, 184), 0);
        for (int d = 0; d < 3; d++) vg_circle_fill(cx + 30 + vg_text_width(buf, 14) + 14 + d * 12, VH - 92, d < dots ? 3 : 2,
                                                   d < dots ? VG_RGB(220, 220, 230) : VG_RGB(90, 94, 104));
    }
    total = y + (int)K.scroll;
    K.scroll_target = (float)VG_MAX(0, total - (VH - 120));
}

static void draw(void)
{
    static const fnwf_str chans[4] = {S_CHAN_GENERAL, S_CHAN_ANNOUNCE, S_CHAN_SECURITY, S_CHAN_CAMERAS};
    vg_clear(VG_RGB(54, 57, 63));
    /* server list + channel sidebar */
    vg_rect_fill(0, 0, 70, VH, VG_RGB(32, 34, 37));
    vg_circle_fill(35, 40, 24, VG_RGB(150, 30, 34));
    vg_text("M", 35, 40, 24, VG_RGB(255, 220, 90), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    vg_circle_fill(35, 100, 24, VG_RGB(54, 57, 63));
    vg_text("+", 35, 100, 24, VG_RGB(60, 180, 90), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    vg_rect_fill(70, 0, SIDEBAR - 70, VH, VG_RGB(47, 49, 54));
    vg_rect_fill(70, 0, SIDEBAR - 70, 52, VG_RGB(40, 43, 48));
    vg_text(T(S_DISCORD_SERVER), 84, 26, 16, VG_RGB(230, 230, 230), VG_ALIGN_MIDDLE);
    for (int i = 0; i < 4; i++) {
        int y = 80 + i * 34;
        bool sel = i == 2;
        if (sel) vg_rect_fill(78, y - 14, SIDEBAR - 86, 28, VG_RGB(64, 67, 74));
        vg_text(T(chans[i]), 92, y, 16, sel ? VG_RGB(240, 240, 240) : VG_RGB(142, 146, 151), VG_ALIGN_MIDDLE);
    }
    /* channel header */
    vg_rect_fill(SIDEBAR, 0, VW - SIDEBAR, 52, VG_RGB(54, 57, 63));
    vg_line(SIDEBAR, 52, VW, 52, VG_RGB(38, 40, 44));
    vg_text(T(S_CHAN_SECURITY), SIDEBAR + 20, 26, 18, VG_RGB(240, 240, 240), VG_ALIGN_MIDDLE);
    vg_clip(SIDEBAR, 53, VW - SIDEBAR, VH - 140);
    draw_message_list();
    vg_clip_reset();
    /* input box */
    vg_rect_fill(SIDEBAR + 18, VH - 74, VW - SIDEBAR - 36, 46, VG_RGB(64, 68, 75));
    vg_text(T(S_CHAT_INPUT), SIDEBAR + 36, VH - 51, 16, VG_RGB(114, 118, 125), VG_ALIGN_MIDDLE);
    if (vg_fmodf(K.t, 1.0f) < 0.6f)
        vg_text(K.shown < K.count ? T(S_STORY_SKIP) : T(S_STORY_START), VW - 40, VH - 51, 14, VG_RGB(160, 165, 175),
                VG_ALIGN_RIGHT | VG_ALIGN_MIDDLE);
    vg_fx_noise(0, 0, VW, VH, 0.012f, fnwf_frame_seed());
}

const fnwf_state st_chat = {"chat", enter, update, draw, NULL};
