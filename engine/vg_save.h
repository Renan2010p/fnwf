/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — binary serialization for save files.
 *
 * Every save is wrapped as:
 *   magic[4] u16 format_version u16 reserved u32 payload_size u32 crc32
 *   payload...
 * so a truncated or corrupted file is detected and ignored instead of
 * loading garbage. All values are little-endian on every platform.
 */
#ifndef VG_SAVE_H
#define VG_SAVE_H

#include "vg_base.h"

typedef struct vg_writer {
    uint8_t *p;
    size_t cap, len;
    bool err;
} vg_writer;

typedef struct vg_reader {
    const uint8_t *p;
    size_t len, pos;
    bool err;
} vg_reader;

void vg_writer_init(vg_writer *w, void *buf, size_t cap);
void vg_w_u8(vg_writer *w, uint8_t v);
void vg_w_u16(vg_writer *w, uint16_t v);
void vg_w_u32(vg_writer *w, uint32_t v);
void vg_w_i32(vg_writer *w, int32_t v);
void vg_w_f32(vg_writer *w, float v);
void vg_w_bool(vg_writer *w, bool v);
void vg_w_str(vg_writer *w, const char *s); /* u16 length + bytes */

void vg_reader_init(vg_reader *r, const void *buf, size_t len);
uint8_t vg_r_u8(vg_reader *r);
uint16_t vg_r_u16(vg_reader *r);
uint32_t vg_r_u32(vg_reader *r);
int32_t vg_r_i32(vg_reader *r);
float vg_r_f32(vg_reader *r);
bool vg_r_bool(vg_reader *r);
/* Copies into `buf` (terminated, truncated to cap-1). */
void vg_r_str(vg_reader *r, char *buf, size_t cap);
static inline bool vg_r_more(const vg_reader *r) { return !r->err && r->pos < r->len; }

#define VG_SAVE_HEADER 16

/* Wraps `payload` into `out` (needs payload_len + VG_SAVE_HEADER bytes).
 * Returns the total size, or 0 if it does not fit. */
size_t vg_save_wrap(void *out, size_t cap, const char magic[4], uint16_t version, const void *payload,
                    size_t payload_len);
/* Validates a wrapped file. On success points *payload into `data` and
 * returns true with the format version. */
bool vg_save_unwrap(const void *data, size_t len, const char magic[4], uint16_t *version, const uint8_t **payload,
                    size_t *payload_len);

#endif
