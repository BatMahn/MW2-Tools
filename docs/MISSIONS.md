# How Mercenaries missions ("levels") work

This document explains how *MechWarrior 2: Mercenaries* puts a mission
together: where the four-letter mission codes come from, how a mission is
loaded, what decides the planet's look and physics, and how the career
chains missions into campaigns. It covers the DOS version on the CD.

Sources:

* the files on the CD (`MW2.PRJ`, `\MISSIONS\*.MWM`, `\TOOLS`,
  `SKYGND.PAR`, and `MW2DOC.HTM` from the Activision scenario guide);
* the decompiled WASM in this repository;
* disassembly of the DOS sim `MW2.EXE` and shell `MW2SHELL.EXE`.
  Addresses below are virtual addresses in those executables.

Statements marked *(observed)* are patterns in the retail data where the
code that relies on them hasn't been traced.

Contents:

1. [Mission codes and file names](#1-mission-codes-and-file-names)
2. [What a mission is made of](#2-what-a-mission-is-made-of)
3. [The planet: physics, time of day and palette](#3-the-planet-physics-time-of-day-and-palette)
4. [How the career strings missions together](#4-how-the-career-strings-missions-together)
5. [Random contracts and Instant Action](#5-random-contracts-and-instant-action)
6. [Multiplayer missions (.MWM)](#6-multiplayer-missions-mwm)
7. [Making your own mission](#7-making-your-own-mission)
8. [Appendix A: every campaign world](#appendix-a-every-campaign-world)
9. [Appendix B: every contract](#appendix-b-every-contract)

---

## 1. Mission codes and file names

Every file of a mission has an 8-character name. **The first four
characters are the mission code; the last four are the file type.**

```
mcc1 scn1      mcc1 = the mission code
^^^^ ^^^^      scn1 = the file type: scenario, first of its kind
```

The mission code is just a label chosen by the designer, and the game never
works out a planet from it. Activision's guide says MechWarrior 2 used
colour codenames ("mission brown" → `brow`). In Mercenaries the codes
are short for the campaign, with a digit for the mission number:

| Code | Campaign / planet (from the briefing text) |
|---|---|
| `tra1`–`tra4` | Hanson's Roughriders training, Venaria |
| `mcc1`–`mcc7` | Federated Commonwealth campaign, Proserpina |
| `bet1`–`bet5` | Draconis Combine counter-insurgency, Galedon V |
| `iva1`–`iva5` | Draconis Combine deep strike, New Ivaarsen |
| `spa1`–`spa3` | Free Rasalhague Republic (FRR) ice-ship escort, in space near Liezen |
| `gra1`–`gra5` | Draconis Combine search and destroy, Gravenhague |
| `sol1`–`sol6` | Solaris VII championship |
| `sig1`–`sig4` | FRR periphery raid, Sigurd |
| `wol1`–`wol5` | Wolcott |
| `out1`–`out4` | Draconis Combine deep strike, Last Frontier |
| `lut1`–`lut6` | Defence of Luthien (the finale) |
| `big1` `buz1` `dom1` `dou1` `dow2` `med1` `mou1` `myb1` `rec1` `rec2` `rev1` `rog1` `sur1` `wou1` | one-off contracts (`masNcam1` contracts) on Engadin, Harvest, Woton, Pitkin, an undisclosed world, Kelenfold, Rasalhague, Meachom, Rasalhague, Bryceland, New Caledonia, Rasalhague, New Oslo and Unzmarkt |
| `ran0`–`ran9`, `mis0`–`mis9` | random contracts and their templates (section 5) |
| `fre1`–`freb`, `bas1`–`bas5`, `kin1`, `fal1`, `avo1` | multiplayer missions: free-for-all, base war, king of the mountain, fall down, avoid (section 6) |

The planet *name* only appears in the briefing text (`xxxxBRF1`,
"Planet: Proserpina"). The planet's *behaviour* comes from the planet
file `xxxxPLT1` (section 3).

### File types

These come from the scenario guide plus the retail data. `#` is a digit.

| Suffix | Contents |
|---|---|
| `SCN1` | Scenario, the top-level file the sim loads. It includes everything else, and holds the alliances, stars and mission tables (objectives). |
| `BRF1` `BRF2` | Briefing text shown by the shell. BRF2 holds recommended 'Mechs and the Instant Action planet text. |
| `DBFS` `DBFF` | Debriefing text for success and failure. |
| `CAM1` (`CAM2`…) | Campaign contract: the career's link to this mission (section 4). |
| `WLD1` | World: places the area files with `block_xform` and includes them. |
| `ARE#` | Area: the actual geometry, animations and tasks. |
| `PLT1` | Planet: gravity, temperature, light, time of day, luma table, palette, map. |
| `MAP1` | Terrain, sky and ground textures, laid over the general `mw2_map1`. |
| `FRM1` | Mission-specific formations, laid over the general `formatns`. |
| `USR#` `ENS#` `TAN#` `ENH#` `ENT#` `END#` | Gamepiece specs for friendly stars, enemy stars, tanks, helicopters, turrets and dropships. `userstar` is the player's star. |
| `ST#1` | Start point of star `#` (`st01` = the player). |
| `NAV#` `GOU#` `GOE#` `LVE#` `LV#1` | Navpoints: visible, hidden player goto, enemy goto, leave area (warning and fail radius). |
| `SMO1` `SCRI` | Smoke and light objects; scrounge (ground clutter). |
| `NAME` `BRF0` `LIM#` (`.txt`) | Multiplayer only: name, briefings and team limits (section 6). |

A few names don't follow the scheme. Shared files such as `formatns`,
`mw2_map1`, `mw2_sht1`, `mw2_xpl1` and `userstar` are used by every
mission. Palette files use their own code (section 3.3).

## 2. What a mission is made of

The sim loads **one** file, the scenario (`xxxxSCN1`). Everything else
comes in through `include` lines, which become `INCL` chunks in the BWD:

```
mcc1scn1 ─┬─ mcc1brf1, mcc1brf2, mcc1dbff, mcc1dbfs, formatns
          ├─ mcc1wld1 ─┬─ mcc1are1 … mcc1are6   (each after a BLKX placement)
          │            └─ mcc1smo1
          ├─ userstar, mcc1usr1/2, mcc1tan1, mcc1ens1 … ens6
          ├─ mcc1plt1 ─┬─ br0fpal1            (palette)
          │            └─ mcc1map1
          ├─ mcc1map1, mw2_sht1, mw2_xpl1
          └─ mcc1st01 … st91, nav1…4, gou1…5, lve1/2
```

An `INCL` chunk stores a 16-bit id and the file name:

| id | Meaning |
|---|---|
| ≥ 0 | Resource number in the BWD table of `MW2.PRJ` (fast path). WASM writes it when the name is in the project. |
| `-1` (`0xffff`) | Look the name up in `MW2.PRJ` when the mission loads. |
| `-2` (`0xfffe`) | Not in the project: load `NAME.BWD` from disk or from the mission's `.MWM`. |

Every file is loaded once, even if several files include it. When a chunk
appears more than once, the later one wins: for example `mcc1map1`
overrides `mw2_map1`. That is why the order of includes in the scenario
matters.

## 3. The planet: physics, time of day and palette

Everything about the "planet" a mission takes place on is in **one file,
`xxxxPLT1`**, plus the palette file it includes. Two missions on the same
world can have different planet files: `mcc2` (Proserpina at night) and
`mcc1` (Proserpina in daytime fog) are the same planet but look and behave
differently.

### 3.1 Physics (`planet`, `planet2`, `planet3` → PLNT chunk)

| Offset | WLD keyword field | Notes |
|---|---|---|
| +0x08 | gravity | 16.16 fixed point, in g. It also affects top speed and how far shots drop. |
| +0x10 | days_in_year | Day counter wraps at this value. |
| +0x14 | seconds_in_day | Length of a day. 0 is treated as 1. |
| +0x18 / +0x1c | tilt, circumference | |
| +0x24 | mean_temp (°C) | Heat dissipation. The scenario guide says below −30 is faster and above 50 slower. Most retail worlds use −101. |
| +0x28 / +0x2c / +0x30 | max jump height, max and min terrain height (cm) | |
| +0x34 | friction | 16.16. Steepest slope a 'Mech can climb. |
| +0x38 | can_eject | |
| +0x3c–0x4c | planet3 flags | Reverse damage shade, no light shifting, hide sky, hide ground, hide horizon. |

Instant Action and multiplayer setups can override gravity, temperature
and time of day from the shell's game settings (sim 0x61412, 0x6145e,
0x61684). This happens when the shell's game-settings record is present.

### 3.2 Time of day (`now` → INIT chunk)

The scenario guide documents `now <now_in_day> <now_in_year>` in seconds.
**Mercenaries uses the first value as a day-part index instead:**

| `now` | Day part | Clock is set to | Palette group used |
|---|---|---|---|
| 0 | dawn | 05:00 | dusk (`…DU`) |
| 1 | day | 07:00 | day (`…DA`) |
| 2 | dusk | 17:00 | dusk (`…DU`) |
| 3 | night | 19:00 | night (`…NI`) |
| −1 | keep the current clock | | |

How this works in the sim (0x15280, 0x15324, 0x15418):

* An hour is `seconds_in_day / 24`. The day parts start at hours 5, 7,
  17 and 19.
* `now` sets the clock to the start of its day part.
* The clock then runs at about one game second per real second (the sim
  timer has 182 ticks per second). Every 10 seconds the sim works out the
  current day part again. When it changes, the sim fades to that part's
  palette group over 15–20 seconds. The table at 0xa7d58 gives the group
  and the fade length for each day part.
* Almost every retail planet sets `seconds_in_day` to 1,000,000, which
  makes an hour about 11.5 real hours. The time of day is effectively
  fixed. The exceptions are `iva3` and `iva5`, with 5,000-second days: an
  hour is about 3½ minutes, so dawn turns into day after about 7 minutes.
  `tra2` uses 100,000 seconds.

The `light`, `ambient` and `shadedist` values in the same file are chosen to
match the day part. The sun is east at dawn and west at dusk, and night
planets use low ambient light with a short shade distance. The sim doesn't
derive these from `now`.

### 3.3 Palette files and palette codes

The planet file includes one palette file, named with a **palette code**
instead of a mission code:

```
br 0 f pal1
^^ ^ ^
|  | +-- n = normal, f = fog, t = third variant (only br0t, used by mcc3)
|  +---- variant digit (0, or 1 when the colours belong to one mission)
+------- two-letter colour family
```

The palette file is a `palette_grp` line for each group (`day`, `dusk`,
`night`, `ir`), with four palettes each (standard, explosion, flash,
smoke). It ends with a `palette_misc` line (black for the startup fade,
red for heavy damage, cockpit, alternate). The palettes themselves are PAL
resources in `MW2.PRJ`, named

```
BROW 0 F DA      colour family (4 letters) + variant + n/f/t + day part
```

where the day part is `DA` (day), `DU` (dusk, also used at dawn) or `NI`
(night). The retail palette files:

| Palette file | PAL family | Day / dusk / night | IR palette | Used by |
|---|---|---|---|---|
| `br0npal1` | `BROW0N` (brown) | DA / DU / NI | IRCOOL | mcc2, dom1, myb1, rog1, sig1–4 |
| `br0fpal1` | `BROW0F` (brown, fog) | DA / DU / NI | IRCOOLF | mcc1, mcc4, mcc6, mcc7 |
| `br0tpal1` | `BROW0T` | DA in every slot | IRCOOLF | mcc3 |
| `cy0npal1` | `CITY0N` (city) | DA / DU / NI | IRCOOL | bet1–5 |
| `fi0fpal1` | `FIRE0F` (fire, fog) | DU in every slot | IRHOTF | lut3, lut4, lut6 |
| `gr0npal1` | `GREE0N` (green) | DA / DU / NI | IRCOOL | out1–4 |
| `gy0fpal1` `gy0npal1` | `GREY0F/N` (grey) | DA / DU / NI | IRCOOL(F) | `gy0n`: dou1 |
| `ib0fpal1` | `ICEB0F` (ice blue, fog) | DA / DU / NI | IRCOLDF | iva1–5, rec1, rec2 |
| `m50npal1` | `MCC50N` | DU in every slot | IRHOT | mcc5 |
| `ol0fpal1` `ol0npal1` | `OLIV0F/N` (olive) | DA / DU / NI | IRCOOL(F) | `ol0n`: big1, lut1, lut2, lut5 |
| `pr0npal1` | `PURP0N` (purple) | DA / DU / NI | IRCOOL | buz1, mou1 |
| `ra0fpal1` `ra0npal1` | `REDA0F/N` (red) | DA / DU / NI | IRHOT(F) | `ra0f`: sur1; `ra0n`: dow2 |
| `s10npal1` `s20npal1` | `SOL10N`, `SOL20N` | DA in every slot | IRCOOL | sol1; sol2, sol3, sol5, sol6 |
| `sp0npal1` | `SPAC0N` (space) | NI in every slot | IRCOLD | spa1–3 |
| `t10npal1` `t30npal1` | `TRA10N`, `TRA30N` | DA or NI in every slot | IRHOT | tra1, tra2, tra4; tra3, sol4 |
| `ta0npal1` | `TANA0N` (tan A) | DA / DU / NI | SUPEREYE | rev1 |
| `tb0fpal1` `tb0npal1` | `TANB0F/N` (tan B) | DA / DU / NI | IRHOT(F) | `tb0f`: med1, wou1; `tb0n`: gra1–5 |
| `w10fpal1` | `WOL10F` | DA in every slot | IRCOOLF | wol1–5 |
| `yl0fpal1` `yl0npal1` | `YELL0F/N` (yellow) | DA / DU / NI | IRHOT(F) | — (multiplayer missions) |

*(observed)* Fog palettes are paired with `…F` infrared palettes and with the `fog` luma table (`luma
fog` in the planet file). Single-palette files (`br0t`, `fi0f`, `m50n`,
`s10n`, `s20n`, `sp0n`, `t10n`, `t30n`, `w10f`) look the same at every
time of day.

### 3.4 SKYGND.PAR

`MERCS\SKYGND.PAR` holds per-mission renderer settings: global intensity,
ground tile size and step, maximum ground distance, shadow table and
ground clip distances. When a mission starts (0x1c4c7 → 0x49cc4), the sim
reads the file line by line and looks for `mission=<code>`, matched against
the first four characters of the scenario name. A matching line sets the
values. If the file is missing, built-in defaults are used.

The file has an entry for every campaign and multiplayer code. The
`dawn`, `day`, `dusk`, `night` and `…fog` lines at the top (repeated three
times) are presets the designers copied from. The values follow the time of
day: about 70 at dawn and dusk, 40 by day, 50 at night, and 130 with
shadow table 15 for fog worlds.

## 4. How the career strings missions together

The career never refers to a scenario directly. It moves between
**contracts**: BWD files holding one `CPGN` chunk, written with
`campaign_begin … campaign_end`. They are usually named `xxxxCAM1`. See
`wasm/src/campaign.c` for the full syntax. The important fields:

| Keyword | CPGN offset | Meaning |
|---|---|---|
| `campaign` | +0x08 | Contract type (see below). |
| `year`, `month` | +0x0c, +0x10 | In-game date (`Jan` = 0). |
| `mission` | +0x14 | The scenario to fly, e.g. `mcc1scn1`. |
| `newsflic`, `newsbmp`, `starmap`, `animflic`, `contractflic` | +0x24 … +0x90 | Shell media. In the retail data `newsflic` holds the briefing name, and `contractflic` holds the employer logo set (`fedcom`, `draconis`, `freerass`, `comstar`). |
| `successpay`, `failpay`, `score`, `upkeep`, `targetpay`, `bonuspay`, `bountypay` | +0x64 … +0x8c | Money. |
| `skip` | +0x74 | Another contract. In retail it is the last contract of the same chain, `death`, or the contract itself. *(observed)* |
| `successmissionlist` / `failmissionlist` | SLST / FLST | Contracts that follow a success or failure. `DEATH` ends the career. |
| `mechlist`, `weaponlist`, `ammolist`, `pilotlist`, `techlist`, `salvagemechs`, `salvageweapons`, `equipment` | MHLT … | What the market and hiring hall offer, and the salvage. |
| `news`, `contract` | NEWS, CTNT | Text shown in the shell. |

Contract types *(observed in the retail data)*:

| Type | Used for |
|---|---|
| 3 | Start of a career: `camp` (normal career), `novice` and `demo`. |
| 1 | A mission inside a campaign chain. It has one success and one failure contract, so the chain branches: failing `mcc1` sends you to `mcc5` instead of `mcc2`. |
| 2 | The last mission of a chain, or a standalone contract. It lists two or three contracts, which the shell offers as the next jobs. |
| 4 | The finale: `lut4` and `novice36`. |
| 0 | Leftover and test contracts. Most carry placeholder text and nothing links to them. |

The normal career starts with `camp`, which offers `tra1cam1`
(Roughriders training), `bet1cam1` (Draconis counter-insurgency) and
`ran1cam1` (a random contract). Each campaign ends with a type-2 contract
offering the next set. The `masNcam1` and `ranXcam1` contracts are
single-mission jobs in between. Everything ends at Luthien (`lut1cam1` →
`lut4cam1`). The `novice` career is a fixed list, `novice1` → `novice36`,
that plays the campaign missions in order.

## 5. Random contracts and Instant Action

`ranXcam1` contracts all point at `ran0scn1`. When you accept one, the shell
**generates the mission** (MW2SHELL 0x201b0, rebuilt in the Mercs port as
`src/mercsrmg.c`). Instant Action uses the same generator:

1. It picks a template, `misNscn1` or `misNscn2` from `\RMG`, for the
   contract's duty: search and destroy, defend or recon. The template
   decides how many objective areas the mission has (1 or 2).
2. It picks objective areas from the 26 objective sites in `\RMG`
   (`airport`, `base1`, …, `urbnspcl`). It fills the rest of a 24-area grid
   with scenery areas (`aaterra`, `abterra`, `black1`…`7`, `mesa1`…`9`,
   `city1`/`2`, `dunes`, `trancity`, `urbnruin`). Each area is a
   71,000 × 71,000 square, with 25,000 between squares.
3. It chooses **the planet and the terrain**. The shell has a table of 15
   planets (0xaff70). Each has an owner and a terrain:

   | Planet | Owner | Terrain |
   |---|---|---|
   | Glen Garry | Federated Commonwealth | `mcc1` |
   | Whittington | Federated Commonwealth | `iva1` |
   | Kansu | Federated Commonwealth | `sig1` |
   | Mississauga | Federated Commonwealth | `lut1` |
   | Woodstock | Federated Commonwealth | `bet1` |
   | Alegedi | Draconis Combine | `gra1` |
   | Tok Do | Draconis Combine | `out1` |
   | Lands End | Draconis Combine | `tra1` |
   | Corsica Nueva | Draconis Combine | `big1` |
   | Bad News | Draconis Combine | `rec2` |
   | Orestes | Free Rasalhague Republic | `sur1` |
   | Al Hillah | Free Rasalhague Republic | `dou1` |
   | Grumium | Free Rasalhague Republic | `dow2` |
   | Karbala | Free Rasalhague Republic | `myb1` |
   | Ueda | Free Rasalhague Republic | `rog1` |

   The terrain is a campaign mission code. The generated world includes
   **that mission's planet file**, `<terrain>plt1`. A random mission on
   Kansu therefore has Sigurd's gravity, light, time of day and palette.

   If the player picks a planet (Instant Action), that planet's owner and
   terrain are used. If not (random contracts), the generator draws the
   planet name, the owner and the terrain separately. The terrain comes
   from a list of 55 codes at 0xafe24: `mcc1`–`7`, `iva1`–`5`, `sig1`–`4`,
   `wol1`–`3`, `lut1`–`6`, `bet1`/`3`/`5`, `gra1`–`5`, `out1`–`4`,
   `tra1`–`4`, `big1`, `rec1`/`2`, `sur1`, `dou1`, `dow2`, `myb1`,
   `rog1`, `med1`, `rev1`, `mou1`, `dom1`, `wou1`, `buz1`. So in a random
   contract the planet name and the scenery don't match.
4. The employer is the planet's owner (defend) or one of the other two
   Inner Sphere factions. From 3050 the opponent is one of four Clans: Wolf,
   Smoke Jaguar, Ghost Bear or Jade Falcon. Enemy stars (`en01star`…) use
   'Mechs available in the contract year.
5. It writes the briefing, debriefings and contract text from templates in
   the shell, and installs the generated files as `ranNscn1`, `ranNwld1`,
   `misNareN`, `randnavN`, `enNNstar`, `ranNbrf1`, `ranNdbff`, `ranNdbfs`
   and `rndNcam1`.

## 6. Multiplayer missions (.MWM)

Files in `MERCS\MISSIONS\*.MWM` are tar archives, built by `stripwld -t` or
by `stripwld -x` in this port. Each holds a mission's BWDs plus text files.
The shell lists them for network games. Their codes are named after the
game type: `fre1`–`freb` free-for-all (top file `fre4all#`), `bas1`–`bas5`
base war (`basewar#`), `kin1` king of the mountain (`kingmntn`), `fal1`
fall down (`falldown`), `avo1` avoid (`avoid1`).

| File | Contents |
|---|---|
| `xxxxname.txt` | Mission name shown in the list. |
| `xxxxbrf0.txt` | General briefing. It uses shell text codes: `&l` line, `&R`/`&y` colour, `&N&1` tab, `&X` end, `&D 1 85` layout. |
| `xxxxbrf1.txt`, `xxxxbrf2.txt` | Briefing for team 1 and team 2. |
| `xxxxlim0.txt` | Game rules, e.g. `TEAM` and `MAXPLAYERS 8`. |
| `xxxxlim1.txt`, `xxxxlim2.txt` | Per-team restrictions, e.g. `CLAN` and `IS`. |

The archive's `.mwm` name and the text-file prefix are the four letters of
the scenario's `xxxxscn1` include. That is how STRIPWLD finds them (see
the README). These missions borrow campaign palette files directly. The
CD's DEM1 sample includes `w10fpal1` (Wolcott fog) and the multiplayer
missions use `br0n`, `cy0n`, `yl0n`, `sp1n` and so on.

## 7. Making your own mission

* Choose an unused four-letter code and name every file `code` + type.
  Keep the names to 8 characters: WASM and STRIPWLD truncate longer ones.
* For the planet, either:
  * include an existing planet file (`include mcc2plt1` gives you
    Proserpina at night); or
  * write your own `codePLT1.wld` with `planet`/`planet2`/`planet3`,
    `now 0..3`, `light`, `ambient`, `shadedist`, `luma standard|fog`,
    `view`, `horizon_map`, `hidden_text`, plus `include <palette file>`
    and `include codemap1`.
* Choose the palette file to match: a `…f` palette with `luma fog`, a
  `…n` palette with `luma standard`. Check that the palette file has all
  three day parts (table in 3.3) if you want a time of day other than the
  file's single look.
* `now` takes 0, 1, 2 or 3, not seconds. To make time pass, set
  `seconds_in_day` small (5,000 gives a day of about 1 hour 23 minutes).
* Add a `SKYGND.PAR` line for your code if you want renderer settings
  other than the defaults.
* Build with `stripwld -x <dir> <mercs dir>` or with `wasm` per file.

---

## Appendix A: every campaign world

From each `xxxxPLT1` in `MW2.PRJ`. *Time of day* is the `now` day part.
*SKYGND intensity* is the `globalintensity` from SKYGND.PAR.

| Code | Planet (from BRF1) | Gravity | Temp °C | Time of day | Palette file | Luma | SKYGND intensity |
|---|---|---|---|---|---|---|---|
| bet1 | Galedon V | 1.0 | 0 | dawn | cy0npal1 | standard | 70 |
| bet2 | Galedon V | 1.0 | 0 | night | cy0npal1 | standard | 50 |
| bet3 | Galedon V | 1.0 | 0 | day | cy0npal1 | standard | 60 |
| bet4 | Galedon V | 1.0 | 0 | night | cy0npal1 | standard | 50 |
| bet5 | Galedon V | 1.0 | 0 | day | cy0npal1 | standard | 60 |
| big1 | Engadin | 0.8 | -101 | night | ol0npal1 | standard | 50 |
| buz1 | Harvest | 0.8 | -101 | day | pr0npal1 | standard | 40 |
| dom1 | Woton | 0.8 | -101 | dusk | br0npal1 | standard | 70 |
| dou1 | Pitkin | 0.8 | -101 | night | gy0npal1 | standard | 50 |
| dow2 | Undisclosed | 0.8 | -101 | day | ra0npal1 | standard | 40 |
| gra1 | Gravenhague | 1.1 | 60 | dawn | tb0npal1 | standard | 70 |
| gra2 | Gravenhague | 1.1 | 60 | night | tb0npal1 | standard | 40 |
| gra3 | Gravenhague | 1.1 | 60 | dusk | tb0npal1 | standard | 70 |
| gra4 | Gravenhague | 1.1 | 60 | dusk | tb0npal1 | standard | 70 |
| gra5 | Gravenhague | 1.1 | 60 | night | tb0npal1 | standard | 50 |
| iva1 | New Ivaarsen | 0.8 | -101 | day | ib0fpal1 | fog | 130 |
| iva2 | New Ivaarsen | 0.8 | -101 | day | ib0fpal1 | fog | 130 |
| iva3 | New Ivaarsen | 0.8 | -101 | dawn (5000 s/day) | ib0fpal1 | fog | 130 |
| iva4 | New Ivaarsen | 0.8 | -101 | day | ib0fpal1 | fog | 130 |
| iva5 | New Ivaarsen | 0.8 | -50 | dawn (5000 s/day) | ib0fpal1 | fog | 130 |
| lut1 | Luthien | 1.0 | 0 | day | ol0npal1 | standard | 70 |
| lut2 | Luthien | 1.0 | 0 | day | ol0npal1 | standard | 40 |
| lut3 | Luthien | 1.0 | 0 | day | fi0fpal1 | fog | 130 |
| lut4 | Luthien | 1.0 | 0 | day | fi0fpal1 | fog | 130 |
| lut5 | Luthien | 1.0 | 0 | day | ol0npal1 | standard | 40 |
| lut6 | Luthien | 1.0 | 0 | day | fi0fpal1 | fog | 130 |
| mcc1 | Proserpina | 0.8 | 70 | day | br0fpal1 | fog | 130 |
| mcc2 | Proserpina | 0.8 | 0 | night | br0npal1 | standard | 50 |
| mcc3 | Proserpina | 1.2 | 70 | day | br0tpal1 | fog | 130 |
| mcc4 | Proserpina | 0.8 | 40 | dawn | br0fpal1 | fog | 70 |
| mcc5 | Proserpina | 0.8 | 0 | dawn | m50npal1 | standard | 70 |
| mcc6 | Proserpina | 1.2 | -101 | day | br0fpal1 | fog | 130 |
| mcc7 | Proserpina | 0.8 | 40 | dawn | br0fpal1 | fog | 130 |
| med1 | Kelenfold | 0.8 | -101 | day | tb0fpal1 | fog | 130 |
| mou1 | Rasalhague | 0.8 | -101 | dusk | pr0npal1 | standard | 70 |
| myb1 | Meachom | 0.8 | -101 | day | br0npal1 | standard | 40 |
| out1 | Last Frontier | 0.7 | -101 | night | gr0npal1 | standard | 70 |
| out2 | Last Frontier | 0.7 | -101 | day | gr0npal1 | standard | 40 |
| out3 | Last Frontier | 0.7 | -101 | dusk | gr0npal1 | standard | 70 |
| out4 | Last Frontier | 0.7 | -101 | night | gr0npal1 | standard | 50 |
| rec1 | Rasalhague | 0.8 | -101 | day | ib0fpal1 | fog | 130 |
| rec2 | Bryceland | 0.8 | -101 | day | ib0fpal1 | fog | 130 |
| rev1 | New Caledonia | 0.8 | -101 | dusk | ta0npal1 | standard | 70 |
| rog1 | Rasalhague | 0.8 | -101 | night | br0npal1 | standard | 50 |
| sig1 | Sigurd | 0.8 | -101 | dawn | br0npal1 | standard | 70 |
| sig2 | Sigurd | 0.8 | -101 | dusk | br0npal1 | standard | 70 |
| sig3 | Sigurd | 0.8 | -101 | dusk | br0npal1 | standard | 40 |
| sig4 | Sigurd | 0.8 | -101 | dusk | br0npal1 | standard | 40 |
| sol1 | Solaris VII | 1.0 | 0 | day | s10npal1 | standard | 40 |
| sol2 | Solaris VII | 1.0 | 0 | day | s20npal1 | standard | 40 |
| sol3 | Solaris VII | 1.0 | 0 | night | s20npal1 | standard | 50 |
| sol4 | Solaris VII | 1.0 | 0 | day | t30npal1 | standard | 30 |
| sol5 | Solaris VII | 1.0 | 0 | day | s20npal1 | standard | 40 |
| sol6 | Solaris VII | 1.0 | 0 | day | s20npal1 | standard | 40 |
| spa1 | space, near Liezen | 0.3 | -101 | day | sp0npal1 | standard | 40 |
| spa2 | space, near Liezen | 0.3 | -101 | day | sp0npal1 | standard | 40 |
| spa3 | space, near Liezen | 0.3 | -200 | day | sp0npal1 | standard | 40 |
| sur1 | New Oslo | 0.8 | -101 | day | ra0fpal1 | fog | 130 |
| tra1 | Venaria | 1.0 | 10 | day | t10npal1 | standard | 40 |
| tra2 | Venaria | 1.0 | 10 | day (100000 s/day) | t10npal1 | standard | 70 |
| tra3 | Venaria | 1.0 | 10 | day | t30npal1 | standard | 50 |
| tra4 | Venaria | 1.0 | 10 | day | t10npal1 | standard | 40 |
| wol1 | Wolcott | 1.1 | 10 | day | w10fpal1 | fog | 130 |
| wol2 | Wolcott | 1.1 | -101 | day | w10fpal1 | fog | 130 |
| wol3 | Wolcott | 1.1 | 10 | day | w10fpal1 | fog | 130 |
| wol4 | Wolcott | 1.1 | 10 | day | w10fpal1 | fog | 130 |
| wol5 | Wolcott | 1.1 | -101 | day | w10fpal1 | fog | 130 |
| wou1 | Unzmarkt | 0.8 | -101 | day | tb0fpal1 | fog | 130 |

## Appendix B: every contract

From every CPGN chunk in `MW2.PRJ`, excluding type 0. Names are shown in
lower case; the game compares them without regard to case.

| Contract | Type | Date | Mission | On success | On failure | Pay (success / fail) | skip |
|---|---|---|---|---|---|---|---|
| bet1cam1 | 1 | Jun 3044 | bet1scn1 | bet2cam1 | bet4cam1 | 250,000 / 0 | bet5cam1 |
| bet2cam1 | 1 | Jun 3044 | bet2scn1 | bet3cam1 | bet5cam1 | 250,000 / 0 | bet5cam1 |
| bet3cam1 | 2 | Jun 3044 | bet3scn1 | mcc1cam1, trawcam1, ran3cam1 | mcc1cam1, trawcam1, ran3cam1 | 1,000,000 / 0 | bet3cam1 |
| bet4cam1 | 1 | Jun 3044 | bet4scn1 | bet3cam1 | bet5cam1 | 250,000 / 0 | bet5cam1 |
| bet5cam1 | 2 | Jul 3044 | bet5scn1 | mcc1cam1, trawcam1, ran3cam1 | mcc1cam1, trawcam1, ran3cam1 | 1,000,000 / 0 | bet5cam1 |
| betvcam1 | 1 | Jul 3044 | bet1scn1 | betwcam1 | betycam1 | 250,000 / 0 | betzcam1 |
| betwcam1 | 1 | Jul 3044 | bet2scn1 | betxcam1 | betzcam1 | 250,000 / 0 | betzcam1 |
| betxcam1 | 2 | Jul 3044 | bet3scn1 | mcc1cam1, mas1cam1, ran4cam1 | mcc1cam1, mas1cam1, ran4cam1 | 1,000,000 / 0 | betzcam1 |
| betycam1 | 1 | Jul 3044 | bet4scn1 | betxcam1 | betzcam1 | 250,000 / 0 | betzcam1 |
| betzcam1 | 2 | Jul 3044 | bet5scn1 | mcc1cam1, mas1cam1, ran4cam1 | mcc1cam1, mas1cam1, ran4cam1 | 1,000,000 / 0 | betzcam1 |
| camp | 3 | May 3044 | mcc1scn1 | tra1cam1, bet1cam1, ran1cam1 | – | 1,000,000 / 0 | – |
| demo | 3 | Apr 3039 | mcc1scn1 | novice1 | – | 1,000,000 / 0 | novice |
| gra1cam1 | 1 | Apr 3048 | gra1scn1 | gra2cam1 | gra4cam1 | 500,000 / 0 | gra5cam1 |
| gra2cam1 | 1 | May 3048 | gra2scn1 | gra3cam1 | gra5cam1 | 500,000 / 0 | gra5cam1 |
| gra3cam1 | 2 | Jul 3048 | gra3scn1 | sol1cam1, mas5cam1, ranhcam1 | sol1cam1, mas5cam1, ranhcam1 | 2,000,000 / 4,000,000 | gra3cam1 |
| gra4cam1 | 2 | Sep 3048 | gra4scn1 | sol1cam1, mas5cam1, ranhcam1 | death | 100,000 / 0 | death |
| gra5cam1 | 2 | Oct 3048 | gra5scn1 | sol1cam1, mas5cam1, ranhcam1 | sol1cam1, mas5cam1, ranhcam1 | 5,000,000 / 0 | gra5cam1 |
| iva1cam1 | 1 | Jun 3046 | iva1scn1 | iva2cam1 | iva4cam1 | 0 / 0 | death |
| iva2cam1 | 1 | Jul 3046 | iva2scn1 | iva3cam1 | iva5cam1 | 0 / 0 | death |
| iva3cam1 | 2 | Aug 3046 | iva3scn1 | spa1cam1, masccam1, ranbcam1 | death | 2,000,000 / 0 | death |
| iva4cam1 | 1 | Sep 3046 | iva4scn1 | iva3cam1 | iva5cam1 | 0 / 0 | death |
| iva5cam1 | 2 | Nov 3046 | iva3scn1 | spa1cam1, masccam1, ranbcam1 | death | 0 / 0 | death |
| lut1cam1 | 1 | Jan 3052 | lut1scn1 | lut2cam1 | lut5cam1 | 0 / 0 | death |
| lut2cam1 | 1 | Feb 3052 | lut2scn1 | lut3cam1 | lut6cam1 | 0 / 0 | death |
| lut3cam1 | 1 | Mar 3052 | lut3scn1 | lut4cam1 | lut4cam1 | 0 / 0 | death |
| lut4cam1 | 4 | Apr 3052 | lut4scn1 | lut3cam1 | death | 10,000,000 / 50,000 | death |
| lut5cam1 | 1 | May 3052 | lut5scn1 | lut3cam1 | lut6cam1 | 0 / 0 | death |
| lut6cam1 | 1 | Jun 3052 | lut6scn1 | lut4cam1 | lut4cam1 | 0 / 0 | death |
| mas1cam1 | 2 | May 3045 | big1scn1 | mcc1cam1, masacam1, ran5cam1 | mcc1cam1, masacam1, ran5cam1 | 400,000 / 0 | mas1cam1 |
| mas2cam1 | 2 | Nov 3045 | sur1scn1 | iva1cam1, masbcam1, ran7cam1 | iva1cam1, masbcam1, ran7cam1 | 450,000 / 100,000 | mas2cam1 |
| mas3cam1 | 2 | Sep 3046 | rec1scn1 | spa1cam1, masccam1, ranbcam1 | spa1cam1, masccam1, ranbcam1 | 500,000 / 150,000 | mas3cam1 |
| mas4cam1 | 2 | Mar 3047 | rog1scn1 | spa1cam1, randcam1, masdcam1 | spa1cam1, randcam1, masdcam1 | 600,000 / 0 | mas4cam1 |
| mas5cam1 | 2 | Dec 3048 | rev1scn1 | sol1cam1, ranicam1, ranjcam1 | sol1cam1, ranicam1, ranjcam1 | 750,000 / 0 | mas5cam1 |
| mas6cam1 | 2 | Jun 3049 | dom1scn1 | sig1cam1, ranmcam1, ranncam1 | sig1cam1, ranmcam1, ranncam1 | 1,000,000 / 200,000 | mas6cam1 |
| mas7cam1 | 2 | Mar 3051 | wou1scn1 | out1cam1, masgcam1, rantcam1 | out1cam1, masgcam1, rantcam1 | 1,000,000 / 0 | mas7cam1 |
| mas8cam1 | 2 | Dec 3051 | buz1scn1 | lut1cam1 | lut1cam1 | 1,000,000 / 0 | mas8cam1 |
| masacam1 | 2 | Jun 3045 | rec2scn1 | mcc1cam1, ran6cam1, mas2cam1 | mcc1cam1, ran6cam1, mas2cam1 | 350,000 / 0 | masacam1 |
| masbcam1 | 2 | Jan 3046 | dou1scn1 | iva1cam1, ran9cam1, ran8cam1 | death | 0 / 0 | masbcam1 |
| masccam1 | 2 | Jan 3047 | myb1scn1 | spa1cam1, ranccam1, mas4cam1 | spa1cam1, ranccam1, mas4cam1 | 750,000 / 100,000 | masccam1 |
| masdcam1 | 2 | Sep 3047 | med1scn1 | gra1cam1, ranecam1 | gra1cam1, ranecam1 | 500,000 / 100 | masdcam1 |
| masecam1 | 2 | Apr 3049 | mou1scn1 | sig1cam1, mas6cam1, ranlcam1 | sig1cam1, mas6cam1, ranlcam1 | 1,000,000 / 0 | masecam1 |
| masfcam1 | 2 | Oct 3049 | ran0scn1 | wol1cam1, ranpcam1 | wol1cam1, ranpcam1 | 700,000 / 100,000 | masfcam1 |
| masgcam1 | 2 | Jul 3051 | dow2scn1 | out1cam1, mas8cam1, ranucam1 | out1cam1, mas8cam1, ranucam1 | 1,500,000 / 0 | masgcam1 |
| mcc1cam1 | 1 | Jun 3045 | mcc1scn1 | mcc2cam1 | mcc5cam1 | 0 / 0 | mcc7cam1 |
| mcc2cam1 | 1 | Jul 3045 | mcc2scn1 | mcc3cam1 | mcc6cam1 | 0 / 0 | mcc7cam1 |
| mcc2cam2 | 1 | May 3039 | mcc2scn1 | mcc3cam1 | mcc3cam2 | 250,000 / 50,000 | – |
| mcc3cam1 | 1 | Jul 3045 | mcc3scn1 | mcc4cam1 | mcc7cam1 | 0 / 0 | mcc7cam1 |
| mcc4cam1 | 2 | Aug 3045 | mcc4scn1 | iva1cam1, masbcam1, ran7cam1 | iva1cam1, masbcam1, ran7cam1 | 1,500,000 / 0 | mcc7cam1 |
| mcc5cam1 | 1 | Sep 3045 | mcc5scn1 | mcc2cam1 | mcc6cam1 | 250,000 / 0 | mcc7cam1 |
| mcc6cam1 | 1 | Sep 3045 | mcc6scn1 | mcc4cam1 | mcc7cam1 | 0 / 0 | mcc7cam1 |
| mcc7cam1 | 2 | Oct 3045 | mcc7scn1 | iva1cam1, masbcam1, ran7cam1 | iva1cam1, masbcam1, ran7cam1 | 1,500,000 / 500,000 | mcc7cam1 |
| novice | 3 | Apr 3039 | mcc1scn1 | novice1 | – | 1,000,000 / 0 | novice |
| novice1 | 1 | Apr 3039 | tra1scn1 | novice2 | – | 0 / 0 | novice |
| novice10 | 1 | May 3039 | mcc3scn1 | novice11 | – | 0 / 0 | novice |
| novice11 | 2 | May 3039 | mcc4scn1 | novice12 | – | 1,500,000 / 0 | novice |
| novice12 | 1 | Oct 3044 | iva1scn1 | novice13 | – | 0 / 0 | novice |
| novice13 | 1 | Oct 3042 | iva2scn1 | novice14 | – | 0 / 0 | novice |
| novice14 | 2 | Oct 3042 | iva3scn1 | novice15 | – | 2,000,000 / 0 | novice |
| novice15 | 1 | May 3043 | spa1scn1 | novice16 | – | 500,000 / 0 | novice |
| novice16 | 1 | May 3039 | spa2scn1 | novice17 | – | 500,000 / 0 | novice |
| novice17 | 2 | May 3039 | spa3scn1 | novice18 | – | 750,000 / 0 | novice |
| novice18 | 1 | May 3041 | gra1scn1 | novice19 | – | 250,000 / 0 | novice |
| novice19 | 1 | May 3039 | gra2scn1 | novice20 | – | 250,000 / 0 | novice |
| novice2 | 1 | Apr 3039 | tra2scn1 | novice3 | – | 0 / 0 | novice |
| novice20 | 2 | May 3039 | gra3scn1 | novice21 | – | 2,500,000 / 0 | novice |
| novice21 | 1 | Dec 3048 | sol1scn1 | novice22 | – | 1,000,000 / 0 | novice |
| novice22 | 1 | Jan 3048 | sol2scn1 | novice23 | – | 1,000,000 / 0 | novice |
| novice23 | 2 | Feb 3048 | sol3scn1 | novice24 | – | 2,000,000 / 0 | novice |
| novice24 | 1 | Sep 3049 | sig1scn1 | novice25 | – | 0 / 0 | novice |
| novice25 | 1 | Sep 3049 | sig2scn1 | novice26 | – | 0 / 0 | novice |
| novice26 | 2 | Sep 3049 | sig3scn1 | novice27 | – | 2,000,000 / 0 | novice |
| novice27 | 1 | Sep 3050 | wol1scn1 | novice28 | – | 0 / 0 | novice |
| novice28 | 1 | Sep 3050 | wol2scn1 | novice29 | – | 0 / 0 | novice |
| novice29 | 2 | Sep 3050 | wol3scn1 | novice30 | – | 5,000,000 / 0 | novice |
| novice3 | 1 | Apr 3039 | tra3scn1 | novice4 | novice4 | 0 / 0 | novice |
| novice30 | 1 | May 3051 | out1scn1 | novice31 | – | 0 / 0 | novice |
| novice31 | 1 | May 3039 | out2scn1 | novice32 | – | 0 / 0 | novice |
| novice32 | 2 | May 3039 | out3scn1 | novice33 | – | 0 / 4,000,000 | novice |
| novice33 | 1 | Jan 3052 | lut1scn1 | novice34 | – | 0 / 0 | novice |
| novice34 | 1 | Jan 3052 | lut2scn1 | novice35 | – | 0 / 0 | novice |
| novice35 | 1 | Jan 3052 | lut3scn1 | novice36 | – | 0 / 0 | novice |
| novice36 | 4 | Jan 3052 | lut4scn1 | novice | – | 10,000,000 / 50,000 | novice |
| novice4 | 2 | Apr 3039 | tra4scn1 | novice5 | – | 0 / 0 | novice |
| novice5 | 1 | May 3046 | bet1scn1 | novice6 | – | 250,000 / 0 | novice |
| novice6 | 1 | May 3039 | bet2scn1 | novice7 | – | 500,000 / 0 | novice |
| novice7 | 2 | May 3039 | bet3scn1 | novice8 | – | 750,000 / 1,500,000 | novice |
| novice8 | 1 | Apr 3039 | mcc1scn1 | novice9 | – | 0 / 0 | novice |
| novice9 | 1 | May 3039 | mcc2scn1 | novice10 | – | 0 / 0 | novice |
| out1cam1 | 1 | Aug 3051 | out1scn1 | out2cam1 | out4cam1 | 0 / 0 | out4cam1 |
| out2cam1 | 1 | Sep 3051 | out2scn1 | out3cam1 | out4cam1 | 0 / 0 | out4cam1 |
| out3cam1 | 2 | Nov 3051 | out3scn1 | lut1cam1 | lut1cam1 | 0 / 4,000,000 | out4cam1 |
| out4cam1 | 2 | Dec 3051 | out4scn1 | mas8cam1, ranucam1 | mas8cam1, ranucam1 | 2,000,000 / 0 | out4cam1 |
| palacam1 | 1 | May 3039 | palascn1 | luxocam1 | luxocam1 | 250,000 / 50,000 | – |
| ran0cam1 | 2 | Apr 3039 | ran0scn1 | gra1cam1, tra1cam1, ran1cam1 | gra1cam1, tra1cam1, ran1cam1 | 0 / 0 | – |
| ran1cam1 | 2 | Jun 3044 | ran0scn1 | tra1cam1, bet1cam1, ran2cam1 | tra1cam1, bet1cam1, ran2cam1 | 300,000 / 0 | ran1cam1 |
| ran2cam1 | 2 | Jul 3044 | ran0scn1 | tra1cam1, bet1cam1, ran3cam1 | tra1cam1, bet1cam1, ran3cam1 | 300,000 / 0 | ran2cam1 |
| ran3cam1 | 2 | Aug 3044 | ran0scn1 | mcc1cam1, ran4cam1, mas1cam1 | mcc1cam1, ran4cam1, mas1cam1 | 500,000 / 0 | ran3cam1 |
| ran4cam1 | 2 | May 3045 | ran0scn1 | mcc1cam1, masacam1, ran5cam1 | mcc1cam1, masacam1, ran5cam1 | 400,000 / 0 | ran4cam1 |
| ran5cam1 | 2 | Jun 3045 | ran0scn1 | mcc1cam1, ran6cam1, mas2cam1 | mcc1cam1, ran6cam1, mas2cam1 | 400,000 / 0 | ran5cam1 |
| ran6cam1 | 2 | Nov 3045 | ran0scn1 | iva1cam1, ran7cam1, masbcam1 | iva1cam1, ran7cam1, masbcam1 | 600,000 / 0 | ran6cam1 |
| ran7cam1 | 2 | Dec 3045 | ran0scn1 | iva1cam1, ran9cam1, ran8cam1 | iva1cam1, ran9cam1, ran8cam1 | 500,000 / 0 | ran7cam1 |
| ran8cam1 | 2 | May 3046 | ran0scn1 | iva1cam1, mas3cam1, ranacam1 | iva1cam1, mas3cam1, ranacam1 | 500,000 / 0 | ran8cam1 |
| ran9cam1 | 2 | May 3046 | ran0scn1 | iva1cam1, mas3cam1, ranacam1 | iva1cam1, mas3cam1, ranacam1 | 600,000 / 0 | ran9cam1 |
| ranacam1 | 2 | Aug 3046 | ran0scn1 | spa1cam1, masccam1, ranbcam1 | spa1cam1, masccam1, ranbcam1 | 800,000 / 0 | ranacam1 |
| ranbcam1 | 2 | Dec 3046 | ran0scn1 | spa1cam1, ranccam1, mas4cam1 | spa1cam1, ranccam1, mas4cam1 | 750,000 / 0 | ranbcam1 |
| ranccam1 | 2 | Feb 3047 | ran0scn1 | spa1cam1, randcam1, masdcam1 | spa1cam1, randcam1, masdcam1 | 750,000 / 0 | ranccam1 |
| randcam1 | 2 | May 3047 | ran0scn1 | gra1cam1, ranecam1 | gra1cam1, ranecam1 | 900,000 / 0 | randcam1 |
| ranecam1 | 2 | Oct 3047 | ran0scn1 | gra1cam1, ranfcam1 | gra1cam1, ranfcam1 | 900,000 / 0 | ranecam1 |
| ranfcam1 | 2 | Feb 3048 | ran0scn1 | gra1cam1, rangcam1 | gra1cam1, rangcam1 | 500,000 / 0 | ranfcam1 |
| rangcam1 | 2 | Apr 3048 | ran0scn1 | gra1cam1 | gra1cam1 | 300,000 / 0 | rangcam1 |
| ranhcam1 | 2 | Nov 3048 | ran0scn1 | sol1cam1, ranicam1, ranjcam1 | sol1cam1, ranicam1, ranjcam1 | 750,000 / 0 | ranhcam1 |
| ranicam1 | 2 | Dec 3048 | ran0scn1 | sol1cam1, masecam1, rankcam1 | sol1cam1, masecam1, rankcam1 | 1,000,000 / 0 | ranicam1 |
| ranjcam1 | 2 | Jan 3049 | ran0scn1 | sol1cam1, masecam1, rankcam1 | sol1cam1, masecam1, rankcam1 | 900,000 / 0 | ranjcam1 |
| rankcam1 | 2 | Mar 3049 | ran0scn1 | sig1cam1, mas6cam1, ranlcam1 | sig1cam1, mas6cam1, ranlcam1 | 1,200,000 / 0 | rankcam1 |
| ranlcam1 | 2 | May 3049 | ran0scn1 | sig1cam1, ranmcam1, ranncam1 | sig1cam1, ranmcam1, ranncam1 | 900,000 / 0 | ranlcam1 |
| ranmcam1 | 2 | Jul 3049 | ran0scn1 | sig1cam1, ranvcam1, ranocam1 | sig1cam1, ranvcam1, ranocam1 | 800,000 / 0 | ranmcam1 |
| ranncam1 | 2 | Jul 3049 | ran0scn1 | sig1cam1, ranvcam1, ranocam1 | sig1cam1, ranvcam1, ranocam1 | 800,000 / 0 | ranncam1 |
| ranocam1 | 2 | Oct 3049 | ran0scn1 | wol1cam1, ranpcam1 | wol1cam1, ranpcam1 | 1,000,000 / 0 | ranocam1 |
| ranpcam1 | 2 | Mar 3050 | ran0scn1 | wol1cam1, ranqcam1 | wol1cam1, ranqcam1 | 1,000,000 / 0 | ranpcam1 |
| ranqcam1 | 2 | Aug 3050 | ran0scn1 | wol1cam1, ranrcam1 | wol1cam1, ranrcam1 | 2,000,000 / 0 | ranqcam1 |
| ranrcam1 | 2 | Oct 3050 | ran0scn1 | wol1cam1 | wol1cam1 | 2,000,000 / 0 | ranrcam1 |
| ranscam1 | 2 | Feb 3051 | ran0scn1 | out1cam1, masgcam1, rantcam1 | out1cam1, masgcam1, rantcam1 | 1,500,000 / 0 | ranscam1 |
| rantcam1 | 2 | May 3051 | ran0scn1 | out1cam1, mas8cam1, ranucam1 | out1cam1, mas8cam1, ranucam1 | 2,000,000 / 0 | rantcam1 |
| ranucam1 | 2 | Sep 3051 | ran0scn1 | lut1cam1 | lut1cam1 | 2,000,000 / 0 | ranucam1 |
| ranvcam1 | 2 | Oct 3049 | ran0scn1 | wol1cam1, ranpcam1 | wol1cam1, ranpcam1 | 700,000 / 100,000 | ranvcam1 |
| sig1cam1 | 1 | Sep 3049 | sig1scn1 | sig2cam1 | sig5cam1 | 0 / 0 | death |
| sig2cam1 | 1 | Oct 3049 | sig2scn1 | sig3cam1 | death | 0 / 0 | death |
| sig3cam1 | 2 | Nov 3049 | sig3scn1 | wol1cam1, ranpcam1 | death | 3,000,000 / 0 | death |
| sig4cam1 | 2 | Dec 3049 | sig4scn1 | wol1cam1, ranpcam1 | death | 3,000,000 / 0 | death |
| sig5cam1 | 1 | Feb 3050 | sig2scn1 | sig4cam1 | death | 0 / 0 | death |
| sol1cam1 | 1 | Jan 3049 | sol1scn1 | sol2cam1 | sol4cam1 | 1,000,000 / 0 | sol6cam1 |
| sol2cam1 | 1 | Feb 3048 | sol2scn1 | sol3cam1 | sol4cam1 | 1,000,000 / 0 | sol6cam1 |
| sol3cam1 | 2 | Feb 3049 | sol3scn1 | sig1cam1, mas6cam1, ranlcam1 | sig1cam1, mas6cam1, ranlcam1 | 2,000,000 / 0 | sol3cam1 |
| sol4cam1 | 1 | Mar 3049 | sol4scn1 | sol5cam1 | sol6cam1 | 250,000 / 0 | sol6cam1 |
| sol5cam1 | 1 | Mar 3049 | sol5scn1 | sol6cam1 | sol6cam1 | 250,000 / 0 | sol6cam1 |
| sol6cam1 | 2 | Apr 3049 | sol6scn1 | sig1cam1, mas6cam1, ranlcam1 | sig1cam1, mas6cam1, ranlcam1 | 250,000 / 0 | sol6cam1 |
| spa1cam1 | 1 | Mar 3047 | spa1scn1 | spa2cam1 | death | 500,000 / 0 | death |
| spa2cam1 | 1 | May 3047 | spa2scn1 | spa3cam1 | death | 500,000 / 0 | death |
| spa3cam1 | 2 | Aug 3047 | spa3scn1 | gra1cam1, ranecam1 | gra1cam1, ranecam1 | 1,500,000 / 0 | death |
| spl1cam1 | 3 | Aug 3047 | spa3scn1 | gra1cam1, ranecam1 | gra1cam1, ranecam1 | 0 / 0 | – |
| tra1cam1 | 1 | Jun 3044 | tra1scn1 | tra2cam1 | tra1cam1 | 0 / 0 | tra4cam1 |
| tra2cam1 | 1 | Jun 3044 | tra2scn1 | tra3cam1 | tra2cam1 | 0 / 0 | tra4cam1 |
| tra3cam1 | 1 | Jun 3044 | tra3scn1 | tra4cam1 | tra3cam1 | 0 / 0 | tra4cam1 |
| tra4cam1 | 2 | Jul 3044 | tra4scn1 | betvcam1, ran3cam1 | betvcam1, ran3cam1 | 300,000 / 0 | tra4cam1 |
| trawcam1 | 1 | Jul 3044 | tra1scn1 | traxcam1 | trawcam1 | 0 / 0 | trazcam1 |
| traxcam1 | 1 | Jul 3044 | tra2scn1 | traycam1 | traxcam1 | 0 / 0 | trazcam1 |
| traycam1 | 1 | Jul 3044 | tra3scn1 | trazcam1 | traycam1 | 0 / 0 | trazcam1 |
| trazcam1 | 2 | Jul 3044 | tra4scn1 | mcc1cam1, mas1cam1, ran4cam1 | mcc1cam1, mas1cam1, ran4cam1 | 300,000 / 0 | trazcam1 |
| wol1cam1 | 1 | Oct 3050 | wol1scn1 | wol2cam1 | wol4cam1 | 0 / 0 | wol5cam1 |
| wol2cam1 | 1 | Oct 3050 | wol2scn1 | wol5cam1 | wol5cam1 | 0 / 0 | wol5cam1 |
| wol3cam1 | 2 | Nov 3050 | wol3scn1 | out1cam1, mas7cam1, ranscam1 | out1cam1, mas7cam1, ranscam1 | 5,000,000 / 0 | wol5cam1 |
| wol4cam1 | 1 | Nov 3050 | wol4scn1 | wol3cam1 | wol5cam1 | 0 / 0 | wol5cam1 |
| wol5cam1 | 2 | Dec 3050 | wol5scn1 | out1cam1, mas7cam1, ranscam1 | out1cam1, mas7cam1, ranscam1 | 5,000,000 / 0 | wol5cam1 |

Following success, failure and skip links from `camp` and `novice` never reaches these contracts: aladcam1, circcam1, demo, flamcam1, froncam1, grancam1, impecam1, iva2cam2, ladycam1, luxocam1, masfcam1, mcc2cam2, mcc4cam2, mcc4cam3, miracam1, palacam1, ran0cam1, rivicam1, sahacam1, sig2cam2, sol2cam2, sol3cam2, sol3cam3, spl1cam1, starcam1, wat1cam1. Most are type 0 and carry placeholder text; the shell may still open a few directly (`demo` for the demo build, `ran0cam1` as the random-mission template).
