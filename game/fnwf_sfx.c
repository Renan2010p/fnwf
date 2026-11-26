/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * FNWF Classic — the sound bank, synthesised at start-up.
 *
 * Building blocks: oscillators, white noise, a one-pole low-pass, a state
 * variable band-pass, exponential envelopes and a soft clipper. Loops are
 * rendered slightly long and cross-faded into their own start, so they
 * repeat without clicks.
 */
#include "fnwf_sfx.h"
#include "vg_math.h"

#define RATE 22050
#define MAX_SECONDS 9

static vg_sound g_bank[SFX_COUNT];
static int16_t *g_pcm[SFX_COUNT];
static float *g_work; /* scratch, MAX_SECONDS long */
static uint32_t g_noise = 0x9E3779B9u;

/* ── DSP helpers ────────────────────────────────────────────────────── */

static float noise(void)
{
    g_noise ^= g_noise << 13;
    g_noise ^= g_noise >> 17;
    g_noise ^= g_noise << 5;
    return (float)(g_noise & 0xFFFFu) / 32768.0f - 1.0f;
}

static float osc_sin(float phase) { return vg_sinf(phase * VG_TAU); }
static float osc_saw(float phase) { return 2.0f * (phase - vg_floorf(phase)) - 1.0f; }
static float osc_sqr(float phase) { return (phase - vg_floorf(phase)) < 0.5f ? 1.0f : -1.0f; }

static float lp_coef(float fc) { return 1.0f - vg_expf(-VG_TAU * fc / (float)RATE); }
static float decay(float t, float tau) { return t < 0.0f ? 0.0f : vg_expf(-t / tau); }
static float soft_clip(float x) { return x / (1.0f + vg_absf(x)); }

typedef struct svf {
    float low, band;
} svf;

static float svf_band(svf *s, float x, float fc, float q)
{
    float f = 2.0f * vg_sinf(VG_PI * vg_minf(fc, (float)RATE * 0.22f) / (float)RATE);
    float high = x - s->low - q * s->band;
    s->band += f * high;
    s->low += f * s->band;
    return s->band;
}

static int frames_of(float seconds) { return (int)(seconds * (float)RATE); }

static int g_len; /* length of the sound currently being rendered */

static void clear(int n)
{
    vg_memset(g_work, 0, (size_t)n * sizeof(float));
    g_len = n;
}

/* Cross-fades the tail [n, n+x) into the head so the first n frames loop. */
static void make_loop(int n, int x)
{
    for (int i = 0; i < x; i++) {
        float t = (float)i / (float)x;
        g_work[i] = g_work[i] * t + g_work[n + i] * (1.0f - t);
    }
    g_len = n;
}

static bool commit(vg_arena *arena, fnwf_sfx_id id, int n, float gain)
{
    int16_t *pcm = VG_NEW_ARRAY(arena, int16_t, n);
    float peak = 0.0001f;
    if (!pcm) return false;
    for (int i = 0; i < n; i++) peak = vg_maxf(peak, vg_absf(g_work[i]));
    for (int i = 0; i < n; i++) {
        float v = g_work[i] / peak * gain;
        pcm[i] = (int16_t)(vg_clampf(v, -1.0f, 1.0f) * 32000.0f);
    }
    g_pcm[id] = pcm;
    g_bank[id].rate = RATE;
    g_bank[id].format = VG_SND_PCM16;
    g_bank[id].frames = (uint32_t)n;
    g_bank[id].data = (const uint8_t *)pcm;
    g_bank[id].data_size = (uint32_t)n * 2u;
    return true;
}

/* ── Instruments ────────────────────────────────────────────────────── */

static void add_bell(int start, int n, float freq, float amp, float tau)
{
    static const float partial[4] = {1.0f, 2.0f, 2.76f, 5.4f};
    static const float pamp[4] = {1.0f, 0.5f, 0.35f, 0.15f};
    for (int i = start; i < n; i++) {
        float t = (float)(i - start) / (float)RATE;
        float v = 0.0f;
        for (int p = 0; p < 4; p++) v += osc_sin(freq * partial[p] * t) * pamp[p] * decay(t, tau / (1.0f + (float)p));
        g_work[i] += v * amp * (t < 0.004f ? t / 0.004f : 1.0f);
    }
}

