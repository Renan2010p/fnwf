/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — the contract between a platform layer and the game.
 *
 *     platform (SDL2, headless, a console SDK, ...)      game + engine
 *     ────────────────────────────────────────────       ─────────────
 *     owns the window, loop, files, audio device   ──►  vg_app_init()
 *     translates native events                      ──►  vg_app_event()
 *     each frame                                    ──►  vg_app_frame()  → framebuffer
 *     shows the framebuffer
 *     pulls audio                                   ──►  vg_app_audio()
 *     at exit                                       ──►  vg_app_shutdown()
 *
 * The game calls back into the platform only through `vg_host`. A port is
 * therefore: implement the callbacks, run the loop, show 32-bit pixels.
 * See docs/PORTING.md.
 */
#ifndef VG_APP_H
#define VG_APP_H

#include "vg_gfx.h"
#include "vg_input.h"

typedef struct vg_display_mode {
    int w, h;
} vg_display_mode;

enum {
    VG_CAP_KEYBOARD = 1 << 0,
    VG_CAP_MOUSE = 1 << 1,
    VG_CAP_GAMEPAD = 1 << 2,
    VG_CAP_TOUCH = 1 << 3,
    VG_CAP_QUIT = 1 << 4,          /* the game may offer a "Quit" option */
    VG_CAP_WINDOWED = 1 << 5,      /* fullscreen / window size can change */
    VG_CAP_VSYNC_TOGGLE = 1 << 6
};

typedef struct vg_host {
    void *user;
    /* Persistent storage, by short file name ("settings.dat").
     * read: returns bytes read, or -1 if missing. write: true on success
     * (implementations should write atomically: temp file + rename). */
    int (*storage_read)(void *user, const char *name, void *buf, int cap);
    bool (*storage_write)(void *user, const char *name, const void *data, int len);
    void (*log)(void *user, const char *msg);
    void (*request_quit)(void *user);
    /* Optional (may be NULL): */
    bool (*set_video)(void *user, int w, int h, bool fullscreen, bool vsync);
    int (*display_modes)(void *user, vg_display_mode *out, int max);
} vg_host;

typedef struct vg_app_desc {
    const vg_host *host;
    void *memory;          /* one block the game carves everything from */
    size_t memory_size;
    int canvas_w, canvas_h; /* framebuffer size the platform will show */
    int audio_rate;        /* output sample rate for vg_app_audio */
    uint32_t caps;         /* VG_CAP_* */
    uint64_t seed;         /* random seed (e.g. the clock) */
    const char *platform;  /* short name shown in the menu, e.g. "SDL2" */
    const char *boot;      /* optional debug boot target, e.g. "night:3" */
} vg_app_desc;

/* Minimum memory the game needs for a given canvas size. */
size_t vg_app_memory_hint(int canvas_w, int canvas_h);

bool vg_app_init(const vg_app_desc *desc);
void vg_app_event(const vg_event *ev);
/* Advances by dt seconds and renders. Returns the canvas to present. */
const vg_surface *vg_app_frame(float dt);
void vg_app_audio(int16_t *stereo_out, int frames);
bool vg_app_running(void);
void vg_app_shutdown(void);

#endif
