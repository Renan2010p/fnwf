/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — animatronic AI.
 */
#include "fnwf_ai.h"

#define MOVE_INTERVAL 5.0f

static void emit(fnwf_ai *ai, fnwf_ai_event_type type, fnwf_char who, fnwf_loc from, fnwf_loc to)
{
    fnwf_ai_event *e;
    if (ai->event_count >= FNWF_AI_MAX_EVENTS) return;
    e = &ai->events[ai->event_count++];
    e->type = type;
    e->who = who;
    e->from = from;
    e->to = to;
}

void fnwf_ai_init(fnwf_ai *ai, int night, const int *custom)
{
    int levels[FNWF_BOTS];
    bool secret = false;
    float interval;
    vg_memset(ai, 0, sizeof *ai);
    fnwf_night_ai_levels(night, levels);
    if (custom) {
        secret = true;
        for (int i = 0; i < FNWF_BOTS; i++) {
            levels[i] = custom[i];
            if (custom[i] < 40) secret = false;
        }
    } else if (night >= 3 && levels[3] <= 0) {
        levels[3] = 5;
    }
    ai->secret = secret;
    interval = secret ? 1.6f : MOVE_INTERVAL;
    for (int i = 0; i < 3; i++) {
        fnwf_bot *b = &ai->bots[i];
        b->who = (fnwf_char)i;
        b->ai = levels[i];
        b->pos = LOC_STAGE;
        b->prev = LOC_STAGE;
        b->transit = 99.0f;
        b->active = levels[i] > 0;
        b->any_door = secret && i != CHAR_ALICE;
        b->move_interval = interval;
        b->max_stare = secret ? 2.3f : 4.0f;
        /* stagger the first rolls so they don't all move on the same beat */
        b->move_timer = (float)i * 0.37f;
    }
    ai->sonk.ai = levels[3];
    ai->sonk.active = levels[3] > 0;
    ai->sonk.move_interval = secret ? 1.25f : MOVE_INTERVAL;
    ai->sonk.run_duration = secret ? 0.65f : 1.6f;
    ai->sonk.move_timer = 1.1f;
}

void fnwf_ai_set_levels(fnwf_ai *ai, const int levels[FNWF_BOTS], float move_interval)
{
    for (int i = 0; i < 3; i++) {
        ai->bots[i].ai = levels[i];
        ai->bots[i].active = levels[i] > 0;
        ai->bots[i].move_interval = move_interval;
    }
    ai->sonk.ai = levels[3];
    ai->sonk.active = levels[3] > 0;
    ai->sonk.move_interval = move_interval;
}

static fnwf_loc first_next(const fnwf_bot *b, fnwf_loc from)
{
    fnwf_loc next[4];
    int n = fnwf_next_locations(b->who, b->any_door, from, next);
    return n > 0 ? next[0] : LOC_STAGE;
}

static void move_to(fnwf_ai *ai, fnwf_bot *b, fnwf_loc to)
{
    fnwf_loc from = b->pos;
    b->pos = to;
    b->prev = from;
    b->transit = 0.0f;
    b->stare_timer = 0.0f;
    if (from != to) emit(ai, AIE_MOVED, b->who, from, to);
}

static void bot_update(fnwf_ai *ai, fnwf_bot *b, vg_rng *rng, float dt, bool left_closed, bool right_closed,
                       bool mask_on)
{
    if (!b->active || b->attacking) return;
    b->transit += dt;

    /* Alice in the office vent: she stares, and only the mask saves you. */
    if (b->pos == LOC_OFFICE_VENT) {
        b->stare_timer += dt;
        if (b->stare_timer >= (ai->secret ? 2.0f : 3.0f)) {
            if (mask_on) {
                move_to(ai, b, first_next(b, LOC_OFFICE_VENT));
                emit(ai, AIE_ALICE_LEFT, b->who, LOC_OFFICE_VENT, b->pos);
            } else {
                b->attacking = true;
                emit(ai, AIE_ATTACK, b->who, b->pos, b->pos);
            }
        }
        return;
    }
    if (b->pos == LOC_LEFT_DOOR || b->pos == LOC_RIGHT_DOOR) b->stare_timer += dt;

    b->move_timer += dt;
    if (b->move_timer < b->move_interval) return;
    b->move_timer -= b->move_interval;
    if (vg_rng_range(rng, 1, 20) > b->ai) return;

    if (b->pos == LOC_LEFT_DOOR || b->pos == LOC_RIGHT_DOOR) {
        bool shut = b->pos == LOC_LEFT_DOOR ? left_closed : right_closed;
        if (!shut) {
            b->attacking = true;
            emit(ai, AIE_ATTACK, b->who, b->pos, b->pos);
        } else {
            move_to(ai, b, first_next(b, b->pos));
        }
        return;
    }
    {
        fnwf_loc next[4];
        int n = fnwf_next_locations(b->who, b->any_door, b->pos, next);
        if (n > 0) move_to(ai, b, next[vg_rng_range(rng, 0, n - 1)]);
    }
}

