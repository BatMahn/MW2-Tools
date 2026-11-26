/*
 * core.c - shared helpers of the World Assembler: warnings, name tables,
 * the object name table, chunk buffer helpers, BWD include validation.
 *
 * The comment before each function gives the address of the routine in the
 * original WASM.EXE it was decompiled from.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "wasm.h"

uint32_t tagat(uint32_t va) { return R32(va); }
uint32_t tag1(int off) { return R32(TAGS1 + (uint32_t)off); }
uint32_t tag2(int off) { return R32(TAGS2 + (uint32_t)off); }

uint8_t *cur(void)   { return M(R32(G_CHUNKPTR)); }
uint32_t curva(void) { return R32(G_CHUNKPTR); }
void advance(int32_t n) { W32(G_CHUNKPTR, R32(G_CHUNKPTR) + (uint32_t)n); }

void chunk_max(int32_t size)
{
    if (size > RS32(G_MAXCHUNK))
        W32(G_MAXCHUNK, (uint32_t)size);
}

void emit_tag_only(uint32_t tag)
{
    uint8_t *p = cur();
    HW32(p, tag);
    HW32(p + 4, 8);
    advance(8);
    chunk_max(8);
}

void fatal_flag(void) { W32(G_FATAL, 1); }

/* 13144: remember the highest warning level, return the level */
int warn(int level)
{
    if (RS32(G_MAXWARN) < level + 1)
        W32(G_MAXWARN, (uint32_t)(level + 1));
    return level;
}

int warn_on(int level)
{
    return warn(level) < RS32(G_WARNLEVEL);
}

/* 139d8: case-insensitive look-up in a {char *name, int value} table.
   Tables in the data segment are stored back to back; a table ends at the
   first NULL name pointer, exactly like the original. */
int lookup(uint32_t table, const char *name)
{
    int i, j;
    size_t len = strlen(name);
    for (i = 0; ; i++) {
        uint32_t np = R32(table + (uint32_t)i * 8);
        const char *n;
        if (np == 0)
            return -1;
        n = S(np);
        if (strlen(n) != len)
            continue;
        for (j = 0; j < (int)len; j++)
            if (w_tolower((uint8_t)n[j]) != w_tolower((uint8_t)name[j]))
                break;
        if (j == (int)len)
            return (int)R32(table + (uint32_t)i * 8 + 4);
    }
}

/* 13ab8: reverse look-up, returns the name or NULL */
const char *lookup_name(uint32_t table, int value)
{
    int i;
    for (i = 0; ; i++) {
        uint32_t np = R32(table + (uint32_t)i * 8);
        if (np == 0)
            return NULL;
        if ((int)R32(table + (uint32_t)i * 8 + 4) == value)
            return S(np);
    }
}

/* 11654 */
int symbol(int table, const char *name)
{
    return prj_symbol(table, name);
}

/* ------------------------------------------------------------------ */
/* object name table                                                   */
/* ------------------------------------------------------------------ */

/* 12da8: add an object name; 1 = added, -2 = already defined,
   -1 = table full, 0 = no name */
int obj_add(char *name, uint32_t type)
{
    int n;
    uint32_t p;
    if (name == NULL)
        return 0;
    if (obj_find(name) != -1)
        return -2;
    n = RS32(G_OBJCOUNT);
    if (n > 999 || (int32_t)(R32(G_OBJTEXTPTR) - R32(G_OBJTEXT)) > 31999) {
        W_PRINTF("Error - Too many objects in file - caused buffer overflow\n");
        return -1;
    }
    if (strlen(name) > 0x1f)
        name[0x1f] = 0;
    p = R32(G_OBJTEXTPTR);
    strcpy(S(p), name);
    W32(R32(G_OBJNAMES) + (uint32_t)n * 4, p);
    W32(R32(G_OBJTYPES) + (uint32_t)n * 4, type);
    W32(R32(G_OBJREFS) + (uint32_t)n * 4, 0);
    W32(G_OBJTEXTPTR, p + (uint32_t)strlen(name) + 1);
    W32(G_OBJCOUNT, (uint32_t)(n + 1));
    return 1;
}

/* 12ea4: index of an object name, -1 if unknown (truncates to 31 chars) */
int obj_find(char *name)
{
    int i, n;
    if (name == NULL)
        return -1;
    if (strlen(name) > 0x1f)
        name[0x1f] = 0;
    n = RS32(G_OBJCOUNT);
    for (i = 0; i < n; i++)
        if (w_stricmp(S(R32(R32(G_OBJNAMES) + (uint32_t)i * 4)), name) == 0)
            return i;
    return -1;
}

