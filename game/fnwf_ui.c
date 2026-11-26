/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — shared UI.
 */
#include "fnwf_ui.h"

bool ui_up(void) { return vg_key_pressed(VG_KEY_UP) || vg_key_pressed(VG_KEY_W) || vg_pad_pressed(VG_PAD_UP); }
bool ui_down(void) { return vg_key_pressed(VG_KEY_DOWN) || vg_key_pressed(VG_KEY_S) || vg_pad_pressed(VG_PAD_DOWN); }
bool ui_left(void) { return vg_key_pressed(VG_KEY_LEFT) || vg_key_pressed(VG_KEY_A) || vg_pad_pressed(VG_PAD_LEFT); }
bool ui_right(void) { return vg_key_pressed(VG_KEY_RIGHT) || vg_key_pressed(VG_KEY_D) || vg_pad_pressed(VG_PAD_RIGHT); }

bool ui_confirm(void)
{
    return vg_key_pressed(VG_KEY_ENTER) || vg_key_pressed(VG_KEY_SPACE) || vg_pad_pressed(VG_PAD_A) ||
           vg_pad_pressed(VG_PAD_START);
}

bool ui_back(void) { return vg_key_pressed(VG_KEY_ESCAPE) || vg_key_pressed(VG_KEY_BACKSPACE) || vg_pad_pressed(VG_PAD_B); }

bool ui_any(void)
{
    if (vg_mouse_pressed(VG_MOUSE_LEFT)) return true;
    for (int k = 1; k < VG_KEY_COUNT; k++)
        if (vg_key_pressed((vg_key)k)) return true;
    for (int b = 0; b < VG_PAD_BUTTON_COUNT; b++)
        if (vg_pad_pressed((vg_pad_button)b)) return true;
    return false;
}

bool ui_hover(int x, int y, int w, int h)
{
    int px = vg_pointer_x(), py = vg_pointer_y();
    return px >= x && px < x + w && py >= y && py < y + h;
}

bool ui_clicked(int x, int y, int w, int h) { return vg_mouse_pressed(VG_MOUSE_LEFT) && ui_hover(x, y, w, h); }

void ui_sound_move(void) { fnwf_sfx(SFX_UI_MOVE, 0.7f, 0.0f); }
void ui_sound_ok(void) { fnwf_sfx(SFX_UI_OK, 0.8f, 0.0f); }

/* ── List ───────────────────────────────────────────────────────────── */

void fnwf_list_init(fnwf_list *l, int count, int sel)
{
    vg_memset(l, 0, sizeof *l);
    l->count = VG_MIN(count, 24);
    l->sel = VG_CLAMP(sel, 0, l->count > 0 ? l->count - 1 : 0);
    l->bar_y = -1.0f;
}

static void step(fnwf_list *l, int dir)
{
    for (int tries = 0; tries < l->count; tries++) {
        l->sel = (l->sel + dir + l->count) % l->count;
        if (!l->disabled[l->sel]) break;
    }
    ui_sound_move();
}

int fnwf_list_update(fnwf_list *l, int x, int y, int w, int row_h, float dt)
{
    int activated = -1;
    if (l->count <= 0) return -1;
    if (ui_up()) step(l, -1);
    if (ui_down()) step(l, 1);
    for (int i = 0; i < l->count; i++) {
        int ry = y + i * row_h - row_h / 2;
        if (l->disabled[i]) continue;
        if (vg_pointer_moved() && ui_hover(x, ry, w, row_h) && l->sel != i) {
            l->sel = i;
            ui_sound_move();
        }
        if (ui_clicked(x, ry, w, row_h)) {
            l->sel = i;
            activated = i;
        }
    }
    if (activated < 0 && ui_confirm() && !l->disabled[l->sel]) activated = l->sel;
    for (int i = 0; i < l->count; i++) l->glow[i] = vg_approachf(l->glow[i], i == l->sel ? 1.0f : 0.0f, dt * 6.0f);
    {
        float target = (float)(y + l->sel * row_h);
        if (l->bar_y < 0.0f) l->bar_y = target;
        l->bar_y += (target - l->bar_y) * vg_minf(1.0f, dt * 14.0f);
    }
    if (activated >= 0) ui_sound_ok();
    return activated;
}

void fnwf_list_draw_bar(const fnwf_list *l, int x, int w, int row_h, vg_color c)
{
    int y = (int)l->bar_y - row_h / 2 + 4;
    vg_gradient_h(x, y, w, row_h - 8, vg_fade(c, 70), vg_fade(c, 0));
    vg_rect_fill(x - 12, y, 5, row_h - 8, c);
}

vg_color fnwf_list_color(const fnwf_list *l, int i)
{
    if (l->disabled[i]) return VG_RGB(70, 72, 80);
    return vg_mix(VG_RGB(140, 144, 156), VG_RGB(255, 255, 255), l->glow[i]);
}

/* ── Hints ──────────────────────────────────────────────────────────── */

