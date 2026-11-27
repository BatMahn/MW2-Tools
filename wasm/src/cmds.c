/*
 * cmds.c - WLD command handlers (world, objects, blocks, scenario).
 *
 * Each function names the address of the routine it was decompiled from.
 * Chunks are appended to the chunk buffer; the layout of every chunk is
 * exactly that of the original (unused bytes stay zero because the chunk
 * buffer is cleared once at start-up and only ever written forwards).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wasm.h"
#include "cmds.h"

/* write a chunk header and advance */
static uint8_t *chunk_begin(uint32_t tagva, uint32_t size)
{
    uint8_t *p = cur();
    HW32(p, R32(tagva));
    HW32(p + 4, size);
    return p;
}
static void chunk_end(uint32_t size)
{
    advance((int32_t)size);
    chunk_max((int32_t)size);
}

/* find an object (after appending the mangle suffix), warn if unknown */
static int find_obj_warn(char *name, int level, const char *fmt)
{
    int idx;
    mangle_apply(name);
    idx = obj_find(name);
    if (idx == -1 && warn_on(level))
        W_PRINTF(fmt, name);
    return idx;
}

/* 12b70: "ACTION;ACTION;..." -> bit mask */
static uint32_t applicable_actions(const char *s, const char *what)
{
    char buf[0x44];
    char *p, *tok;
    uint32_t mask = 0;
    memset(buf, 0, sizeof buf);
    w_strncpy(buf, s, 0x3f);
    buf[0x3f] = 0;
    if (buf[0] == '.')
        return 0;
    p = tok = buf;
    while (*p) {
        int v;
        while (*p && *p != ';')
            p++;
        *p = 0;
        v = lookup(T_ACTIONS, tok);
        if (v == -1) {
            W_PRINTF("Error - Unknown applicable action \"%s\" found in %s entry.\n", tok, what);
            fatal_flag();
        } else {
            mask |= (uint32_t)v;
            if (v == 0x10)
                mask |= 0x20;
        }
        p++;
        if (p >= buf + sizeof buf)
            break;
        tok = p;
    }
    return mask;
}

/* ------------------------------------------------------------------ */

/* 100d4: animfile <name> */
uint32_t cmd_animfile(char *line)
{
    char name[0x14];
    int id, i, found, n;
    uint32_t ok = 0;
    uint32_t ci;

    memset(name, 0, sizeof name);
    wsscanf(line, "%*s %12s", name);
    emit_file_chunk(R32(0x347b8), TBL_ANIM, name);          /* ANIM */
    ci = R32(G_ANIMCUR);
    if ((int32_t)R32(G_ANIMTAB + ci * 12 + 8) < RS32(G_ANIMTASKS)) {
        uint32_t t = R32(G_ANIMTASKS);
        W32(G_ANIMTASKS, 0);
        W32(G_ANIMTAB + ci * 12 + 8, t);
    }
    id = symbol(TBL_ANIM, name);
    if (id == -1) {
        W_PRINTF("Error - unable to find Anim File %s in ANIMTABL.TBL\n", name);
        fatal_flag();
        return 0;
    }
    found = -1;
    n = RS32(G_ANIMCOUNT);
    for (i = 0; i < n; i++)
        if ((int32_t)R32(G_ANIMTAB + (uint32_t)i * 12) == id) {
            found = i;
            break;
        }
    if (found != -1) {
        W32(G_ANIMCUR, (uint32_t)found);
        return 1;
    }
    if (n >= 0x3c) {
        W_PRINTF("Error - Maximum number of animated objects was exceeded.\n");
        fatal_flag();
        return 0;
    }
    W32(G_ANIMTAB + (uint32_t)n * 12, (uint32_t)id);
    W32(G_ANIMTAB + (uint32_t)n * 12 + 8, 0);
    W32(G_ANIMCUR, (uint32_t)n);
    {
        int sz = prj_res_size("ANIM", id & 0xffff);
        W32(G_ANIMTAB + (uint32_t)n * 12 + 4, (uint32_t)sz);
        if (sz != -1) {
            ok = 1;
        } else {
            W_PRINTF("Error - unable to find Anim File %s in project file\n", name);
            fatal_flag();
            W32(G_ANIMTAB + (uint32_t)n * 12 + 4, 0);
        }
    }
    W32(G_ANIMCOUNT, (uint32_t)(n + 1));
    return ok;
}

/* 10294: task <taskname> <long> <object>;<parameters> */
uint32_t cmd_task(char *line)
{
    char task[0x40], obj[0x40], rest[0x80], buf[0x80];
    int32_t arg = 0;
    int type, idx;
    uint32_t ok = 1, size;
    char *semi, *params = NULL;
    uint8_t *c;

    memset(task, 0, sizeof task);
    memset(rest, 0, sizeof rest);
    memset(buf, 0, sizeof buf);
    wsscanf(line, "%*s %31s %ld %63s", task, &arg, rest);
    type = lookup(T_TASKS, task);
    if (type == -1) {
        type = 3;
        if (warn_on(0)) {
            ok = 0;
            W_PRINTF("Warning - Reference to undefined task name \"%s\".\n", task);
        }
    }
    semi = strchr(rest, ';');
    if (semi) {
        params = semi + 1;
        *semi = 0;
    } else if (warn_on(0)) {
        W_PRINTF("Warning - Syntax error (missing ;) in task declaration \"%s\".\n", task);
    }
    memset(obj, 0, sizeof obj);
    w_strncpy(obj, rest, 0x1c);
    obj[0x1c] = 0;
    mangle_apply(obj);
    idx = obj_find(obj);
    if (idx != -1) {
        w_itoa(idx, buf, 10);
        if (strlen(buf) + strlen(params ? params : "") < 0x3f) {
            strcat(buf, ";");
            strcat(buf, params ? params : "");
        }
        obj_mark(idx, 1);
    } else {
        W_PRINTF("Error - task \"%s\" references undefined object \"%s\".\n", task, obj);
        fatal_flag();
    }
    size = ((uint32_t)strlen(buf) + 0x12) & ~3u;
    c = chunk_begin(0x347fc, size);                         /* TSK */
    HW16(c + 8, (uint32_t)type);
    HW32(c + 0x0a, (uint32_t)arg);
    strcpy((char *)c + 0x0e, buf);
    chunk_end(size);
    W32(G_TASKCOUNT, R32(G_TASKCOUNT) + 1);
    if (type == 3)
        W32(G_ANIMTASKS, R32(G_ANIMTASKS) + 1);
    return ok;
}

/* 12480: push a block marker on the gamething stack */
static void gt_push_marker(void)
{
    uint32_t top = R16(G_GTTOP);
    W32(G_GTSTACK + top * 4, 0);
    if (top < 0x1fb) {
        W16(G_GTTOP, top + 1);
        W16(G_GTCUR, top + 1);
        return;
    }
    W_PRINTF("Error - Too many gamethings declared or block nesting is too deep\n");
    fatal_flag();
}

/* 12508: pop back to the previous block marker */
static void gt_pop_block(void)
{
    uint32_t top = R16(G_GTTOP), c;
    do {
        top = (top - 1) & 0xffff;
        if (top == 0)
            break;
    } while (R32(G_GTSTACK + top * 4) != 0);
    W16(G_GTTOP, top);
    W16(G_GTCUR, top);
    c = top;
    if (top != 0) {
        for (;;) {
            W16(G_GTCUR, c);
            c = (c - 1) & 0xffff;
            if (c == 0)
                return;
            if (R32(G_GTSTACK + c * 4) == 0)
                return;
        }
    }
}

/* 1255c: block x,y,z x,y,z */
void cmd_block(char *line)
{
    int32_t v[6] = { 0, 0, 0, 0, 0, 0 };
    uint8_t *c;
    int i;
    wsscanf(line, "%*s %ld,%ld,%ld %ld,%ld,%ld", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]);
    if (R32(G_ELSECOUNT) != 0) {
        W_PRINTF("Error - New Block found within Else Block clause\n");
        fatal_flag();
    }
    W32(G_BLOCKDEPTH, R32(G_BLOCKDEPTH) + 1);
    gt_push_marker();
    c = chunk_begin(0x347a8, 0x20);                         /* BLK */
    for (i = 0; i < 6; i++)
        HW32(c + 8 + i * 4, (uint32_t)v[i]);
    chunk_end(0x20);
}

