/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — the vg_app contract: start-up, frame loop, state machine.
 */
#include "fnwf.h"
#include "vg_gpu.h"
#include "fnwf_night.h"
#include "fnwf_ui.h"

fnwf_game *FG;

static const fnwf_state *const g_states[ST_COUNT] = {
    &st_splash, &st_warning, &st_loading, &st_menu,     &st_options,  &st_chat,   &st_custom,
    &st_night,  &st_sixam,   &st_paycheck, &st_newspaper, &st_gameover, &st_extras,
};

static uint32_t g_frame;

uint32_t fnwf_frame_seed(void) { return vg_hash32(g_frame * 2654435761u); }

static void host_log(void *user, const char *msg)
{
    VG_UNUSED(user);
    if (FG && FG->host->log) FG->host->log(FG->host->user, msg);
}

size_t vg_app_memory_hint(int canvas_w, int canvas_h)
{
    size_t frame = (size_t)canvas_w * (size_t)canvas_h * 4u;
    /* canvas + two 1.6x panorama layers + font, sounds and slack */
    return frame + frame * 2u * 17u / 10u + 10u * 1024u * 1024u;
}

/* ── state machine ──────────────────────────────────────────────────── */

static void enter(fnwf_state_id id)
{
    FG->state = id;
    vg_log("state: %s", g_states[id]->name);
    if (g_states[id]->enter) g_states[id]->enter();
}

void fnwf_goto(fnwf_state_id id)
{
    if (FG->switching) return;
    FG->next_state = id;
    FG->switching = true;
    FG->fade_speed = 2.8f;
}

void fnwf_goto_now(fnwf_state_id id)
{
    if (g_states[FG->state]->leave) g_states[FG->state]->leave();
    FG->switching = false;
    FG->fade = 1.0f;
    enter(id);
}

/* "night:3", "custom", "arcade", "menu", "sixam:5", "chat:2", "gameover", "extras" */
static fnwf_state_id parse_boot(const char *b)
{
    int num = 1;
    const char *colon = b;
    while (*colon && *colon != ':') colon++;
    if (*colon == ':') {
        num = 0;
        for (const char *p = colon + 1; *p >= '0' && *p <= '9'; p++) num = num * 10 + (*p - '0');
    }
    FG->args.night = VG_CLAMP(num, 1, 7);
    FG->args.mode = MODE_STORY;
    if (!vg_strncmp(b, "night", 5)) return ST_NIGHT;
    if (!vg_strncmp(b, "customize", 9)) return ST_CUSTOM;
    if (!vg_strncmp(b, "custom", 6)) {
        static const int ai[FNWF_BOTS] = {20, 20, 20, 20};
        vg_memcpy(FG->progress.custom_ai, ai, sizeof ai);
        FG->args.mode = MODE_CUSTOM;
        FG->args.night = FNWF_CUSTOM_NIGHT;
        return ST_NIGHT;
    }
    if (!vg_strncmp(b, "arcade", 6)) {
        FG->args.mode = MODE_ARCADE;
        return ST_NIGHT;
    }
    if (!vg_strncmp(b, "sixam", 5)) return ST_SIXAM;
    if (!vg_strncmp(b, "chat", 4)) return ST_CHAT;
    if (!vg_strncmp(b, "gameover", 8)) return ST_GAMEOVER;
    if (!vg_strncmp(b, "news", 4)) {
        FG->args.won = num == 1;
        return ST_NEWSPAPER;
    }
    if (!vg_strncmp(b, "pay", 3)) return ST_PAYCHECK;
    if (!vg_strncmp(b, "extras", 6)) return ST_EXTRAS;
    if (!vg_strncmp(b, "options", 7)) return ST_OPTIONS;
    if (!vg_strncmp(b, "warning", 7)) return ST_WARNING;
    if (!vg_strncmp(b, "loading", 7)) return ST_LOADING;
    return ST_MENU;
}

/* ── vg_app ─────────────────────────────────────────────────────────── */

