/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — Extras: the cast, credits, modifiers and achievements.
 */
#include "../fnwf_ui.h"

enum { TAB_CAST, TAB_CREDITS, TAB_CHEATS, TAB_ACH, TAB_COUNT };

static const fnwf_str g_tabs[TAB_COUNT] = {S_TAB_CAST, S_TAB_CREDITS, S_TAB_CHEATS, S_TAB_ACHIEVEMENTS};
static const fnwf_str g_desc[CHAR_COUNT] = {S_CEDRO_DESC, S_ESER_DESC, S_ALICE_DESC, S_SONK_DESC, S_RENAN_DESC};

static struct {
    int tab;
    int who;
    int cheat_sel;
    float t;
} X;

static void enter(void)
{
    X.tab = VG_CLAMP(FG->args.tab, 0, TAB_COUNT - 1);
    X.who = 0;
    X.cheat_sel = 0;
    X.t = 0.0f;
}

static void leave(void) { fnwf_progress_save(); }

static void toggle_cheat(int i)
{
    if (i == 0)
        FG->progress.cheat_power = !FG->progress.cheat_power;
    else
        FG->progress.cheat_fast = !FG->progress.cheat_fast;
    ui_sound_ok();
}

static void update(float dt)
{
    X.t += dt;
    if (FG->switching) return;
    if (ui_back()) {
        fnwf_goto(ST_MENU);
        return;
    }
    if (vg_key_pressed(VG_KEY_Q) || vg_pad_pressed(VG_PAD_LB)) {
        X.tab = (X.tab + TAB_COUNT - 1) % TAB_COUNT;
        ui_sound_move();
    }
    if (vg_key_pressed(VG_KEY_E) || vg_key_pressed(VG_KEY_TAB) || vg_pad_pressed(VG_PAD_RB)) {
        X.tab = (X.tab + 1) % TAB_COUNT;
        ui_sound_move();
    }
    for (int i = 0; i < TAB_COUNT; i++) {
        if (ui_clicked(60 + i * 290, 110, 270, 46)) {
            X.tab = i;
            ui_sound_move();
        }
    }
    switch (X.tab) {
    case TAB_CAST:
        if (ui_left()) {
            X.who = (X.who + CHAR_COUNT - 1) % CHAR_COUNT;
            ui_sound_move();
        }
        if (ui_right()) {
            X.who = (X.who + 1) % CHAR_COUNT;
            ui_sound_move();
        }
        break;
    case TAB_CHEATS:
        if (ui_up() || ui_down()) {
            X.cheat_sel ^= 1;
            ui_sound_move();
        }
        if (ui_confirm() || ui_left() || ui_right()) toggle_cheat(X.cheat_sel);
        for (int i = 0; i < 2; i++)
            if (ui_clicked(VW / 2 - 300, 260 + i * 80, 600, 60)) {
                X.cheat_sel = i;
                toggle_cheat(i);
            }
        break;
    default: break;
    }
}

