/*
 * stripwld - native rewrite of STRIPWLD.EXE from the MechWarrior 2:
 * Mercenaries CD (\TOOLS), stripwld.c 1.15 1996/09/03 dkegel.
 *
 *   stripwld [-t] [-x] [-w wasm] missiondir projdir > batchfile
 *
 * Reads the main .wld file of a mission, follows its "include" lines and
 * prints a DOS batch file that runs WASM on every world-specific file in
 * reverse include order and either adds the results to MW2.PRJ (needs
 * Activision's internal adddata/symbolgn tools) or, with -t, packs them
 * into a <mission>.mwm tar file.
 *
 * Without -x the output is byte-for-byte what the original printed
 * (including CR/LF line ends), so existing batch based workflows keep
 * working.
 *
 * Additions in this port:
 *   -x        do the work directly instead of printing a batch file: run the
 *             native wasm for every file and write the .mwm (implies -t)
 *   -w path   wasm executable to use with -x (default: "wasm" next to this
 *             program, then the PATH)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>
#if defined(_WIN32)
#include <io.h>
#include <fcntl.h>
#include <process.h>
#else
#include <dirent.h>
#include <unistd.h>
#include <sys/wait.h>
#include <strings.h>
#endif

#define MAXNAMES 200        /* the original had room for 200 32 byte slots */

static char names[MAXNAMES][32];
static int  nnames;

/* ------------------------------------------------------------------ */
/* DOS style helpers                                                   */
/* ------------------------------------------------------------------ */

static int dos_isspace(int c) { c &= 0xff; return c == ' ' || (c >= 9 && c <= 13); }

static int dos_stricmp(const char *a, const char *b)
{
    for (;; a++, b++) {
        int c1 = (unsigned char)*a, c2 = (unsigned char)*b;
        if (c1 >= 'A' && c1 <= 'Z') c1 += 32;
        if (c2 >= 'A' && c2 <= 'Z') c2 += 32;
        if (c1 != c2 || c2 == 0)
            return c1 - c2;
    }
}

static int dos_strnicmp(const char *a, const char *b, int n)
{
    for (; n; n--, a++, b++) {
        int c1 = (unsigned char)*a, c2 = (unsigned char)*b;
        if (c1 >= 'A' && c1 <= 'Z') c1 += 32;
        if (c2 >= 'A' && c2 <= 'Z') c2 += 32;
        if (c1 != c2)
            return c1 - c2;
        if (c2 == 0)
            return 0;
    }
    return 0;
}

/* Open a DOS path ("dir\file.wld") on any host, ignoring case. */
static FILE *dos_fopen(const char *name, const char *mode)
{
#if defined(_WIN32)
    return fopen(name, mode);
#else
    char buf[1024], path[1024];
    char *seg, *save = NULL;
    size_t i;
    FILE *f;
    for (i = 0; name[i] && i < sizeof buf - 1; i++)
        buf[i] = name[i] == '\\' ? '/' : name[i];
    buf[i] = 0;
    if ((f = fopen(buf, mode)) != NULL || mode[0] != 'r')
        return f;
    /* walk the path resolving every component case-insensitively */
    path[0] = 0;
    if (buf[0] == '/')
        strcpy(path, "/");
    for (seg = strtok_r(buf, "/", &save); seg; seg = strtok_r(NULL, "/", &save)) {
        DIR *d = opendir(path[0] ? path : ".");
        struct dirent *e;
        int found = 0;
        if (d) {
            while ((e = readdir(d)) != NULL)
                if (strcasecmp(e->d_name, seg) == 0) {
                    found = 1;
                    break;
                }
        }
        if (strlen(path) + strlen(seg) + 2 >= sizeof path) {
            if (d) closedir(d);
            return NULL;
        }
        if (path[0] && path[strlen(path) - 1] != '/')
            strcat(path, "/");
        strcat(path, found ? e->d_name : seg);
        if (d) closedir(d);
    }
    return fopen(path, mode);
#endif
}

