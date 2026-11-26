/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — input events and per-frame input state.
 *
 * Platforms translate their native events into `vg_event`s. The engine keeps
 * held / pressed / released state per frame and a pointer in virtual
 * coordinates that the mouse, touch or a gamepad stick (virtual cursor) can
 * drive — so mouse-centric screens still work on consoles.
 */
#ifndef VG_INPUT_H
#define VG_INPUT_H

#include "vg_base.h"

typedef enum vg_key {
    VG_KEY_NONE = 0,
    VG_KEY_A, VG_KEY_B, VG_KEY_C, VG_KEY_D, VG_KEY_E, VG_KEY_F, VG_KEY_G, VG_KEY_H, VG_KEY_I,
    VG_KEY_J, VG_KEY_K, VG_KEY_L, VG_KEY_M, VG_KEY_N, VG_KEY_O, VG_KEY_P, VG_KEY_Q, VG_KEY_R,
    VG_KEY_S, VG_KEY_T, VG_KEY_U, VG_KEY_V, VG_KEY_W, VG_KEY_X, VG_KEY_Y, VG_KEY_Z,
    VG_KEY_0, VG_KEY_1, VG_KEY_2, VG_KEY_3, VG_KEY_4, VG_KEY_5, VG_KEY_6, VG_KEY_7, VG_KEY_8, VG_KEY_9,
    VG_KEY_F1, VG_KEY_F2, VG_KEY_F3, VG_KEY_F4, VG_KEY_F5, VG_KEY_F6, VG_KEY_F7, VG_KEY_F8,
    VG_KEY_F9, VG_KEY_F10, VG_KEY_F11, VG_KEY_F12,
    VG_KEY_UP, VG_KEY_DOWN, VG_KEY_LEFT, VG_KEY_RIGHT,
    VG_KEY_ENTER, VG_KEY_ESCAPE, VG_KEY_SPACE, VG_KEY_TAB, VG_KEY_BACKSPACE,
    VG_KEY_LSHIFT, VG_KEY_RSHIFT, VG_KEY_LCTRL, VG_KEY_RCTRL, VG_KEY_LALT, VG_KEY_RALT,
    VG_KEY_COUNT
} vg_key;

typedef enum vg_pad_button {
    VG_PAD_A = 0, /* bottom face button (Cross on PlayStation) */
    VG_PAD_B,     /* right */
    VG_PAD_X,     /* left */
    VG_PAD_Y,     /* top */
    VG_PAD_LB,
    VG_PAD_RB,
    VG_PAD_LT,
    VG_PAD_RT,
    VG_PAD_BACK,
    VG_PAD_START,
    VG_PAD_LSTICK,
    VG_PAD_RSTICK,
    VG_PAD_UP,
    VG_PAD_DOWN,
    VG_PAD_LEFT,
    VG_PAD_RIGHT,
    VG_PAD_BUTTON_COUNT
} vg_pad_button;

typedef enum vg_pad_axis { VG_AXIS_LX = 0, VG_AXIS_LY, VG_AXIS_RX, VG_AXIS_RY, VG_AXIS_COUNT } vg_pad_axis;

typedef enum vg_mouse_button { VG_MOUSE_LEFT = 0, VG_MOUSE_RIGHT, VG_MOUSE_MIDDLE, VG_MOUSE_BUTTON_COUNT } vg_mouse_button;

typedef enum vg_event_type {
    VG_EV_NONE = 0,
    VG_EV_KEY_DOWN,
    VG_EV_KEY_UP,
    VG_EV_MOUSE_MOVE,   /* x, y: canvas pixels */
    VG_EV_MOUSE_DOWN,   /* button, x, y */
    VG_EV_MOUSE_UP,
    VG_EV_MOUSE_WHEEL,  /* value: +up / -down */
    VG_EV_TOUCH_DOWN,   /* x, y: canvas pixels — acts as a left click */
    VG_EV_TOUCH_MOVE,
    VG_EV_TOUCH_UP,
    VG_EV_PAD_DOWN,     /* button */
    VG_EV_PAD_UP,
    VG_EV_PAD_AXIS,     /* axis, value -1..1 */
    VG_EV_PAD_ADDED,
    VG_EV_PAD_REMOVED,
    VG_EV_FOCUS_LOST,
    VG_EV_FOCUS_GAINED,
    VG_EV_QUIT
} vg_event_type;

typedef struct vg_event {
    vg_event_type type;
    int key;    /* vg_key */
    bool repeat;
    int button; /* vg_mouse_button / vg_pad_button */
    int axis;   /* vg_pad_axis */
    float value;
    int x, y;   /* canvas pixels */
} vg_event;

typedef enum vg_device { VG_DEVICE_KEYBOARD = 0, VG_DEVICE_MOUSE, VG_DEVICE_PAD, VG_DEVICE_TOUCH } vg_device;

/* Canvas size and virtual size: needed to convert pointer coordinates. */
void vg_input_init(int canvas_w, int canvas_h, int virt_w, int virt_h);
void vg_input_event(const vg_event *ev);
/* Call once per frame *after* the game has read the input. */
void vg_input_end_frame(float dt);

bool vg_key_down(vg_key k);
bool vg_key_pressed(vg_key k); /* includes OS key repeat */
bool vg_key_released(vg_key k);
/* The first digit key (or keypad digit) pressed this frame, else -1. */
int vg_digit_pressed(void);

bool vg_pad_down(vg_pad_button b);
bool vg_pad_pressed(vg_pad_button b); /* includes auto-repeat on d-pad/stick */
float vg_pad_axis_value(vg_pad_axis a);
bool vg_pad_connected(void);

bool vg_mouse_down(vg_mouse_button b);
bool vg_mouse_pressed(vg_mouse_button b);
bool vg_mouse_released(vg_mouse_button b);
int vg_mouse_wheel(void);

/* The pointer, in virtual coordinates (mouse, touch or virtual cursor). */
int vg_pointer_x(void);
int vg_pointer_y(void);
bool vg_pointer_moved(void);
/* True when the pointer is the stick-driven virtual cursor. */
bool vg_pointer_is_virtual(void);
void vg_pointer_warp(int vx, int vy);
/* Enables the stick-driven cursor (the A button then clicks). */
void vg_virtual_cursor(bool enabled);

/* The device the player touched last: used to show the right button hints. */
vg_device vg_last_device(void);

#endif
