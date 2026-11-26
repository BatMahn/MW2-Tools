/*
 * campaign.c - Mercenaries campaign data blocks:
 *   campaign_begin / pilot_begin / tech_begin / light_begin / weather_begin
 *
 * Unlike the rest of WASM these blocks are read token by token straight
 * from the input stream (original 15f94), so line structure does not
 * matter and "quoted strings" may contain blanks.  Text blocks inside them
 * (news, contract, dossier) are read line by line again.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wasm.h"
#include "cmds.h"

/* the campaign parser reports its errors on stderr */
#define E_PRINTF(...) fprintf(stderr, __VA_ARGS__)

#define TOKMAX 0xff

/* 15f94: read one token; returns 0 at end of file */
static int token(WFILE *f, char *buf, int max)
{
    int c, i = 0, quote = 0;
    for (;;) {
        if (f->eof)
            break;
        c = w_getc(f);
        buf[0] = (char)c;
        if (!w_isspace((uint8_t)c))
            break;
    }
    if (!f->eof) {
        if (buf[0] == '"')
            quote = 1;
        else
            i = 1;
    }
    for (;;) {
        if (f->eof)
            break;
        c = w_getc(f);
        if (w_isspace((uint8_t)c) && !quote)
            break;
        if ((char)c == '"') {
            quote = !quote;
            continue;
        }
        buf[i++] = (char)c;
        if (i >= max - 1)
            break;
    }
    if (f->eof && i == 0)
        return 0;
    buf[i] = 0;
    if (quote)
        E_PRINTF("Error: String '%s' has missing quote.\n", buf);
    return 1;
}

/* 16170 */
static int32_t token_long(WFILE *f)
{
    char buf[0x110];
    if (!token(f, buf, TOKMAX)) {
        E_PRINTF("Error: Can't read LONG '%s'.\n", buf);
        return 0;
    }
    return (int32_t)w_strtol(buf, NULL, 10);
}

/* 160f8 */
static float token_float(WFILE *f)
{
    char buf[0x110];
    if (!token(f, buf, TOKMAX)) {
        E_PRINTF("Error: Can't read float '%s'.\n", buf);
        return 0.0f;
    }
    return (float)strtod(buf, NULL);
}

/* copy a name of at most <max> characters, error otherwise */
static int name_field(WFILE *f, uint32_t dst, size_t max, const char *err)
{
    char buf[0x110];
    if (!token(f, buf, TOKMAX))
        return 0;
    if (strlen(buf) > max) {
        E_PRINTF(err, buf);
        return 0;
    }
    strcpy(S(dst), buf);
    return 1;
}

/* 15e80: text block (news / contract / dossier) read line by line */
static int text_block(WFILE *f, uint32_t tagoff, uint32_t start, uint32_t *size)
{
    char buf[0x110], w[0x110];
    uint32_t p = start + 8;
    for (;;) {
        char *lp = buf;
        if (w_fgets(buf, 0xff, f) == NULL)
            return 0;
        get_word(&lp, w);
        if ((strcmp(w, "news_end") == 0 && tagoff == 0x4b) ||
            (strcmp(w, "contract_end") == 0 && tagoff == 0x4c) ||
            (strcmp(w, "dossier_end") == 0 && tagoff == 0x4d))
            break;
        strcpy(S(p), buf);
        p += (uint32_t)strlen(buf);
    }
    W8(p, 0);
    W32(start, R32(0x34740 + tagoff * 4));
    *size = (p + 1 - (start + 8) + 0x0b) & ~3u;
    W32(start + 4, *size);
    return 1;
}

/* list helpers ------------------------------------------------------ */

