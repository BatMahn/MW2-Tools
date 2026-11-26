/*
 * crt.h - small re-implementations of the Watcom C runtime routines that
 * WASM relies on, with the exact DOS semantics (ASCII-only ctype, DOS text
 * mode line reading, case-insensitive compares, etc.).
 */
#ifndef WASM_CRT_H
#define WASM_CRT_H

#include <stdio.h>
#include <stdint.h>

/* Watcom ctype table (ASCII only) */
int  w_isspace(int c);
int  w_isdigit(int c);
int  w_isalpha(int c);
int  w_tolower(int c);

int  w_stricmp(const char *a, const char *b);                 /* 1d477 */
int  w_strnicmp(const char *a, const char *b, int n);         /* 1da62 */
int  w_strncmp(const char *a, const char *b, int n);          /* 1db4c */
char *w_strncpy(char *d, const char *s, int n);               /* 1c87a */
char *w_strncat(char *d, const char *s, int n);               /* 1e77f */
int  w_atoi(const char *s);                                   /* 1de52 */
long w_strtol10(const char *s);                               /* 1ddd5 */
long w_strtol(const char *s, char **end, int base);           /* 1ddd5 */
char *w_itoa(int v, char *buf, int radix);                    /* 1c922 */
char *w_strtok(char *s, const char *delim);                   /* 1e6dc */
char *w_strchr(const char *s, int c);

/* DOS text-mode file ("rt") */
typedef struct WFILE {
    FILE *fp;
    int   eof;          /* Watcom _IOEOF flag (set by ^Z or end of file) */
    int   hard_eof;     /* physical end of file reached                  */
} WFILE;

WFILE *w_fopen_text(const char *name);
void   w_fclose(WFILE *f);
char  *w_fgets(char *buf, int n, WFILE *f);                   /* 1e259 */
int    w_getc(WFILE *f);                                      /* text mode fgetc */

/* look up a file case-insensitively (DOS file names are not case
   sensitive, modern file systems are) */
FILE *w_fopen_ci(const char *name, const char *mode);
int   w_exists_ci(const char *name);

/* Watcom __CHP: convert to integer, truncating toward zero */
int32_t w_chop(long double v);
/* fistp in the default FPU mode: round to nearest even */
int32_t w_round(long double v);

#endif
