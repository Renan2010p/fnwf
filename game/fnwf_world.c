/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — the map: cameras, locations, movement graphs, AI tables.
 */
#include "fnwf_world.h"

static const char *const g_cam_codes[CAM_COUNT] = {"1A", "1B", "1C", "5", "2A", "2B", "3", "4A", "4B", "V"};
static const fnwf_str g_cam_names[CAM_COUNT] = {S_CAM_STAGE,       S_CAM_DINING, S_CAM_BACKSTAGE, S_CAM_COVE,
                                                S_CAM_WEST_HALL,   S_CAM_WEST_CORNER, S_CAM_SUPPLY, S_CAM_EAST_HALL,
                                                S_CAM_EAST_CORNER, S_CAM_VENT};
static const char *const g_loc_codes[LOC_COUNT] = {"1A", "1B", "1C", "5",         "2A",         "2B",         "3",
                                                   "4A", "4B", "V",  "LEFT_DOOR", "RIGHT_DOOR", "OFFICE_VENT"};
static const char *const g_char_names[CHAR_COUNT] = {"Cedro", "Eser", "Alice", "Sonk", "Renan"};

const char *fnwf_cam_code(fnwf_cam c) { return (c >= 0 && c < CAM_COUNT) ? g_cam_codes[c] : "?"; }
fnwf_str fnwf_cam_name(fnwf_cam c) { return (c >= 0 && c < CAM_COUNT) ? g_cam_names[c] : S_NO_SIGNAL; }
const char *fnwf_char_name(fnwf_char c) { return (c >= 0 && c < CHAR_COUNT) ? g_char_names[c] : "?"; }
const char *fnwf_loc_code(fnwf_loc l) { return (l >= 0 && l < LOC_COUNT) ? g_loc_codes[l] : "1A"; }

bool fnwf_loc_from_code(const char *s, fnwf_loc *out)
{
    for (int i = 0; i < LOC_COUNT; i++) {
        if (vg_streq(s, g_loc_codes[i])) {
            *out = (fnwf_loc)i;
            return true;
        }
    }
    return false;
}

float fnwf_loc_pan(fnwf_loc l)
{
    switch (l) {
    case LOC_WEST_HALL:
    case LOC_WEST_CORNER:
    case LOC_SUPPLY:
    case LOC_LEFT_DOOR: return -0.85f;
    case LOC_EAST_HALL:
    case LOC_EAST_CORNER:
    case LOC_RIGHT_DOOR: return 0.85f;
    case LOC_BACKSTAGE:
    case LOC_COVE: return -0.3f;
    default: return 0.0f;
    }
}

float fnwf_loc_closeness(fnwf_loc l)
{
    switch (l) {
    case LOC_LEFT_DOOR:
    case LOC_RIGHT_DOOR:
    case LOC_OFFICE_VENT: return 1.0f;
    case LOC_WEST_CORNER:
    case LOC_EAST_CORNER:
    case LOC_VENT: return 0.75f;
    case LOC_WEST_HALL:
    case LOC_EAST_HALL:
    case LOC_SUPPLY: return 0.5f;
    default: return 0.2f;
    }
}

void fnwf_night_ai_levels(int night, int out[FNWF_BOTS])
{
    /* Cedro, Eser, Alice, Sonk — the classic tables. */
    static const int levels[FNWF_MAX_NIGHT][FNWF_BOTS] = {
        {3, 2, 0, 0}, {5, 4, 3, 0}, {7, 6, 6, 5}, {10, 9, 10, 8}, {13, 12, 14, 12}, {16, 15, 18, 15}, {20, 20, 20, 20},
    };
    int n = (night >= 1 && night <= FNWF_MAX_NIGHT) ? night - 1 : 0;
    for (int i = 0; i < FNWF_BOTS; i++) out[i] = levels[n][i];
}

#define SET(...)                                                     \
    do {                                                             \
        const fnwf_loc tmp_[] = {__VA_ARGS__};                       \
        for (int i_ = 0; i_ < VG_ARRAY_LEN(tmp_); i_++) out[i_] = tmp_[i_]; \
        return VG_ARRAY_LEN(tmp_);                                   \
    } while (0)

int fnwf_next_locations(fnwf_char who, bool any_door, fnwf_loc from, fnwf_loc out[4])
{
    if (any_door && who != CHAR_ALICE) {
        switch (from) {
        case LOC_STAGE: SET(LOC_DINING);
        case LOC_DINING: SET(LOC_WEST_HALL, LOC_EAST_HALL, LOC_SUPPLY, LOC_BACKSTAGE);
        case LOC_BACKSTAGE: SET(LOC_DINING);
        case LOC_WEST_HALL: SET(LOC_WEST_CORNER, LOC_DINING, LOC_SUPPLY, LOC_EAST_HALL);
        case LOC_WEST_CORNER: SET(LOC_LEFT_DOOR, LOC_RIGHT_DOOR, LOC_WEST_HALL);
        case LOC_SUPPLY: SET(LOC_WEST_HALL, LOC_DINING);
        case LOC_EAST_HALL: SET(LOC_EAST_CORNER, LOC_DINING, LOC_WEST_HALL);
        case LOC_EAST_CORNER: SET(LOC_RIGHT_DOOR, LOC_LEFT_DOOR, LOC_EAST_HALL);
        case LOC_LEFT_DOOR:
        case LOC_RIGHT_DOOR: SET(LOC_DINING);
        default: return 0;
        }
    }
    switch (who) {
    case CHAR_CEDRO: /* sneaks down the left hall */
        switch (from) {
        case LOC_STAGE: SET(LOC_DINING);
        case LOC_DINING: SET(LOC_WEST_HALL, LOC_SUPPLY, LOC_BACKSTAGE);
        case LOC_BACKSTAGE: SET(LOC_DINING);
        case LOC_WEST_HALL: SET(LOC_WEST_CORNER, LOC_DINING, LOC_SUPPLY);
        case LOC_SUPPLY: SET(LOC_WEST_HALL);
        case LOC_WEST_CORNER: SET(LOC_LEFT_DOOR);
        case LOC_LEFT_DOOR: SET(LOC_DINING);
        default: return 0;
        }
    case CHAR_ESER: /* charges the right hall */
        switch (from) {
        case LOC_STAGE: SET(LOC_DINING);
        case LOC_DINING: SET(LOC_EAST_HALL);
        case LOC_EAST_HALL: SET(LOC_EAST_CORNER, LOC_DINING);
        case LOC_EAST_CORNER: SET(LOC_RIGHT_DOOR);
        case LOC_RIGHT_DOOR: SET(LOC_DINING);
        default: return 0;
        }
    case CHAR_ALICE: /* crawls through the vents */
        switch (from) {
        case LOC_STAGE: SET(LOC_DINING);
        case LOC_DINING: SET(LOC_EAST_HALL, LOC_WEST_HALL);
        case LOC_EAST_HALL:
        case LOC_WEST_HALL: SET(LOC_VENT);
        case LOC_VENT: SET(LOC_OFFICE_VENT);
        case LOC_OFFICE_VENT: SET(LOC_DINING);
        default: return 0;
        }
    default: return 0;
    }
}