bool vg_app_init(const vg_app_desc *d)
{
    vg_arena arena;
    int upscale;
    if (!d || !d->host || !d->memory) return false;
    vg_arena_init(&arena, d->memory, d->memory_size);
    FG = VG_NEW(&arena, fnwf_game);
    if (!FG) return false;
    FG->perm = arena;
    FG->host = d->host;
    FG->caps = d->caps;
    FG->platform = d->platform ? d->platform : "?";
    vg_log_set_sink(host_log, NULL);
    vg_log("FNWF Classic %s — Vigia %s on %s, canvas %dx%d", FNWF_VERSION, VG_VERSION_STRING, FG->platform, d->canvas_w,
           d->canvas_h);

    if (!vg_surface_alloc_target(&FG->canvas, &FG->perm, d->canvas_w, d->canvas_h)) return false;
    vg_target(&FG->canvas, VW, VH);
    vg_clear(VG_BLACK);
    vg_input_init(d->canvas_w, d->canvas_h, VW, VH);
    vg_rng_seed(&FG->rng, d->seed, 0x464E5746u);

    upscale = d->canvas_h >= 900 ? 8 : (d->canvas_h >= 560 ? 6 : 4);
    if (!vg_font_build_pixel(&FG->font, &FG->perm, upscale)) {
        vg_log("init: font build failed");
        return false;
    }
    vg_text_font(&FG->font);

    vg_audio_init(d->audio_rate);
    if (!fnwf_sfx_init(&FG->perm, (uint32_t)d->seed)) {
        vg_log("init: sound synthesis failed (not enough memory?)");
        return false;
    }

    fnwf_settings_load();
    fnwf_progress_load();
    fnwf_suspend_load();
    fnwf_settings_apply();

    if (!fnwf_office_init(&FG->perm, d->canvas_w, d->canvas_h, FG->settings.high_quality)) {
        vg_log("init: not enough memory for the office");
        return false;
    }
    vg_target(&FG->canvas, VW, VH);
    vg_log("init: %u KiB used of %u KiB", (unsigned)(FG->perm.used / 1024u), (unsigned)(FG->perm.size / 1024u));

    FG->running = true;
    FG->fade = 1.0f;
    FG->fade_speed = 2.0f;
    FG->state = ST_SPLASH;
    enter(d->boot && d->boot[0] ? parse_boot(d->boot) : ST_SPLASH);
    return true;
}

void vg_app_event(const vg_event *ev)
{
    if (!FG) return;
    vg_input_event(ev);
    if (ev->type == VG_EV_QUIT) FG->running = false;
    if (ev->type == VG_EV_FOCUS_LOST) fnwf_night_focus_lost();
}

static void draw_toasts(float dt)
{
    for (int i = 0; i < FG->toast_count; i++) {
        float t = FG->toast_t[i];
        float in = vg_ease_out_cubic(vg_saturate(t * 3.0f)) * (1.0f - vg_ease_out_cubic(vg_saturate((t - 3.6f) * 3.0f)));
        int w = 380, h = 74;
        int x = VW - (int)((float)(w + 20) * in), y = 20 + i * (h + 10);
        if (i == 0) FG->toast_t[i] += dt; /* one at a time */
        fnwf_panel(x, y, w, h, VG_RGBA(16, 18, 24, 235), VG_RGB(255, 210, 80));
        vg_text("★", x + 34, y + h / 2, 34, VG_RGB(255, 210, 80), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
        vg_text(T(S_UNLOCKED), x + 66, y + 22, 15, VG_RGB(255, 210, 80), VG_ALIGN_MIDDLE);
        vg_text(T(fnwf_ach_title((fnwf_ach)FG->toast_ach[i])), x + 66, y + 48, 20, VG_WHITE, VG_ALIGN_MIDDLE);
        if (i == 0 && t > 4.0f) {
            for (int k = 1; k < FG->toast_count; k++) {
                FG->toast_ach[k - 1] = FG->toast_ach[k];
                FG->toast_t[k - 1] = FG->toast_t[k];
            }
            FG->toast_count--;
            break;
        }
    }
}

const vg_surface *vg_app_frame(float dt)
{
    const fnwf_state *st;
    if (!FG) return NULL;
    if (dt > 0.1f) dt = 0.1f; /* a hitch must not teleport the animatronics */
    if (dt < 0.0f) dt = 0.0f;
    g_frame++;
    FG->time += dt;
    if (dt > 0.0f) FG->fps += (1.0f / dt - FG->fps) * 0.05f;

    st = g_states[FG->state];
    if (st->update) st->update(dt);

    if (FG->switching) {
        FG->fade += dt * FG->fade_speed;
        if (FG->fade >= 1.0f) {
            FG->fade = 1.0f;
            if (st->leave) st->leave();
            FG->switching = false;
            enter(FG->next_state);
        }
    } else {
        FG->fade = vg_maxf(0.0f, FG->fade - dt * 2.2f);
    }

    vg_target(&FG->canvas, VW, VH);
    st = g_states[FG->state];
    if (st->draw) st->draw();
    if (FG->fade > 0.0f) vg_rect_fill(0, 0, VW, VH, VG_RGBA(0, 0, 0, (int)(255.0f * FG->fade)));
    draw_toasts(dt);
    if (FG->settings.show_fps) {
        char buf[32];
        vg_fmt(buf, sizeof buf, "%d FPS", (int)(FG->fps + 0.5f));
        vg_text(buf, VW - 12, VH - 24, 16, VG_RGB(130, 255, 170), VG_ALIGN_RIGHT);
    }
    vg_input_end_frame(dt);
    return &FG->canvas;
}

void vg_app_audio(int16_t *out, int frames) { vg_audio_mix(out, frames); }

bool vg_app_running(void) { return FG && FG->running; }

void vg_app_shutdown(void)
{
    if (!FG) return;
    if (g_states[FG->state]->leave) g_states[FG->state]->leave();
    fnwf_settings_save();
    fnwf_progress_save();
    vg_audio_stop_all();
    FG = NULL;
}

void fnwf_quit(void)
{
    FG->running = false;
    if (FG->host->request_quit) FG->host->request_quit(FG->host->user);
}
