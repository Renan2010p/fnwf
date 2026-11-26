/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — SDL2 platform layer (Linux, Windows, macOS, BSD, and the
 * consoles with an SDL2 port: Switch, Vita, PS4/PS5 homebrew, Wii U, ...).
 *
 * The whole game renders into a 32-bit canvas in software; SDL2 only shows
 * it (scaled, letterboxed), reads input and plays the mixed audio. Audio is
 * pushed with SDL_QueueAudio from the main loop, so the game never runs on
 * another thread.
 *
 *   fnwf [--canvas WxH] [--fullscreen | --windowed] [--software] [--boot X]
 */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vg_app.h"

#define AUDIO_RATE 48000
#define AUDIO_LATENCY 0.06 /* seconds of audio kept queued */

static struct {
    SDL_Window *win;
    SDL_Renderer *ren;
    SDL_Texture *tex;
    SDL_AudioDeviceID audio;
    int audio_rate;
    SDL_GameController *pads[4];
    char *pref;
    int canvas_w, canvas_h;
    bool vsync;
    bool trig[2];
} P;

/* ── host callbacks ─────────────────────────────────────────────────── */

static void h_log(void *user, const char *msg)
{
    (void)user;
    SDL_Log("%s", msg);
}

static void path_for(char *out, size_t cap, const char *name) { snprintf(out, cap, "%s%s", P.pref ? P.pref : "./", name); }

static int h_read(void *user, const char *name, void *buf, int cap)
{
    char path[1024];
    FILE *f;
    int n;
    (void)user;
    path_for(path, sizeof path, name);
    f = fopen(path, "rb");
    if (!f) return -1;
    n = (int)fread(buf, 1, (size_t)cap, f);
    fclose(f);
    return n;
}

static bool h_write(void *user, const char *name, const void *data, int len)
{
    char path[1024], tmp[1040];
    FILE *f;
    bool ok;
    (void)user;
    path_for(path, sizeof path, name);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    f = fopen(tmp, "wb");
    if (!f) return false;
    ok = fwrite(data, 1, (size_t)len, f) == (size_t)len;
    ok = (fclose(f) == 0) && ok;
    if (!ok) {
        remove(tmp);
        return false;
    }
#ifdef _WIN32
    remove(path); /* rename() does not replace on Windows */
#endif
    return rename(tmp, path) == 0;
}

static void h_quit(void *user)
{
    SDL_Event e;
    (void)user;
    e.type = SDL_QUIT;
    SDL_PushEvent(&e);
}

