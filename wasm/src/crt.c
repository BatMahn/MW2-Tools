/*
 * crt.c - Watcom C runtime look-alikes (see crt.h)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#include "crt.h"

#if defined(_WIN32)
#include <io.h>
#else
#include <dirent.h>
#include <strings.h>
#endif

int w_isspace(int c) { c &= 0xff; return c == ' ' || (c >= 9 && c <= 13); }
int w_isdigit(int c) { c &= 0xff; return c >= '0' && c <= '9'; }
int w_isalpha(int c) { c &= 0xff; return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
int w_tolower(int c) { if (c >= 'A' && c <= 'Z') c += 0x20; return c; }

int w_stricmp(const char *a, const char *b)
{
    const unsigned char *p = (const unsigned char *)a, *q = (const unsigned char *)b;
    for (;;) {
        unsigned c1 = *p, c2 = *q;
        if (c1 > 0x40 && c1 < 0x5b) c1 += 0x20;
        if (c2 > 0x40 && c2 < 0x5b) c2 += 0x20;
        if (c1 != c2 || c2 == 0)
            return (int)c1 - (int)c2;
        p++; q++;
    }
}

int w_strnicmp(const char *a, const char *b, int n)
{
    const unsigned char *p = (const unsigned char *)a, *q = (const unsigned char *)b;
    for (; n; n--, p++, q++) {
        unsigned c1 = *p, c2 = *q;
        if (c1 > 0x40 && c1 < 0x5b) c1 += 0x20;
        if (c2 > 0x40 && c2 < 0x5b) c2 += 0x20;
        if (c1 != c2)
            return (int)c1 - (int)c2;
        if (c2 == 0)
            return 0;
    }
    return 0;
}

int w_strncmp(const char *a, const char *b, int n)
{
    const unsigned char *p = (const unsigned char *)a, *q = (const unsigned char *)b;
    for (; n; n--, p++, q++) {
        if (*p != *q)
            return (int)*p - (int)*q;
        if (*p == 0)
            return 0;
    }
    return 0;
}

char *w_strncpy(char *d, const char *s, int n)
{
    char *r = d;
    for (; n && *s; n--)
        *d++ = *s++;
    for (; n; n--)
        *d++ = 0;
    return r;
}

char *w_strncat(char *d, const char *s, int n)
{
    char *p = d + strlen(d);
    while (n && (*p = *s) != 0) {
        p++; s++; n--;
    }
    *p = 0;
    return d;
}

int w_atoi(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    int sign, v = 0;
    while (w_isspace(*p)) p++;
    sign = *p;
    if (*p == '+' || *p == '-') p++;
    while (w_isdigit(*p))
        v = v * 10 + (*p++ - '0');
    return sign == '-' ? -v : v;
}

long w_strtol10(const char *s)
{
    /* Watcom strtol: skips white space, optional sign, saturates on overflow */
    const unsigned char *p = (const unsigned char *)s;
    int neg = 0;
    unsigned long v = 0;
    int ovf = 0;
    while (w_isspace(*p)) p++;
    if (*p == '+' || *p == '-') { neg = (*p == '-'); p++; }
    while (w_isdigit(*p)) {
        unsigned long nv = v * 10 + (unsigned long)(*p - '0');
        if (nv / 10 != v || nv > 0x80000000ul) ovf = 1;
        v = nv & 0xffffffffu;
        p++;
    }
    if (ovf || (!neg && v > 0x7fffffffu))
        return neg ? (long)INT32_MIN : (long)INT32_MAX;
    return neg ? -(long)v : (long)v;
}

long w_strtol(const char *s, char **end, int base)
{
    const unsigned char *p = (const unsigned char *)s;
    int neg = 0, any = 0, ovf = 0;
    unsigned long v = 0;
    (void)base;
    while (w_isspace(*p)) p++;
    if (*p == '+' || *p == '-') { neg = (*p == '-'); p++; }
    while (w_isdigit(*p)) {
        unsigned long nv = v * 10 + (unsigned long)(*p - '0');
        if (nv > 0x80000000ul) ovf = 1;
        v = nv & 0xffffffffu;
        p++;
        any = 1;
    }
    if (end)
        *end = (char *)(any ? (const char *)p : s);
    if (!any)
        return 0;
    if (ovf || (!neg && v > 0x7fffffffu))
        return neg ? (long)INT32_MIN : (long)INT32_MAX;
    return neg ? -(long)v : (long)v;
}

