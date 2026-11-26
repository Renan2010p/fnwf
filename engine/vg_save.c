/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — binary serialization for save files.
 */
#include "vg_save.h"

typedef union {
    float f;
    uint32_t u;
} f32_bits;

void vg_writer_init(vg_writer *w, void *buf, size_t cap)
{
    w->p = (uint8_t *)buf;
    w->cap = cap;
    w->len = 0;
    w->err = false;
}

static uint8_t *w_reserve(vg_writer *w, size_t n)
{
    uint8_t *at;
    if (w->err || w->len + n > w->cap) {
        w->err = true;
        return NULL;
    }
    at = w->p + w->len;
    w->len += n;
    return at;
}

void vg_w_u8(vg_writer *w, uint8_t v)
{
    uint8_t *p = w_reserve(w, 1);
    if (p) *p = v;
}

void vg_w_u16(vg_writer *w, uint16_t v)
{
    uint8_t *p = w_reserve(w, 2);
    if (p) vg_wr16(p, v);
}

void vg_w_u32(vg_writer *w, uint32_t v)
{
    uint8_t *p = w_reserve(w, 4);
    if (p) vg_wr32(p, v);
}

void vg_w_i32(vg_writer *w, int32_t v) { vg_w_u32(w, (uint32_t)v); }

void vg_w_f32(vg_writer *w, float v)
{
    f32_bits b;
    b.f = v;
    vg_w_u32(w, b.u);
}

void vg_w_bool(vg_writer *w, bool v) { vg_w_u8(w, v ? 1u : 0u); }

void vg_w_str(vg_writer *w, const char *s)
{
    size_t n = vg_strlen(s);
    uint8_t *p;
    if (n > 0xFFFFu) n = 0xFFFFu;
    vg_w_u16(w, (uint16_t)n);
    p = w_reserve(w, n);
    if (p) vg_memcpy(p, s, n);
}

void vg_reader_init(vg_reader *r, const void *buf, size_t len)
{
    r->p = (const uint8_t *)buf;
    r->len = len;
    r->pos = 0;
    r->err = false;
}

static const uint8_t *r_take(vg_reader *r, size_t n)
{
    const uint8_t *at;
    if (r->err || r->pos + n > r->len) {
        r->err = true;
        return NULL;
    }
    at = r->p + r->pos;
    r->pos += n;
    return at;
}

uint8_t vg_r_u8(vg_reader *r)
{
    const uint8_t *p = r_take(r, 1);
    return p ? *p : 0;
}

uint16_t vg_r_u16(vg_reader *r)
{
    const uint8_t *p = r_take(r, 2);
    return p ? vg_rd16(p) : 0;
}

uint32_t vg_r_u32(vg_reader *r)
{
    const uint8_t *p = r_take(r, 4);
    return p ? vg_rd32(p) : 0;
}

int32_t vg_r_i32(vg_reader *r) { return (int32_t)vg_r_u32(r); }

float vg_r_f32(vg_reader *r)
{
    f32_bits b;
    b.u = vg_r_u32(r);
    /* reject NaN/Inf from a hand-edited file */
    if ((b.u & 0x7F800000u) == 0x7F800000u) return 0.0f;
    return b.f;
}

bool vg_r_bool(vg_reader *r) { return vg_r_u8(r) != 0; }

void vg_r_str(vg_reader *r, char *buf, size_t cap)
{
    uint16_t n = vg_r_u16(r);
    const uint8_t *p = r_take(r, n);
    size_t k = 0;
    if (cap == 0) return;
    if (p) {
        k = n < cap - 1 ? n : cap - 1;
        vg_memcpy(buf, p, k);
    }
    buf[k] = '\0';
}

size_t vg_save_wrap(void *out, size_t cap, const char magic[4], uint16_t version, const void *payload,
                    size_t payload_len)
{
    uint8_t *o = (uint8_t *)out;
    if (cap < payload_len + VG_SAVE_HEADER) return 0;
    vg_memcpy(o, magic, 4);
    vg_wr16(o + 4, version);
    vg_wr16(o + 6, 0);
    vg_wr32(o + 8, (uint32_t)payload_len);
    vg_wr32(o + 12, vg_crc32(0, payload, payload_len));
    vg_memcpy(o + VG_SAVE_HEADER, payload, payload_len);
    return payload_len + VG_SAVE_HEADER;
}

bool vg_save_unwrap(const void *data, size_t len, const char magic[4], uint16_t *version, const uint8_t **payload,
                    size_t *payload_len)
{
    const uint8_t *d = (const uint8_t *)data;
    uint32_t n;
    if (!d || len < VG_SAVE_HEADER || vg_memcmp(d, magic, 4) != 0) return false;
    n = vg_rd32(d + 8);
    if ((size_t)n + VG_SAVE_HEADER > len) return false;
    if (vg_crc32(0, d + VG_SAVE_HEADER, n) != vg_rd32(d + 12)) return false;
    if (version) *version = vg_rd16(d + 4);
    *payload = d + VG_SAVE_HEADER;
    *payload_len = n;
    return true;
}