static bool h_set_video(void *user, int w, int h, bool fullscreen, bool vsync)
{
    (void)user;
    if (fullscreen) {
        SDL_SetWindowFullscreen(P.win, SDL_WINDOW_FULLSCREEN_DESKTOP);
    } else {
        SDL_SetWindowFullscreen(P.win, 0);
        SDL_SetWindowSize(P.win, w, h);
        SDL_SetWindowPosition(P.win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    }
#if SDL_VERSION_ATLEAST(2, 0, 18)
    SDL_RenderSetVSync(P.ren, vsync ? 1 : 0);
#endif
    P.vsync = vsync;
    return true;
}

static int h_display_modes(void *user, vg_display_mode *out, int max)
{
    int n = SDL_GetNumDisplayModes(0), count = 0;
    (void)user;
    for (int i = 0; i < n && count < max; i++) {
        SDL_DisplayMode m;
        bool dup = false;
        if (SDL_GetDisplayMode(0, i, &m) != 0 || m.w < 640 || m.h < 360) continue;
        for (int k = 0; k < count; k++)
            if (out[k].w == m.w && out[k].h == m.h) dup = true;
        if (dup) continue;
        out[count].w = m.w;
        out[count].h = m.h;
        count++;
    }
    /* ascending by width */
    for (int i = 1; i < count; i++) {
        vg_display_mode v = out[i];
        int j = i - 1;
        while (j >= 0 && out[j].w * 10000 + out[j].h > v.w * 10000 + v.h) {
            out[j + 1] = out[j];
            j--;
        }
        out[j + 1] = v;
    }
    return count;
}

/* ── input translation ──────────────────────────────────────────────── */

static int map_key(SDL_Keycode k)
{
    if (k >= SDLK_a && k <= SDLK_z) return VG_KEY_A + (int)(k - SDLK_a);
    if (k >= SDLK_0 && k <= SDLK_9) return VG_KEY_0 + (int)(k - SDLK_0);
    if (k >= SDLK_KP_1 && k <= SDLK_KP_9) return VG_KEY_1 + (int)(k - SDLK_KP_1);
    if (k >= SDLK_F1 && k <= SDLK_F12) return VG_KEY_F1 + (int)(k - SDLK_F1);
    switch (k) {
    case SDLK_KP_0: return VG_KEY_0;
    case SDLK_UP: return VG_KEY_UP;
    case SDLK_DOWN: return VG_KEY_DOWN;
    case SDLK_LEFT: return VG_KEY_LEFT;
    case SDLK_RIGHT: return VG_KEY_RIGHT;
    case SDLK_RETURN:
    case SDLK_KP_ENTER: return VG_KEY_ENTER;
    case SDLK_ESCAPE: return VG_KEY_ESCAPE;
    case SDLK_SPACE: return VG_KEY_SPACE;
    case SDLK_TAB: return VG_KEY_TAB;
    case SDLK_BACKSPACE: return VG_KEY_BACKSPACE;
    case SDLK_LSHIFT: return VG_KEY_LSHIFT;
    case SDLK_RSHIFT: return VG_KEY_RSHIFT;
    case SDLK_LCTRL: return VG_KEY_LCTRL;
    case SDLK_RCTRL: return VG_KEY_RCTRL;
    case SDLK_LALT: return VG_KEY_LALT;
    case SDLK_RALT: return VG_KEY_RALT;
    default: return VG_KEY_NONE;
    }
}

static int map_pad_button(Uint8 b)
{
    switch (b) {
    case SDL_CONTROLLER_BUTTON_A: return VG_PAD_A;
    case SDL_CONTROLLER_BUTTON_B: return VG_PAD_B;
    case SDL_CONTROLLER_BUTTON_X: return VG_PAD_X;
    case SDL_CONTROLLER_BUTTON_Y: return VG_PAD_Y;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return VG_PAD_LB;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return VG_PAD_RB;
    case SDL_CONTROLLER_BUTTON_BACK: return VG_PAD_BACK;
    case SDL_CONTROLLER_BUTTON_START: return VG_PAD_START;
    case SDL_CONTROLLER_BUTTON_LEFTSTICK: return VG_PAD_LSTICK;
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return VG_PAD_RSTICK;
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return VG_PAD_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return VG_PAD_DOWN;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return VG_PAD_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return VG_PAD_RIGHT;
    default: return -1;
    }
}

static void send(vg_event_type type, int key, int button, int axis, float value, int x, int y, bool repeat)
{
    vg_event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = type;
    ev.key = key;
    ev.button = button;
    ev.axis = axis;
    ev.value = value;
    ev.x = x;
    ev.y = y;
    ev.repeat = repeat;
    vg_app_event(&ev);
}

static void trigger(int which, Sint16 value)
{
    bool down = value > 16000, was = P.trig[which];
    if (down == was && !(was && value < 8000)) return;
    if (down && !was) {
        P.trig[which] = true;
        send(VG_EV_PAD_DOWN, 0, which ? VG_PAD_RT : VG_PAD_LT, 0, 0, 0, 0, false);
    } else if (!down && was && value < 8000) {
        P.trig[which] = false;
        send(VG_EV_PAD_UP, 0, which ? VG_PAD_RT : VG_PAD_LT, 0, 0, 0, 0, false);
    }
}

static void pump_events(void)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_QUIT: send(VG_EV_QUIT, 0, 0, 0, 0, 0, 0, false); break;
        case SDL_KEYDOWN:
            /* Alt+Enter / F11 toggle fullscreen at the platform level */
            if ((e.key.keysym.sym == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT)) || e.key.keysym.sym == SDLK_F11) {
                Uint32 fs = SDL_GetWindowFlags(P.win) & SDL_WINDOW_FULLSCREEN_DESKTOP;
                if (!e.key.repeat) SDL_SetWindowFullscreen(P.win, fs ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
                break;
            }
            send(VG_EV_KEY_DOWN, map_key(e.key.keysym.sym), 0, 0, 0, 0, 0, e.key.repeat != 0);
            break;
        case SDL_KEYUP: send(VG_EV_KEY_UP, map_key(e.key.keysym.sym), 0, 0, 0, 0, 0, false); break;
        case SDL_MOUSEMOTION: send(VG_EV_MOUSE_MOVE, 0, 0, 0, 0, e.motion.x, e.motion.y, false); break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP: {
            int b = e.button.button == SDL_BUTTON_LEFT ? VG_MOUSE_LEFT : (e.button.button == SDL_BUTTON_RIGHT ? VG_MOUSE_RIGHT : VG_MOUSE_MIDDLE);
            send(e.type == SDL_MOUSEBUTTONDOWN ? VG_EV_MOUSE_DOWN : VG_EV_MOUSE_UP, 0, b, 0, 0, e.button.x, e.button.y, false);
        } break;
        case SDL_MOUSEWHEEL: send(VG_EV_MOUSE_WHEEL, 0, 0, 0, (float)e.wheel.y, 0, 0, false); break;
        case SDL_CONTROLLERDEVICEADDED:
            for (int i = 0; i < 4; i++) {
                if (!P.pads[i]) {
                    P.pads[i] = SDL_GameControllerOpen(e.cdevice.which);
                    if (P.pads[i]) {
                        SDL_Log("gamepad: %s", SDL_GameControllerName(P.pads[i]));
                        send(VG_EV_PAD_ADDED, 0, 0, 0, 0, 0, 0, false);
                    }
                    break;
                }
            }
            break;
        case SDL_CONTROLLERDEVICEREMOVED:
            for (int i = 0; i < 4; i++) {
                if (P.pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(P.pads[i])) == e.cdevice.which) {
                    SDL_GameControllerClose(P.pads[i]);
                    P.pads[i] = NULL;
                    send(VG_EV_PAD_REMOVED, 0, 0, 0, 0, 0, 0, false);
                }
            }
            break;
        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_CONTROLLERBUTTONUP: {
            int b = map_pad_button(e.cbutton.button);
            if (b >= 0) send(e.type == SDL_CONTROLLERBUTTONDOWN ? VG_EV_PAD_DOWN : VG_EV_PAD_UP, 0, b, 0, 0, 0, 0, false);
        } break;
        case SDL_CONTROLLERAXISMOTION: {
            float v = (float)e.caxis.value / 32767.0f;
            switch (e.caxis.axis) {
            case SDL_CONTROLLER_AXIS_LEFTX: send(VG_EV_PAD_AXIS, 0, 0, VG_AXIS_LX, v, 0, 0, false); break;
            case SDL_CONTROLLER_AXIS_LEFTY: send(VG_EV_PAD_AXIS, 0, 0, VG_AXIS_LY, v, 0, 0, false); break;
            case SDL_CONTROLLER_AXIS_RIGHTX: send(VG_EV_PAD_AXIS, 0, 0, VG_AXIS_RX, v, 0, 0, false); break;
            case SDL_CONTROLLER_AXIS_RIGHTY: send(VG_EV_PAD_AXIS, 0, 0, VG_AXIS_RY, v, 0, 0, false); break;
            case SDL_CONTROLLER_AXIS_TRIGGERLEFT: trigger(0, e.caxis.value); break;
            case SDL_CONTROLLER_AXIS_TRIGGERRIGHT: trigger(1, e.caxis.value); break;
            default: break;
            }
        } break;
        case SDL_WINDOWEVENT:
            if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) send(VG_EV_FOCUS_LOST, 0, 0, 0, 0, 0, 0, false);
            if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) send(VG_EV_FOCUS_GAINED, 0, 0, 0, 0, 0, 0, false);
            break;
        default: break;
        }
    }
}

