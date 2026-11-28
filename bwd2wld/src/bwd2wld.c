/*
 * bwd2wld - turn a MechWarrior 2 / Mercenaries BWD (binary world) file back
 * into WLD text that WASM assembles to the same bytes.
 *
 *   bwd2wld [/p=projdir] input.bwd [output.wld]
 *
 * The project file (MW2.PRJ) is needed to turn resource numbers back into
 * names (geometry, palettes, sounds, ...).  It is found the same way WASM
 * finds it: /p=, then the MW2PROJ environment variable, then the current
 * directory.
 *
 * The decompiler is the inverse of the handlers in wasm/src (cmds.c,
 * parse.c, campaign.c); each emit_* function names the WASM handler whose
 * output it reverses.  Everything WASM throws away (comments, object and
 * star names, the order of the fixed planet chunks) is regenerated:
 *
 *   objects   o<index>_      (named objects only; index = WASM's index)
 *   stars     st<index>      alliances  al<index>
 *   undefined references     nil_
 *
 * Values that WASM stores as fixed point are printed with enough digits to
 * reproduce the stored number exactly; every such number is checked by
 * parsing it back with WASM's own sscanf.
 *
 * Anything that cannot be expressed in WLD is reported on stderr and as a
 * "#!" comment in the output; the exit code is then 1.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <sys/types.h>
#include <sys/stat.h>
#ifdef _MSC_VER
#include <io.h>
#else
#include <dirent.h>
#endif
#include "../../wasm/src/wasm.h"

#define B2W_VERSION "1.0"

/* ------------------------------------------------------------------ */
/* output and problems                                                 */
/* ------------------------------------------------------------------ */

static FILE *g_out;
static int   g_problems;
static const char *g_inname;
static int   g_quiet;           /* batch modes: problems only go to the files */

static void out(const char *fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    vfprintf(g_out, fmt, a);
    va_end(a);
}

static void problem(const char *fmt, ...)
{
    va_list a;
    char buf[512];
    va_start(a, fmt);
    vsnprintf(buf, sizeof buf, fmt, a);
    va_end(a);
    if (!g_quiet)
        fprintf(stderr, "%s: %s\n", g_inname, buf);
    fprintf(g_out, "#! %s\n", buf);
    g_problems++;
}

/* ------------------------------------------------------------------ */
/* little helpers                                                      */
/* ------------------------------------------------------------------ */

static int32_t  s32(const uint8_t *p) { return (int32_t)H32(p); }
static int16_t  s16(const uint8_t *p) { return (int16_t)H16(p); }

/* a fixed size string field (not necessarily NUL terminated) */
static const char *fstr(const uint8_t *p, int n)
{
    static char buf[8][0x10000];
    static int k;
    char *b = buf[k++ & 7];
    int i;
    if (n > 0xffff)
        n = 0xffff;
    for (i = 0; i < n && p[i]; i++)
        b[i] = (char)p[i];
    b[i] = 0;
    return b;
}

/* characters that WASM's line reader would cut or that break a token */
static int bad_text(const char *s)
{
    return strchr(s, '#') || strchr(s, '*') || strchr(s, '"') || strchr(s, '\n');
}
static int bad_word(const char *s)
{
    const char *p;
    if (!*s || strchr(s, '#') || strchr(s, '*'))
        return 1;
    for (p = s; *p; p++)
        if (w_isspace((uint8_t)*p))
            return 1;
    return 0;
}

/* name of <value> in a WASM look-up table such that lookup() returns it */
static const char *rlookup(uint32_t table, int value)
{
    int i;
    for (i = 0; ; i++) {
        uint32_t np = R32(table + (uint32_t)i * 8);
        if (np == 0)
            return NULL;
        if ((int)R32(table + (uint32_t)i * 8 + 4) == value && lookup(table, S(np)) == value)
            return S(np);
    }
}

/* name of resource <id> in project table <table> that resolves back to it */
static const char *symname(int table, int id)
{
    static char name[8][16];
    static int k;
    uint32_t va = prj_load("TABL", prj_table(table));
    uint8_t *p;
    int i, j, count;
    if (!va || id < 0)
        return NULL;
    p = M(va);
    count = (int)(int16_t)H16(p + 8);
    for (i = 0; i < count; i++) {
        uint8_t *e = p + 12 + i * 12;
        if ((int)(int16_t)H16(e + 10) == id) {
            char *n = name[k++ & 7];
            for (j = 0; j < 10; j++)
                n[j] = (char)(-(int8_t)e[j]);
            n[10] = 0;
            if (prj_symbol(table, n) == id)
                return n;
        }
    }
    return NULL;
}

/* ------------------------------------------------------------------ */
/* numbers                                                             */
/* ------------------------------------------------------------------ */

/* WASM reads these with its own sscanf; every candidate is checked with it */
enum { NUM_LF, NUM_F, NUM_STRTOD, NUM_STRTOD_HALF };

static int32_t num_eval(const char *s, int kind, double k)
{
    switch (kind) {
    case NUM_LF: { double d = 0; wsscanf(s, "%lf", &d); return w_chop(d * k); }
    case NUM_F:  { float f = 0; wsscanf(s, "%f", &f); return w_chop((double)f * k); }
    case NUM_STRTOD: return w_chop(strtod(s, NULL) * k);
    default:         return w_chop(strtod(s, NULL) * k + 0.5);
    }
}

/* shortest decimal that WASM turns back into <v> */
static const char *num(int32_t v, int kind, double k)
{
    static char buf[16][48];
    static int bi;
    char *b = buf[bi++ & 15];
    double base[6];
    int nb = 0, i, prec;
    if (kind == NUM_STRTOD_HALF) {
        base[nb++] = (v >= 0 ? (double)v : (double)v - 1.0) / k;
        base[nb++] = ((double)v - 0.25) / k;
        base[nb++] = ((double)v + 0.25) / k;
    } else {
        base[nb++] = (double)v / k;
        base[nb++] = ((double)v + (v >= 0 ? 0.5 : -0.5)) / k;
        base[nb++] = ((double)v + (v >= 0 ? 0.25 : -0.25)) / k;
        base[nb++] = ((double)v + (v >= 0 ? 0.75 : -0.75)) / k;
    }
    for (i = 0; i < nb; i++) {
        /* whole numbers as plain integers */
        if (base[i] == floor(base[i]) && fabs(base[i]) < 1e15) {
            snprintf(b, 48, "%.0f", base[i]);
            if (num_eval(b, kind, k) == v)
                return b;
        }
    }
    for (prec = 1; prec <= 17; prec++)
        for (i = 0; i < nb; i++) {
            snprintf(b, 48, "%.*g", prec, base[i]);
            if (strchr(b, 'e'))
                continue;
            if (num_eval(b, kind, k) == v)
                return b;
        }
    for (prec = 1; prec <= 20; prec++)
        for (i = 0; i < nb; i++) {
            snprintf(b, 48, "%.*f", prec, base[i]);
            if (num_eval(b, kind, k) == v)
                return b;
        }
    /* float path: walk the neighbouring floats */
    if (kind == NUM_F) {
        float f = (float)((double)v / k);
        float lo = f, hi = f;
        for (i = 0; i < 64; i++) {
            lo = nextafterf(lo, -INFINITY);
            hi = nextafterf(hi, INFINITY);
            snprintf(b, 48, "%.9g", (double)lo);
            if (num_eval(b, kind, k) == v) return b;
            snprintf(b, 48, "%.9g", (double)hi);
            if (num_eval(b, kind, k) == v) return b;
        }
    }
    problem("value %ld cannot be written as a decimal (scale %g)", (long)v, k);
    snprintf(b, 48, "%.17g", (double)v / k);
    return b;
}

/* ------------------------------------------------------------------ */
/* object, star and alliance names                                     */
/* ------------------------------------------------------------------ */

#define MAXOBJ 1000
static char g_objname[MAXOBJ][40];      /* stored (mangled) names */
static int  g_nobj;
static char g_suffix[8];                /* current mangle suffix */
static int  g_manglecnt;

static int ends_with(const char *s, const char *t)
{
    size_t a = strlen(s), b = strlen(t);
    return a >= b && w_stricmp(s + a - b, t) == 0;
}

/* name to write so that WASM finds object <idx> */
static const char *objref(int idx)
{
    static char buf[8][48];
    static int k;
    char *b = buf[k++ & 7];
    if (idx == -1)
        return "nil_";
    if (idx < 0 || idx >= g_nobj) {
        problem("reference to object %d which is not defined yet", idx);
        return "nil_";
    }
    if (!ends_with(g_objname[idx], g_suffix)) {
        problem("object %d (%s) cannot be named under mangle suffix \"%s\"", idx, g_objname[idx], g_suffix);
        return "nil_";
    }
    snprintf(b, 48, "%.*s", (int)(strlen(g_objname[idx]) - strlen(g_suffix)), g_objname[idx]);
    return b;
}

static int g_nstars, g_nalliance;

static const char *starref(int idx)
{
    static char buf[4][16];
    static int k;
    char *b = buf[k++ & 3];
    if (idx < 0 || idx >= g_nstars)
        return "nil_";
    snprintf(b, 16, "st%d", idx);
    return b;
}

/* ------------------------------------------------------------------ */
/* applicable actions                                                  */
/* ------------------------------------------------------------------ */

