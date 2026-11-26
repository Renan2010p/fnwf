/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — settings, progress and the suspended night.
 *
 * Three small files, each wrapped by vg_save (magic + version + CRC32), so a
 * damaged file is ignored instead of crashing or corrupting progress:
 *   settings.dat  "FNWS"   progress.dat  "FNWP"   suspend.dat  "FNWN"
 * New fields are only ever appended; readers stop at the end of the payload
 * and keep defaults for anything missing, so old saves keep loading.
 */
#include "fnwf.h"

#define SETTINGS_FILE "settings.dat"
#define PROGRESS_FILE "progress.dat"
#define SUSPEND_FILE "suspend.dat"
#define FORMAT 1

static bool write_file(const char *name, const char magic[4], const uint8_t *payload, size_t len)
{
    uint8_t out[1024];
    size_t n = vg_save_wrap(out, sizeof out, magic, FORMAT, payload, len);
    if (!n || !FG->host->storage_write) return false;
    return FG->host->storage_write(FG->host->user, name, out, (int)n);
}

static bool read_file(const char *name, const char magic[4], uint8_t *buf, int cap, vg_reader *r)
{
    const uint8_t *payload;
    size_t plen;
    uint16_t ver;
    int n;
    if (!FG->host->storage_read) return false;
    n = FG->host->storage_read(FG->host->user, name, buf, cap);
    if (n <= 0) return false;
    if (!vg_save_unwrap(buf, (size_t)n, magic, &ver, &payload, &plen)) {
        vg_log("save: %s is damaged, ignoring it", name);
        return false;
    }
    vg_reader_init(r, payload, plen);
    return true;
}

/* ── Settings ───────────────────────────────────────────────────────── */

void fnwf_settings_defaults(fnwf_settings *s)
{
    vg_memset(s, 0, sizeof *s);
    s->lang = LANG_PT;
    s->res_w = 1280;
    s->res_h = 720;
    s->vsync = true;
    s->master = 80;
    s->sfx = 100;
    s->music = 70;
    s->high_quality = true;
    s->screen_shake = true;
}

void fnwf_settings_load(void)
{
    uint8_t buf[1024];
    vg_reader r;
    fnwf_settings *s = &FG->settings;
    fnwf_settings_defaults(s);
    if (!read_file(SETTINGS_FILE, "FNWS", buf, sizeof buf, &r)) return;
    {
        int lang = vg_r_u8(&r);
        s->lang = lang < LANG_COUNT ? (fnwf_lang)lang : LANG_PT;
    }
    s->fullscreen = vg_r_bool(&r);
    s->res_w = vg_r_i32(&r);
    s->res_h = vg_r_i32(&r);
    s->vsync = vg_r_bool(&r);
    s->master = VG_CLAMP(vg_r_i32(&r), 0, 100);
    s->sfx = VG_CLAMP(vg_r_i32(&r), 0, 100);
    s->music = VG_CLAMP(vg_r_i32(&r), 0, 100);
    s->high_quality = vg_r_bool(&r);
    s->show_fps = vg_r_bool(&r);
    s->reduce_flashes = vg_r_bool(&r);
    s->screen_shake = vg_r_bool(&r);
    if (r.err) {
        /* truncated by an older version: keep what was read, default the rest */
        vg_log("settings: partial file, using defaults for missing fields");
    }
    if (s->res_w < 320 || s->res_h < 200) {
        s->res_w = 1280;
        s->res_h = 720;
    }
}

void fnwf_settings_save(void)
{
    uint8_t buf[256];
    vg_writer w;
    const fnwf_settings *s = &FG->settings;
    vg_writer_init(&w, buf, sizeof buf);
    vg_w_u8(&w, (uint8_t)s->lang);
    vg_w_bool(&w, s->fullscreen);
    vg_w_i32(&w, s->res_w);
    vg_w_i32(&w, s->res_h);
    vg_w_bool(&w, s->vsync);
    vg_w_i32(&w, s->master);
    vg_w_i32(&w, s->sfx);
    vg_w_i32(&w, s->music);
    vg_w_bool(&w, s->high_quality);
    vg_w_bool(&w, s->show_fps);
    vg_w_bool(&w, s->reduce_flashes);
    vg_w_bool(&w, s->screen_shake);
    if (!w.err) write_file(SETTINGS_FILE, "FNWS", buf, w.len);
}

void fnwf_settings_apply(void)
{
    const fnwf_settings *s = &FG->settings;
    fnwf_set_lang(s->lang);
    vg_audio_master(s->master);
    vg_audio_bus_volume(VG_BUS_SFX, s->sfx);
    vg_audio_bus_volume(VG_BUS_MUSIC, s->music);
    if (FG->host->set_video) FG->host->set_video(FG->host->user, s->res_w, s->res_h, s->fullscreen, s->vsync);
}

/* ── Progress ───────────────────────────────────────────────────────── */