void fnwf_draw_pad_button(fnwf_hint_btn b, int cx, int cy, int r)
{
    static const char *const labels[] = {"", "A", "B", "X", "Y", "LB", "RB", "≡", "+", "L"};
    static const vg_color cols[] = {0,
                                    VG_RGB(70, 190, 90),
                                    VG_RGB(220, 70, 70),
                                    VG_RGB(70, 130, 230),
                                    VG_RGB(230, 190, 60),
                                    VG_RGB(150, 150, 160),
                                    VG_RGB(150, 150, 160),
                                    VG_RGB(150, 150, 160),
                                    VG_RGB(150, 150, 160),
                                    VG_RGB(150, 150, 160)};
    if (b == HB_NONE) return;
    if (b == HB_LB || b == HB_RB) {
        vg_rect_fill(cx - r * 3 / 2, cy - r * 3 / 4, r * 3, r * 3 / 2, VG_RGB(40, 42, 50));
        vg_rect_line(cx - r * 3 / 2, cy - r * 3 / 4, r * 3, r * 3 / 2, cols[b]);
    } else {
        vg_circle_fill(cx, cy, r, VG_RGB(30, 32, 38));
        vg_circle_line(cx, cy, r, cols[b]);
    }
    vg_text(labels[b], cx + 1, cy, r * 6 / 5, cols[b], VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
}

void fnwf_draw_keycap(const char *label, int x, int cy, int h)
{
    int w = VG_MAX(h, vg_text_width(label, h * 3 / 5) + h / 2);
    vg_rect_fill(x, cy - h / 2, w, h, VG_RGB(36, 38, 46));
    vg_rect_fill(x, cy + h / 2 - 3, w, 3, VG_RGB(22, 22, 28));
    vg_rect_line(x, cy - h / 2, w, h, VG_RGB(120, 124, 140));
    vg_text(label, x + w / 2, cy - 1, h * 3 / 5, VG_RGB(220, 222, 230), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
}

void fnwf_hints(const fnwf_hint *h, int n, int y)
{
    bool pad = vg_last_device() == VG_DEVICE_PAD;
    int total = 0, x;
    int widths[8];
    const int ks = 13, gap = 34;
    n = VG_MIN(n, 8);
    for (int i = 0; i < n; i++) {
        int icon = pad ? 26 : VG_MAX(22, vg_text_width(h[i].key, ks) + 11);
        widths[i] = icon + 8 + vg_text_width(T(h[i].label), 15);
        total += widths[i] + (i ? gap : 0);
    }
    x = VW / 2 - total / 2;
    for (int i = 0; i < n; i++) {
        if (pad) {
            fnwf_draw_pad_button(h[i].pad, x + 12, y, 11);
            vg_text(T(h[i].label), x + 34, y, 15, VG_RGB(150, 156, 172), VG_ALIGN_MIDDLE);
        } else {
            int kw = VG_MAX(22, vg_text_width(h[i].key, ks) + 11);
            fnwf_draw_keycap(h[i].key, x, y, 22);
            vg_text(T(h[i].label), x + kw + 8, y, 15, VG_RGB(150, 156, 172), VG_ALIGN_MIDDLE);
        }
        x += widths[i] + gap;
    }
}

/* ── Text & widgets ─────────────────────────────────────────────────── */

void fnwf_text_vhs(const char *s, int x, int y, int size, vg_color c, int align, float t)
{
    int jitter = (vg_hash32((uint32_t)(t * 12.0f)) % 9u == 0u) ? 3 : 0;
    vg_text(s, x - 3 - jitter, y, size, VG_RGBA(255, 40, 60, 120), align);
    vg_text(s, x + 3 + jitter, y + 1, size, VG_RGBA(40, 200, 255, 120), align);
    vg_text(s, x, y, size, c, align);
}

void fnwf_text_shadow(const char *s, int x, int y, int size, vg_color c, int align)
{
    int o = VG_MAX(1, size / 14);
    vg_text(s, x + o, y + o, size, VG_RGBA(0, 0, 0, 180), align);
    vg_text(s, x, y, size, c, align);
}

void fnwf_panel(int x, int y, int w, int h, vg_color fill, vg_color border)
{
    vg_rect_fill(x + 6, y + 8, w, h, VG_RGBA(0, 0, 0, 90));
    vg_rect_fill(x, y, w, h, fill);
    vg_rect_line(x, y, w, h, border);
}

bool fnwf_button(int x, int y, int w, int h, const char *label, bool focused, vg_color accent)
{
    bool hover = ui_hover(x, y, w, h);
    bool on = focused || hover;
    vg_rect_fill(x, y, w, h, on ? vg_fade(accent, 60) : VG_RGBA(20, 22, 28, 220));
    vg_rect_frame(x, y, w, h, on ? 2 : 1, on ? accent : VG_RGB(80, 84, 96));
    vg_text(label, x + w / 2, y + h / 2, h * 4 / 9, on ? VG_WHITE : VG_RGB(180, 184, 196), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    return ui_clicked(x, y, w, h);
}

int fnwf_arrows(int x, int y, int w, int h, const char *value, bool focused, vg_color accent)
{
    int aw = h;
    vg_color c = focused ? accent : VG_RGB(120, 124, 136);
    vg_text("◀", x + aw / 2, y + h / 2, h / 2, c, VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    vg_text("▶", x + w - aw / 2, y + h / 2, h / 2, c, VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    vg_text(value, x + w / 2, y + h / 2, h / 2, focused ? VG_WHITE : VG_RGB(190, 194, 204), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    if (ui_clicked(x, y, aw, h)) return -1;
    if (ui_clicked(x + w - aw, y, aw, h)) return 1;
    return 0;
}