/* 12f04 */
uint32_t obj_type(char *name)
{
    int i, n;
    if (name == NULL)
        return 0;
    if (strlen(name) > 0x1f)
        name[0x1f] = 0;
    n = RS32(G_OBJCOUNT);
    for (i = 0; i < n; i++)
        if (w_stricmp(S(R32(R32(G_OBJNAMES) + (uint32_t)i * 4)), name) == 0)
            return R32(R32(G_OBJTYPES) + (uint32_t)i * 4);
    return 0;
}

/* 12f70 */
char *obj_name(int idx, char *out)
{
    if (out && RS32(G_OBJCOUNT) > 0 && idx >= 0 && idx < RS32(G_OBJCOUNT)) {
        strcpy(out, S(R32(R32(G_OBJNAMES) + (uint32_t)idx * 4)));
        return out;
    }
    return NULL;
}

/* 12fc4 */
uint32_t obj_refs(int idx)
{
    if (RS32(G_OBJCOUNT) > 0 && idx >= 0 && idx < RS32(G_OBJCOUNT))
        return R32(R32(G_OBJREFS) + (uint32_t)idx * 4);
    return 0;
}

/* 12fec */
int obj_mark(int idx, uint32_t flags)
{
    if (RS32(G_OBJCOUNT) > 0 && idx >= 0 && idx < RS32(G_OBJCOUNT)) {
        uint32_t a = R32(G_OBJREFS) + (uint32_t)idx * 4;
        W32(a, R32(a) | flags);
        return 1;
    }
    return 0;
}

/* 13020 */
int obj_count(void) { return RS32(G_OBJCOUNT); }

/* 18c9c: set the 3 character name-mangle suffix (mangle_on/off) */
void mangle_set(const char *s)
{
    memset(M(G_MANGLE), 0, 4);
    if (s)
        w_strncpy(S(G_MANGLE), s, 3);
}

/* 18ccc: append the mangle suffix to a name */
void mangle_apply(char *s)
{
    strcat(s, S(G_MANGLE));
}

/* ------------------------------------------------------------------ */
/* line helpers                                                        */
/* ------------------------------------------------------------------ */

/* 18d08: keyword prefix test (case-insensitive) */
int kw(const char *line, const char *k)
{
    return w_strnicmp(line, k, (int)strlen(k)) == 0;
}

/* 18d38: cut the line at newline, '#' and '*' */
void clean_line(char *s)
{
    char *p;
    if ((p = strchr(s, '\n')) != NULL) *p = 0;
    if ((p = strchr(s, '#')) != NULL) *p = 0;
    if ((p = strchr(s, '*')) != NULL) *p = 0;
}

/* 19718: read the next non-blank line */
int read_line(char *buf, int n, WFILE *f)
{
    char *p;
    for (;;) {
        if (w_fgets(buf, n, f) == NULL)
            return 0;
        clean_line(buf);
        for (p = buf; *p; p++)
            if (!w_isspace((uint8_t)*p))
                return 1;
    }
}

/* 19770: copy the next white-space delimited word, advance *pp */
int get_word(char **pp, char *out)
{
    int n = 0;
    *out = 0;
    for (;;) {
        char *p = *pp;
        if (!w_isspace((uint8_t)*p)) {
            while (!w_isspace((uint8_t)**pp) && **pp) {
                *out++ = **pp;
                (*pp)++;
                n++;
            }
            *out = 0;
            return n;
        }
        if (*p == 0)
            return 0;
        (*pp)++;
    }
}

/* 197e8: does the next non-space character equal *c ? */
int has_char(const char *p, const char *c)
{
    if (*p == 0)
        return 0;
    for (;;) {
        if (*p == *c)
            return 1;
        if (!w_isspace((uint8_t)*p))
            return 0;
        p++;
        if (*p == 0)
            return 0;
    }
}

/* 19830: copy the text between q[0] and q[1], advance *pp */
int get_quoted(char **pp, char *out, const char *q)
{
    int n = 0;
    char *p = *pp;
    *out = 0;
    if (*p == 0)
        return 0;
    for (;;) {
        if (*p == q[0]) {
            *pp = p + 1;
            for (;;) {
                p = *pp;
                if (*p == q[1]) {
                    *pp = p + 1;
                    *out = 0;
                    return n;
                }
                if (*p == 0)
                    return 0;
                *pp = p + 1;
                n++;
                *out++ = *p;
            }
        }
        *pp = p + 1;
        p = *pp;
        if (*p == 0)
            return 0;
    }
}

/* ------------------------------------------------------------------ */
/* file references                                                     */
/* ------------------------------------------------------------------ */

