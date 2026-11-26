/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — one night in the office.
 *
 * Rules (faithful to the original Classic Edition, with fixes):
 *  - A night lasts 6 in-game hours of 60 s (30 s with Fast Nights).
 *  - Power drains 0.12 %/s times a multiplier for 1..5 usage bars: doors,
 *    hall lights, the vent light and the monitor each add a bar.
 *  - Out of power: everything opens, Cedro plays his music box at the left
 *    door, then attacks — unless 6 AM arrives first (the clock keeps going).
 *  - The mask uses oxygen (5.5 %/s) and recovers it when off (8 %/s).
 *  - Sonk hitting a closed door costs 2 % + 3 % per previous knock.
 */
#include "fnwf_night.h"
#include "fnwf_ui.h"

#define HOUR_SECONDS 60.0f
#define BASE_DRAIN 0.12f
#define OXY_DOWN 5.5f
#define OXY_UP 8.0f
#define JUMPSCARE_TIME 1.35f
#define ARCADE_RAMP 30.0f

static const float g_drain_mul[5] = {1.0f, 1.55f, 2.35f, 3.4f, 4.8f};

/* ── setup ──────────────────────────────────────────────────────────── */

void fnwf_night_start(fnwf_night *n, int night, fnwf_night_mode mode, const int *custom_ai)
{
    vg_memset(n, 0, sizeof *n);
    n->night = night;
    n->mode = mode;
    n->cheat_power = FG->progress.cheat_power;
    n->cheat_fast = FG->progress.cheat_fast;
    n->duration = HOUR_SECONDS * 6.0f * (n->cheat_fast ? 0.5f : 1.0f);
    n->hour = 12;
    n->power = 100.0f;
    n->oxygen = 100.0f;
    n->cam = CAM_STAGE;
    n->drain_mul = 1.0f;
    n->hover_button = OB_NONE;
    n->killer = -1;
    if (mode == MODE_ARCADE) {
        static const int start[FNWF_BOTS] = {3, 2, 0, 0};
        fnwf_ai_init(&n->ai, 1, NULL);
        fnwf_ai_set_levels(&n->ai, start, 5.0f);
        n->move_interval = 5.0f;
    } else {
        fnwf_ai_init(&n->ai, night, mode == MODE_CUSTOM ? custom_ai : NULL);
    }
    fnwf_office_rebuild();
}

void fnwf_night_restore(fnwf_night *n, const fnwf_suspend *s)
{
    fnwf_night_start(n, s->night, MODE_STORY, NULL);
    n->t = vg_clampf(s->time, 0.0f, n->duration - 1.0f);
    n->power = vg_clampf(s->power, 1.0f, 100.0f);
    n->oxygen = s->oxygen;
    n->ai.sonk.stage = s->sonk_stage;
    n->ai.sonk.knocks = s->sonk_knocks;
    for (int i = 0; i < 3; i++) n->ai.bots[i].pos = s->pos[i];
}

void fnwf_night_capture(const fnwf_night *n, fnwf_suspend *s)
{
    vg_memset(s, 0, sizeof *s);
    s->valid = n->mode == MODE_STORY && !n->power_out && !n->js_active;
    s->night = n->night;
    s->time = n->t;
    s->power = n->power;
    s->oxygen = n->oxygen;
    s->sonk_stage = n->ai.sonk.stage;
    s->sonk_knocks = n->ai.sonk.knocks;
    for (int i = 0; i < 3; i++) s->pos[i] = n->ai.bots[i].pos;
}

void fnwf_night_audio(fnwf_night *n, bool on)
{
    if (!on) {
        fnwf_loop_stop(CH_AMBIENT);
        fnwf_loop_stop(CH_BUZZ);
        fnwf_loop_stop(CH_STATIC);
        fnwf_loop_stop(CH_BREATH);
        return;
    }
    if (!n->power_out) fnwf_loop(SFX_AMBIENT, CH_AMBIENT, 0.8f, VG_BUS_MUSIC);
}

/* ── helpers ────────────────────────────────────────────────────────── */

static bool mon_full(const fnwf_night *n) { return n->mon_open && n->mon_anim >= 0.99f; }
static bool mon_visible(const fnwf_night *n) { return n->mon_anim > 0.01f; }
static bool mask_busy(const fnwf_night *n) { return n->mask || n->mask_anim > 0.01f; }

static vg_rect bar_mask(void) { return vg_rect_make(VW / 2 - 316, VH - 34, 300, 28); }
static vg_rect bar_monitor(void) { return vg_rect_make(VW / 2 + 16, VH - 34, 300, 28); }

