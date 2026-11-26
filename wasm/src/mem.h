/*
 * mem.h - memory model for the WASM rewrite.
 *
 * The original WASM.EXE (MechWarrior 2: Mercenaries "World Assembler",
 * Watcom C/386, 1995/96) keeps nearly all of its state in fixed global
 * structures that are copied verbatim into the output BWD file (the PLNT,
 * PALG, TERR, CLIM, LITE, VWSP and INIT chunks), and it builds the variable
 * part of the BWD in a 64000 byte chunk buffer.  To reproduce its output
 * byte-for-byte on any host (32/64-bit, little/big endian) we keep a mirror
 * of the original 32-bit data segment and address it with the original
 * virtual addresses.  Heap blocks get virtual addresses too, so that pointers
 * stored inside the mirrored structures stay 32-bit exactly as in the
 * original program.
 *
 *   0x00030000 - 0x0003ABFF   data segment (initialised + BSS)
 *   0x01000000 - ...          heap (bump allocator)
 */
#ifndef WASM_MEM_H
#define WASM_MEM_H

#include <stdint.h>
#include <stddef.h>

/* The port assumes a little-endian host (x86, x86-64, ARM64 - i.e. every
   current Windows, macOS and Linux machine); values parsed by sscanf are
   stored straight into the little-endian memory image. */
#if defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#error "big-endian hosts are not supported"
#endif

#define DS_BASE   0x00030000u
#define DS_SIZE   0x0000AC00u
#define HEAP_BASE 0x01000000u
#define HEAP_SIZE 0x04000000u   /* 64 MB of virtual heap is plenty */

extern uint8_t g_ds[DS_SIZE];
extern uint8_t *g_heap;

uint8_t *M(uint32_t va);            /* translate a virtual address        */
uint32_t VA(const void *host);      /* translate a host pointer back      */
uint32_t vmalloc(uint32_t size);    /* malloc() returning a virtual addr  */
void     vfree(uint32_t va);        /* free() (no-op, bump allocator)     */
void     mem_init(void);

/* little-endian accessors on virtual addresses */
static inline uint32_t R32(uint32_t a) { uint8_t *p = M(a); return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline uint16_t R16(uint32_t a) { uint8_t *p = M(a); return (uint16_t)(p[0] | (p[1] << 8)); }
static inline uint8_t  R8 (uint32_t a) { return *M(a); }
static inline void W32(uint32_t a, uint32_t v) { uint8_t *p = M(a); p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static inline void W16(uint32_t a, uint32_t v) { uint8_t *p = M(a); p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline void W8 (uint32_t a, uint32_t v) { *M(a) = (uint8_t)v; }
static inline int32_t  RS32(uint32_t a) { return (int32_t)R32(a); }
static inline int16_t  RS16(uint32_t a) { return (int16_t)R16(a); }

/* little-endian accessors on host buffers */
static inline uint32_t H32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline uint16_t H16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline void HW32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static inline void HW16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

/* string at a virtual address */
#define S(va) ((char *)M(va))

#endif