static void add_thud(int start, int n, float freq, float amp, float tau)
{
    for (int i = start; i < n; i++) {
        float t = (float)(i - start) / (float)RATE;
        float f = freq * (1.0f + 1.5f * decay(t, 0.02f)); /* pitch drops on impact */
        g_work[i] += osc_sin(f * t) * amp * decay(t, tau);
    }
}

static void add_noise_burst(int start, int n, float fc, float amp, float tau)
{
    float y = 0.0f, a = lp_coef(fc);
    for (int i = start; i < n; i++) {
        float t = (float)(i - start) / (float)RATE;
        y += a * (noise() - y);
        g_work[i] += y * amp * decay(t, tau);
    }
}

static void add_metal(int start, int n, float base, float amp, float tau)
{
    static const float ratios[5] = {1.0f, 1.57f, 2.19f, 3.53f, 4.11f};
    for (int i = start; i < n; i++) {
        float t = (float)(i - start) / (float)RATE;
        float v = 0.0f;
        for (int r = 0; r < 5; r++) v += osc_sin(base * ratios[r] * t) * decay(t, tau / (1.0f + (float)r * 0.6f));
        g_work[i] += v * amp * 0.25f;
    }
}

/* ── The sounds ─────────────────────────────────────────────────────── */

static void gen_door(void)
{
    int n = frames_of(0.7f);
    clear(n);
    add_noise_burst(0, n, 2500.0f, 0.9f, 0.035f);
    add_thud(0, n, 52.0f, 1.0f, 0.18f);
    add_metal(0, n, 118.0f, 0.9f, 0.32f);
    /* rattle as the shutter settles */
    {
        float y = 0.0f, a = lp_coef(900.0f);
        for (int i = frames_of(0.05f); i < n; i++) {
            float t = (float)i / (float)RATE;
            y += a * (noise() - y);
            g_work[i] += y * 0.35f * decay(t - 0.05f, 0.12f) * (0.5f + 0.5f * osc_sqr(t * 34.0f));
        }
    }
}

static void gen_click(void)
{
    int n = frames_of(0.07f);
    clear(n);
    add_noise_burst(0, n, 6000.0f, 1.0f, 0.004f);
    for (int i = 0; i < n; i++) {
        float t = (float)i / (float)RATE;
        g_work[i] += osc_sin(2100.0f * t) * 0.5f * decay(t, 0.008f);
    }
}

static void gen_light_buzz(void)
{
    int n = frames_of(1.0f), x = frames_of(0.1f);
    clear(n + x);
    for (int i = 0; i < n + x; i++) {
        float t = (float)i / (float)RATE;
        float hum = osc_sin(120.0f * t) * 0.6f + osc_sin(240.0f * t) * 0.3f + osc_sin(360.0f * t) * 0.18f;
        float buzz = soft_clip(osc_sin(120.0f * t) * 6.0f) * 0.25f;
        float crackle = noise() * (noise() > 0.995f ? 0.8f : 0.03f);
        g_work[i] = hum + buzz + crackle;
    }
    make_loop(n, x);
}

static void gen_step(void)
{
    int n = frames_of(0.35f);
    clear(n);
    add_thud(0, n, 68.0f, 1.0f, 0.09f);
    add_noise_burst(0, n, 500.0f, 0.7f, 0.05f);
    add_metal(frames_of(0.01f), n, 410.0f, 0.5f, 0.06f);
}

static void gen_vent(void)
{
    int n = frames_of(1.4f);
    float y = 0.0f, a = lp_coef(1400.0f);
    float hit = 0.0f;
    svf s = {0.0f, 0.0f};
    clear(n);
    for (int i = 0; i < n; i++) {
        float t = (float)i / (float)RATE;
        if (noise() > 0.9985f) hit = 1.0f; /* random knocks of the duct */
        hit *= 0.9992f;
        y += a * (noise() - y);
        g_work[i] = y * (0.25f + hit) + svf_band(&s, noise(), 420.0f, 0.15f) * hit * 0.4f;
        g_work[i] *= (t < 0.08f ? t / 0.08f : 1.0f) * (t > 1.1f ? (1.4f - t) / 0.3f : 1.0f);
    }
}

