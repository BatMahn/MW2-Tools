/*
 * mem.c - virtual 32-bit address space used by the WASM rewrite.
 * See mem.h for the rationale.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mem.h"

extern const uint8_t DSEG_INIT[];
extern const uint32_t DSEG_INIT_LEN;

uint8_t g_ds[DS_SIZE];
uint8_t *g_heap;
static uint32_t heap_top;

void mem_init(void)
{
    memset(g_ds, 0, sizeof g_ds);
    memcpy(g_ds, DSEG_INIT, DSEG_INIT_LEN);
    g_heap = (uint8_t *)calloc(1, HEAP_SIZE);
    if (!g_heap) {
        fprintf(stderr, "wasm: out of memory\n");
        exit(255);
    }
    heap_top = 16;               /* never hand out VA HEAP_BASE+0 */
}

uint8_t *M(uint32_t va)
{
    if (va >= DS_BASE && va < DS_BASE + DS_SIZE)
        return g_ds + (va - DS_BASE);
    if (va >= HEAP_BASE && va < HEAP_BASE + HEAP_SIZE)
        return g_heap + (va - HEAP_BASE);
    fprintf(stderr, "wasm: internal error - bad address 0x%08x\n", (unsigned)va);
    exit(255);
}

uint32_t VA(const void *host)
{
    const uint8_t *p = (const uint8_t *)host;
    if (p >= g_ds && p < g_ds + DS_SIZE)
        return DS_BASE + (uint32_t)(p - g_ds);
    if (p >= g_heap && p < g_heap + HEAP_SIZE)
        return HEAP_BASE + (uint32_t)(p - g_heap);
    fprintf(stderr, "wasm: internal error - host pointer not mapped\n");
    exit(255);
}

uint32_t vmalloc(uint32_t size)
{
    uint32_t va;
    size = (size + 15u) & ~15u;
    if (size == 0)
        size = 16;
    if (heap_top + size > HEAP_SIZE)
        return 0;
    va = HEAP_BASE + heap_top;
    heap_top += size;
    /* the original Watcom malloc does not clear memory; we hand out zeroed
       memory which gives deterministic results */
    return va;
}

void vfree(uint32_t va)
{
    (void)va;
}