/* 161d8 / 164bc / 165f4 / 166e4 / 167d4: lists of names (+ numbers) */
static int name_list(WFILE *f, uint32_t start, uint32_t *size, const char *endtok,
                     uint32_t tag, int stride, int nlongs, const int *longoff, const char *err)
{
    char buf[0x110];
    uint32_t p = start + 8;
    for (;;) {
        int k;
        if (!token(f, buf, TOKMAX))
            return 0;
        if (strcmp(buf, endtok) == 0)
            break;
        if (strlen(buf) > 0x10) {
            E_PRINTF(err, buf);
            return 0;
        }
        strcpy(S(p), buf);
        for (k = 0; k < nlongs; k++)
            W32(p + (uint32_t)longoff[k], (uint32_t)token_long(f));
        p += (uint32_t)stride;
    }
    W32(start, tag);
    *size = (p + 0x0b - (start + 8)) & ~3u;
    W32(start + 4, *size);
    return 1;
}

/* 164bc: success / fail mission lists */
static int mission_list(WFILE *f, uint32_t start, uint32_t *size, int success)
{
    char buf[0x110];
    uint32_t p = start + 8;
    for (;;) {
        if (!token(f, buf, TOKMAX))
            return 0;
        if (strcmp(buf, "successmissionlist_end") == 0 && success)
            break;
        if (strcmp(buf, "failmissionlist_end") == 0 && !success)
            break;
        if (strlen(buf) > 0x10) {
            E_PRINTF("Error: Mission Name too long '%s' in Techlist.\n", buf);
            return 0;
        }
        strcpy(S(p), buf);
        p += 0x10;
    }
    W32(start, success ? tag2(0x70) : tag2(0x74));          /* SLST / FLST */
    *size = (p + 0x0b - (start + 8)) & ~3u;
    W32(start + 4, *size);
    return 1;
}

/* 162e8 / 163cc / 168f4: weapon / ammo / salvage weapon lists */
static int weapon_list(WFILE *f, uint32_t start, uint32_t *size, int kind)
{
    char buf[0x110];
    uint32_t p = start + 8;
    const char *endtok = kind == 0 ? "weaponlist_end" : kind == 1 ? "ammolist_end" : "salvageweapons_end";
    for (;;) {
        int v;
        if (!token(f, buf, TOKMAX))
            return 0;
        if (strcmp(buf, endtok) == 0)
            break;
        v = lookup(0x34f40, buf);
        if (kind == 2 && v == -1)
            v = lookup(0x35150, buf);
        if (v == -1) {
            if (kind == 2)
                E_PRINTF("Error: Unknown Weapon/ammo '%s'.\n", buf);
            else
                E_PRINTF("Error: Unknown Weapon.\n");
            if (kind != 2)
                W32(p, (uint32_t)v);
            return 0;
        }
        W32(p, (uint32_t)v);
        if (kind == 0) {
            W32(p + 4, (uint32_t)token_long(f));
            W32(p + 8, (uint32_t)token_long(f));
            p += 12;
        } else if (kind == 1) {
            W32(p + 4, (uint32_t)token_long(f));
            W32(p + 8, (uint32_t)token_long(f));
            W32(p + 12, (uint32_t)token_long(f));
            p += 16;
        } else {
            W32(p + 8, (uint32_t)token_long(f));
            W32(p + 4, (uint32_t)token_long(f));
            W32(p + 12, (uint32_t)token_long(f));
            p += 16;
        }
    }
    W32(start, kind == 0 ? tag2(0x5c) : kind == 1 ? tag2(0x7c) : tag2(0x68));   /* WNLT / AMMO / SWNL */
    *size = (p + 0x0b - (start + 8)) & ~3u;
    W32(start + 4, *size);
    return 1;
}

/* 16a04: equipment list */
static int equipment_list(WFILE *f, uint32_t start, uint32_t *size)
{
    static const char *names[] = { "engine", "heatsink", "doubleheatsink", "heatsink_upgrade",
        "heatsink_downgrade", "case", "jumpjets", "ferro_upgrade", "endo_upgrade",
        "armor_allocation", "masc" };
    char buf[0x110];
    uint32_t p = start + 8;
    for (;;) {
        int k;
        if (!token(f, buf, TOKMAX))
            return 0;
        if (strcmp(buf, "equipment_end") == 0)
            break;
        for (k = 0; k < 11; k++)
            if (strcmp(buf, names[k]) == 0)
                break;
        if (k == 0) {
            W32(p, 0);
            W32(p + 4, (uint32_t)token_long(f));
            W32(p + 8, (uint32_t)token_long(f));
            W32(p + 12, (uint32_t)token_long(f));
            W32(p + 16, (uint32_t)token_long(f));
        } else if (k < 11) {
            W32(p, (uint32_t)k);
            W32(p + 4, (uint32_t)token_long(f));
        } else {
            E_PRINTF("Error: Unknown Equipment '%s'.\n", buf);
        }
        p += 0x14;
    }
    W32(start, tag2(0x88));                                 /* EQUP */
    *size = (p + 0x0b - (start + 8)) & ~3u;
    W32(start + 4, *size);
    return 1;
}