/* 13034: "1.22" taken from the RCS revision string */
uint32_t rev_number(void)
{
    const char *rcs = S(0x30cd0);
    const char *p = rcs;
    uint8_t out[4] = { 0, 0, 0, 0 };
    int ok = 0;
    for (;;) {
        p = strchr(p, '$');
        if (!p) break;
        p++;
        if (*p == 'R') break;
    }
    if (p && (p = strchr(p, ':')) != NULL) {
        int k, left = 4, pos = 3;
        while (w_isspace((uint8_t)p[1])) p++;
        p += 4;
        for (k = 0; k < 4; k++) {
            char c = *p--;
            if (w_isdigit((uint8_t)c) || c == '.') {
                out[pos--] = (uint8_t)c;
                left--;
            }
        }
        for (k = 0; k < left; k++)
            out[pos--] = ' ';
        ok = 1;
    }
    if (!ok) {
        W_PRINTF("Error - unable to generate valid Rev # for BWD chunk\n");
        fatal_flag();
    }
    return H32(out);
}

/* 13ba0: check the REV chunk of an included BWD */
static int check_rev(uint8_t *chunk)
{
    uint32_t r = rev_number();
    if (chunk == NULL || H32(chunk) != R32(0x34744)) {
        char cur4[5];
        memcpy(cur4, &r, 4); cur4[4] = 0;
        HW32((uint8_t *)cur4, r);
        W_PRINTF("Error - BWD file generated by old WASM version - Current WASM is rev %s\n", cur4);
        fatal_flag();
        return 0;
    } else {
        uint8_t *v = chunk + 8;
        uint32_t have = ((uint32_t)v[0] << 24) | ((uint32_t)v[1] << 16) | ((uint32_t)v[2] << 8) | v[3];
        uint8_t *c = M(0x34618);
        uint32_t want = ((uint32_t)c[0] << 24) | ((uint32_t)c[1] << 16) | ((uint32_t)c[2] << 8) | c[3];
        if (have < want) {
            if (warn_on(0)) {
                char a[5], b[5];
                memcpy(a, v, 4); a[4] = 0;
                HW32((uint8_t *)b, r); b[4] = 0;
                W_PRINTF("Warning - BWD file generated by WASM rev %s - Current WASM is rev %s\n", a, b);
            }
            return 0;
        }
        return 1;
    }
}

typedef struct {
    int      from_prj;
    int      id;
    int32_t  size;
    int32_t  maxchunk;
    uint8_t *base;
    uint8_t *pos;
    uint8_t *alloc;
} BwdReader;

/* 10528: open an included BWD (from the project file or the disk) */
static int bwd_open(uint8_t *ref, BwdReader *r)
{
    char name[13];
    int id = (int)(int16_t)H16(ref);
    int32_t expect = -1;
    uint8_t *data = NULL;
    char *dot;

    memset(r, 0, sizeof *r);
    memcpy(name, ref + 2, 12);
    name[12] = 0;
    if (id != -2) {
        if (id == -1) {
            if ((dot = strchr(name, '.')) != NULL) *dot = 0;
            id = symbol(TBL_BWD, name);
            if (id == -1 && warn(2) < RS32(G_WARNLEVEL))
                W_PRINTF("Warning - Can't find symbol %s in BWD Table\n", name);
        }
        if (id != -1) {
            uint32_t va;
            r->from_prj = 1;
            r->id = id;
            va = prj_load("BWD\0", id);
            if (!va)
                W_PRINTF("Error - Can't find BWD file ID %d in project file\n", id);
            else {
                data = M(va);
                expect = prj_res_size("BWD\0", id);
            }
        }
    }
    memcpy(name, ref + 2, 12);
    name[12] = 0;
    if (id == -2 || id == -1) {
        FILE *f;
        r->from_prj = 0;
        r->id = 0xffff;
        if (strchr(name, '.') == NULL) {
            strcat(name, ".");
            strcat(name, "BWD");
        }
        f = w_fopen_ci(name, "rb");
        if (!f) {
            W_PRINTF("Error - Can't open BWD file %s\n", name);
        } else {
            long len;
            fseek(f, 0, SEEK_END);
            len = ftell(f);
            fseek(f, 0, SEEK_SET);
            r->alloc = (uint8_t *)calloc(1, (size_t)len + 16);
            if (fread(r->alloc, 1, (size_t)len, f) == (size_t)len) {
                data = r->alloc;
                expect = (int32_t)len;
            }
            fclose(f);
        }
    }
    if (!data)
        return 0;
    if (H32(data) != R32(0x34740)) {
        W_PRINTF("Warning - File %s is not a valid BWD format\n", name);
        return 0;
    }
    r->size = (int32_t)H32(data + 4);
    r->maxchunk = (int32_t)H32(data + 8);
    r->base = data;
    r->pos = data;
    if (expect != -1 && expect != r->size && warn_on(0))
        W_PRINTF("Warning - BWD file header for %s contains incorrect file size\n", name);
    return 1;
}

