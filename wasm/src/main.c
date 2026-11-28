/*
 * main.c - command line, set-up and BWD writer of the World Assembler.
 *
 *   wasm {/a}{/wX}{/v}{/p=pathname} input_file_name {output_file_name}
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wasm.h"

#define WASM_PORT_VERSION "1.0"

/* 13658 */
static void usage(void)
{
    W_PRINTF("\n");
    W_PRINTF("WASM - World Assembler.\n");
    W_PRINTF("The Mercenaries Edition.\n");
    W_PRINTF("The correct usage is :\n");
    W_PRINTF("wasm{/a}{/wX}{/v}{/p=pathname} input_file_name {output_file_name}\n\n");
    W_PRINTF("  /v          -> This causes WASM to simply echo the version number of the\n");
    W_PRINTF("                 program and exit.\n");
    W_PRINTF("  /p=pathname -> This overrides the pathname that WASM uses to find the .TBL\n");
    W_PRINTF("                 files.  If no switch is given, WASM looks for an environment\n");
    W_PRINTF("                 variable called \"MW2PROJ\".  Otherwise it uses the default dir\n");
    W_PRINTF("  /a          -> This causes WASM to parse all included files.\n");
    W_PRINTF("  /wX         -> Set the warning level to X (default is 3).\n");
    W_PRINTF("  input_file  -> The input file must be a text MW2 world data file.  The WASM\n");
    W_PRINTF("                 tool defaults to an extension of .WLD if none is given.\n");
    W_PRINTF("\n");
    W_PRINTF("  output_file -> The output file identifies the name of the file for writing\n");
    W_PRINTF("                 out the binary version of the world text file.  A default\n");
    W_PRINTF("                 extension of .BWD is used if none is specified.  If no output\n");
    W_PRINTF("                 file is specified then the input file with a .BWD extension is\n");
    W_PRINTF("                 used.\n");
    W_PRINTF("\n");
    W_PRINTF("Please try again\n");
    exit(0);
}

/* 13790: initialise the fixed chunks and the chunk buffer */
static int init_chunks(void)
{
    int i;
    uint32_t buf;
    W32(G_VWSP_PTR, C_VWSP);
    for (i = 0; i < 8; i++)
        W32(C_VWSP + (uint32_t)i * 0x20 + 8, 0xffffffffu);
    W32(C_PLNT, tag1(0x04));
    W32(C_DTBL, tag1(0x00));
    W32(C_PALG, tag1(0x08));
    W32(C_TERR, tag1(0x0c));
    W32(C_CLIM, tag1(0x10));
    W32(C_LITE, tag1(0x14));
    W32(C_VWSP, tag1(0x18));
    W32(C_VWST, tag1(0x1c));
    W32(C_INIT, tag1(0x20));
    buf = vmalloc(64000);
    W32(G_CHUNKBASE, buf);
    if (!buf) {
        W_PRINTF("Error - Unable to allocate memory for chunk buffer\n");
        return 0;
    }
    memset(M(buf), 0, 64000);
    W32(G_CHUNKPTR, buf);
    return 1;
}

/* 12ce0: object name table */
static int init_objects(void)
{
    uint32_t t = vmalloc(32000);
    W32(G_OBJTEXT, t);
    W32(G_OBJTEXTPTR, t);
    W32(G_OBJNAMES, vmalloc(4000));
    W32(G_OBJTYPES, vmalloc(4000));
    W32(G_OBJREFS, vmalloc(4000));
    return t && R32(G_OBJNAMES) && R32(G_OBJTYPES) && R32(G_OBJREFS);
}

/* 117b0 / 1231c: open the project file ("<path>\\mw2.prj" or "mw2.prj") */
static int open_project(void)
{
    char path[512];
    const char *dir = S(G_PROJPATH);
    if (dir[0] != 0) {
        size_t l = strlen(dir);
        /* a trailing separator is tolerated by the port (DOS would fail) */
        if (dir[l - 1] == '\\' || dir[l - 1] == '/')
            snprintf(path, sizeof path, "%s%s", dir, "mw2.prj");
        else
            snprintf(path, sizeof path, "%s\\%s", dir, "mw2.prj");
    } else {
        snprintf(path, sizeof path, "%s", "mw2.prj");
    }
    if (prj_open(path) != 0)
        return 0;
    /* port addition: projects other than Mercenaries' number their symbol
       tables differently (see prj.c) */
    if (prj_table_note()[0])
        W_PRINTF("Note - project symbol tables are numbered %s\n", prj_table_note());
    return 1;
}

static void pad4(FILE *f)
{
    long pos = ftell(f);
    int n = (int)((4 - (pos & 3)) & 3);
    while (n-- > 0)
        fputc(0, f);
}

