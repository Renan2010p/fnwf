/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — Custom Night setup.
 *
 * Four cards (Cedro, Eser, Alice, Sonk) with AI 0..20, presets, and the
 * secret: type 2025 (or press X X Y Y on a gamepad) to raise the cap to 40
 * and unlock the "Don't call me a dictator" preset.
 */
#include "../fnwf_ui.h"

typedef struct preset {
    fnwf_str name;
    int ai[FNWF_BOTS];
} preset;

static const preset g_presets[] = {
    {S_PRESET_CUSTOM, {0, 0, 0, 0}},     {S_PRESET_1, {5, 5, 20, 8}},      {S_PRESET_2, {10, 20, 10, 10}},
    {S_PRESET_3, {20, 20, 20, 20}},      {S_PRESET_SECRET, {40, 40, 40, 40}},
};

static struct {
    int card;   /* 0..3 cards, 4 = preset row, 5 = ready */
    int preset;
    int code[4];
    int code_len;
    int pad_seq[4];
    int pad_len;
    float t;
    float unlocked_flash;
} C;

static int cap(void) { return FG->progress.secret_unlocked ? 40 : 20; }
static int preset_count(void) { return FG->progress.secret_unlocked ? 5 : 4; }

static void apply_preset(int i)
{
    C.preset = i;
    if (i > 0)
        for (int k = 0; k < FNWF_BOTS; k++) FG->progress.custom_ai[k] = g_presets[i].ai[k];
}

static void unlock_secret(void)
{
    if (!FG->progress.secret_unlocked) {
        FG->progress.secret_unlocked = true;
        fnwf_progress_save();
    }
    fnwf_unlock(ACH_CODE);
    apply_preset(4);
    C.unlocked_flash = 2.0f;
    fnwf_sfx(SFX_STINGER, 0.7f, 0.0f);
}

static void enter(void)
{
    vg_memset(&C, 0, sizeof C);
    C.card = 5;
    for (int k = 0; k < FNWF_BOTS; k++) FG->progress.custom_ai[k] = VG_CLAMP(FG->progress.custom_ai[k], 0, cap());
}

static void adjust(int card, int d)
{
    int *v = &FG->progress.custom_ai[card];
    *v = VG_CLAMP(*v + d, 0, cap());
    C.preset = 0;
    ui_sound_move();
}

static void start(void)
{
    fnwf_progress_save();
    FG->args.night = FNWF_CUSTOM_NIGHT;
    FG->args.mode = MODE_CUSTOM;
    FG->args.resume = false;
    FG->args.transition = false;
    ui_sound_ok();
    fnwf_goto(ST_CHAT);
}

static void track_code(void)
{
    int d = vg_digit_pressed();
    static const int want[4] = {2, 0, 2, 5};
    if (d >= 0) {
        if (C.code_len == 4) {
            for (int i = 0; i < 3; i++) C.code[i] = C.code[i + 1];
            C.code_len = 3;
        }
        C.code[C.code_len++] = d;
        if (C.code_len == 4 && C.code[0] == want[0] && C.code[1] == want[1] && C.code[2] == want[2] && C.code[3] == want[3])
            unlock_secret();
    }
    /* gamepad: X X Y Y */
    {
        int b = vg_pad_pressed(VG_PAD_X) ? 1 : (vg_pad_pressed(VG_PAD_Y) ? 2 : 0);
        static const int seq[4] = {1, 1, 2, 2};
        if (b) {
            if (C.pad_len == 4) {
                for (int i = 0; i < 3; i++) C.pad_seq[i] = C.pad_seq[i + 1];
                C.pad_len = 3;
            }
            C.pad_seq[C.pad_len++] = b;
            if (C.pad_len == 4 && C.pad_seq[0] == seq[0] && C.pad_seq[1] == seq[1] && C.pad_seq[2] == seq[2] && C.pad_seq[3] == seq[3])
                unlock_secret();
        }
    }
}

static vg_rect card_rect(int i) { return vg_rect_make(96 + i * 280, 130, 248, 360); }

