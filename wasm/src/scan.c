/*
 * scan.c - sscanf() with the 32-bit DOS semantics WASM was written for.
 *
 * - "%ld"/"%d"/"%i"/"%u"/"%x" store 32-bit integers (long is 32-bit there)
 * - "%hd" stores 16 bits, "%f" a float, "%lf" a double
 * - destinations may be unaligned (they are offsets into a byte-exact
 *   model of the original stack frame or data segment), so every store is
 *   done with memcpy
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include "crt.h"

static int scan_int(const char **pp, int width, int base, int32_t *out)
{
    const char *p = *pp;
    char buf[64];
    int n = 0;
    if (width <= 0 || width > 63) width = 63;
    if (n < width && (*p == '+' || *p == '-'))
        buf[n++] = *p++;
    if (base == 0) {
        if (*p == '0' && (p[1] == 'x' || p[1] == 'X')) base = 16;
        else if (*p == '0') base = 8;
        else base = 10;
    }
    if (base == 16 && n + 1 < width && *p == '0' && (p[1] == 'x' || p[1] == 'X')) {
        buf[n++] = *p++;
        buf[n++] = *p++;
    }
    {
        int digits = 0;
        while (n < width) {
            int c = (unsigned char)*p, d;
            if (c >= '0' && c <= '9') d = c - '0';
            else if (c >= 'a' && c <= 'z') d = c - 'a' + 10;
            else if (c >= 'A' && c <= 'Z') d = c - 'A' + 10;
            else break;
            if (d >= base) break;
            buf[n++] = *p++;
            digits++;
        }
        if (!digits)
            return 0;
    }
    buf[n] = 0;
    {
        /* wrap-around like a 32-bit accumulate */
        const char *q = buf;
        int neg = 0;
        uint32_t v = 0;
        if (*q == '+' || *q == '-') { neg = (*q == '-'); q++; }
        if (base == 16 && q[0] == '0' && (q[1] == 'x' || q[1] == 'X')) q += 2;
        for (; *q; q++) {
            int c = (unsigned char)*q, d;
            if (c >= '0' && c <= '9') d = c - '0';
            else if (c >= 'a' && c <= 'z') d = c - 'a' + 10;
            else d = c - 'A' + 10;
            v = v * (uint32_t)base + (uint32_t)d;
        }
        if (neg) v = (uint32_t)(-(int64_t)v);
        *out = (int32_t)v;
    }
    *pp = p;
    return 1;
}

static int scan_float(const char **pp, int width, double *out)
{
    const char *p = *pp;
    char buf[128];
    int n = 0, digits = 0;
    if (width <= 0 || width > 127) width = 127;
    if (n < width && (*p == '+' || *p == '-'))
        buf[n++] = *p++;
    while (n < width && *p >= '0' && *p <= '9') { buf[n++] = *p++; digits++; }
    if (n < width && *p == '.') {
        buf[n++] = *p++;
        while (n < width && *p >= '0' && *p <= '9') { buf[n++] = *p++; digits++; }
    }
    if (!digits)
        return 0;
    if (n < width && (*p == 'e' || *p == 'E')) {
        const char *save = p;
        int sn = n;
        buf[n++] = *p++;
        if (n < width && (*p == '+' || *p == '-'))
            buf[n++] = *p++;
        if (n < width && *p >= '0' && *p <= '9') {
            while (n < width && *p >= '0' && *p <= '9') buf[n++] = *p++;
        } else {
            p = save;
            n = sn;
        }
    }
    buf[n] = 0;
    *out = strtod(buf, NULL);
    *pp = p;
    return 1;
}