static const char *actions_mask(uint32_t mask);
/* masks stored in 16 bits: ALL (0xfffff) is cut to 0xffff */
static const char *actions(uint32_t mask)
{
    if (mask == 0xffff)
        return "ALL";
    return actions_mask(mask);
}
static const char *actions_mask(uint32_t mask)
{
    static char buf[4][200];
    static int k;
    char *b = buf[k++ & 3];
    uint32_t left = mask, done = 0;
    int i;
    b[0] = 0;
    if (mask == 0)
        return ".";
    if ((mask & 0xfffff) == 0xfffff) {
        strcpy(b, "ALL");
        done = 0xfffff;
    }
    left &= ~done;
    for (i = 0; ; i++) {
        uint32_t np = R32(T_ACTIONS + (uint32_t)i * 8);
        uint32_t v;
        if (np == 0)
            break;
        v = R32(T_ACTIONS + (uint32_t)i * 8 + 4);
        if (v == 0 || v == 0xfffff || v == 0x20)
            continue;
        if ((left & v) == v) {
            if (b[0]) strcat(b, ";");
            strcat(b, S(np));
            done |= v | (v == 0x10 ? 0x20u : 0u);
            left &= ~done;
        }
    }
    if (left & 0x20) {               /* RETURN without BEGIN */
        if (b[0]) strcat(b, ";");
        strcat(b, "RETURN");
        done |= 0x20;
        left &= ~0x20u;
    }
    if (left || done != mask)
        problem("applicable action mask 0x%lx cannot be written", (unsigned long)mask);
    if (strlen(b) > 0x3f)
        problem("applicable actions \"%s\" are longer than WASM reads (63)", b);
    return b;
}

/* ------------------------------------------------------------------ */
/* file references (s16 id + name)                                     */
/* ------------------------------------------------------------------ */

/* name for a file_ref()/emit_file_chunk() reference */
static const char *fileref(const uint8_t *ref, int table, int namelen)
{
    int id = s16(ref);
    const char *n = fstr(ref + 2, namelen);
    if (n[0] == 0) {
        if (id != -1)
            problem("file reference with id %d but no name", id);
        return ".";
    }
    if (n[0] == '^') {
        /* "^name" is cut to "^" but the rest of the name stays behind */
        static char buf[4][16];
        static int k;
        char *b = buf[k++ & 3];
        int i, last = 0;
        for (i = 2; i < namelen && i < 8; i++)
            if (ref[2 + i])
                last = i;
        b[0] = '^';
        b[1] = last ? 'x' : 0;
        for (i = 2; i <= last; i++)
            b[i] = ref[2 + i] ? (char)ref[2 + i] : 'x';
        b[last ? last + 1 : 1] = 0;
        return b;
    }
    if (id >= 0) {
        if (prj_symbol(table, n) != id) {
            const char *alt = symname(table, id);
            problem("\"%s\" is resource %d in the BWD but %d in this MW2.PRJ%s%s", n, id,
                    prj_symbol(table, n), alt ? "; table has it as " : "", alt ? alt : "");
        }
    } else if (prj_symbol(table, n) != -1) {
        problem("\"%s\" was not in the project when this BWD was built, it is now", n);
    }
    if (bad_word(n))
        problem("file name \"%s\" cannot be written", n);
    return n;
}

/* ------------------------------------------------------------------ */
/* fixed chunks                                                        */
/* ------------------------------------------------------------------ */

static const uint8_t *g_fixed[8];
enum { F_PLNT, F_PALG, F_TERR, F_CLIM, F_LITE, F_VWSP, F_INIT };

static const char *palname(int v)
{
    static char buf[4][16];
    static int k;
    const char *n;
    char *b = buf[k++ & 3];
    if (v == -1)
        return "nil_";
    n = symname(TBL_PAL, v);
    if (n)
        return n;
    snprintf(b, 16, "%u", (unsigned)(v & 0xffff));
    return b;
}

static void emit_fixed(void)
{
    const uint8_t *c;
    int i;
    if ((c = g_fixed[F_PLNT]) != NULL) {
        if (g_fixed[F_CLIM]) {
            /* parse.c "planet" */
            out("planet %s %d %ld %ld %ld %ld\n", num(s32(c + 8), NUM_LF, 65536.0),
                (int)s16(g_fixed[F_CLIM] + 0x0c), (long)s32(c + 0x14), (long)s32(c + 0x10),
                (long)s32(c + 0x18), (long)s32(c + 0x1c));
        } else if (s32(c + 8) || s32(c + 0x10) || s32(c + 0x14) || s32(c + 0x18) || s32(c + 0x1c)) {
            problem("PLNT has planet values but no CLIM chunk");
        }
        out("planet2 %ld %ld %ld %ld %s %ld\n", (long)s32(c + 0x24), (long)s32(c + 0x28),
            (long)s32(c + 0x2c), (long)s32(c + 0x30), num(s32(c + 0x34), NUM_LF, 65536.0), (long)s32(c + 0x38));
        out("planet3 %ld %ld %ld %ld %ld\n", (long)s32(c + 0x3c), (long)s32(c + 0x40),
            (long)s32(c + 0x44), (long)s32(c + 0x48), (long)s32(c + 0x4c));
        if (s32(c + 0x0c) || s32(c + 0x20))
            problem("PLNT holds values WASM never writes");
    } else if (g_fixed[F_CLIM]) {
        problem("CLIM chunk without PLNT");
    }
    if ((c = g_fixed[F_TERR]) != NULL)
        out("terrain %ld %s %s %d %d\n", (long)s32(c + 8), num(s32(c + 0x0c), NUM_F, 65536.0),
            num(s32(c + 0x10), NUM_F, 65536.0), (int)s16(c + 0x14), (int)s16(c + 0x16));
    if ((c = g_fixed[F_INIT]) != NULL)
        out("now %ld %d\n", (long)s32(c + 0x10), (int)s16(c + 0x14));
    if ((c = g_fixed[F_PALG]) != NULL) {
        static const char *day[4] = { "day", "dusk", "night", "ir" };
        for (i = 0; i < 4; i++)
            out("palette_grp %s %s %s %s %s\n", day[i], palname(s16(c + 8 + i * 8)),
                palname(s16(c + 10 + i * 8)), palname(s16(c + 12 + i * 8)), palname(s16(c + 14 + i * 8)));
        /* palette_misc takes names only (no numbers) */
        if (s16(c + 0x28) || s16(c + 0x2a) || s16(c + 0x2c) || s16(c + 0x2e)) {
            const char *m[4];
            for (i = 0; i < 4; i++) {
                int v = s16(c + 0x28 + i * 2);
                m[i] = v == -1 ? "nil_" : symname(TBL_PAL, v);
                if (!m[i]) {
                    problem("palette %d has no name in this MW2.PRJ", v);
                    m[i] = "nil_";
                }
            }
            out("palette_misc %s %s %s %s\n", m[0], m[1], m[2], m[3]);
        }
    }
    if ((c = g_fixed[F_LITE]) != NULL) {
        out("light %ld,%ld,%ld %d\n", (long)s32(c + 0x10), (long)s32(c + 0x14), (long)s32(c + 0x18), (int)s16(c + 0x1e));
        out("ambient %d\n", (int)s16(c + 0x1c));
        out("shadedist %ld\n", (long)s32(c + 0x20));
        if (s32(c + 0x24) != (s32(c + 0x20) > 0 ? 1 : 0) || s32(c + 8) || s32(c + 0x0c))
            problem("LITE holds values WASM never writes");
    }
    if ((c = g_fixed[F_VWSP]) != NULL) {
        int n = (int)((H32(c + 4) - 8) / 0x20);
        for (i = 0; i < n; i++) {
            const uint8_t *e = c + 8 + i * 0x20;
            out("window %ld,%ld,%ld,%ld,%ld,%ld,%ld,%d\n", (long)s32(e + 4), (long)s32(e + 8), (long)s32(e + 12),
                (long)s32(e + 16), (long)s32(e + 20), (long)s32(e + 24), (long)s32(e), (int)s16(e + 28));
        }
    }
}

/* ------------------------------------------------------------------ */
/* blocks and gamethings                                               */
/* ------------------------------------------------------------------ */

#define MAXGT 600
typedef struct {
    const uint8_t *gt[MAXGT];
    int ngt;
    int elsei;                  /* 0 = main part, 1..3 = else clause */
} Block;
static Block g_blk[64];
static int   g_depth;

static void flush_else(Block *b)
{
    int last = -1, i, e = b->elsei;
    if (e <= 0)
        return;
    if (e > 3) {
        problem("more than 3 else clauses");
        return;
    }
    for (i = 0; i < b->ngt; i++)
        if (s16(b->gt[i] + 8 + e * 4) != -1 || s16(b->gt[i] + 10 + e * 4) != -1)
            last = i;
    for (i = 0; i <= last; i++) {
        int o = s16(b->gt[i] + 8 + e * 4), a = s16(b->gt[i] + 10 + e * 4);
        out("gamething %s 0 %s\n", objref(o), a == -1 ? "." : objref(a));
    }
}

/* cmds.c cmd_gamething (main part) */
static void emit_gt(const uint8_t *c)
{
    uint32_t fl = H32(c + 0x1c);
    const char *word = "";
    const char *q1 = fstr(c + 0x20, 0x15), *q2 = fstr(c + 0x36, 0x15);
    int a = s16(c + 10);
    switch (fl & ~0x100u) {
    case 0:      word = ""; break;
    case 0x8000: word = " chunky"; break;
    case 0x400:  word = " target"; break;
    case 0x800:  word = " nevertarget"; break;
    case 0x1000: word = " alwaystarget"; break;
    default: problem("gamething flags 0x%lx cannot be written", (unsigned long)fl);
    }
    if (bad_text(q1) || bad_text(q2))
        problem("gamething text cannot be written");
    if (g_depth == 0)
        problem("gamething outside a block");
    else if (g_blk[g_depth - 1].ngt < MAXGT)
        g_blk[g_depth - 1].gt[g_blk[g_depth - 1].ngt++] = c;
    out("gamething %s %u %s %s %d \"%s\" \"%s\"%s\n", objref(s16(c + 8)), (unsigned)H16(c + 0x18),
        a == -1 ? "." : objref(a), actions(H16(c + 0x1a)), (fl & 0x100) ? 1 : 0, q1, q2, word);
    if (H16(c + 0x1e))
        problem("GT holds values WASM never writes");
}

