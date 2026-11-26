/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — input events and per-frame input state.
 */
#include "vg_input.h"
#include "vg_math.h"

enum { ST_DOWN = 1, ST_PRESSED = 2, ST_RELEASED = 4 };

static struct {
    uint8_t keys[VG_KEY_COUNT];
    uint8_t pad[VG_PAD_BUTTON_COUNT];
    float pad_repeat[VG_PAD_BUTTON_COUNT];
    float axes[VG_AXIS_COUNT];
    uint8_t mouse[VG_MOUSE_BUTTON_COUNT];
    int wheel;
    float px, py; /* virtual */
    bool moved;
    bool virtual_ptr;
    bool virtual_enabled;
    int pads;
    vg_device last;
    int cw, ch, vw, vh;
    /* stick → d-pad emulation, for menus */
    bool stick_dir[4];
} I;

void vg_input_init(int canvas_w, int canvas_h, int virt_w, int virt_h)
{
    vg_memset(&I, 0, sizeof I);
    I.cw = canvas_w;
    I.ch = canvas_h;
    I.vw = virt_w;
    I.vh = virt_h;
    I.px = (float)virt_w * 0.5f;
    I.py = (float)virt_h * 0.5f;
}

static void set_pointer_canvas(int x, int y)
{
    I.px = vg_clampf((float)x * (float)I.vw / (float)I.cw, 0.0f, (float)(I.vw - 1));
    I.py = vg_clampf((float)y * (float)I.vh / (float)I.ch, 0.0f, (float)(I.vh - 1));
    I.moved = true;
}

static void press(uint8_t *s) { *s = (uint8_t)(*s | ST_DOWN | ST_PRESSED); }
static void release(uint8_t *s) { *s = (uint8_t)((*s & ~ST_DOWN) | ST_RELEASED); }

void vg_input_event(const vg_event *ev)
{
    switch (ev->type) {
    case VG_EV_KEY_DOWN:
        if (ev->key > 0 && ev->key < VG_KEY_COUNT) {
            if (ev->repeat)
                I.keys[ev->key] |= ST_PRESSED;
            else
                press(&I.keys[ev->key]);
        }
        I.last = VG_DEVICE_KEYBOARD;
        break;
    case VG_EV_KEY_UP:
        if (ev->key > 0 && ev->key < VG_KEY_COUNT) release(&I.keys[ev->key]);
        break;
    case VG_EV_MOUSE_MOVE:
        set_pointer_canvas(ev->x, ev->y);
        I.virtual_ptr = false;
        I.last = VG_DEVICE_MOUSE;
        break;
    case VG_EV_MOUSE_DOWN:
    case VG_EV_TOUCH_DOWN: {
        int b = ev->type == VG_EV_TOUCH_DOWN ? VG_MOUSE_LEFT : ev->button;
        set_pointer_canvas(ev->x, ev->y);
        I.virtual_ptr = false;
        if (b >= 0 && b < VG_MOUSE_BUTTON_COUNT) press(&I.mouse[b]);
        I.last = ev->type == VG_EV_TOUCH_DOWN ? VG_DEVICE_TOUCH : VG_DEVICE_MOUSE;
    } break;
    case VG_EV_MOUSE_UP:
    case VG_EV_TOUCH_UP: {
        int b = ev->type == VG_EV_TOUCH_UP ? VG_MOUSE_LEFT : ev->button;
        if (b >= 0 && b < VG_MOUSE_BUTTON_COUNT) release(&I.mouse[b]);
    } break;
    case VG_EV_TOUCH_MOVE:
        set_pointer_canvas(ev->x, ev->y);
        I.virtual_ptr = false;
        break;
    case VG_EV_MOUSE_WHEEL:
        I.wheel += ev->value > 0.0f ? 1 : (ev->value < 0.0f ? -1 : 0);
        break;
    case VG_EV_PAD_DOWN:
        if (ev->button >= 0 && ev->button < VG_PAD_BUTTON_COUNT) {
            press(&I.pad[ev->button]);
            I.pad_repeat[ev->button] = 0.0f;
            /* with the virtual cursor on, A doubles as a left click */
            if (ev->button == VG_PAD_A && I.virtual_enabled) {
                I.virtual_ptr = true;
                press(&I.mouse[VG_MOUSE_LEFT]);
            }
        }
        I.last = VG_DEVICE_PAD;
        break;
    case VG_EV_PAD_UP:
        if (ev->button >= 0 && ev->button < VG_PAD_BUTTON_COUNT) {
            release(&I.pad[ev->button]);
            if (ev->button == VG_PAD_A && (I.mouse[VG_MOUSE_LEFT] & ST_DOWN) && I.virtual_ptr)
                release(&I.mouse[VG_MOUSE_LEFT]);
        }
        break;
    case VG_EV_PAD_AXIS:
        if (ev->axis >= 0 && ev->axis < VG_AXIS_COUNT) {
            I.axes[ev->axis] = vg_clampf(ev->value, -1.0f, 1.0f);
            if (vg_absf(ev->value) > 0.5f) I.last = VG_DEVICE_PAD;
        }
        break;
    case VG_EV_PAD_ADDED: I.pads++; break;
    case VG_EV_PAD_REMOVED:
        if (I.pads > 0) I.pads--;
        break;
    case VG_EV_FOCUS_LOST:
        /* drop held state so nothing sticks while the window is away */
        for (int i = 0; i < VG_KEY_COUNT; i++) I.keys[i] = 0;
        for (int i = 0; i < VG_PAD_BUTTON_COUNT; i++) I.pad[i] = 0;
        for (int i = 0; i < VG_MOUSE_BUTTON_COUNT; i++) I.mouse[i] = 0;
        break;
    default: break;
    }
}

