/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Unit tests for the Vigia engine and the FNWF rules. Hosted (uses libc and
 * libm as the reference implementation).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fnwf_ai.h"
#include "vg_audio.h"
#include "vg_font.h"
#include "vg_fmt.h"
#include "vg_math.h"
#include "vg_save.h"

static int g_fail, g_pass;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (cond) {                                                              \
            g_pass++;                                                            \
        } else {                                                                 \
            g_fail++;                                                            \
            printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);             \
        }                                                                        \
    } while (0)

static void test_math(void)
{
    float worst_sin = 0, worst_atan = 0, worst_exp = 0, worst_log = 0, worst_sqrt = 0, worst_pow = 0;
    for (float x = -50.0f; x <= 50.0f; x += 0.01f) {
        worst_sin = fmaxf(worst_sin, fabsf(vg_sinf(x) - sinf(x)));
        worst_sin = fmaxf(worst_sin, fabsf(vg_cosf(x) - cosf(x)));
        worst_atan = fmaxf(worst_atan, fabsf(vg_atanf(x) - atanf(x)));
    }
    for (float x = -20.0f; x <= 20.0f; x += 0.01f) worst_exp = fmaxf(worst_exp, fabsf(vg_expf(x) - expf(x)) / expf(x));
    for (float x = 0.001f; x <= 1000.0f; x *= 1.01f) {
        worst_log = fmaxf(worst_log, fabsf(vg_logf(x) - logf(x)));
        worst_sqrt = fmaxf(worst_sqrt, fabsf(vg_sqrtf(x) - sqrtf(x)) / sqrtf(x));
        worst_pow = fmaxf(worst_pow, fabsf(vg_powf(x, 1.7f) - powf(x, 1.7f)) / powf(x, 1.7f));
    }
    printf("  math max error: sin/cos %.2g atan %.2g exp %.2g log %.2g sqrt %.2g pow %.2g\n", worst_sin, worst_atan,
           worst_exp, worst_log, worst_sqrt, worst_pow);
    CHECK(worst_sin < 1e-5f);
    CHECK(worst_atan < 1e-5f);
    CHECK(worst_exp < 1e-5f);
    CHECK(worst_log < 1e-5f);
    CHECK(worst_sqrt < 1e-6f);
    CHECK(worst_pow < 1e-4f);
    CHECK(vg_floorf(-1.5f) == -2.0f && vg_floorf(1.5f) == 1.0f && vg_ceilf(1.2f) == 2.0f);
    CHECK(fabsf(vg_atan2f(-1.0f, -1.0f) - atan2f(-1.0f, -1.0f)) < 1e-5f);
    CHECK(fabsf(vg_tanf(0.7f) - tanf(0.7f)) < 1e-5f);
}

static void test_fmt(void)
{
    char b[64];
    vg_fmt(b, sizeof b, "%d|%5d|%-4d|%05d|%x|%X|%u", -42, 7, 3, 42, 255, 255, 4000000000u);
    CHECK(!strcmp(b, "-42|    7|3   |00042|ff|FF|4000000000"));
    vg_fmt(b, sizeof b, "%s|%.2s|%c|%%|%.2f|%.0f", "abc", "xyz", 'Q', 3.14159, 2.5);
    CHECK(!strcmp(b, "abc|xy|Q|%|3.14|3"));
    vg_fmt(b, sizeof b, "%d:%02d", 5, 7);
    CHECK(!strcmp(b, "5:07"));
    CHECK(vg_fmt(b, 6, "%s", "truncate me") == 5 && !strcmp(b, "trunc"));
    vg_fmt_template(b, sizeof b, "Power: %d%% (%s)", "ok", 77);
    CHECK(!strcmp(b, "Power: 77% (ok)"));
}

static void test_utf8_crc(void)
{
    const char *s = "Aç€😀\xff";
    CHECK(vg_utf8_next(&s) == 'A');
    CHECK(vg_utf8_next(&s) == 0xE7);
    CHECK(vg_utf8_next(&s) == 0x20AC);
    CHECK(vg_utf8_next(&s) == 0x1F600);
    CHECK(vg_utf8_next(&s) == 0xFFFD);
    CHECK(*s == 0);
    CHECK(vg_crc32(0, "123456789", 9) == 0xCBF43926u);
}

static void test_save(void)
{
    unsigned char payload[64], file[128];
    vg_writer w;
    vg_reader r;
    const uint8_t *p;
    size_t plen, n;
    uint16_t ver;
    char str[16];
    vg_writer_init(&w, payload, sizeof payload);
    vg_w_u8(&w, 7);
    vg_w_i32(&w, -123456);
    vg_w_f32(&w, 3.5f);
    vg_w_str(&w, "cedro");
    vg_w_bool(&w, true);
    CHECK(!w.err);
    n = vg_save_wrap(file, sizeof file, "TEST", 3, payload, w.len);
    CHECK(n == w.len + VG_SAVE_HEADER);
    CHECK(vg_save_unwrap(file, n, "TEST", &ver, &p, &plen) && ver == 3 && plen == w.len);
    vg_reader_init(&r, p, plen);
    CHECK(vg_r_u8(&r) == 7);
    CHECK(vg_r_i32(&r) == -123456);
    CHECK(vg_r_f32(&r) == 3.5f);
    vg_r_str(&r, str, sizeof str);
    CHECK(!strcmp(str, "cedro"));
    CHECK(vg_r_bool(&r) && !r.err);
    vg_r_u8(&r);
    CHECK(r.err); /* reading past the end is detected, not undefined */
    file[VG_SAVE_HEADER + 2] ^= 0x40;
    CHECK(!vg_save_unwrap(file, n, "TEST", &ver, &p, &plen)); /* corruption detected */
    CHECK(!vg_save_unwrap(file, n - 1, "TEST", &ver, &p, &plen));
    CHECK(!vg_save_unwrap(file, n, "NOPE", &ver, &p, &plen));
}