static void gen_ambient(void)
{
    int n = frames_of(8.0f), x = frames_of(0.5f);
    float y = 0.0f, a = lp_coef(260.0f);
    clear(n + x);
    for (int i = 0; i < n + x; i++) {
        float t = (float)i / (float)RATE;
        float lfo = 0.6f + 0.4f * osc_sin(0.125f * t);
        y += a * (noise() - y);
        g_work[i] = osc_sin(55.0f * t) * 0.35f + osc_sin(82.5f * t) * 0.18f * lfo + osc_sin(110.25f * t) * 0.06f +
                    y * 1.4f * (0.7f + 0.3f * osc_sin(0.25f * t));
    }
    make_loop(n, x);
}

static void gen_menu_ambient(void)
{
    static const float notes[6] = {110.0f, 110.6f, 130.81f, 131.4f, 155.56f, 164.81f};
    int n = frames_of(8.0f), x = frames_of(0.6f);
    float y = 0.0f, a = lp_coef(500.0f);
    clear(n + x);
    for (int i = 0; i < n + x; i++) {
        float t = (float)i / (float)RATE;
        float v = 0.0f;
        for (int k = 0; k < 6; k++) v += osc_sin(notes[k] * t) * (k == 4 ? 0.5f + 0.5f * osc_sin(0.125f * t) : 1.0f);
        y += a * (noise() - y);
        g_work[i] = v * 0.15f * (0.75f + 0.25f * osc_sin(0.5f * t)) + y * 0.5f * (0.5f + 0.5f * osc_sin(0.25f * t));
    }
    make_loop(n, x);
}

static void gen_blip(void)
{
    int n = frames_of(0.2f);
    float y = 0.0f, a = lp_coef(5000.0f);
    clear(n);
    for (int i = 0; i < n; i++) {
        float t = (float)i / (float)RATE;
        y += a * (noise() - y);
        g_work[i] = (t < 0.035f ? osc_sqr(1600.0f * t) * 0.4f : 0.0f) + y * 0.8f * decay(t, 0.06f);
    }
}

static void gen_static(void)
{
    int n = frames_of(1.0f), x = frames_of(0.1f);
    svf s = {0.0f, 0.0f};
    clear(n + x);
    for (int i = 0; i < n + x; i++) g_work[i] = svf_band(&s, noise(), 2400.0f, 0.6f) + noise() * 0.15f;
    make_loop(n, x);
}

static void gen_whoosh(bool on)
{
    int n = frames_of(on ? 0.45f : 0.38f);
    svf s = {0.0f, 0.0f};
    clear(n);
    for (int i = 0; i < n; i++) {
        float t = (float)i / (float)n;
        float fc = on ? 2800.0f - 2300.0f * t : 500.0f + 2000.0f * t;
        float env = vg_sinf(VG_PI * t);
        g_work[i] = svf_band(&s, noise(), fc, 0.5f) * env;
    }
    if (on) add_thud(frames_of(0.3f), n, 90.0f, 0.5f, 0.05f);
}

static void gen_breath(void)
{
    int n = frames_of(3.2f), x = frames_of(0.2f);
    svf s = {0.0f, 0.0f};
    float y = 0.0f, a = lp_coef(600.0f);
    clear(n + x);
    for (int i = 0; i < n + x; i++) {
        float t = vg_fmodf((float)i / (float)RATE, 3.2f);
        float v = 0.0f;
        if (t < 1.2f) { /* inhale through the mask */
            float e = vg_sinf(VG_PI * t / 1.2f);
            v = svf_band(&s, noise(), 700.0f + 500.0f * t, 0.4f) * e * e;
        } else if (t > 1.4f && t < 2.9f) { /* exhale */
            float e = vg_sinf(VG_PI * (t - 1.4f) / 1.5f);
            y += a * (noise() - y);
            v = y * 2.5f * e;
        }
        g_work[i] = v;
    }
    make_loop(n, x);
}