/* Watcom text mode fgets: CR is dropped; ^Z ends the current read (like
   EOF) but data after it is still returned by the next call */
static char *dos_fgets(char *buf, int n, FILE *f, int *eof)
{
    int i = 0, c;
    if (*eof)
        return NULL;
    while (i < n - 1) {
        c = getc(f);
        if (c == EOF) {
            *eof = 1;
            break;
        }
        if (c == 0x1a)
            break;
        if (c == '\r')
            continue;
        buf[i++] = (char)c;
        if (c == '\n')
            break;
    }
    if (i == 0)
        return NULL;
    buf[i] = 0;
    return buf;
}

/* everything goes to stdout with DOS line ends */
static FILE *out;
static void emit(const char *fmt, ...)
{
    char buf[4096], *p;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    for (p = buf; *p; p++) {
        if (*p == '\n')
            fputc('\r', out);
        fputc(*p, out);
    }
}

/* ------------------------------------------------------------------ */
/* 0001a: scan one .wld file for include lines                         */
/* ------------------------------------------------------------------ */

static const char *not_specific[] = {
    "userstar", "mw2_sht1", "mw2_sht2", "mw2_xpl1", "mw2_xpl2", "mw2_map1", "mw2_map2",
    "formatns", "formnet", "en00star", "en01star", "en02star", "en03star", "en04star",
    "en05star", "en06star", "en07star", "instmap1", NULL
};

static void scan_includes(FILE *f)
{
    char line[0x110];
    int eof = 0;
    while (dos_fgets(line, 0x100, f, &eof) != NULL) {
        size_t i, len = strlen(line);
        char *p;
        for (i = 0; i < len; i++)
            if (line[i] >= 'A' && line[i] <= 'Z')
                line[i] += 32;
        p = line;
        while (dos_isspace((unsigned char)*p))
            p++;
        if (dos_strnicmp(p, "include", 7) == 0) {
            char name[0x40], *dot;
            int k;
            memset(name, 0, sizeof name);
            if (sscanf(p, "include %12s", name) != 1)
                continue;
            name[8] = 0;
            dot = strchr(name, '.');
            if (dot)            /* (the original writes through NULL otherwise) */
                *dot = 0;
            for (k = 0; not_specific[k]; k++)
                if (dos_stricmp(name, not_specific[k]) == 0)
                    break;
            if (not_specific[k] == NULL && nnames < MAXNAMES) {
                strncpy(names[nnames], name, 9);
                nnames++;
            }
        }
    }
    fclose(f);
}

/* 00c91: cut a path after its last ':' '\' or '/' (if that is not the
   first character); NULL when there is none */
static char *dir_part(char *s)
{
    const char *seps = ":\\/";
    int best = 0, k;
    for (k = 0; seps[k]; k++) {
        char *q = strrchr(s, seps[k]);
        if (q && (int)(q - s) > best)
            best = (int)(q - s);
    }
    if (best == 0)
        return NULL;
    s[best + 1] = 0;
    return s;
}

/* ------------------------------------------------------------------ */
/* -x : execute directly                                               */
/* ------------------------------------------------------------------ */

typedef struct {
    FILE *f;
} Tar;

static void tar_octal(char *dst, int width, unsigned long v)
{
    /* GNU/ustar style as written by the DOS tar: digits, then ' ' and NUL */
    char tmp[32];
    snprintf(tmp, sizeof tmp, "%0*lo", width - 2, v);
    memcpy(dst, tmp, (size_t)(width - 2));
    dst[width - 2] = ' ';
    dst[width - 1] = 0;
}

