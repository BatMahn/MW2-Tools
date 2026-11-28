/*
 * prj.c - read access to the MechWarrior 2 project file (MW2.PRJ).
 *
 * Layout (all little endian):
 *   0x00  "PROJ"
 *   0x0c  directory block, length = dword at 0x10 plus 8:
 *         +0x0c  u16    number of resource types
 *         +0x0e  type entries, 0x18 bytes each:
 *                +0x00 char[4] type name ("BWD\0", "TABL", ...)
 *                +0x04 u32     file offset of the type's index table
 *                +0x08 u32     size of the index table
 *                +0x14 u16     size of the per-resource header to skip
 *   index table: +0x16 + id*8 -> u32 file offset, u32 size (incl. header)
 *
 * TABL resources are the symbol tables that map 8 character names to
 * resource ids.  Entries are 12 bytes, starting at offset 12; the entry
 * count is the u16 at offset 8; names are stored negated (byte = -c).
 *
 * Corresponds to the original functions 119a0, 11c84, 11d18, 11e20,
 * 11ed4, 1206c, 11274, 114a0, 116ff.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mem.h"
#include "crt.h"
#include "prj.h"

typedef struct {
    char     name[4];
    uint32_t tbl_off;
    uint32_t tbl_size;
    uint16_t hdr;
    uint8_t *tbl;          /* loaded index table */
} PrjType;

typedef struct CacheEnt {
    uint32_t type4;
    int      id;
    uint32_t va;
    struct CacheEnt *next;
} CacheEnt;

static FILE    *g_prj;
static int      g_ntypes;
static PrjType *g_types;
static CacheEnt *g_cache;

int prj_open(const char *path)
{
    uint8_t hdr[12];
    uint8_t lenbuf[4];
    uint32_t dlen;
    uint8_t *dir;
    int i;

    g_prj = w_fopen_ci(path, "rb");
    if (!g_prj)
        return -1;
    if (fread(hdr, 1, 12, g_prj) != 12 || w_strnicmp((char *)hdr, "PROJ", 4) != 0)
        goto fail;
    if (fseek(g_prj, 0x10, SEEK_SET) || fread(lenbuf, 1, 4, g_prj) != 4)
        goto fail;
    dlen = H32(lenbuf) + 8;
    dir = (uint8_t *)malloc(dlen);
    if (!dir || fseek(g_prj, 0x0c, SEEK_SET) || fread(dir, 1, dlen, g_prj) != dlen)
        goto fail;
    g_ntypes = H16(dir + 0x0c);
    g_types = (PrjType *)calloc((size_t)g_ntypes + 1, sizeof *g_types);
    for (i = 0; i < g_ntypes; i++) {
        uint8_t *e = dir + 0x0e + i * 0x18;
        memcpy(g_types[i].name, e, 4);
        g_types[i].tbl_off = H32(e + 4);
        g_types[i].tbl_size = H32(e + 8);
        g_types[i].hdr = H16(e + 0x14);
        if (g_types[i].tbl_off) {
            g_types[i].tbl = (uint8_t *)calloc(1, g_types[i].tbl_size + 16);
            if (fseek(g_prj, (long)g_types[i].tbl_off, SEEK_SET) ||
                fread(g_types[i].tbl, 1, g_types[i].tbl_size, g_prj) != g_types[i].tbl_size)
                goto fail;
        }
    }
    free(dir);
    return 0;
fail:
    if (g_prj) fclose(g_prj);
    g_prj = NULL;
    return -1;
}

void prj_close(void)
{
    if (g_prj) fclose(g_prj);
    g_prj = NULL;
}

static int find_type(const char *type4)
{
    int i;
    for (i = 0; i < g_ntypes; i++)
        if (w_strncmp(g_types[i].name, type4, 4) == 0)
            return i;
    return -1;
}

static int entry(int t, int id, uint32_t *off, uint32_t *size)
{
    PrjType *pt = &g_types[t];
    uint32_t pos = 0x16u + (uint32_t)id * 8u;
    if (!pt->tbl || id < 0 || pos + 8 > pt->tbl_size)
        return 0;
    *off = H32(pt->tbl + pos);
    *size = H32(pt->tbl + pos + 4);
    return 1;
}

