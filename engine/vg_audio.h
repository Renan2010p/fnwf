/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — software audio mixer.
 *
 * Push model: the platform asks for N stereo frames from its main loop (or
 * its audio thread, holding its own lock) through vg_audio_mix(). Sounds are
 * 16-bit PCM or IMA-ADPCM mono, resampled with linear interpolation, panned
 * and mixed in 32-bit with a soft clip. A tiny synth plays tones for music
 * boxes and UI beeps without needing a sample.
 */
#ifndef VG_AUDIO_H
#define VG_AUDIO_H

#include "vg_base.h"

enum { VG_SND_PCM16 = 0, VG_SND_ADPCM = 1 };

typedef struct vg_sound {
    int rate;
    int format;
    uint32_t frames;
    const uint8_t *data;
    uint32_t data_size;
} vg_sound;

typedef enum vg_bus { VG_BUS_SFX = 0, VG_BUS_MUSIC = 1, VG_BUS_COUNT } vg_bus;

typedef enum vg_wave { VG_WAVE_SINE, VG_WAVE_SQUARE, VG_WAVE_TRIANGLE, VG_WAVE_NOISE } vg_wave;

typedef struct vg_play_opt {
    float volume; /* 0..1 (0 is treated as 1 when the whole struct is zero) */
    float pan;    /* -1 left .. 1 right */
    float pitch;  /* playback rate multiplier, 0 → 1 */
    bool loop;
    vg_bus bus;
    int channel;  /* >= 0: replaces whatever plays on that voice slot; < 0: any free */
} vg_play_opt;

typedef uint32_t vg_voice; /* 0 = invalid */

/* Parses a "VGSN" blob. */
bool vg_sound_load(vg_sound *s, const uint8_t *data, size_t size);

void vg_audio_init(int output_rate);
int vg_audio_rate(void);
vg_voice vg_audio_play(const vg_sound *s, const vg_play_opt *opt);
vg_voice vg_audio_tone(float freq, float seconds, vg_wave wave, float volume, float pan, vg_bus bus);
void vg_audio_stop(vg_voice v);
void vg_audio_stop_channel(int channel);
void vg_audio_stop_bus(vg_bus bus);
void vg_audio_stop_all(void);
bool vg_audio_playing(vg_voice v);
void vg_audio_set_volume(vg_voice v, float volume);
void vg_audio_set_pan(vg_voice v, float pan);
/* Volumes 0..100. */
void vg_audio_master(int vol);
void vg_audio_bus_volume(vg_bus bus, int vol);
/* Pauses/resumes every voice (used when the game is paused or loses focus). */
void vg_audio_pause(bool paused);

/* Writes `frames` interleaved stereo int16 frames. */
void vg_audio_mix(int16_t *out, int frames);

#endif