static int tar_add(Tar *t, const char *name, const unsigned char *data, unsigned long size)
{
    unsigned char h[512];
    unsigned long sum = 0;
    char tmp[16];
    int i;
    static const unsigned char zero[512];
    memset(h, 0, sizeof h);
    strncpy((char *)h, name, 99);
    tar_octal((char *)h + 100, 8, 0666);
    tar_octal((char *)h + 108, 8, 0);
    tar_octal((char *)h + 116, 8, 0);
    snprintf(tmp, sizeof tmp, "%011lo ", size);
    memcpy(h + 124, tmp, 12);
    snprintf(tmp, sizeof tmp, "%011lo ", (unsigned long)time(NULL));
    memcpy(h + 136, tmp, 12);
    h[156] = '0';
    memcpy(h + 257, "ustar", 6);
    memcpy(h + 263, "00", 2);
    tar_octal((char *)h + 329, 8, 0);
    tar_octal((char *)h + 337, 8, 0);
    memset(h + 148, ' ', 8);
    for (i = 0; i < 512; i++)
        sum += h[i];
    snprintf(tmp, sizeof tmp, "%06lo", sum);
    memcpy(h + 148, tmp, 6);
    h[154] = 0;
    h[155] = ' ';
    if (fwrite(h, 1, 512, t->f) != 512)
        return 0;
    if (size && fwrite(data, 1, size, t->f) != size)
        return 0;
    if (size % 512)
        fwrite(zero, 1, 512 - size % 512, t->f);
    return 1;
}

static unsigned char *slurp(const char *name, unsigned long *size)
{
    FILE *f = dos_fopen(name, "rb");
    unsigned char *b;
    long n;
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = (unsigned char *)malloc((size_t)n + 1);
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) {
        free(b);
        b = NULL;
    }
    fclose(f);
    *size = (unsigned long)n;
    return b;
}

static int tar_add_file(Tar *t, const char *path, const char *arcname)
{
    unsigned long size;
    unsigned char *b = slurp(path, &size);
    int ok;
    if (!b)
        return 0;
    ok = tar_add(t, arcname, b, size);
    free(b);
    return ok;
}

static int copy_file(const char *from, const char *to)
{
    unsigned long size;
    unsigned char *b = slurp(from, &size);
    FILE *f;
    int ok;
    if (!b)
        return 0;
    f = dos_fopen(to, "wb");
    ok = f && fwrite(b, 1, size, f) == size;
    if (f) fclose(f);
    free(b);
    return ok;
}

static int run_wasm(const char *wasm, const char *projdir, const char *bwd, FILE *log)
{
    char popt[600];
    snprintf(popt, sizeof popt, "/p=%s", projdir);
#if defined(_WIN32)
    {
        intptr_t r;
        fflush(NULL);
        r = _spawnlp(_P_WAIT, wasm, wasm, popt, "___tmp.wld", bwd, (char *)NULL);
        (void)log;
        return (int)r;
    }
#else
    {
        pid_t pid;
        int st;
        fflush(NULL);
        pid = fork();
        if (pid == 0) {
            if (log) {
                dup2(fileno(log), 1);
            }
            execlp(wasm, wasm, popt, "___tmp.wld", bwd, (char *)NULL);
            perror(wasm);
            _exit(127);
        }
        if (pid < 0 || waitpid(pid, &st, 0) < 0)
            return 127;
        return WIFEXITED(st) ? WEXITSTATUS(st) : 255;
    }
#endif
}

static const char *find_wasm(const char *argv0, char *buf, size_t bufsz)
{
    const char *slash = strrchr(argv0, '/');
#if defined(_WIN32)
    const char *bs = strrchr(argv0, '\\');
    if (!slash || (bs && bs > slash)) slash = bs;
#endif
    if (slash) {
        FILE *f;
        snprintf(buf, bufsz, "%.*s%s", (int)(slash - argv0 + 1), argv0,
#if defined(_WIN32)
                 "wasm.exe"
#else
                 "wasm"
#endif
        );
        if ((f = fopen(buf, "rb")) != NULL) {
            fclose(f);
            return buf;
        }
    }
    return "wasm";
}

/* text files packed in front of the BWDs; 1 = required */
static const struct { const char *suffix; int required; } mwm_text[] = {
    { "name", 1 }, { "brf0", 1 }, { "brf1", 0 }, { "brf2", 0 },
    { "lim0", 1 }, { "lim1", 1 }, { "lim2", 0 }, { NULL, 0 }
};