/* ------------------------------------------------------------------ */
/* objects                                                             */
/* ------------------------------------------------------------------ */

static int g_coll;

/* cmds.c cmd_object */
static void emit_obj(const uint8_t *c, uint32_t size)
{
    int idx = s16(c + 8), par = s16(c + 10), geo = s16(c + 0x38), k;
    int coll = (int)H16(c + 0x0c);
    const char *file, *type, *parent;
    char spec[96], vals[3][160];
    uint32_t t = H32(c + 0x34);

    if (coll != (g_coll & 0xffff)) {
        const char *n = coll == 0xffff ? "-1" : rlookup(T_COLLISION, coll);
        if (n) {
            out("set_collision %s\n", n);
            g_coll = coll;
        } else {
            problem("collision function %d has no name", coll);
        }
    }
    if (geo == -1) {
        file = fstr(c + 0x3a, (int)size - 0x3a);
        if (prj_symbol(TBL_GEO, file) != -1)
            problem("object file \"%s\" was not in the project when this BWD was built, it is now", file);
    } else {
        file = symname(TBL_GEO, geo);
        if (!file) {
            problem("geometry resource %d is not in this MW2.PRJ", geo);
            file = "nil_";
        }
    }
    if (idx == g_nobj && g_nobj < MAXOBJ) {
        /* a new named object */
        snprintf(spec, sizeof spec, "o%d_=%s", idx, file);
        snprintf(g_objname[g_nobj], sizeof g_objname[0], "o%d_%s", idx, g_suffix);
        g_nobj++;
    } else if (idx == 0) {
        snprintf(spec, sizeof spec, "%s", file);             /* unnamed */
    } else {
        snprintf(spec, sizeof spec, "%s=%s", objref(idx), file);   /* name used twice */
    }
    if (par == -2) parent = "fixed";
    else if (par == -1) parent = "world";
    else parent = objref(par);
    type = rlookup(T_OBJTYPE, (int)t);
    if (!type) {
        problem("object type 0x%lx has no name", (unsigned long)t);
        type = ".";
    }
    for (k = 0; k < 3; k++)
        snprintf(vals[k], sizeof vals[k], "%s,%s,%s",
                 num(s32(c + 0x0e + k * 12), NUM_LF, k == 1 ? 65536.0 : 1.0),
                 num(s32(c + 0x12 + k * 12), NUM_LF, k == 1 ? 65536.0 : 1.0),
                 num(s32(c + 0x16 + k * 12), NUM_LF, k == 1 ? 65536.0 : 1.0));
    if (strlen(spec) > 63)
        problem("object spec \"%s\" is too long", spec);
    out("object %s %s %s %s %d %s %s\n", spec, vals[0], vals[1], vals[2], (int)s16(c + 0x32), type, parent);
}

/* ------------------------------------------------------------------ */
/* text blocks                                                         */
/* ------------------------------------------------------------------ */

/* raw text read with fgets(buf, 255); ended by a line whose first word is
   <endword> */
static void emit_text(const char *text, const char *endword)
{
    const char *p = text, *nl;
    size_t len = strlen(text);
    while ((nl = strchr(p, '\n')) != NULL) {
        static char first[0x10000], line[0x10000];
        char *lp;
        int n = (int)(nl - p + 1);
        memcpy(line, p, (size_t)n);
        line[n] = 0;
        lp = line;
        get_word(&lp, first);
        if (strcmp(first, endword) == 0)
            problem("text line starts with \"%s\"", endword);
        {
            /* fgets() reads long lines in pieces of 254 characters; a piece
               must not start with the end word either */
            int o;
            for (o = 254; o < n; o += 254) {
                char *q = line + o;
                get_word(&q, first);
                if (strcmp(first, endword) == 0)
                    problem("text line piece starts with \"%s\"", endword);
            }
        }
        out("%s", line);
        p = nl + 1;
    }
    if (*p) {
        /* the last piece has no newline: only possible when fgets stopped
           after 254 characters and the end word followed directly */
        if (strlen(p) % 254 == 0) {
            out("%s%s\n", p, endword);
            return;
        }
        problem("text does not end with a newline");
        out("%s\n", p);
    }
    (void)len;
    out("%s\n", endword);
}

/* ------------------------------------------------------------------ */
/* mission tables                                                      */
/* ------------------------------------------------------------------ */

static const char *audio(const uint8_t *rs, const uint8_t *rf)
{
    static char buf[4][16];
    static int k;
    char *b = buf[k++ & 3];
    const char *ns = fstr(rs + 2, 9), *nf = fstr(rf + 2, 9);
    size_t l = strlen(ns);
    if (s16(rs) == -1 && s16(rf) == -1 && ns[0] == 0 && nf[0] == 0)
        return "none";
    if (l == 0 || (ns[l - 1] != 'S' && ns[l - 1] != 's')) {
        problem("audio reference \"%s\" does not end in S", ns);
        return "none";
    }
    snprintf(b, 16, "%.*s", (int)(l - 1), ns);
    if (w_stricmp(b, "none") == 0)
        problem("audio file called \"none\"");
    {
        char f[16];
        snprintf(f, sizeof f, "%sF", b);
        if (w_stricmp(f, nf) != 0)
            problem("audio pair %s / %s", ns, nf);
    }
    fileref(rs, TBL_SND, 9);
    fileref(rf, TBL_SND, 9);
    return b;
}

static void activation_text(const uint8_t *a, int star, char *b, size_t n)
{
    int c = a[0];
    if (c == 'C' || c == 'F' || c == 'S') {
        int idx = a[2];
        if (idx == (star & 0xff))
            snprintf(b, n, "%c %d", c, a[1]);
        else
            snprintf(b, n, "%c %s %d", c, starref(idx == 0xff ? -1 : idx), a[1]);
    } else if (c == 0) {
        b[0] = 0;
    } else if (c == 'I') {
        snprintf(b, n, "Initial");
    } else if (c == 'N') {
        snprintf(b, n, "Never");
    } else {
        snprintf(b, n, "%c", c);
    }
}

/* cmds.c cmd_mission */
static void emit_mtbl(const uint8_t *c)
{
    int n = (int)((H32(c + 4) - 0x26) / 0x97), i, k;
    int star = s32(c + 8);
    out("mission %s %ld %s\n", starref(star), (long)s32(c + 0x0c), audio(c + 0x10, c + 0x1b));
    for (i = 0; i < n; i++) {
        const uint8_t *e = c + 0x26 + i * 0x97;
        const char *act = rlookup(T_ACTIONS, s32(e));
        const char *pri = rlookup(T_PRIORITY, (int8_t)e[0x2e] == -1 ? -1 : e[0x2e]);
        char target[40], acts[8][40];
        int nact = 0, table;
        const char *text = fstr(e + 0x57, 0x3f);
        if (!act) {
            if (s32(e) != -1)
                problem("mission action %ld has no name", (long)s32(e));
            act = "nil_";
        }
        if (!pri) {
            if (e[0x2e] != 0xff)
                problem("priority %d has no name", e[0x2e]);
            pri = "nil_";
        }
        if (s16(e + 0x53) != -1) {
            snprintf(target, sizeof target, "%s_%d", starref(s16(e + 0x53)), (int)s16(e + 0x55));
            for (k = 0x48; k < 0x53; k++)
                if (e[k]) { problem("mission entry has both star and file target"); break; }
        } else {
            snprintf(target, sizeof target, "%s", fileref(e + 0x48, TBL_BWD, 9));
            if (strchr(target, '_')) {
                char t2[40];
                char *u = strrchr(target, '_');
                snprintf(t2, sizeof t2, "%.*s", (int)(u - target), target);
                if (strncmp(t2, "st", 2) == 0)
                    problem("target \"%s\" looks like a star target", target);
            }
            if (s16(e + 0x55) != -1)
                problem("mission entry star number without star");
        }
        /* 8 activation slots, pre-set to ff ff ff 00 (a 9th would land on
           the time field, which is written before the table is read) */
        for (k = 0; k < 8; k++) {
            if (e[0x0a + k * 4] == 0xff)
                break;
            nact++;
        }
        for (k = 0; k < nact; k++) {
            const uint8_t *a = e + 0x0a + k * 4;
            activation_text(a, star, acts[k], sizeof acts[k]);
            if (a[0] == 'I' || a[0] == 'N' || (a[0] != 'C' && a[0] != 'F' && a[0] != 'S')) {
                if (a[1] != 0xff || a[2] != 0xff)
                    problem("activation %c carries values", a[0] ? a[0] : '0');
            }
            if (a[3] != 0)
                problem("activation byte 3 is set");
        }
        for (k = nact; k < 8; k++) {
            const uint8_t *a = e + 0x0a + k * 4;
            if (a[0] != 0xff || a[1] != 0xff || a[2] != 0xff || a[3] != 0)
                problem("activation slot %d after the end of the list", k);
        }
        table = !(s32(e + 6) == 0 && nact == 1);
        if (s32(e + 6) != 0 && s32(e + 6) != 1)
            problem("activation table flag %ld", (long)s32(e + 6));
        if (e[5])
            problem("mission entry byte 5 is set");
        if (bad_text(text))
            problem("mission text cannot be written");
        out("%d %s %c %s (%s) %ld %d %d %s %c %s \"%s\"\n", i, act, e[4] ? e[4] : '?', target,
            table ? "table" : acts[0], (long)s32(e + 0x2a), e[0x30], e[0x31], pri,
            e[0x2f] ? e[0x2f] : '?', audio(e + 0x32, e + 0x3d), text);
        if (table) {
            out("table%s\n", s32(e + 6) == 1 ? " and" : "");
            for (k = 0; k < nact; k++)
                out("%s\n", acts[k][0] ? acts[k] : "?");
            out("endtable\n");
        }
    }
    out("end\n");
}

