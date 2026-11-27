/*
 * parse.c - the WLD line dispatcher (original routine at 0x1ab38).
 *
 * Every line is read with fgets(256), cut at '#', '*' and newline, leading
 * blanks are skipped and the line is matched (case-insensitively, by prefix)
 * against the keyword list below, in this order.  The order matters because
 * matching is by prefix (e.g. "star" also matches "start", which is why
 * "start " is tested first).
 *
 * The original keeps a large stack frame whose locals are reused by the
 * inline handlers and are NOT re-initialised between lines, so a field that
 * a short line does not supply keeps the value of a previous line.  To
 * reproduce that exactly the frame is modelled as a byte array indexed with
 * the original EBP offsets.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wasm.h"
#include "cmds.h"

#define FRAME_SIZE 0x600
#define FRAME_EBP  0x4d0

typedef struct { uint8_t b[FRAME_SIZE]; } Frame;
#define L(o)    ((void *)(fr->b + FRAME_EBP + (o)))
#define LB(o)   (fr->b + FRAME_EBP + (o))
#define LI(o)   ((int32_t)H32(LB(o)))
#define LS(o)   ((char *)LB(o))
static float  ldf(Frame *fr, int o) { float v; memcpy(&v, fr->b + FRAME_EBP + o, 4); return v; }
static double ldd(Frame *fr, int o) { double v; memcpy(&v, fr->b + FRAME_EBP + o, 8); return v; }
#define LF(o)   ldf(fr, (o))
#define LD(o)   ldd(fr, (o))
#define SI(o,v) HW32(LB(o), (uint32_t)(v))

static void tag_chunk(uint32_t tagva, int32_t size)
{
    uint8_t *p = cur();
    HW32(p, R32(tagva));
    HW32(p + 4, (uint32_t)size);
    advance(size);
    chunk_max(size);
}

/* music / luma / animsound : 0x18 byte chunk = tag, size, file reference */
static void file_chunk18(Frame *fr, const char *line, int off, int table, uint32_t tagva)
{
    uint32_t c = curva();
    *LB(off) = 0;
    wsscanf(line, "%*s %12s", L(off));
    file_ref(LS(off), table, M(c + 8));
    W32(c, R32(tagva));
    W32(c + 4, 0x18);
    chunk_max(0x18);
    W32(G_CHUNKPTR, R32(G_CHUNKPTR) + 0x18);
}

/* scrounge / thing / eyeobj : 0x0c byte chunk = tag, size, object index */
static void obj_chunk12(Frame *fr, const char *line, int off, uint32_t tagva,
                        const char *what, int mark)
{
    int idx;
    uint8_t *p;
    *LB(off) = 0;
    wsscanf(line, "%*s %28s", L(off));
    mangle_apply(LS(off));
    idx = obj_find(LS(off));
    if (idx == -1) {
        if (warn_on(1))
            W_PRINTF("Warning - Reference to undefined %s object \"%s\".\n", what, LS(off));
    } else if (mark) {
        obj_mark(idx, 1);
    }
    p = cur();
    HW32(p, R32(tagva));
    HW32(p + 4, 0x0c);
    HW16(p + 8, (uint32_t)idx);
    advance(0x0c);
    chunk_max(0x0c);
}

