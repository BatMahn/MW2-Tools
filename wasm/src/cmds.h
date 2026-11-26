#ifndef WASM_CMDS_H
#define WASM_CMDS_H
#include "wasm.h"

/* world / scenario commands (cmds.c) */
uint32_t cmd_animfile(char *line);              /* 100d4 */
uint32_t cmd_task(char *line);                  /* 10294 */
void     cmd_block(char *line);                 /* 1255c */
uint32_t cmd_elseblock(void);                   /* 12620 */
uint32_t cmd_endblock(void);                    /* 126f4 */
void     cmd_gamething(char *line);             /* 12774 */
uint32_t cmd_include(char *line);               /* 13f14 */
void     cmd_3dbitmap_prj(char *line);          /* 142b8 */
void     cmd_palette_grp(char *line);           /* 143a8 */
void     cmd_window(char *line);                /* 14530 */
void     cmd_start(char *line);                 /* 1463c */
void     cmd_position(char *line);              /* 146f4 */
void     cmd_navpoint(char *line);              /* 147d8 */
void     cmd_navobject(char *line);             /* 14904 */
void     cmd_lightobj(char *line);              /* 14a04 */
void     cmd_xplode(char *line);                /* 14ad4 */
void     cmd_booyowthing(char *line);           /* 14bf4 */
void     cmd_objloc(char *line);                /* 14cdc */
void     cmd_collision(char *line);             /* 14df0 */
void     cmd_map(char *line, int table, int which); /* 14ed0 */
uint32_t cmd_scenario_table(WFILE *in);         /* 150dc */
uint32_t cmd_gp_chassis_table(WFILE *in);       /* 152b4 */
void     cmd_gamepiece(char *line);             /* 154d0 */
uint32_t cmd_gp_spec(char *line);               /* 15768 */
void     cmd_view(char *line);                  /* 15c90 */
uint32_t cmd_affiliation(char *line);           /* 15d1c */
uint32_t cmd_orders(WFILE *in);                 /* 15d94 */
void     cmd_camo(char *line);                  /* 16cf4 */
void     cmd_frame_prj(char *line);             /* 18db0 */
void     cmd_anim_2d(char *line);               /* 18f84 */
void     cmd_object(char *line);                /* 190ac */
void     cmd_pof(int which, char *line);        /* 195b8 */
uint32_t cmd_alliance(WFILE *in);               /* 19924 */
uint32_t cmd_star(WFILE *in);                   /* 19a20 */
void     cmd_mission(char *line, WFILE *in);    /* 19f5c */
void     cmd_path(char *line, WFILE *in);       /* 1a610 */
void     cmd_formation(char *line, WFILE *in);  /* 1a7a0 */
uint32_t cmd_planet_desc(char *line, WFILE *in);/* 1a90c */
uint32_t cmd_sdesc(char *line);                 /* 1aa10 */

/* Mercenaries campaign data (campaign.c) */
void     cmd_campaign(WFILE *in);               /* 16d54 */
void     cmd_pilot(WFILE *in);                  /* 17754 */
void     cmd_tech(WFILE *in);                   /* 17bb0 */
void     cmd_light(WFILE *in);                  /* 17fa0 */
void     cmd_weather(WFILE *in);                /* 18140 */

#endif
