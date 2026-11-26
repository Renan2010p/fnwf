/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — shared game state.
 *
 * Module map:
 *   fnwf_app.c       vg_app_* entry points, memory, state machine, fades
 *   fnwf_settings.c  settings + progress + suspended night (save files)
 *   fnwf_ui.c        input actions, menus, buttons, hints, toasts
 *   fnwf_i18n.c      pt / en strings
 *   fnwf_world.c     cameras, locations, movement graphs, AI tables
 *   fnwf_ai.c        animatronic AI (pure logic)
 *   fnwf_sfx.c       synthesised sound bank + music box
 *   fnwf_art.c       the cast, drawn by code
 *   fnwf_office.c    the office panorama
 *   fnwf_monitor.c   the camera monitor and its rooms
 *   fnwf_night.c     one night: power, doors, mask, clock, jumpscares
 *   states/          one file per screen
 */
#ifndef FNWF_H
#define FNWF_H

#include "fnwf_ai.h"
#include "fnwf_art.h"
#include "fnwf_i18n.h"
#include "fnwf_sfx.h"
#include "fnwf_world.h"
#include "vg_app.h"
#include "vg_audio.h"
#include "vg_font.h"
#include "vg_fmt.h"
#include "vg_gfx.h"
#include "vg_input.h"
#include "vg_math.h"
#include "vg_save.h"

#define FNWF_VERSION "3.0.0"
#define VW 1280 /* virtual screen */
#define VH 720

/* ── Settings ───────────────────────────────────────────────────────── */

typedef struct fnwf_settings {
    fnwf_lang lang;
    bool fullscreen;
    int res_w, res_h;
    bool vsync;
    int master, sfx, music; /* 0..100 */
    bool high_quality;
    bool show_fps;
    bool reduce_flashes;
    bool screen_shake;
} fnwf_settings;

/* ── Progress ───────────────────────────────────────────────────────── */

typedef enum fnwf_ach {
    ACH_N1 = 0,
    ACH_N5,
    ACH_N6,
    ACH_N7,
    ACH_DARK,
    ACH_ARCADE,
    ACH_CODE,
    ACH_DICTATOR,
    ACH_COUNT
} fnwf_ach;

typedef struct fnwf_progress {
    int completed_nights; /* 0..6 */
    bool seen_story;
    bool cheat_power;
    bool cheat_fast;
    bool secret_unlocked;
    uint32_t achievements; /* bit per fnwf_ach */
    float arcade_best;     /* seconds */
    int custom_ai[FNWF_BOTS];
} fnwf_progress;

/* A night saved from the pause menu ("Save & quit"), resumed once. */
typedef struct fnwf_suspend {
    bool valid;
    int night;
    float time;
    float power;
    float oxygen;
    int sonk_stage;
    int sonk_knocks;
    fnwf_loc pos[3];
} fnwf_suspend;

/* ── States ─────────────────────────────────────────────────────────── */

typedef enum fnwf_state_id {
    ST_SPLASH = 0,
    ST_WARNING,
    ST_LOADING,
    ST_MENU,
    ST_OPTIONS,
    ST_CHAT,
    ST_CUSTOM,
    ST_NIGHT,
    ST_SIXAM,
    ST_PAYCHECK,
    ST_NEWSPAPER,
    ST_GAMEOVER,
    ST_EXTRAS,
    ST_COUNT
} fnwf_state_id;

typedef struct fnwf_state {
    const char *name;
    void (*enter)(void);
    void (*update)(float dt);
    void (*draw)(void);
    void (*leave)(void);
} fnwf_state;

/* What the next state should do (set before fnwf_goto). */
typedef enum fnwf_night_mode { MODE_STORY = 0, MODE_CUSTOM, MODE_ARCADE } fnwf_night_mode;

typedef struct fnwf_args {
    int night;
    fnwf_night_mode mode;
    bool resume;       /* night: restore the suspended night */
    bool won;          /* newspaper: victory paper vs. missing guard */
    bool transition;   /* chat: between-nights recap instead of the prologue */
    int tab;           /* extras: initial tab */
    fnwf_state_id after; /* loading: where to go next */
    float score;       /* gameover: arcade time */
    int killer;        /* gameover: who got you */
} fnwf_args;

/* ── The game ───────────────────────────────────────────────────────── */

typedef struct fnwf_game {
    const vg_host *host;
    uint32_t caps;
    const char *platform;
    vg_arena perm;
    vg_surface canvas;
    vg_font font;
    vg_rng rng;
    float time;   /* seconds since start */
    float fps;
    bool running;

    fnwf_settings settings;
    fnwf_progress progress;
    fnwf_suspend suspend;

    fnwf_state_id state, next_state;
    bool switching;
    float fade;      /* 0 clear .. 1 black */
    float fade_speed;
    fnwf_args args;
    bool menu_more;  /* menu: on the "more" page */
    int menu_sel;    /* menu: remembered selection */

    /* achievement toasts */
    int toast_ach[4];
    float toast_t[4];
    int toast_count;
} fnwf_game;

extern fnwf_game *FG;

/* Ends the game (menu "Quit"); the platform closes after this frame. */
void fnwf_quit(void);

/* Switches screen with a fade (or instantly). */
void fnwf_goto(fnwf_state_id id);
void fnwf_goto_now(fnwf_state_id id);

/* Persistence (fnwf_settings.c). */
void fnwf_settings_defaults(fnwf_settings *s);
void fnwf_settings_load(void);
void fnwf_settings_save(void);
void fnwf_settings_apply(void);
void fnwf_progress_load(void);
void fnwf_progress_save(void);
void fnwf_suspend_load(void);
void fnwf_suspend_save(void);
void fnwf_suspend_clear(void);
void fnwf_unlock(fnwf_ach a);
bool fnwf_has(fnwf_ach a);
fnwf_str fnwf_ach_title(fnwf_ach a);
fnwf_str fnwf_ach_desc(fnwf_ach a);

/* State tables (one file per screen in states/). */
extern const fnwf_state st_splash, st_warning, st_loading, st_menu, st_options, st_chat, st_custom, st_night,
    st_sixam, st_paycheck, st_newspaper, st_gameover, st_extras;

/* Pauses the night when the window loses focus (states/st_night.c). */
void fnwf_night_focus_lost(void);

/* Rendering helpers shared by every screen (fnwf_app.c). */
uint32_t fnwf_frame_seed(void);

#endif
