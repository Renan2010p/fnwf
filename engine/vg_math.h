/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — single-precision math without libm, plus a PCG32 RNG.
 *
 * Only `float` is used (never `double`) so the code stays fast on consoles
 * whose FPU is single precision only (PS2, PSP, Dreamcast).
 */
#ifndef VG_MATH_H
#define VG_MATH_H

#include "vg_base.h"

#define VG_PI 3.14159265358979f
#define VG_TAU 6.28318530717959f
#define VG_DEG2RAD (VG_PI / 180.0f)

static inline float vg_absf(float x) { return x < 0.0f ? -x : x; }
static inline float vg_minf(float a, float b) { return a < b ? a : b; }
static inline float vg_maxf(float a, float b) { return a > b ? a : b; }
static inline float vg_clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float vg_saturate(float v) { return vg_clampf(v, 0.0f, 1.0f); }
static inline float vg_lerpf(float a, float b, float t) { return a + (b - a) * t; }

float vg_floorf(float x);
float vg_ceilf(float x);
float vg_roundf(float x);
float vg_fmodf(float x, float y);
float vg_sqrtf(float x);
float vg_sinf(float x);
float vg_cosf(float x);
float vg_tanf(float x);
float vg_atanf(float x);
float vg_atan2f(float y, float x);
float vg_expf(float x);
float vg_logf(float x);
float vg_powf(float x, float y);

/* Moves `cur` toward `target` by at most `step`. */
float vg_approachf(float cur, float target, float step);

float vg_ease_out_cubic(float t);
float vg_ease_in_out(float t);
float vg_smoothstep(float e0, float e1, float x);

/* ── Random numbers (PCG32) ─────────────────────────────────────────── */

typedef struct vg_rng {
    uint64_t state;
    uint64_t inc;
} vg_rng;

void vg_rng_seed(vg_rng *r, uint64_t seed, uint64_t stream);
uint32_t vg_rng_u32(vg_rng *r);
/* Uniform integer in [lo, hi] (inclusive). */
int vg_rng_range(vg_rng *r, int lo, int hi);
/* Uniform float in [lo, hi). */
float vg_rng_float(vg_rng *r, float lo, float hi);
bool vg_rng_chance(vg_rng *r, float p);

/* Cheap integer hash, used for stable per-pixel noise. */
static inline uint32_t vg_hash32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

#endif
