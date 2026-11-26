/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — software audio mixer.
 *
 * Sound blob ("VGSN", little-endian):
 *   "VGSN" u32 rate u32 frames u16 format u16 channels(=1) u32 data_size data...
 * ADPCM is plain IMA (low nibble first), starting from predictor 0 / index 0.
 */
#include "vg_audio.h"
#include "vg_math.h"

#define MAX_VOICES 24
#define MIX_CHUNK 256

static const int16_t ima_steps[89] = {
    7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,
    31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,
    130,   143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,   494,
    544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
    2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,
    9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767,
};
static const int8_t ima_index[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};

typedef struct voice {
    uint32_t id;
    bool active;
    bool loop;
    bool is_tone;
    int channel;
    vg_bus bus;
    int32_t vol;  /* 0..256 */
    int32_t gl, gr; /* pan gains 0..256 */
    /* sample playback */
    const vg_sound *snd;
    uint32_t pos;   /* integer source frame of s0 */
    uint32_t frac;  /* 16.16 fraction between s0 and s1 */
    uint32_t step;  /* 16.16 */
    int32_t s0, s1;
    uint32_t dec_next; /* next frame index to decode */
    int32_t pred;
    int idx;
    /* tone */
    vg_wave wave;
    uint32_t phase, phase_inc; /* 32-bit phase accumulator */
    uint32_t tone_left, tone_total;
    uint32_t noise;
} voice;

static voice g_voices[MAX_VOICES];
static uint32_t g_next_id = 1;
static int g_rate = 48000;
static int32_t g_master = 256;
static int32_t g_bus[VG_BUS_COUNT] = {256, 256};
static bool g_paused;
static int16_t g_sine[256];

bool vg_sound_load(vg_sound *s, const uint8_t *d, size_t size)
{
    vg_memset(s, 0, sizeof *s);
    if (size < 20 || vg_memcmp(d, "VGSN", 4) != 0) return false;
    s->rate = (int)vg_rd32(d + 4);
    s->frames = vg_rd32(d + 8);
    s->format = vg_rd16(d + 12);
    s->data_size = vg_rd32(d + 16);
    s->data = d + 20;
    if (20u + s->data_size > size || s->rate <= 0) return false;
    if (s->format == VG_SND_PCM16 && s->data_size < s->frames * 2u) return false;
    if (s->format == VG_SND_ADPCM && s->data_size * 2u < s->frames) return false;
    return true;
}

void vg_audio_init(int output_rate)
{
    g_rate = output_rate > 0 ? output_rate : 48000;
    vg_memset(g_voices, 0, sizeof g_voices);
    for (int i = 0; i < 256; i++) g_sine[i] = (int16_t)(vg_sinf((float)i / 256.0f * VG_TAU) * 32767.0f);
}

int vg_audio_rate(void) { return g_rate; }

static void set_pan(voice *v, float pan)
{
    /* equal-power-ish: linear in the middle, full on the near side */
    pan = vg_clampf(pan, -1.0f, 1.0f);
    v->gl = (int32_t)(256.0f * (pan <= 0.0f ? 1.0f : 1.0f - pan * 0.85f));
    v->gr = (int32_t)(256.0f * (pan >= 0.0f ? 1.0f : 1.0f + pan * 0.85f));
}

static voice *alloc_voice(int channel)
{
    voice *best = NULL;
    if (channel >= 0 && channel < MAX_VOICES) {
        best = &g_voices[channel];
    } else {
        /* channels below 8 are reserved for explicit use */
        for (int i = 8; i < MAX_VOICES; i++) {
            if (!g_voices[i].active) {
                best = &g_voices[i];
                break;
            }
        }
        if (!best) {
            /* steal the voice that has been playing the longest one-shot */
            uint32_t oldest = 0xFFFFFFFFu;
            for (int i = 8; i < MAX_VOICES; i++) {
                if (!g_voices[i].loop && g_voices[i].id < oldest) {
                    oldest = g_voices[i].id;
                    best = &g_voices[i];
                }
            }
        }
    }
    if (!best) return NULL;
    vg_memset(best, 0, sizeof *best);
    best->id = g_next_id++;
    if (g_next_id == 0) g_next_id = 1;
    best->channel = channel;
    return best;
}

