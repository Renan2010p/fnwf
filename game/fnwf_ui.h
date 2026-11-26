/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — shared UI: input actions, menu lists, buttons, hints.
 *
 * Every screen is playable with keyboard, mouse, touch or a gamepad. Actions
 * merge the devices; hints show the glyphs of the device used last.
 */
#ifndef FNWF_UI_H
#define FNWF_UI_H

#include "fnwf.h"

/* Menu navigation (keyboard arrows/WASD, d-pad, left stick). */
bool ui_up(void);
bool ui_down(void);
bool ui_left(void);
bool ui_right(void);
bool ui_confirm(void); /* Enter / Space / pad A */
bool ui_back(void);    /* Esc / Backspace / pad B */
bool ui_any(void);     /* any key, click or button */

bool ui_hover(int x, int y, int w, int h);
bool ui_clicked(int x, int y, int w, int h);

/* A vertical list of options driven by keys and the pointer. */
typedef struct fnwf_list {
    int count;
    int sel;
    float glow[24];
    float bar_y;
    bool disabled[24];
} fnwf_list;

void fnwf_list_init(fnwf_list *l, int count, int sel);
/* Returns the index activated this frame, or -1. Rows are row_h apart from y;
 * the hit area of each row is (x, row_y - row_h/2, w, row_h). */
int fnwf_list_update(fnwf_list *l, int x, int y, int w, int row_h, float dt);
/* Draws the selection bar (call before drawing the labels). */
void fnwf_list_draw_bar(const fnwf_list *l, int x, int w, int row_h, vg_color c);
/* Label colour for row i (bright when selected, dim when disabled). */
vg_color fnwf_list_color(const fnwf_list *l, int i);

/* Bottom hint bar. */
typedef enum fnwf_hint_btn {
    HB_NONE = 0,
    HB_A,
    HB_B,
    HB_X,
    HB_Y,
    HB_LB,
    HB_RB,
    HB_START,
    HB_DPAD,
    HB_STICK
} fnwf_hint_btn;

typedef struct fnwf_hint {
    const char *key;   /* keyboard label, e.g. "ENTER" */
    fnwf_hint_btn pad;
    fnwf_str label;
} fnwf_hint;

void fnwf_hints(const fnwf_hint *h, int n, int y);
void fnwf_draw_pad_button(fnwf_hint_btn b, int cx, int cy, int r);
void fnwf_draw_keycap(const char *label, int x, int cy, int h);

/* Text helpers. */
void fnwf_text_vhs(const char *s, int x, int y, int size, vg_color c, int align, float t);
void fnwf_text_shadow(const char *s, int x, int y, int size, vg_color c, int align);
void fnwf_panel(int x, int y, int w, int h, vg_color fill, vg_color border);
/* A big clickable button; returns true when activated (click). */
bool fnwf_button(int x, int y, int w, int h, const char *label, bool focused, vg_color accent);
/* "< value >" option widget; returns -1/+1 when the arrows are clicked. */
int fnwf_arrows(int x, int y, int w, int h, const char *value, bool focused, vg_color accent);

/* Tick / select sounds. */
void ui_sound_move(void);
void ui_sound_ok(void);

#endif