static void write_fixed(FILE *f, uint32_t chunk, uint32_t size, uint32_t wsize)
{
    W32(chunk + 4, size);
    chunk_max((int32_t)size);
    fwrite(M(chunk), 1, wsize, f);
    pad4(f);
}

/* 10d08: VWSP chunk, only the defined windows are written */
static void write_vwsp(FILE *f)
{
    uint32_t v = R32(G_VWSP_PTR);
    int i, n = 0;
    for (i = 0; i < 8; i++)
        if (R32(v + (uint32_t)i * 0x20 + 8) != 0xffffffffu)
            n++;
    W32(v + 4, (uint32_t)(n * 0x20 + 8));
    chunk_max(n * 0x20 + 8);
    fwrite(M(v), 1, 8, f);
    for (i = 0; i < 8; i++)
        if (R32(v + (uint32_t)i * 0x20 + 8) != 0xffffffffu)
            fwrite(M(v + (uint32_t)i * 0x20 + 8), 1, 0x20, f);
}

/* 10840: write the BWD file */
int write_bwd(FILE *f)
{
    uint8_t hdr[12];
    uint32_t pos;

    HW32(hdr, R32(0x34740));       /* "BWD\0" */
    HW32(hdr + 4, 0);
    HW32(hdr + 8, 0x0c);
    chunk_max(0x0c);
    fwrite(hdr, 1, 12, f);
    pad4(f);

    HW32(hdr, R32(0x34744));       /* "REV\0" */
    HW32(hdr + 4, 0x0c);
    HW32(hdr + 8, rev_number());
    chunk_max(0x0c);
    fwrite(hdr, 1, 12, f);
    pad4(f);

    write_fixed(f, C_DTBL, 0x1c, 0x1c);
    if (R32(C_PLNT + 4)) write_fixed(f, C_PLNT, 0x50, 0x50);
    if (R32(C_PALG + 4)) write_fixed(f, C_PALG, 0x30, 0x30);
    if (R32(C_TERR + 4)) write_fixed(f, C_TERR, 0x18, 0x18);
    if (R32(C_CLIM + 4)) write_fixed(f, C_CLIM, 0x20, 0x1e);
    if (R32(C_LITE + 4)) write_fixed(f, C_LITE, 0x28, 0x28);
    if (R32(R32(G_VWSP_PTR) + 4)) {
        write_vwsp(f);
        pad4(f);
    }
    if (R32(C_INIT + 4)) write_fixed(f, C_INIT, 0x1c, 0x1a);

    fwrite(M(R32(G_CHUNKBASE)), 1, R32(G_CHUNKPTR) - R32(G_CHUNKBASE), f);
    pos = (uint32_t)ftell(f);
    fseek(f, 4, SEEK_SET);
    HW32(hdr, pos);
    fwrite(hdr, 1, 4, f);
    HW32(hdr, R32(G_MAXCHUNK));
    fwrite(hdr, 1, 4, f);
    fseek(f, 0, SEEK_END);
    return 1;
}

/* 10054: totals for the DTBL chunk */
static void finish_dtbl(void)
{
    int i, sum = 0;
    uint32_t cur_idx = R32(G_ANIMCUR);
    W32(0x366f0, 0);
    if ((int32_t)R32(G_ANIMTAB + cur_idx * 12 + 8) < RS32(G_ANIMTASKS)) {
        W32(G_ANIMTAB + cur_idx * 12 + 8, R32(G_ANIMTASKS));
        W32(G_ANIMTASKS, 0);
    }
    W16(0x366ec, R32(G_TASKCOUNT));
    for (i = 0; i < RS32(G_ANIMCOUNT); i++) {
        W32(0x366f0, R32(0x366f0) + R32(G_ANIMTAB + (uint32_t)i * 12 + 4));
        sum += (int32_t)R32(G_ANIMTAB + (uint32_t)i * 12 + 8);
    }
    W16(0x366ee, (uint32_t)sum);
}

/* 13cc4: every star needs exactly one leader */
static int check_leaders(void)
{
    int i, ok = 1;
    if (R32(G_HAVE_GPSPEC) == 0)
        return 1;
    for (i = 0; i < RS32(G_NSTARS); i++) {
        uint32_t n = R32(G_LEADERS + (uint32_t)i * 4);
        if (n != 1) {
            ok = 0;
            if (n == 0) {
                if (warn_on(0))
                    W_PRINTF("Warning - Leader mech not specified for \"%s\"\n", S(G_STARS + (uint32_t)i * 15));
            } else {
                if (warn_on(0))
                    W_PRINTF("Warning - Only one leader mech is allowed for \"%s\"\n", S(G_STARS + (uint32_t)i * 15));
            }
        }
    }
    return ok;
}

