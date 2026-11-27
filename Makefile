# Native builds of the MechWarrior 2: Mercenaries world tools.
#
#   make            build wasm and stripwld for this machine (macOS / Linux)
#   make test PRJDIR=<dir with MW2.PRJ>   byte-compare against tests/expected
#   make roundtrip PRJDIR=<dir with MW2.PRJ>   decompile + reassemble every BWD
#   make windows    cross-compile wasm.exe / stripwld.exe / bwd2wld.exe with MinGW-w64
#
# Windows with MSVC: see README.md (one cl command per tool).

CC      ?= cc
CFLAGS  ?= -O2
CFLAGS  += -std=c99 -Wall -Wextra -Wno-unused-parameter -D_DEFAULT_SOURCE -D_POSIX_C_SOURCE=200809L -D_DARWIN_C_SOURCE
MINGW   ?= x86_64-w64-mingw32-gcc

WASM_SRC = wasm/src/main.c wasm/src/parse.c wasm/src/cmds.c wasm/src/campaign.c \
           wasm/src/core.c wasm/src/prj.c wasm/src/crt.c wasm/src/scan.c \
           wasm/src/mem.c wasm/src/dseg.c
WASM_HDR = $(wildcard wasm/src/*.h)

B2W_SRC  = bwd2wld/src/bwd2wld.c wasm/src/core.c wasm/src/prj.c wasm/src/crt.c \
           wasm/src/scan.c wasm/src/mem.c wasm/src/dseg.c

all: bin/wasm bin/stripwld bin/bwd2wld

bin/wasm: $(WASM_SRC) $(WASM_HDR)
	@mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $(WASM_SRC) -lm

bin/stripwld: stripwld/src/stripwld.c
	@mkdir -p bin
	$(CC) $(CFLAGS) -Wno-format-truncation -Wno-stringop-truncation -o $@ $< 2>/dev/null || \
	$(CC) $(CFLAGS) -o $@ $<

bin/bwd2wld: $(B2W_SRC) $(WASM_HDR)
	@mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $(B2W_SRC) -lm

windows: bin/win64/wasm.exe bin/win64/stripwld.exe bin/win64/bwd2wld.exe

bin/win64/wasm.exe: $(WASM_SRC) $(WASM_HDR)
	@mkdir -p bin/win64
	$(MINGW) -std=c99 -O2 -static -o $@ $(WASM_SRC) -lm

bin/win64/bwd2wld.exe: $(B2W_SRC) $(WASM_HDR)
	@mkdir -p bin/win64
	$(MINGW) -std=c99 -O2 -static -o $@ $(B2W_SRC) -lm

bin/win64/stripwld.exe: stripwld/src/stripwld.c
	@mkdir -p bin/win64
	$(MINGW) -std=c99 -O2 -static -o $@ $<

# make test PRJDIR=/path/to/Mercs/MERCS   (folder holding MW2.PRJ from the CD)
test: all
	cd tests && ./run_tests.sh ../bin/wasm ../bin/stripwld $(PRJDIR)

# make roundtrip PRJDIR=/path/to/Mercs/MERCS [MWM="/path/to/MISSIONS/*.MWM"]
roundtrip: bin/wasm bin/bwd2wld
	python3 tests/tools/roundtrip.py bin/wasm bin/bwd2wld $(PRJDIR) tests/expected/*.bwd $(MWM) \
	    --skip $$(tr '\n' ',' < tests/known_ub.txt) -o /tmp/bwd2wld-roundtrip

clean:
	rm -rf bin

.PHONY: all windows test roundtrip clean