int wsscanf(const char *str, const char *fmt, ...)
{
    va_list ap;
    const char *s = str;
    const char *f = fmt;
    int count = 0;

    va_start(ap, fmt);
    while (*f) {
        if (w_isspace((unsigned char)*f)) {
            while (w_isspace((unsigned char)*f)) f++;
            while (w_isspace((unsigned char)*s)) s++;
            continue;
        }
        if (*f != '%') {
            if (*s != *f)
                break;
            s++; f++;
            continue;
        }
        f++;
        if (*f == '%') {
            while (w_isspace((unsigned char)*s)) s++;
            if (*s != '%') break;
            s++; f++;
            continue;
        }
        {
            int suppress = 0, width = 0, size = 0;   /* size: 0 int, 1 long, -1 short */
            char conv;
            if (*f == '*') { suppress = 1; f++; }
            while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
            if (*f == 'l') { size = 1; f++; }
            else if (*f == 'h') { size = -1; f++; }
            else if (*f == 'L') { size = 2; f++; }
            conv = *f++;
            if (conv != 'c' && conv != '[' && conv != 'n')
                while (w_isspace((unsigned char)*s)) s++;
            if (conv == 'n') {
                if (!suppress) {
                    int32_t v = (int32_t)(s - str);
                    void *d = va_arg(ap, void *);
                    if (size < 0) { int16_t h = (int16_t)v; memcpy(d, &h, 2); }
                    else memcpy(d, &v, 4);
                }
                continue;
            }
            if (*s == 0)
                goto done;
            switch (conv) {
            case 'd': case 'i': case 'u': case 'x': case 'X': case 'o': {
                int32_t v;
                int base = conv == 'd' || conv == 'u' ? 10 : conv == 'i' ? 0 : conv == 'o' ? 8 : 16;
                if (!scan_int(&s, width, base, &v))
                    goto done;
                if (!suppress) {
                    void *d = va_arg(ap, void *);
                    if (size < 0) { int16_t h = (int16_t)v; memcpy(d, &h, 2); }
                    else memcpy(d, &v, 4);
                    count++;
                }
                break;
            }
            case 'f': case 'e': case 'g': case 'E': case 'G': {
                double v;
                if (!scan_float(&s, width, &v))
                    goto done;
                if (!suppress) {
                    void *d = va_arg(ap, void *);
                    if (size >= 1) memcpy(d, &v, 8);
                    else { float fv = (float)v; memcpy(d, &fv, 4); }
                    count++;
                }
                break;
            }
            case 's': {
                char *d = suppress ? NULL : va_arg(ap, char *);
                int n = 0;
                if (width <= 0) width = 0x7fffffff;
                while (*s && !w_isspace((unsigned char)*s) && n < width) {
                    if (d) d[n] = *s;
                    n++; s++;
                }
                if (d) { d[n] = 0; count++; }
                break;
            }
            case 'c': {
                char *d = suppress ? NULL : va_arg(ap, char *);
                int n = 0;
                if (width <= 0) width = 1;
                while (*s && n < width) {
                    if (d) d[n] = *s;
                    n++; s++;
                }
                if (n < width) goto done;
                if (d) count++;
                break;
            }
            case '[': {
                unsigned char set[256];
                int neg = 0, n = 0;
                char *d;
                memset(set, 0, sizeof set);
                if (*f == '^') { neg = 1; f++; }
                if (*f == ']') { set[(unsigned char)']'] = 1; f++; }
                while (*f && *f != ']') {
                    if (f[1] == '-' && f[2] && f[2] != ']') {
                        int a = (unsigned char)f[0], b = (unsigned char)f[2], c;
                        for (c = a; c <= b; c++) set[c] = 1;
                        f += 3;
                    } else {
                        set[(unsigned char)*f++] = 1;
                    }
                }
                if (*f == ']') f++;
                d = suppress ? NULL : va_arg(ap, char *);
                if (width <= 0) width = 0x7fffffff;
                while (*s && n < width && (set[(unsigned char)*s] ^ neg)) {
                    if (d) d[n] = *s;
                    n++; s++;
                }
                if (n == 0) goto done;
                if (d) { d[n] = 0; count++; }
                break;
            }
            default:
                goto done;
            }
        }
    }
done:
    va_end(ap);
    if (count == 0 && *s == 0 && s == str)
        return -1;
    return count;
}
