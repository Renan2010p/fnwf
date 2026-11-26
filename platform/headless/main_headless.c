/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — headless platform.
 *
 * Runs the game with no window and no audio device: a fixed time step, a
 * scripted input timeline, PPM screenshots and an optional WAV of the mix.
 * Used for automated tests, CI and for checking rendering on a server.
 *
 *   fnwf-headless [--frames N] [--boot night:3] [--size 1280x720]
 *                 [--shot FRAME:file.ppm]... [--key FRAME:NAME]...
 *                 [--click FRAME:X,Y]... [--move FRAME:X,Y]...
 *                 [--save-dir DIR] [--wav file.wav] [--seed N] [--quiet]
 *
 * Key names: a..z, 0..9, space, enter, esc, tab, up, down, left, right.
 * Coordinates are virtual (1280x720).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vg_app.h"

#define FPS 60
#define RATE 48000
#define MAX_ACTIONS 256

typedef struct action {
    int frame;
    int kind; /* 0 shot, 1 key, 2 click, 3 move */
    int key;
    int x, y;
    char path[256];
} action;

static action g_act[MAX_ACTIONS];
static int g_act_count;
static const char *g_save_dir;
static int g_canvas_w = 1280, g_canvas_h = 720;
static int g_quiet;

static void h_log(void *user, const char *msg)
{
    (void)user;
    if (!g_quiet) fprintf(stderr, "[fnwf] %s\n", msg);
}

static int h_read(void *user, const char *name, void *buf, int cap)
{
    char path[512];
    FILE *f;
    int n;
    (void)user;
    if (!g_save_dir) return -1;
    snprintf(path, sizeof path, "%s/%s", g_save_dir, name);
    f = fopen(path, "rb");
    if (!f) return -1;
    n = (int)fread(buf, 1, (size_t)cap, f);
    fclose(f);
    return n;
}

static bool h_write(void *user, const char *name, const void *data, int len)
{
    char path[512], tmp[520];
    FILE *f;
    (void)user;
    if (!g_save_dir) return true; /* saving disabled: pretend it worked */
    snprintf(path, sizeof path, "%s/%s", g_save_dir, name);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    f = fopen(tmp, "wb");
    if (!f) return false;
    if (fwrite(data, 1, (size_t)len, f) != (size_t)len) {
        fclose(f);
        return false;
    }
    fclose(f);
    return rename(tmp, path) == 0;
}

static void h_quit(void *user) { (void)user; }

static int key_from_name(const char *s)
{
    if (strlen(s) == 1 && s[0] >= 'a' && s[0] <= 'z') return VG_KEY_A + (s[0] - 'a');
    if (strlen(s) == 1 && s[0] >= '0' && s[0] <= '9') return VG_KEY_0 + (s[0] - '0');
    if (!strcmp(s, "space")) return VG_KEY_SPACE;
    if (!strcmp(s, "enter")) return VG_KEY_ENTER;
    if (!strcmp(s, "esc")) return VG_KEY_ESCAPE;
    if (!strcmp(s, "tab")) return VG_KEY_TAB;
    if (!strcmp(s, "up")) return VG_KEY_UP;
    if (!strcmp(s, "down")) return VG_KEY_DOWN;
    if (!strcmp(s, "left")) return VG_KEY_LEFT;
    if (!strcmp(s, "right")) return VG_KEY_RIGHT;
    return VG_KEY_NONE;
}

static void write_ppm(const char *path, const vg_surface *s)
{
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "cannot write %s\n", path);
        return;
    }
    fprintf(f, "P6\n%d %d\n255\n", s->w, s->h);
    for (int y = 0; y < s->h; y++) {
        for (int x = 0; x < s->w; x++) {
            uint32_t c = s->px[y * s->stride + x];
            unsigned char rgb[3] = {(unsigned char)(c >> 16), (unsigned char)(c >> 8), (unsigned char)c};
            fwrite(rgb, 1, 3, f);
        }
    }
    fclose(f);
}

static void wav_header(FILE *f, uint32_t frames)
{
    uint32_t data = frames * 4u, v;
    uint16_t s;
    fwrite("RIFF", 1, 4, f);
    v = 36u + data;
    fwrite(&v, 4, 1, f);
    fwrite("WAVEfmt ", 1, 8, f);
    v = 16;
    fwrite(&v, 4, 1, f);
    s = 1;
    fwrite(&s, 2, 1, f);
    s = 2;
    fwrite(&s, 2, 1, f);
    v = RATE;
    fwrite(&v, 4, 1, f);
    v = RATE * 4u;
    fwrite(&v, 4, 1, f);
    s = 4;
    fwrite(&s, 2, 1, f);
    s = 16;
    fwrite(&s, 2, 1, f);
    fwrite("data", 1, 4, f);
    fwrite(&data, 4, 1, f);
}