uint32_t parse_file(WFILE *in)
{
    Frame frame, *fr = &frame;
    char *line, *p;

    memset(fr, 0, sizeof *fr);
    SI(0x76, 1);                                /* result */
    line = LS(-0x3c6);

    for (;;) {
        if (w_fgets(line, 0x100, in) == NULL)
            return (uint32_t)LI(0x76);
        clean_line(line);
        p = line;
        while (w_isspace((uint8_t)*p))
            p++;
        SI(0x72, 1);
        if (*p == 0)
            continue;

        /* ---------------- group 1 ---------------- */
        if (kw(p, "planet ")) {
            wsscanf(p, "%*s %lf %d %ld %ld %ld %ld", L(-0x1e), L(0x16), L(0x1a), L(0x1e), L(-0x2), L(-0x6));
            W32(0x365f8, (uint32_t)LI(0x1e));
            W32(0x365fc, (uint32_t)LI(0x1a));
            W32(0x365f0, (uint32_t)w_chop(LD(-0x1e) * 65536.0));
            W32(0x36600, (uint32_t)LI(-0x2));
            W32(0x36604, (uint32_t)LI(-0x6));
            W32(0x365ec, R32(0x365ec) + 3);
            W32(0x366f8, R32(0x366f8) + 1);
            W16(0x36700, (uint32_t)LI(0x16));
        } else if (kw(p, "planet2 ")) {
            wsscanf(p, "%*s %ld %ld %ld %ld %lf %ld", M(0x3660c), M(0x36610), M(0x36614), M(0x36618), L(-0x16), M(0x36620));
            W32(0x3661c, (uint32_t)w_chop(LD(-0x16) * 65536.0));
            W32(0x365ec, R32(0x365ec) + 3);
        } else if (kw(p, "planet3 ")) {
            wsscanf(p, "%*s %ld %ld %ld %ld %ld", M(0x36624), M(0x36628), M(0x3662c), M(0x36630), M(0x36634));
            W32(0x365ec, R32(0x365ec) + 3);
        } else if (kw(p, "terrain ")) {
            wsscanf(p, "%*s %ld %f %f %d %d", L(0x46), L(-0xe), L(0x4a), L(0x2), L(0x4e));
            W32(0x36644, (uint32_t)w_chop((double)LF(-0xe) * 65536.0));
            W32(0x36648, (uint32_t)w_chop((double)LF(0x4a) * 65536.0));
            W32(0x36640, (uint32_t)LI(0x46));
            W32(0x3663c, R32(0x3663c) + 5);
            W16(0x3664c, (uint32_t)LI(0x2));
            W16(0x3664e, (uint32_t)LI(0x4e));
        } else if (kw(p, "now ")) {
            wsscanf(p, "%*s %ld %d ", L(0x6a), L(-0xa));
            W32(0x36724, (uint32_t)LI(0x6a));
            W32(0x36718, R32(0x36718) + 2);
            W16(0x36728, (uint32_t)LI(-0xa));
        } else if (kw(p, "palette_grp ")) {
            cmd_palette_grp(p);
        } else if (kw(p, "palette_misc ")) {
            wsscanf(p, "%*s %12s %12s %12s %12s", L(-0xde), L(-0x8e), L(-0xce), L(-0x4e));
            W16(0x36678, (uint32_t)symbol(TBL_PAL, LS(-0xde)));
            W16(0x3667a, (uint32_t)symbol(TBL_PAL, LS(-0x8e)));
            W16(0x3667c, (uint32_t)symbol(TBL_PAL, LS(-0xce)));
            W16(0x3667e, (uint32_t)symbol(TBL_PAL, LS(-0x4e)));
            W32(0x36654, R32(0x36654) + 1);
        } else if (kw(p, "light ")) {
            wsscanf(p, "%*s %ld,%ld,%ld %d", L(0x6), L(0xa), L(0xe), L(0x12));
            W32(0x36690, (uint32_t)LI(0x6));
            W32(0x36694, (uint32_t)LI(0xa));
            W32(0x36698, (uint32_t)LI(0xe));
            W16(0x3669e, (uint32_t)LI(0x12));
            W32(0x36684, R32(0x36684) + 4);
        } else if (kw(p, "ambient ")) {
            wsscanf(p, "%*s %d", L(0x26));
            W16(0x3669c, (uint32_t)LI(0x26));
            W32(0x36684, R32(0x36684) + 1);
        } else if (kw(p, "shadedist ")) {
            wsscanf(p, "%*s %ld", L(0x22));
            W32(0x366a0, (uint32_t)LI(0x22));
            W32(0x366a4, LI(0x22) > 0 ? 1u : 0u);
            W32(0x36684, R32(0x36684) + 2);
        } else if (kw(p, "window ")) {
            cmd_window(p);
        } else if (kw(p, "path ")) {
            cmd_path(p, in);
        } else if (kw(p, "formation ")) {
            cmd_formation(p, in);
        } else if (kw(p, "view ")) {
            cmd_view(p);
        } else if (kw(p, "music ")) {
            file_chunk18(fr, p, -0x3e, TBL_MUS, 0x3483c);
        } else if (kw(p, "luma ")) {
            file_chunk18(fr, p, -0x2e, TBL_LUM, 0x34844);
        } else if (kw(p, "animsound ")) {
            file_chunk18(fr, p, -0x6e, TBL_SND, 0x34840);
        } else if (kw(p, "start ")) {
            cmd_start(p);
        } else if (kw(p, "scenario_table")) {
            W32(G_SCENTABLE, (uint32_t)cmd_scenario_table(in));
        } else if (kw(p, "mission")) {
            cmd_mission(p, in);
        } else if (kw(p, "gp_chassis_table")) {
            W32(G_GPCHASSIS, (uint32_t)cmd_gp_chassis_table(in));
        } else if (kw(p, "3dbitmap_prj ")) {
            cmd_3dbitmap_prj(p);
        } else if (kw(p, "3dbitmap_idlist ")) {
            uint8_t *c;
            SI(0x52, -1);
            SI(0x56, -1);
            wsscanf(p, "%*s %d %d", L(0x52), L(0x56));
            c = cur();
            HW32(c, R32(0x3477c));               /* BMID */
            HW32(c + 4, 0x0c);
            HW16(c + 8, (uint32_t)LI(0x52));
            HW16(c + 10, (uint32_t)LI(0x56));
            advance(0x0c);
            chunk_max(0x0c);
        } else if (kw(p, "3dbitmap_sec ")) {
            uint8_t *c;
            SI(0x2a, -1);
            SI(0x5a, 0);
            wsscanf(p, "%*s %d %f", L(0x2a), L(0x5a));
            c = cur();
            HW32(c, R32(0x34780));               /* BSEC */
            HW32(c + 4, 0x0c);
            HW16(c + 8, (uint32_t)LI(0x2a));
            SI(0x7a, w_chop((double)LF(0x5a) * 182.0));
            HW16(c + 10, (uint32_t)LI(0x7a));
            advance(0x0c);
            chunk_max(0x0c);
        } else if (kw(p, "3dbitmap_enable ")) {
            uint8_t *c;
            SI(0x2e, -1);
            SI(0x32, -1);
            wsscanf(p, "%*s %d %d", L(0x2e), L(0x32));
            c = cur();
            HW32(c, R32(0x34784));               /* BMEN */
            HW32(c + 4, 0x0c);
            HW16(c + 8, (uint32_t)LI(0x2e));
            HW16(c + 10, (uint32_t)LI(0x32));
            advance(0x0c);
            chunk_max(0x0c);
        } else if (kw(p, "frame_prj ")) {
            cmd_frame_prj(p);
        } else if (kw(p, "polyoffset ")) {
            uint8_t *c;
            wsscanf(p, "%*s %ld,%ld,%ld", L(0x36), L(0x3a), L(0x3e));
            c = cur();
            HW32(c, R32(0x34798));               /* PLGO */
            HW32(c + 4, 0x20);
            HW32(c + 8, (uint32_t)LI(0x36));
            HW32(c + 0xc, (uint32_t)LI(0x3a));
            HW32(c + 0x10, (uint32_t)LI(0x3e));
            advance(0x20);
            chunk_max(0x20);
        } else if (kw(p, "hidden_text ")) {
            uint32_t c = curva();
            char *q = p;
            W32(c, R32(0x34850));                /* HTXT */
            get_quoted(&q, LS(-0x2c6), "\"\"");
            w_strncpy(S(c + 8), LS(-0x2c6), 0xf);
            W32(c + 4, 0x18);
            chunk_max(0x18);
            W32(G_CHUNKPTR, R32(G_CHUNKPTR) + 0x18);
        } else if (kw(p, "horizon_map ")) {
            uint32_t c = curva();
            W32(c, R32(0x3478c));                /* HRZM */
            wsscanf(p, "%*s %ld,%ld", M(c + 8), M(c + 0xc));
            memset(M(c + 0x10), 0, 4);
            W32(c + 4, 0x20);
            chunk_max(0x20);
            W32(G_CHUNKPTR, R32(G_CHUNKPTR) + 0x20);
        } else if (kw(p, "ground_map ")) {
            cmd_map(p, 1, 0x14);
        } else if (kw(p, "sky_map ")) {
            cmd_map(p, 1, 0x15);
        } else if (kw(p, "block_xform ")) {
            static const double defaults[9] = { 1.0, 1.0, 1.0, 0, 0, 0, 0, 0, 0 };
            uint8_t *c;
            int k;
            memcpy(LB(-0x1c6), defaults, sizeof defaults);
            wsscanf(p, "%*s %lf,%lf,%lf %lf,%lf,%lf %lf, %lf, %lf",
                    L(-0x1c6), L(-0x1be), L(-0x1b6), L(-0x1ae), L(-0x1a6), L(-0x19e),
                    L(-0x196), L(-0x18e), L(-0x186));
            c = cur();
            HW32(c, R32(0x3479c));               /* BLKX */
            HW32(c + 4, 0x2c);
            for (k = 0; k < 9; k++) {
                double v = LD(-0x1c6 + k * 8);
                if (k >= 3 && k < 6)
                    v *= 65536.0;
                SI(0x7a, w_chop(v));
                HW32(c + 8 + k * 4, (uint32_t)LI(0x7a));
            }
            advance(0x2c);
            chunk_max(0x2c);
        } else if (kw(p, "rep")) {
            tag_chunk(0x347a0, 8);               /* REPR */
            W32(G_REPCOUNT, R32(G_REPCOUNT) + 1);
        } else {
            SI(0x72, 0);
        }
        if (LI(0x72) != 0)
            continue;

        /* ---------------- group 2 ---------------- */
        if (kw(p, "endrep")) {
            W32(G_REPCOUNT, 0);
            tag_chunk(0x347a4, 8);               /* ENDR */
        } else if (kw(p, "block ")) {
            cmd_block(p);
        } else if (kw(p, "elseblock")) {
            cmd_elseblock();
        } else if (kw(p, "endblock")) {
            cmd_endblock();
        } else if (kw(p, "object ")) {
            cmd_object(p);
        } else if (kw(p, "multiobject ")) {
            cmd_object(p);
        } else if (kw(p, "animfile ")) {
            SI(0x76, LI(0x76) & cmd_animfile(p));
        } else if (kw(p, "scrounge ")) {
            obj_chunk12(fr, p, -0x11e, 0x347bc, "scrounge", 1);
        } else if (kw(p, "thing ")) {
            obj_chunk12(fr, p, -0xfe, 0x347c0, "thing", 0);
        } else if (kw(p, "gamepiece ")) {
            cmd_gamepiece(p);
        } else if (kw(p, "cptfile ")) {
            *LB(-0xbe) = 0;
            wsscanf(p, "%*s %12s", L(-0xbe));
            emit_file_chunk(R32(0x347c8), TBL_CPT, LS(-0xbe));
        } else if (kw(p, "pitfile ")) {
            *LB(-0x9e) = 0;
            wsscanf(p, "%*s %12s", L(-0x9e));
            emit_file_chunk(R32(0x347cc), TBL_BWD, LS(-0x9e));
        } else if (kw(p, "vptfile ")) {
            *LB(-0xae) = 0;
            wsscanf(p, "%*s %12s", L(-0xae));
            emit_file_chunk(R32(0x347d0), TBL_BWD, LS(-0xae));
        } else if (kw(p, "hudfile ")) {
            *LB(-0x7e) = 0;
            wsscanf(p, "%*s %12s", L(-0x7e));
            emit_file_chunk(R32(0x347d4), TBL_HUD, LS(-0x7e));
        } else if (kw(p, "mgdfile ")) {
            *LB(-0x5e) = 0;
            wsscanf(p, "%*s %12s", L(-0x5e));
            emit_file_chunk(R32(0x347d8), TBL_MGD, LS(-0x5e));
        } else if (kw(p, "eyeobj ")) {
            obj_chunk12(fr, p, -0x13e, 0x347dc, "Eye", 0);
        } else if (kw(p, "hdpof ")) {
            cmd_pof(1, p);
        } else if (kw(p, "ctpof ")) {
            cmd_pof(3, p);
        } else if (kw(p, "rtpof ")) {
            cmd_pof(2, p);
        } else if (kw(p, "ltpof ")) {
            cmd_pof(4, p);
        } else if (kw(p, "rapof ")) {
            cmd_pof(5, p);
        } else if (kw(p, "lapof ")) {
            cmd_pof(6, p);
        } else if (kw(p, "rjpof ")) {
            cmd_pof(7, p);
        } else if (kw(p, "ljpof ")) {
            cmd_pof(8, p);
        } else if (kw(p, "gamething ")) {
            cmd_gamething(p);
        } else if (kw(p, "objloc ")) {
            cmd_objloc(p);
        } else if (kw(p, "booyowthing ")) {
            cmd_booyowthing(p);
        } else if (kw(p, "xplode ")) {
            cmd_xplode(p);
        } else if (kw(p, "navpoint ")) {
            cmd_navpoint(p);
        } else if (kw(p, "navobject ")) {
            cmd_navobject(p);
        } else if (kw(p, "lightobj ")) {
            cmd_lightobj(p);
        } else if (kw(p, "task ")) {
            SI(0x76, LI(0x76) & cmd_task(p));
        } else if (kw(p, "collision ")) {
            cmd_collision(p);
        } else if (kw(p, "set_collision ")) {
            int v;
            *LB(-0x17e) = 0;
            wsscanf(p, "%*s %31s", L(-0x17e));
            v = lookup(T_COLLISION, LS(-0x17e));
            if (v == -1 && w_strnicmp(LS(-0x17e), "-1", 3) == 0) {
                /* native port extension: "set_collision -1" restores the
                   start-up value (-1), which the shipped data uses but the
                   DOS WASM can only produce before the first set_collision */
                W32(G_COLLISION, 0xffffffffu);
            } else if (v == -1) {
                if (warn_on(1))
                    W_PRINTF("Warning - Reference to undefined collision function \"%s\".\n", LS(-0x17e));
            } else {
                W32(G_COLLISION, (uint32_t)v);
            }
        } else if (kw(p, "position ")) {
            cmd_position(p);
        } else if (kw(p, "rotate ")) {
            int idx;
            uint8_t *c;
            double k = 65536.0;
            *LB(-0x15e) = 0;
            wsscanf(p, "%*s %28s %f,%f,%f", L(-0x15e), L(0x5e), L(0x62), L(0x66));
            mangle_apply(LS(-0x15e));
            idx = obj_find(LS(-0x15e));
            if (idx == -1 && warn_on(1))
                W_PRINTF("Warning - Reference to undefined rotation object \"%s\".\n", LS(-0x15e));
            c = cur();
            HW32(c, R32(0x34804));               /* ROT */
            HW32(c + 4, 0x18);
            HW16(c + 8, (uint32_t)idx);
            SI(0x7a, w_chop((double)LF(0x5e) * k));
            HW32(c + 0xa, (uint32_t)LI(0x7a));
            SI(0x7a, w_chop((double)LF(0x62) * k));
            HW32(c + 0xe, (uint32_t)LI(0x7a));
            SI(0x7a, w_chop((double)LF(0x66) * k));
            HW32(c + 0x12, (uint32_t)LI(0x7a));
            advance(0x18);
            chunk_max(0x18);
        } else if (kw(p, "include ")) {
            SI(0x76, LI(0x76) & cmd_include(p));
        } else if (kw(p, "alliance")) {
            SI(0x76, LI(0x76) & cmd_alliance(in));
        } else if (kw(p, "star")) {
            SI(0x76, LI(0x76) & cmd_star(in));
        } else if (kw(p, "gp_spec ")) {
            SI(0x76, LI(0x76) & cmd_gp_spec(p));
        } else if (kw(p, "affiliation ")) {
            SI(0x76, LI(0x76) & cmd_affiliation(p));
        } else if (kw(p, "orders_begin")) {
            SI(0x76, LI(0x76) & cmd_orders(in));
        } else if (kw(p, "planet_desc_begin")) {
            SI(0x76, LI(0x76) & cmd_planet_desc(p, in));
        } else if (kw(p, "sdesc ")) {
            SI(0x76, LI(0x76) & cmd_sdesc(p));
        } else if (kw(p, "supscreen ")) {
            uint8_t *c;
            wsscanf(p, "%*s %s", L(-0x4c6));
            w_strncpy((char *)cur() + 8, LS(-0x4c6), 0x10);
            c = cur();
            c[0x17] = 0;
            HW32(c, R32(0x3485c));               /* SUPS */
            HW32(c + 4, 0x18);
            advance(0x18);
            chunk_max(0x18);
        } else if (kw(p, "mangle_off")) {
            mangle_set(NULL);
            tag_chunk(0x34814, 8);               /* MOFF */
        } else if (kw(p, "mangle_on")) {
            uint32_t n = R32(G_MANGLECNT);
            if (n <= 999) {
                w_itoa((int)n, LS(0x6e), 10);
                mangle_set(LS(0x6e));
                W32(G_MANGLECNT, n + 1);
            } else if (warn_on(0)) {
                W_PRINTF("Warning - Mangle count has exceeded %d limit\n", 999);
            }
            tag_chunk(0x34818, 8);               /* MON */
        } else if (kw(p, "camo")) {
            cmd_camo(p);
        } else if (kw(p, "anim_2d ")) {
            cmd_anim_2d(p);
        } else if (kw(p, "campaign_begin")) {
            cmd_campaign(in);
        } else if (kw(p, "pilot_begin")) {
            cmd_pilot(in);
        } else if (kw(p, "tech_begin")) {
            cmd_tech(in);
        } else if (kw(p, "weather_begin")) {
            cmd_weather(in);
        } else if (kw(p, "light_begin")) {
            cmd_light(in);
        } else {
            if (warn_on(0))
                W_PRINTF("Warning - unknown entry encountered - \"%s\"\n", p);
        }
    }
}
