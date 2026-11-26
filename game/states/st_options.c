/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — options. Changes apply immediately and are saved on exit.
 */
#include "../fnwf_night.h"
#include "../fnwf_ui.h"

typedef enum opt {
    O_LANGUAGE,
    O_FULLSCREEN,
    O_RESOLUTION,
    O_VSYNC,
    O_MASTER,
    O_SFX,
    O_MUSIC,
    O_QUALITY,
    O_FPS,
    O_FLASHES,
    O_SHAKE,
    O_BACK
} opt;

static struct {
    opt rows[16];
    int count;
    fnwf_list list;
    vg_display_mode modes[32];
    int mode_count;
    int mode_idx;
    float t;
    bool video_dirty;
} P;

static void enter(void)
{
    fnwf_settings *s = &FG->settings;
    P.count = 0;
    P.t = 0.0f;
    P.video_dirty = false;
    P.rows[P.count++] = O_LANGUAGE;
    if (FG->caps & VG_CAP_WINDOWED) P.rows[P.count++] = O_FULLSCREEN;
    P.mode_count = FG->host->display_modes ? FG->host->display_modes(FG->host->user, P.modes, 32) : 0;
    if (P.mode_count > 0) {
        P.rows[P.count++] = O_RESOLUTION;
        P.mode_idx = 0;
        for (int i = 0; i < P.mode_count; i++)
            if (P.modes[i].w == s->res_w && P.modes[i].h == s->res_h) P.mode_idx = i;
    }
    if (FG->caps & VG_CAP_VSYNC_TOGGLE) P.rows[P.count++] = O_VSYNC;
    P.rows[P.count++] = O_MASTER;
    P.rows[P.count++] = O_SFX;
    P.rows[P.count++] = O_MUSIC;
    P.rows[P.count++] = O_QUALITY;
    P.rows[P.count++] = O_FPS;
    P.rows[P.count++] = O_FLASHES;
    P.rows[P.count++] = O_SHAKE;
    P.rows[P.count++] = O_BACK;
    fnwf_list_init(&P.list, P.count, 0);
}

static void change(opt o, int dir)
{
    fnwf_settings *s = &FG->settings;
    switch (o) {
    case O_LANGUAGE: s->lang = (fnwf_lang)((s->lang + LANG_COUNT + dir) % LANG_COUNT); break;
    case O_FULLSCREEN:
        s->fullscreen = !s->fullscreen;
        P.video_dirty = true;
        break;
    case O_RESOLUTION:
        P.mode_idx = (P.mode_idx + P.mode_count + dir) % P.mode_count;
        s->res_w = P.modes[P.mode_idx].w;
        s->res_h = P.modes[P.mode_idx].h;
        P.video_dirty = true;
        break;
    case O_VSYNC:
        s->vsync = !s->vsync;
        P.video_dirty = true;
        break;
    case O_MASTER: s->master = VG_CLAMP(s->master + dir * 10, 0, 100); break;
    case O_SFX: s->sfx = VG_CLAMP(s->sfx + dir * 10, 0, 100); break;
    case O_MUSIC: s->music = VG_CLAMP(s->music + dir * 10, 0, 100); break;
    case O_QUALITY:
        s->high_quality = !s->high_quality;
        fnwf_office_set_quality(s->high_quality);
        break;
    case O_FPS: s->show_fps = !s->show_fps; break;
    case O_FLASHES: s->reduce_flashes = !s->reduce_flashes; break;
    case O_SHAKE: s->screen_shake = !s->screen_shake; break;
    default: return;
    }
    fnwf_set_lang(s->lang);
    vg_audio_master(s->master);
    vg_audio_bus_volume(VG_BUS_SFX, s->sfx);
    vg_audio_bus_volume(VG_BUS_MUSIC, s->music);
    ui_sound_move();
}

static void leave(void)
{
    if (P.video_dirty) fnwf_settings_apply();
    fnwf_settings_save();
}

static void update(float dt)
{
    int hit;
    opt cur;
    P.t += dt;
    if (FG->switching) return;
    hit = fnwf_list_update(&P.list, 240, 170, 800, 40, dt);
    cur = P.rows[P.list.sel];
    if (ui_left()) change(cur, -1);
    if (ui_right()) change(cur, 1);
    if (hit >= 0) {
        if (P.rows[hit] == O_BACK) {
            fnwf_goto(ST_MENU);
            return;
        }
        change(P.rows[hit], 1);
    }
    if (vg_mouse_wheel() != 0) change(cur, vg_mouse_wheel());
    if (ui_back()) fnwf_goto(ST_MENU);
}

