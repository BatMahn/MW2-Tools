# MechWarrior 2: Mercenaries – native WASM, STRIPWLD and BWD decompiler

Native rewrites of the two DOS mission-building tools from the
`\TOOLS` folder of the *MechWarrior 2: Mercenaries* CD:

| Tool | Original | What it does |
|---|---|---|
| `wasm` | `WASM.EXE` (World Assembler, "Mercenaries Edition", rev 1.22) | Compiles a text world file (`.WLD`) into a binary world file (`.BWD`). |
| `stripwld` | `STRIPWLD.EXE` (stripwld.c 1.15, 1996) | Follows a mission's `include` lines and writes the batch file that runs WASM on each world file and packs the results into a `.mwm` (or adds them to `MW2.PRJ`). |
| `bwd2wld` | – (new) | The reverse of WASM: turns `.BWD` files, whole `.MWM` missions or every BWD in `MW2.PRJ` back into `.WLD` text that WASM assembles to the same bytes. |

The originals are 32-bit DOS protected-mode programs (Watcom C with the
CauseWay and DOS/4GW extenders). They can't be turned into 64-bit programs
mechanically, so both tools were decompiled and rewritten in portable C99.
They build on macOS, Linux and 64-bit Windows. `bwd2wld` is built on the
same code.

## Status

* **Byte-identical output.** For the two demo missions on the CD (DEM1/DEM2,
  43 BWD files), the native `wasm` writes the same bytes as the original. It
  also matches on a regression suite of 83 test worlds that uses every WLD
  command, including odd input (CR/LF and ^Z handling, over-long lines,
  unknown names, nested blocks, 600 lines of random well-formed values).
  Console messages and exit codes match as well. The only exceptions are 6
  cases that leave out required fields on purpose (see below).
* **`stripwld`** prints exactly the same batch files as the original (same
  CR/LF line endings).
* The Mercenaries campaign blocks (`campaign_begin`, `pilot_begin`,
  `tech_begin`, `light_begin`, `weather_begin`) are implemented and tested.
* **`bwd2wld` round-trips everything on the CD.** All 2,560 BWDs in
  `MW2.PRJ`, the 361 BWDs in the multiplayer `.MWM` files, the RMG templates
  and the test worlds decompile to WLD that reassembles to the identical
  file. The only exception is 41 files where `MW2.PRJ` changed after they
  were built: a resource that was missing then is in it now, so WASM
  writes its current number.

### Differences from the original

* **Lines with missing required fields.** For example, `light 1,2,3`
  without its 4th value. The original then reads whatever is left on the
  stack, so the result is garbage that can't be reproduced. The port uses 0
  (or "invalid" where the original would have validated the value). The
  six affected test cases are listed in `tests/known_ub.txt`.
* **Unclosed activation tables.** The original loops forever if an
  activation table has more than 9 entries, and STRIPWLD loops forever if
  an alliance or star list isn't closed with `end`. The port stops instead.
* **File names are case-insensitive** on every OS, as they were on DOS.
  `/p=` also accepts a trailing `/` or `\`.
* **Symbol table numbering is detected** from the project instead of
  being fixed, so projects other than Mercenaries' work (see bwd2wld
  below). With the Mercenaries `MW2.PRJ` the result is the original's
  numbering.
* **`set_collision -1`** is accepted. It sets the start-up value again,
  which the retail BWDs use but the DOS WASM can't produce after the first
  `set_collision`. The DOS WASM ignores the line with a warning.

## Documentation

* [docs/WLD-COMMANDS.md](docs/WLD-COMMANDS.md): every WLD command WASM
  understands, with its arguments and the BWD chunk it writes, plus every
  word in its name tables. Commands missing from Activision's guide are
  marked.
* [docs/MISSIONS.md](docs/MISSIONS.md): how missions ("levels") fit
  together: mission codes, the planet file, time of day and palette codes,
  the career's contract chain, random missions and `.MWM` multiplayer
  missions.
* [docs/BWD-FORMAT.md](docs/BWD-FORMAT.md): the binary BWD chunk layout.

## Usage

```
wasm {/a}{/wX}{/v}{/p=pathname} input_file {output_file}
```

The options are the same as in the original (see `MW2DOC.HTM` on the CD).
`/p=` (or the `MW2PROJ` environment variable) must point to the folder that
contains `MW2.PRJ`. WASM looks names up in it.

```
stripwld [-t] missiondir projdir > build.bat      (same as the original)
stripwld -x [-w path/to/wasm] missiondir projdir   (new: build the .mwm directly)
```

`-x` is new in this port. It runs `wasm` for every world file in the right
order and writes `<mission>.mwm` itself (a tar archive in the same format
the DOS `tar.exe` wrote), so no batch file, DOS `tar` or DOSBox is needed.
It stops on the first file with warnings or errors, like the batch file
does (`wasmerr.txt` keeps the log).

Example, with the CD's demo missions copied to `~/mw2tools`:

```
cd ~/mw2tools
stripwld -x dem1 /path/to/Mercs/MERCS
cp dem1.mwm /path/to/Mercs/MERCS/MISSIONS/
```

### bwd2wld

```
bwd2wld [/p=projdir] input.bwd [output.wld | -]     one file
bwd2wld [/p=projdir] mission.mwm [outdir]           a whole mission archive
bwd2wld [/p=projdir] directory [outdir]             every .bwd file in a folder
bwd2wld [/p=projdir] /all [outdir]                  every BWD in MW2.PRJ
```

In directory mode the `.wld` files are written next to the `.bwd` files
unless an output folder is given. For example, on Windows:

```
bwd2wld /p=C:\MW2 C:\MW2\missions C:\MW2\missions-wld
```

For example, to get every Mercenaries mission as WLD source, and one
multiplayer mission as an editable folder:

```
bwd2wld /p=/path/to/Mercs/MERCS /all mercs-wld
bwd2wld /p=/path/to/Mercs/MERCS /path/to/Mercs/MERCS/MISSIONS/FRE3.MWM fre3
```

**Other MW2-engine projects.** The Mercenaries WASM has the numbers of
`MW2.PRJ`'s symbol tables built in (BWD names in table 1, GEO in table 2,
and so on), but the original *MechWarrior 2* `MW2.PRJ` numbers them
differently. Reading it with the built-in numbers gives every BWD the name
of an unrelated resource, such as `fm1_head` for a mission file. Both
`wasm` and `bwd2wld` now work the numbering out from the project itself:
BWD files store the names of the files they include next to their resource
numbers, and the table that matches those pairs is the right one. When a
project differs from Mercenaries, both tools print the numbering they use
(e.g. `BWD=2 GEO=1`). For the Mercenaries `MW2.PRJ` nothing changes.

BWD files don't keep names, so objects come out as `o<n>_`, stars as
`st<n>` and alliances as `al<n>`. Lines starting with `#!` mark anything
that wouldn't reassemble exactly (see the end of `docs/WLD-COMMANDS.md`).

