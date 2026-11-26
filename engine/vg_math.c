/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — single-precision math without libm.
 *
 * Accuracy target is "good for games" (about 1e-6 relative for sin/cos,
 * 1e-5 for the rest); tests/test_math.c checks it against the host libm.
 */
#include "vg_math.h"

typedef union {
    float f;
    uint32_t u;
} f32_bits;

float vg_floorf(float x)
{
    float t;
    if (x >= 8388608.0f || x <= -8388608.0f || x != x) return x; /* already integral or NaN */
    t = (float)(int32_t)x;
    return t > x ? t - 1.0f : t;
}

float vg_ceilf(float x)
{
    float t;
    if (x >= 8388608.0f || x <= -8388608.0f || x != x) return x;
    t = (float)(int32_t)x;
    return t < x ? t + 1.0f : t;
}

float vg_roundf(float x) { return x >= 0.0f ? vg_floorf(x + 0.5f) : -vg_floorf(-x + 0.5f); }

float vg_fmodf(float x, float y)
{
    float q;
    if (y == 0.0f) return 0.0f;
    q = x / y;
    q = q < 0.0f ? vg_ceilf(q) : vg_floorf(q);
    return x - q * y;
}

float vg_sqrtf(float x)
{
    f32_bits b;
    float r;
    if (x <= 0.0f) return 0.0f;
    /* Bit-hack estimate, then three Newton steps on 1/sqrt. */
    b.f = x;
    b.u = 0x5f3759dfu - (b.u >> 1);
    r = b.f;
    r = r * (1.5f - 0.5f * x * r * r);
    r = r * (1.5f - 0.5f * x * r * r);
    r = r * (1.5f - 0.5f * x * r * r);
    return x * r;
}

/* sin on [-pi/4, pi/4] and cos on the same range (minimax polynomials). */
static float sin_kernel(float x)
{
    float x2 = x * x;
    return x * (1.0f + x2 * (-1.6666667163e-01f + x2 * (8.3333337680e-03f + x2 * (-1.9841270114e-04f + x2 * 2.7557314297e-06f))));
}

static float cos_kernel(float x)
{
    float x2 = x * x;
    return 1.0f + x2 * (-0.5f + x2 * (4.1666667908e-02f + x2 * (-1.3888889225e-03f + x2 * 2.4801587642e-05f)));
}

/* Reduces x to r in [-pi/4, pi/4] and returns the quadrant (0..3). */
static int reduce_quadrant(float x, float *r)
{
    /* Cody–Waite with a split pi/2 for precision at moderate magnitudes. */
    const float inv_pio2 = 0.636619772367581f;
    const float pio2_hi = 1.5707962513f;
    const float pio2_lo = 7.5497894159e-08f;
    float k = vg_roundf(x * inv_pio2);
    int q = (int)k;
    *r = (x - k * pio2_hi) - k * pio2_lo;
    return q & 3;
}

float vg_sinf(float x)
{
    float r;
    switch (reduce_quadrant(x, &r)) {
    case 0: return sin_kernel(r);
    case 1: return cos_kernel(r);
    case 2: return -sin_kernel(r);
    default: return -cos_kernel(r);
    }
}

float vg_cosf(float x)
{
    float r;
    switch (reduce_quadrant(x, &r)) {
    case 0: return cos_kernel(r);
    case 1: return -sin_kernel(r);
    case 2: return -cos_kernel(r);
    default: return sin_kernel(r);
    }
}

float vg_tanf(float x)
{
    float c = vg_cosf(x);
    if (c == 0.0f) c = 1e-30f;
    return vg_sinf(x) / c;
}

float vg_atanf(float x)
{
    /* Range-reduce to |x| <= tan(pi/12), then a short odd polynomial. */
    bool neg = x < 0.0f;
    bool inv = false;
    bool shifted = false;
    float r;
    if (neg) x = -x;
    if (x > 1.0f) {
        x = 1.0f / x;
        inv = true;
    }
    if (x > 0.2679491924f) { /* tan(pi/12) */
        const float s3 = 1.7320508076f;
        x = (x * s3 - 1.0f) / (s3 + x);
        shifted = true;
    }
    {
        float x2 = x * x;
        r = x * (1.0f + x2 * (-0.3333333333f + x2 * (0.2f + x2 * (-0.1428571429f + x2 * 0.1111111111f))));
    }
    if (shifted) r += VG_PI / 6.0f;
    if (inv) r = VG_PI * 0.5f - r;
    return neg ? -r : r;
}

