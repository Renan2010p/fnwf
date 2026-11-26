/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — memory, strings, UTF-8, CRC32, arenas and logging.
 */
#include "vg_base.h"
#include "vg_fmt.h"

/* ── Memory ─────────────────────────────────────────────────────────── */

void *vg_memcpy(void *dst, const void *src, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    /* Word copy when both sides are aligned: this is the hot path for
     * blitting surfaces. */
    if ((((uintptr_t)d | (uintptr_t)s) & 7u) == 0) {
        uint64_t *dq = (uint64_t *)d;
        const uint64_t *sq = (const uint64_t *)s;
        while (n >= 32) {
            dq[0] = sq[0];
            dq[1] = sq[1];
            dq[2] = sq[2];
            dq[3] = sq[3];
            dq += 4;
            sq += 4;
            n -= 32;
        }
        d = (uint8_t *)dq;
        s = (const uint8_t *)sq;
    }
    if ((((uintptr_t)d | (uintptr_t)s) & 3u) == 0) {
        uint32_t *dw = (uint32_t *)d;
        const uint32_t *sw = (const uint32_t *)s;
        while (n >= 16) {
            dw[0] = sw[0];
            dw[1] = sw[1];
            dw[2] = sw[2];
            dw[3] = sw[3];
            dw += 4;
            sw += 4;
            n -= 16;
        }
        while (n >= 4) {
            *dw++ = *sw++;
            n -= 4;
        }
        d = (uint8_t *)dw;
        s = (const uint8_t *)sw;
    }
    while (n--) *d++ = *s++;
    return dst;
}

void *vg_memmove(void *dst, const void *src, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d == s || n == 0) return dst;
    if (d < s || d >= s + n) return vg_memcpy(dst, src, n);
    d += n;
    s += n;
    while (n--) *--d = *--s;
    return dst;
}

void *vg_memset(void *dst, int value, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    uint8_t v = (uint8_t)value;
    if (((uintptr_t)d & 3u) == 0) {
        uint32_t w = (uint32_t)v * 0x01010101u;
        uint32_t *dw = (uint32_t *)d;
        while (n >= 4) {
            *dw++ = w;
            n -= 4;
        }
        d = (uint8_t *)dw;
    }
    while (n--) *d++ = v;
    return dst;
}

int vg_memcmp(const void *a, const void *b, size_t n)
{
    const uint8_t *x = (const uint8_t *)a;
    const uint8_t *y = (const uint8_t *)b;
    for (size_t i = 0; i < n; i++) {
        if (x[i] != y[i]) return (int)x[i] - (int)y[i];
    }
    return 0;
}

/* ── Strings ────────────────────────────────────────────────────────── */

size_t vg_strlen(const char *s)
{
    size_t n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

int vg_strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (int)(uint8_t)*a - (int)(uint8_t)*b;
}

int vg_strncmp(const char *a, const char *b, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (a[i] != b[i] || !a[i]) return (int)(uint8_t)a[i] - (int)(uint8_t)b[i];
    }
    return 0;
}

bool vg_streq(const char *a, const char *b)
{
    if (!a || !b) return a == b;
    return vg_strcmp(a, b) == 0;
}

size_t vg_strlcpy(char *dst, const char *src, size_t cap)
{
    size_t n = 0;
    if (cap == 0) return 0;
    while (src && src[n] && n + 1 < cap) {
        dst[n] = src[n];
        n++;
    }
    dst[n] = '\0';
    return n;
}

uint32_t vg_utf8_next(const char **ps)
{
    const uint8_t *s = (const uint8_t *)*ps;
    uint32_t c = s[0];
    int extra;
    uint32_t min;

    if (c < 0x80) {
        *ps += 1;
        return c;
    }
    if ((c & 0xE0u) == 0xC0u) {
        c &= 0x1Fu;
        extra = 1;
        min = 0x80;
    } else if ((c & 0xF0u) == 0xE0u) {
        c &= 0x0Fu;
        extra = 2;
        min = 0x800;
    } else if ((c & 0xF8u) == 0xF0u) {
        c &= 0x07u;
        extra = 3;
        min = 0x10000;
    } else {
        *ps += 1;
        return 0xFFFDu;
    }
    for (int i = 1; i <= extra; i++) {
        if ((s[i] & 0xC0u) != 0x80u) {
            *ps += 1;
            return 0xFFFDu;
        }
        c = (c << 6) | (s[i] & 0x3Fu);
    }
    *ps += 1 + extra;
    if (c < min || c > 0x10FFFFu) return 0xFFFDu;
    return c;
}

bool vg_is_little_endian(void)
{
    const uint16_t probe = 1;
    return *(const uint8_t *)&probe == 1;
}

/* ── CRC32 (IEEE, reflected) ────────────────────────────────────────── */

uint32_t vg_crc32(uint32_t crc, const void *data, size_t len)
{
    /* Nibble-table variant: 16 entries, no static init cost, fast enough for
     * save files. */
    static const uint32_t table[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u,
        0x4DB26158u, 0x5005713Cu, 0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
        0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu,
    };
    const uint8_t *p = (const uint8_t *)data;
    crc = ~crc;
    while (len--) {
        crc ^= *p++;
        crc = (crc >> 4) ^ table[crc & 15u];
        crc = (crc >> 4) ^ table[crc & 15u];
    }
    return ~crc;
}

/* ── Arena ──────────────────────────────────────────────────────────── */

void vg_arena_init(vg_arena *a, void *mem, size_t size)
{
    a->base = (uint8_t *)mem;
    a->size = size;
    a->used = 0;
    a->peak = 0;
}

void *vg_arena_alloc(vg_arena *a, size_t size, size_t align)
{
    uintptr_t at;
    size_t pad;
    if (align < 4) align = 4;
    at = (uintptr_t)(a->base + a->used);
    pad = (size_t)((align - (at & (align - 1))) & (align - 1));
    if (a->used + pad + size > a->size) {
        vg_log("arena: out of memory (%u requested, %u free)", (unsigned)size, (unsigned)(a->size - a->used));
        return NULL;
    }
    a->used += pad;
    {
        void *p = a->base + a->used;
        a->used += size;
        if (a->used > a->peak) a->peak = a->used;
        vg_memset(p, 0, size);
        return p;
    }
}

bool vg_arena_sub(vg_arena *parent, vg_arena *child, size_t size)
{
    void *mem = vg_arena_alloc(parent, size, 16);
    if (!mem) return false;
    vg_arena_init(child, mem, size);
    return true;
}

/* ── Logging ────────────────────────────────────────────────────────── */

static void (*g_log_sink)(void *, const char *);
static void *g_log_user;

void vg_log_set_sink(void (*sink)(void *, const char *), void *user)
{
    g_log_sink = sink;
    g_log_user = user;
}

void vg_log(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    if (!g_log_sink) return;
    va_start(ap, fmt);
    vg_vfmt(buf, sizeof buf, fmt, ap);
    va_end(ap);
    g_log_sink(g_log_user, buf);
}

#ifndef VG_NDEBUG
void vg_assert_fail(const char *expr, const char *file, int line)
{
    vg_log("assertion failed: %s (%s:%d)", expr, file, line);
#if defined(__GNUC__) || defined(__clang__)
    __builtin_trap();
#else
    *(volatile int *)0 = 0;
#endif
}
#endif