static void toggle_monitor(fnwf_night *n)
{
    if (n->power_out) return;
    if (mask_busy(n)) {
        /* lifting the monitor takes the mask off in one move */
        n->mask = false;
        fnwf_sfx(SFX_MASK_OFF, 0.8f, 0.0f);
    }
    n->mon_open = !n->mon_open;
    if (n->mon_open) n->cam_static = 0.3f;
    fnwf_sfx(SFX_BLIP, 0.7f, 0.0f);
}

static void toggle_mask(fnwf_night *n)
{
    if (n->power_out || mon_visible(n)) return;
    if (!n->mask && n->oxygen < 8.0f) return; /* need some air first */
    n->mask = !n->mask;
    fnwf_sfx(n->mask ? SFX_MASK_ON : SFX_MASK_OFF, 0.9f, 0.0f);
}

static void switch_cam(fnwf_night *n, fnwf_cam c)
{
    if (c == CAM_NONE || c == n->cam) return;
    n->cam = c;
    n->cam_static = 0.3f;
    fnwf_sfx(SFX_BLIP, 0.6f, 0.0f);
}

static void press_button(fnwf_night *n, fnwf_office_button b)
{
    int side;
    if (n->power_out || b == OB_NONE) return;
    switch (b) {
    case OB_DOOR_L:
    case OB_DOOR_R:
        side = b == OB_DOOR_L ? SIDE_L : SIDE_R;
        n->door[side] = !n->door[side];
        fnwf_sfx(SFX_DOOR, 0.9f, side == SIDE_L ? -0.8f : 0.8f);
        break;
    case OB_LIGHT_L:
    case OB_LIGHT_R:
        side = b == OB_LIGHT_L ? SIDE_L : SIDE_R;
        n->light[side] = !n->light[side];
        if (n->light[side]) n->light[!side] = false; /* one hall at a time */
        fnwf_sfx(SFX_CLICK, 0.8f, side == SIDE_L ? -0.7f : 0.7f);
        if (n->light[side] && fnwf_ai_at(&n->ai, side == SIDE_L ? LOC_LEFT_DOOR : LOC_RIGHT_DOOR) >= 0)
            fnwf_sfx(SFX_STINGER, 1.0f, side == SIDE_L ? -0.6f : 0.6f);
        break;
    case OB_VENT_LIGHT:
        n->vent_light = !n->vent_light;
        fnwf_sfx(SFX_CLICK, 0.8f, 0.0f);
        if (n->vent_light && fnwf_ai_at(&n->ai, LOC_OFFICE_VENT) >= 0) fnwf_sfx(SFX_STINGER, 1.0f, 0.0f);
        break;
    default: break;
    }
}

static fnwf_cam cam_for_key(void)
{
    static const fnwf_cam keys[10] = {CAM_VENT,      CAM_STAGE,     CAM_DINING,  CAM_BACKSTAGE,   CAM_WEST_HALL,
                                      CAM_WEST_CORNER, CAM_SUPPLY, CAM_EAST_HALL, CAM_EAST_CORNER, CAM_COVE};
    int d = vg_digit_pressed();
    return d >= 0 ? keys[d] : CAM_NONE;
}

/* ── input ──────────────────────────────────────────────────────────── */