/* 12620 */
uint32_t cmd_elseblock(void)
{
    uint32_t c;
    if (R32(G_ELSECOUNT) == 4) {
        W_PRINTF("Error - Max number of GT representations (%d) exceeded\n", 4);
        fatal_flag();
        return 0;
    }
    if (R32(G_BLOCKDEPTH) == 0) {
        W_PRINTF("Error - Else block found before block declared\n");
        fatal_flag();
        return 0;
    }
    W32(G_ELSECOUNT, R32(G_ELSECOUNT) + 1);
    c = R16(G_GTCUR);
    for (;;) {
        W16(G_GTCUR, c);
        c = (c - 1) & 0xffff;
        if (c == 0)
            break;
        if (R32(G_GTSTACK + c * 4) == 0)
            break;
    }
    chunk_begin(0x347ac, 8);                                /* ELSB */
    chunk_end(8);
    return 1;
}

/* 126f4 */
uint32_t cmd_endblock(void)
{
    if (R32(G_BLOCKDEPTH) == 0) {
        W_PRINTF("Error - Block nesting is unbalanced.");
        fatal_flag();
        return 0;
    }
    W32(G_BLOCKDEPTH, R32(G_BLOCKDEPTH) - 1);
    W32(G_ELSECOUNT, 0);
    gt_pop_block();
    chunk_begin(0x347b0, 8);                                /* ENDB */
    chunk_end(8);
    return 1;
}

/* 12774: gamething <obj> <num> <altobj> <actions> <flag> "text" "text" word */
void cmd_gamething(char *line)
{
    char name[0x40], digits[0x200], alt[0x40], actions[0x50], q1[0x40], q2[0x40];
    int32_t flag = 0;
    int32_t num;
    int idx, altidx = -1, chunky, target, never, always;
    uint32_t e, top;
    uint8_t *c;
    char *lp = line;

    memset(name, 0, sizeof name);
    memset(digits, 0, sizeof digits);
    memset(alt, 0, sizeof alt);
    memset(actions, 0, sizeof actions);
    memset(q1, 0, sizeof q1);
    memset(q2, 0, sizeof q2);
    wsscanf(line, "%*s %28s %[.0123456789] %28s %63s %d", name, digits, alt, actions, &flag);
    if (flag != 1)
        flag = 0;
    num = (int32_t)w_strtol10(digits);
    get_quoted(&lp, q1, "\"\"");
    if (has_char(lp, "\""))
        get_quoted(&lp, q2, "\"\"");
    else
        q2[0] = 0;
    get_word(&lp, digits);
    chunky = w_stricmp(digits, "chunky") == 0;
    target = w_stricmp(digits, "target") == 0;
    never = w_stricmp(digits, "nevertarget") == 0;
    always = w_stricmp(digits, "alwaystarget") == 0;

    idx = find_obj_warn(name, 0, "Warning - Reference to undefined game thing object \"%s\".\n");
    if (alt[0] != '.' && alt[0] != 0)
        altidx = find_obj_warn(alt, 0, "Warning - Reference to undefined gamething alt object \"%s\".\n");

    if (R32(G_BLOCKDEPTH) == 0) {
        W_PRINTF("Error - Gamething %s declared outside of a Block clause\n", name);
        fatal_flag();
        return;
    }
    e = R32(G_ELSECOUNT);
    if (e != 0) {
        uint32_t curi = R16(G_GTCUR);
        if (curi < R16(G_GTTOP)) {
            uint32_t gt = R32(G_GTSTACK + curi * 4);
            W16(G_GTCUR, curi + 1);
            W16(gt + 8 + e * 4, (uint32_t)idx);
            W16(gt + 10 + e * 4, (uint32_t)altidx);
        } else {
            W_PRINTF("Error - Too many Gamethings (%s) declared in Else Block clause\n", name);
            fatal_flag();
        }
        return;
    }
    top = R16(G_GTTOP);
    W32(G_GTSTACK + top * 4, curva());
    if (top < 0x1fb) {
        W16(G_GTTOP, top + 1);
    } else {
        W_PRINTF("Error - Too many gamethings declared or block nesting is too deep\n");
        fatal_flag();
    }
    c = chunk_begin(0x347e0, 0x4c);                         /* GT */
    e = R32(G_ELSECOUNT);
    HW16(c + 8 + e * 4, (uint32_t)idx);
    HW16(c + 10 + e * 4, (uint32_t)altidx);
    for (e = e + 1; e < 4; e++) {
        HW16(c + 8 + e * 4, 0xffff);
        HW16(c + 10 + e * 4, 0xffff);
    }
    HW16(c + 0x18, (uint32_t)num);
    HW32(c + 0x1c, (flag ? 0x100u : 0u) | (chunky ? 0x8000u : 0u) | (target ? 0x400u : 0u) |
                   (never ? 0x800u : 0u) | (always ? 0x1000u : 0u));
    w_strncpy((char *)c + 0x20, q1, 0x15);
    w_strncpy((char *)c + 0x36, q2, 0x15);
    HW16(c + 0x1a, applicable_actions(actions, "gamething"));
    chunk_end(0x4c);
}

/* 13f14: include <file> */
uint32_t cmd_include(char *line)
{
    char name[0x40];
    char *dot;
    int id;

    memset(name, 0, sizeof name);
    wsscanf(line, "%*s %12s", name);
    dot = strchr(name, '.');
    id = emit_incl(R32(0x34808), TBL_BWD, 10, name, (int)R32(G_SCENTABLE), 0);   /* INCL */
    if (id != -1) {
        if (dot)
            *dot = 0;
        return (uint32_t)bwd_include_name(name) & 1;
    }
    /* not in the project file: look for <name>.BWD on disk */
    name[8] = 0;
    strcat(name, ".");
    strcat(name, "BWD");
    if (w_exists_ci(name)) {
        if (RS32(G_WARNLEVEL) > 1)
            W_PRINTF("Warning - Included file \"%s\" not found in prj file, \n\t\"%s\" needs to be added to prj file.\n", name, name);
        emit_incl(R32(0x34808), TBL_BWD, 10, name, (int)R32(G_SCENTABLE), 1);
        return 1;
    }
    if (R32(G_PARSE_ALL) == 1) {
        WFILE *f;
        if ((dot = strchr(name, '.')) != NULL)
            *dot = 0;
        name[8] = 0;
        strcat(name, ".");
        strcat(name, "WLD");
        f = w_fopen_text(name);
        if (f) {
            uint32_t r = parse_file(f);
            w_fclose(f);
            return r & 1;
        }
    }
    if (warn_on(0))
        W_PRINTF("Warning - Included file \"%s\" not found in prj file or DOS directory\n", name);
    return 0;
}

/* 142b8: 3dbitmap_prj <file | number> */
void cmd_3dbitmap_prj(char *line)
{
    char name[0x10];
    uint8_t *c;
    memset(name, 0, sizeof name);
    wsscanf(line, "%*s %12s", name);
    if (!w_isdigit((uint8_t)name[0])) {
        emit_file_chunk(tag1(0x30), TBL_MAP, name);         /* BMPJ */
        return;
    }
    c = chunk_begin(0x34778, 0x0c);
    HW16(c + 8, (uint32_t)w_atoi(name));
    c[10] = 0;
    chunk_end(0x0c);
}

/* 14360: palette name or number */
static int pal_or_num(int table, char *name)
{
    int v = (int)(int16_t)symbol(table, name);
    if (v == -1) {
        if (w_isdigit((uint8_t)name[0]))
            return w_atoi(name);
        return -1;
    }
    return v;
}