static int execute(const char *mdir, const char *projdir, const char *wasm, const char *base)
{
    char mwm[600], path[1200], fn[64], bwd[64];
    Tar t;
    FILE *log;
    int i, ok = 1;

    snprintf(mwm, sizeof mwm, "%s.mwm", base);
    remove(mwm);
    t.f = dos_fopen(mwm, "wb");
    if (!t.f) {
        fprintf(stderr, "Error: can't create %s\n", mwm);
        return 1;
    }
    log = fopen("wasmerr.txt", "w");
    for (i = 0; mwm_text[i].suffix; i++) {
        snprintf(fn, sizeof fn, "%s%s.txt", base, mwm_text[i].suffix);
        snprintf(path, sizeof path, "%s\\%s", mdir, fn);
        if (!tar_add_file(&t, path, fn)) {
            if (mwm_text[i].required) {
                fprintf(stderr, "error: %s does not exist\n", fn);
                ok = 0;
                goto done;
            }
        }
    }
    for (i = nnames - 1; i >= 0; i--) {
        int rc;
        snprintf(path, sizeof path, "%s\\%s.wld", mdir, names[i]);
        snprintf(bwd, sizeof bwd, "%s.bwd", names[i]);
        if (!copy_file(path, "___tmp.wld")) {
            fprintf(stderr, "Error while wasm'ing %s.wld -- can't read %s\n", names[i], path);
            ok = 0;
            goto done;
        }
        rc = run_wasm(wasm, projdir, bwd, log);
        if (rc >= 1) {
            fprintf(stderr, "Error while wasm'ing %s.wld -- check wasmerr.txt\n", names[i]);
            ok = 0;
            goto done;
        }
        if (!tar_add_file(&t, bwd, bwd)) {
            fprintf(stderr, "Error while wasm'ing %s.wld -- check wasmerr.txt\n", names[i]);
            ok = 0;
            goto done;
        }
        remove("___tmp.wld");
    }
    for (i = nnames - 1; i >= 0; i--) {
        snprintf(bwd, sizeof bwd, "%s.bwd", names[i]);
        remove(bwd);
    }
done:
    {
        static const unsigned char zero[1024];
        fwrite(zero, 1, sizeof zero, t.f);
        fclose(t.f);
    }
    if (log)
        fclose(log);
    if (ok)
        printf("%s created\n", mwm);
    else
        remove(mwm);
    return ok ? 0 : 1;
}

/* ------------------------------------------------------------------ */