static void gen_stinger(void)
{
    static const float cluster[4] = {233.08f, 246.94f, 329.63f, 349.23f};
    int n = frames_of(1.5f);
    float y = 0.0f, a = lp_coef(1800.0f);
    clear(n);
    for (int i = 0; i < n; i++) {
        float t = (float)i / (float)RATE;
        float v = 0.0f;
        for (int k = 0; k < 4; k++) v += osc_saw(cluster[k] * t * (1.0f + 0.003f * osc_sin(5.0f * t)));
        y += a * (v - y);
        g_work[i] = y * 0.4f * decay(t, 0.45f) * (t < 0.01f ? t / 0.01f : 1.0f);
    }
    add_noise_burst(0, n, 3000.0f, 0.6f, 0.08f);
    add_thud(0, n, 45.0f, 0.8f, 0.3f);
}

static void gen_scream(void)
{
    int n = frames_of(1.6f);
    float y = 0.0f, a = lp_coef(4000.0f);
    float ph1 = 0.0f, ph2 = 0.0f, ph3 = 0.0f;
    clear(n);
    for (int i = 0; i < n; i++) {
        float t = (float)i / (float)RATE;
        float f = 260.0f + 700.0f * decay(t, 0.5f) + 40.0f * osc_sin(26.0f * t);
        float v;
        ph1 += f / (float)RATE;
        ph2 += f * 1.498f / (float)RATE;
        ph3 += f * 0.503f / (float)RATE;
        v = osc_saw(ph1) + osc_saw(ph2) * 0.7f + osc_sqr(ph3) * 0.5f + noise() * 0.9f;
        v = soft_clip(v * 3.0f);
        y += a * (v - y);
        g_work[i] = y * (t < 0.02f ? t / 0.02f : 1.0f) * (t > 1.2f ? (1.6f - t) / 0.4f : 1.0f);
    }
}

static void gen_chime(void)
{
    static const float notes[5] = {523.25f, 659.25f, 783.99f, 1046.5f, 783.99f};
    int n = frames_of(4.5f);
    clear(n);
    for (int k = 0; k < 5; k++) add_bell(frames_of(0.42f * (float)k), n, notes[k], 0.6f, 1.2f);
    add_bell(frames_of(2.1f), n, 523.25f, 0.5f, 1.8f);
    add_bell(frames_of(2.1f), n, 659.25f, 0.4f, 1.8f);
    add_bell(frames_of(2.1f), n, 1046.5f, 0.35f, 1.8f);
}

static void gen_power_down(void)
{
    int n = frames_of(2.2f);
    float ph = 0.0f;
    clear(n);
    add_metal(0, n, 260.0f, 0.8f, 0.15f);
    add_noise_burst(0, n, 3500.0f, 0.7f, 0.03f);
    for (int i = 0; i < n; i++) {
        float t = (float)i / (float)RATE;
        float f = 20.0f + 100.0f * decay(t, 0.6f);
        ph += f / (float)RATE;
        g_work[i] += (osc_sin(ph) * 0.8f + osc_sin(ph * 2.0f) * 0.3f) * decay(t, 0.9f);
    }
}

static void gen_knock(void)
{
    int n = frames_of(1.1f);
    static const float at[4] = {0.0f, 0.22f, 0.40f, 0.62f};
    clear(n);
    for (int k = 0; k < 4; k++) {
        int s = frames_of(at[k]);
        float g = k == 3 ? 1.0f : 0.8f;
        add_thud(s, n, 58.0f, g, 0.12f);
        add_metal(s, n, 140.0f, g * 0.9f, 0.18f);
        add_noise_burst(s, n, 1800.0f, g * 0.5f, 0.02f);
    }
}