/* ------------------------------------------------------------------ */
/* Mercenaries campaign chunks                                         */
/* ------------------------------------------------------------------ */

static const char *tok(const char *s)
{
    static char buf[8][300];
    static int k;
    char *b = buf[k++ & 7];
    const char *p;
    int need = (*s == 0);
    for (p = s; *p; p++)
        if (w_isspace((uint8_t)*p))
            need = 1;
    if (strchr(s, '"'))
        problem("campaign text \"%s\" contains a quote", s);
    snprintf(b, 300, need ? "\"%s\"" : "%s", s);
    return b;
}

/* "keyword value" for a fixed size name field; when the field still holds
   bytes of an earlier, longer value behind the NUL (the keyword was given
   twice), the earlier values are written first */
static void emit_field(const char *indent, const char *kw, const uint8_t *f, int len)
{
    int last = -1, i;
    char tmp[300];
    for (i = 0; i < len; i++)
        if (f[i])
            last = i;
    {
        int zeros[64], nz = 0;
        for (i = 0; i <= last; i++)
            if (f[i] == 0 && nz < 64)
                zeros[nz++] = i;
        if (nz) {
            int k;
            /* longest first, then each shorter prefix ending at a NUL */
            for (i = 0; i <= last; i++)
                tmp[i] = f[i] ? (char)f[i] : 'x';
            tmp[last + 1] = 0;
            out("%s%s %s\n", indent, kw, tok(tmp));
            for (k = nz - 1; k >= 0; k--) {
                memcpy(tmp, f, (size_t)zeros[k]);
                for (i = 0; i < zeros[k]; i++)
                    if (!tmp[i]) tmp[i] = 'x';
                tmp[zeros[k]] = 0;
                if (k == 0)
                    break;
                out("%s%s %s\n", indent, kw, tok(tmp));
            }
        }
    }
    out("%s%s %s\n", indent, kw, tok(fstr(f, len)));
}

static const char *weapon(int v)
{
    const char *n = rlookup(0x34f40, v);
    if (!n) {
        problem("weapon %d has no name", v);
        return "nil_";
    }
    return n;
}

static void emit_textchunk(const uint8_t *s, const char *begin, const char *end)
{
    out("%s\n", begin);
    emit_text(fstr(s + 8, (int)H32(s + 4) - 8), end);
}

/* last size per list type, as WASM's campaign handler keeps it */
static char     g_ltag[16][5];
static uint32_t g_lsize[16];
static int      g_nl;
static void note_list(const char *tag, uint32_t sz)
{
    int i;
    for (i = 0; i < g_nl; i++)
        if (!strcmp(g_ltag[i], tag)) {
            g_lsize[i] = sz;
            return;
        }
    if (g_nl < 16) {
        strcpy(g_ltag[g_nl], tag);
        g_lsize[g_nl++] = sz;
    }
}

static int emit_sublists(const uint8_t *p, const uint8_t *end)
{
    static uint8_t trunc[0x10000];
    int truncated = 0;
    g_nl = 0;
    while (p + 8 <= end) {
        uint32_t sz = H32(p + 4);
        char tag[5];
        const uint8_t *q;
        memcpy(tag, p, 4);
        tag[4] = 0;
        if (sz < 8 || sz > sizeof trunc) {
            problem("bad campaign sub-chunk %s", tag);
            return truncated;
        }
        if (p + sz > end) {
            /* A list given twice: WASM sizes the CPGN chunk with the last
               size of each list, so the chunk ends inside the second copy
               and the next chunk overwrites the rest of it.  Rebuild a list
               of the same size from the bytes that are still there. */
            size_t have = (size_t)(end - p);
            memset(trunc, 0, sizeof trunc);
            memcpy(trunc, p, have);
            if (!strcmp(tag, "EQUP")) {
                uint32_t k;
                for (k = 8; k + 0x14 <= sz; k += 0x14)
                    if (k >= have && H32(trunc + k) == 0)
                        HW32(trunc + k, 1);          /* "heatsink 0" */
            }
            p = trunc;
            end = trunc + sz;
            truncated = 1;
            /* (no comment possible here: campaign blocks are read token by token) */
        }
        if (!strcmp(tag, "MHLT")) {
            out("mechlist_begin\n");
            for (q = p + 8; q + 0x18 <= p + sz; q += 0x18)
                out("  %s %ld %ld\n", tok(fstr(q, 0x10)), (long)s32(q + 0x10), (long)s32(q + 0x14));
            out("mechlist_end\n");
        } else if (!strcmp(tag, "PTLT") || !strcmp(tag, "THLT")) {
            int pilot = tag[0] == 'P';
            out("%s\n", pilot ? "pilotlist_begin" : "techlist_begin");
            for (q = p + 8; q + 0x10 <= p + sz; q += 0x10)
                out("  %s\n", tok(fstr(q, 0x10)));
            out("%s\n", pilot ? "pilotlist_end" : "techlist_end");
        } else if (!strcmp(tag, "SMHL")) {
            out("salvagemechs_begin\n");
            for (q = p + 8; q + 0x1c <= p + sz; q += 0x1c)
                out("  %s %ld %ld %ld\n", tok(fstr(q, 0x10)), (long)s32(q + 0x14), (long)s32(q + 0x10), (long)s32(q + 0x18));
            out("salvagemechs_end\n");
        } else if (!strcmp(tag, "WNLT")) {
            out("weaponlist_begin\n");
            for (q = p + 8; q + 12 <= p + sz; q += 12)
                out("  %s %ld %ld\n", weapon(s32(q)), (long)s32(q + 4), (long)s32(q + 8));
            out("weaponlist_end\n");
        } else if (!strcmp(tag, "AMMO")) {
            out("ammolist_begin\n");
            for (q = p + 8; q + 16 <= p + sz; q += 16)
                out("  %s %ld %ld %ld\n", weapon(s32(q)), (long)s32(q + 4), (long)s32(q + 8), (long)s32(q + 12));
            out("ammolist_end\n");
        } else if (!strcmp(tag, "SWNL")) {
            out("salvageweapons_begin\n");
            for (q = p + 8; q + 16 <= p + sz; q += 16)
                out("  %s %ld %ld %ld\n", weapon(s32(q)), (long)s32(q + 8), (long)s32(q + 4), (long)s32(q + 12));
            out("salvageweapons_end\n");
        } else if (!strcmp(tag, "EQUP")) {
            static const char *names[] = { "engine", "heatsink", "doubleheatsink", "heatsink_upgrade",
                "heatsink_downgrade", "case", "jumpjets", "ferro_upgrade", "endo_upgrade",
                "armor_allocation", "masc" };
            out("equipment_begin\n");
            for (q = p + 8; q + 0x14 <= p + sz; q += 0x14) {
                uint32_t k = H32(q);
                if (k == 0)
                    out("  engine %ld %ld %ld %ld\n", (long)s32(q + 4), (long)s32(q + 8), (long)s32(q + 12), (long)s32(q + 16));
                else if (k < 11) {
                    out("  %s %ld\n", names[k], (long)s32(q + 4));
                    if (s32(q + 8) || s32(q + 12) || s32(q + 16))
                        problem("equipment entry holds extra values");
                } else
                    problem("equipment %lu has no name", (unsigned long)k);
            }
            out("equipment_end\n");
        } else if (!strcmp(tag, "NEWS")) {
            emit_textchunk(p, "news_begin", "news_end");
        } else if (!strcmp(tag, "CTNT")) {
            emit_textchunk(p, "contract_begin", "contract_end");
        } else if (!strcmp(tag, "SLST") || !strcmp(tag, "FLST")) {
            int s = tag[0] == 'S';
            out("%s\n", s ? "successmissionlist_begin" : "failmissionlist_begin");
            for (q = p + 8; q + 0x10 <= p + sz; q += 0x10)
                out("  %s\n", tok(fstr(q, 0x10)));
            out("%s\n", s ? "successmissionlist_end" : "failmissionlist_end");
        } else {
            problem("unknown campaign sub-chunk %s", tag);
        }
        note_list(tag, sz);
        p += sz;
    }
    return truncated;
}

/* campaign.c cmd_campaign */
static void emit_cpgn(const uint8_t *c)
{
    const char *month = rlookup(0x34ee0, s32(c + 0x10));
    out("campaign_begin\n");
    out("  campaign %ld\n  year %ld\n", (long)s32(c + 8), (long)s32(c + 0x0c));
    if (!month) {
        if (s32(c + 0x10) != -1)
            problem("month %ld has no name", (long)s32(c + 0x10));
        month = "nil_";
    }
    out("  month %s\n", month);
    emit_field("  ", "mission", c + 0x14, 0x10);
    emit_field("  ", "newsflic", c + 0x24, 0x10);
    emit_field("  ", "newsbmp", c + 0x34, 0x10);
    emit_field("  ", "starmap", c + 0x44, 0x10);
    emit_field("  ", "animflic", c + 0x54, 0x10);
    out("  successpay %ld\n  failpay %ld\n  score %ld\n  upkeep %ld\n", (long)s32(c + 0x64),
        (long)s32(c + 0x68), (long)s32(c + 0x6c), (long)s32(c + 0x70));
    emit_field("  ", "skip", c + 0x74, 0x10);
    out("  targetpay %ld\n  bonuspay %ld\n  bountypay %ld\n", (long)s32(c + 0x84), (long)s32(c + 0x88), (long)s32(c + 0x8c));
    emit_field("  ", "contractflic", c + 0x90, 0x10);
    if (emit_sublists(c + 0xa0, c + H32(c + 4))) {
        /* after a repeated list the chunk size no longer follows from the
           lists that are still visible: some list given later (and lost
           behind the chunk end) was bigger.  Add an invisible news block
           that makes WASM count the same size. */
        uint32_t sum = 0, news = 0, want = H32(c + 4), have;
        int i;
        for (i = 0; i < g_nl; i++) {
            sum += g_lsize[i];
            if (!strcmp(g_ltag[i], "NEWS"))
                news = g_lsize[i];
        }
        have = (sum + 0xa3) & ~3u;
        if (have != want) {
            int32_t target = (int32_t)news + (int32_t)want - (int32_t)have;
            if (target >= 12) {
                int32_t len = target - 12, k;       /* text length incl. newlines */
                out("news_begin\n");
                while (len > 0) {
                    int32_t line = len > 200 ? 200 : len;
                    for (k = 0; k < line - 1; k++)
                        out("x");
                    out("\n");
                    len -= line;
                }
                out("news_end\n");
            } else {
                problem("campaign chunk size %lu cannot be reproduced", (unsigned long)want);
            }
        }
    }
    out("campaign_end\n");
}

