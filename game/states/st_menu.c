/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — main menu (with the "More..." page of the original).
 */
#include "../fnwf_ui.h"

typedef enum act {
    A_NEW,
    A_RESUME,
    A_CONTINUE,
    A_NIGHT6,
    A_MORE,
    A_OPTIONS,
    A_QUIT,
    A_EXTRAS,
    A_CUSTOM,
    A_ARCADE,
    A_ACHIEVEMENTS,
    A_BACK
} act;

static struct {
    act acts[12];
    char labels[12][64];
    int count;
    fnwf_list list;
    float t;
    fnwf_char who;
    float glitch;
} M;

static void add(act a, const char *label)
{
    if (M.count >= 12) return;
    M.acts[M.count] = a;
    vg_strlcpy(M.labels[M.count], label, sizeof M.labels[0]);
    M.count++;
}

static void build(void)
{
    const fnwf_progress *p = &FG->progress;
    M.count = 0;
    if (!FG->menu_more) {
        add(A_NEW, T(S_NEW_GAME));
        if (FG->suspend.valid) {
            char b[64];
            vg_fmt(b, sizeof b, "%s (%s %d)", T(S_RESUME_NIGHT), T(S_NIGHT), FG->suspend.night);
            add(A_RESUME, b);
        }
        if (p->seen_story || p->completed_nights > 0) {
            char b[64];
            vg_fmt(b, sizeof b, "%s (%s %d)", T(S_CONTINUE), T(S_NIGHT), VG_MIN(p->completed_nights + 1, 5));
            add(A_CONTINUE, b);
        }
        if (p->completed_nights >= 5) {
            char b[64];
            vg_fmt(b, sizeof b, "%s 6", T(S_NIGHT_UP));
            add(A_NIGHT6, b);
        }
        add(A_MORE, T(S_MORE));
        add(A_OPTIONS, T(S_OPTIONS));
        if (FG->caps & VG_CAP_QUIT) add(A_QUIT, T(S_QUIT));
    } else {
        if (p->completed_nights >= 5) {
            add(A_EXTRAS, T(S_EXTRAS));
            add(A_CUSTOM, T(S_CUSTOM_NIGHT));
        }
        add(A_ARCADE, T(S_ARCADE));
        add(A_ACHIEVEMENTS, T(S_ACHIEVEMENTS));
        add(A_BACK, T(S_BACK));
    }
    fnwf_list_init(&M.list, M.count, FG->menu_sel);
}

static void enter(void)
{
    M.t = 0.0f;
    M.who = (fnwf_char)vg_rng_range(&FG->rng, 0, 3);
    build();
    fnwf_loop(SFX_MENU_AMBIENT, CH_MENU, 0.9f, VG_BUS_MUSIC);
}

static void start_story(int night)
{
    FG->args.night = night;
    FG->args.mode = MODE_STORY;
    FG->args.resume = false;
    FG->args.transition = false;
    fnwf_goto(ST_CHAT);
}

static void activate(act a)
{
    FG->menu_sel = M.list.sel;
    switch (a) {
    case A_NEW:
        fnwf_suspend_clear();
        start_story(1);
        break;
    case A_RESUME:
        FG->args.night = FG->suspend.night;
        FG->args.mode = MODE_STORY;
        FG->args.resume = true;
        FG->args.after = ST_NIGHT;
        fnwf_goto(ST_LOADING);
        break;
    case A_CONTINUE: start_story(VG_MIN(FG->progress.completed_nights + 1, 5)); break;
    case A_NIGHT6: start_story(6); break;
    case A_MORE:
    case A_BACK:
        FG->menu_more = a == A_MORE;
        FG->menu_sel = 0;
        build();
        break;
    case A_OPTIONS: fnwf_goto(ST_OPTIONS); break;
    case A_QUIT: fnwf_quit(); break;
    case A_EXTRAS:
        FG->args.tab = 0;
        fnwf_goto(ST_EXTRAS);
        break;
    case A_ACHIEVEMENTS:
        FG->args.tab = 3;
        fnwf_goto(ST_EXTRAS);
        break;
    case A_CUSTOM: fnwf_goto(ST_CUSTOM); break;
    case A_ARCADE:
        FG->args.mode = MODE_ARCADE;
        FG->args.night = 1;
        FG->args.resume = false;
        FG->args.after = ST_NIGHT;
        fnwf_goto(ST_LOADING);
        break;
    }
}