static float deadzone(float v)
{
    float a = vg_absf(v);
    if (a < 0.22f) return 0.0f;
    a = (a - 0.22f) / 0.78f;
    return v < 0.0f ? -a : a;
}

void vg_input_end_frame(float dt)
{
    for (int i = 0; i < VG_KEY_COUNT; i++) I.keys[i] &= ST_DOWN;
    for (int i = 0; i < VG_MOUSE_BUTTON_COUNT; i++) I.mouse[i] &= ST_DOWN;
    for (int i = 0; i < VG_PAD_BUTTON_COUNT; i++) I.pad[i] &= ST_DOWN;
    I.wheel = 0;
    I.moved = false;

    /* d-pad auto-repeat for menu navigation */
    for (int b = VG_PAD_UP; b <= VG_PAD_RIGHT; b++) {
        if (I.pad[b] & ST_DOWN) {
            I.pad_repeat[b] += dt;
            if (I.pad_repeat[b] > 0.40f) {
                I.pad_repeat[b] -= 0.09f;
                I.pad[b] |= ST_PRESSED;
            }
        }
    }

    /* left stick: virtual cursor, or d-pad style taps when the cursor is off */
    {
        float lx = deadzone(I.axes[VG_AXIS_LX]), ly = deadzone(I.axes[VG_AXIS_LY]);
        bool dir[4];
        dir[0] = ly < -0.6f;
        dir[1] = ly > 0.6f;
        dir[2] = lx < -0.6f;
        dir[3] = lx > 0.6f;
        if (I.virtual_enabled && (lx != 0.0f || ly != 0.0f)) {
            float speed = 900.0f * dt;
            I.px = vg_clampf(I.px + lx * vg_absf(lx) * speed, 0.0f, (float)(I.vw - 1));
            I.py = vg_clampf(I.py + ly * vg_absf(ly) * speed, 0.0f, (float)(I.vh - 1));
            I.virtual_ptr = true;
            I.moved = true;
        } else {
            for (int d = 0; d < 4; d++) {
                if (dir[d] && !I.stick_dir[d]) I.pad[VG_PAD_UP + d] |= ST_PRESSED;
            }
        }
        for (int d = 0; d < 4; d++) I.stick_dir[d] = dir[d];
    }
}

bool vg_key_down(vg_key k) { return k > 0 && k < VG_KEY_COUNT && (I.keys[k] & ST_DOWN); }
bool vg_key_pressed(vg_key k) { return k > 0 && k < VG_KEY_COUNT && (I.keys[k] & ST_PRESSED); }
bool vg_key_released(vg_key k) { return k > 0 && k < VG_KEY_COUNT && (I.keys[k] & ST_RELEASED); }

int vg_digit_pressed(void)
{
    for (int d = 0; d <= 9; d++)
        if (I.keys[VG_KEY_0 + d] & ST_PRESSED) return d;
    return -1;
}

bool vg_pad_down(vg_pad_button b) { return (int)b >= 0 && b < VG_PAD_BUTTON_COUNT && (I.pad[b] & ST_DOWN); }
bool vg_pad_pressed(vg_pad_button b) { return (int)b >= 0 && b < VG_PAD_BUTTON_COUNT && (I.pad[b] & ST_PRESSED); }
float vg_pad_axis_value(vg_pad_axis a) { return (int)a >= 0 && a < VG_AXIS_COUNT ? deadzone(I.axes[a]) : 0.0f; }
bool vg_pad_connected(void) { return I.pads > 0; }

bool vg_mouse_down(vg_mouse_button b) { return (int)b >= 0 && b < VG_MOUSE_BUTTON_COUNT && (I.mouse[b] & ST_DOWN); }
bool vg_mouse_pressed(vg_mouse_button b) { return (int)b >= 0 && b < VG_MOUSE_BUTTON_COUNT && (I.mouse[b] & ST_PRESSED); }
bool vg_mouse_released(vg_mouse_button b)
{
    return (int)b >= 0 && b < VG_MOUSE_BUTTON_COUNT && (I.mouse[b] & ST_RELEASED);
}
int vg_mouse_wheel(void) { return I.wheel; }

int vg_pointer_x(void) { return (int)I.px; }
int vg_pointer_y(void) { return (int)I.py; }
bool vg_pointer_moved(void) { return I.moved; }
bool vg_pointer_is_virtual(void) { return I.virtual_ptr; }

void vg_pointer_warp(int vx, int vy)
{
    I.px = (float)VG_CLAMP(vx, 0, I.vw - 1);
    I.py = (float)VG_CLAMP(vy, 0, I.vh - 1);
}

void vg_virtual_cursor(bool enabled)
{
    I.virtual_enabled = enabled;
    if (!enabled) I.virtual_ptr = false;
}

vg_device vg_last_device(void) { return I.last; }