/* 11ed4 / 11e20 : size of a resource, -1 if the type is unknown */
int prj_res_size(const char *type4, int id)
{
    int t;
    uint32_t off, size;
    if ((id & 0xffff) == 0 || !g_prj)
        return -1;
    t = find_type(type4);
    if (t < 0)
        return -1;
    if (!entry(t, id & 0xffff, &off, &size))
        return 0;
    if ((int32_t)(size - g_types[t].hdr) > 0)
        return (int32_t)(size - g_types[t].hdr);
    return 0;
}

/* 11274 : load (and cache) a resource, returns its virtual address or 0 */
uint32_t prj_load(const char *type4, int id)
{
    CacheEnt *c;
    uint32_t t4 = (uint32_t)(uint8_t)type4[0] | ((uint32_t)(uint8_t)type4[1] << 8) |
                  ((uint32_t)(uint8_t)type4[2] << 16) | ((uint32_t)(uint8_t)type4[3] << 24);
    int t, sz;
    uint32_t off, size, va;

    if (id < 0 || !g_prj)
        return 0;
    for (c = g_cache; c; c = c->next)
        if (c->type4 == t4 && c->id == (id & 0xffff))
            return c->va;
    sz = prj_res_size(type4, id);
    if (sz < 1)
        return 0;
    t = find_type(type4);
    if (t < 0 || !entry(t, id & 0xffff, &off, &size))
        return 0;
    va = vmalloc((uint32_t)sz + 0x14);
    if (!va)
        return 0;
    if (fseek(g_prj, (long)(off + g_types[t].hdr), SEEK_SET) ||
        fread(M(va), 1, (size_t)(size - g_types[t].hdr), g_prj) != (size_t)(size - g_types[t].hdr))
        return 0;
    c = (CacheEnt *)calloc(1, sizeof *c);
    c->type4 = t4;
    c->id = id & 0xffff;
    c->va = va;
    c->next = g_cache;
    g_cache = c;
    return va;
}

/* ------------------------------------------------------------------ *
 * Symbol table numbers.                                               *
 *                                                                     *
 * The Mercenaries WASM has the table numbers built in (BWD = 1, GEO = 2, *
 * ...).  Other MW2-engine projects (the original MechWarrior 2 PRJ)    *
 * number their tables differently.  Not part of the original program:  *
 * the port works the numbering out from the project itself - BWD files *
 * name the files they reference next to their resource numbers, and   *
 * the table that agrees with those pairs is the right one.  For the    *
 * Mercenaries MW2.PRJ the result is the built-in numbering.            *
 * ------------------------------------------------------------------ */

#define NKIND 16
static int  g_tabmap[NKIND];
static int  g_tabmap_state;           /* 0 = not yet, 1 = busy, 2 = done */
static char g_tabmap_note[256];

typedef struct { uint32_t h; int16_t id; int16_t table; } SymEnt;
static SymEnt *g_sym;
static uint32_t g_symcap;

static uint32_t name_hash(const char *s, int table)
{
    uint32_t h = 2166136261u ^ (uint32_t)table;
    for (; *s; s++) {
        int c = (unsigned char)*s;
        if (c >= 'a' && c <= 'z') c -= 32;
        h = (h ^ (uint32_t)c) * 16777619u;
    }
    return h ? h : 1;
}

/* raw read of a resource, not cached (malloc'ed, caller frees) */
static uint8_t *raw_load(int t, int id, uint32_t *len)
{
    uint32_t off, size;
    uint8_t *b;
    if (!entry(t, id, &off, &size) || size <= g_types[t].hdr)
        return NULL;
    size -= g_types[t].hdr;
    b = (uint8_t *)malloc(size + 16);
    if (!b)
        return NULL;
    if (fseek(g_prj, (long)(off + g_types[t].hdr), SEEK_SET) || fread(b, 1, size, g_prj) != size) {
        free(b);
        return NULL;
    }
    *len = size;
    return b;
}

static int ntabl;

/* first id of <name> in TABL <table> (hash look-up), -1 if none */
static int sym_find(int table, const char *name)
{
    uint32_t h = name_hash(name, table), i;
    if (!g_sym)
        return -1;
    for (i = h & (g_symcap - 1); g_sym[i].h; i = (i + 1) & (g_symcap - 1))
        if (g_sym[i].h == h && g_sym[i].table == table)
            return g_sym[i].id;
    return -1;
}