static const char *on_off(bool v) { return v ? T(S_ON) : T(S_OFF); }

static void value_of(opt o, char *buf, size_t cap)
{
    const fnwf_settings *s = &FG->settings;
    switch (o) {
    case O_LANGUAGE: vg_strlcpy(buf, T(S_OPT_LANGUAGE_VALUE), cap); break;
    case O_FULLSCREEN: vg_strlcpy(buf, on_off(s->fullscreen), cap); break;
    case O_RESOLUTION: vg_fmt(buf, cap, "%d x %d", s->res_w, s->res_h); break;
    case O_VSYNC: vg_strlcpy(buf, on_off(s->vsync), cap); break;
    case O_MASTER: vg_fmt(buf, cap, "%d%%", s->master); break;
    case O_SFX: vg_fmt(buf, cap, "%d%%", s->sfx); break;
    case O_MUSIC: vg_fmt(buf, cap, "%d%%", s->music); break;
    case O_QUALITY: vg_strlcpy(buf, s->high_quality ? T(S_OPT_HIGH) : T(S_OPT_LOW), cap); break;
    case O_FPS: vg_strlcpy(buf, on_off(s->show_fps), cap); break;
    case O_FLASHES: vg_strlcpy(buf, on_off(s->reduce_flashes), cap); break;
    case O_SHAKE: vg_strlcpy(buf, on_off(s->screen_shake), cap); break;
    default: buf[0] = '\0'; break;
    }
}

static fnwf_str label_of(opt o)
{
    static const fnwf_str l[] = {S_OPT_LANGUAGE, S_OPT_FULLSCREEN, S_OPT_RESOLUTION, S_OPT_VSYNC, S_OPT_MASTER, S_OPT_SFX,
                                 S_OPT_MUSIC,    S_OPT_QUALITY,    S_OPT_FPS,        S_OPT_FLASHES, S_OPT_SHAKE, S_BACK};
    return l[o];
}

static void draw(void)
{
    vg_clear(VG_RGB(6, 7, 12));
    for (int i = 0; i < 24; i++) {
        float y = vg_fmodf((float)i * 37.0f + P.t * 20.0f, (float)VH);
        vg_rect_fill(0, (int)y, VW, 1, VG_RGBA(60, 90, 140, 30));
    }
    fnwf_text_vhs(T(S_OPTIONS), VW / 2, 70, 52, VG_WHITE, VG_ALIGN_CENTER | VG_ALIGN_MIDDLE, P.t);
    fnwf_list_draw_bar(&P.list, 240, 800, 40, VG_RGB(100, 180, 255));
    for (int i = 0; i < P.count; i++) {
        char v[64];
        int y = 170 + i * 40;
        vg_color c = fnwf_list_color(&P.list, i);
        vg_text(T(label_of(P.rows[i])), 250, y, 22, c, VG_ALIGN_MIDDLE);
        value_of(P.rows[i], v, sizeof v);
        if (v[0]) {
            int d = fnwf_arrows(760, y - 18, 280, 36, v, i == P.list.sel, VG_RGB(100, 180, 255));
            if (d) {
                P.list.sel = i;
                change(P.rows[i], d);
            }
        }
        if (P.rows[i] >= O_MASTER && P.rows[i] <= O_MUSIC) {
            int vol = P.rows[i] == O_MASTER ? FG->settings.master : (P.rows[i] == O_SFX ? FG->settings.sfx : FG->settings.music);
            vg_rect_fill(560, y - 3, 160, 6, VG_RGB(40, 40, 50));
            vg_rect_fill(560, y - 3, vol * 160 / 100, 6, i == P.list.sel ? VG_RGB(100, 180, 255) : VG_RGB(120, 120, 130));
        }
    }
    {
        fnwf_hint h[3];
        h[0].key = "↑↓";
        h[0].pad = HB_DPAD;
        h[0].label = S_HINT_MENU;
        h[1].key = "←→";
        h[1].pad = HB_DPAD;
        h[1].label = S_HINT_CHANGE;
        h[2].key = "ESC";
        h[2].pad = HB_B;
        h[2].label = S_HINT_BACK;
        fnwf_hints(h, 3, VH - 36);
    }
}

const fnwf_state st_options = {"options", enter, update, draw, leave};