char *w_itoa(int v, char *buf, int radix)
{
    unsigned u = (unsigned)v;
    char tmp[40];
    int n = 0;
    char *p = buf;
    if (radix == 10 && v < 0) {
        *p++ = '-';
        u = (unsigned)(-(long long)v);
    }
    do {
        int d = (int)(u % (unsigned)radix);
        tmp[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
        u /= (unsigned)radix;
    } while (u);
    while (n) *p++ = tmp[--n];
    *p = 0;
    return buf;
}

char *w_strtok(char *s, const char *delim)
{
    static char *next;
    char *tok;
    if (s == NULL) {
        s = next;
        if (s == NULL)
            return NULL;
    }
    while (*s && strchr(delim, *s))
        s++;
    if (*s == 0)
        return NULL;
    tok = s;
    for (; *s; s++) {
        if (strchr(delim, *s)) {
            *s = 0;
            next = s + 1;
            return tok;
        }
    }
    next = NULL;
    return tok;
}

char *w_strchr(const char *s, int c)
{
    for (;; s++) {
        if (*s == (char)c) return (char *)s;
        if (*s == 0) return NULL;
    }
}

/* ---------------------------------------------------------------- files */

#if !defined(_WIN32)
/* Resolve a DOS style (case-insensitive) path on a case-sensitive host. */
static int resolve_ci(const char *name, char *out, size_t outsz)
{
    char buf[1024];
    char dir[1024];
    const char *base;
    DIR *d;
    struct dirent *e;
    size_t i;

    if (strlen(name) >= sizeof buf)
        return 0;
    for (i = 0; name[i]; i++)
        buf[i] = name[i] == '\\' ? '/' : name[i];
    buf[i] = 0;
    {
        FILE *f = fopen(buf, "rb");
        if (f) {
            fclose(f);
            snprintf(out, outsz, "%s", buf);
            return 1;
        }
    }
    base = strrchr(buf, '/');
    if (base) {
        size_t l = (size_t)(base - buf);
        if (l == 0) { strcpy(dir, "/"); }
        else {
            char sub[1024];
            memcpy(sub, buf, l);
            sub[l] = 0;
            if (!resolve_ci(sub, dir, sizeof dir))
                return 0;
        }
        base++;
    } else {
        strcpy(dir, ".");
        base = buf;
    }
    d = opendir(dir);
    if (!d)
        return 0;
    while ((e = readdir(d)) != NULL) {
        if (strcasecmp(e->d_name, base) == 0) {
            if (strcmp(dir, ".") == 0)
                snprintf(out, outsz, "%s", e->d_name);
            else if (strcmp(dir, "/") == 0)
                snprintf(out, outsz, "/%s", e->d_name);
            else
                snprintf(out, outsz, "%s/%s", dir, e->d_name);
            closedir(d);
            return 1;
        }
    }
    closedir(d);
    return 0;
}
#endif

FILE *w_fopen_ci(const char *name, const char *mode)
{
#if defined(_WIN32)
    return fopen(name, mode);
#else
    char path[1024];
    if (mode[0] == 'r' && resolve_ci(name, path, sizeof path))
        return fopen(path, mode);
    {
        /* creating: keep the name but use '/' separators */
        size_t i;
        char buf[1024];
        for (i = 0; name[i] && i < sizeof buf - 1; i++)
            buf[i] = name[i] == '\\' ? '/' : name[i];
        buf[i] = 0;
        return fopen(buf, mode);
    }
#endif
}

int w_exists_ci(const char *name)
{
    FILE *f = w_fopen_ci(name, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

WFILE *w_fopen_text(const char *name)
{
    FILE *fp = w_fopen_ci(name, "rb");
    WFILE *f;
    if (!fp)
        return NULL;
    f = (WFILE *)calloc(1, sizeof *f);
    f->fp = fp;
    return f;
}

void w_fclose(WFILE *f)
{
    if (!f) return;
    fclose(f->fp);
    free(f);
}

/* Watcom text mode getc: carriage returns are dropped; a ^Z reads as EOF
   and sets the stream's EOF flag, but (unlike a real end of file) the data
   after it can still be read by later calls. */
int w_getc(WFILE *f)
{
    int c;
    if (f->hard_eof)
        return EOF;
    for (;;) {
        c = getc(f->fp);
        if (c == EOF) {
            f->eof = 1;
            f->hard_eof = 1;
            return EOF;
        }
        if (c == 0x1a) {
            f->eof = 1;
            return EOF;
        }
        if (c != '\r')
            return c;
    }
}

char *w_fgets(char *buf, int n, WFILE *f)
{
    int i = 0, c;
    if (n <= 0)
        return NULL;
    while (i < n - 1) {
        c = w_getc(f);
        if (c == EOF)
            break;
        buf[i++] = (char)c;
        if (c == '\n')
            break;
    }
    if (i == 0)
        return NULL;
    buf[i] = 0;
    return buf;
}

int32_t w_chop(long double v)
{
    long double t = truncl(v);
    if (t >= 2147483648.0L || t < -2147483648.0L || t != t)
        return INT32_MIN;               /* x87 integer indefinite */
    return (int32_t)t;
}

int32_t w_round(long double v)
{
    long double t = nearbyintl(v);      /* default FE_TONEAREST */
    if (t >= 2147483648.0L || t < -2147483648.0L || t != t)
        return INT32_MIN;
    return (int32_t)t;
}