static void handle_input(fnwf_night *n, float dt)
{
    int px = vg_pointer_x(), py = vg_pointer_y();
    bool pad = vg_last_device() == VG_DEVICE_PAD;

    /* look around */
    if (!mon_visible(n)) {
        float dir = 0.0f;
        if (!pad && vg_last_device() != VG_DEVICE_KEYBOARD) {
            if (px < VW / 2 - 210) dir = -1.0f;
            if (px > VW / 2 + 210) dir = 1.0f;
            /* faster near the very edge */
            if (px < 90 || px > VW - 90) dir *= 1.6f;
        }
        if (vg_key_down(VG_KEY_LEFT)) dir = -1.0f;
        if (vg_key_down(VG_KEY_RIGHT)) dir = 1.0f;
        {
            float sx = vg_pad_axis_value(VG_AXIS_LX) + vg_pad_axis_value(VG_AXIS_RX);
            if (sx != 0.0f) dir = vg_clampf(sx, -1.0f, 1.0f) * 1.3f;
        }
        n->pan = vg_clampf(n->pan + dir * 1.25f * dt, -1.0f, 1.0f);
    }

    /* keyboard / pad */
    if (vg_key_pressed(VG_KEY_SPACE) || vg_key_pressed(VG_KEY_TAB) || vg_pad_pressed(VG_PAD_Y) || vg_pad_pressed(VG_PAD_RT))
        toggle_monitor(n);
    if (vg_key_pressed(VG_KEY_X) || vg_pad_pressed(VG_PAD_X) || vg_pad_pressed(VG_PAD_LT)) toggle_mask(n);
    if (!mon_visible(n)) {
        if (vg_key_pressed(VG_KEY_Q) || vg_pad_pressed(VG_PAD_LB)) press_button(n, OB_DOOR_L);
        if (vg_key_pressed(VG_KEY_E) || vg_pad_pressed(VG_PAD_RB)) press_button(n, OB_DOOR_R);
        if (vg_key_pressed(VG_KEY_A) || vg_pad_pressed(VG_PAD_LEFT)) press_button(n, OB_LIGHT_L);
        if (vg_key_pressed(VG_KEY_D) || vg_pad_pressed(VG_PAD_RIGHT)) press_button(n, OB_LIGHT_R);
        if (vg_key_pressed(VG_KEY_L) || vg_key_pressed(VG_KEY_S) || vg_pad_pressed(VG_PAD_DOWN)) press_button(n, OB_VENT_LIGHT);
    } else if (mon_full(n)) {
        switch_cam(n, cam_for_key());
        if (vg_pad_pressed(VG_PAD_RB) || vg_pad_pressed(VG_PAD_RIGHT) || vg_key_pressed(VG_KEY_D) || vg_key_pressed(VG_KEY_RIGHT))
            switch_cam(n, (fnwf_cam)((n->cam + 1) % CAM_COUNT));
        if (vg_pad_pressed(VG_PAD_LB) || vg_pad_pressed(VG_PAD_LEFT) || vg_key_pressed(VG_KEY_A) || vg_key_pressed(VG_KEY_LEFT))
            switch_cam(n, (fnwf_cam)((n->cam + CAM_COUNT - 1) % CAM_COUNT));
    }

    /* pointer: hover gestures on the bottom bars (classic), clicks */
    {
        vg_rect m = bar_mask(), c = bar_monitor();
        bool virt = vg_pointer_is_virtual();
        bool in_mask = !virt && px >= m.x && px < m.x + m.w && py >= m.y - 14;
        bool in_mon = !virt && px >= c.x && px < c.x + c.w && py >= c.y - 14;
        if (in_mon && !n->zone_mon && (n->mon_anim <= 0.0f || n->mon_anim >= 1.0f)) toggle_monitor(n);
        if (in_mask && !n->zone_mask && !mon_visible(n) && (n->mask_anim <= 0.0f || n->mask_anim >= 1.0f)) toggle_mask(n);
        n->zone_mon = in_mon;
        n->zone_mask = in_mask;
        if (virt && vg_mouse_pressed(VG_MOUSE_LEFT)) {
            if (vg_rect_contains(c, px, py)) toggle_monitor(n);
            else if (vg_rect_contains(m, px, py)) toggle_mask(n);
        }
    }
    if (vg_mouse_pressed(VG_MOUSE_LEFT)) {
        if (mon_full(n)) {
            switch_cam(n, fnwf_monitor_hit(px, py));
        } else if (!mon_visible(n) && !mask_busy(n)) {
            press_button(n, fnwf_office_hit(n, px, py));
        }
    }
    n->hover_button = (!mon_visible(n) && !n->power_out) ? fnwf_office_hit(n, px, py) : OB_NONE;
}

/* ── simulation ─────────────────────────────────────────────────────── */

static void start_jumpscare(fnwf_night *n, int who)
{
    if (n->js_active) return;
    n->js_active = true;
    n->js_who = who;
    n->js_t = 0.0f;
    n->killer = who;
    n->mon_open = false;
    n->mask = false;
    fnwf_musicbox_stop();
    fnwf_night_audio(n, false);
    vg_audio_stop_all();
    fnwf_sfx(SFX_SCREAM, 1.0f, 0.0f);
}

static void start_power_out(fnwf_night *n)
{
    n->power = 0.0f;
    n->power_out = true;
    n->po_phase = 0;
    n->po_timer = 0.0f;
    n->door[0] = n->door[1] = false;
    n->light[0] = n->light[1] = false;
    n->vent_light = false;
    n->mon_open = false;
    n->mask = false;
    fnwf_night_audio(n, false);
    fnwf_sfx(SFX_POWER_DOWN, 1.0f, 0.0f);
}

