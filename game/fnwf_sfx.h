/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — the sound bank.
 *
 * Every sound in the game is synthesised at start-up from code (oscillators,
 * noise, filters and envelopes): no sample files, nothing third-party.
 */
#ifndef FNWF_SFX_H
#define FNWF_SFX_H

#include "vg_audio.h"

typedef enum fnwf_sfx_id {
    SFX_DOOR,
    SFX_CLICK,
    SFX_LIGHT_BUZZ,
    SFX_STEP,
    SFX_VENT,
    SFX_AMBIENT,
    SFX_MENU_AMBIENT,
    SFX_BLIP,
    SFX_STATIC,
    SFX_MASK_ON,
    SFX_MASK_OFF,
    SFX_BREATH,
    SFX_STINGER,
    SFX_SCREAM,
    SFX_CHIME,
    SFX_POWER_DOWN,
    SFX_KNOCK,
    SFX_HOUR,
    SFX_UI_MOVE,
    SFX_UI_OK,
    SFX_RUN,
    SFX_TYPE,
    SFX_COUNT
} fnwf_sfx_id;

/* Fixed voice slots for loops (one-shots use any free voice). */
enum {
    CH_AMBIENT = 0,
    CH_MENU = 1,
    CH_BREATH = 2,
    CH_BUZZ = 3,
    CH_STATIC = 4,
    CH_FAN = 5
};

bool fnwf_sfx_init(vg_arena *arena, uint32_t seed);
const vg_sound *fnwf_sound(fnwf_sfx_id id);

vg_voice fnwf_sfx(fnwf_sfx_id id, float volume, float pan);
vg_voice fnwf_sfx_pitch(fnwf_sfx_id id, float volume, float pan, float pitch);
/* Starts a loop on a slot unless it is already playing there. */
void fnwf_loop(fnwf_sfx_id id, int channel, float volume, vg_bus bus);
void fnwf_loop_stop(int channel);

/* The power-out music box (an original waltz played by the synth). */
void fnwf_musicbox_start(void);
void fnwf_musicbox_stop(void);
void fnwf_musicbox_update(float dt);

#endif
