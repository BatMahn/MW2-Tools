# BWD file format (as written by WASM rev 1.22, Mercenaries)

This reference was worked out during the decompilation. All values are
little endian. `s16`/`s32` are signed. A *file ref* is a `s16` project id
(`-1` = not found, `-2` = on disk only) followed by the name, up to 8
characters, NUL padded.

Every chunk starts with a 4-byte tag and a `u32` chunk size (header
included). Variable-length chunks are padded to a multiple of 4.

## File layout

```
"BWD\0"  u32 file size  u32 largest chunk size     (12 bytes)
"REV\0"  0x0c           "1.22"                     revision of WASM
"DTBL"   0x1c           static data table (always present)
PLNT, PALG, TERR, CLIM, LITE, VWSP, INIT           (only when used, in this order)
...all other chunks in source order...
```

`DTBL` (0x1c): +0x08 u16 gamepieces, +0x0a u16 mech gamepieces, +0x0c u16
objects outside fixed parents, +0x0e u16 objects, +0x10 u16 top-level
objects, +0x14 u16 tasks, +0x16 u16 animator tasks, +0x18 u32 total size
of the referenced animation resources.

## Fixed chunks (filled in by several keywords)

| Chunk | Size | Keywords | Contents |
|---|---|---|---|
| PLNT | 0x50 | `planet`, `planet2`, `planet3` | +08 gravity (16.16), +10..1c longs; planet2 +24..38; planet3 +3c..4c |
| PALG | 0x30 | `palette_grp`, `palette_misc` | 4 dayparts × 4 palette ids (+08), misc palette ids (+28) |
| TERR | 0x18 | `terrain` | +08 long, +0c/+10 16.16 values, +14/+16 s16 |
| CLIM | 0x20 (0x1e written) | `planet` | +0c s16 |
| LITE | 0x28 | `light`, `ambient`, `shadedist` | +10 direction x,y,z, +1c s16 ambient, +1e s16 type, +20 shade dist, +24 flag |
| VWSP | 8 + 0x20·n | `window` | per window: index, 6 longs, s16 (+1c) |
| INIT | 0x1c (0x1a written) | `now` | +10 long, +14 s16 |

## Chunks appended in source order

| Tag | Size | Keyword | Notes |
|---|---|---|---|
| OBJ | 0x3c+ | `object`, `multiobject` | +08 s16 name idx, +0a s16 parent (-1 world, -2 fixed), +0c s16 collision fn, +0e 3 scale (int), +1a 3 angles (16.16), +26 3 position, +32 s16, +34 s32 type flags, +38 s16 GEO id, +3a file name when not in the project |
| BLK / ELSB / ENDB | 0x20 / 8 / 8 | `block`, `elseblock`, `endblock` | BLK: 6 longs (bounding box) |
| GT | 0x4c | `gamething` | 4 × (s16 obj, s16 alt obj) for block + else blocks, +18 s16, +1a s16 applicable actions, +1c flags (0x100 flag, 0x8000 chunky, 0x400 target, 0x800 never, 0x1000 always), +20/+36 texts (21) |
| TSK | 0x0e+ | `task` | +08 s16 task type, +0a s32, +0e "objidx;params" |
| POS / ROT | 0x18 | `position`, `rotate` | s16 obj, then 3 longs (ROT in 16.16) |
| OBJL / BTHG / XPLO / LITO / SCRG / THNG / EYEO | 0x0c–0x10 | `objloc`, `booyowthing`, `xplode`, `lightobj`, `scrounge`, `thing`, `eyeobj` | s16 object index (+ small params) |
| NAVP | 0x50 | `navpoint` | x,y,z, angle 16.16, s16 enable, flags, key, group, radius, s16 actions, text (21) |
| NAVO | 0x10 | `navobject` | |
| GP | 0x0c | `gamepiece` | s16 obj, s16 class (mw2mech=1 …) |
| GPS | 0x64 | `gp_spec` | s16 MEK id, s16 chassis id, u8 star, u8 leader, u8 controller, 8 × s16, s16 actions, flags, chassis name (+24), MEK name (+2d), call sign (+36), text (+4c) |
| STBL / GTBL | 8 + 12·n | `scenario_table`, `gp_chassis_table` | names / file refs |
| STAR | 8 + 0x18·n | `star` | alliance index, disposition, formation name (16) |
| MTBL | 0x26 + 0x97·n | `mission` | header: star, time, audio refs (S/F); per objective: action, type, and-flag, 9 activations, time, priority, criticality, target ref, audio refs, star target, text (63) |
| INCL | 0x0c+ | `include` | file ref |
| ANIM / CPTF / PITF / VPTF / HUDF / MGDF / BMPJ / FPRJ | 0x0c+ | `animfile`, `cptfile`, … | file refs |
| MUSI / LTBL / ASND | 0x18 | `music`, `luma`, `animsound` | file ref |
| HTXT / SUPS | 0x18 | `hidden_text`, `supscreen` | 15/16 characters |
| BMID / BSEC / BMEN | 0x0c | `3dbitmap_*` | |
| HRZM / GNDM / SKYM | 0x10+ | `horizon_map`, `ground_map`, `sky_map` | |
| PLGO | 0x20 | `polyoffset` | |
| BLKX | 0x2c | `block_xform` | 3 scale, 3 angles (16.16), 3 position |
| REPR / ENDR | 8 | `rep`, `endrep` | |
| MON / MOFF | 8 | `mangle_on`, `mangle_off` | |
| POFO | 0x0c | `hdpof` … `ljpof` | |
| ANM2 | 0x14+ | `anim_2d` | frame SHP ids |
| CAMO | 0x10 | `camo` | |
| VIEW / AFFL | 0x10 / 0x0c | `view`, `affiliation` | |
| ORDR / PDSC | text | `orders_begin`, `planet_desc_begin` | raw lines |
| SDSC | 0x48 | `sdesc` | |
| PTBL / FTBL | 0x48+0x1c·n / 0x18+0x0c·n | `path`, `formation` | |
| CPGN, PILT, TECH, MLIT, WTHR | various | campaign blocks | see `campaign.c` |

See `wasm/src/cmds.c` and `wasm/src/campaign.c` for the exact layout of
every field.