static void update_power_out(fnwf_night *n, float dt)
{
    n->po_timer += dt;
    switch (n->po_phase) {
    case 0:
        if (n->po_timer > 3.0f) {
            n->po_phase = 1;
            n->po_timer = 0.0f;
            n->po_target = vg_rng_float(&FG->rng, 5.0f, 15.0f);
            fnwf_musicbox_start();
        }
        break;
    case 1:
        fnwf_musicbox_update(dt);
        if (n->po_timer > n->po_target) {
            fnwf_musicbox_stop();
            n->po_phase = 2;
            n->po_timer = 0.0f;
            n->po_target = vg_rng_float(&FG->rng, 1.0f, 3.0f);
        }
        break;
    default:
        if (n->po_timer > n->po_target) start_jumpscare(n, CHAR_CEDRO);
        break;
    }
}

static void ai_events(fnwf_night *n)
{
    for (int i = 0; i < n->ai.event_count; i++) {
        const fnwf_ai_event *e = &n->ai.events[i];
        switch (e->type) {
        case AIE_MOVED: {
            float pan = fnwf_loc_pan(e->to), close = fnwf_loc_closeness(e->to);
            if (e->who == CHAR_ALICE && (e->to == LOC_VENT || e->to == LOC_OFFICE_VENT)) {
                fnwf_sfx(SFX_VENT, 0.5f + 0.5f * close, 0.0f);
            } else if (close >= 0.5f || vg_rng_chance(&FG->rng, 0.35f)) {
                fnwf_sfx_pitch(SFX_STEP, 0.25f + 0.75f * close, pan, vg_rng_float(&FG->rng, 0.85f, 1.15f));
            }
            if ((e->to == LOC_LEFT_DOOR && n->light[SIDE_L]) || (e->to == LOC_RIGHT_DOOR && n->light[SIDE_R]))
                fnwf_sfx(SFX_STINGER, 1.0f, pan);
            if (n->mon_open && (int)e->from == (int)n->cam) n->cam_static = 0.45f; /* the feed glitches */
        } break;
        case AIE_SONK_RUN: fnwf_sfx(SFX_RUN, 1.0f, -0.8f); break;
        case AIE_SONK_KNOCK:
            fnwf_sfx(SFX_KNOCK, 1.0f, -0.9f);
            if (!n->cheat_power) n->power -= 2.0f + 3.0f * (float)(n->ai.sonk.knocks - 1);
            n->shake = 0.6f;
            n->knock_flash = 1.0f;
            break;
        case AIE_ALICE_LEFT:
            n->blackout = 1.0f;
            fnwf_sfx(SFX_VENT, 0.8f, 0.0f);
            break;
        case AIE_ATTACK: start_jumpscare(n, e->who); break;
        }
    }
}

static void update_arcade(fnwf_night *n)
{
    int lvl = (int)(n->t / ARCADE_RAMP);
    if (lvl > n->level) {
        int levels[FNWF_BOTS];
        n->level = lvl;
        levels[0] = VG_MIN(20, 3 + lvl);
        levels[1] = VG_MIN(20, 2 + lvl);
        levels[2] = VG_MIN(20, VG_MAX(0, lvl - 2));
        levels[3] = VG_MIN(20, VG_MAX(0, lvl - 3));
        n->move_interval = vg_maxf(1.5f, 5.0f - (float)lvl * 0.2f);
        fnwf_ai_set_levels(&n->ai, levels, n->move_interval);
        n->drain_mul = 1.0f + (float)lvl * 0.066f;
        n->hour_banner = 2.5f;
        fnwf_sfx(SFX_HOUR, 0.8f, 0.0f);
    }
    if (n->t >= 300.0f) fnwf_unlock(ACH_ARCADE);
}