static void build_hash(void)
{
    int t = find_type("TABL"), k, i, j;
    uint32_t total = 0;
    if (t < 0)
        return;
    ntabl = (int)((g_types[t].tbl_size - 0x16) / 8);
    if (ntabl > 64) ntabl = 64;
    for (k = 0; k < ntabl; k++) {
        uint32_t len;
        uint8_t *b = raw_load(t, k, &len);
        if (b && len >= 12 && !memcmp(b, "TABL", 4))
            total += (uint32_t)(int16_t)H16(b + 8) > 0 ? H16(b + 8) : 0;
        free(b);
    }
    for (g_symcap = 1024; g_symcap < total * 2 + 16; g_symcap <<= 1)
        ;
    g_sym = (SymEnt *)calloc(g_symcap, sizeof *g_sym);
    if (!g_sym)
        return;
    for (k = 0; k < ntabl; k++) {
        uint32_t len;
        uint8_t *b = raw_load(t, k, &len);
        int count;
        if (!b || len < 12 || memcmp(b, "TABL", 4)) {
            free(b);
            continue;
        }
        count = (int16_t)H16(b + 8);
        for (i = 0; i < count && 12 + (uint32_t)i * 12 + 12 <= len; i++) {
            char nm[12];
            uint32_t h, x;
            for (j = 0; j < 10; j++)
                nm[j] = (char)(-(int8_t)b[12 + i * 12 + j]);
            nm[10] = 0;
            h = name_hash(nm, k);
            for (x = h & (g_symcap - 1); g_sym[x].h; x = (x + 1) & (g_symcap - 1))
                if (g_sym[x].h == h && g_sym[x].table == k)
                    break;
            if (!g_sym[x].h) {           /* keep the first entry of a name */
                g_sym[x].h = h;
                g_sym[x].table = (int16_t)k;
                g_sym[x].id = (int16_t)H16(b + 12 + i * 12 + 10);
            }
        }
        free(b);
    }
}

static int g_ev[NKIND][64], g_evn[NKIND];

static void evidence(int kind, const uint8_t *idp, const uint8_t *name, int maxlen)
{
    char nm[16];
    int id = (int16_t)H16(idp), i, k;
    if (id < 0)
        return;
    for (i = 0; i < maxlen && i < 15 && name[i]; i++)
        nm[i] = (char)name[i];
    nm[i] = 0;
    if (!nm[0] || nm[0] == '^' || g_evn[kind] >= 400)    /* plenty */
        return;
    g_evn[kind]++;
    for (k = 0; k < ntabl; k++)
        if (sym_find(k, nm) == id)
            g_ev[kind][k]++;
}

