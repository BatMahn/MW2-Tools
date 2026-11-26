# MechWarrior 2: Mercenaries – native WASM and STRIPWLD

Native rewrites of the two DOS mission-building tools from the
`\TOOLS` folder of the *MechWarrior 2: Mercenaries* CD:

| Tool | Original | What it does |
|---|---|---|
| `wasm` | `WASM.EXE` (World Assembler, "Mercenaries Edition", rev 1.22) | Compiles a text world file (`.WLD`) into a binary world file (`.BWD`). |
| `stripwld` | `STRIPWLD.EXE` (stripwld.c 1.15, 1996) | Follows a mission's `include` lines and writes the batch file that runs WASM on each world file and packs the results into a `.mwm` (or adds them to `MW2.PRJ`). |

The originals are 32-bit DOS protected-mode programs (Watcom C with the
CauseWay and DOS/4GW extenders). They can't be turned into 64-bit programs
mechanically, so both tools were decompiled and rewritten in portable C99.
They build on macOS, Linux and 64-bit Windows.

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


## Documentation

* [docs/MISSIONS.md](docs/MISSIONS.md): how missions ("levels") are put together: mission codes, the planet file, time of day and palette codes, the career's contract chain, random missions and `.MWM` multiplayer missions.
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

Without `-t`/`-x`, STRIPWLD's batch file calls Activision's internal tools
(`adddata`, `symbolgn`, `symtable`) to add the world files to `MW2.PRJ`.
Those tools were never released, so only the `.mwm` route can actually be
used.

## Building

macOS / Linux:

```
make            # -> bin/wasm, bin/stripwld
Prebuilt Windows (x64), macOS (universal) and Linux (x64) binaries are attached to each
[GitHub release](https://github.com/BatMahn/MW2-Tools/releases), built by
`.github/workflows/build.yml`.
make test       # needs MW2PROJ=/path/to/dir/with/MW2.PRJ (see below)
```

Windows (MinGW-w64 from Linux/macOS): `make windows` builds
`bin/win64/wasm.exe` and `bin/win64/stripwld.exe`. To build with Visual
Studio, run these from a Developer Command Prompt:

```
cl /O2 /Fe:wasm.exe wasm\src\*.c
cl /O2 /Fe:stripwld.exe stripwld\src\stripwld.c
```

## Tests

```
cd tests
./run_tests.sh ../bin/wasm ../bin/stripwld /path/to/Mercs/MERCS
```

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