static void update(float dt)
{
    C.t += dt;
    C.unlocked_flash = vg_maxf(0.0f, C.unlocked_flash - dt);
    if (FG->switching) return;
    track_code();
    if (ui_back()) {
        fnwf_progress_save();
        fnwf_goto(ST_MENU);
        return;
    }
    /* keyboard / pad focus */
    if (C.card < 4) {
        if (ui_left()) C.card = (C.card + 3) % 4;
        if (ui_right()) C.card = (C.card + 1) % 4;
        if (vg_key_pressed(VG_KEY_UP) || vg_key_pressed(VG_KEY_W) || vg_pad_pressed(VG_PAD_UP)) adjust(C.card, 1);
        if (vg_key_pressed(VG_KEY_DOWN) || vg_key_pressed(VG_KEY_S) || vg_pad_pressed(VG_PAD_DOWN)) {
            if (FG->progress.custom_ai[C.card] == 0)
                C.card = 4;
            else
                adjust(C.card, -1);
        }
        if (vg_key_pressed(VG_KEY_ENTER) || vg_pad_pressed(VG_PAD_A)) C.card = 5;
    } else if (C.card == 4) {
        if (ui_left()) apply_preset((C.preset + preset_count() - 1) % preset_count());
        if (ui_right()) apply_preset((C.preset + 1) % preset_count());
        if (ui_up()) C.card = 0;
        if (ui_down()) C.card = 5;
    } else {
        if (ui_up()) C.card = 4;
        if (ui_left() || ui_right()) C.card = 0;
        if (ui_confirm()) start();
    }
    /* pointer */
    for (int i = 0; i < 4; i++) {
        vg_rect r = card_rect(i);
        if (ui_clicked(r.x, r.y + r.h - 70, r.w / 2, 70)) adjust(i, -1);
        if (ui_clicked(r.x + r.w / 2, r.y + r.h - 70, r.w / 2, 70)) adjust(i, 1);
        if (vg_pointer_moved() && ui_hover(r.x, r.y, r.w, r.h)) C.card = i;
    }
    if (vg_mouse_wheel() && C.card < 4) adjust(C.card, vg_mouse_wheel());
}

static void draw(void)
{
    char buf[64];
    vg_clear(VG_RGB(8, 6, 10));
    vg_glow(VW / 2, 300, 700, 300, VG_RGBA(120, 30, 40, 40), true);
    fnwf_text_vhs(T(S_CUSTOM_NIGHT), VW / 2, 66, 48, VG_WHITE, VG_ALIGN_CENTER | VG_ALIGN_MIDDLE, C.t);
    for (int i = 0; i < 4; i++) {
        vg_rect r = card_rect(i);
        bool focus = C.card == i;
        int v = FG->progress.custom_ai[i];
        vg_color acc = fnwf_char_color((fnwf_char)i);
        fnwf_draw_portrait((fnwf_char)i, r.x, r.y, r.w, r.h - 80, C.t + (float)i, v > 0);
        vg_rect_fill(r.x, r.y + r.h - 80, r.w, 80, VG_RGB(18, 16, 22));
        vg_rect_frame(r.x - 2, r.y - 2, r.w + 4, r.h + 4, focus ? 3 : 1, focus ? acc : VG_RGB(60, 60, 70));
        vg_text(fnwf_char_name((fnwf_char)i), r.x + 14, r.y + 16, 22, VG_WHITE, 0);
        vg_fmt(buf, sizeof buf, "%d", v);
        vg_text(buf, r.x + r.w / 2, r.y + r.h - 40, 40, v > 20 ? VG_RGB(255, 80, 80) : VG_WHITE, VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
        vg_text("◀", r.x + 30, r.y + r.h - 40, 22, focus ? acc : VG_RGB(100, 100, 110), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
        vg_text("▶", r.x + r.w - 30, r.y + r.h - 40, 22, focus ? acc : VG_RGB(100, 100, 110), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    }
    /* presets */
    {
        int d;
        vg_text(T(S_PRESET), VW / 2, 528, 16, VG_RGB(150, 150, 165), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
        d = fnwf_arrows(VW / 2 - 260, 546, 520, 44, T(g_presets[C.preset].name), C.card == 4, VG_RGB(255, 200, 80));
        if (d) {
            C.card = 4;
            apply_preset((C.preset + preset_count() + d) % preset_count());
        }
    }
    if (fnwf_button(VW / 2 - 130, 606, 260, 54, T(S_READY), C.card == 5, VG_RGB(90, 220, 120))) start();
    if (C.unlocked_flash > 0.0f)
        vg_text(T(S_CODE_UNLOCKED), VW / 2, 110, 26, VG_RGBA(255, 70, 70, (int)(255.0f * vg_saturate(C.unlocked_flash))),
                VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    vg_text(T(S_CUSTOM_HELP), VW / 2, VH - 26, 15, VG_RGB(120, 124, 140), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    vg_fx_noise(0, 0, VW, VH, 0.02f, fnwf_frame_seed());
}

const fnwf_state st_custom = {"custom", enter, update, draw, NULL};