/* 143a8: palette_grp <daytime> <pal> <pal> <pal> <pal> */
void cmd_palette_grp(char *line)
{
    char day[0x20], p1[0x10], p2[0x10], p3[0x10], p4[0x10];
    int t, v;
    memset(day, 0, sizeof day);
    memset(p1, 0, sizeof p1); memset(p2, 0, sizeof p2);
    memset(p3, 0, sizeof p3); memset(p4, 0, sizeof p4);
    wsscanf(line, "%*s %31s %12s %12s %12s %12s", day, p1, p2, p3, p4);
    t = lookup(T_DAYTIME, day);
    if (t == -1) {
        t = 0;
        if (warn_on(1))
            W_PRINTF("Warning - Palette group day time \"%s\" is not defined\n", day);
    }
    t *= 8;
    v = pal_or_num(TBL_PAL, p1);
    W16(0x36658 + (uint32_t)t, (uint32_t)v);
    if ((int16_t)v == -1 && warn_on(1)) W_PRINTF("Warning - Palette \"%s\" is not defined\n", p1);
    v = pal_or_num(TBL_PAL, p2);
    W16(0x3665a + (uint32_t)t, (uint32_t)v);
    if ((int16_t)v == -1 && warn_on(1)) W_PRINTF("Warning - Palette \"%s\" is not defined\n", p2);
    v = pal_or_num(TBL_PAL, p3);
    W16(0x3665c + (uint32_t)t, (uint32_t)v);
    if ((int16_t)v == -1 && warn_on(1)) W_PRINTF("Warning - Palette \"%s\" is not defined\n", p3);
    v = pal_or_num(TBL_PAL, p4);
    W16(0x3665e + (uint32_t)t, (uint32_t)v);
    if ((int16_t)v == -1 && warn_on(1)) W_PRINTF("Warning - Palette \"%s\" is not defined\n", p4);
    W32(0x36654, R32(0x36654) + 1);
}

/* 14530: window <8 values> -> VWSP entry */
void cmd_window(char *line)
{
    /* note: the window index is the 7th value; when it is missing the
       original reads an uninitialised variable - treat it as invalid */
    int32_t a = 0, b = 0, c2 = 0, d = 0, e = 0, f = 0, idx = -1, g = -1;
    uint32_t v;
    wsscanf(line, "%*s %d,%d,%d,%d,%d,%d,%d,%d", &a, &b, &c2, &d, &e, &f, &idx, &g);
    if (idx >= 8 || idx < 0) {
        if (warn_on(0))
            W_PRINTF("Warning - View Spec Window index %d is invalid\n", idx);
        return;
    }
    v = R32(G_VWSP_PTR) + (uint32_t)idx * 0x20;
    W32(v + 0x08, (uint32_t)idx);
    W32(v + 0x0c, (uint32_t)a);
    W32(v + 0x10, (uint32_t)b);
    W32(v + 0x14, (uint32_t)c2);
    W32(v + 0x18, (uint32_t)d);
    W32(v + 0x1c, (uint32_t)e);
    W32(v + 0x20, (uint32_t)f);
    W16(v + 0x24, (uint32_t)g);
    W32(R32(G_VWSP_PTR) + 4, R32(R32(G_VWSP_PTR) + 4) + 1);
}

/* 1463c: start x,y,z h,p,r fov   (VWST - never written to the BWD) */
void cmd_start(char *line)
{
    int32_t x = 0, y = 0, z = 0;
    float h = 0, p = 0, r = 0, fov = 0;
    uint32_t bits;
    wsscanf(line, "%*s %ld,%ld,%ld %f,%f,%f %f", &x, &y, &z, &h, &p, &r, &fov);
    memcpy(&bits, &fov, 4);
    if ((bits & 0x7fffffff) == 0) {
        bits = 0x40400000;                       /* 3.0f */
        memcpy(&fov, &bits, 4);
    }
    W32(0x366c0, (uint32_t)w_chop((double)h * 65536.0));
    W32(0x366c4, (uint32_t)w_chop((double)p * 65536.0));
    W32(0x366c8, (uint32_t)w_chop((double)r * 65536.0));
    W32(0x366b4, (uint32_t)x);
    W32(0x366b8, (uint32_t)y);
    W32(0x366bc, (uint32_t)z);
    W32(0x366b0, R32(0x366b0) + 7);
    W32(0x366cc, (uint32_t)w_chop((double)fov * 65536.0));
}

/* 146f4: position <obj> x,y,z */
void cmd_position(char *line)
{
    char name[0x40];
    int32_t x = 0, y = 0, z = 0;
    int idx;
    uint8_t *c;
    memset(name, 0, sizeof name);
    wsscanf(line, "%*s %28s %ld,%ld,%ld", name, &x, &y, &z);
    idx = find_obj_warn(name, 0, "Warning - Reference to undefined position object \"%s\".\n");
    c = chunk_begin(0x34800, 0x18);                         /* POS */
    HW16(c + 8, (uint32_t)idx);
    HW32(c + 0x0a, (uint32_t)x);
    HW32(c + 0x0e, (uint32_t)y);
    HW32(c + 0x12, (uint32_t)z);
    chunk_end(0x18);
}

/* 147d8: navpoint x,y,z angle enable flags key group radius actions "text"
   (the quoted text is copied into a 24 byte buffer that sits directly in
   front of the angle in the original stack frame; a longer text overwrites
   the angle - reproduced with a byte frame) */
void cmd_navpoint(char *line)
{
    uint8_t fr[0x120];
    uint8_t *ebp = fr + 0x10;            /* offsets used: -0x6 .. +0x7e */
    char *lp = line;
    double angle;
    uint8_t *c;
#define NP(o) (ebp + 0x10 + (o))
    memset(fr, 0, sizeof fr);
    *NP(-0x6) = 0;
    wsscanf(line, "%*s %ld,%ld,%ld %lf %d %d %d %d %d %63s",
            NP(0x6e), NP(0x5a), NP(0x72), NP(0x52), NP(0x5e), NP(0x62), NP(0x66), NP(0x76), NP(0x6a), NP(-0x6));
    get_quoted(&lp, (char *)NP(0x3a), "\"\"");
    memcpy(&angle, NP(0x52), 8);
    angle = (double)w_chop(angle * 65536.0);
    c = chunk_begin(0x347f0, 0x50);                         /* NAVP */
    HW32(c + 0x08, H32(NP(0x6e)));
    HW32(c + 0x0c, H32(NP(0x5a)));
    HW32(c + 0x10, H32(NP(0x72)));
    HW32(c + 0x14, (uint32_t)w_chop(angle));
    HW16(c + 0x18, H32(NP(0x5e)));
    HW16(c + 0x1a, H32(NP(0x62)));
    HW16(c + 0x1c, H32(NP(0x66)));
    HW16(c + 0x1e, H32(NP(0x76)));
    HW16(c + 0x20, H32(NP(0x6a)));
    HW16(c + 0x22, applicable_actions((char *)NP(-0x6), "navpoint"));
    w_strncpy((char *)c + 0x24, (char *)NP(0x3a), 0x15);
    chunk_end(0x50);
#undef NP
}

/* 14904: navobject <d> <obj> <long> <actions> */
void cmd_navobject(char *line)
{
    char name[0x40], actions[0x50];
    int32_t a = 0, b = 0;
    int idx;
    uint8_t *c;
    memset(name, 0, sizeof name);
    memset(actions, 0, sizeof actions);
    wsscanf(line, "%*s %d %28s %ld %63s", &a, name, &b, actions);
    idx = find_obj_warn(name, 0, "Warning - Reference to undefined Nav object \"%s\".\n");
    c = chunk_begin(0x347f4, 0x10);                         /* NAVO */
    HW16(c + 8, (uint32_t)a);
    HW16(c + 10, (uint32_t)idx);
    HW16(c + 0x0c, (uint32_t)b);
    HW16(c + 0x0e, applicable_actions(actions, "navobject"));
    chunk_end(0x10);
}