void fnwf_night_update(fnwf_night *n, float dt, bool input)
{
    n->fx_t += dt;
    n->shake = vg_maxf(0.0f, n->shake - dt * 1.5f);
    n->knock_flash = vg_maxf(0.0f, n->knock_flash - dt * 3.0f);
    n->hour_banner = vg_maxf(0.0f, n->hour_banner - dt);
    n->blackout = vg_maxf(0.0f, n->blackout - dt * (n->blackout > 0.6f ? 0.5f : 1.8f));
    for (int b = 0; b < OB_COUNT; b++) n->hover_button_t[b] = vg_approachf(n->hover_button_t[b], b == n->hover_button ? 1.0f : 0.0f, dt * 8.0f);

    if (n->result != NR_RUNNING) return;

    if (n->js_active) {
        n->js_t += dt;
        n->shake = 1.0f;
        if (n->js_t >= JUMPSCARE_TIME) n->result = NR_DIED;
        return;
    }

    /* clock (keeps running in the dark, unlike the original) */
    n->t += dt;
    if (n->mode != MODE_ARCADE) {
        int h = (int)(n->t / n->duration * 6.0f);
        int hour = h == 0 ? 12 : h;
        if (hour != n->hour) {
            n->hour = hour;
            n->hour_banner = 2.5f;
            fnwf_sfx(SFX_HOUR, 0.7f, 0.0f);
        }
        if (n->t >= n->duration) {
            n->won_in_dark = n->power_out;
            n->result = NR_WON;
            fnwf_musicbox_stop();
            fnwf_night_audio(n, false);
            vg_audio_stop_all();
            return;
        }
    } else {
        update_arcade(n);
    }

    if (n->power_out) {
        update_power_out(n, dt);
        n->door_anim[0] = vg_approachf(n->door_anim[0], 0.0f, dt * 4.0f);
        n->door_anim[1] = vg_approachf(n->door_anim[1], 0.0f, dt * 4.0f);
        n->mon_anim = vg_approachf(n->mon_anim, 0.0f, dt * 5.0f);
        n->mask_anim = vg_approachf(n->mask_anim, 0.0f, dt * 4.0f);
        /* the animatronics are frozen in the dark; only Cedro's show matters */
        return;
    }

    if (input) handle_input(n, dt);

    /* animations */
    for (int s = 0; s < 2; s++) n->door_anim[s] = vg_approachf(n->door_anim[s], n->door[s] ? 1.0f : 0.0f, dt * 4.0f);
    n->mon_anim = vg_approachf(n->mon_anim, n->mon_open ? 1.0f : 0.0f, dt * 5.0f);
    n->mask_anim = vg_approachf(n->mask_anim, n->mask ? 1.0f : 0.0f, dt * 4.0f);
    n->cam_static = vg_maxf(0.0f, n->cam_static - dt);

    /* oxygen */
    if (n->mask) {
        n->oxygen = vg_maxf(0.0f, n->oxygen - OXY_DOWN * dt);
        if (n->oxygen <= 0.0f) {
            n->mask = false;
            fnwf_sfx(SFX_MASK_OFF, 1.0f, 0.0f);
        }
    } else {
        n->oxygen = vg_minf(100.0f, n->oxygen + OXY_UP * dt);
    }

    /* power */
    n->usage = 1 + (n->door[0] ? 1 : 0) + (n->door[1] ? 1 : 0) + (n->light[0] ? 1 : 0) + (n->light[1] ? 1 : 0) +
               (n->vent_light ? 1 : 0) + (n->mon_open ? 1 : 0);
    if (n->usage > 5) n->usage = 5;
    if (!n->cheat_power) n->power -= BASE_DRAIN * g_drain_mul[n->usage - 1] * n->drain_mul * dt;
    if (n->power <= 0.0f) {
        start_power_out(n);
        return;
    }

    /* animatronics */
    fnwf_ai_update(&n->ai, &FG->rng, dt, mon_full(n) ? n->cam : CAM_NONE, n->door[SIDE_L], n->door[SIDE_R],
                   n->mask && n->mask_anim > 0.5f);
    ai_events(n);
    if (n->js_active) return;

    /* loops */
    fnwf_loop(SFX_AMBIENT, CH_AMBIENT, 0.8f, VG_BUS_MUSIC);
    if (n->light[0] || n->light[1] || n->vent_light)
        fnwf_loop(SFX_LIGHT_BUZZ, CH_BUZZ, 0.5f, VG_BUS_SFX);
    else
        fnwf_loop_stop(CH_BUZZ);
    if (mon_full(n))
        fnwf_loop(SFX_STATIC, CH_STATIC, 0.25f + n->cam_static, VG_BUS_SFX);
    else
        fnwf_loop_stop(CH_STATIC);
    if (n->mask)
        fnwf_loop(SFX_BREATH, CH_BREATH, 0.8f, VG_BUS_SFX);
    else
        fnwf_loop_stop(CH_BREATH);

    /* danger drives the post effects */
    {
        float d = 0.0f;
        if (fnwf_ai_at(&n->ai, LOC_LEFT_DOOR) >= 0) d += 0.22f;
        if (fnwf_ai_at(&n->ai, LOC_RIGHT_DOOR) >= 0) d += 0.22f;
        if (fnwf_ai_at(&n->ai, LOC_OFFICE_VENT) >= 0) d += 0.35f;
        if (n->ai.sonk.running) d += 0.25f;
        if (n->power <= 25.0f) d += 0.15f;
        if (n->oxygen <= 35.0f) d += 0.1f;
        n->danger = vg_approachf(n->danger, vg_saturate(d), dt);
    }
    /* the ceiling lamp stutters now and then (more when someone is close) */
    if (n->lamp_flicker > 0.0f)
        n->lamp_flicker = vg_maxf(0.0f, n->lamp_flicker - dt * 6.0f);
    else if (vg_rng_chance(&FG->rng, dt * (0.08f + n->danger * 0.6f)))
        n->lamp_flicker = 1.0f;
}