int main(int argc, char **argv)
{
    char mdir[0x100], projdir[0x100], prjpath[0x300], tmp[0x100], mwm[0x80], path[0x200];
    char scnbase[8];
    int i = 1, tmode = 0, xmode = 0;
    const char *wasm = NULL;
    char wasmbuf[1024];
    FILE *f;

    out = stdout;
#if defined(_WIN32)
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    /* with -x nothing of the batch file is printed */
    for (i = 1; i < argc && argv[i][0] == '-'; i++)
        if (argv[i][1] == 'x')
            out = fopen(
#if defined(_WIN32)
                        "NUL",
#else
                        "/dev/null",
#endif
                        "w");
    if (!out)
        out = stdout;
    i = 1;
    emit("\nrem Stripwld.Exe  Version $Id: stripwld.c 1.15 1996/09/03 02:51:55 dkegel Exp $\n");
    while (i < argc && argv[i][0] == '-') {
        char c = argv[i][1];
        if (c == 't') {
            tmode = 1;
        } else if (c == 'x') {
            xmode = tmode = 1;
        } else if (c == 'w' && i + 1 < argc) {
            wasm = argv[++i];
        } else {
            emit("illegal option %s\n", argv[i]);
        }
        i++;
    }
    if (argc - i != 2) {
        emit("\nUsage: stripwld [-t] missiondir projdir > batchfile\n"
             "Reads main .wld file from missiondir, finds all the .wld files it includes,\n"
             "throws away ones that are not world-specific (e.g. en00star),\n"
             "then prints out a batch file to wasm them all\n"
             "and add the resulting .bwd files to the MW2.PRJ in the given directory.\n"
             "Option: -t    generate .mwm file instead of adding to project file.\n\n");
        if (argc - i + 1 < 2)
            emit("Error: World to strip has not been specified.\n");
        if (argc - i + 1 < 3)
            emit("Error: Directory of .prj file to add to has not been specified.\n");
        fprintf(stderr, "Native port additions:\n"
                        "  -x        build the .mwm directly (runs wasm, implies -t)\n"
                        "  -w path   wasm executable to use with -x\n");
        return 1;
    }
    snprintf(mdir, sizeof mdir, "%s", argv[i]);
    snprintf(projdir, sizeof projdir, "%s", argv[i + 1]);
    snprintf(prjpath, sizeof prjpath, "%s\\mw2.prj", projdir);
    f = dos_fopen(prjpath, "r");
    if (!f) {
        emit("Error: can't open project file %s.\n", prjpath);
        fprintf(stderr, "Error: can't open project file %s.\n", prjpath);
        return 1;
    }
    fclose(f);

    /* the world's base name is the last component of the mission dir */
    strcpy(tmp, mdir);
    if (dir_part(tmp) == NULL)
        tmp[0] = 0;
    snprintf(names[nnames++], sizeof names[0], "%s", mdir + strlen(tmp));
    emit("rem Input Mission Directory: %s\n", mdir);

    for (i = 0; i < nnames; i++) {
        snprintf(path, sizeof path, "%s\\%s", mdir, names[i]);
        if (strchr(names[i], '.') == NULL)
            strcat(path, ".wld");
        f = dos_fopen(path, "r");
        if (!f) {
            emit("Error: Couldn't open input file \"%s\"\n", path);
            fprintf(stderr, "Error: Couldn't open input file \"%s\"\n", path);
            return 1;
        }
        scan_includes(f);
    }

    /* the .mwm and its text files are named after the first four letters of
       the scenario file ("xxxxscn1"), not after the mission directory */
    scnbase[0] = 0;
    for (i = 0; i < nnames; i++)
        if (dos_strnicmp(names[i] + 4, "scn1", 4) == 0) {
            memcpy(scnbase, names[i], 4);
            scnbase[4] = 0;
        }
    if (scnbase[0] == 0)        /* (uninitialised in the original) */
        snprintf(scnbase, sizeof scnbase, "%.4s", names[0]);

    if (xmode) {
        if (!wasm)
            wasm = find_wasm(argv[0], wasmbuf, sizeof wasmbuf);
        return execute(mdir, projdir, wasm, scnbase);
    }

    if (tmode) {
        snprintf(mwm, sizeof mwm, "%s.mwm", scnbase);
        emit("del %s\n", mwm);
        emit("tar -cf %s\n", mwm);
        emit("if not exist %s goto done\n", mwm);
    }
    emit("@echo off\nrem Check input .wld file \nif exist %s\\%s.wld goto wld_ok \n"
         "  echo Error: can't open world file %s\\%s.wld \n  goto done \n:wld_ok \n \n"
         "rem Check output .prj file \nif exist %s goto prj_ok \n"
         "  echo Error: project file %s does not exist \n  goto done \n:prj_ok \ndel wasmerr.txt\n\n",
         mdir, names[0], mdir, names[0], prjpath, prjpath);
    if (tmode) {
        const char *n = scnbase;
        emit("if not exist %s\\%sname.txt echo error: %sname.txt does not exist\n", mdir, n, n);
        emit("if not exist %s\\%sname.txt goto done\n", mdir, n);
        emit("copy %s\\%sname.txt /y\n", mdir, n);
        emit("tar -rf %s %sname.txt\n", mwm, n);
        emit("del %sname.txt\n", n);
        emit("if not exist %s\\%sbrf0.txt echo error: %sbrf0.txt does not exist\n", mdir, n, n);
        emit("if not exist %s\\%sbrf0.txt goto done\n", mdir, n);
        emit("copy %s\\%sbrf0.txt . /y\n", mdir, n);
        emit("tar -rf %s %sbrf0.txt\n", mwm, n);
        emit("del %sbrf0.txt\n", n);
        emit("if exist %s\\%sbrf1.txt copy %s\\%sbrf1.txt . /y\n", mdir, n, mdir, n);
        emit("if exist %sbrf1.txt tar -rf %s %sbrf1.txt\n", n, mwm, n);
        emit("if exist %sbrf1.txt del %sbrf1.txt\n", n, n);
        emit("if exist %s\\%sbrf2.txt copy %s\\%sbrf2.txt . /y\n", mdir, n, mdir, n);
        emit("if exist %sbrf2.txt tar -rf %s %sbrf2.txt\n", n, mwm, n);
        emit("if exist %sbrf2.txt del %sbrf2.txt\n", n, n);
        emit("if not exist %s\\%slim0.txt echo error: %slim0.txt does not exist\n", mdir, n, n);
        emit("if not exist %s\\%slim0.txt goto done\n", mdir, n);
        emit("copy %s\\%slim0.txt . /y\n", mdir, n);
        emit("tar -rf %s %slim0.txt\n", mwm, n);
        emit("del %slim0.txt\n", n);
        emit("if not exist %s\\%slim1.txt echo error: %slim1.txt does not exist\n", mdir, n, n);
        emit("if not exist %s\\%slim1.txt goto done\n", mdir, n);
        emit("copy %s\\%slim1.txt . /y\n", mdir, n);
        emit("tar -rf %s %slim1.txt\n", mwm, n);
        emit("del %slim1.txt\n", n);
        emit("if exist %s\\%slim2.txt copy %s\\%slim2.txt . /y\n", mdir, n, mdir, n);
        emit("if exist %slim2.txt tar -rf %s %slim2.txt\n", n, mwm, n);
        emit("if exist %slim2.txt del %slim2.txt\n", n, n);
    }
    for (i = nnames - 1; i >= 0; i--) {
        char cmd[0x200];
        const char *n = names[i];
        if (tmode)
            snprintf(cmd, sizeof cmd, "tar -rf %s %s.bwd", mwm, n);
        else
            snprintf(cmd, sizeof cmd, "adddata /y %s.bwd %s BWD", n, prjpath);
        emit("copy %s\\%s.wld ___tmp.wld > nul\n"
             "wasm /p=%s ___tmp.wld %s.bwd >> wasmerr.txt \n"
             "if errorlevel 1 echo Error while wasm'ing %s.wld -- check wasmerr.txt\n"
             "if errorlevel 1 goto done\n"
             "if not exist %s.bwd echo Error while wasm'ing %s.wld -- check wasmerr.txt\n"
             "if not exist %s.bwd goto done\n"
             "%s\n"
             "rem move %s.bwd %s \n"
             "del  ___tmp.wld \n\n",
             mdir, n, projdir, n, n, n, n, n, cmd, n, projdir);
    }
    if (!tmode)
        emit("echo y | symbolgn %s BWD bwdtable.h c \nsymtable bwdtable \n"
             "adddata /y bwdtable.tbl %s TABL \necho ** \n"
             "echo Don't forget to save bwdtable.h and bwdtable.tbl.\n"
             "rem copy bwdtable.tbl j:\\fortknox\\newproj\\tabl \n"
             "rem copy bwdtable.h j:\\fortknox\\newproj\\tabl\\raw \n\n",
             prjpath, prjpath);
    for (i = nnames - 1; i >= 0; i--)
        emit("del %s.bwd\n", names[i]);
    if (tmode)
        emit("echo %s created\n", mwm);
    emit(":done\n");
    return 0;
}