float vg_atan2f(float y, float x)
{
    if (x > 0.0f) return vg_atanf(y / x);
    if (x < 0.0f) return y >= 0.0f ? vg_atanf(y / x) + VG_PI : vg_atanf(y / x) - VG_PI;
    if (y > 0.0f) return VG_PI * 0.5f;
    if (y < 0.0f) return -VG_PI * 0.5f;
    return 0.0f;
}

float vg_expf(float x)
{
    /* e^x = 2^k * e^r, |r| <= ln2/2. */
    const float ln2 = 0.69314718056f;
    f32_bits b;
    float k, r, p;
    if (x > 88.0f) return 3.4e38f;
    if (x < -87.0f) return 0.0f;
    k = vg_roundf(x / ln2);
    r = x - k * ln2;
    p = 1.0f + r * (1.0f + r * (0.5f + r * (1.6666667e-1f + r * (4.1666668e-2f + r * (8.3333338e-3f + r * 1.3888889e-3f)))));
    b.u = (uint32_t)((int32_t)k + 127) << 23;
    return p * b.f;
}

float vg_logf(float x)
{
    /* x = m * 2^e, m in [sqrt(1/2), sqrt(2)); log(m) via atanh series. */
    f32_bits b;
    int e;
    float m, s, s2;
    if (x <= 0.0f) return -3.4e38f;
    b.f = x;
    e = (int)((b.u >> 23) & 0xFFu) - 127;
    b.u = (b.u & 0x007FFFFFu) | 0x3F800000u;
    m = b.f;
    if (m > 1.41421356f) {
        m *= 0.5f;
        e++;
    }
    s = (m - 1.0f) / (m + 1.0f);
    s2 = s * s;
    return 2.0f * s * (1.0f + s2 * (0.33333333f + s2 * (0.2f + s2 * (0.14285714f + s2 * 0.11111111f)))) + (float)e * 0.69314718056f;
}

float vg_powf(float x, float y)
{
    if (y == 0.0f) return 1.0f;
    if (x == 0.0f) return 0.0f;
    if (x < 0.0f) {
        /* Only integral exponents are defined for negative bases. */
        float yi = vg_floorf(y);
        float r;
        if (yi != y) return 0.0f;
        r = vg_expf(y * vg_logf(-x));
        return ((int32_t)yi & 1) ? -r : r;
    }
    return vg_expf(y * vg_logf(x));
}

float vg_approachf(float cur, float target, float step)
{
    if (cur < target) return cur + step > target ? target : cur + step;
    if (cur > target) return cur - step < target ? target : cur - step;
    return cur;
}

float vg_ease_out_cubic(float t)
{
    float u;
    t = vg_saturate(t);
    u = 1.0f - t;
    return 1.0f - u * u * u;
}

float vg_ease_in_out(float t)
{
    t = vg_saturate(t);
    return t * t * (3.0f - 2.0f * t);
}

float vg_smoothstep(float e0, float e1, float x)
{
    float t = vg_saturate((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

/* ── PCG32 ──────────────────────────────────────────────────────────── */

void vg_rng_seed(vg_rng *r, uint64_t seed, uint64_t stream)
{
    r->state = 0;
    r->inc = (stream << 1u) | 1u;
    vg_rng_u32(r);
    r->state += seed;
    vg_rng_u32(r);
}

uint32_t vg_rng_u32(vg_rng *r)
{
    uint64_t old = r->state;
    uint32_t xorshifted, rot;
    r->state = old * 6364136223846793005ull + r->inc;
    xorshifted = (uint32_t)(((old >> 18u) ^ old) >> 27u);
    rot = (uint32_t)(old >> 59u);
    return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
}

int vg_rng_range(vg_rng *r, int lo, int hi)
{
    uint32_t span, limit, v;
    if (hi <= lo) return lo;
    span = (uint32_t)(hi - lo) + 1u;
    /* Rejection sampling: no modulo bias. */
    limit = (uint32_t)(0u - span) % span;
    do {
        v = vg_rng_u32(r);
    } while (v < limit);
    return lo + (int)(v % span);
}

float vg_rng_float(vg_rng *r, float lo, float hi)
{
    float u = (float)(vg_rng_u32(r) >> 8) * (1.0f / 16777216.0f);
    return lo + (hi - lo) * u;
}

bool vg_rng_chance(vg_rng *r, float p) { return vg_rng_float(r, 0.0f, 1.0f) < p; }