void fnwf_progress_load(void)
{
    uint8_t buf[1024];
    vg_reader r;
    fnwf_progress *p = &FG->progress;
    vg_memset(p, 0, sizeof *p);
    if (!read_file(PROGRESS_FILE, "FNWP", buf, sizeof buf, &r)) return;
    p->completed_nights = VG_CLAMP(vg_r_i32(&r), 0, 6);
    p->seen_story = vg_r_bool(&r);
    p->cheat_power = vg_r_bool(&r);
    p->cheat_fast = vg_r_bool(&r);
    p->secret_unlocked = vg_r_bool(&r);
    p->achievements = vg_r_u32(&r) & ((1u << ACH_COUNT) - 1u);
    p->arcade_best = vg_r_f32(&r);
    for (int i = 0; i < FNWF_BOTS; i++) p->custom_ai[i] = VG_CLAMP(vg_r_i32(&r), 0, 40);
    if (r.err) vg_log("progress: partial file");
}

void fnwf_progress_save(void)
{
    uint8_t buf[256];
    vg_writer w;
    const fnwf_progress *p = &FG->progress;
    vg_writer_init(&w, buf, sizeof buf);
    vg_w_i32(&w, p->completed_nights);
    vg_w_bool(&w, p->seen_story);
    vg_w_bool(&w, p->cheat_power);
    vg_w_bool(&w, p->cheat_fast);
    vg_w_bool(&w, p->secret_unlocked);
    vg_w_u32(&w, p->achievements);
    vg_w_f32(&w, p->arcade_best);
    for (int i = 0; i < FNWF_BOTS; i++) vg_w_i32(&w, p->custom_ai[i]);
    if (!w.err) write_file(PROGRESS_FILE, "FNWP", buf, w.len);
}

/* ── Suspended night ────────────────────────────────────────────────── */

void fnwf_suspend_save(void)
{
    uint8_t buf[256];
    vg_writer w;
    const fnwf_suspend *s = &FG->suspend;
    vg_writer_init(&w, buf, sizeof buf);
    vg_w_bool(&w, s->valid);
    vg_w_i32(&w, s->night);
    vg_w_f32(&w, s->time);
    vg_w_f32(&w, s->power);
    vg_w_f32(&w, s->oxygen);
    vg_w_i32(&w, s->sonk_stage);
    vg_w_i32(&w, s->sonk_knocks);
    for (int i = 0; i < 3; i++) vg_w_str(&w, fnwf_loc_code(s->pos[i]));
    if (!w.err) write_file(SUSPEND_FILE, "FNWN", buf, w.len);
}

void fnwf_suspend_load(void)
{
    uint8_t buf[512];
    vg_reader r;
    fnwf_suspend *s = &FG->suspend;
    vg_memset(s, 0, sizeof *s);
    if (!read_file(SUSPEND_FILE, "FNWN", buf, sizeof buf, &r)) return;
    s->valid = vg_r_bool(&r);
    s->night = VG_CLAMP(vg_r_i32(&r), 1, 6);
    s->time = vg_r_f32(&r);
    s->power = vg_clampf(vg_r_f32(&r), 0.0f, 100.0f);
    s->oxygen = vg_clampf(vg_r_f32(&r), 0.0f, 100.0f);
    s->sonk_stage = VG_CLAMP(vg_r_i32(&r), 0, 3);
    s->sonk_knocks = VG_CLAMP(vg_r_i32(&r), 0, 99);
    for (int i = 0; i < 3; i++) {
        char code[16];
        vg_r_str(&r, code, sizeof code);
        if (!fnwf_loc_from_code(code, &s->pos[i])) s->pos[i] = LOC_STAGE;
        /* never resume right on top of the player */
        if (s->pos[i] == LOC_LEFT_DOOR || s->pos[i] == LOC_RIGHT_DOOR || s->pos[i] == LOC_OFFICE_VENT)
            s->pos[i] = LOC_DINING;
    }
    if (r.err || s->time < 0.0f) s->valid = false;
}

void fnwf_suspend_clear(void)
{
    vg_memset(&FG->suspend, 0, sizeof FG->suspend);
    fnwf_suspend_save();
}

/* ── Achievements ───────────────────────────────────────────────────── */

static const fnwf_str g_ach_title[ACH_COUNT] = {S_ACH_N1,   S_ACH_N5,     S_ACH_N6,   S_ACH_N7,
                                                S_ACH_DARK, S_ACH_ARCADE, S_ACH_CODE, S_ACH_DICTATOR};
static const fnwf_str g_ach_desc[ACH_COUNT] = {S_ACH_N1_D,   S_ACH_N5_D,     S_ACH_N6_D,   S_ACH_N7_D,
                                               S_ACH_DARK_D, S_ACH_ARCADE_D, S_ACH_CODE_D, S_ACH_DICTATOR_D};

fnwf_str fnwf_ach_title(fnwf_ach a) { return g_ach_title[a]; }
fnwf_str fnwf_ach_desc(fnwf_ach a) { return g_ach_desc[a]; }
bool fnwf_has(fnwf_ach a) { return (FG->progress.achievements >> a) & 1u; }

void fnwf_unlock(fnwf_ach a)
{
    if (a < 0 || a >= ACH_COUNT || fnwf_has(a)) return;
    FG->progress.achievements |= 1u << a;
    fnwf_progress_save();
    if (FG->toast_count < 4) {
        FG->toast_ach[FG->toast_count] = (int)a;
        FG->toast_t[FG->toast_count] = 0.0f;
        FG->toast_count++;
    }
    fnwf_sfx(SFX_UI_OK, 0.8f, 0.0f);
}