static void sonk_update(fnwf_ai *ai, vg_rng *rng, float dt, fnwf_cam watching, bool left_closed)
{
    fnwf_sonk *s = &ai->sonk;
    int ai_level;
    if (!s->active || s->attacking) return;

    if (s->running) {
        s->run_timer += dt;
        if (s->run_timer >= s->run_duration) {
            s->running = false;
            if (!left_closed) {
                s->attacking = true;
                emit(ai, AIE_ATTACK, CHAR_SONK, LOC_LEFT_DOOR, LOC_LEFT_DOOR);
            } else {
                /* Fix over the original: he used to give up silently. Now the
                 * door holds, he bangs on it and that costs power. */
                s->knocks++;
                emit(ai, AIE_SONK_KNOCK, CHAR_SONK, LOC_LEFT_DOOR, LOC_COVE);
                s->stage = vg_rng_range(rng, 0, 1);
                s->move_timer = 0.0f;
            }
        }
        return;
    }

    s->move_timer += dt;
    if (s->move_timer < s->move_interval) return;
    s->move_timer -= s->move_interval;

    ai_level = s->ai;
    if (watching == CAM_COVE) ai_level -= 7; /* hates being watched */
    if (vg_rng_range(rng, 1, 20) > ai_level) return;

    if (s->stage < 3) {
        s->stage++;
    } else {
        s->running = true;
        s->run_timer = 0.0f;
        emit(ai, AIE_SONK_RUN, CHAR_SONK, LOC_COVE, LOC_WEST_HALL);
    }
}

void fnwf_ai_update(fnwf_ai *ai, vg_rng *rng, float dt, fnwf_cam watching, bool left_closed, bool right_closed,
                    bool mask_on)
{
    ai->event_count = 0;
    for (int i = 0; i < 3; i++) bot_update(ai, &ai->bots[i], rng, dt, left_closed, right_closed, mask_on);
    sonk_update(ai, rng, dt, watching, left_closed);
}

int fnwf_ai_at(const fnwf_ai *ai, fnwf_loc loc)
{
    for (int i = 0; i < 3; i++)
        if (ai->bots[i].active && !ai->bots[i].attacking && ai->bots[i].pos == loc) return i;
    return -1;
}

uint32_t fnwf_ai_on_cam(const fnwf_ai *ai, fnwf_cam cam)
{
    uint32_t mask = 0;
    for (int i = 0; i < 3; i++)
        if (ai->bots[i].active && (int)ai->bots[i].pos == (int)cam) mask |= 1u << i;
    /* inactive animatronics still stand on the stage, like props */
    if (cam == CAM_STAGE)
        for (int i = 0; i < 3; i++)
            if (!ai->bots[i].active) mask |= 1u << i;
    if (cam == CAM_COVE && !ai->sonk.running && !ai->sonk.attacking) mask |= 1u << CHAR_SONK;
    if (cam == CAM_WEST_HALL && ai->sonk.running) mask |= 1u << CHAR_SONK;
    return mask;
}

int fnwf_ai_attacker(const fnwf_ai *ai)
{
    for (int i = 0; i < 3; i++)
        if (ai->bots[i].attacking) return i;
    if (ai->sonk.attacking) return CHAR_SONK;
    return -1;
}