static void draw_cast(void)
{
    fnwf_look look;
    int who = X.who;
    vg_memset(&look, 0, sizeof look);
    look.t = X.t;
    look.light = 0.95f;
    vg_glow(360, 420, 300, 260, vg_fade(fnwf_char_color((fnwf_char)who), 60), true);
    fnwf_draw_char((fnwf_char)who, POSE_STAND, 360, 680, 480, &look);
    vg_text(fnwf_char_name((fnwf_char)who), 660, 250, 64, fnwf_char_color((fnwf_char)who), 0);
    vg_text_wrap(T(g_desc[who]), 664, 350, 540, 24, 36, VG_RGB(210, 212, 220), 0, true);
    vg_text("◀", 90, 420, 40, VG_RGB(150, 150, 160), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    vg_text("▶", 630, 420, 40, VG_RGB(150, 150, 160), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    if (ui_clicked(60, 380, 60, 80)) X.who = (X.who + CHAR_COUNT - 1) % CHAR_COUNT;
    if (ui_clicked(600, 380, 60, 80)) X.who = (X.who + 1) % CHAR_COUNT;
}

static void draw_credits(void)
{
    vg_text(T(S_CREATED_BY), VW / 2, 230, 22, VG_RGB(160, 160, 170), VG_ALIGN_CENTER);
    fnwf_text_vhs("Renan Lucas Vieira Hilário", VW / 2, 300, 44, VG_RGB(120, 200, 255), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE, X.t);
    vg_text(T(S_ENGINE_BY), VW / 2, 390, 20, VG_RGB(200, 200, 210), VG_ALIGN_CENTER);
    vg_text(T(S_ALL_ORIGINAL), VW / 2, 430, 20, VG_RGB(200, 200, 210), VG_ALIGN_CENTER);
    vg_text(T(S_LICENSE), VW / 2, 470, 20, VG_RGB(200, 200, 210), VG_ALIGN_CENTER);
    for (int i = 0; i < 4; i++) {
        fnwf_look look;
        vg_memset(&look, 0, sizeof look);
        look.t = X.t + (float)i;
        look.light = 0.9f;
        fnwf_draw_char((fnwf_char)i, POSE_STAND, 340 + i * 200, VH - 50, 150, &look);
    }
}

static void draw_cheats(void)
{
    const bool vals[2] = {FG->progress.cheat_power, FG->progress.cheat_fast};
    const fnwf_str names[2] = {S_CHEAT_POWER, S_CHEAT_FAST};
    for (int i = 0; i < 2; i++) {
        int y = 260 + i * 80;
        bool f = X.cheat_sel == i;
        fnwf_panel(VW / 2 - 300, y, 600, 60, f ? VG_RGBA(40, 60, 90, 230) : VG_RGBA(20, 22, 30, 230), f ? VG_RGB(100, 180, 255) : VG_RGB(60, 64, 76));
        vg_text(T(names[i]), VW / 2 - 270, y + 30, 22, VG_WHITE, VG_ALIGN_MIDDLE);
        vg_text(vals[i] ? T(S_ON) : T(S_OFF), VW / 2 + 270, y + 30, 22, vals[i] ? VG_RGB(90, 230, 120) : VG_RGB(200, 90, 90),
                VG_ALIGN_RIGHT | VG_ALIGN_MIDDLE);
    }
    vg_text(T(S_CHEAT_NOTE), VW / 2, 450, 18, VG_RGB(150, 150, 160), VG_ALIGN_CENTER);
}

static void draw_achievements(void)
{
    for (int i = 0; i < ACH_COUNT; i++) {
        int col = i % 2, row = i / 2;
        int x = 80 + col * 570, y = 190 + row * 110;
        bool has = fnwf_has((fnwf_ach)i);
        fnwf_panel(x, y, 540, 92, has ? VG_RGBA(40, 36, 20, 230) : VG_RGBA(18, 18, 22, 230), has ? VG_RGB(255, 210, 80) : VG_RGB(50, 50, 60));
        vg_text(has ? "★" : "☆", x + 44, y + 46, 40, has ? VG_RGB(255, 210, 80) : VG_RGB(70, 70, 80), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
        vg_text(T(fnwf_ach_title((fnwf_ach)i)), x + 86, y + 30, 22, has ? VG_WHITE : VG_RGB(120, 120, 130), VG_ALIGN_MIDDLE);
        vg_text(has ? T(fnwf_ach_desc((fnwf_ach)i)) : T(S_LOCKED), x + 86, y + 62, 16, has ? VG_RGB(200, 200, 210) : VG_RGB(90, 90, 100),
                VG_ALIGN_MIDDLE);
    }
}

static void draw(void)
{
    vg_clear(VG_RGB(8, 8, 12));
    fnwf_text_vhs(T(S_EXTRAS), VW / 2, 56, 44, VG_WHITE, VG_ALIGN_CENTER | VG_ALIGN_MIDDLE, X.t);
    for (int i = 0; i < TAB_COUNT; i++) {
        bool sel = i == X.tab;
        vg_rect_fill(60 + i * 290, 110, 270, 46, sel ? VG_RGB(40, 70, 120) : VG_RGB(20, 22, 30));
        vg_rect_line(60 + i * 290, 110, 270, 46, sel ? VG_RGB(100, 180, 255) : VG_RGB(50, 54, 64));
        vg_text(T(g_tabs[i]), 195 + i * 290, 133, 18, sel ? VG_WHITE : VG_RGB(150, 150, 160), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    }
    switch (X.tab) {
    case TAB_CAST: draw_cast(); break;
    case TAB_CREDITS: draw_credits(); break;
    case TAB_CHEATS: draw_cheats(); break;
    default: draw_achievements(); break;
    }
    {
        fnwf_hint h[3];
        h[0].key = "Q/E";
        h[0].pad = HB_LB;
        h[0].label = S_HINT_TAB;
        h[1].key = "←→";
        h[1].pad = HB_DPAD;
        h[1].label = S_HINT_CHANGE;
        h[2].key = "ESC";
        h[2].pad = HB_B;
        h[2].label = S_HINT_BACK;
        fnwf_hints(h, 3, VH - 26);
    }
}

const fnwf_state st_extras = {"extras", enter, update, draw, leave};
