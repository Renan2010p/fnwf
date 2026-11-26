/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — base definitions.
 *
 * The whole engine (and the game on top of it) is *freestanding* C99: it only
 * includes the headers the C standard guarantees without a hosted library
 * (<stddef.h>, <stdint.h>, <stdbool.h>, <stdarg.h>, <float.h>, <limits.h>).
 * No libc, no libm, no malloc. Everything the code needs from the outside
 * world goes through the `vg_host` table (see vg_app.h).
 */
#ifndef VG_BASE_H
#define VG_BASE_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdarg.h>

#define VG_VERSION_MAJOR 1
#define VG_VERSION_MINOR 0
#define VG_VERSION_PATCH 0
#define VG_VERSION_STRING "1.0.0"

#define VG_ARRAY_LEN(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define VG_MIN(a, b) ((a) < (b) ? (a) : (b))
#define VG_MAX(a, b) ((a) > (b) ? (a) : (b))
#define VG_CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : ((v) > (hi) ? (hi) : (v)))
#define VG_UNUSED(x) ((void)(x))

#if defined(__GNUC__) || defined(__clang__)
#define VG_LIKELY(x) __builtin_expect(!!(x), 1)
#define VG_UNLIKELY(x) __builtin_expect(!!(x), 0)
#define VG_PRINTF_LIKE(f, a) __attribute__((format(printf, f, a)))
#else
#define VG_LIKELY(x) (x)
#define VG_UNLIKELY(x) (x)
#define VG_PRINTF_LIKE(f, a)
#endif

/* Debug assertions route to the host's log and then trap. Release builds
 * (VG_NDEBUG) compile them out. */
#ifndef VG_NDEBUG
void vg_assert_fail(const char *expr, const char *file, int line);
#define VG_ASSERT(e) ((e) ? (void)0 : vg_assert_fail(#e, __FILE__, __LINE__))
#else
#define VG_ASSERT(e) ((void)0)
#endif

/* ── Memory and strings (no libc) ───────────────────────────────────── */

void *vg_memcpy(void *dst, const void *src, size_t n);
void *vg_memmove(void *dst, const void *src, size_t n);
void *vg_memset(void *dst, int value, size_t n);
int vg_memcmp(const void *a, const void *b, size_t n);

size_t vg_strlen(const char *s);
int vg_strcmp(const char *a, const char *b);
int vg_strncmp(const char *a, const char *b, size_t n);
bool vg_streq(const char *a, const char *b);
/* Copies at most cap-1 bytes and always terminates. Returns bytes copied. */
size_t vg_strlcpy(char *dst, const char *src, size_t cap);

/* Decodes one UTF-8 code point from *s and advances it. Invalid bytes decode
 * as U+FFFD and advance by one, so a loop over arbitrary bytes terminates. */
uint32_t vg_utf8_next(const char **s);

/* ── Byte order ─────────────────────────────────────────────────────── */
/* All on-disk formats (pak, saves) are little-endian and read byte by byte,
 * so the same files work on big-endian consoles (Wii, Wii U, PS3). */

static inline uint16_t vg_rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline uint32_t vg_rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline void vg_wr16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
static inline void vg_wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}
bool vg_is_little_endian(void);

uint32_t vg_crc32(uint32_t crc, const void *data, size_t len);

/* ── Arena allocator ────────────────────────────────────────────────── */
/* The host hands the engine one block of memory at start-up; everything is
 * carved out of it with arenas. Nothing is ever freed individually. */

typedef struct vg_arena {
    uint8_t *base;
    size_t size;
    size_t used;
    size_t peak;
} vg_arena;

void vg_arena_init(vg_arena *a, void *mem, size_t size);
/* Returns zeroed memory, or NULL when the arena is exhausted. */
void *vg_arena_alloc(vg_arena *a, size_t size, size_t align);
/* Splits `size` bytes off the end of `parent` into a child arena. */
bool vg_arena_sub(vg_arena *parent, vg_arena *child, size_t size);
static inline size_t vg_arena_mark(const vg_arena *a) { return a->used; }
static inline void vg_arena_reset(vg_arena *a, size_t mark) { a->used = mark; }

#define VG_NEW(arena, T) ((T *)vg_arena_alloc((arena), sizeof(T), sizeof(void *)))
#define VG_NEW_ARRAY(arena, T, n) ((T *)vg_arena_alloc((arena), sizeof(T) * (size_t)(n), sizeof(void *)))

/* ── Logging ────────────────────────────────────────────────────────── */

void vg_log_set_sink(void (*sink)(void *user, const char *msg), void *user);
void vg_log(const char *fmt, ...) VG_PRINTF_LIKE(1, 2);

#endif /* VG_BASE_H */