static void gen_hour(void)
{
    int n = frames_of(1.6f);
    clear(n);
    add_bell(0, n, 880.0f, 0.6f, 0.9f);
}

static void gen_ui(bool ok)
{
    int n = frames_of(ok ? 0.16f : 0.05f);
    clear(n);
    for (int i = 0; i < n; i++) {
        float t = (float)i / (float)RATE;
        float f = ok ? (t < 0.06f ? 880.0f : 1318.5f) : 1250.0f;
        g_work[i] = (osc_sin(f * t) * 0.8f + osc_sqr(f * t) * 0.1f) * decay(t, ok ? 0.06f : 0.015f);
    }
}

static void gen_run(void)
{
    int n = frames_of(1.4f);
    clear(n);
    for (int k = 0; k < 8; k++) {
        int s = frames_of(0.16f * (float)k);
        float g = 0.3f + 0.1f * (float)k;
        add_thud(s, n, 75.0f, g, 0.06f);
        add_metal(s, n, 520.0f, g * 0.6f, 0.04f);
    }
}

static void gen_type(void)
{
    int n = frames_of(0.05f);
    clear(n);
    add_noise_burst(0, n, 4000.0f, 0.8f, 0.006f);
    add_thud(0, n, 900.0f, 0.3f, 0.01f);
}

static void gen_mask_on(void) { gen_whoosh(true); }
static void gen_mask_off(void) { gen_whoosh(false); }
static void gen_ui_move(void) { gen_ui(false); }
static void gen_ui_ok(void) { gen_ui(true); }

static const struct {
    fnwf_sfx_id id;
    void (*gen)(void);
    float gain;
} g_recipes[SFX_COUNT] = {
    {SFX_DOOR, gen_door, 0.9f},
    {SFX_CLICK, gen_click, 0.5f},
    {SFX_LIGHT_BUZZ, gen_light_buzz, 0.35f},
    {SFX_STEP, gen_step, 0.8f},
    {SFX_VENT, gen_vent, 0.7f},
    {SFX_AMBIENT, gen_ambient, 0.45f},
    {SFX_MENU_AMBIENT, gen_menu_ambient, 0.5f},
    {SFX_BLIP, gen_blip, 0.5f},
    {SFX_STATIC, gen_static, 0.25f},
    {SFX_MASK_ON, gen_mask_on, 0.6f},
    {SFX_MASK_OFF, gen_mask_off, 0.5f},
    {SFX_BREATH, gen_breath, 0.5f},
    {SFX_STINGER, gen_stinger, 0.8f},
    {SFX_SCREAM, gen_scream, 1.0f},
    {SFX_CHIME, gen_chime, 0.7f},
    {SFX_POWER_DOWN, gen_power_down, 0.9f},
    {SFX_KNOCK, gen_knock, 0.9f},
    {SFX_HOUR, gen_hour, 0.4f},
    {SFX_UI_MOVE, gen_ui_move, 0.3f},
    {SFX_UI_OK, gen_ui_ok, 0.4f},
    {SFX_RUN, gen_run, 0.8f},
    {SFX_TYPE, gen_type, 0.25f},
};

bool fnwf_sfx_init(vg_arena *arena, uint32_t seed)
{
    /* Render into a scratch buffer at the end of the arena, then pack the
     * finished PCM below it and give the scratch space back. */
    size_t base = vg_arena_mark(arena);
    size_t total = 0;
    uint8_t *packed;
    g_noise = seed | 1u;
    g_work = VG_NEW_ARRAY(arena, float, MAX_SECONDS * RATE);
    if (!g_work) return false;
    for (int i = 0; i < SFX_COUNT; i++) {
        g_recipes[i].gen();
        if (!commit(arena, g_recipes[i].id, g_len, g_recipes[i].gain)) return false;
        total += (size_t)g_len * 2u;
    }
    /* compact: slide every PCM buffer down over the scratch area. Done by
     * hand (not vg_arena_alloc, which would zero the data being moved). */
    packed = arena->base + ((base + 3u) & ~(size_t)3u);
    {
        size_t at = 0;
        for (int i = 0; i < SFX_COUNT; i++) {
            size_t bytes = g_bank[i].data_size;
            vg_memmove(packed + at, g_pcm[i], bytes);
            g_pcm[i] = (int16_t *)(void *)(packed + at);
            g_bank[i].data = packed + at;
            at += (bytes + 3u) & ~(size_t)3u;
        }
        arena->used = (size_t)(packed - arena->base) + at;
    }
    VG_UNUSED(total);
    g_work = NULL;
    return true;
}