/* 16d54: campaign_begin ... campaign_end -> CPGN */
void cmd_campaign(WFILE *in)
{
    static const int mech_off[2] = { 0x10, 0x14 };
    static const int salv_off[3] = { 0x14, 0x10, 0x18 };
    char buf[0x110];
    uint32_t start = curva();
    uint32_t p = start + 0xa0, n = 0;
    uint32_t s_mech = 0, s_weap = 0, s_ammo = 0, s_pilot = 0, s_tech = 0, s_smech = 0,
             s_sweap = 0, s_news = 0, s_equip = 0, s_contract = 0, s_fail = 0, s_succ = 0;
    int done = 0;

    while (!done) {
        if (!token(in, buf, TOKMAX))
            return;
        if (strcmp(buf, "campaign_end") == 0) {
            done = 1;
        } else if (strcmp(buf, "campaign") == 0) {
            W32(start + 8, (uint32_t)token_long(in));
        } else if (strcmp(buf, "year") == 0) {
            W32(start + 0x0c, (uint32_t)token_long(in));
        } else if (strcmp(buf, "month") == 0) {
            int v;
            if (!token(in, buf, TOKMAX))
                return;
            v = lookup(0x34ee0, buf);
            W32(start + 0x10, (uint32_t)v);
            if (v == -1)
                E_PRINTF("Unknown month '%s'\n", buf);
        } else if (strcmp(buf, "mission") == 0) {
            if (!name_field(in, start + 0x14, 0x10, "Error: Mission Name too Long '%s'.\n")) return;
        } else if (strcmp(buf, "skip") == 0) {
            if (!name_field(in, start + 0x74, 0x10, "Error: Skip Mission Name too Long '%s'.\n")) return;
        } else if (strcmp(buf, "newsflic") == 0) {
            if (!name_field(in, start + 0x24, 0x10, "Error: Newsflic Name too Long '%s'.\n")) return;
        } else if (strcmp(buf, "contractflic") == 0) {
            if (!name_field(in, start + 0x90, 0x10, "Error: contractflic Name too Long '%s'.\n")) return;
        } else if (strcmp(buf, "newsbmp") == 0) {
            if (!name_field(in, start + 0x34, 0x10, "Error: Newsbmp Name too Long '%s'.\n")) return;
        } else if (strcmp(buf, "starmap") == 0) {
            if (!name_field(in, start + 0x44, 0x10, "Error: Starmap Name too Long '%s'.\n")) return;
        } else if (strcmp(buf, "animflic") == 0) {
            if (!name_field(in, start + 0x54, 0x10, "Error: Animflic Name too Long '%s'.\n")) return;
        } else if (strcmp(buf, "successpay") == 0) {
            W32(start + 0x64, (uint32_t)token_long(in));
        } else if (strcmp(buf, "failpay") == 0) {
            W32(start + 0x68, (uint32_t)token_long(in));
        } else if (strcmp(buf, "score") == 0) {
            W32(start + 0x6c, (uint32_t)token_long(in));
        } else if (strcmp(buf, "upkeep") == 0) {
            W32(start + 0x70, (uint32_t)token_long(in));
        } else if (strcmp(buf, "targetpay") == 0) {
            W32(start + 0x84, (uint32_t)token_long(in));
        } else if (strcmp(buf, "bonuspay") == 0) {
            W32(start + 0x88, (uint32_t)token_long(in));
        } else if (strcmp(buf, "bountypay") == 0) {
            W32(start + 0x8c, (uint32_t)token_long(in));
        } else if (strcmp(buf, "failmissionlist_begin") == 0) {
            mission_list(in, p, &n, 0); s_fail = n; p += n;
        } else if (strcmp(buf, "successmissionlist_begin") == 0) {
            mission_list(in, p, &n, 1); s_succ = n; p += n;
        } else if (strcmp(buf, "mechlist_begin") == 0) {
            name_list(in, p, &n, "mechlist_end", tag2(0x58), 0x18, 2, mech_off,
                      "Error: Mech Name too long '%s' int Mechlist.\n");          /* MHLT */
            s_mech = n; p += n;
        } else if (strcmp(buf, "weaponlist_begin") == 0) {
            weapon_list(in, p, &n, 0); s_weap = n; p += n;
        } else if (strcmp(buf, "ammolist_begin") == 0) {
            weapon_list(in, p, &n, 1); s_ammo = n; p += n;
        } else if (strcmp(buf, "pilotlist_begin") == 0) {
            name_list(in, p, &n, "pilotlist_end", tag2(0x6c), 0x10, 0, NULL,
                      "Error: Pilot Name too long '%s' in Pilotlist.\n");         /* PTLT */
            s_pilot = n; p += n;
        } else if (strcmp(buf, "techlist_begin") == 0) {
            name_list(in, p, &n, "techlist_end", tag2(0x60), 0x10, 0, NULL,
                      "Error: Tech Name too long '%s' in Techlist.\n");           /* THLT */
            s_tech = n; p += n;
        } else if (strcmp(buf, "salvagemechs_begin") == 0) {
            name_list(in, p, &n, "salvagemechs_end", tag2(0x64), 0x1c, 3, salv_off,
                      "Error: Mech Name too long '%s' in SalvageMechlist.\n");    /* SMHL */
            s_smech = n; p += n;
        } else if (strcmp(buf, "salvageweapons_begin") == 0) {
            weapon_list(in, p, &n, 2); s_sweap = n; p += n;
        } else if (strcmp(buf, "equipment_begin") == 0) {
            equipment_list(in, p, &n); s_equip = n; p += n;
        } else if (strcmp(buf, "news_begin") == 0) {
            text_block(in, 0x4b, p, &n); s_news = n; p += n;
        } else if (strcmp(buf, "contract_begin") == 0) {
            text_block(in, 0x4c, p, &n); s_contract = n; p += n;
        } else {
            E_PRINTF("Error: Unknown command '%s' in Campaign Chunk.\n", buf);
            return;
        }
    }
    {
        uint32_t size = (s_mech + s_weap + s_ammo + s_pilot + s_tech + s_smech + s_sweap +
                         s_equip + s_news + s_contract + s_fail + s_succ + 0xa3) & ~3u;
        W32(start, tag2(0x40));                             /* CPGN */
        W32(start + 4, size);
        chunk_max((int32_t)size);
        advance((int32_t)size);
    }
}