/* ── audio ──────────────────────────────────────────────────────────── */

static void pump_audio(void)
{
    static int16_t buf[4096 * 2];
    Uint32 target, queued;
    if (!P.audio) return;
    target = (Uint32)((double)P.audio_rate * AUDIO_LATENCY) * 4u;
    queued = SDL_GetQueuedAudioSize(P.audio);
    while (queued < target) {
        int frames = (int)((target - queued) / 4u);
        if (frames > 4096) frames = 4096;
        if (frames < 64) frames = 64;
        vg_app_audio(buf, frames);
        SDL_QueueAudio(P.audio, buf, (Uint32)frames * 4u);
        queued += (Uint32)frames * 4u;
    }
}

/* ── main ───────────────────────────────────────────────────────────── */

int main(int argc, char **argv)
{
    vg_host host;
    vg_app_desc desc;
    const char *boot = NULL;
    bool fullscreen = false, software = false;
    Uint64 last, freq;
    SDL_AudioSpec want, have;

    P.canvas_w = 1280;
    P.canvas_h = 720;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--canvas") && i + 1 < argc) {
            if (sscanf(argv[++i], "%dx%d", &P.canvas_w, &P.canvas_h) != 2 || P.canvas_w < 320 || P.canvas_h < 180) {
                fprintf(stderr, "bad --canvas\n");
                return 2;
            }
        } else if (!strcmp(argv[i], "--fullscreen")) {
            fullscreen = true;
        } else if (!strcmp(argv[i], "--windowed")) {
            fullscreen = false;
        } else if (!strcmp(argv[i], "--software")) {
            software = true;
        } else if (!strcmp(argv[i], "--boot") && i + 1 < argc) {
            boot = argv[++i];
        } else {
            printf("Five Nights With Friends — Classic Edition\n"
                   "usage: %s [--canvas WxH] [--fullscreen|--windowed] [--software] [--boot TARGET]\n"
                   "  --canvas     internal render resolution (default 1280x720)\n"
                   "  --software   SDL software renderer (no GPU needed)\n",
                   argv[0]);
            return strcmp(argv[i], "--help") ? 2 : 0;
        }
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    P.win = SDL_CreateWindow("Five Nights With Friends — Classic Edition", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280,
                             720, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    if (!P.win) {
        fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        return 1;
    }
    P.ren = SDL_CreateRenderer(P.win, -1, software ? SDL_RENDERER_SOFTWARE : (SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC));
    if (!P.ren) P.ren = SDL_CreateRenderer(P.win, -1, SDL_RENDERER_SOFTWARE);
    if (!P.ren) {
        fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError());
        return 1;
    }
    P.vsync = !software;
    SDL_RenderSetLogicalSize(P.ren, P.canvas_w, P.canvas_h);
    P.tex = SDL_CreateTexture(P.ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, P.canvas_w, P.canvas_h);
    if (!P.tex) {
        fprintf(stderr, "SDL_CreateTexture: %s\n", SDL_GetError());
        return 1;
    }
    SDL_ShowCursor(SDL_ENABLE);

    SDL_zero(want);
    want.freq = AUDIO_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    P.audio = SDL_OpenAudioDevice(NULL, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    P.audio_rate = P.audio ? have.freq : AUDIO_RATE;
    if (!P.audio) SDL_Log("audio: %s (continuing without sound)", SDL_GetError());

    P.pref = SDL_GetPrefPath("RenanLucas", "FNWF Classic");

    memset(&host, 0, sizeof host);
    host.storage_read = h_read;
    host.storage_write = h_write;
    host.log = h_log;
    host.request_quit = h_quit;
    host.set_video = h_set_video;
    host.display_modes = h_display_modes;

    memset(&desc, 0, sizeof desc);
    desc.host = &host;
    desc.memory_size = vg_app_memory_hint(P.canvas_w, P.canvas_h);
    desc.memory = malloc(desc.memory_size);
    desc.canvas_w = P.canvas_w;
    desc.canvas_h = P.canvas_h;
    desc.audio_rate = P.audio_rate;
    desc.caps = VG_CAP_KEYBOARD | VG_CAP_MOUSE | VG_CAP_GAMEPAD | VG_CAP_QUIT | VG_CAP_WINDOWED | VG_CAP_VSYNC_TOGGLE;
    desc.seed = SDL_GetPerformanceCounter();
    desc.platform = "SDL2";
    desc.boot = boot;
    if (!desc.memory || !vg_app_init(&desc)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "FNWF", "The game failed to start (see the log).", P.win);
        return 1;
    }
    if (P.audio) SDL_PauseAudioDevice(P.audio, 0);

    freq = SDL_GetPerformanceFrequency();
    last = SDL_GetPerformanceCounter();
    while (vg_app_running()) {
        Uint64 now;
        float dt;
        const vg_surface *canvas;
        pump_events();
        if (!vg_app_running()) break;
        now = SDL_GetPerformanceCounter();
        dt = (float)((double)(now - last) / (double)freq);
        last = now;
        canvas = vg_app_frame(dt);
        pump_audio();
        if (canvas) SDL_UpdateTexture(P.tex, NULL, canvas->px, canvas->stride * 4);
        SDL_SetRenderDrawColor(P.ren, 0, 0, 0, 255);
        SDL_RenderClear(P.ren);
        SDL_RenderCopy(P.ren, P.tex, NULL, NULL);
        SDL_RenderPresent(P.ren);
        if (!P.vsync) {
            /* cap at ~60 fps without vsync */
            double spent = (double)(SDL_GetPerformanceCounter() - now) / (double)freq;
            if (spent < 1.0 / 60.0) SDL_Delay((Uint32)((1.0 / 60.0 - spent) * 1000.0));
        }
    }
    vg_app_shutdown();
    for (int i = 0; i < 4; i++)
        if (P.pads[i]) SDL_GameControllerClose(P.pads[i]);
    if (P.audio) SDL_CloseAudioDevice(P.audio);
    SDL_free(P.pref);
    free(desc.memory);
    SDL_DestroyTexture(P.tex);
    SDL_DestroyRenderer(P.ren);
    SDL_DestroyWindow(P.win);
    SDL_Quit();
    return 0;
}
