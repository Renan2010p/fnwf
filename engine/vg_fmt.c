/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Renan Lucas Vieira Hilário
 *
 * Vigia engine — a small, freestanding printf.
 */
#include "vg_fmt.h"

typedef struct out_buf {
    char *p;
    size_t cap;
    size_t len;
} out_buf;

static void put(out_buf *o, char c)
{
    if (o->len + 1 < o->cap) o->p[o->len] = c;
    o->len++;
}

static void put_n(out_buf *o, char c, int n)
{
    while (n-- > 0) put(o, c);
}

static void put_str(out_buf *o, const char *s, int n)
{
    for (int i = 0; i < n; i++) put(o, s[i]);
}

typedef struct spec {
    bool left, zero, plus, space;
    int width;
    int prec;
} spec;

static void emit_number(out_buf *o, const spec *sp, bool neg, const char *digits, int nd)
{
    char sign = 0;
    int pad;
    if (neg)
        sign = '-';
    else if (sp->plus)
        sign = '+';
    else if (sp->space)
        sign = ' ';
    pad = sp->width - nd - (sign ? 1 : 0);
    if (!sp->left && !sp->zero) put_n(o, ' ', pad);
    if (sign) put(o, sign);
    if (!sp->left && sp->zero) put_n(o, '0', pad);
    put_str(o, digits, nd);
    if (sp->left) put_n(o, ' ', pad);
}

static int utoa_rev(char *tmp, unsigned long long v, unsigned base, bool upper)
{
    const char *dig = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    int n = 0;
    do {
        tmp[n++] = dig[v % base];
        v /= base;
    } while (v);
    return n;
}

static void emit_uint(out_buf *o, const spec *sp, bool neg, unsigned long long v, unsigned base, bool upper)
{
    char rev[32], digits[32];
    int n = utoa_rev(rev, v, base, upper);
    for (int i = 0; i < n; i++) digits[i] = rev[n - 1 - i];
    emit_number(o, sp, neg, digits, n);
}

static void emit_float(out_buf *o, const spec *sp, double v)
{
    char digits[48];
    int nd = 0;
    int prec = sp->prec < 0 ? 6 : VG_MIN(sp->prec, 9);
    bool neg = v < 0;
    unsigned long long ip, fp, scale = 1;
    double frac;

    if (v != v) {
        emit_number(o, sp, false, "nan", 3);
        return;
    }
    if (neg) v = -v;
    if (v > 1e18) {
        emit_number(o, sp, neg, "inf", 3);
        return;
    }
    for (int i = 0; i < prec; i++) scale *= 10;
    ip = (unsigned long long)v;
    frac = v - (double)ip;
    fp = (unsigned long long)(frac * (double)scale + 0.5);
    if (fp >= scale) {
        ip++;
        fp -= scale;
    }
    {
        char rev[24];
        int n = utoa_rev(rev, ip, 10, false);
        for (int i = 0; i < n; i++) digits[nd++] = rev[n - 1 - i];
    }
    if (prec > 0) {
        char rev[24];
        int n = utoa_rev(rev, fp, 10, false);
        digits[nd++] = '.';
        for (int i = n; i < prec; i++) digits[nd++] = '0';
        for (int i = 0; i < n; i++) digits[nd++] = rev[n - 1 - i];
    }
    emit_number(o, sp, neg, digits, nd);
}

int vg_vfmt(char *buf, size_t cap, const char *fmt, va_list ap)
{
    out_buf o;
    o.p = buf;
    o.cap = cap;
    o.len = 0;

    while (*fmt) {
        spec sp;
        int lng = 0;
        char c = *fmt++;
        if (c != '%') {
            put(&o, c);
            continue;
        }
        vg_memset(&sp, 0, sizeof sp);
        sp.prec = -1;
        for (;;) {
            if (*fmt == '-')
                sp.left = true;
            else if (*fmt == '0')
                sp.zero = true;
            else if (*fmt == '+')
                sp.plus = true;
            else if (*fmt == ' ')
                sp.space = true;
            else
                break;
            fmt++;
        }
        if (*fmt == '*') {
            sp.width = va_arg(ap, int);
            fmt++;
        } else {
            while (*fmt >= '0' && *fmt <= '9') sp.width = sp.width * 10 + (*fmt++ - '0');
        }
        if (*fmt == '.') {
            fmt++;
            sp.prec = 0;
            if (*fmt == '*') {
                sp.prec = va_arg(ap, int);
                fmt++;
            } else {
                while (*fmt >= '0' && *fmt <= '9') sp.prec = sp.prec * 10 + (*fmt++ - '0');
            }
        }
        while (*fmt == 'l') {
            lng++;
            fmt++;
        }
        if (*fmt == 'z') fmt++; /* size_t: treated as unsigned long */

        c = *fmt;
        if (c) fmt++;
        switch (c) {
        case 'd':
        case 'i': {
            long long v = lng >= 2 ? va_arg(ap, long long) : lng == 1 ? va_arg(ap, long) : va_arg(ap, int);
            unsigned long long u = v < 0 ? (unsigned long long)(-(v + 1)) + 1u : (unsigned long long)v;
            emit_uint(&o, &sp, v < 0, u, 10, false);
        } break;
        case 'u':
        case 'x':
        case 'X': {
            unsigned long long v = lng >= 2 ? va_arg(ap, unsigned long long)
                                   : lng == 1 ? va_arg(ap, unsigned long)
                                              : va_arg(ap, unsigned int);
            emit_uint(&o, &sp, false, v, c == 'u' ? 10u : 16u, c == 'X');
        } break;
        case 'f':
            emit_float(&o, &sp, va_arg(ap, double));
            break;
        case 'c': {
            char ch = (char)va_arg(ap, int);
            spec s2 = sp;
            s2.zero = false;
            emit_number(&o, &s2, false, &ch, 1);
        } break;
        case 's': {
            const char *s = va_arg(ap, const char *);
            int n;
            spec s2 = sp;
            if (!s) s = "(null)";
            n = (int)vg_strlen(s);
            if (sp.prec >= 0 && n > sp.prec) n = sp.prec;
            s2.zero = false;
            emit_number(&o, &s2, false, s, n);
        } break;
        case '%':
            put(&o, '%');
            break;
        default:
            put(&o, '%');
            if (c) put(&o, c);
            break;
        }
    }
    if (cap > 0) o.p[o.len < cap ? o.len : cap - 1] = '\0';
    return (int)(o.len < cap ? o.len : (cap ? cap - 1 : 0));
}

int vg_fmt(char *buf, size_t cap, const char *fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vg_vfmt(buf, cap, fmt, ap);
    va_end(ap);
    return n;
}

int vg_fmt_template(char *buf, size_t cap, const char *tmpl, const char *arg, int num)
{
    out_buf o;
    o.p = buf;
    o.cap = cap;
    o.len = 0;
    while (*tmpl) {
        if (tmpl[0] == '%' && tmpl[1] == 's') {
            put_str(&o, arg ? arg : "", (int)vg_strlen(arg));
            tmpl += 2;
        } else if (tmpl[0] == '%' && tmpl[1] == 'd') {
            char tmp[16];
            int n = vg_fmt(tmp, sizeof tmp, "%d", num);
            put_str(&o, tmp, n);
            tmpl += 2;
        } else if (tmpl[0] == '%' && tmpl[1] == '%') {
            put(&o, '%');
            tmpl += 2;
        } else {
            put(&o, *tmpl++);
        }
    }
    if (cap > 0) o.p[o.len < cap ? o.len : cap - 1] = '\0';
    return (int)(o.len < cap ? o.len : (cap ? cap - 1 : 0));
}