const vg_sound *fnwf_sound(fnwf_sfx_id id) { return (id >= 0 && id < SFX_COUNT) ? &g_bank[id] : NULL; }

vg_voice fnwf_sfx_pitch(fnwf_sfx_id id, float volume, float pan, float pitch)
{
    vg_play_opt o;
    vg_memset(&o, 0, sizeof o);
    o.volume = volume;
    o.pan = pan;
    o.pitch = pitch;
    o.bus = VG_BUS_SFX;
    o.channel = -1;
    return vg_audio_play(fnwf_sound(id), &o);
}

vg_voice fnwf_sfx(fnwf_sfx_id id, float volume, float pan) { return fnwf_sfx_pitch(id, volume, pan, 1.0f); }

static vg_voice g_loop_voice[8];

void fnwf_loop(fnwf_sfx_id id, int channel, float volume, vg_bus bus)
{
    vg_play_opt o;
    if (channel < 0 || channel >= 8) return;
    if (g_loop_voice[channel] && vg_audio_playing(g_loop_voice[channel])) {
        vg_audio_set_volume(g_loop_voice[channel], volume);
        return;
    }
    vg_memset(&o, 0, sizeof o);
    o.volume = volume;
    o.loop = true;
    o.bus = bus;
    o.channel = channel;
    g_loop_voice[channel] = vg_audio_play(fnwf_sound(id), &o);
}

void fnwf_loop_stop(int channel)
{
    if (channel < 0 || channel >= 8) return;
    vg_audio_stop_channel(channel);
    g_loop_voice[channel] = 0;
}

/* ── Music box ──────────────────────────────────────────────────────── */
/* An original waltz in A minor: (MIDI note, beats). */

static const uint8_t g_tune[][2] = {
    {76, 1}, {81, 1}, {84, 1}, {83, 2}, {81, 1}, {80, 1}, {81, 1}, {83, 1}, {76, 3},
    {77, 1}, {76, 1}, {74, 1}, {72, 2}, {71, 1}, {69, 1}, {72, 1}, {76, 1}, {74, 3},
    {76, 1}, {81, 1}, {84, 1}, {86, 2}, {84, 1}, {83, 1}, {80, 1}, {76, 1}, {81, 3},
};

static struct {
    bool on;
    int note;
    float t;
    float beat;
} g_box;

static float midi_hz(int m) { return 440.0f * vg_powf(2.0f, (float)(m - 69) / 12.0f); }

void fnwf_musicbox_start(void)
{
    g_box.on = true;
    g_box.note = 0;
    g_box.t = 0.0f;
    g_box.beat = 0.34f;
}

void fnwf_musicbox_stop(void) { g_box.on = false; }

void fnwf_musicbox_update(float dt)
{
    int count = (int)(sizeof g_tune / sizeof g_tune[0]);
    if (!g_box.on) return;
    g_box.t -= dt;
    if (g_box.t > 0.0f) return;
    {
        int m = g_tune[g_box.note][0];
        float beats = (float)g_tune[g_box.note][1];
        float f = midi_hz(m);
        vg_audio_tone(f, g_box.beat * beats * 1.8f + 0.25f, VG_WAVE_SINE, 0.32f, -0.7f, VG_BUS_MUSIC);
        vg_audio_tone(f * 2.0f, g_box.beat * beats * 0.8f + 0.1f, VG_WAVE_TRIANGLE, 0.08f, -0.7f, VG_BUS_MUSIC);
        g_box.t += g_box.beat * beats;
        g_box.note = (g_box.note + 1) % count;
    }
}
