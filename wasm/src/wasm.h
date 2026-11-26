/*
 * wasm.h - shared declarations for the WASM (World Assembler) rewrite.
 *
 * Global variables of the original program are kept at their original
 * virtual addresses (see mem.h); the names below document them.
 */
#ifndef WASM_WASM_H
#define WASM_WASM_H

#include <stdint.h>
#include <stdio.h>
#include "mem.h"
#include "crt.h"
#include "prj.h"

/* ---- options / status ------------------------------------------------- */
#define G_PARSE_ALL      0x34b30u   /* /a : parse included WLD files        */
#define G_WARNLEVEL      0x34b34u   /* /wX  (default 3)                     */
#define G_MAXWARN        0x34b38u   /* highest warning level seen + 1       */
#define G_MAXCHUNK       0x34b3cu   /* largest chunk written                */
#define G_FATAL          0x34b40u   /* fatal error: BWD gets deleted        */
#define G_SCENTABLE      0x34b48u   /* scenario_table has been seen         */
#define G_GPCHASSIS      0x34b54u   /* gp_chassis_table has been seen       */
#define G_MANGLE         0x34b5cu   /* 4 byte name-mangle suffix            */
#define G_MANGLECNT      0x34b60u
#define G_REPCOUNT       0x34b64u
#define G_COLLISION      0x34b80u   /* current set_collision value          */
#define G_PROJPATH       0x348acu   /* /p= or MW2PROJ directory (255 bytes) */
#define G_PROJFILE       0x34608u   /* pointer to project file name         */

/* ---- chunk buffer ------------------------------------------------------ */
#define G_CHUNKPTR       0x366a8u   /* write pointer into the chunk buffer  */
#define G_CHUNKBASE      0x366d4u   /* start of the 64000 byte chunk buffer */

/* ---- fixed chunks (written in this order after REV) -------------------- */
#define C_DTBL           0x366d8u   /* 0x1c bytes                           */
#define C_PLNT           0x365e8u   /* 0x50 bytes, size field = "set" flag  */
#define C_PALG           0x36650u   /* 0x30                                 */
#define C_TERR           0x36638u   /* 0x18                                 */
#define C_CLIM           0x366f4u   /* 0x20 (0x1e written)                  */
#define C_LITE           0x36680u   /* 0x28                                 */
#define G_VWSP_PTR       0x366d0u   /* -> 0x364e0 VWSP chunk                */
#define C_VWSP           0x364e0u
#define C_VWST           0x366acu   /* "start" - never written (dead code)  */
#define C_INIT           0x36714u   /* 0x1c (0x1a written)                  */

/* ---- chunk tag strings in the data segment ----------------------------- */
#define TAGS1            0x34748u   /* DTBLPLNTPALG...                       */
#define TAGS2            0x34820u   /* GOFFANM2STARVIEW...                   */

/* ---- object name table (1000 names, 32000 bytes of text) --------------- */
#define G_OBJTEXT        0x34b24u
#define G_OBJTEXTPTR     0x34b28u
#define G_OBJCOUNT       0x34b2cu
#define G_OBJNAMES       0x364d8u   /* -> u32[1000] name pointers           */
#define G_OBJTYPES       0x364d0u   /* -> u32[1000] type / value            */
#define G_OBJREFS        0x364d4u   /* -> u32[1000] reference flags         */

/* ---- block / gamething bookkeeping ------------------------------------- */
#define G_BLOCKDEPTH     0x349fcu
#define G_ELSECOUNT      0x34a00u
#define G_GTSTACK        0x35c90u   /* u32[0x1fc] gamething chunk pointers  */
#define G_GTTOP          0x36482u   /* u16                                  */
#define G_GTCUR          0x36480u   /* u16                                  */

/* ---- animation bookkeeping --------------------------------------------- */
#define G_ANIMCOUNT      0x34328u
#define G_ANIMCUR        0x3432cu
#define G_ANIMTASKS      0x34330u
#define G_TASKCOUNT      0x34334u
#define G_ANIMTAB        0x35710u   /* {id,size,tasks} x 60                 */