/* 14a04: lightobj <obj> */
void cmd_lightobj(char *line)
{
    char name[0x40];
    int idx;
    uint8_t *c;
    memset(name, 0, sizeof name);
    wsscanf(line, "%*s %28s ", name);
    mangle_apply(name);
    idx = obj_find(name);
    if (idx == -1) {
        if (warn_on(0))
            W_PRINTF("Warning - Reference to undefined Light object \"%s\".\n", name);
    } else {
        obj_mark(idx, 1);
    }
    c = chunk_begin(0x347f8, 0x0c);                         /* LITO */
    HW16(c + 8, (uint32_t)idx);
    chunk_end(0x0c);
}

/* 14ad4: xplode <obj|null> <d> <d> */
void cmd_xplode(char *line)
{
    char name[0x40];
    int32_t a = -1, b = -1;
    int idx = -1;
    uint8_t *c;
    memset(name, 0, sizeof name);
    wsscanf(line, "%*s %28s %d %d ", name, &a, &b);
    if (b < 0 || b > 0x24)
        b = 3;
    if (w_stricmp(name, "null") != 0)
        idx = find_obj_warn(name, 0, "Warning - Reference to undefined booyowthing object \"%s\".\n");
    c = chunk_begin(0x347ec, 0x10);                         /* XPLO */
    HW16(c + 8, (uint32_t)idx);
    HW16(c + 10, (uint32_t)a);
    HW16(c + 0x0c, (uint32_t)b);
    chunk_end(0x10);
    if (idx != -1)
        obj_mark(idx, 1);
}

/* 14bf4: booyowthing <obj> <d> */
void cmd_booyowthing(char *line)
{
    char name[0x40];
    int32_t a = 3;
    int idx;
    uint8_t *c;
    memset(name, 0, sizeof name);
    wsscanf(line, "%*s %28s %d ", name, &a);
    idx = find_obj_warn(name, 0, "Warning - Reference to undefined booyowthing object \"%s\".\n");
    c = chunk_begin(0x347e8, 0x0c);                         /* BTHG */
    HW16(c + 8, (uint32_t)idx);
    HW16(c + 10, (uint32_t)a);
    chunk_end(0x0c);
    if (idx != -1)
        obj_mark(idx, 1);
}

/* 14cdc: objloc <obj> <hd|ct|rt|lt|ra|la|rl|ll> */
void cmd_objloc(char *line)
{
    char name[0x40], loc[0x40];
    int idx, l;
    uint8_t *c;
    memset(name, 0, sizeof name);
    memset(loc, 0, sizeof loc);
    wsscanf(line, "%*s %28s %31s ", name, loc);
    idx = find_obj_warn(name, 0, "Warning - Reference to undefined object location \"%s\".\n");
    l = lookup(T_POF, loc);
    if (l == -1) {
        l = 1;
        if (warn_on(0))
            W_PRINTF("Warning - Reference to undefined mech location \"%s\".\n", loc);
    }
    c = chunk_begin(0x347e4, 0x0c);                         /* OBJL */
    HW16(c + 8, (uint32_t)idx);
    HW16(c + 10, (uint32_t)l);
    chunk_end(0x0c);
}

/* 14df0: collision <obj> <function> - patches the object's OBJ chunk */
void cmd_collision(char *line)
{
    char name[0x40], fn[0x40];
    int f;
    uint32_t chunk;
    memset(name, 0, sizeof name);
    memset(fn, 0, sizeof fn);
    wsscanf(line, "%*s %28s %31s", name, fn);
    f = lookup(T_COLLISION, fn);
    if (f == -1) {
        f = 4;
        if (warn_on(0))
            W_PRINTF("Warning - Reference to undefined collision function \"%s\".\n", fn);
    }
    mangle_apply(name);
    chunk = obj_type(name);
    if (chunk == 0) {
        if (warn_on(0))
            W_PRINTF("Warning - Reference to undefined object collision \"%s\".\n", name);
    } else {
        W16(chunk + 0x0c, (uint32_t)f);
    }
}

/* 195b8: hdpof/ctpof/... <obj>  -> POFO chunk */
void cmd_pof(int which, char *line)
{
    char name[0x40];
    int idx;
    uint8_t *c;
    memset(name, 0, sizeof name);
    wsscanf(line, "%*s %28s", name);
    idx = find_obj_warn(name, 1, "Warning - Reference to undefined Pof object \"%s\".\n");
    c = chunk_begin(0x34830, 0x0c);                         /* POFO */
    HW16(c + 8, (uint32_t)idx);
    HW16(c + 10, (uint32_t)(which - 1));
    chunk_end(0x0c);
}

/* 14ed0: ground_map / sky_map <d>,<d>, <cel> ... */
void cmd_map(char *line, int count, int which)
{
    char word[0x40];
    char files[4][13];
    int32_t vals[4];
    int32_t d1 = 0, d2 = 0, n = 0;
    const char *p = line;
    int i;
    uint32_t size;
    uint8_t *c;

    if (count > 4) {
        W_PRINTF("Internal WASM Error - number of CEL map entries exceeded limit\n");
        fatal_flag();
        return;
    }
    memset(files, 0, sizeof files);
    memset(vals, 0, sizeof vals);
    wsscanf(p, "%31s %d,%d,%n", word, &d1, &d2, &n);
    p += n;
    for (i = 0; i < count; i++) {
        n = 0;
        files[i][0] = 0;
        wsscanf(p, "%12s%n", files[i], &n);
        p += n;
    }
    for (i = 0; i < count; i++) {
        if (w_isdigit((uint8_t)files[i][0])) {
            vals[i] = w_atoi(files[i]);
        } else if (files[i][0] == 0) {
            if (warn_on(0))
                W_PRINTF("Warning - %s entry missing CEL file field\n", word);
            vals[i] = -1;
        } else {
            vals[i] = symbol(TBL_MAP, files[i]);
            if (vals[i] == -1 && warn_on(1))
                W_PRINTF("Warning - CEL \"%s\" project symbol not found in Table: %s\n", files[i], lookup_name(T_TABLENAMES, 9));
        }
    }
    size = (uint32_t)count * 4 + 0x10;
    c = chunk_begin(0x34740 + (uint32_t)which * 4, size);   /* GNDM / SKYM */
    HW32(c + 8, (uint32_t)d1);
    HW32(c + 0x0c, (uint32_t)d2);
    for (i = 0; i < count; i++)
        HW32(c + 0x10 + i * 4, (uint32_t)vals[i]);
    chunk_end(size);
}

/* read the next line of a table, cleaned, leading blanks skipped */
static char *table_line(char *buf, WFILE *in, int *eof)
{
    char *p;
    if (w_fgets(buf, 0x100, in) == NULL) {
        *eof = 1;
        buf[0] = 0;
    }
    clean_line(buf);
    p = buf;
    while (w_isspace((uint8_t)*p))
        p++;
    return p;
}

/* 150dc: scenario_table ... end  -> STBL, returns the entry count */
uint32_t cmd_scenario_table(WFILE *in)
{
    char buf[0x110], name[0x20];
    uint32_t start = curva();
    int n = 0, eof = 0;
    char *p, *dot;
    uint32_t size;

    W32(0x34b44, start);
    W32(start, tag1(0x24));                                 /* STBL */
    p = table_line(buf, in, &eof);
    for (;;) {
        if (w_strnicmp(p, "end", 3) == 0)
            break;
        if (*p) {
            memset(name, 0, sizeof name);
            wsscanf(p, "%12s", name);
            if ((dot = strchr(name, '.')) != NULL) *dot = 0;
            w_strncpy(S(start + 8 + (uint32_t)n * 12), name, 0x0c);
            W8(start + 0x14 + (uint32_t)n * 12, 0);
            n++;
        }
        eof = 0;
        if (w_fgets(buf, 0x100, in) == NULL) {
            eof = 1;
            break;
        }
        clean_line(buf);
        p = buf;
        while (w_isspace((uint8_t)*p)) p++;
    }
    if (eof && warn_on(0))
        W_PRINTF("Warning - Scenario Table missing 'end'\n");
    size = (uint32_t)n * 12 + 8;
    W32(start + 4, size);
    chunk_max((int32_t)size);
    advance((int32_t)size);
    return (uint32_t)n;
}