/* campaign.c person (pilot_begin / tech_begin) */
static void emit_person(const uint8_t *c, int tech)
{
    const uint8_t *p, *end = c + H32(c + 4);
    out("%s\n", tech ? "tech_begin" : "pilot_begin");
    emit_field("  ", "name", c + 8, 0x20);
    out("  gunnery %d\n  rubberband_range %d\n  sleep_range %d\n  target_range %d\n", (int)s16(c + 0x28),
        (int)s16(c + 0x2a), (int)s16(c + 0x2c), (int)s16(c + 0x2e));
    out("  pilot_skill %d\n  mech_affil %d\n  personality %d\n  voice_id %d\n", (int)s16(c + 0x30),
        (int)s16(c + 0x32), (int)s16(c + 0x34), (int)s16(c + 0x36));
    out("  wage %ld\n", (long)s32(c + 0x38));
    if (!tech && s32(c + 0x38) != (int16_t)s32(c + 0x38))
        problem("pilot wage %ld does not fit 16 bits", (long)s32(c + 0x38));
    emit_field("  ", "chassis", c + 0x3c, 0x10);
    emit_field("  ", "config", c + 0x4c, 0x10);
    for (p = c + 0x5c; p + 8 <= end; p += H32(p + 4)) {
        if (H32(p + 4) < 8) {
            problem("bad dossier sub-chunk");
            break;
        }
        emit_textchunk(p, "dossier_begin", "dossier_end");
        if (!tech)
            break;
    }
    out("%s\n", tech ? "tech_end" : "pilot_end");
}

/* campaign.c cmd_light */
static void emit_mlit(const uint8_t *c)
{
    out("light_begin\n  position %ld %ld %ld\n  radius %ld\nlight_end\n", (long)s32(c + 8),
        (long)s32(c + 0x0c), (long)s32(c + 0x10), (long)s32(c + 0x14));
}

static const char *wname(uint32_t table, int32_t v, const char *what)
{
    const char *n = rlookup(table, v);
    if (!n) {
        if (v != -1)
            problem("weather %s %ld has no name", what, (long)v);
        return "nil_";
    }
    return n;
}

static void emit_colors(const uint8_t *p)
{
    int i;
    for (i = 0; i < 32; i++)
        out("    color %ld\n", (long)s32(p + i * 4));
}

/* campaign.c cmd_weather */
static void emit_wthr(const uint8_t *c)
{
    uint8_t f = c[0x0c];
    int pn;
    out("weather_begin\n");
    out("  type %s\n", wname(0x34e30, s32(c + 8), "type"));
    if (f & 1) emit_colors(c + 0x10);
    if (f & 2) {
        out("  random_percentage %ld\n", (long)s32(c + 0x90));
        out("  random_min %ld %ld %ld\n", (long)s32(c + 0x94), (long)s32(c + 0x98), (long)s32(c + 0x9c));
        out("  random_max %ld %ld %ld\n", (long)s32(c + 0xa0), (long)s32(c + 0xa4), (long)s32(c + 0xa8));
    }
    if (f & 8) out("  velocity %ld %ld %ld\n", (long)s32(c + 0xac), (long)s32(c + 0xb0), (long)s32(c + 0xb4));
    if (f & 4) out("  parsec %ld\n", (long)s32(c + 0xb8));
    if (f & ~0x0fu) problem("weather flags 0x%x", f);
    if (c[0x0d] || (c[0x0f] & ~1u))
        problem("weather header holds unknown bits");
    for (pn = 0; pn < 9; pn++) {
        const uint8_t *p = c + pn * 0xf4 + 0xbc;
        int present = pn < 8 ? (c[0x0e] >> pn) & 1 : c[0x0f] & 1;
        uint8_t a = p[4], b = p[5];
        if (!present)
            continue;
        out("  patch_begin %d\n", pn);
        out("    type %s\n", wname(0x34e30, s32(p), "type"));
        if (a & 1) out("    placement %s\n", wname(0x34e60, s32(p + 8), "placement"));
        if (a & 2) out("    position %ld %ld %ld\n", (long)s32(p + 0x0c), (long)s32(p + 0x10), (long)s32(p + 0x14));
        if (a & 4) emit_colors(p + 0x18);
        if (a & 8) out("    death %s\n", wname(0x34e70, s32(p + 0x98), "death"));
        if (s32(p + 0xa0)) {
            float fv;
            uint32_t bits = H32(p + 0xa0);
            char s[40];
            memcpy(&fv, &bits, 4);
            snprintf(s, sizeof s, "%.9g", (double)fv);
            out("    distance %s\n", s);
            {
                float back = (float)strtod(s, NULL);
                uint32_t bb;
                memcpy(&bb, &back, 4);
                if (bb != bits)
                    problem("weather distance does not round trip");
            }
        }
        if ((a & 0x30) == 0x30) {
            out("    colordef %s\n", rlookup(0x34e88, 0) ? rlookup(0x34e88, 0) : "nil_");
            out("    distancetype %s\n", wname(0x34e98, s32(p + 0xa8), "distancetype"));
        } else if (a & 0x10) {
            out("    colordef %s\n", wname(0x34e88, s32(p + 0xa8), "colordef"));
        } else if (a & 0x20) {
            out("    distancetype %s\n", wname(0x34e98, s32(p + 0xa8), "distancetype"));
        }
        if (a & 0x40) out("    velocity %ld %ld %ld\n", (long)s32(p + 0xac), (long)s32(p + 0xb0), (long)s32(p + 0xb4));
        if (a & 0x80) out("    parsec %ld\n", (long)s32(p + 0xb8));
        if (b & 1) {
            out("    random_percentage %ld\n", (long)s32(p + 0xbc));
            out("    random_min %ld %ld %ld\n", (long)s32(p + 0xc0), (long)s32(p + 0xc4), (long)s32(p + 0xc8));
            out("    random_max %ld %ld %ld\n", (long)s32(p + 0xcc), (long)s32(p + 0xd0), (long)s32(p + 0xd4));
        }
        if (b & 2) {
            out("    volume_min %ld %ld %ld\n", (long)s32(p + 0xd8), (long)s32(p + 0xdc), (long)s32(p + 0xe0));
            out("    volume_max %ld %ld %ld\n", (long)s32(p + 0xe4), (long)s32(p + 0xe8), (long)s32(p + 0xec));
        }
        if (b & 4) out("    shape %s\n", wname(0x34ec0, s32(p + 0xf0), "shape"));
        if (b & ~7u) problem("weather patch flags 0x%x", b);
        out("  patch_end\n");
    }
    out("weather_end\n");
}

/* ------------------------------------------------------------------ */
/* main chunk loop                                                     */
/* ------------------------------------------------------------------ */

static void emit_file_line(const char *kw, const uint8_t *c, int table)
{
    out("%s %s\n", kw, fileref(c + 8, table, (int)H32(c + 4) - 10));
}

static int tag_is(const uint8_t *c, const char *t)
{
    return memcmp(c, t, 4) == 0;
}