static void detect_tables(void)
{
    static const char *kname[NKIND] = { "", "BWD", "GEO", "ANIM", "PAL", "CPT", "HUD", "MGD",
                                        "MEK", "MAP", "SND", "LUM", "SHP", "PIC", "XYC", "MUS" };
    int t = find_type("BWD"), k, n, id, used[64], moved[NKIND];
    char *np = g_tabmap_note;
    for (k = 0; k < NKIND; k++)
        g_tabmap[k] = k;
    if (t < 0)
        return;
    build_hash();
    if (!g_sym)
        return;
    n = (int)((g_types[t].tbl_size - 0x16) / 8);
    for (id = 0; id < n; id++) {
        uint32_t len, p;
        uint8_t *b = raw_load(t, id, &len);
        if (!b)
            continue;
        if (len >= 12 && !memcmp(b, "BWD", 4)) {
            for (p = 12; p + 8 <= len; ) {
                uint32_t sz = H32(b + p + 4);
                const uint8_t *c = b + p;
                if (sz < 8 || p + sz > len)
                    break;
                if (!memcmp(c, "INCL", 4) || !memcmp(c, "PITF", 4) || !memcmp(c, "VPTF", 4))
                    evidence(1, c + 8, c + 10, (int)sz - 10);
                else if (!memcmp(c, "ANIM", 4)) evidence(3, c + 8, c + 10, (int)sz - 10);
                else if (!memcmp(c, "CPTF", 4)) evidence(5, c + 8, c + 10, (int)sz - 10);
                else if (!memcmp(c, "HUDF", 4)) evidence(6, c + 8, c + 10, (int)sz - 10);
                else if (!memcmp(c, "MGDF", 4)) evidence(7, c + 8, c + 10, (int)sz - 10);
                else if (!memcmp(c, "BMPJ", 4) && sz > 12) evidence(9, c + 8, c + 10, (int)sz - 10);
                else if (!memcmp(c, "ASND", 4)) evidence(10, c + 8, c + 10, 9);
                else if (!memcmp(c, "LTBL", 4)) evidence(11, c + 8, c + 10, 9);
                else if (!memcmp(c, "MUSI", 4)) evidence(15, c + 8, c + 10, 9);
                else if (!memcmp(c, "GPS", 4) && sz >= 0x40) {
                    evidence(1, c + 10, c + 0x24, 9);
                    evidence(8, c + 8, c + 0x2d, 9);
                }
                p += sz;
            }
        }
        free(b);
    }
    /* move a kind only on clear evidence */
    memset(moved, 0, sizeof moved);
    for (k = 1; k < NKIND; k++) {
        int best = -1, bt;
        if (g_evn[k] < 3)
            continue;
        for (bt = 0; bt < ntabl; bt++)
            if (best < 0 || g_ev[k][bt] > g_ev[k][best])
                best = bt;
        if (best >= 0 && best != k && g_ev[k][best] * 10 >= g_evn[k] * 8 &&
            (k >= ntabl || g_ev[k][k] * 2 < g_evn[k])) {
            g_tabmap[k] = best;
            moved[k] = 1;
        }
    }
    /* kinds without evidence whose table was taken get a table left free
       by a kind that moved */
    memset(used, 0, sizeof used);
    for (k = 1; k < NKIND; k++)
        if (g_tabmap[k] < 64)
            used[g_tabmap[k]]++;
    for (k = 1; k < NKIND; k++) {
        int j;
        if (moved[k] || g_tabmap[k] >= 64 || used[g_tabmap[k]] < 2)
            continue;
        for (j = 1; j < NKIND; j++)
            if (moved[j] && j < 64 && !used[j]) {
                used[g_tabmap[k]]--;
                g_tabmap[k] = j;
                used[j]++;
                break;
            }
    }
    for (k = 1; k < NKIND; k++)
        if (g_tabmap[k] != k)
            np += snprintf(np, sizeof g_tabmap_note - (size_t)(np - g_tabmap_note), "%s%s=%d",
                           np == g_tabmap_note ? "" : " ", kname[k], g_tabmap[k]);
}

/* TABL resource holding the names of table <kind> (1 = BWD, 2 = GEO, ...) */
int prj_table(int kind)
{
    if (kind < 0 || kind >= NKIND)
        return kind;
    if (g_tabmap_state == 0) {
        g_tabmap_state = 1;
        detect_tables();
        g_tabmap_state = 2;
    }
    if (g_tabmap_state == 1)
        return kind;
    return g_tabmap[kind];
}

/* "" for the Mercenaries numbering, otherwise e.g. "BWD=2 GEO=1" */
const char *prj_table_note(void)
{
    prj_table(1);
    return g_tabmap_note;
}

/* 114a0 / 11654 : look a name up in symbol table <table> */
int prj_symbol(int table, const char *name)
{
    uint32_t va = prj_load("TABL", prj_table(table));
    uint8_t key[12];
    int i, j, count;
    uint8_t *p;
    if (!va)
        return -1;
    p = M(va);
    count = (int)(int16_t)H16(p + 8);
    memset(key, 0, sizeof key);
    for (i = 0; ; i++) {
        uint8_t *e = p + 12 + i * 12;
        if (i >= count)
            break;
        for (j = 0; j < 10; j++)
            key[j] = (uint8_t)(-(int8_t)e[j]);
        if (w_stricmp((char *)key, name) == 0)
            return (int)(int16_t)H16(e + 10);
    }
    /* the original compares one entry past the end as well; that memory is
       the next heap block, which never holds a matching name */
    return -1;
}

/* 116ff : reverse look-up, copies the 8 character name of <id> */
char *prj_symbol_name(int table, int id, char *out)
{
    uint32_t va;
    uint8_t *p;
    int i, j, count;
    if (!out)
        return NULL;
    va = prj_load("TABL", prj_table(table));
    if (!va)
        return NULL;
    p = M(va);
    count = (int)(int16_t)H16(p + 8);
    for (i = 0; i < count; i++) {
        uint8_t *e = p + 12 + i * 12;
        if ((int)(int16_t)H16(e + 10) == id) {
            for (j = 0; j < 9; j++)
                out[j] = (char)(-(int8_t)e[j]);
            out[8] = 0;
            return out;
        }
    }
    return NULL;
}