/* 152b4: gp_chassis_table ... end -> GTBL */
uint32_t cmd_gp_chassis_table(WFILE *in)
{
    char buf[0x110], name[0x20];
    uint8_t ref[12];
    uint32_t start = curva();
    int n = 0, eof = 0;
    int32_t id = 0;
    char *p;
    uint32_t size;

    W32(0x34b50, start);
    W32(start, tag1(0x2c));                                 /* GTBL */
    p = table_line(buf, in, &eof);
    for (;;) {
        if (w_strnicmp(p, "end", 3) == 0)
            break;
        if (*p) {
            memset(name, 0, sizeof name);
            wsscanf(p, "%d %12s", &id, name);
            if (n != id && warn_on(0))
                W_PRINTF("Warning - The Chassis ID %d for GP Table entry %s is not in sequential order\n", id, name);
            memset(ref, 0, sizeof ref);
            file_ref(name, TBL_BWD, ref);
            W16(start + 8 + (uint32_t)n * 12, H16(ref));
            strcpy(S(start + 10 + (uint32_t)n * 12), (char *)ref + 2);
            n++;
        }
        eof = 0;
        if (w_fgets(buf, 0x100, in) == NULL) {
            eof = 1;
            break;
        }
        clean_line(buf);
        p = buf;
        while (w_isspace((uint8_t)*p)) p++;
    }
    if (eof && warn_on(0))
        W_PRINTF("Warning - GP Chassis Table missing 'end'\n");
    size = (uint32_t)n * 12 + 8;
    W32(start + 4, size);
    chunk_max((int32_t)size);
    advance((int32_t)size);
    return (uint32_t)n;
}

/* 154d0: gamepiece <obj> <class> */
void cmd_gamepiece(char *line)
{
    char name[0x40], cls[0x40];
    int idx, k;
    uint8_t *c;
    memset(name, 0, sizeof name);
    memset(cls, 0, sizeof cls);
    wsscanf(line, "%*s %28s %31s", name, cls);
    idx = find_obj_warn(name, 0, "Warning - Reference to undefined Gamepiece object \"%s\".\n");
    k = lookup(T_GPCLASS, cls);
    if (k == -1 || k > 8) {
        k = -1;
        if (warn_on(0))
            W_PRINTF("Warning - Invalid gamepiece class name \"%s\"\n", cls);
    }
    c = chunk_begin(0x347c4, 0x0c);                         /* GP */
    HW16(c + 10, (uint32_t)k);
    HW16(c + 8, (uint32_t)idx);
    chunk_end(0x0c);
    W16(0x366e0, R16(0x366e0) + 1);
    if (k == 1)
        W16(0x366e2, R16(0x366e2) + 1);
}

/* look a file up in a project table; when it is missing check the disk */
static int gp_file(char *word, int table, const char *ext, const char *what)
{
    int id = symbol(table, word);
    if (id == -1) {
        char fn[0x20];
        word[8] = 0;
        memset(fn, 0, sizeof fn);
        w_strncpy(fn, word, 8);
        strcat(fn, ext);
        if (!w_exists_ci(fn)) {
            if (warn_on(1))
                W_PRINTF("Warning - %s \"%s\" is invalid\n", what, word);
            id = 0;
        } else {
            if (warn_on(1))
                W_PRINTF("Warning - %s \"%s\" not found in prj file, \n\t\"%s\" needs to be added to prj file.\n", what, word, fn);
            id = -2;
        }
    }
    return id;
}

/* 15768: gp_spec <chassis> <mek> <star> <authority> <controller> <actions>
          <8 numbers> "callsign" ["text"] [nevertarget|alwaystarget|notarget] */
uint32_t cmd_gp_spec(char *line)
{
    char word[0x110];
    char *lp = line;
    uint8_t *c = cur();
    int v, i;

    get_word(&lp, word);                     /* the keyword */
    get_word(&lp, word);
    v = gp_file(word, TBL_BWD, ".BWD", "GP Chassis name");
    HW16(c + 10, (uint32_t)v);
    w_strncpy((char *)c + 0x24, word, 9);

    get_word(&lp, word);
    v = gp_file(word, TBL_MEK, ".MEK", "Mech configuration file");
    HW16(c + 8, (uint32_t)v);
    w_strncpy((char *)c + 0x2d, word, 9);

    c[0x0c] = (uint8_t)w_strtol(lp, &lp, 10);
    if (c[0x0c] > 0x10) {
        if (warn_on(1))
            W_PRINTF("Warning - Star number \"%d\" is invalid\n", c[0x0c]);
        c[0x0c] = 0;
    }
    get_word(&lp, word);
    v = lookup(T_LEADER, word);
    if (v == -1) {
        if (warn_on(1))
            W_PRINTF("Warning - Authority \"%s\" is invalid\n", word);
        v = 0;
    }
    c[0x0d] = (uint8_t)v;
    if (c[0x0d] == 1)
        W32(G_LEADERS + c[0x0c] * 4u, R32(G_LEADERS + c[0x0c] * 4u) + 1);

    get_word(&lp, word);
    v = lookup(T_AUTHORITY, word);
    if (v == -1) {
        if (warn_on(1))
            W_PRINTF("Warning - Controller \"%s\" is invalid\n", word);
        v = 2;
    }
    c[0x0e] = (uint8_t)v;
    if ((uint8_t)v == 0)
        W32(0x36730 + c[0x0c] * 4u, R32(0x36730 + c[0x0c] * 4u) + 1);

    get_word(&lp, word);
    HW16(c + 0x20, applicable_actions(word, "gp_spec"));
    for (i = 0; i < 8; i++)
        HW16(c + 0x10 + i * 2, (uint32_t)w_strtol(lp, &lp, 10));

    get_quoted(&lp, word, "\"\"");
    w_strncpy((char *)c + 0x36, word, 0x15);
    if (has_char(lp, "\"")) {
        get_quoted(&lp, word, "\"\"");
        w_strncpy((char *)c + 0x4c, word, 0x15);
    } else {
        c[0x4c] = 0;
    }
    get_word(&lp, word);
    HW16(c + 0x22, 0);
    if (w_stricmp(word, "nevertarget") == 0)
        c[0x23] |= 8;
    else if (w_stricmp(word, "alwaystarget") == 0)
        c[0x23] |= 0x10;
    if (w_stricmp(word, "notarget") != 0)
        c[0x23] |= 4;
    HW32(c, R32(0x34810));                                  /* GPS */
    HW32(c + 4, 100);
    chunk_end(100);
    return 1;
}

/* 15c90: view <long> <long> */
void cmd_view(char *line)
{
    char word[0x110];
    char *lp = line;
    uint8_t *c = cur();
    get_word(&lp, word);
    HW32(c + 8, (uint32_t)w_strtol(lp, &lp, 10));
    HW32(c + 0x0c, (uint32_t)w_strtol(lp, &lp, 10));
    HW32(c + 4, 0x10);
    HW32(c, R32(0x3482c));                                  /* VIEW */
    chunk_end(0x10);
}

/* 15d1c: affiliation <long> */
uint32_t cmd_affiliation(char *line)
{
    char word[0x110];
    char *lp = line;
    uint8_t *c = cur();
    get_word(&lp, word);
    HW32(c + 8, (uint32_t)w_strtol(lp, &lp, 10));
    HW32(c + 4, 0x0c);
    HW32(c, R32(0x34834));                                  /* AFFL */
    chunk_end(0x0c);
    return 1;
}

/* 15d94: orders_begin ... orders_end  (raw text, lines kept with '\n') */
uint32_t cmd_orders(WFILE *in)
{
    char buf[0x110], word[0x110];
    uint32_t start = curva();
    uint32_t p = start + 8;
    for (;;) {
        char *lp = buf;
        if (w_fgets(buf, 0xff, in) == NULL)
            return 0;
        get_word(&lp, word);
        if (strcmp(word, "orders_end") == 0) {
            uint32_t size;
            W8(p, 0);
            W32(start, R32(0x34838));                       /* ORDR */
            size = (p + 0x0c - (start + 8)) & ~3u;
            W32(start + 4, size);
            chunk_max((int32_t)size);
            advance((int32_t)size);
            return 1;
        }
        strcpy(S(p), buf);
        p += (uint32_t)strlen(buf);
    }
}