static void add_action(const char *spec, int kind)
{
    action *a;
    const char *colon = strchr(spec, ':');
    if (!colon || g_act_count >= MAX_ACTIONS) {
        fprintf(stderr, "bad action '%s'\n", spec);
        exit(2);
    }
    a = &g_act[g_act_count++];
    memset(a, 0, sizeof *a);
    a->frame = atoi(spec);
    a->kind = kind;
    if (kind == 0) snprintf(a->path, sizeof a->path, "%s", colon + 1);
    if (kind == 1) a->key = key_from_name(colon + 1);
    if (kind >= 2 && sscanf(colon + 1, "%d,%d", &a->x, &a->y) != 2) {
        fprintf(stderr, "bad coordinates '%s'\n", spec);
        exit(2);
    }
}

int main(int argc, char **argv)
{
    int frames = 300;
    const char *boot = NULL, *wav_path = NULL;
    uint64_t seed = 12345;
    vg_host host;
    vg_app_desc desc;
    void *mem;
    FILE *wav = NULL;
    uint32_t wav_frames = 0;

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(a, "--frames") && v) frames = atoi(argv[++i]);
        else if (!strcmp(a, "--boot") && v) boot = argv[++i];
        else if (!strcmp(a, "--size") && v) {
            if (sscanf(argv[++i], "%dx%d", &g_canvas_w, &g_canvas_h) != 2) return 2;
        } else if (!strcmp(a, "--shot") && v) add_action(argv[++i], 0);
        else if (!strcmp(a, "--key") && v) add_action(argv[++i], 1);
        else if (!strcmp(a, "--click") && v) add_action(argv[++i], 2);
        else if (!strcmp(a, "--move") && v) add_action(argv[++i], 3);
        else if (!strcmp(a, "--save-dir") && v) g_save_dir = argv[++i];
        else if (!strcmp(a, "--wav") && v) wav_path = argv[++i];
        else if (!strcmp(a, "--seed") && v) seed = strtoull(argv[++i], NULL, 10);
        else if (!strcmp(a, "--quiet")) g_quiet = 1;
        else {
            fprintf(stderr, "usage: %s [--frames N] [--boot TARGET] [--size WxH] [--shot F:file.ppm] [--key F:name]\n"
                            "          [--click F:x,y] [--move F:x,y] [--save-dir DIR] [--wav file] [--seed N] [--quiet]\n",
                    argv[0]);
            return 2;
        }
    }

    memset(&host, 0, sizeof host);
    host.storage_read = h_read;
    host.storage_write = h_write;
    host.log = h_log;
    host.request_quit = h_quit;

    memset(&desc, 0, sizeof desc);
    desc.host = &host;
    desc.memory_size = vg_app_memory_hint(g_canvas_w, g_canvas_h);
    desc.memory = malloc(desc.memory_size);
    desc.canvas_w = g_canvas_w;
    desc.canvas_h = g_canvas_h;
    desc.audio_rate = RATE;
    desc.caps = VG_CAP_KEYBOARD | VG_CAP_MOUSE | VG_CAP_QUIT;
    desc.seed = seed;
    desc.platform = "headless";
    desc.boot = boot;
    mem = desc.memory;
    if (!mem || !vg_app_init(&desc)) {
        fprintf(stderr, "init failed\n");
        return 1;
    }
    if (wav_path) {
        wav = fopen(wav_path, "wb");
        if (wav) wav_header(wav, 0);
    }

    for (int f = 0; f < frames && vg_app_running(); f++) {
        const vg_surface *canvas;
        for (int i = 0; i < g_act_count; i++) {
            action *a = &g_act[i];
            vg_event ev;
            if (a->frame != f || a->kind == 0) continue;
            memset(&ev, 0, sizeof ev);
            ev.x = a->x * g_canvas_w / 1280;
            ev.y = a->y * g_canvas_h / 720;
            if (a->kind == 1) {
                ev.type = VG_EV_KEY_DOWN;
                ev.key = a->key;
                vg_app_event(&ev);
                ev.type = VG_EV_KEY_UP;
                vg_app_event(&ev); /* released next frame's state, pressed edge kept */
            } else if (a->kind == 2) {
                ev.type = VG_EV_MOUSE_MOVE;
                vg_app_event(&ev);
                ev.type = VG_EV_MOUSE_DOWN;
                ev.button = VG_MOUSE_LEFT;
                vg_app_event(&ev);
                ev.type = VG_EV_MOUSE_UP;
                vg_app_event(&ev);
            } else {
                ev.type = VG_EV_MOUSE_MOVE;
                vg_app_event(&ev);
            }
        }
        canvas = vg_app_frame(1.0f / FPS);
        {
            int16_t buf[(RATE / FPS) * 2];
            vg_app_audio(buf, RATE / FPS);
            if (wav) {
                fwrite(buf, sizeof buf, 1, wav);
                wav_frames += RATE / FPS;
            }
        }
        for (int i = 0; i < g_act_count; i++)
            if (g_act[i].kind == 0 && g_act[i].frame == f && canvas) write_ppm(g_act[i].path, canvas);
    }
    vg_app_shutdown();
    if (wav) {
        fseek(wav, 0, SEEK_SET);
        wav_header(wav, wav_frames);
        fclose(wav);
    }
    free(mem);
    return 0;
}
