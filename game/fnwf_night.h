/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — one night in the office.
 *
 * Owns every system of a night (clock, power, doors and lights, monitor,
 * mask and oxygen, animatronics, power outage, jumpscare) and draws it. The
 * same code runs the story nights, Custom Night and the endless Arcade.
 */
#ifndef FNWF_NIGHT_H
#define FNWF_NIGHT_H

#include "fnwf.h"

typedef enum fnwf_night_result { NR_RUNNING = 0, NR_WON, NR_DIED } fnwf_night_result;

enum { SIDE_L = 0, SIDE_R = 1 };

typedef enum fnwf_office_button {
    OB_NONE = -1,
    OB_DOOR_L = 0,
    OB_LIGHT_L,
    OB_DOOR_R,
    OB_LIGHT_R,
    OB_VENT_LIGHT,
    OB_COUNT
} fnwf_office_button;

typedef struct fnwf_night {
    int night;
    fnwf_night_mode mode;
    bool cheat_power, cheat_fast;

    /* clock */
    float t, duration;
    int hour; /* 12, 1, 2 .. 6 */

    /* power */
    float power;
    int usage;
    bool power_out;
    int po_phase;
    float po_timer, po_target;
    bool won_in_dark;

    /* office */
    bool door[2], light[2], vent_light;
    float door_anim[2];
    float pan;
    float hover_button_t[OB_COUNT];
    int hover_button;

    /* monitor */
    bool mon_open;
    float mon_anim;
    fnwf_cam cam;
    float cam_static;
    bool zone_mon, zone_mask;
    float cam_seen_t[CAM_COUNT];

    /* mask */
    bool mask;
    float mask_anim;
    float oxygen;

    /* animatronics */
    fnwf_ai ai;
    float sonk_run_t;
    float knock_flash;

    /* jumpscare */
    bool js_active;
    int js_who;
    float js_t;

    /* effects */
    float blackout;
    float danger;
    float shake;
    float lamp_flicker;
    float hour_banner;
    float fx_t;

    /* arcade */
    int level;
    float drain_mul;
    float move_interval;

    fnwf_night_result result;
    int killer;
} fnwf_night;

void fnwf_night_start(fnwf_night *n, int night, fnwf_night_mode mode, const int *custom_ai);
void fnwf_night_restore(fnwf_night *n, const fnwf_suspend *s);
void fnwf_night_capture(const fnwf_night *n, fnwf_suspend *s);
/* `input` false while paused/fading: the simulation still renders. */
void fnwf_night_update(fnwf_night *n, float dt, bool input);
void fnwf_night_draw(fnwf_night *n);
/* Pauses / resumes the night's loops (ambience, buzz, breath). */
void fnwf_night_audio(fnwf_night *n, bool on);

/* Office renderer (fnwf_office.c). */
bool fnwf_office_init(vg_arena *arena, int canvas_w, int canvas_h, bool hq);
void fnwf_office_rebuild(void);
void fnwf_office_set_quality(bool hq);
void fnwf_office_draw(const fnwf_night *n);
fnwf_office_button fnwf_office_hit(const fnwf_night *n, int vx, int vy);

/* Monitor renderer (fnwf_monitor.c). */
void fnwf_monitor_draw(const fnwf_night *n);
/* Camera button under the pointer on the map, or CAM_NONE. */
fnwf_cam fnwf_monitor_hit(int vx, int vy);
/* Draws one room as seen by its camera, in the given virtual rect. */
void fnwf_room_draw(fnwf_cam cam, const fnwf_night *n, int x, int y, int w, int h);

#endif