static void decompile(const uint8_t *d, uint32_t len)
{
    uint32_t pos = 12, size = H32(d + 4);
    const uint8_t *c;
    if (len < 12 || memcmp(d, "BWD\0", 4) != 0) {
        problem("not a BWD file");
        return;
    }
    if (size != len)
        problem("header size %lu, file size %lu", (unsigned long)size, (unsigned long)len);
    /* pass 1: fixed chunks */
    for (pos = 12; pos + 8 <= len; pos += H32(d + pos + 4)) {
        uint32_t sz = H32(d + pos + 4);
        c = d + pos;
        if (sz < 8 || pos + sz > len) {
            problem("bad chunk size at offset %lu", (unsigned long)pos);
            return;
        }
        if (tag_is(c, "PLNT")) g_fixed[F_PLNT] = c;
        else if (tag_is(c, "PALG")) g_fixed[F_PALG] = c;
        else if (tag_is(c, "TERR")) g_fixed[F_TERR] = c;
        else if (tag_is(c, "CLIM")) g_fixed[F_CLIM] = c;
        else if (tag_is(c, "LITE")) g_fixed[F_LITE] = c;
        else if (tag_is(c, "VWSP")) g_fixed[F_VWSP] = c;
        else if (tag_is(c, "INIT")) g_fixed[F_INIT] = c;
        else if (tag_is(c, "REV\0")) {
            if (memcmp(c + 8, "1.22", 4) != 0)
                problem("BWD written by WASM rev %.4s (this WASM writes 1.22)", (const char *)c + 8);
        }
    }
    emit_fixed();

    /* pass 2: everything else, in order */
    for (pos = 12; pos + 8 <= len; pos += H32(d + pos + 4)) {
        uint32_t sz = H32(d + pos + 4);
        char t[5];
        c = d + pos;
        memcpy(t, c, 4);
        t[4] = 0;
        if (tag_is(c, "REV\0") || tag_is(c, "DTBL") || tag_is(c, "PLNT") || tag_is(c, "PALG") ||
            tag_is(c, "TERR") || tag_is(c, "CLIM") || tag_is(c, "LITE") || tag_is(c, "VWSP") ||
            tag_is(c, "INIT"))
            continue;
        if (tag_is(c, "OBJ\0")) emit_obj(c, sz);
        else if (tag_is(c, "INCL")) emit_file_line("include", c, TBL_BWD);
        else if (tag_is(c, "BLK\0")) {
            if (g_depth > 0 && g_blk[g_depth - 1].elsei)
                problem("block inside an else clause");
            out("block %ld,%ld,%ld %ld,%ld,%ld\n", (long)s32(c + 8), (long)s32(c + 12), (long)s32(c + 16),
                (long)s32(c + 20), (long)s32(c + 24), (long)s32(c + 28));
            if (g_depth < 64) {
                g_blk[g_depth].ngt = 0;
                g_blk[g_depth].elsei = 0;
            }
            g_depth++;
        } else if (tag_is(c, "ELSB")) {
            if (g_depth == 0) {
                problem("else block outside a block");
            } else {
                flush_else(&g_blk[g_depth - 1]);
                g_blk[g_depth - 1].elsei++;
            }
            out("elseblock\n");
        } else if (tag_is(c, "ENDB")) {
            if (g_depth == 0) {
                problem("end block outside a block");
            } else {
                flush_else(&g_blk[g_depth - 1]);
                g_depth--;
            }
            out("endblock\n");
        } else if (tag_is(c, "GT\0\0")) emit_gt(c);
        else if (tag_is(c, "ANIM")) emit_file_line("animfile", c, TBL_ANIM);
        else if (tag_is(c, "CPTF")) emit_file_line("cptfile", c, TBL_CPT);
        else if (tag_is(c, "PITF")) emit_file_line("pitfile", c, TBL_BWD);
        else if (tag_is(c, "VPTF")) emit_file_line("vptfile", c, TBL_BWD);
        else if (tag_is(c, "HUDF")) emit_file_line("hudfile", c, TBL_HUD);
        else if (tag_is(c, "MGDF")) emit_file_line("mgdfile", c, TBL_MGD);
        else if (tag_is(c, "BMPJ")) {
            if (fstr(c + 10, (int)sz - 10)[0] == 0 && sz == 0x0c)
                out("3dbitmap_prj %u\n", (unsigned)H16(c + 8));
            else
                emit_file_line("3dbitmap_prj", c, TBL_MAP);
        }
        else if (tag_is(c, "MUSI")) out("music %s\n", fileref(c + 8, TBL_MUS, 9));
        else if (tag_is(c, "LTBL")) out("luma %s\n", fileref(c + 8, TBL_LUM, 9));
        else if (tag_is(c, "ASND")) out("animsound %s\n", fileref(c + 8, TBL_SND, 9));
        else if (tag_is(c, "SCRG")) out("scrounge %s\n", objref(s16(c + 8)));
        else if (tag_is(c, "THNG")) out("thing %s\n", objref(s16(c + 8)));
        else if (tag_is(c, "EYEO")) out("eyeobj %s\n", objref(s16(c + 8)));
        else if (tag_is(c, "GP\0\0")) {
            int k = s16(c + 10);
            const char *cls = k == -1 ? "nil_" : NULL;
            if (!cls) {
                cls = rlookup(T_GPCLASS, k);
                if (!cls || k > 8) {
                    problem("gamepiece class %d has no name", k);
                    cls = "nil_";
                }
            }
            out("gamepiece %s %s\n", objref(s16(c + 8)), cls);
        } else if (tag_is(c, "POFO")) {
            static const char *pof[8] = { "hdpof", "rtpof", "ctpof", "ltpof", "rapof", "lapof", "rjpof", "ljpof" };
            int w = s16(c + 10);
            if (w < 0 || w > 7) {
                problem("pof location %d", w);
                w = 0;
            }
            out("%s %s\n", pof[w], objref(s16(c + 8)));
        } else if (tag_is(c, "OBJL")) {
            const char *loc = rlookup(T_POF, s16(c + 10));
            if (!loc) {
                problem("object location %d has no name", s16(c + 10));
                loc = "nil_";
            }
            out("objloc %s %s\n", objref(s16(c + 8)), loc);
        } else if (tag_is(c, "BTHG")) out("booyowthing %s %d\n", objref(s16(c + 8)), (int)s16(c + 10));
        else if (tag_is(c, "XPLO")) {
            int idx = s16(c + 8), b = s16(c + 12);
            if (b < 0 || b > 0x24)
                problem("xplode value %d out of range", b);
            out("xplode %s %d %d\n", idx == -1 ? "null" : objref(idx), (int)s16(c + 10), b);
        } else if (tag_is(c, "NAVP")) {
            const char *text = fstr(c + 0x24, 0x15);
            if (bad_text(text))
                problem("navpoint text cannot be written");
            out("navpoint %ld,%ld,%ld %s %d %d %d %d %d %s \"%s\"\n", (long)s32(c + 8), (long)s32(c + 12),
                (long)s32(c + 16), num(s32(c + 0x14), NUM_LF, 65536.0), (int)s16(c + 0x18), (int)s16(c + 0x1a),
                (int)s16(c + 0x1c), (int)s16(c + 0x1e), (int)s16(c + 0x20), actions(H16(c + 0x22)), text);
        } else if (tag_is(c, "NAVO")) {
            out("navobject %d %s %d %s\n", (int)s16(c + 8), objref(s16(c + 10)), (int)s16(c + 12), actions(H16(c + 14)));
        } else if (tag_is(c, "LITO")) out("lightobj %s\n", objref(s16(c + 8)));
        else if (tag_is(c, "TSK\0")) {
            const char *buf = fstr(c + 0x0e, (int)sz - 0x0e);
            const char *semi = strchr(buf, ';');
            const char *tn = rlookup(T_TASKS, s16(c + 8));
            int idx = atoi(buf);
            if (!tn) {
                problem("task type %d has no name", s16(c + 8));
                tn = "nil_";
            }
            if (!semi)
                problem("task without parameters");
            out("task %s %ld %s;%s\n", tn, (long)s32(c + 0x0a), objref(idx), semi ? semi + 1 : "");
        } else if (tag_is(c, "POS\0")) {
            out("position %s %ld,%ld,%ld\n", objref(s16(c + 8)), (long)s32(c + 0x0a), (long)s32(c + 0x0e), (long)s32(c + 0x12));
        } else if (tag_is(c, "ROT\0")) {
            out("rotate %s %s,%s,%s\n", objref(s16(c + 8)), num(s32(c + 0x0a), NUM_F, 65536.0),
                num(s32(c + 0x0e), NUM_F, 65536.0), num(s32(c + 0x12), NUM_F, 65536.0));
        } else if (tag_is(c, "HRZM")) {
            out("horizon_map %ld,%ld\n", (long)s32(c + 8), (long)s32(c + 12));
        } else if (tag_is(c, "GNDM") || tag_is(c, "SKYM")) {
            int v = s32(c + 0x10);
            const char *cel = v == -1 ? "" : symname(TBL_MAP, v);
            char nb[16];
            if (!cel) {
                snprintf(nb, sizeof nb, "%d", v);
                cel = nb;
            }
            out("%s %ld,%ld, %s\n", tag_is(c, "GNDM") ? "ground_map" : "sky_map", (long)s32(c + 8), (long)s32(c + 12), cel);
        } else if (tag_is(c, "BMID")) out("3dbitmap_idlist %d %d\n", (int)s16(c + 8), (int)s16(c + 10));
        else if (tag_is(c, "BSEC")) out("3dbitmap_sec %d %s\n", (int)s16(c + 8), num(s16(c + 10), NUM_F, 182.0));
        else if (tag_is(c, "BMEN")) out("3dbitmap_enable %d %d\n", (int)s16(c + 8), (int)s16(c + 10));
        else if (tag_is(c, "FPRJ")) {
            const char *fill = rlookup(T_FILLTYPE, s16(c + 8)), *flag = rlookup(T_FLAGTYPE, (uint16_t)H16(c + 10));
            const char *nm = fstr(c + 0x0e, 8);
            if (!fill) { problem("frame fill type %d has no name", s16(c + 8)); fill = "nil_"; }
            if (!flag) { problem("frame flag type 0x%x has no name", H16(c + 10)); flag = "nil_"; }
            if (nm[0])
                out("frame_prj %s %s %s\n", nm, fill, flag);
            else
                out("frame_prj %u %s %s\n", (unsigned)H16(c + 0x0c), fill, flag);
        } else if (tag_is(c, "PLGO")) {
            out("polyoffset %ld,%ld,%ld\n", (long)s32(c + 8), (long)s32(c + 12), (long)s32(c + 16));
        } else if (tag_is(c, "HTXT")) {
            const char *s = fstr(c + 8, 0x0f);
            if (bad_text(s))
                problem("hidden text cannot be written");
            out("hidden_text \"%s\"\n", s);
        } else if (tag_is(c, "SUPS")) {
            const char *s = fstr(c + 8, 0x0f);
            if (bad_word(s))
                problem("supscreen name cannot be written");
            out("supscreen %s\n", s);
        } else if (tag_is(c, "BLKX")) {
            int k;
            out("block_xform");
            for (k = 0; k < 3; k++)
                out(" %s,%s,%s", num(s32(c + 8 + k * 12), NUM_LF, k == 1 ? 65536.0 : 1.0),
                    num(s32(c + 12 + k * 12), NUM_LF, k == 1 ? 65536.0 : 1.0),
                    num(s32(c + 16 + k * 12), NUM_LF, k == 1 ? 65536.0 : 1.0));
            out("\n");
        } else if (tag_is(c, "REPR")) out("rep\n");
        else if (tag_is(c, "ENDR")) out("endrep\n");
        else if (tag_is(c, "MON\0")) {
            out("mangle_on\n");
            if (g_manglecnt <= 999) {
                char s[16];
                w_itoa(g_manglecnt, s, 10);
                snprintf(g_suffix, sizeof g_suffix, "%.3s", s);
                g_manglecnt++;
            }
        } else if (tag_is(c, "MOFF")) {
            out("mangle_off\n");
            g_suffix[0] = 0;
        } else if (tag_is(c, "VIEW")) out("view %ld %ld\n", (long)s32(c + 8), (long)s32(c + 12));
        else if (tag_is(c, "AFFL")) out("affiliation %ld\n", (long)s32(c + 8));
        else if (tag_is(c, "CAMO")) out("camo %ld %ld\n", (long)s32(c + 8), (long)s32(c + 12));
        else if (tag_is(c, "ORDR")) {
            out("orders_begin\n");
            emit_text(fstr(c + 8, (int)sz - 8), "orders_end");
        } else if (tag_is(c, "PDSC")) {
            out("planet_desc_begin %ld\n", (long)s32(c + 8));
            emit_text(fstr(c + 0x0c, (int)sz - 0x0c), "planet_desc_end");
        } else if (tag_is(c, "SDSC")) {
            int n = s32(c + 0x14), i;
            out("sdesc %ld %ld %ld %d", (long)s32(c + 8), (long)s32(c + 12), (long)s32(c + 16), n);
            for (i = 0; i < n && 0x18 + i * 0x10 < (int)sz; i++)
                out(" %s", fstr(c + 0x18 + i * 0x10, 0x10));
            out("\n");
        } else if (tag_is(c, "STAR")) {
            int n = (int)((sz - 8) / 0x18), i, maxa = -1;
            for (i = 0; i < n; i++)
                if (s32(c + 8 + i * 0x18) > maxa)
                    maxa = s32(c + 8 + i * 0x18);
            if (maxa >= 0 && maxa + 1 != g_nalliance) {
                out("alliance\n");
                for (i = 0; i <= maxa; i++)
                    out("al%d\n", i);
                out("end\n");
                g_nalliance = maxa + 1;
            }
            out("star\n");
            for (i = 0; i < n; i++) {
                const uint8_t *e = c + 8 + i * 0x18;
                int a = s32(e), dv = s32(e + 4);
                const char *disp = rlookup(T_DISPOSITION, dv);
                const char *form = fstr(e + 8, 0x10);
                char an[16];
                snprintf(an, sizeof an, a < 0 ? "nil_" : "al%d", a);
                if (!disp) { problem("disposition %d has no name", dv); disp = "nil_"; }
                if (form[0] == 0) {
                    if (dv != 1) problem("star without formation");
                    out("st%d %s\n", i, an);
                } else {
                    out("st%d %s %s %s\n", i, an, form, disp);
                }
            }
            out("end\n");
            g_nstars = n;
        } else if (tag_is(c, "MTBL")) emit_mtbl(c);
        else if (tag_is(c, "PTBL")) {
            int n = (int)((sz - 0x48) / 0x1c), i, k;
            out("path %s\n", fstr(c + 8, 0x40));
            for (i = 0; i < n; i++) {
                const uint8_t *e = c + 0x48 + i * 0x1c;
                for (k = 0; k < 6; k++)
                    out("%ld ", (long)s32(e + k * 4));
                out("%s\n", num(s32(e + 0x18), NUM_STRTOD, 182.0));
            }
            out("end\n");
        } else if (tag_is(c, "FTBL")) {
            int n = (int)((sz - 0x18) / 0x0c), i;
            out("formation %s\n", fstr(c + 8, 0x10));
            for (i = 0; i < n; i++) {
                const uint8_t *e = c + 0x18 + i * 0x0c;
                out("%ld %ld %s\n", (long)s32(e), (long)s32(e + 4), num(s32(e + 8), NUM_STRTOD_HALF, 65536.0));
            }
            out("end\n");
        } else if (tag_is(c, "STBL")) {
            int n = (int)((sz - 8) / 12), i;
            out("scenario_table\n");
            for (i = 0; i < n; i++)
                out("%s\n", fstr(c + 8 + i * 12, 12));
            out("end\n");
        } else if (tag_is(c, "GTBL")) {
            int n = (int)((sz - 8) / 12), i;
            out("gp_chassis_table\n");
            for (i = 0; i < n; i++)
                out("%d %s\n", i, fileref(c + 8 + i * 12, TBL_BWD, 9));
            out("end\n");
        } else if (tag_is(c, "GPS\0")) {
            const char *lead = rlookup(T_LEADER, c[0x0d]), *ctl = rlookup(T_AUTHORITY, c[0x0e]);
            const char *word;
            const char *cs = fstr(c + 0x36, 0x15), *tx = fstr(c + 0x4c, 0x15);
            int k;
            switch (c[0x23]) {
            case 0x0c: word = " nevertarget"; break;
            case 0x14: word = " alwaystarget"; break;
            case 0x04: word = ""; break;
            case 0x00: word = " notarget"; break;
            default: word = ""; problem("gp_spec target flags 0x%x", c[0x23]);
            }
            if (!lead) { problem("authority %d has no name", c[0x0d]); lead = "nil_"; }
            if (!ctl) { problem("controller %d has no name", c[0x0e]); ctl = "nil_"; }
            if (bad_text(cs) || bad_text(tx))
                problem("gp_spec text cannot be written");
            if (c[0x0f] || c[0x22])
                problem("GPS holds values WASM never writes");
            {
                const char *ch = fstr(c + 0x24, 9), *mk = fstr(c + 0x2d, 9);
                int cid = s16(c + 10), mid = s16(c + 8);
                if (cid >= 0 && prj_symbol(TBL_BWD, ch) != cid)
                    problem("chassis \"%s\" is %d in the BWD, %d in this MW2.PRJ", ch, cid, prj_symbol(TBL_BWD, ch));
                if (cid < 0 && prj_symbol(TBL_BWD, ch) != -1)
                    problem("chassis \"%s\" was not in the project when this BWD was built", ch);
                if (mid >= 0 && prj_symbol(TBL_MEK, mk) != mid)
                    problem("mech \"%s\" is %d in the BWD, %d in this MW2.PRJ", mk, mid, prj_symbol(TBL_MEK, mk));
                if (mid < 0 && prj_symbol(TBL_MEK, mk) != -1)
                    problem("mech \"%s\" was not in the project when this BWD was built", mk);
                out("gp_spec %s %s %d %s %s %s", ch[0] ? ch : ".", mk[0] ? mk : ".", c[0x0c], lead, ctl, actions(H16(c + 0x20)));
            }
            for (k = 0; k < 8; k++)
                out(" %d", (int)s16(c + 0x10 + k * 2));
            out(" \"%s\" \"%s\"%s\n", cs, tx, word);
        } else if (tag_is(c, "CPGN")) emit_cpgn(c);
        else if (tag_is(c, "PILT")) emit_person(c, 0);
        else if (tag_is(c, "TECH")) emit_person(c, 1);
        else if (tag_is(c, "MLIT")) emit_mlit(c);
        else if (tag_is(c, "WTHR")) emit_wthr(c);
        else if (tag_is(c, "ANM2")) {
            int n = s16(c + 0x0c), i;
            out("anim_2d %d %d", (int)s16(c + 8), (int)s16(c + 10));
            for (i = 1; i <= n; i++) {
                const char *f = symname(TBL_SHP, s16(c + 0x0c + i * 2));
                if (!f) {
                    problem("2d animation frame %d is not in this MW2.PRJ", s16(c + 0x0c + i * 2));
                    f = "nil_";
                }
                out(" %s", f);
            }
            out("\n");
        } else {
            problem("chunk %s (%lu bytes) has no WLD equivalent", t, (unsigned long)sz);
        }
    }
    if (g_depth)
        problem("%d block(s) not closed", g_depth);
}