/* 16cf4: camo <d> <d> */
void cmd_camo(char *line)
{
    uint8_t *c = cur();
    wsscanf(line, "%*s %d %d", c + 8, c + 0x0c);
    HW32(c, R32(0x348a4));                                  /* CAMO */
    HW32(c + 4, 0x10);
    chunk_end(0x10);
}

/* 18db0: frame_prj <file|number> <fill> <flag> */
void cmd_frame_prj(char *line)
{
    char name[0x20], fill[0x40], flag[0x40];
    int f, g, id;
    uint32_t size;
    uint8_t *c;
    memset(name, 0, sizeof name);
    memset(fill, 0, sizeof fill);
    memset(flag, 0, sizeof flag);
    wsscanf(line, "%*s %12s %31s %31s", name, fill, flag);
    f = lookup(T_FILLTYPE, fill);
    if (f == -1) {
        f = 0;
        if (warn_on(0))
            W_PRINTF("Warning - Frame bitmap fill type \"%s\" is invalid\n", fill);
    }
    g = lookup(T_FLAGTYPE, flag);
    if (g == -1) {
        g = 2;
        if (warn_on(0))
            W_PRINTF("Warning - Frame bitmap flag type \"%s\" is invalid\n", flag);
    }
    if (!w_isdigit((uint8_t)name[0])) {
        id = symbol(TBL_XYC, name);
        if (id == -1) {
            if (warn_on(1))
                W_PRINTF("Warning - File \"%s\" project symbol not found in Table: %s\n", name, lookup_name(T_TABLENAMES, TBL_XYC));
        } else {
            name[0] = 0;
        }
    } else {
        id = w_atoi(name);
        name[0] = 0;
    }
    c = cur();
    size = ((uint32_t)strlen(name) + 0x12) & ~3u;
    HW16(c + 8, (uint32_t)f);
    HW32(c, R32(0x34788));                                  /* FPRJ */
    HW16(c + 10, (uint32_t)g);
    HW16(c + 0x0c, (uint32_t)id);
    HW32(c + 4, size);
    w_strncpy((char *)c + 0x0e, name, 8);
    c[0x16] = 0;
    chunk_end(size);
}

/* 18f84: anim_2d <d> <d> <frame> <frame> ... */
void cmd_anim_2d(char *line)
{
    int32_t a = 0, b = 0, n = 0;
    char frame[0x20];
    const char *p = line;
    int count = 0;
    uint8_t *c = cur();
    wsscanf(line, "%*s %d %d%n", &a, &b, &n);
    HW16(c + 8, (uint32_t)a);
    HW16(c + 10, (uint32_t)b);
    p += n;
    for (;;) {
        int id;
        memset(frame, 0, sizeof frame);
        if (wsscanf(p, "%12s%n", frame, &n) == -1)
            break;
        p += n;
        id = symbol(TBL_SHP, frame);
        if (id == -1) {
            if (warn_on(1))
                W_PRINTF("Warning - File \"%s\" project symbol not found in Table: \n", frame);   /* sic: "%\n" */
        } else {
            count++;
            HW16(c + 0x0c + count * 2, (uint32_t)id);
        }
    }
    if (count == 0) {
        if (warn_on(1))
            W_PRINTF("Warning - No frame images for 2d anim. Skipping.\n");
        return;
    }
    HW16(c + 0x0c, (uint32_t)count);
    {
        uint32_t size = ((uint32_t)count * 4 + 0x17) & ~3u;
        HW32(c + 4, size);
        HW32(c, R32(0x34824));                              /* ANM2 */
        chunk_end(size);
    }
}

/* 190ac: object [name=]file sx,sy,sz rx,ry,rz x,y,z <d> <type> <parent> */
void cmd_object(char *line)
{
    static const double defaults[9] = { 1.0, 1.0, 1.0, 0, 0, 0, 0, 0, 0 };
    double v[9];
    char spec[0x80], type[0x40], parent[0x40], name[0x40];
    char *file, *nm = NULL, *eq;
    int32_t extra = 0;
    int geo, size, idx = 0, par, t, k;
    uint32_t chunk = curva();
    uint8_t *c;

    memset(spec, 0, sizeof spec);
    memset(type, 0, sizeof type);
    memset(parent, 0, sizeof parent);
    memset(name, 0, sizeof name);
    memcpy(v, defaults, sizeof v);
    wsscanf(line, "%*s %63s %lf,%lf,%lf %lf,%lf,%lf %lf,%lf,%lf %d %31s %28s",
            spec, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &extra, type, parent);
    eq = strchr(spec, '=');
    if (eq == NULL) {
        file = spec;
    } else {
        *eq = 0;
        file = eq + 1;
        nm = w_strncpy(name, spec, 0x1c);
        nm[0x1c] = 0;
    }
    geo = symbol(TBL_GEO, file);
    if (geo == -1) {
        size = (int)strlen(file) + 0x3b;
        if (warn_on(0))
            W_PRINTF("Warning - Object filename \"%s\" not found in Table: %s\n", file, lookup_name(T_TABLENAMES, TBL_GEO));
        if (R32(G_BLOCKDEPTH) != 0 || R32(G_REPCOUNT) != 0) {
            W_PRINTF("Error - Object filename \"%s\" cannot be cached.\n", file);
            fatal_flag();
        }
    } else {
        size = 0x3b;
    }
    if (nm) {
        int r;
        mangle_apply(nm);
        r = obj_add(nm, chunk);
        if (r == -2 && R32(G_REPCOUNT) == 0 && warn_on(1))
            W_PRINTF("Warning - Object name %s is used more than once\n", nm);
        idx = obj_find(nm);
    }
    if (parent[0] == 0) {
        if (warn_on(0))
            W_PRINTF("Warning - parent object not defined for object \"%s\".\n", nm ? nm : "");
        par = -1;
    } else if (w_stricmp(parent, "fixed") == 0) {
        par = -2;
    } else if (w_stricmp(parent, "world") == 0) {
        par = -1;
    } else {
        mangle_apply(parent);
        par = obj_find(parent);
        if (par == -1 && warn_on(0))
            W_PRINTF("Warning - parent object \"%s\" not found for object \"%s\".\n", parent, nm ? nm : "");
        if (par == -1)
            par = -1;
    }
    t = lookup(T_OBJTYPE, type);
    if (t == -1) {
        if (warn_on(1))
            W_PRINTF("Warning - Object type \"%s\" unknown.\n", type);
        t = 0;
    }
    size = (size + 3) & ~3;
    c = M(chunk);
    HW32(c, R32(0x347b4));                                  /* OBJ */
    HW32(c + 4, (uint32_t)size);
    HW16(c + 8, (uint32_t)idx);
    HW16(c + 10, (uint32_t)par);
    HW16(c + 0x0c, R32(G_COLLISION));
    for (k = 0; k < 9; k++) {
        double x = v[k];
        if (k >= 3 && k < 6)
            x *= 65536.0;
        HW32(c + 0x0e + k * 4, (uint32_t)w_chop(x));
    }
    HW16(c + 0x32, (uint32_t)extra);
    HW32(c + 0x34, (uint32_t)t);
    HW16(c + 0x38, (uint32_t)geo);
    if (geo == -1)
        strcpy((char *)c + 0x3a, file);
    else
        c[0x3a] = 0;
    chunk_end((uint32_t)size);
    if (par != -2 && (R32(G_REPCOUNT) == 1 || R32(G_REPCOUNT) == 0))
        W16(0x366e4, R16(0x366e4) + 1);
    W16(0x366e6, R16(0x366e6) + 1);
    if (R32(G_BLOCKDEPTH) == 0 && R32(G_REPCOUNT) == 0)
        W16(0x366e8, R16(0x366e8) + 1);
    if (R32(G_BLOCKDEPTH) != 0 || R32(G_REPCOUNT) != 0)
        obj_mark(idx, 1);
}

