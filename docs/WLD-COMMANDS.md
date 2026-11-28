# WLD command reference (WASM rev 1.22, Mercenaries edition)

This is every command WASM understands, taken from the decompiled source
(`wasm/src/parse.c`, `cmds.c`, `campaign.c`). That source is the
authority: where this document and Activision's scenario guide
(`MW2DOC.HTM` on the CD) disagree, this document describes what the tool
actually does. Commands marked **(undocumented)** are missing from the
guide.

* [How WASM reads a file](#how-wasm-reads-a-file)
* [Planet and environment](#planet-and-environment) – written to the fixed chunks
* [Files and includes](#files-and-includes)
* [Objects and placement](#objects-and-placement)
* [Blocks, game things and repeats](#blocks-game-things-and-repeats)
* [Animation, tasks and effects](#animation-tasks-and-effects)
* [Navigation](#navigation)
* [Gamepieces, stars and mission tables](#gamepieces-stars-and-mission-tables)
* [Maps, bitmaps and view](#maps-bitmaps-and-view)
* [Text blocks](#text-blocks)
* [Mercenaries campaign blocks](#mercenaries-campaign-blocks)
* [Name tables (all accepted words and their values)](#name-tables)
* [bwd2wld: turning BWD files back into WLD](#bwd2wld)

Notation: `<x>` is a value, `[x]` is optional, `a,b,c` must be written with
commas and no blanks. *int* is a 32-bit integer; *s16*/*u8* means it is
stored in 16 or 8 bits. *fixed* means the value is stored as 16.16 fixed
point (value × 65536, cut towards zero).

---

## How WASM reads a file

* A file is read line by line, 255 characters at a time. A longer line is
  split, and the rest is treated as a new line.
* Everything after `#` **or `*`** is cut off, even inside quotes. Neither
  character can appear in names or texts.
* Leading blanks are skipped and empty lines are ignored.
* Keywords are matched **case-insensitively and by prefix**, in a fixed
  order, and the first match wins. Most keywords include their trailing
  blank (`"object "`), so the keyword must be followed by a **space, not a
  tab**. Some don't: `rep`, `endrep`, `elseblock`, `endblock`, `mission`,
  `alliance`, `star`, `camo`, `scenario_table`, `gp_chassis_table`,
  `mangle_on`/`_off`, `orders_begin`, `planet_desc_begin` and the
  `*_begin` campaign blocks. These also match longer words: `report`
  counts as `rep`, `stars` as `star`, `missions` as `mission`. `start` is
  tested before `star`.
* A line that matches nothing gives `Warning - unknown entry encountered`.
* **Missing arguments are not reset.** Many commands read their numbers into
  variables that keep the value from the previous command. A line with
  values left out silently reuses old ones, so always give every argument.
* Names of objects are at most 28 characters (31 with the mangle suffix).
  A file can define at most 1000 named objects. File names are 8
  characters; an extension is stripped.
* Exit code: 0 when nothing was reported, otherwise the highest warning
  level + 1, or 255 after an error. After an error the BWD is deleted.

## Planet and environment

These commands fill fixed chunks that are written at the start of the BWD,
in the order PLNT, PALG, TERR, CLIM, LITE, VWSP, INIT, wherever the commands
appear in the file. A fixed chunk is only written when at least one of its
commands was used.

| Command | Arguments | Chunk / notes |
|---|---|---|
| `planet` | `<gravity> <atmosphere> <seconds_in_day> <days_in_year> <tilt> <circumference>` | PLNT (gravity *fixed*, read as double), atmosphere → CLIM +0x0c (s16). Also makes CLIM appear. |
| `planet2` | `<mean_temp> <max_jump_height> <max_height> <min_height> <friction> <can_eject>` | PLNT +0x24…+0x38, friction *fixed*. |
| `planet3` | `<reverse_damage_shade> <no_light_shifting> <hide_sky> <hide_ground> <hide_horizon>` | PLNT +0x3c…+0x4c. |
| `terrain` **(undocumented)** | `<int> <float> <float> <s16> <s16>` | TERR; the floats are stored *fixed*. Not used by any retail mission. |
| `now` | `<day_part> <day_in_year>` | INIT. Mercenaries uses the first value as a day part: 0 dawn, 1 day, 2 dusk, 3 night (see `MISSIONS.md`). |
| `palette_grp` | `<daytime> <standard> <explosion> <flash> <smoke>` | PALG. Daytime from [daytime](#name-tables). Palettes are PAL names or numbers. |
| `palette_misc` | `<black> <red> <cockpit> <alternate>` | PALG +0x28. **Names only**: a number gives −1. |
| `light` | `<x>,<y>,<z> <type>` | LITE. |
| `ambient` | `<0..256>` | LITE +0x1c. |
| `shadedist` | `<distance>` | LITE +0x20; +0x24 becomes 1 when distance > 0. |
| `window` **(undocumented)** | `<a>,<b>,<c>,<d>,<e>,<f>,<index 0..7>,<g>` | VWSP: up to 8 view-port windows, written in index order. Without a valid index the line is ignored. |
| `start` **(undocumented)** | `<x>,<y>,<z> <h>,<p>,<r> <fov>` | Read, but the VWST chunk is never written (dead code in WASM). |

## Files and includes

| Command | Arguments | Chunk / notes |
|---|---|---|
| `include` | `<file>` | INCL: s16 id + name. The id is the BWD table number in MW2.PRJ. If the name isn't in the project, WASM looks for `<file>.BWD` on disk and writes id −2 (the game then loads the loose file, e.g. from the mission's .MWM). Otherwise it warns and writes nothing. With `/a`, WASM assembles `<file>.WLD` into the same BWD instead. `^` names an indirect include through the scenario table and writes `^` with id −1. |
| `animfile` | `<file>` | ANIM (ANIM table). Also counts the animation size into DTBL. An unknown file is an error. |
| `cptfile`, `hudfile`, `mgdfile` | `<file>` | CPTF / HUDF / MGDF (CPT, HUD and MGD tables): cockpit, HUD and MGD files. |
| `pitfile`, `vptfile` | `<bwd>` | PITF / VPTF (BWD table). |
| `music` | `<track>` | MUSI, 0x18 bytes (MUS table, e.g. `track10`). |
| `luma` | `<table>` | LTBL (LUM table: `standard`, `fog`, `training`, …). |
| `animsound` | `<sound>` | ASND (SND table). |
| `supscreen` | `<name>` | SUPS: loading screen picture, 15 characters. |

For every file reference: a name starting with `^` is kept as `^` only, and
an unknown name is stored with id −1 and a warning (level 2).

## Objects and placement

| Command | Arguments | Chunk / notes |
|---|---|---|
| `object`, `multiobject` | `[<name>=]<geo> <sx>,<sy>,<sz> <rx>,<ry>,<rz> <x>,<y>,<z> <s16> <type> <parent>` | OBJ. `<geo>` is a GEO name; an unknown one is stored by name (not allowed inside a block or `rep`). Scale and position are integers, the angles are degrees stored *fixed*. `<type>` comes from [object types](#name-tables). `<parent>` is `world` (−1), `fixed` (−2) or an object name. The current `set_collision` value goes into +0x0c. Without `name=` the object is stored with index 0. |
| `set_collision` | `<function>` | Collision function for the following objects ([collision](#name-tables)). The start-up value is −1. **Port extension:** `set_collision -1` sets −1 again (the DOS WASM ignores it with a warning). |
| `collision` | `<object> <function>` | Changes the collision function of an object that is already defined. |
| `position` **(undocumented)** | `<object> <x>,<y>,<z>` | POS. |
| `rotate` **(undocumented)** | `<object> <h>,<p>,<r>` | ROT, floats stored *fixed*. |
| `objloc` **(undocumented)** | `<object> <location>` | OBJL; location `hd ct rt lt ra la rl ll` (head, centre/left/right torso, arms, legs). |
| `hdpof` `ctpof` `rtpof` `ltpof` `rapof` `lapof` `rjpof` `ljpof` **(undocumented)** | `<object>` | POFO: attaches an object to a 'Mech location (stored 0…7 in the order hd, rt, ct, lt, ra, la, rj, lj). |
| `mangle_on` / `mangle_off` **(undocumented)** | – | MON / MOFF. While mangling is on, every object name (definitions **and** references) gets the number of the `mangle_on` (0, 1, 2 …) appended, so area files can be included several times with the same names. |
| `polyoffset` **(undocumented)** | `<x>,<y>,<z>` | PLGO. |
| `block_xform` **(undocumented)** | `<sx>,<sy>,<sz> <rx>,<ry>,<rz> <x>,<y>,<z>` | BLKX: placement of the next included area (angles *fixed*). Defaults to 1,1,1 0,0,0 0,0,0. |

## Blocks, game things and repeats

| Command | Arguments | Chunk / notes |
|---|---|---|
| `block` | `<x1>,<y1>,<z1> <x2>,<y2>,<z2>` | BLK: bounding box of a group of objects. Blocks can nest, but not inside an `elseblock`. |
| `elseblock` **(undocumented)** | – | ELSB: alternative representation of the block (up to 3), e.g. the destroyed version. |
| `endblock` **(undocumented)** | – | ENDB. |
| `gamething` **(undocumented)** | `<object> <number> <alt_object>\|. <actions>\|. <0\|1> "<text>" ["<text2>"] [chunky\|target\|nevertarget\|alwaystarget]` | GT, 0x4c bytes; only inside a block. `<number>` is digits only (u16). `1` sets flag 0x100, and the last word sets 0x8000 / 0x400 / 0x800 / 0x1000. Texts are 21 characters. Inside an else clause, the *n*-th `gamething` doesn't make a chunk: it fills the else slot of the block's *n*-th game thing (only the object names count). |
| `rep` / `endrep` **(undocumented)** | – | REPR / ENDR: repeated section. Object names can be reused inside it without a warning. |
| `scrounge` | `<object>` | SCRG: object used as ground clutter. |
| `thing` **(undocumented)** | `<object>` | THNG. |
| `eyeobj` **(undocumented)** | `<object>` | EYEO. |
| `lightobj` | `<object>` | LITO: the light source follows this object. |
| `booyowthing` **(undocumented)** | `<object> <s16>` | BTHG (default 3). |
| `xplode` **(undocumented)** | `<object>\|null <s16> <0..36>` | XPLO; the last value defaults to 3 when out of range. |

## Animation, tasks and effects

| Command | Arguments | Chunk / notes |
|---|---|---|
| `task` | `<task> <int> <object>;<parameters>` | TSK; task type from [tasks](#name-tables). Stored as the text `"<object index>;<parameters>"`. A missing `;` gives a warning, and an unknown object is an error. `animator` tasks are counted per `animfile` into DTBL. |
| `path` | `<name>` … `end` | PTBL. Each line: `<int> <int> <int> <int> <int> <int> <value>`; the last value is stored × 182 (as with other times in the sim, 182 ticks per second). |
| `anim_2d` **(undocumented)** | `<s16> <s16> <shape> [<shape> …]` | ANM2: 2-D animation frames from the SHP table. Unknown frames are skipped. |
| `camo` **(undocumented)** | `<int> <int>` | CAMO: camouflage scheme. |
| `affiliation` **(undocumented)** | `<int>` | AFFL. |
| `sdesc` **(undocumented)** | `<int> <int> <int> <n> <word1> … <wordn>` | SDSC, 0x48 bytes (room for 3 words of 15 characters). |

## Navigation

| Command | Arguments | Chunk / notes |
|---|---|---|
| `navpoint` | `<x>,<y>,<z> <angle> <enable> <flags> <key> <group> <radius> <actions> "<text>"` | NAVP. The angle (0 = north) is read as a double and stored *fixed*. The next five numbers are s16; the radius is in metres. `<actions>` uses [actions](#name-tables) and the text is 21 characters. |
| `navobject` | `<group> <object> <radius> <actions>` | NAVO (all s16). |
| `formation` | `<name>` … `end` | FTBL; lines `<int> <int> <value>`, the third value is stored *fixed* (rounded). Expects 8 lines. |

## Gamepieces, stars and mission tables

| Command | Arguments | Chunk / notes |
|---|---|---|
| `gamepiece` **(undocumented)** | `<object> <class>` | GP; class `null`, `mw2mech`, `mw2truck`, `mw2artillery`, `mw2tank`, `mw2helicopter`, `mw2wanderer`, `mw2door`, `mw2aerotech` (values above 8 are rejected). Counted in DTBL. |
| `gp_spec` | `<chassis> <mech> <star> <authority> <controller> <actions> <8 × s16> "<callsign>" ["<text>"] [nevertarget\|alwaystarget\|notarget]` | GPS, 100 bytes. `<chassis>` is a BWD (e.g. `atlas`) and `<mech>` a MEK loadout (e.g. `atl00std`); if one isn't in the project, a file on disk gives −2, otherwise 0. `<star>` is 0…16. Authority is `LEADER`/`FOLLOWER`, controller `USER`/`REMOTE`/`INTERNAL`. The 8 numbers are AI values (gunnery, ranges etc.). Without a target word +0x23 is 4; `nevertarget` sets 0x0c, `alwaystarget` 0x14, `notarget` 0. |
| `gp_chassis_table` **(undocumented)** | lines `<n> <bwd>` … `end` | GTBL: chassis list (12 bytes per entry). `n` must count 0, 1, 2 … |
| `scenario_table` **(undocumented)** | lines `<name>` … `end` | STBL: target of `^` includes. |
| `alliance` | lines `<name>` … `end` | Up to 8 names. Nothing is written; the names are numbered for `star`. |
| `star` | lines `<name> <alliance> <formation> <disposition>` … `end` | STAR: up to 16 stars, 0x18 bytes each (alliance index, disposition, formation name). The names are numbered for `mission`. |
| `mission` | `<star> <time> <audio>` then objective lines, `end` | MTBL, see below. |

**Mission table.** The header line gives the star, a time and an audio
pair. `<audio>` is a name of up to 7 characters: WASM looks up `<audio>S`
and `<audio>F` in the SND table, and `none` means no audio. Each following
line is one objective:

```
<n> <action> <V|H> <target> (<activation>) <time> <u8> <u8> <priority> <M|O|N> <audio> "<text>"
```

* `<n>` counts 0, 1, 2 …
* `<action>` is one word from [actions](#name-tables).
* `V`/`H` is visible or hidden.
* `<target>` is `<star>_<number>` (a gamepiece of a star) or a BWD name.
* The two u8 values are stored at +0x30/+0x31.
* `<priority>` comes from [priority](#name-tables), and the criticality is `M`, `O` or `N`.
* The text is 63 characters.

`<activation>` is one of:

* `C <n>`, `F <n>` or `S <n>`: after objective *n* of this star is complete, failed or succeeded;
* `C <star> <n>`: the same for another star;
* `Initial`, `Never` (only the first letter counts);
* `table`: the activations follow on the next lines, as `table [and]`, then up to 8 activation lines, then `endtable`. `and` means all of them must hold.

## Maps, bitmaps and view

| Command | Arguments | Chunk / notes |
|---|---|---|
| `horizon_map` | `<colour>,<height>` | HRZM. |
| `ground_map`, `sky_map` **(undocumented)** | `<int>,<int>, <cel>` | GNDM / SKYM; `<cel>` is a MAP name or number. |
| `3dbitmap_prj` **(undocumented)** | `<map>` or `<number>` | BMPJ: one per texture used by the world (MAP table). |
| `3dbitmap_idlist` **(undocumented)** | `<s16> <s16>` | BMID. |
| `3dbitmap_sec` **(undocumented)** | `<s16> <seconds>` | BSEC, seconds × 182. |
| `3dbitmap_enable` **(undocumented)** | `<s16> <s16>` | BMEN. |
| `frame_prj` **(undocumented)** | `<xyc>` or `<number>`, `<fill> <flag>` | FPRJ: fill `opaque xparent xlucent glass`, flag from [frame flags](#name-tables). |
| `view` | `<hither> <yon>` | VIEW: near and far clip planes (cm). |
| `hidden_text` | `"<text>"` | HTXT, 15 characters. |

## Text blocks

These blocks copy lines unchanged, including `#` and `*`. They end at the
first line whose first word is the end word.

| Block | Chunk |
|---|---|
| `orders_begin` … `orders_end` | ORDR: briefing and debriefing text (BRF1/BRF2/DBFS/DBFF files). It uses the shell's text codes (`\l`, `\c`, `\t`, `\n`). |
| `planet_desc_begin <anim>` … `planet_desc_end` | PDSC: Instant Action planet text with its small planet animation number. |

## Mercenaries campaign blocks

**(all undocumented)** These blocks are read **word by word** instead of
line by line. Line breaks don't matter, `"…"` quotes a value containing
blanks, and **`#` comments are not allowed inside them**. The news,
contract and dossier texts are read as lines again.

```
campaign_begin
  campaign <type>          year <int>          month Jan…Dec
  mission <scn>            skip <contract>
  newsflic <name>          newsbmp <name>      starmap <name>
  animflic <name>          contractflic <name>
  successpay <int>  failpay <int>  score <int>  upkeep <int>
  targetpay <int>   bonuspay <int> bountypay <int>
  successmissionlist_begin <contract> … successmissionlist_end      (SLST)
  failmissionlist_begin <contract> … failmissionlist_end            (FLST)
  mechlist_begin <mek> <price> <year> … mechlist_end                (MHLT)
  weaponlist_begin <weapon> <price> <year> … weaponlist_end         (WNLT)
  ammolist_begin <weapon> <int> <int> <int> … ammolist_end          (AMMO)
  pilotlist_begin <pilot> … pilotlist_end                           (PTLT)
  techlist_begin <tech> … techlist_end                              (THLT)
  salvagemechs_begin <mek> <int> <int> <int> … salvagemechs_end     (SMHL)
  salvageweapons_begin <weapon> <int> <int> <int> … salvageweapons_end (SWNL)
  equipment_begin <item> <price> … equipment_end                    (EQUP)
  news_begin <lines> news_end                                       (NEWS)
  contract_begin <lines> contract_end                               (CTNT)
campaign_end
```

* Names are at most 16 characters. Weapons are names from the
  [weapon table](#name-tables).
* Equipment items are `engine` (4 numbers), `heatsink`,
  `doubleheatsink`, `heatsink_upgrade`, `heatsink_downgrade`, `case`,
  `jumpjets`, `ferro_upgrade`, `endo_upgrade`, `armor_allocation` and
  `masc` (1 number each).
* A list given twice is written twice, but the chunk size only counts the
  last copy. The following chunk then overwrites the end of the campaign
  chunk, which happens in the retail `bet4cam1`.

```
pilot_begin | tech_begin
  name <32 chars>  chassis <16>  config <16>  wage <int>
  gunnery <s16>  rubberband_range <s16>  sleep_range <s16>  target_range <s16>
  pilot_skill <s16>  mech_affil <s16>  personality <s16>  voice_id <s16>
  dossier_begin <lines> dossier_end           (DSSR; a tech keeps all, a pilot the last)
pilot_end | tech_end                          (PILT / TECH)

light_begin  position <x> <y> <z>  radius <r>  light_end            (MLIT)

weather_begin                                                        (WTHR, 0x950 bytes)
  type <none|rain|snow|hail|dust|user>
  color <0..255> | colorscale <lo> <hi>          (up to 32 colours)
  random_percentage <int>  random_min <x y z>  random_max <x y z>
  velocity <x y z>  parsec <int>
  patch_begin <0..8>
    type …  placement <viewer|independent>  position <x y z>
    color … | colorscale …  death <time|distance|volume>
    lifetime <int> | distance <float>
    colordef <time|distance> | distancetype <y|x|z|length|volume>
    velocity …  parsec …  random_percentage …  random_min …  random_max …
    volume_min <x y z>  volume_max <x y z>  shape <point|line|square|cddc>
  patch_end
weather_end
```

## Name tables

WASM looks words up case-insensitively in tables in its data segment. A
look-up runs from the start of its table **until the first empty entry**,
and several tables aren't closed off. Such a look-up runs on into the
following tables and accepts their words too, with *their* values. The
"Also accepted" notes below list those extra words; they are unintended.
They're probably the "extra codes" found in hex dumps of `WASM.EXE`.

### Task types

Used by: `task` type.

| Word | Value |
|---|---|
| `spinner` | 0 |
| `colorspin` | 1 |
| `flycircle` | 2 |
| `animator` | 3 |
| `ambientsound` | 4 |
| `path` | 5 |

### Star dispositions

Used by: `star` disposition.

| Word | Value |
|---|---|
| `FRIENDLY` | 0 |
| `ENEMY` | 1 |
| `NEUTRAL` | 2 |

`FOLLOWER` and `LEADER` belong to the gp_spec authority table that follows. A missing or unknown disposition becomes 1 (`ENEMY`).

### gp_spec authority

Used by: `gp_spec` authority (leader).

| Word | Value |
|---|---|
| `FOLLOWER` | 0 |
| `LEADER` | 1 |

### gp_spec controller

Used by: `gp_spec` controller.

| Word | Value |
|---|---|
| `USER` | 0 |
| `REMOTE` | 1 |
| `INTERNAL` | 2 |

### Objective priority

Used by: mission table priority.

| Word | Value |
|---|---|
| `PRIMARY` | 1 |
| `SECONDARY` | 2 |
| `TERTIARY` | 4 |
| `RETURN` | 8 |
| `DEFAULT` | 0 |
| `NONE` | 0 |

### Actions

Used by: actions and applicable actions.

| Word | Value |
|---|---|
| `NO_ACTION` | 0 |
| `ALL` | 0xfffff |
| `ANNIHILATE` | 1 |
| `BEGIN` | 0x10 |
| `DESTROY` | 2 |
| `DEFEND` | 4 |
| `GOTO` | 0x100 |
| `LEAVE` | 0x2000 |
| `END` | 0x80 |
| `RECON` | 8 |
| `RETURN` | 0x20 |
| `SLEEP` | 0x400 |
| `SURRENDER` | 0x40 |
| `WAIT` | 0x200 |
| `SHUTDOWN` | 0x800 |
| `EXPLODE` | 0x1000 |
| `MSNSUCCEED` | 0x10000 |
| `MSNFAIL` | 0x20000 |
| `OBJSHOW` | 0x40000 |
| `OBJFAIL` | 0x80000 |
| `OBJSUCCEED` | 0x100000 |
| `MSNRESET` | 0x200000 |
| `OBJRESET` | 0x400000 |

Mission tables use one word. Applicable-action lists join words with `;` (for example `DESTROY;DEFEND;RECON`) and are stored as a bit mask; `.` means none. `BEGIN` also sets `RETURN`. Game things, navpoints and gp_specs keep only 16 bits, so `ALL` is stored as 0xffff there. A list longer than 63 characters is cut off.

### Collision functions

Used by: `set_collision`, `collision`.

| Word | Value |
|---|---|
| `orthorect` | 0 |
| `cylinder` | 1 |
| `ceiling` | 2 |
| `orthorotate` | 3 |
| `null` | 4 |
| `ground` | 5 |
| `sphere` | 6 |
| `allpoly` | 7 |

### Palette day times

Used by: `palette_grp` day time.

| Word | Value |
|---|---|
| `day` | 0 |
| `dusk` | 1 |
| `night` | 2 |
| `ir` | 3 |

### Object types

Used by: `object` type.

| Word | Value |
|---|---|
| `.` | 0 |
| `none` | 0 |
| `flame` | 0x10 |
| `explosion` | 0x20 |
| `scrounge` | 0x30 |
| `chunklet` | 0x40 |
| `chunk` | 0x50 |
| `rotator` | 0x60 |
| `hidden` | 0x70 |
| `far` | 0x90 |
| `near` | 0xa0 |
| `landmine` | 0xb0 |
| `expendable` | 0xc0 |
| `mirage` | 0x8c0 |
| `terrain` | 0x800 |

The values are flags in the object's type field.

### Frame fill types

Used by: `frame_prj` fill.

| Word | Value |
|---|---|
| `opaque` | 1 |
| `xparent` | 2 |
| `xlucent` | 3 |
| `glass` | 4 |

### Frame flags

Used by: `frame_prj` flag.

| Word | Value |
|---|---|
| `always` | 0xffff |
| `never` | 0 |
| `int` | 0xff |
| `int_1` | 0x81 |
| `int_2` | 0x82 |
| `int_3` | 0x84 |
| `int_4` | 0x88 |
| `int_5` | 0x90 |
| `int_6` | 0xa0 |
| `int_7` | 0xc0 |
| `ext` | 0xff00 |
| `ext_1` | 0x8100 |
| `ext_2` | 0x8200 |
| `ext_3` | 0x8400 |
| `ext_4` | 0x8800 |
| `ext_5` | 0x9000 |
| `ext_6` | 0xa000 |
| `ext_7` | 0xc000 |

### Object locations

Used by: `objloc` location.

| Word | Value |
|---|---|
| `hd` | 1 |
| `ct` | 3 |
| `rt` | 2 |
| `lt` | 4 |
| `ra` | 5 |
| `la` | 6 |
| `rl` | 7 |
| `ll` | 8 |

Unknown locations become `hd`.

### Gamepiece classes

Used by: `gamepiece` class.

| Word | Value |
|---|---|
| `null` | 0 |
| `mw2mech` | 1 |
| `mw2truck` | 2 |
| `mw2artillery` | 3 |
| `mw2tank` | 4 |
| `mw2helicopter` | 5 |
| `mw2wanderer` | 6 |
| `mw2door` | 7 |
| `mw2aerotech` | 8 |

Values above 8 are rejected, so of the extra words only those with a value up to 8 work (e.g. `BWDTABLE` = 1 acts as `mw2mech`).

Also accepted: every word of the tables that follow (Project table names, Weather types, Weather placement, Weather death, Weather colordef, Weather distance types, Weather shapes, Months, Weapons, Ammunition), with their values.

### Project table names

Used by: (project table names, used in messages).

| Word | Value |
|---|---|
| `ANIMTABL` | 3 |
| `BWDTABLE` | 1 |
| `CPTTABLE` | 5 |
| `GEOTABLE` | 2 |
| `HUDTABLE` | 6 |
| `MAPTABLE` | 9 |
| `MGDTABLE` | 7 |
| `PALTABLE` | 4 |
| `PIC_HDR` | 0xd |
| `XYCTABLE` | 0xe |
| `SHPTABLE` | 0xc |
| `SNDTABLE` | 0xa |
| `LUMTABLE` | 0xb |

Used only in warning messages.

Also accepted: every word of the tables that follow (Weather types, Weather placement, Weather death, Weather colordef, Weather distance types, Weather shapes, Months, Weapons, Ammunition), with their values.

### Weather types

Used by: weather `type`.

| Word | Value |
|---|---|
| `none` | 0 |
| `rain` | 1 |
| `snow` | 2 |
| `hail` | 3 |
| `dust` | 4 |
| `user` | 5 |

Also accepted: every word of the tables that follow (Weather placement, Weather death, Weather colordef, Weather distance types, Weather shapes, Months, Weapons, Ammunition), with their values.

### Weather placement

Used by: weather `placement`.

| Word | Value |
|---|---|
| `viewer` | 0 |
| `independent` | 1 |

Also accepted: every word of the tables that follow (Weather death, Weather colordef, Weather distance types, Weather shapes, Months, Weapons, Ammunition), with their values.

### Weather death

Used by: weather `death`.

| Word | Value |
|---|---|
| `time` | 0 |
| `distance` | 1 |
| `volume` | 2 |

Also accepted: every word of the tables that follow (Weather colordef, Weather distance types, Weather shapes, Months, Weapons, Ammunition), with their values.

### Weather colordef

Used by: weather `colordef`.

| Word | Value |
|---|---|
| `time` | 0 |
| `distance` | 1 |

Also accepted: every word of the tables that follow (Weather distance types, Weather shapes, Months, Weapons, Ammunition), with their values.

### Weather distance types

Used by: weather `distancetype`.

| Word | Value |
|---|---|
| `y` | 0 |
| `x` | 1 |
| `z` | 2 |
| `length` | 3 |
| `volume` | 4 |

Also accepted: every word of the tables that follow (Weather shapes, Months, Weapons, Ammunition), with their values.

### Weather shapes

Used by: weather `shape`.

| Word | Value |
|---|---|
| `point` | 0 |
| `line` | 1 |
| `square` | 2 |
| `cddc` | 3 |

Also accepted: every word of the tables that follow (Months, Weapons, Ammunition), with their values.

### Months

Used by: campaign `month`.

| Word | Value |
|---|---|
| `Jan` | 0 |
| `Feb` | 1 |
| `Mar` | 2 |
| `Apr` | 3 |
| `May` | 4 |
| `Jun` | 5 |
| `Jul` | 6 |
| `Aug` | 7 |
| `Sep` | 8 |
| `Oct` | 9 |
| `Nov` | 0xa |
| `Dec` | 0xb |

Also accepted: every word of the tables that follow (Weapons, Ammunition), with their values.

### Weapons

Used by: campaign weapon lists.

`LRM20` 0, `LRM15` 1, `LRM10` 2, `LRM5` 3, `SRM6` 4, `SRM4` 5, `SRM2` 6, `SSRM6` 7, `SSRM4` 8, `SSRM2` 9, `MGun` 0xa, `Gauss` 0xb, `AC2X` 0xc, `AC5X` 0xd, `AC10X` 0xe, `AC20X` 0xf, `AC2U` 0x10, `AC5U` 0x11, `AC10U` 0x12, `AC20U` 0x13, `Flamer` 0x14, `PPC` 0x15, `LLas` 0x16, `MLas` 0x17, `SLas` 0x18, `LPLas` 0x19, `MPLas` 0x1a, `SPLas` 0x1b, `Narc` 0x1c, `AMS` 0x1d, `Nuke` 0x1e, `Inferno` 0x1f, `Torpedo` 0x20, `InfSSRM` 0x21, `ArrowIV` 0x22, `iLRM20` 0x23, `iLRM15` 0x24, `iLRM10` 0x25, `iLRM5` 0x26, `iSRM6` 0x27, `iSRM4` 0x28, `iSRM2` 0x29, `iSSRM2` 0x2a, `iMGun` 0x2b, `iGauss` 0x2c, `iAC2` 0x2d, `iAC5` 0x2e, `iAC10` 0x2f, `iAC20` 0x30, `iAC10U` 0x31, `iAC10X` 0x32, `iFlamer` 0x33, `iPPCX` 0x34, `iPPC` 0x35, `iLLasX` 0x36, `iLLas` 0x37, `iMLas` 0x38, `iSLas` 0x39, `iLPLas` 0x3a, `iMPLas` 0x3b, `iSPLas` 0x3c, `iNarc` 0x3d, `iAMS` 0x3e, `iInferno` 0x3f, `iInfSSRM` 0x40, `iArrowIV` 0x41

Also accepted: every word of the tables that follow (Ammunition), with their values.

### Ammunition

Used by: salvage weapon lists (second look-up).

`LRM20_ammo` 0x2710, `LRM15_ammo` 0x4e20, `LRM10_ammo` 0x7530, `LRM5_ammo` 0x9c40, `SRM6_ammo` 0xc350, `SRM4_ammo` 0xea60, `SRM2_ammo` 0x11170, `SSRM6_ammo` 0x13880, `SSRM4_ammo` 0x15f90, `SSRM2_ammo` 0x186a0, `MGun_ammo` 0x1adb0, `Gauss_ammo` 0x1d4c0, `AC2X_ammo` 0x1fbd0, `AC5X_ammo` 0x222e0, `AC10X_ammo` 0x249f0, `AC20X_ammo` 0x27100, `AC2U_ammo` 0x29810, `AC5U_ammo` 0x2bf20, `AC10U_ammo` 0x2e630, `AC20U_ammo` 0x30d40, `Narc_ammo` 0x46cd0, `AMS_ammo` 0x493e0, `Nuke_ammo` 0x4baf0, `Inferno_ammo` 0x4e200, `Torpedo_ammo` 0x50910, `InfSSRM_ammo` 0x53020, `ArrowIV_ammo` 0x55730, `iLRM20_ammo` 0x57e40, `iLRM15_ammo` 0x5a550, `iLRM10_ammo` 0x5cc60, `iLRM5_ammo` 0x5f370, `iSRM6_ammo` 0x61a80, `iSRM4_ammo` 0x64190, `iSRM2_ammo` 0x668a0, `iSSRM2_ammo` 0x68fb0, `iMGun_ammo` 0x6b6c0, `iGauss_ammo` 0x6ddd0, `iAC2_ammo` 0x704e0, `iAC5_ammo` 0x72bf0, `iAC10_ammo` 0x75300, `iAC20_ammo` 0x77a10, `iAC10U_ammo` 0x7a120, `iAC10X_ammo` 0x7c830, `iNarc_ammo` 0x975e0, `iAMS_ammo` 0x99cf0, `iInferno_ammo` 0x9c400, `iInfSSRM_ammo` 0x9eb10, `iArrowIV_ammo` 0xa1220

The ammunition table ends with an empty word, so an empty name looks up as 0.

---

## bwd2wld

`bwd2wld` turns a BWD back into WLD text:

```
bwd2wld [/p=projdir] input.bwd [output.wld | -]     one file
bwd2wld [/p=projdir] mission.mwm [outdir]           every BWD (and the texts) of a mission archive
bwd2wld [/p=projdir] directory [outdir]             every .bwd file in a folder (default: the same folder)
bwd2wld [/p=projdir] /all [outdir]                  every BWD in MW2.PRJ (default outdir: wld)
```

It needs the same `MW2.PRJ` as WASM (`/p=`, then `MW2PROJ`, then the
current directory) to turn resource numbers back into names. The result
assembles with this WASM to **the same bytes as the input**. That has been
checked for all 2,560 BWDs in the Mercenaries `MW2.PRJ`, the 361 BWDs in
the CD's multiplayer `.MWM` files, the 66 RMG templates, the DEM1/DEM2
samples and the test worlds: `make roundtrip PRJDIR=…` decompiles,
reassembles and compares them all.

What it can't give back:

* **Names.** BWD files keep object indices, not names, so objects are
  called `o<index>_`, stars `st<n>`, alliances `al<n>`, and a reference
  to nothing `nil_`. Objects without a name (index 0) are written without
  `name=`.
* **Comments, layout and the original order** of the planet commands.
  These are written at the top in a fixed order.
* **Values that WASM computes**, such as the DTBL totals, which come out
  the same when the file is assembled.

Lines starting with `#!` (and messages on stderr) mark anything that does
not reassemble exactly; the exit code is then 1. In the shipped data this
only happens where `MW2.PRJ` changed after a BWD was built. A file that was
missing from the project at the time (id −1) is in it now, or a loadout
got a different number. The WLD is still correct, but WASM now writes the
current number.

Two quirks of the shipped data need special handling:

* **Collision −1 after another collision function.** Some objects use −1,
  which the DOS WASM can only produce before the first `set_collision`.
  The shipped data contains such objects later in the file, so it wasn't
  all built with this WASM. bwd2wld writes `set_collision -1`, which this
  port's WASM accepts.
* **Campaign fields and lists given twice.** When a name was set twice,
  leftovers of the longer value stay behind it; bwd2wld writes both values
  in order. When a list was given twice (`bet4cam1`), the chunk is cut
  inside the second copy; bwd2wld writes a list of the same size and an
  unused news block, so WASM computes the same chunk size.