/* ---- alliances / stars ------------------------------------------------- */
#define G_ALLIANCES      0x368b0u   /* 8 x char[15]                         */
#define G_NALLIANCE      0x3692cu
#define G_STARS          0x367c0u   /* 16 x char[15]                        */
#define G_NSTARS         0x36928u
#define G_LEADERS        0x36770u   /* u32[16] leader count per star        */
#define G_HAVE_GPSPEC    0x367b0u

/* ---- name/value tables in the data segment ----------------------------- */
#define T_TASKS          0x34338u
#define T_DISPOSITION    0x349acu
#define T_LEADER         0x349c4u
#define T_AUTHORITY      0x349dcu
#define T_PRIORITY       0x34a04u
#define T_ACTIONS        0x34a3cu
#define T_COLLISION      0x34b88u
#define T_DAYTIME        0x34bd0u
#define T_OBJTYPE        0x34bf8u
#define T_FILLTYPE       0x34c78u
#define T_FLAGTYPE       0x34ca0u
#define T_POF            0x34d38u
#define T_GPCLASS        0x34d80u
#define T_TABLENAMES     0x34dc8u

/* ---- table numbers in the project file --------------------------------- */
enum {
    TBL_BWD = 1, TBL_GEO = 2, TBL_ANIM = 3, TBL_PAL = 4, TBL_CPT = 5,
    TBL_HUD = 6, TBL_MGD = 7, TBL_MEK = 8, TBL_MAP = 9, TBL_SND = 10,
    TBL_LUM = 11, TBL_SHP = 12, TBL_PIC = 13, TBL_XYC = 14, TBL_MUS = 15
};

/* ---- helpers implemented in core.c ------------------------------------- */
uint32_t tag1(int off);                          /* 4 byte tag from TAGS1  */
uint32_t tag2(int off);                          /* 4 byte tag from TAGS2  */
uint32_t tagat(uint32_t va);
int      warn(int level);                        /* 13144                  */
int      warn_on(int level);                     /* 13144 + level test     */
void     fatal_flag(void);
int      lookup(uint32_t table, const char *name);       /* 139d8          */
const char *lookup_name(uint32_t table, int value);      /* 13ab8          */
void     chunk_max(int32_t size);
uint8_t *cur(void);                              /* host ptr of write ptr  */
uint32_t curva(void);
void     advance(int32_t n);
void     emit_tag_only(uint32_t tag);            /* 8 byte chunk           */
int      symbol(int table, const char *name);    /* 11654 / 114a0          */

/* object name table */
int      obj_add(char *name, uint32_t type);     /* 12da8                  */
int      obj_find(char *name);                   /* 12ea4                  */
uint32_t obj_type(char *name);                   /* 12f04                  */
char    *obj_name(int idx, char *out);           /* 12f70                  */
uint32_t obj_refs(int idx);                      /* 12fc4                  */
int      obj_mark(int idx, uint32_t flags);      /* 12fec                  */
int      obj_count(void);
void     mangle_set(const char *s);              /* 18c9c                  */
void     mangle_apply(char *s);                  /* 18ccc                  */

int      file_ref(char *name, int table, uint8_t *ref);  /* 13da4         */
int      emit_file_chunk(uint32_t tag, int table, char *name); /* 13e7c   */
int      emit_incl(uint32_t tag, int table, int extra, char *name, int scen, int ondisk); /* 14168 */
int      bwd_include(uint8_t *ref);              /* 13aec                  */
int      bwd_include_name(char *name);           /* 19554                  */
uint32_t rev_number(void);                       /* 13034                  */

/* line helpers */
int      read_line(char *buf, int n, WFILE *f);  /* 19718                  */
int      get_word(char **pp, char *out);         /* 19770                  */
int      has_char(const char *p, const char *c); /* 197e8                  */
int      get_quoted(char **pp, char *out, const char *q); /* 19830         */
void     clean_line(char *s);                    /* 18d38                  */
int      kw(const char *line, const char *kw);   /* 18d08                  */
int      wsscanf(const char *s, const char *fmt, ...);

/* parser entry points */
uint32_t parse_file(WFILE *f);                   /* 1ab38                  */
uint32_t assemble(WFILE *in);                    /* 13870                  */
int      write_bwd(FILE *out);                   /* 10840                  */

#define W_PRINTF printf

#endif
