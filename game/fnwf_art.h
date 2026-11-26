/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — the cast, drawn entirely by code.
 *
 * Each character is built from ellipses, polygons and rounded limbs in a
 * local space where the figure is 100 units tall (v = 0 at the top of the
 * head, 100 at the feet). Eyes (and Cedro's cigar) are emissive, so in the
 * dark only they remain — the classic "eyes in the hallway".
 */
#ifndef FNWF_ART_H
#define FNWF_ART_H

#include "fnwf_world.h"
#include "vg_gfx.h"

typedef enum fnwf_pose {
    POSE_STAND = 0,
    POSE_RUN,   /* Sonk sprinting */
    POSE_CRAWL, /* Alice in the ducts, coming at the viewer */
    POSE_SLUMP, /* deactivated on stage: head down, eyes off */
    POSE_WALK   /* walking between rooms */
} fnwf_pose;

typedef struct fnwf_look {
    float t;         /* time, for idle motion */
    float light;     /* 0 = dark (eyes only glow) .. 1 = fully lit */
    float jaw;       /* 0 closed .. 1 wide open (jumpscare) */
    float twitch;    /* 0..1 random head jitter */
    bool eyes_only;  /* draw nothing but the glowing eyes */
    bool flip;       /* mirror horizontally */
} fnwf_look;

/* Full figure with feet at (cx, feet_y), `height` virtual units tall. */
void fnwf_draw_char(fnwf_char who, fnwf_pose pose, int cx, int feet_y, int height, const fnwf_look *look);
/* Head-and-shoulders framed inside the rect (portraits, jumpscares). */
void fnwf_draw_head(fnwf_char who, int x, int y, int w, int h, const fnwf_look *look);
/* A portrait card: framed head on a coloured background with the name. */
void fnwf_draw_portrait(fnwf_char who, int x, int y, int w, int h, float t, bool lit);
vg_color fnwf_char_color(fnwf_char who);

#endif
