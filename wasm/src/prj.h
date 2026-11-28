#ifndef WASM_PRJ_H
#define WASM_PRJ_H
#include <stdint.h>

int      prj_open(const char *path);
void     prj_close(void);
int      prj_res_size(const char *type4, int id);
uint32_t prj_load(const char *type4, int id);
int      prj_symbol(int table, const char *name);
char    *prj_symbol_name(int table, int id, char *out);
int      prj_table(int kind);          /* TABL number of a symbol table */
const char *prj_table_note(void);     /* "" or the non-Mercenaries numbering */

#endif