static int32_t decode_next(voice *v)
{
    const vg_sound *s = v->snd;
    uint32_t i = v->dec_next;
    int32_t sample;
    if (i >= s->frames) {
        if (!v->loop) return 0;
        i = 0;
        v->dec_next = 0;
        v->pred = 0;
        v->idx = 0;
    }
    if (s->format == VG_SND_PCM16) {
        sample = (int16_t)vg_rd16(s->data + i * 2u);
    } else {
        uint8_t byte = s->data[i >> 1];
        int nib = (i & 1u) ? (byte >> 4) : (byte & 0x0F);
        int step = ima_steps[v->idx];
        int diff = step >> 3;
        if (nib & 4) diff += step;
        if (nib & 2) diff += step >> 1;
        if (nib & 1) diff += step >> 2;
        if (nib & 8) diff = -diff;
        v->pred += diff;
        if (v->pred > 32767) v->pred = 32767;
        if (v->pred < -32768) v->pred = -32768;
        v->idx += ima_index[nib];
        if (v->idx < 0) v->idx = 0;
        if (v->idx > 88) v->idx = 88;
        sample = v->pred;
    }
    v->dec_next = i + 1;
    return sample;
}

vg_voice vg_audio_play(const vg_sound *s, const vg_play_opt *opt)
{
    voice *v;
    float vol = 1.0f, pan = 0.0f, pitch = 1.0f;
    if (!s || !s->data || s->frames == 0) return 0;
    v = alloc_voice(opt ? opt->channel : -1);
    if (!v) return 0;
    if (opt) {
        vol = opt->volume;
        pan = opt->pan;
        pitch = opt->pitch > 0.0f ? opt->pitch : 1.0f;
        v->loop = opt->loop;
        v->bus = opt->bus;
    }
    v->snd = s;
    v->vol = (int32_t)(vg_clampf(vol, 0.0f, 2.0f) * 256.0f);
    set_pan(v, pan);
    v->step = (uint32_t)((float)s->rate * pitch / (float)g_rate * 65536.0f);
    v->s0 = decode_next(v);
    v->s1 = decode_next(v);
    v->pos = 0;
    v->active = true;
    return v->id;
}

vg_voice vg_audio_tone(float freq, float seconds, vg_wave wave, float volume, float pan, vg_bus bus)
{
    voice *v = alloc_voice(-1);
    if (!v) return 0;
    v->is_tone = true;
    v->wave = wave;
    v->bus = bus;
    v->vol = (int32_t)(vg_clampf(volume, 0.0f, 2.0f) * 256.0f);
    set_pan(v, pan);
    v->phase_inc = (uint32_t)(freq / (float)g_rate * 4294967296.0f);
    v->tone_total = v->tone_left = (uint32_t)(seconds * (float)g_rate);
    v->noise = 0x12345u ^ v->id;
    v->active = v->tone_total > 0;
    return v->id;
}

static voice *find(vg_voice id)
{
    if (!id) return NULL;
    for (int i = 0; i < MAX_VOICES; i++)
        if (g_voices[i].active && g_voices[i].id == id) return &g_voices[i];
    return NULL;
}

void vg_audio_stop(vg_voice id)
{
    voice *v = find(id);
    if (v) v->active = false;
}

void vg_audio_stop_channel(int channel)
{
    if (channel >= 0 && channel < MAX_VOICES) g_voices[channel].active = false;
}

void vg_audio_stop_bus(vg_bus bus)
{
    for (int i = 0; i < MAX_VOICES; i++)
        if (g_voices[i].bus == bus) g_voices[i].active = false;
}

void vg_audio_stop_all(void)
{
    for (int i = 0; i < MAX_VOICES; i++) g_voices[i].active = false;
}

bool vg_audio_playing(vg_voice id) { return find(id) != NULL; }

void vg_audio_set_volume(vg_voice id, float volume)
{
    voice *v = find(id);
    if (v) v->vol = (int32_t)(vg_clampf(volume, 0.0f, 2.0f) * 256.0f);
}

