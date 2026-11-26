/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — the night screen: runs fnwf_night, a pause menu, and
 * routes the outcome (6 AM, game over, arcade results).
 */
#include "../fnwf_night.h"
#include "../fnwf_ui.h"

enum { P_RESUME, P_RESTART, P_SAVE_QUIT, P_QUIT };

static struct {
    fnwf_night n;
    bool paused;
    fnwf_list list;
    int acts[4];
    int act_count;
    bool done;
} S;

static void open_pause(void)
{
    if (S.paused || S.n.js_active) return;
    S.paused = true;
    S.act_count = 0;
    S.acts[S.act_count++] = P_RESUME;
    if (S.n.mode != MODE_ARCADE) S.acts[S.act_count++] = P_RESTART;
    if (S.n.mode == MODE_STORY && !S.n.power_out) S.acts[S.act_count++] = P_SAVE_QUIT;
    S.acts[S.act_count++] = P_QUIT;
    fnwf_list_init(&S.list, S.act_count, 0);
    fnwf_night_audio(&S.n, false);
    fnwf_musicbox_stop();
    vg_audio_pause(false);
}

static void close_pause(void)
{
    S.paused = false;
    fnwf_night_audio(&S.n, true);
    if (S.n.power_out && S.n.po_phase == 1) fnwf_musicbox_start();
}

static void enter(void)
{
    vg_memset(&S, 0, sizeof S);
    fnwf_loop_stop(CH_MENU);
    if (FG->args.resume && FG->suspend.valid) {
        fnwf_night_restore(&S.n, &FG->suspend);
        fnwf_suspend_clear(); /* a saved night can be resumed once */
    } else {
        fnwf_night_start(&S.n, FG->args.night, FG->args.mode, FG->progress.custom_ai);
    }
    fnwf_night_audio(&S.n, true);
}

static void leave(void)
{
    fnwf_night_audio(&S.n, false);
    fnwf_musicbox_stop();
}

static bool cheating(void) { return S.n.cheat_power || S.n.cheat_fast; }

static void on_won(void)
{
    fnwf_progress *p = &FG->progress;
    if (!cheating()) {
        if (S.n.mode == MODE_STORY) {
            if (S.n.night >= 1) fnwf_unlock(ACH_N1);
            if (S.n.night >= 5) fnwf_unlock(ACH_N5);
            if (S.n.night >= 6) fnwf_unlock(ACH_N6);
        } else if (S.n.mode == MODE_CUSTOM) {
            bool all20 = true;
            for (int i = 0; i < FNWF_BOTS; i++)
                if (p->custom_ai[i] < 20) all20 = false;
            if (all20) fnwf_unlock(ACH_N7);
            if (S.n.ai.secret) fnwf_unlock(ACH_DICTATOR);
        }
        if (S.n.won_in_dark) fnwf_unlock(ACH_DARK);
    }
    if (S.n.mode == MODE_STORY && S.n.night > p->completed_nights) p->completed_nights = VG_MIN(S.n.night, 6);
    p->seen_story = true;
    fnwf_progress_save();
    FG->args.night = S.n.night;
    FG->args.mode = S.n.mode;
    fnwf_goto(ST_SIXAM);
}

static void on_died(void)
{
    FG->args.night = S.n.night;
    FG->args.mode = S.n.mode;
    FG->args.killer = S.n.killer;
    FG->args.score = S.n.t;
    if (S.n.mode == MODE_ARCADE && S.n.t > FG->progress.arcade_best) {
        FG->progress.arcade_best = S.n.t;
        fnwf_progress_save();
    }
    fnwf_goto(ST_GAMEOVER);
}

static void pause_menu_update(float dt)
{
    int hit = fnwf_list_update(&S.list, VW / 2 - 220, 330, 440, 56, dt);
    if (ui_back() || vg_pad_pressed(VG_PAD_START)) {
        close_pause();
        return;
    }
    if (hit < 0) return;
    switch (S.acts[hit]) {
    case P_RESUME: close_pause(); break;
    case P_RESTART:
        fnwf_night_start(&S.n, S.n.night, S.n.mode, FG->progress.custom_ai);
        close_pause();
        break;
    case P_SAVE_QUIT:
        fnwf_night_capture(&S.n, &FG->suspend);
        fnwf_suspend_save();
        S.done = true;
        fnwf_goto(ST_MENU);
        break;
    case P_QUIT:
        S.done = true;
        fnwf_goto(ST_MENU);
        break;
    }
}

static void update(float dt)
{
    if (S.paused) {
        if (!FG->switching) pause_menu_update(dt);
        return;
    }
    fnwf_night_update(&S.n, dt, !FG->switching);
    if (FG->switching || S.done) return;
    if (vg_key_pressed(VG_KEY_ESCAPE) || vg_key_pressed(VG_KEY_P) || vg_pad_pressed(VG_PAD_START)) {
        open_pause();
        return;
    }
    if (S.n.result == NR_WON) {
        S.done = true;
        on_won();
    } else if (S.n.result == NR_DIED) {
        S.done = true;
        on_died();
    }
}

static void draw(void)
{
    fnwf_night_draw(&S.n);
    if (S.paused) {
        static const fnwf_str labels[4] = {S_RESUME, S_RESTART_NIGHT, S_SAVE_QUIT, S_QUIT_MENU};
        vg_rect_fill(0, 0, VW, VH, VG_RGBA(0, 0, 0, 170));
        fnwf_text_vhs(T(S_PAUSED), VW / 2, 220, 56, VG_WHITE, VG_ALIGN_CENTER | VG_ALIGN_MIDDLE, FG->time);
        fnwf_list_draw_bar(&S.list, VW / 2 - 200, 400, 56, VG_RGB(100, 180, 255));
        for (int i = 0; i < S.act_count; i++)
            vg_text(T(labels[S.acts[i]]), VW / 2, 330 + i * 56, 26, fnwf_list_color(&S.list, i), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    }
}

void fnwf_night_focus_lost(void)
{
    if (FG->state == ST_NIGHT && !S.done) open_pause();
}

const fnwf_state st_night = {"night", enter, update, draw, leave};