/* ------------------------------------------------------------------ */

static void usage(void)
{
    printf("bwd2wld %s - BWD to WLD decompiler for MechWarrior 2 / Mercenaries\n\n"
           "usage: bwd2wld [/p=projdir] input.bwd [output.wld | -]\n"
           "       bwd2wld [/p=projdir] mission.mwm [outdir]\n"
           "       bwd2wld [/p=projdir] directory [outdir]\n"
           "       bwd2wld [/p=projdir] /all [outdir]\n\n"
           "  /p=projdir  directory holding MW2.PRJ (default: MW2PROJ, then the\n"
           "              current directory)\n"
           "  input.bwd   one BWD; output defaults to the input name with .wld,\n"
           "              \"-\" writes to stdout\n"
           "  mission.mwm every BWD in a mission archive (default outdir: the\n"
           "              archive name without .mwm)\n"
           "  directory   every .bwd file in a folder (default outdir: the same folder)\n"
           "  /all        every BWD in MW2.PRJ (default outdir: wld)\n\n"
           "Exit code 0 when every WLD reassembles to the same BWD, 1 when something\n"
           "could not be expressed (see the \"#!\" lines), 2 on errors.\n", B2W_VERSION);
}

static void reset_state(void)
{
    memset(g_fixed, 0, sizeof g_fixed);
    g_nobj = 0;
    g_suffix[0] = 0;
    g_depth = 0;
    g_nstars = 0;
    g_nalliance = 0;
    g_coll = (int)R32(G_COLLISION);
    g_manglecnt = (int)R32(G_MANGLECNT);
}