/* shared part of pilot_begin / tech_begin */
static int person(WFILE *in, int is_tech)
{
    char buf[0x110];
    uint32_t start = curva();
    uint32_t dossier = start + 0x5c, dsize = 0, total = 0;
    for (;;) {
        if (!token(in, buf, TOKMAX))
            return 0;
        if (strcmp(buf, is_tech ? "tech_end" : "pilot_end") == 0)
            break;
        if (strcmp(buf, "name") == 0) {
            if (!token(in, buf, TOKMAX))
                return 0;
            if (strlen(buf) > 0x20) {
                E_PRINTF(is_tech ? "Error: Tech Name too Long '%s'.\n" : "Error: Pilot Name too Long '%s'.\n", buf);
                return 0;
            }
            strcpy(S(start + 8), buf);
        } else if (strcmp(buf, "chassis") == 0) {
            if (!name_field(in, start + 0x3c, 0x10, "Error: Chassis too Long '%s'.\n")) return 0;
        } else if (strcmp(buf, "config") == 0) {
            if (!name_field(in, start + 0x4c, 0x10, "Error: Config too Long '%s'.\n")) return 0;
        } else if (strcmp(buf, "wage") == 0) {
            int32_t v = token_long(in);
            W32(start + 0x38, is_tech ? (uint32_t)v : (uint32_t)(int32_t)(int16_t)v);
        } else if (strcmp(buf, "gunnery") == 0) {
            W16(start + 0x28, (uint32_t)token_long(in));
        } else if (strcmp(buf, "rubberband_range") == 0) {
            W16(start + 0x2a, (uint32_t)token_long(in));
        } else if (strcmp(buf, "sleep_range") == 0) {
            W16(start + 0x2c, (uint32_t)token_long(in));
        } else if (strcmp(buf, "target_range") == 0) {
            W16(start + 0x2e, (uint32_t)token_long(in));
        } else if (strcmp(buf, "pilot_skill") == 0) {
            W16(start + 0x30, (uint32_t)token_long(in));
        } else if (strcmp(buf, "mech_affil") == 0) {
            W16(start + 0x32, (uint32_t)token_long(in));
        } else if (strcmp(buf, "personality") == 0) {
            W16(start + 0x34, (uint32_t)token_long(in));
        } else if (strcmp(buf, "voice_id") == 0) {
            W16(start + 0x36, (uint32_t)token_long(in));
        } else if (strcmp(buf, "dossier_begin") == 0) {
            text_block(in, 0x4d, dossier, &dsize);
            if (is_tech) {
                dossier += dsize;
                total += dsize;
            }
        } else {
            if (is_tech)
                E_PRINTF("Error: Unknown command '%s' in Tech Chunk.\n", buf);
            else
                E_PRINTF("Error: Unknown command '%s' in Pilot Chunk.\n", buf);
            return 0;
        }
    }
    {
        uint32_t size = ((is_tech ? total : dsize) + 0x5f) & ~3u;
        W32(start, is_tech ? tag2(0x48) : tag2(0x44));      /* TECH / PILT */
        W32(start + 4, size);
        chunk_max((int32_t)size);
        advance((int32_t)size);
    }
    return 1;
}