void vg_audio_set_pan(vg_voice id, float pan)
{
    voice *v = find(id);
    if (v) set_pan(v, pan);
}

void vg_audio_master(int vol) { g_master = (int32_t)VG_CLAMP(vol, 0, 100) * 256 / 100; }

void vg_audio_bus_volume(vg_bus bus, int vol)
{
    if ((int)bus >= 0 && bus < VG_BUS_COUNT) g_bus[bus] = (int32_t)VG_CLAMP(vol, 0, 100) * 256 / 100;
}

void vg_audio_pause(bool paused) { g_paused = paused; }

static int32_t tone_sample(voice *v)
{
    int32_t s;
    uint32_t ph = v->phase;
    switch (v->wave) {
    case VG_WAVE_SQUARE: s = (ph & 0x80000000u) ? 12000 : -12000; break;
    case VG_WAVE_TRIANGLE: {
        int32_t t = (int32_t)(ph >> 16); /* 0..65535 */
        s = t < 32768 ? t * 2 - 32768 : 98303 - t * 2;
        s = s * 3 / 4;
    } break;
    case VG_WAVE_NOISE:
        v->noise ^= v->noise << 13;
        v->noise ^= v->noise >> 17;
        v->noise ^= v->noise << 5;
        s = (int32_t)(v->noise & 0xFFFFu) - 32768;
        s /= 2;
        break;
    default: s = g_sine[ph >> 24]; break;
    }
    v->phase += v->phase_inc;
    /* short attack, exponential-ish release: music-box pluck */
    {
        uint32_t done = v->tone_total - v->tone_left;
        uint32_t att = (uint32_t)g_rate / 200u + 1u;
        int32_t env = done < att ? (int32_t)(done * 256u / att) : (int32_t)((uint64_t)v->tone_left * 256u / v->tone_total);
        s = (s * env) >> 8;
    }
    v->tone_left--;
    if (v->tone_left == 0) v->active = false;
    return s;
}

void vg_audio_mix(int16_t *out, int frames)
{
    static int32_t acc[MIX_CHUNK * 2];
    while (frames > 0) {
        int n = frames > MIX_CHUNK ? MIX_CHUNK : frames;
        vg_memset(acc, 0, (size_t)n * 2u * sizeof(int32_t));
        if (!g_paused) {
            for (int vi = 0; vi < MAX_VOICES; vi++) {
                voice *v = &g_voices[vi];
                int32_t gain;
                int32_t gl, gr;
                if (!v->active) continue;
                gain = (v->vol * g_bus[v->bus] >> 8) * g_master >> 8;
                gl = gain * v->gl >> 8;
                gr = gain * v->gr >> 8;
                for (int i = 0; i < n && v->active; i++) {
                    int32_t s;
                    if (v->is_tone) {
                        s = tone_sample(v);
                    } else {
                        s = v->s0 + (int32_t)(((int64_t)(v->s1 - v->s0) * (int32_t)(v->frac >> 4)) >> 12);
                        v->frac += v->step;
                        while (v->frac >= 65536u) {
                            v->frac -= 65536u;
                            v->pos++;
                            if (v->pos >= v->snd->frames) {
                                if (!v->loop) {
                                    v->active = false;
                                    break;
                                }
                                v->pos = 0; /* decode_next() wraps the decoder itself */
                            }
                            v->s0 = v->s1;
                            v->s1 = decode_next(v);
                        }
                    }
                    acc[i * 2] += (s * gl) >> 8;
                    acc[i * 2 + 1] += (s * gr) >> 8;
                }
            }
        }
        for (int i = 0; i < n * 2; i++) {
            int32_t s = acc[i];
            /* soft knee above ~75% so stacked jumpscare sounds don't crackle */
            if (s > 24576) s = 24576 + (s - 24576) / 4;
            if (s < -24576) s = -24576 + (s + 24576) / 4;
            if (s > 32767) s = 32767;
            if (s < -32768) s = -32768;
            out[i] = (int16_t)s;
        }
        out += n * 2;
        frames -= n;
    }
}