/* decompile one BWD image into <outname> ("-" = stdout); returns 0, 1 or 2 */
static int decompile_to(const char *label, const uint8_t *data, uint32_t len, const char *outname)
{
    int before = g_problems;
    g_inname = label;
    if (!strcmp(outname, "-"))
        g_out = stdout;
    else if ((g_out = fopen(outname, "w")) == NULL) {
        fprintf(stderr, "bwd2wld: cannot write %s\n", outname);
        return 2;
    }
    reset_state();
    out("# %s - decompiled by bwd2wld %s\n", label, B2W_VERSION);
    decompile(data, len);
    if (g_out != stdout)
        fclose(g_out);
    return g_problems > before ? 1 : 0;
}

static void make_dir(const char *d)
{
#ifdef _WIN32
    char cmd[700];
    snprintf(cmd, sizeof cmd, "mkdir \"%s\" 2>nul", d);
#else
    char cmd[700];
    snprintf(cmd, sizeof cmd, "mkdir -p '%s' 2>/dev/null", d);
#endif
    if (system(cmd)) { /* exists already */ }
}

static void lower(char *s)
{
    for (; *s; s++)
        if (*s >= 'A' && *s <= 'Z')
            *s = (char)(*s + 32);
}

/* every BWD resource of MW2.PRJ */
static int do_all(const char *dir)
{
    uint32_t va = prj_load("TABL", prj_table(TBL_BWD));
    uint8_t *p;
    int i, j, count, rc = 0, n = 0, bad = 0;
    if (!va) {
        fprintf(stderr, "bwd2wld: MW2.PRJ has no BWD table\n");
        return 2;
    }
    make_dir(dir);
    p = M(va);
    count = (int)(int16_t)H16(p + 8);
    for (i = 0; i < count; i++) {
        uint8_t *e = p + 12 + i * 12;
        char name[16], path[1400];
        int id = (int)(int16_t)H16(e + 10), sz, r;
        uint32_t bva;
        for (j = 0; j < 10; j++)
            name[j] = (char)(-(int8_t)e[j]);
        name[10] = 0;
        sz = prj_res_size("BWD\0", id);
        bva = sz > 0 ? prj_load("BWD\0", id) : 0;
        if (!bva || sz < 12 || memcmp(M(bva), "BWD\0", 4) != 0)
            continue;
        lower(name);
        snprintf(path, sizeof path, "%s/%s.wld", dir, name);
        r = decompile_to(name, M(bva), (uint32_t)sz, path);
        n++;
        if (r) bad++;
        if (r > rc) rc = r;
    }
    fprintf(stderr, "bwd2wld: %d files written to %s, %d with notes\n", n, dir, bad);
    return rc;
}

/* every .bwd member of a mission archive (tar) */
static int do_mwm(const uint8_t *t, long len, const char *dir)
{
    long pos = 0;
    int rc = 0, n = 0, bad = 0;
    make_dir(dir);
    while (pos + 512 <= len && t[pos]) {
        char name[101], path[1400];
        long size = strtol((const char *)t + pos + 124, NULL, 8);
        size_t l;
        memcpy(name, t + pos, 100);
        name[100] = 0;
        l = strlen(name);
        pos += 512;
        if (size < 0 || pos + size > len)
            break;
        if (l > 4 && w_stricmp(name + l - 4, ".bwd") == 0) {
            const char *base = strrchr(name, '/') ? strrchr(name, '/') + 1 : name;
            char stem[101];
            int r;
            snprintf(stem, sizeof stem, "%.*s", (int)(strlen(base) - 4), base);
            lower(stem);
            snprintf(path, sizeof path, "%s/%s.wld", dir, stem);
            r = decompile_to(base, t + pos, (uint32_t)size, path);
            n++;
            if (r) bad++;
            if (r > rc) rc = r;
        } else if (t[pos - 512 + 156] == '0' || t[pos - 512 + 156] == 0) {
            /* copy the briefing and name texts along */
            const char *base = strrchr(name, '/') ? strrchr(name, '/') + 1 : name;
            FILE *f;
            snprintf(path, sizeof path, "%s/%s", dir, base);
            if ((f = fopen(path, "wb")) != NULL) {
                fwrite(t + pos, 1, (size_t)size, f);
                fclose(f);
            }
        }
        pos += (size + 511) & ~511L;
    }
    fprintf(stderr, "bwd2wld: %d files written to %s, %d with notes\n", n, dir, bad);
    return rc;
}

/* every *.bwd file in a directory */
static int bwd_file(const char *n)
{
    size_t l = strlen(n);
    return l > 4 && w_stricmp(n + l - 4, ".bwd") == 0;
}

static int do_one_file(const char *dir, const char *name, const char *outdir, int *n, int *bad)
{
    char in[1400], path[1400], stem[300];
    FILE *f;
    long len;
    uint8_t *data;
    int r;
    snprintf(in, sizeof in, "%s/%s", dir, name);
    if ((f = fopen(in, "rb")) == NULL)
        return 2;
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);
    data = (uint8_t *)calloc(1, (size_t)len + 16);
    if (!data || fread(data, 1, (size_t)len, f) != (size_t)len) {
        fclose(f);
        free(data);
        return 2;
    }
    fclose(f);
    snprintf(stem, sizeof stem, "%.*s", (int)(strlen(name) - 4), name);
    lower(stem);
    snprintf(path, sizeof path, "%s/%s.wld", outdir, stem);
    r = decompile_to(name, data, (uint32_t)len, path);
    free(data);
    (*n)++;
    if (r) (*bad)++;
    return r;
}

static int do_dir(const char *dir, const char *outdir)
{
    int rc = 0, n = 0, bad = 0, r;
    make_dir(outdir);
#ifdef _MSC_VER
    {
        char pat[1400];
        struct _finddata_t fd;
        intptr_t h;
        snprintf(pat, sizeof pat, "%s\\*", dir);
        h = _findfirst(pat, &fd);
        if (h != -1) {
            do {
                if (!(fd.attrib & _A_SUBDIR) && bwd_file(fd.name)) {
                    r = do_one_file(dir, fd.name, outdir, &n, &bad);
                    if (r > rc) rc = r;
                }
            } while (_findnext(h, &fd) == 0);
            _findclose(h);
        }
    }
#else
    {
        DIR *d = opendir(dir);
        struct dirent *e;
        if (!d) {
            fprintf(stderr, "bwd2wld: cannot read directory %s\n", dir);
            return 2;
        }
        while ((e = readdir(d)) != NULL)
            if (bwd_file(e->d_name)) {
                r = do_one_file(dir, e->d_name, outdir, &n, &bad);
                if (r > rc) rc = r;
            }
        closedir(d);
    }
#endif
    fprintf(stderr, "bwd2wld: %d files written to %s, %d with notes\n", n, outdir, bad);
    return rc;
}

static int is_dir(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR;
}

int main(int argc, char **argv)
{
    const char *in = NULL, *outname = NULL, *proj = NULL;
    char path[600], wld[600];
    FILE *f;
    uint8_t *data;
    long len;
    int i, all = 0;
    size_t l;

    for (i = 1; i < argc; i++) {
        if ((argv[i][0] == '/' || argv[i][0] == '-') && (argv[i][1] == 'p' || argv[i][1] == 'P') && argv[i][2] == '=')
            proj = argv[i] + 3;
        else if (!w_stricmp(argv[i], "/all") || !w_stricmp(argv[i], "-all"))
            all = 1;
        else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "/?") || !strcmp(argv[i], "--help")) {
            usage();
            return 0;
        } else if (!in && !all)
            in = argv[i];
        else if (!outname)
            outname = argv[i];
    }
    if (!in && !all) {
        usage();
        return 2;
    }
    mem_init();
    if (!proj)
        proj = getenv("MW2PROJ");
    if (proj && *proj) {
        l = strlen(proj);
        snprintf(path, sizeof path, "%s%s%s", proj, (proj[l - 1] == '/' || proj[l - 1] == '\\') ? "" : "/", "mw2.prj");
    } else {
        snprintf(path, sizeof path, "mw2.prj");
    }
    if (prj_open(path) != 0) {
        fprintf(stderr, "bwd2wld: cannot open project file %s\n", path);
        return 2;
    }
    if (prj_table_note()[0])
        fprintf(stderr, "bwd2wld: this project numbers its symbol tables differently (%s)\n", prj_table_note());
    g_quiet = 1;
    if (all)
        return do_all(outname ? outname : "wld");
    if (is_dir(in))
        return do_dir(in, outname ? outname : in);

    f = w_fopen_ci(in, "rb");
    if (!f) {
        fprintf(stderr, "bwd2wld: cannot open %s\n", in);
        return 2;
    }
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);
    data = (uint8_t *)calloc(1, (size_t)len + 16);
    if (!data || fread(data, 1, (size_t)len, f) != (size_t)len) {
        fprintf(stderr, "bwd2wld: cannot read %s\n", in);
        return 2;
    }
    fclose(f);

    l = strlen(in);
    if (l > 4 && w_stricmp(in + l - 4, ".mwm") == 0) {
        if (!outname) {
            snprintf(wld, sizeof wld, "%.*s", (int)(l - 4), in);
            outname = wld;
        }
        return do_mwm(data, len, outname);
    }
    g_quiet = 0;
    if (!outname) {
        char *dot;
        snprintf(wld, sizeof wld, "%s", in);
        dot = strrchr(wld, '.');
        if (dot && !strchr(dot, '/') && !strchr(dot, '\\'))
            *dot = 0;
        strcat(wld, ".wld");
        outname = wld;
    }
    return decompile_to(in, data, (uint32_t)len, outname);
}
