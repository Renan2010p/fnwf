/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — animatronic AI.
 *
 * Every `move_interval` seconds each animatronic rolls 1..20; if the roll is
 * at or below its AI level it takes a step along its graph. At a door it
 * attacks on its next successful roll unless the door is shut, in which case
 * it wanders back. Alice crawls the vents and only the mask sends her away.
 * Sonk climbs four stages in his Cove (slower while watched), then sprints
 * down the west hall: an open left door is fatal, a shut one costs power.
 *
 * The AI is pure logic: no drawing, no sound. It reports what happened in
 * `events` so the night can play sounds where they belong.
 */
#ifndef FNWF_AI_H
#define FNWF_AI_H

#include "fnwf_world.h"
#include "vg_math.h"

typedef enum fnwf_ai_event_type {
    AIE_MOVED,       /* who moved from → to */
    AIE_SONK_RUN,    /* Sonk left the Cove sprinting */
    AIE_SONK_KNOCK,  /* Sonk hit the closed left door */
    AIE_ALICE_LEFT,  /* the mask scared Alice off */
    AIE_ATTACK       /* who is attacking */
} fnwf_ai_event_type;

typedef struct fnwf_ai_event {
    fnwf_ai_event_type type;
    fnwf_char who;
    fnwf_loc from, to;
} fnwf_ai_event;

typedef struct fnwf_bot {
    fnwf_char who;
    int ai;
    fnwf_loc pos;
    bool active;
    bool attacking;
    bool any_door;
    float move_timer;
    float move_interval;
    float stare_timer; /* time spent at a door / in the office vent */
    float max_stare;
    fnwf_loc prev;     /* where the last move started (for the walk animation) */
    float transit;     /* seconds since the last move */
} fnwf_bot;

typedef struct fnwf_sonk {
    int ai;
    bool active;
    int stage;           /* 0..3 peeking out of the Cove */
    float move_timer;
    float move_interval;
    bool running;
    float run_timer;
    float run_duration;
    bool attacking;
    int knocks;
} fnwf_sonk;

#define FNWF_AI_MAX_EVENTS 16

typedef struct fnwf_ai {
    fnwf_bot bots[3]; /* Cedro, Eser, Alice */
    fnwf_sonk sonk;
    bool secret;      /* 40/40/40/40: everyone, everywhere, faster */
    fnwf_ai_event events[FNWF_AI_MAX_EVENTS];
    int event_count;
} fnwf_ai;

/* `custom` may be NULL (use the night's table). */
void fnwf_ai_init(fnwf_ai *ai, int night, const int *custom);
/* Applies new levels mid-night (Arcade ramps difficulty). */
void fnwf_ai_set_levels(fnwf_ai *ai, const int levels[FNWF_BOTS], float move_interval);
/* `watching` is the camera on screen (fully open monitor) or CAM_NONE. */
void fnwf_ai_update(fnwf_ai *ai, vg_rng *rng, float dt, fnwf_cam watching, bool left_closed, bool right_closed,
                    bool mask_on);

/* Who stands at each spot (first found), or -1. */
int fnwf_ai_at(const fnwf_ai *ai, fnwf_loc loc);
/* Every animatronic at a camera's location, as a bit mask of fnwf_char. */
uint32_t fnwf_ai_on_cam(const fnwf_ai *ai, fnwf_cam cam);
int fnwf_ai_attacker(const fnwf_ai *ai);

#endif