/* 1989c: skip to "end", warn about extra entries */
static void skip_to_end(WFILE *in, const char *msg)
{
    char buf[0x110], w[0x110];
    int extra = 0;
    for (;;) {
        if (!read_line(buf, 0xff, in))
            break;                      /* the original would loop forever */
        w[0] = 0;
        wsscanf(buf, "%s", w);
        if (strcmp(w, "end") == 0)
            break;
        extra++;
    }
    if (extra > 0 && warn_on(1))
        W_PRINTF("%s", msg);
}

/* 19690 / 196d4: index of an alliance / star name */
static int find_alliance(const char *n, int count)
{
    int i;
    for (i = 0; i < count; i++)
        if (w_stricmp(S(G_ALLIANCES + (uint32_t)i * 15), n) == 0)
            return i;
    return -1;
}
static int find_star(const char *n, int count)
{
    int i;
    for (i = 0; i < count; i++)
        if (w_stricmp(S(G_STARS + (uint32_t)i * 15), n) == 0)
            return i;
    return -1;
}

/* 19924: alliance ... end */
uint32_t cmd_alliance(WFILE *in)
{
    char buf[0x110], w[0x110];
    int n = 0;
    do {
        if (!read_line(buf, 0xff, in))
            return 0;
        w[0] = 0;
        wsscanf(buf, "%s", w);
        if (strcmp(w, "end") == 0)
            break;
        if (strlen(w) > 0x0f && warn_on(1))
            W_PRINTF("Warning - alliance name \"%s\" too long - truncating.\n", w);
        w_strncpy(S(G_ALLIANCES + (uint32_t)n * 15), w, 0x0f);
        W8(G_ALLIANCES + (uint32_t)n * 15 + 0x0f, 0);
        n++;
    } while (n < 8);
    W32(G_NALLIANCE, (uint32_t)n);
    if (n == 8)
        skip_to_end(in, "Warning - too many alliances\n");
    return 1;
}

/* 19a20: star ... end  -> STAR */
uint32_t cmd_star(WFILE *in)
{
    char buf[0x110], w[0x110], all[0x110], form[0x110], disp[0x110];
    uint32_t start = curva();
    int n = 0, a, d;
    uint32_t size;
    W32(start, R32(0x34828));                               /* STAR */
    do {
        if (!read_line(buf, 0xff, in))
            return 0;
        w[0] = 0;
        wsscanf(buf, "%s", w);
        if (strcmp(w, "end") == 0)
            break;
        if (strlen(w) > 0x0f && warn_on(1))
            W_PRINTF("Warning - star name \"%s\" too long - truncating.\n", w);
        w_strncpy(S(G_STARS + (uint32_t)n * 15), w, 0x0f);
        W8(G_STARS + (uint32_t)n * 15 + 0x0f, 0);
        all[0] = form[0] = disp[0] = 0;
        wsscanf(buf, "%*s %s %s %s", all, form, disp);
        a = find_alliance(all, RS32(G_NALLIANCE));
        if (a < 0 && warn_on(0))
            W_PRINTF("Warning - alliance name \"%s\" not declared.\n", all);
        d = lookup(T_DISPOSITION, disp);
        if (d == -1 || disp[0] == 0) {
            if (warn_on(1))
                W_PRINTF("Warning - Unknown disposition \"%s\"\n", disp);
            d = 1;
        }
        w_strncpy(S(start + 0x10 + (uint32_t)n * 0x18), form, 0x10);
        W32(start + 8 + (uint32_t)n * 0x18, (uint32_t)a);
        W32(start + 0x0c + (uint32_t)n * 0x18, (uint32_t)d);
        n++;
    } while (n < 0x10);
    if (n == 0x10)
        skip_to_end(in, "Warning - too many stars\n");
    size = (uint32_t)n * 0x18 + 8;
    W32(start + 4, size);
    W32(G_NSTARS, (uint32_t)n);
    chunk_max((int32_t)size);
    advance((int32_t)size);
    return 1;
}

/* audio file pair "<name>S" / "<name>F" or "none" */
static void audio_refs(const char *word, uint32_t ref_s, uint32_t ref_f)
{
    char tmp[0x20];
    memset(tmp, 0, sizeof tmp);
    w_strncpy(tmp, word, 7);
    tmp[7] = 0;
    if (w_stricmp(tmp, "none") == 0) {
        W16(ref_s, 0xffff);
        W16(ref_f, 0xffff);
        return;
    }
    strcat(tmp, "S");
    file_ref(tmp, TBL_SND, M(ref_s));
    w_strncpy(tmp, word, 7);
    tmp[7] = 0;
    strcat(tmp, "F");
    file_ref(tmp, TBL_SND, M(ref_f));
}

/* 19c58: one activation "C 1" / "F star 2" / "S 3" / "Initial" / "Never" */
static void activation(const char *s, uint32_t start, int entry, int star, int k)
{
    char w[0x110];
    uint32_t a = start + 0x26 + (uint32_t)entry * 0x97 + 0x0a + (uint32_t)k * 4;
    int32_t num = 0;
    int idx = 0;
    uint8_t c;
    w[0] = 0;
    wsscanf(s, "%s", w);
    c = (uint8_t)w[0];
    if (c >= 'a' && c <= 'z') c -= 0x20;
    W8(a, c);
    if (c == 'C' || c == 'F' || c == 'S') {
        wsscanf(s, "%*s %s", w);
        if (w_isdigit((uint8_t)w[0])) {
            num = w_atoi(w);
            idx = star;
        } else {
            wsscanf(s, "%*s %s %d", w, &num);
            idx = find_star(w, RS32(G_NSTARS));
            if (idx < 0 && warn_on(0))
                W_PRINTF("Warning - mission table \"%s\" not found.", w);
        }
        W8(a + 1, (uint32_t)num);
        W8(a + 2, (uint32_t)idx);
        return;
    }
    if (c == 'I' || c == 'N')
        return;
    if (warn_on(0))
        W_PRINTF("Warning - invalid activation action \"%c\".\n", c);
}

/* 19dac: "table [and]" followed by activation lines and "endtable" */
static uint32_t activation_table(const char *line, WFILE *in, uint32_t start, int entry, int star)
{
    char buf[0x110], w[0x110];
    int k = 0;
    w[0] = 0;
    wsscanf(line, "%*s %s", w);
    if (w_stricmp(w, "and") == 0)
        W32(start + 0x26 + (uint32_t)entry * 0x97 + 6, 1);
    for (;;) {
        if (k > 8) {
            /* the original spins here forever */
            if (warn_on(1))
                W_PRINTF("Warning - too many activations\n");
            return 1;
        }
        if (!read_line(buf, 0xff, in))
            return 0;
        w[0] = 0;
        wsscanf(buf, "%s", w);
        if (strcmp(w, "endtable") == 0)
            return 1;
        activation(buf, start, entry, star, k);
        k++;
    }
}

/* 19e98: "<star>_<number>" target */
static int star_target(const char *word, uint32_t pstar, uint32_t pnum)
{
    char tmp[0x110];
    int i;
    size_t len = strlen(word);
    W16(pstar, 0xffff);
    W16(pnum, 0xffff);
    if (len == 0)
        return 0;
    strcpy(tmp, word);
    for (i = (int)len - 1; i != 0; i--) {
        if (tmp[i] == '_') {
            int s;
            tmp[i] = 0;
            s = find_star(tmp, RS32(G_NSTARS));
            W16(pstar, (uint32_t)s);
            if ((int16_t)s != -1) {
                W16(pnum, (uint32_t)w_strtol10(tmp + i + 1));
                return 1;
            }
            return 0;
        }
    }
    return 0;
}