/* 1077c: next chunk of an included BWD */
static uint8_t *bwd_next(BwdReader *r)
{
    uint32_t step = (H32(r->pos) == R32(0x34740)) ? 0x0c : H32(r->pos + 4);
    uint8_t *n = r->pos + step;
    if ((int32_t)(n - r->base) < r->size) {
        uint32_t sz = H32(n + 4);
        if ((int32_t)sz > r->maxchunk || sz < 8) {
            if (warn_on(0))
                W_PRINTF("Warning - BWD chunk with invalid size was encountered\n");
            return NULL;
        }
        r->pos = n;
        return n;
    }
    return NULL;
}

/* 13aec: validate an included BWD (revision + static data table) */
int bwd_include(uint8_t *ref)
{
    BwdReader r;
    int ok = 0;
    if (!bwd_open(ref, &r)) {
        fatal_flag();
    } else {
        uint8_t *c = bwd_next(&r);
        if (c == NULL) {
            W_PRINTF("Error - BWD file is missing the revision chunk.\n");
        } else {
            int rv = check_rev(c);
            c = bwd_next(&r);
            if (c == NULL)
                W_PRINTF("Error - BWD file is missing static data table chunk.\n");
            else if (H32(c) != tag1(0))
                W_PRINTF("Error - BWD file is missing static data table chunk.\n");
            else
                ok = rv;
        }
        free(r.alloc);
    }
    if (ok == 0) {
        char nm[13];
        memcpy(nm, ref + 2, 12); nm[12] = 0;
        W_PRINTF("Included BWD file is %s (Project file ID is %d).\n", nm, (int)(int16_t)H16(ref));
    }
    return ok;
}

/* 19554 */
int bwd_include_name(char *name)
{
    uint8_t ref[14];
    char *dot;
    memset(ref, 0, sizeof ref);
    w_strncpy((char *)ref + 2, name, 12);
    if ((dot = strchr((char *)ref + 2, '.')) != NULL) *dot = 0;
    HW16(ref, (uint32_t)symbol(TBL_BWD, (char *)ref + 2));
    return bwd_include(ref);
}

/* 13da4: resolve a file name through a project symbol table.
   ref layout: s16 id, char name[9] */
int file_ref(char *name, int table, uint8_t *ref)
{
    char *dot;
    char *n = (char *)ref + 2;
    if (ref == NULL)
        return 0;
    HW16(ref, 0xffff);
    w_strncpy(n, name, 8);
    ref[10] = 0;
    if ((dot = strchr(n, '.')) != NULL) *dot = 0;
    if (n[0] == '^') {
        ref[3] = 0;
    } else {
        int id = symbol(table, n);
        HW16(ref, (uint32_t)id);
        if ((int16_t)id == -1) {
            HW16(ref, 0xffff);
            if (RS32(G_WARNLEVEL) > 1)
                W_PRINTF("Warning - File \"%s\" project symbol not found in Table: %s\n",
                         n, lookup_name(T_TABLENAMES, table) ? lookup_name(T_TABLENAMES, table) : "(null)");
        } else if (table == TBL_BWD) {
            return bwd_include(ref);
        }
    }
    return 1;
}

/* 13e7c: chunk = tag, size, s16 id, name */
int emit_file_chunk(uint32_t tag, int table, char *name)
{
    uint8_t ref[12];
    int r;
    uint32_t len, size;
    uint8_t *p;
    memset(ref, 0, sizeof ref);
    r = file_ref(name, table, ref);
    len = (uint32_t)strlen((char *)ref + 2);
    size = (len + 0x0e) & ~3u;
    p = cur();
    HW32(p, tag);
    HW32(p + 4, size);
    HW16(p + 8, H16(ref));
    strcpy((char *)p + 10, (char *)ref + 2);
    advance((int32_t)size);
    chunk_max((int32_t)size);
    return r;
}

/* 14168: INCL style chunk */
int emit_incl(uint32_t tag, int table, int extra, char *name, int scen, int ondisk)
{
    char nm[13];
    char *dot;
    int id = 0, emit = 1;
    uint32_t size;
    uint8_t *p;
    w_strncpy(nm, name, 12);
    nm[12] = 0;
    if ((dot = strchr(nm, '.')) != NULL) *dot = 0;
    if (nm[0] == '^') {
        nm[1] = 0;
        id = -1;
        if (scen == 0 && warn_on(0))
            W_PRINTF("Warning - Indirect include found without a pre-defined scenario table\n");
    } else {
        id = symbol(table, nm);
        if (id == -1 && ondisk) {
            id = -2;
        } else {
            id = symbol(table, nm);
            if (id == -1 && !ondisk)
                emit = 0;
        }
    }
    if (emit) {
        size = ((uint32_t)extra + (uint32_t)strlen(nm) + 1 + 3) & ~3u;
        p = cur();
        HW32(p, tag);
        HW32(p + 4, size);
        HW16(p + 8, (uint32_t)id);
        strcpy((char *)p + 10, nm);
        advance((int32_t)size);
        chunk_max((int32_t)size);
    }
    return id;
}
