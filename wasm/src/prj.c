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

/* 114a0 / 11654 : look a name up in symbol table <table> */
int prj_symbol(int table, const char *name)
{
    uint32_t va = prj_load("TABL", table);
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
    va = prj_load("TABL", table);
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
