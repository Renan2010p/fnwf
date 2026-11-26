/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — a small, freestanding printf.
 *
 * Supported: %d %i %u %x %X %c %s %% and %f, with the flags '-', '0', '+',
 * ' ', a width and a precision (".N" for floats and strings). Length
 * modifiers 'l' and 'll' are accepted for integers.
 */
#ifndef VG_FMT_H
#define VG_FMT_H

#include "vg_base.h"

/* Always NUL-terminates when cap > 0. Returns the length written (truncated
 * output is cut, never overflowed). */
int vg_vfmt(char *buf, size_t cap, const char *fmt, va_list ap);
int vg_fmt(char *buf, size_t cap, const char *fmt, ...) VG_PRINTF_LIKE(3, 4);

/* Replaces each "%s" in `tmpl` with `arg` and "%d" with `num`. Used for
 * translated templates so the format string never comes from data. */
int vg_fmt_template(char *buf, size_t cap, const char *tmpl, const char *arg, int num);

#endif
