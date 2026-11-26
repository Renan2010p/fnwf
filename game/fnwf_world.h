/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — the map: cameras, locations, movement graphs, AI tables.
 */
#ifndef FNWF_WORLD_H
#define FNWF_WORLD_H

#include "fnwf_i18n.h"

typedef enum fnwf_cam {
    CAM_STAGE = 0,
    CAM_DINING,
    CAM_BACKSTAGE,
    CAM_COVE,
    CAM_WEST_HALL,
    CAM_WEST_CORNER,
    CAM_SUPPLY,
    CAM_EAST_HALL,
    CAM_EAST_CORNER,
    CAM_VENT,
    CAM_COUNT,
    CAM_NONE = -1
} fnwf_cam;

/* The first CAM_COUNT locations are the cameras themselves. */
typedef enum fnwf_loc {
    LOC_STAGE = CAM_STAGE,
    LOC_DINING = CAM_DINING,
    LOC_BACKSTAGE = CAM_BACKSTAGE,
    LOC_COVE = CAM_COVE,
    LOC_WEST_HALL = CAM_WEST_HALL,
    LOC_WEST_CORNER = CAM_WEST_CORNER,
    LOC_SUPPLY = CAM_SUPPLY,
    LOC_EAST_HALL = CAM_EAST_HALL,
    LOC_EAST_CORNER = CAM_EAST_CORNER,
    LOC_VENT = CAM_VENT,
    LOC_LEFT_DOOR,
    LOC_RIGHT_DOOR,
    LOC_OFFICE_VENT, /* crawling out of the vent under the desk */
    LOC_COUNT
} fnwf_loc;

typedef enum fnwf_char { CHAR_CEDRO = 0, CHAR_ESER, CHAR_ALICE, CHAR_SONK, CHAR_RENAN, CHAR_COUNT } fnwf_char;

#define FNWF_BOTS 4 /* Cedro, Eser, Alice, Sonk */
#define FNWF_MAX_NIGHT 7
#define FNWF_CUSTOM_NIGHT 7

const char *fnwf_cam_code(fnwf_cam c);
fnwf_str fnwf_cam_name(fnwf_cam c);
const char *fnwf_char_name(fnwf_char c);
/* Key used by save files; stable across versions. */
const char *fnwf_loc_code(fnwf_loc l);
bool fnwf_loc_from_code(const char *s, fnwf_loc *out);
/* Which side of the office a location is heard from: -1 left, 0 centre, 1 right. */
float fnwf_loc_pan(fnwf_loc l);
/* 0 = far away .. 1 = at the office; for footstep loudness. */
float fnwf_loc_closeness(fnwf_loc l);

/* AI levels for Cedro, Eser, Alice, Sonk on a night (1..7). */
void fnwf_night_ai_levels(int night, int out[FNWF_BOTS]);

/* Where `who` may go next from `from`. `any_door` is the secret mode graph
 * where everyone can take either door. Returns the count written to out. */
int fnwf_next_locations(fnwf_char who, bool any_door, fnwf_loc from, fnwf_loc out[4]);

#endif