Without `-t`/`-x`, STRIPWLD's batch file calls Activision's internal tools
(`adddata`, `symbolgn`, `symtable`) to add the world files to `MW2.PRJ`.
Those tools were never released, so only the `.mwm` route can actually be
used.

## Building

macOS / Linux:

```
make            # -> bin/wasm, bin/stripwld, bin/bwd2wld
make test PRJDIR=/path/to/Mercs/MERCS
```

Prebuilt Windows (x64), macOS (universal) and Linux (x64) binaries are
attached to each [GitHub release](https://github.com/BatMahn/MW2-Tools/releases),
built by `.github/workflows/build.yml`.

Windows (MinGW-w64 from Linux/macOS): `make windows` builds
`bin/win64/wasm.exe`, `bin/win64/stripwld.exe` and `bin/win64/bwd2wld.exe`. To build with Visual
Studio, run these from a Developer Command Prompt:

```
cl /O2 /Fe:wasm.exe wasm\src\*.c
cl /O2 /Fe:stripwld.exe stripwld\src\stripwld.c
cl /O2 /Fe:bwd2wld.exe bwd2wld\src\bwd2wld.c wasm\src\core.c wasm\src\prj.c wasm\src\crt.c wasm\src\scan.c wasm\src\mem.c wasm\src\dseg.c
```

## Tests

```
make test PRJDIR=/path/to/Mercs/MERCS
make roundtrip PRJDIR=/path/to/Mercs/MERCS MWM="/path/to/Mercs/MERCS/MISSIONS/*.MWM"
```

`make roundtrip` decompiles every BWD in `MW2.PRJ`, the given `.MWM` files
and the test worlds, reassembles them and compares the results byte for
byte (`tests/tools/roundtrip.py`, needs Python 3).

`tests/cases` holds the test worlds. `tests/expected` holds what the
original `WASM.EXE` / `STRIPWLD.EXE` produced for them, recorded under
DOSBox. The tests need `MW2.PRJ` from the Mercenaries CD, because WASM
resolves file names through its symbol tables.

`tests/tools/` contains the harness that produced the expected files.
`run_oracle.sh` runs the original EXE under DOSBox, `run_native.sh` runs
the port, and `compare.py` / `bwddiff.py` compare the results chunk by
chunk. `gen_cases.py` regenerates the cases.

## Source layout

```
wasm/src/main.c      command line, BWD writer, final checks
wasm/src/parse.c     the line dispatcher (keyword table, inline commands)
wasm/src/cmds.c      world/scenario commands (objects, blocks, missions, ...)
wasm/src/campaign.c  Mercenaries campaign/pilot/tech/light/weather blocks
wasm/src/core.c      object table, warnings, name tables, BWD includes
wasm/src/prj.c       MW2.PRJ reader (resources and symbol tables)
wasm/src/scan.c      sscanf with 32-bit DOS semantics
wasm/src/crt.c       Watcom C runtime look-alikes (text mode, ctype, ...)
wasm/src/mem.c       32-bit address space model (see below)
wasm/src/dseg.c      the original initialised data segment
stripwld/src/stripwld.c
bwd2wld/src/bwd2wld.c the decompiler (links the WASM modules for tables and sscanf)
docs/WLD-COMMANDS.md every command and name table
docs/BWD-FORMAT.md   chunk reference worked out during the decompilation
docs/MISSIONS.md     how missions, planets, palettes and campaigns fit together
```

Every function names the address of the routine it was decompiled from,
so it can be checked against a disassembly of the original.

**Why `mem.c` exists:** WASM copies several fixed global structures
(PLNT, PALG, TERR, CLIM, LITE, VWSP, INIT) straight into the BWD file and
stores 32-bit pointers inside the chunks it builds. Its keyword and value
tables also run into each other in memory, and the original's look-ups rely
on that. To reproduce the output exactly on a 64-bit host, the port keeps an
image of the original 32-bit data segment and addresses it with the original
addresses (`R32`/`W32`), and gives heap blocks 32-bit addresses too. The
big line dispatcher keeps its locals in a byte array laid out like the
original stack frame, because those locals carry values from one line to
the next.