/* ── drawing ────────────────────────────────────────────────────────── */

static void draw_mask(const fnwf_night *n)
{
    float e = vg_ease_out_cubic(n->mask_anim);
    int off = (int)((1.0f - e) * (float)-VH);
    float sway = vg_sinf(n->fx_t * 1.6f) * 6.0f;
    int ey = VH / 2 - 30 + off + (int)sway;
    int ex[2] = {VW / 2 - 200, VW / 2 + 200};
    const int rx = 170, ry = 118;
    vg_color mc = VG_RGB(52, 38, 30);
    /* rubber with two eye holes, drawn as row spans */
    for (int y = off; y < off + VH; y += 2) {
        int dy = y - ey;
        int xs[4];
        int k = 0;
        if (dy > -ry && dy < ry) {
            float f = 1.0f - (float)(dy * dy) / (float)(ry * ry);
            int hw = (int)((float)rx * vg_sqrtf(f));
            xs[k++] = ex[0] - hw;
            xs[k++] = ex[0] + hw;
            xs[k++] = ex[1] - hw;
            xs[k++] = ex[1] + hw;
        }
        if (k == 0) {
            vg_rect_fill(0, y, VW, 2, mc);
        } else {
            vg_rect_fill(0, y, xs[0], 2, mc);
            vg_rect_fill(xs[1], y, xs[2] - xs[1], 2, mc);
            vg_rect_fill(xs[3], y, VW - xs[3], 2, mc);
        }
    }
    for (int i = 0; i < 2; i++) {
        for (int r = 0; r < 4; r++) vg_circle_line(ex[i], ey, ry + r, VG_RGBA(20, 12, 8, 160));
    }
    /* stitches and snout */
    for (int i = -5; i <= 5; i++) vg_line(VW / 2 + i * 10 - 4, ey - ry - 30 + (i & 1) * 4, VW / 2 + i * 10 + 4, ey - ry - 22, VG_RGB(90, 70, 50));
    vg_ellipse_fill(VW / 2, ey + ry + 60, 90, 50, VG_RGB(64, 46, 36));
    vg_ellipse_fill(VW / 2 - 28, ey + ry + 64, 12, 9, VG_RGB(20, 12, 10));
    vg_ellipse_fill(VW / 2 + 28, ey + ry + 64, 12, 9, VG_RGB(20, 12, 10));
    /* condensation on the inside of the eye holes */
    if (FG->settings.high_quality) {
        vg_glow(ex[0], ey, rx, ry, VG_RGBA(0, 0, 0, 120), false);
        vg_glow(ex[1], ey, rx, ry, VG_RGBA(0, 0, 0, 120), false);
    }
}

static void draw_jumpscare(const fnwf_night *n)
{
    float p = vg_saturate(n->js_t / JUMPSCARE_TIME);
    fnwf_look look;
    int shake = FG->settings.screen_shake ? (int)(26.0f * (1.0f - p * 0.5f)) : 0;
    int sx = shake ? vg_rng_range(&FG->rng, -shake, shake) : 0;
    int sy = shake ? vg_rng_range(&FG->rng, -shake, shake) : 0;
    int w = (int)(980.0f * (1.0f + p * 0.35f)), h = (int)(860.0f * (1.0f + p * 0.35f));
    vg_clear(VG_RGB(4, 2, 2));
    vg_memset(&look, 0, sizeof look);
    look.t = n->fx_t;
    look.light = 0.9f;
    look.jaw = vg_saturate(p * 3.0f) * (0.75f + 0.25f * vg_sinf(n->js_t * 40.0f));
    look.twitch = 1.0f;
    if (!FG->settings.reduce_flashes && p < 0.08f) vg_clear(VG_RGB(255, 255, 255));
    fnwf_draw_head((fnwf_char)n->js_who, VW / 2 - w / 2 + sx, VH / 2 - h / 2 + 40 + sy, w, h, &look);
    vg_fx_noise(0, 0, VW, VH, 0.12f + p * 0.2f, fnwf_frame_seed());
    if (!FG->settings.reduce_flashes) {
        float s = vg_sinf(n->js_t * 20.0f);
        vg_rect_fill(0, 0, VW, VH, VG_RGBA(200, 0, 0, (int)(80.0f * s * s)));
    }
}