static void update(float dt)
{
    int hit;
    M.t += dt;
    if (M.glitch > 0.0f)
        M.glitch -= dt;
    else if (vg_rng_chance(&FG->rng, dt * 0.12f))
        M.glitch = 0.18f;
    if (FG->switching) return;
    hit = fnwf_list_update(&M.list, 40, 330, 520, 58, dt);
    if (hit >= 0) activate(M.acts[hit]);
    if (ui_back() && FG->menu_more) activate(A_BACK);
}

static void draw(void)
{
    fnwf_look look;
    vg_clear(VG_RGB(4, 5, 9));
    /* the animatronic staring from the right */
    vg_memset(&look, 0, sizeof look);
    look.t = M.t;
    look.light = 0.32f + 0.08f * vg_sinf(M.t * 0.7f);
    look.twitch = M.glitch > 0.0f ? 1.0f : 0.0f;
    look.jaw = M.glitch > 0.0f ? 0.7f : 0.0f;
    vg_glow(VW - 330, 320, 420, 380, VG_RGBA(60, 80, 140, 40), true);
    fnwf_draw_head(M.who, VW - 680, 40 + (int)(vg_sinf(M.t * 0.8f) * 6.0f), 620, 700, &look);
    vg_gradient_h(VW - 760, 0, 300, VH, VG_RGBA(4, 5, 9, 255), VG_RGBA(4, 5, 9, 0));

    fnwf_text_vhs("FIVE NIGHTS", 58, 58, 58, VG_RGB(224, 240, 224), 0, M.t);
    fnwf_text_vhs("WITH FRIENDS", 58, 124, 58, VG_RGB(224, 240, 224), 0, M.t);
    vg_text_rot(T(S_CLASSIC_EDITION), 470, 208, 22, -8.0f * VG_DEG2RAD,
                VG_RGBA(255, 220, 50, (int)(160.0f + 90.0f * vg_sinf(M.t * 3.0f))), VG_ALIGN_CENTER);
    {
        char b[96];
        vg_fmt(b, sizeof b, "v%s · Vigia %s · %s", FNWF_VERSION, VG_VERSION_STRING, FG->platform);
        vg_text(b, 60, 232, 15, VG_RGBA(130, 160, 200, 220), 0);
    }
    vg_rect_fill(60, 262, 360, 2, VG_RGBA(100, 180, 255, (int)(120.0f + 40.0f * vg_sinf(M.t * 2.0f))));

    fnwf_list_draw_bar(&M.list, 60, 460, 58, VG_RGB(100, 180, 255));
    for (int i = 0; i < M.count; i++) vg_text(M.labels[i], 68, 330 + i * 58, 26, fnwf_list_color(&M.list, i), VG_ALIGN_MIDDLE);

    {
        fnwf_hint h[3];
        h[0].key = "↑↓";
        h[0].pad = HB_DPAD;
        h[0].label = S_HINT_MENU;
        h[1].key = "ENTER";
        h[1].pad = HB_A;
        h[1].label = S_HINT_CONFIRM;
        h[2].key = "ESC";
        h[2].pad = HB_B;
        h[2].label = S_HINT_BACK;
        fnwf_hints(h, FG->menu_more ? 3 : 2, VH - 36);
    }
    vg_fx_post(&(vg_post){0, 0.45f, 0.03f, 18, fnwf_frame_seed()});
    if (M.glitch > 0.0f && !FG->settings.reduce_flashes) vg_fx_tear(vg_rng_range(&FG->rng, 0, VH - 100), 90, 20, fnwf_frame_seed());
}

static void leave(void) {}

const fnwf_state st_menu = {"menu", enter, update, draw, leave};