void cmd_pilot(WFILE *in) { person(in, 0); }   /* 17754 */
void cmd_tech(WFILE *in)  { person(in, 1); }   /* 17bb0 */

/* 17fa0: light_begin ... light_end -> MLIT */
void cmd_light(WFILE *in)
{
    char buf[0x110];
    uint32_t start = curva();
    for (;;) {
        if (!token(in, buf, TOKMAX))
            return;
        if (strcmp(buf, "light_end") == 0)
            break;
        if (strcmp(buf, "position") == 0) {
            W32(start + 8, (uint32_t)token_long(in));
            W32(start + 0x0c, (uint32_t)token_long(in));
            W32(start + 0x10, (uint32_t)token_long(in));
        } else if (strcmp(buf, "radius") == 0) {
            W32(start + 0x14, (uint32_t)token_long(in));
        } else {
            E_PRINTF("Error: Unknown command '%s' in Light Chunk.\n", buf);
            return;
        }
    }
    W32(start, tag2(0x80));                                 /* MLIT */
    W32(start + 4, 0x18);
    chunk_max(0x18);
    advance(0x18);
}

/* 18140: weather_begin ... weather_end -> WTHR (0x950 bytes) */
void cmd_weather(WFILE *in)
{
    char buf[0x110];
    uint32_t start = curva();
    uint32_t top = start + 8;
    uint32_t patch = 0;
    int depth = 0, pnum = 0;
    int32_t counts[10];
    int done = 0;

    memset(M(top), 0, 0x948);
    memset(counts, 0, sizeof counts);

#define IN_PATCH (depth != 0 && patch != 0)
#define NEED_PATCH(what) if (!IN_PATCH) { E_PRINTF("Error: " what " without patch_begin.\n"); return; }

    while (!done) {
        if (!token(in, buf, TOKMAX))
            return;
        if (strcmp(buf, "weather_end") == 0) {
            if (IN_PATCH) {
                E_PRINTF("Error: Missing patch_end.\n");
                return;
            }
            done = 1;
        } else if (strcmp(buf, "patch_begin") == 0) {
            pnum = token_long(in);
            if (pnum < 0 || pnum > 8) {
                E_PRINTF("Error: Patch %d number error.\n", pnum);
                return;
            }
            depth++;
            patch = start + (uint32_t)pnum * 0xf4 + 0xbc;
        } else if (strcmp(buf, "patch_end") == 0) {
            depth--;
            patch = 0;
            if (pnum < 8)
                W8(start + 0x0e, R8(start + 0x0e) | (1u << pnum));
            else if (pnum == 8)
                W8(start + 0x0f, R8(start + 0x0f) | 1u);
        } else if (strcmp(buf, "type") == 0) {
            if (!token(in, buf, TOKMAX))
                return;
            W32(IN_PATCH ? patch : top, (uint32_t)lookup(0x34e30, buf));
        } else if (strcmp(buf, "random_percentage") == 0) {
            if (!IN_PATCH) {
                W8(start + 0x0c, R8(start + 0x0c) | 2);
                W32(start + 0x90, (uint32_t)token_long(in));
            } else {
                W8(patch + 5, R8(patch + 5) | 1);
                W32(patch + 0xbc, (uint32_t)token_long(in));
            }
        } else if (strcmp(buf, "random_max") == 0) {
            int k;
            if (!IN_PATCH) {
                W8(start + 0x0c, R8(start + 0x0c) | 2);
                for (k = 0; k < 3; k++) W32(start + 0xa0 + (uint32_t)k * 4, (uint32_t)token_long(in));
            } else {
                W8(patch + 5, R8(patch + 5) | 1);
                for (k = 0; k < 3; k++) W32(patch + 0xcc + (uint32_t)k * 4, (uint32_t)token_long(in));
            }
        } else if (strcmp(buf, "random_min") == 0) {
            int k;
            if (!IN_PATCH) {
                W8(start + 0x0c, R8(start + 0x0c) | 2);
                for (k = 0; k < 3; k++) W32(start + 0x94 + (uint32_t)k * 4, (uint32_t)token_long(in));
            } else {
                W8(patch + 5, R8(patch + 5) | 1);
                for (k = 0; k < 3; k++) W32(patch + 0xc0 + (uint32_t)k * 4, (uint32_t)token_long(in));
            }
        } else if (strcmp(buf, "parsec") == 0) {
            if (!IN_PATCH) {
                W8(start + 0x0c, R8(start + 0x0c) | 4);
                W32(start + 0xb8, (uint32_t)token_long(in));
            } else {
                W8(patch + 4, R8(patch + 4) | 0x80);
                W32(patch + 0xb8, (uint32_t)token_long(in));
            }
        } else if (strcmp(buf, "velocity") == 0) {
            int k;
            if (!IN_PATCH) {
                W8(start + 0x0c, R8(start + 0x0c) | 8);
                for (k = 0; k < 3; k++) W32(start + 0xac + (uint32_t)k * 4, (uint32_t)token_long(in));
            } else {
                W8(patch + 4, R8(patch + 4) | 0x40);
                for (k = 0; k < 3; k++) W32(patch + 0xac + (uint32_t)k * 4, (uint32_t)token_long(in));
            }
        } else if (strcmp(buf, "color") == 0) {
            if (!IN_PATCH) {
                W8(start + 0x0c, R8(start + 0x0c) | 1);
                if (counts[9] < 0x20) {
                    W32(start + 0x10 + (uint32_t)counts[9] * 4, (uint32_t)token_long(in));
                    counts[9]++;
                }
            } else {
                W8(patch + 4, R8(patch + 4) | 4);
                if (counts[pnum] < 0x20) {
                    W32(patch + 0x18 + (uint32_t)counts[pnum] * 4, (uint32_t)token_long(in));
                    counts[pnum]++;
                }
            }
        } else if (strcmp(buf, "colorscale") == 0) {
            int32_t hi = token_long(in), lo = token_long(in), v;
            if (hi < lo) { int32_t t = hi; hi = lo; lo = t; }
            if (hi < 0 || hi > 0xff) {
                E_PRINTF("Error: hi color is out of range in colorscale\n");
                return;
            }
            if (lo < 0 || lo > 0xff) {
                E_PRINTF("Error: lo color is out of range in colorscale\n");
                return;
            }
            for (v = lo; v <= hi; v++) {
                if (!IN_PATCH) {
                    W8(start + 0x0c, R8(start + 0x0c) | 1);
                    if (counts[9] < 0x20) {
                        W32(start + 0x10 + (uint32_t)counts[9] * 4, (uint32_t)v);
                        counts[9]++;
                    }
                } else {
                    W8(patch + 4, R8(patch + 4) | 4);
                    if (counts[pnum] < 0x20) {
                        W32(patch + 0x18 + (uint32_t)counts[pnum] * 4, (uint32_t)v);
                        counts[pnum]++;
                    }
                }
            }
        } else if (strcmp(buf, "placement") == 0) {
            NEED_PATCH("placement");
            if (!token(in, buf, TOKMAX))
                return;
            W8(patch + 4, R8(patch + 4) | 1);
            W32(patch + 8, (uint32_t)lookup(0x34e60, buf));
        } else if (strcmp(buf, "position") == 0) {
            NEED_PATCH("position");
            W8(patch + 4, R8(patch + 4) | 2);
            W32(patch + 0x0c, (uint32_t)token_long(in));
            W32(patch + 0x10, (uint32_t)token_long(in));
            W32(patch + 0x14, (uint32_t)token_long(in));
        } else if (strcmp(buf, "death") == 0) {
            NEED_PATCH("death");
            if (!token(in, buf, TOKMAX))
                return;
            W8(patch + 4, R8(patch + 4) | 8);
            W32(patch + 0x98, (uint32_t)lookup(0x34e70, buf));
        } else if (strcmp(buf, "lifetime") == 0) {
            float fv;
            uint32_t bits;
            NEED_PATCH("lifetime");
            fv = (float)token_long(in);
            memcpy(&bits, &fv, 4);
            W32(patch + 0xa0, bits);
        } else if (strcmp(buf, "distance") == 0) {
            float fv;
            uint32_t bits;
            NEED_PATCH("distance");
            fv = token_float(in);
            memcpy(&bits, &fv, 4);
            W32(patch + 0xa0, bits);
        } else if (strcmp(buf, "colordef") == 0) {
            NEED_PATCH("colordef");
            if (!token(in, buf, TOKMAX))
                return;
            W8(patch + 4, R8(patch + 4) | 0x10);
            W32(patch + 0xa8, (uint32_t)lookup(0x34e88, buf));
        } else if (strcmp(buf, "distancetype") == 0) {
            NEED_PATCH("distancetype");
            if (!token(in, buf, TOKMAX))
                return;
            W8(patch + 4, R8(patch + 4) | 0x20);
            W32(patch + 0xa8, (uint32_t)lookup(0x34e98, buf));
        } else if (strcmp(buf, "volume_max") == 0) {
            int k;
            NEED_PATCH("volume_max");
            W8(patch + 5, R8(patch + 5) | 2);
            for (k = 0; k < 3; k++) W32(patch + 0xe4 + (uint32_t)k * 4, (uint32_t)token_long(in));
        } else if (strcmp(buf, "volume_min") == 0) {
            int k;
            NEED_PATCH("volume_min");
            W8(patch + 5, R8(patch + 5) | 2);
            for (k = 0; k < 3; k++) W32(patch + 0xd8 + (uint32_t)k * 4, (uint32_t)token_long(in));
        } else if (strcmp(buf, "shape") == 0) {
            NEED_PATCH("shape");
            if (!token(in, buf, TOKMAX))
                return;
            W8(patch + 5, R8(patch + 5) | 4);
            W32(patch + 0xf0, (uint32_t)lookup(0x34ec0, buf));
        } else {
            E_PRINTF("Error: Unknown command '%s' in Weather Chunk.\n", buf);
            return;
        }
    }
#undef NEED_PATCH
#undef IN_PATCH
    W32(start, tag2(0x78));                                 /* WTHR */
    W32(start + 4, 0x950);
    chunk_max(0x950);
    advance(0x950);
}