static void draw_hud(const fnwf_night *n)
{
    char buf[96];
    /* clock */
    if (n->mode == MODE_ARCADE) {
        int s = (int)n->t;
        vg_fmt(buf, sizeof buf, "%d:%02d", s / 60, s % 60);
        fnwf_text_shadow(buf, VW - 40, 26, 40, VG_WHITE, VG_ALIGN_RIGHT);
        vg_fmt(buf, sizeof buf, "%s %d", T(S_ARCADE_LEVEL), n->level + 1);
        fnwf_text_shadow(buf, VW - 40, 74, 20, VG_RGB(190, 190, 200), VG_ALIGN_RIGHT);
    } else {
        vg_fmt(buf, sizeof buf, "%d %s", n->hour, T(S_AM));
        fnwf_text_shadow(buf, VW - 40, 22, 44, VG_WHITE, VG_ALIGN_RIGHT);
        if (n->mode == MODE_CUSTOM)
            fnwf_text_shadow(n->ai.secret ? T(S_SECRET_MODE) : T(S_CUSTOM_NIGHT), VW - 40, 76, 20,
                             n->ai.secret ? VG_RGB(255, 90, 90) : VG_RGB(190, 190, 200), VG_ALIGN_RIGHT);
        else {
            vg_fmt(buf, sizeof buf, "%s %d", T(S_NIGHT), n->night);
            fnwf_text_shadow(buf, VW - 40, 76, 20, VG_RGB(190, 190, 200), VG_ALIGN_RIGHT);
        }
    }
    /* power */
    {
        int pct = (int)vg_ceilf(n->power);
        vg_color pc = n->power > 25.0f ? VG_RGB(240, 240, 240) : VG_RGB(255, 90, 80);
        if (n->cheat_power)
            vg_strlcpy(buf, T(S_POWER_INF), sizeof buf);
        else
            vg_fmt_template(buf, sizeof buf, T(S_POWER_LEFT), NULL, VG_MAX(0, pct));
        fnwf_text_shadow(buf, 26, VH - 104, 22, pc, 0);
        fnwf_text_shadow(T(S_USAGE), 26, VH - 72, 18, VG_RGB(200, 200, 210), 0);
        for (int i = 0; i < 5; i++) {
            vg_color c = i < n->usage ? (i < 2 ? VG_RGB(60, 210, 90) : (i < 4 ? VG_RGB(230, 200, 60) : VG_RGB(230, 60, 50)))
                                      : VG_RGB(40, 40, 46);
            vg_rect_fill(104 + i * 18, VH - 76, 12, 22, c);
            vg_rect_line(104 + i * 18, VH - 76, 12, 22, VG_RGB(90, 90, 100));
        }
    }
    /* oxygen */
    if (n->mask || n->oxygen < 100.0f) {
        int x = 26, y = 130, w = 220;
        vg_color c = n->oxygen >= 30.0f ? VG_RGB(100, 200, 255) : VG_RGB(255, 100, 100);
        vg_fmt(buf, sizeof buf, "%s %d%%", T(S_OXYGEN), (int)n->oxygen);
        fnwf_text_shadow(buf, x, y - 24, 16, VG_WHITE, 0);
        vg_rect_fill(x, y, w, 12, VG_RGB(30, 30, 36));
        vg_rect_fill(x, y, (int)((float)w * n->oxygen / 100.0f), 12, c);
        vg_rect_line(x, y, w, 12, VG_RGB(90, 90, 100));
    }
    /* bottom bars */
    if (!n->power_out) {
        vg_rect m = bar_mask(), c = bar_monitor();
        float pulse = 0.5f + 0.5f * vg_sinf(n->fx_t * 4.0f);
        if (!mon_visible(n)) {
            vg_rect_fill(m.x, m.y, m.w, m.h, VG_RGBA(30, 20, 14, 220));
            vg_rect_line(m.x, m.y, m.w, m.h, vg_mix(VG_RGB(140, 90, 40), VG_RGB(240, 170, 80), pulse));
            vg_text(T(S_MASK), m.x + m.w / 2, m.y + m.h / 2, 15, VG_RGB(240, 180, 100), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
        }
        if (!mask_busy(n)) {
            vg_rect_fill(c.x, c.y, c.w, c.h, VG_RGBA(12, 24, 14, 220));
            vg_rect_line(c.x, c.y, c.w, c.h, vg_mix(VG_RGB(40, 140, 70), VG_RGB(120, 255, 160), pulse));
            vg_text(mon_visible(n) ? T(S_CLOSE) : T(S_MONITOR), c.x + c.w / 2, c.y + c.h / 2, 15, VG_RGB(140, 255, 170),
                    VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
        }
    }
    /* hour banner */
    if (n->hour_banner > 0.0f) {
        int a = (int)(255.0f * vg_saturate(n->hour_banner));
        if (n->mode == MODE_ARCADE)
            vg_fmt(buf, sizeof buf, "%s %d", T(S_ARCADE_LEVEL), n->level + 1);
        else
            vg_fmt(buf, sizeof buf, "%d %s", n->hour, T(S_AM));
        vg_text(buf, VW / 2, 120, 36, VG_RGBA(255, 255, 255, a), VG_ALIGN_CENTER | VG_ALIGN_MIDDLE);
    }
}

void fnwf_night_draw(fnwf_night *n)
{
    const fnwf_settings *s = &FG->settings;
    if (n->js_active) {
        draw_jumpscare(n);
        return;
    }
    if (!mon_full(n)) {
        fnwf_office_draw(n);
        /* light spilling from the halls into the room */
        if (s->high_quality && !n->power_out) {
            float side_vis[2];
            side_vis[0] = vg_saturate(-n->pan + 0.2f);
            side_vis[1] = vg_saturate(n->pan + 0.2f);
            for (int i = 0; i < 2; i++) {
                if (!n->light[i]) continue;
                vg_glow(i == 0 ? 0 : VW, VH / 2, 420, 520, VG_RGBA(220, 210, 170, (int)(40.0f * side_vis[i] + 10.0f)), true);
            }
        }
    }
    if (n->mask_anim > 0.01f) draw_mask(n);
    fnwf_monitor_draw(n);

    if (n->ai.secret) {
        float pulse = 0.5f + 0.5f * vg_sinf(n->t * 2.4f);
        vg_rect_fill(0, 0, VW, VH, VG_RGBA(120, 8, 8, (int)(30.0f + 24.0f * pulse)));
    }
    {
        vg_post p;
        vg_memset(&p, 0, sizeof p);
        p.tint = 0; /* the cool tone is baked into the palette */
        p.vignette = s->high_quality ? 0.35f + n->danger * 0.5f : 0.0f;
        p.noise = (s->high_quality ? 0.02f : 0.01f) + n->danger * 0.03f;
        p.scanline_alpha = mon_full(n) ? 0 : (int)(12.0f + n->danger * 20.0f);
        p.seed = fnwf_frame_seed();
        if (!mon_full(n)) vg_fx_post(&p);
    }
    /* someone is at a door: the picture stutters */
    if (!n->power_out && !mon_visible(n)) {
        bool any = fnwf_ai_at(&n->ai, LOC_LEFT_DOOR) >= 0 || fnwf_ai_at(&n->ai, LOC_RIGHT_DOOR) >= 0 ||
                   fnwf_ai_at(&n->ai, LOC_OFFICE_VENT) >= 0;
        float chance = s->reduce_flashes ? 0.015f : 0.06f;
        if (any && vg_rng_chance(&FG->rng, chance))
            vg_rect_fill(0, 0, VW, VH, VG_RGBA(0, 0, 0, s->reduce_flashes ? 60 : vg_rng_range(&FG->rng, 60, 170)));
    }
    if (n->knock_flash > 0.0f && !s->reduce_flashes) vg_rect_fill(0, 0, VW / 3, VH, VG_RGBA(255, 255, 255, (int)(40.0f * n->knock_flash)));
    if (n->blackout > 0.0f) vg_rect_fill(0, 0, VW, VH, VG_RGBA(0, 0, 0, (int)(255.0f * vg_saturate(n->blackout * 1.4f))));
    if (!n->power_out || n->po_phase == 0) draw_hud(n);
}