/* 13870 */
uint32_t assemble(WFILE *in)
{
    uint32_t ok = parse_file(in);
    int i, n, first = 1;
    char name[32];

    finish_dtbl();
    if (R32(G_BLOCKDEPTH) != 0 && warn_on(0)) {
        W_PRINTF("Warning - Block nesting is unbalanced.");
        ok = 0;
    }
    check_leaders();
    n = obj_count();
    if (RS32(G_WARNLEVEL) > 3) {
        for (i = 0; i < n; i++) {
            if (obj_refs(i) != 1) {
                if (first) {
                    W_PRINTF("\nWarning - The following objects are not referenced by any world entities:\n");
                    first = 0;
                    W_PRINTF("(i.e. they are not part of a block, lightobj, scrounge, animation)\n");
                }
                obj_name(i, name);
                W_PRINTF("    %s\n", name);
                warn(3);
            }
        }
    }
    return ok;
}

static int has_dot(const char *s) { return strchr(s, '.') != NULL; }

/* 13164: main */
int main(int argc, char **argv)
{
    int i = 1, nopt = 0, have_p = 0;
    char in_name[16], out_name[16];
    WFILE *in;
    FILE *out;
    uint32_t ok = 0;

    mem_init();
    memset(in_name, 0, sizeof in_name);
    memset(out_name, 0, sizeof out_name);

    while (i + 1 <= argc && (argv[i][0] == '/' || argv[i][0] == '-')) {
        int c = w_tolower((uint8_t)argv[i][1]);
        if (c == 'v') {
            W_PRINTF("%s\n", S(0x30d58));
            W_PRINTF("(native 64-bit port %s, rewritten from the decompiled original)\n", WASM_PORT_VERSION);
            exit(-1);
        } else if (c == 'p') {
            if (argv[i][2] == '=') {
                nopt++;
                w_strncpy(S(G_PROJPATH), argv[i] + 3, 0xff);
                W8(G_PROJPATH + 0xff, 0);
                have_p = 1;
            } else {
                usage();
            }
            i++;
        } else if (c == 'a') {
            W32(G_PARSE_ALL, 1);
            nopt++;
            i++;
        } else if (c == 'w') {
            nopt++;
            W32(G_WARNLEVEL, (uint32_t)w_atoi(argv[i] + 2));
            i++;
        } else {
            usage();
            exit(0);
        }
    }

    if (nopt + 2 > argc || strlen(argv[nopt + 1]) > 12)
        usage();
    strcpy(in_name, argv[nopt + 1]);
    if (!has_dot(in_name)) {
        in_name[8] = 0;
        strcat(in_name, ".");
        strcat(in_name, "WLD");
    }
    if (nopt + 3 <= argc) {
        if (strlen(argv[nopt + 2]) > 12)
            usage();
        strcpy(out_name, argv[nopt + 2]);
        if (!has_dot(out_name)) {
            out_name[8] = 0;
            strcat(out_name, ".");
            strcat(out_name, "BWD");
        }
    } else {
        char *dot;
        strcpy(out_name, in_name);
        if ((dot = strchr(out_name, '.')) != NULL)
            *dot = 0;
        strcat(out_name, ".");
        strcat(out_name, "BWD");
    }

    in = w_fopen_text(in_name);
    if (!in) {
        W_PRINTF("Error - Unable to open WLD file %s.\n", in_name);
        exit(-1);
    }
    out = w_fopen_ci(out_name, "w+b");
    if (!out) {
        W_PRINTF("Error - Unable to create BWD file %s.\n", out_name);
        exit(-1);
    }
    W_PRINTF("Converting %s to %s.\n\n", in_name, out_name);
    if (!have_p) {
        const char *env = getenv("MW2PROJ");
        if (env) {
            w_strncpy(S(G_PROJPATH), env, 0xff);
            W8(G_PROJPATH + 0xff, 0);
        }
    }

    if (open_project()) {
        int a = init_chunks();
        int b = init_objects();
        ok = (uint32_t)(a & b);
        if (ok) {
            uint32_t r1 = assemble(in);
            uint32_t r2 = (uint32_t)write_bwd(out);
            ok = r1 & r2;
        } else {
            W_PRINTF("Error - Unable to allocate WLD and Object buffers\n");
            fatal_flag();
        }
        prj_close();
    } else {
        W_PRINTF("Error - Unable to open project file\n");
        fatal_flag();
    }
    w_fclose(in);
    fclose(out);

    if (R32(G_FATAL)) {
        W_PRINTF("\nFile %s not generated because of fatal error in WLD file\n", out_name);
        W_PRINTF("Deleting %s\n", out_name);
        remove(out_name);
    } else if (ok == 0) {
        W_PRINTF("\nWLD to BWD conversion was completed with warnings.\n");
    } else {
        W_PRINTF("\nWLD to BWD conversion was completed.\n");
    }
    if (R32(G_FATAL))
        return 255;
    return (int)(R32(G_MAXWARN) & 0xff);
}