/* 19f5c: mission <star> <time> <audio> ... end  -> MTBL */
void cmd_mission(char *line, WFILE *in)
{
    char buf[0x110], w[0x110], first[0x110], act[0x110], audio[0x110], starname[0x110], hdraudio[0x110];
    uint32_t start = curva();
    int32_t tm = 0;
    int star, n = 0, tableflag = 0;

    W32(start, R32(0x34770));                               /* MTBL */
    starname[0] = hdraudio[0] = 0;
    wsscanf(line, "%*s %s %d %s", starname, &tm, hdraudio);
    star = find_star(starname, RS32(G_NSTARS));
    if (star < 0 && warn_on(0))
        W_PRINTF("Warning - star name \"%s\" not declared.\n", starname);
    W32(start + 8, (uint32_t)star);
    W32(start + 0x0c, (uint32_t)tm);
    audio_refs(hdraudio, start + 0x10, start + 0x1b);

    for (;;) {
        uint32_t e;
        char *lp;
        int32_t seq;
        int v, k;

        if (!read_line(buf, 0xff, in))
            return;
        if (tableflag) {
            w[0] = 0;
            wsscanf(buf, "%s", w);
            tableflag = 0;
            if (w_stricmp(w, "table") == 0) {
                n--;
                activation_table(buf, in, start, n, star);
                n++;
                continue;
            }
            if (warn_on(1))
                W_PRINTF("Warning - missing activation table for objective %d, star \"%s\"\n", n - 1, starname);
        }
        first[0] = 0;
        wsscanf(buf, "%s", first);
        if (strcmp(first, "end") == 0) {
            uint32_t size = (uint32_t)n * 0x97 + 0x26;
            W32(start + 4, size);
            chunk_max((int32_t)size);
            advance((int32_t)size);
            return;
        }
        e = start + 0x26 + (uint32_t)n * 0x97;
        lp = buf;
        seq = (int32_t)w_strtol(buf, &lp, 10);
        if (seq != n && warn_on(0))
            W_PRINTF("Warning - Invalid mission table sequence \"%d\" number for \"%s\"\n", seq, starname);
        get_word(&lp, w);
        v = lookup(T_ACTIONS, w);
        if (v == -1)
            W_PRINTF("Error - Unknown action \"%s\" in mission table\n", w);
        W32(e, (uint32_t)v);
        get_word(&lp, w);
        if (w[0] >= 'a' && w[0] <= 'z') w[0] -= 0x20;
        if (w[0] != 'V' && w[0] != 'H')
            W_PRINTF("Error - Unknown Type \"%s\" in mission table\n", w);
        W8(e + 4, (uint8_t)w[0]);
        get_word(&lp, w);
        if (!star_target(w, e + 0x53, e + 0x55))
            file_ref(w, TBL_BWD, M(e + 0x48));
        get_quoted(&lp, act, "()");
        for (k = 1; k <= 8; k++) {
            W8(e + 6 + (uint32_t)k * 4, 0xff);
            W8(e + 7 + (uint32_t)k * 4, 0xff);
            W8(e + 8 + (uint32_t)k * 4, 0xff);
        }
        if (w_stricmp(act, "table") == 0) {
            tableflag = 1;
        } else {
            W32(e + 6, 0);
            activation(act, start, n, star, 0);
        }
        W32(e + 0x2a, (uint32_t)w_strtol(lp, &lp, 10));
        W8(e + 0x30, (uint32_t)w_strtol(lp, &lp, 10));
        W8(e + 0x31, (uint32_t)w_strtol(lp, &lp, 10));
        get_word(&lp, w);
        v = lookup(T_PRIORITY, w);
        if (v == -1)
            W_PRINTF("Error - Unknown priority \"%s\" in mission table\n", w);
        W8(e + 0x2e, (uint32_t)v);
        get_word(&lp, w);
        if (w[0] >= 'a' && w[0] <= 'z') w[0] -= 0x20;
        if (w[0] != 'M' && w[0] != 'O' && w[0] != 'N')
            W_PRINTF("Error - Unknown criticality \"%s\" in mission table\n", w);
        W8(e + 0x2f, (uint8_t)w[0]);
        get_word(&lp, audio);
        audio_refs(audio, e + 0x32, e + 0x3d);
        get_quoted(&lp, w, "\"\"");
        w_strncpy(S(e + 0x57), w, 0x3f);
        n++;
    }
}

/* 1a610: path <name> ... end  -> PTBL */
void cmd_path(char *line, WFILE *in)
{
    char buf[0x110], w[0x110];
    uint32_t start = curva();
    int n = 0, k;
    uint32_t size;
    W32(start, R32(0x34848));                               /* PTBL */
    wsscanf(line, "%*s %s", M(start + 8));
    for (;;) {
        char *lp;
        uint32_t e;
        if (!read_line(buf, 0xff, in))
            return;
        w[0] = 0;
        wsscanf(buf, "%s", w);
        if (strcmp(w, "end") == 0)
            break;
        e = start + 0x48 + (uint32_t)n * 0x1c;
        lp = buf;
        for (k = 0; k < 6; k++)
            W32(e + (uint32_t)k * 4, (uint32_t)w_strtol(lp, &lp, 10));
        W32(e + 0x18, (uint32_t)w_chop(strtod(lp, &lp) * 182.0));
        n++;
    }
    size = (uint32_t)n * 0x1c + 0x48;
    W32(start + 4, size);
    chunk_max((int32_t)size);
    advance((int32_t)size);
}

/* 1a7a0: formation <name> ... end  -> FTBL (8 coordinates expected) */
void cmd_formation(char *line, WFILE *in)
{
    char buf[0x110], w[0x110];
    uint32_t start = curva();
    int n = 0;
    uint32_t size;
    W32(start, R32(0x3484c));                               /* FTBL */
    wsscanf(line, "%*s %s", M(start + 8));
    for (;;) {
        char *lp;
        uint32_t e;
        if (!read_line(buf, 0xff, in))
            return;
        w[0] = 0;
        wsscanf(buf, "%s", w);
        if (strcmp(w, "end") == 0)
            break;
        e = start + 0x18 + (uint32_t)n * 0x0c;
        lp = buf;
        W32(e, (uint32_t)w_strtol(lp, &lp, 10));
        W32(e + 4, (uint32_t)w_strtol(lp, &lp, 10));
        W32(e + 8, (uint32_t)w_chop(strtod(lp, &lp) * 65536.0 + 0.5));
        n++;
    }
    if (n != 8 && warn_on(1))
        W_PRINTF("Warning - \"%s\" bad number of formation coords", S(start + 8));
    size = (uint32_t)n * 0x0c + 0x18;
    W32(start + 4, size);
    chunk_max((int32_t)size);
    advance((int32_t)size);
}

/* 1a90c: planet_desc_begin <d> ... planet_desc_end  -> PDSC (raw text) */
uint32_t cmd_planet_desc(char *line, WFILE *in)
{
    char buf[0x110], w[0x110];
    uint32_t start = curva();
    uint32_t p = start + 0x0c;
    wsscanf(line, "%*s %d", M(start + 8));
    for (;;) {
        char *lp = buf;
        if (w_fgets(buf, 0xff, in) == NULL)
            return 0;
        get_word(&lp, w);
        if (strcmp(w, "planet_desc_end") == 0) {
            uint32_t size = (p + 0x0f - (start + 0x0c)) & ~3u;
            W32(start, R32(0x34854));                       /* PDSC */
            W32(start + 4, size);
            chunk_max((int32_t)size);
            advance((int32_t)size);
            return 1;
        }
        strcpy(S(p), buf);
        p += (uint32_t)strlen(buf);
    }
}

/* 1aa10: sdesc <d> <d> <d> <count> <word> ...  -> SDSC (0x48) */
uint32_t cmd_sdesc(char *line)
{
    char w[0x110];
    char *lp = line;
    uint8_t *c = cur();
    int i, n;
    get_word(&lp, w);
    HW32(c + 8, (uint32_t)w_strtol(lp, &lp, 10));
    HW32(c + 0x0c, (uint32_t)w_strtol(lp, &lp, 10));
    HW32(c + 0x10, (uint32_t)w_strtol(lp, &lp, 10));
    HW32(c + 0x14, (uint32_t)w_strtol(lp, &lp, 10));
    n = (int)(int32_t)H32(c + 0x14);
    for (i = 0; i < n; i++)
        get_word(&lp, (char *)c + 0x18 + i * 0x10);
    HW32(c + 4, 0x48);
    HW32(c, R32(0x34858));                                  /* SDSC */
    chunk_end(0x48);
    return 1;
}