static void test_rng(void)
{
    vg_rng r;
    int hist[20] = {0};
    bool in_range = true;
    vg_rng_seed(&r, 42, 1);
    for (int i = 0; i < 200000; i++) {
        int v = vg_rng_range(&r, 1, 20);
        if (v < 1 || v > 20) in_range = false;
        else hist[v - 1]++;
    }
    CHECK(in_range);
    for (int i = 0; i < 20; i++) CHECK(hist[i] > 9000 && hist[i] < 11000);
}

static void test_font(void)
{
    static unsigned char mem[8 << 20];
    vg_arena a;
    vg_font f;
    const char *pt = "ÁÀÂÃÉÊÍÓÔÕÚÇáàâãéêíóôõúç";
    int missing = 0;
    vg_arena_init(&a, mem, sizeof mem);
    CHECK(vg_font_build_pixel(&f, &a, 4));
    for (int c = 32; c < 127; c++)
        if (f.ascii[c] < 0) missing++;
    CHECK(missing == 0);
    while (*pt) {
        uint32_t cp = vg_utf8_next(&pt);
        bool found = false;
        for (int i = 0; i < f.count; i++)
            if (f.glyphs[i].cp == cp) found = true;
        if (!found) {
            printf("  missing glyph U+%04X\n", (unsigned)cp);
            missing++;
        }
    }
    CHECK(missing == 0);
    for (int i = 1; i < f.count; i++) CHECK(f.glyphs[i - 1].cp < f.glyphs[i].cp);
}

static void test_audio(void)
{
    int16_t out[512 * 2];
    int peak = 0;
    vg_audio_init(48000);
    vg_audio_master(100);
    CHECK(vg_audio_tone(440.0f, 0.05f, VG_WAVE_SINE, 1.0f, -1.0f, VG_BUS_SFX) != 0);
    vg_audio_mix(out, 512);
    for (int i = 0; i < 1024; i++) peak = peak > abs(out[i]) ? peak : abs(out[i]);
    CHECK(peak > 1000);
    /* hard left: left louder than right */
    {
        long l = 0, rr = 0;
        for (int i = 0; i < 512; i++) {
            l += labs(out[i * 2]);
            rr += labs(out[i * 2 + 1]);
        }
        CHECK(l > rr * 3);
    }
    vg_audio_stop_all();
    vg_audio_mix(out, 512);
    peak = 0;
    for (int i = 0; i < 1024; i++) peak = peak > abs(out[i]) ? peak : abs(out[i]);
    CHECK(peak == 0);
}

/* Runs a 6-minute night with fixed choices; returns the attacker or -1. */
static int simulate(const int ai_levels[4], bool left_closed, bool right_closed, bool mask, fnwf_cam watch, int *knocks,
                    uint64_t seed)
{
    fnwf_ai ai;
    vg_rng rng;
    vg_rng_seed(&rng, seed, 7);
    fnwf_ai_init(&ai, 7, ai_levels);
    for (int f = 0; f < 360 * 30; f++) {
        fnwf_ai_update(&ai, &rng, 1.0f / 30.0f, watch, left_closed, right_closed, mask);
        if (fnwf_ai_attacker(&ai) >= 0) break;
    }
    if (knocks) *knocks = ai.sonk.knocks;
    return fnwf_ai_attacker(&ai);
}

static void test_ai(void)
{
    const int boss[4] = {20, 20, 0, 0};
    const int sonk[4] = {0, 0, 0, 20};
    const int alice[4] = {0, 0, 20, 0};
    int knocks = 0, attacks = 0;
    /* doors shut: Cedro and Eser can never get in */
    for (uint64_t s = 1; s <= 20; s++) attacks += simulate(boss, true, true, false, CAM_NONE, NULL, s) >= 0;
    CHECK(attacks == 0);
    /* doors open at AI 20: someone always gets in */
    attacks = 0;
    for (uint64_t s = 1; s <= 20; s++) attacks += simulate(boss, false, false, false, CAM_NONE, NULL, s) >= 0;
    CHECK(attacks == 20);
    /* Sonk: left door shut → he knocks, never attacks (the original bug made
     * him harmless even with the door open) */
    CHECK(simulate(sonk, true, false, false, CAM_NONE, &knocks, 3) < 0);
    CHECK(knocks > 0);
    CHECK(simulate(sonk, false, false, false, CAM_NONE, NULL, 3) == CHAR_SONK);
    /* Alice: the mask always saves you; without it she gets you */
    attacks = 0;
    for (uint64_t s = 1; s <= 10; s++) attacks += simulate(alice, false, false, true, CAM_NONE, NULL, s) >= 0;
    CHECK(attacks == 0);
    CHECK(simulate(alice, true, true, false, CAM_NONE, NULL, 5) == CHAR_ALICE);
    /* secret mode only at 40/40/40/40 */
    {
        fnwf_ai a;
        const int forty[4] = {40, 40, 40, 40}, almost[4] = {40, 40, 40, 39};
        fnwf_ai_init(&a, 7, forty);
        CHECK(a.secret);
        fnwf_ai_init(&a, 7, almost);
        CHECK(!a.secret);
        fnwf_ai_init(&a, 3, NULL);
        CHECK(a.sonk.active); /* Sonk joins on night 3 */
        fnwf_ai_init(&a, 1, NULL);
        CHECK(!a.bots[CHAR_ALICE].active && !a.sonk.active);
    }
}

int main(void)
{
    printf("vigia/fnwf unit tests\n");
    test_math();
    test_fmt();
    test_utf8_crc();
    test_save();
    test_rng();
    test_font();
    test_audio();
    test_ai();
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
