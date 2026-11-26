#!/bin/bash
# Run the original WASM.EXE under DOSBox over every T*.WLD in a directory.
# usage: run_oracle.sh <casedir> <WASM.EXE> <MW2.PRJ>
set -e
D=$(cd "$1" && pwd)
mkdir -p "$D/orig/MERCS"
cp "$2" "$D/orig/WASM.EXE"
[ -e "$D/orig/MERCS/MW2.PRJ" ] || ln "$3" "$D/orig/MERCS/MW2.PRJ" 2>/dev/null || cp "$3" "$D/orig/MERCS/MW2.PRJ"
B="$D/orig/RUN.BAT"
: > "$B"
for f in "$D"/FIX*.WLD; do
  n=$(basename "$f" .WLD)
  cp "$f" "$D/orig/"
  printf 'wasm /p=c:\\mercs %s.wld %s.bwd > nul\r\n' $n $n >> "$B"
done
for f in "$D"/T*.WLD; do
  n=$(basename "$f" .WLD)
  cp "$f" "$D/orig/"
  printf 'wasm /p=c:\\mercs %s.wld %s.bwd > %s.out\r\n' $n $n $n >> "$B"
  for e in 1 2 3 4 255; do printf 'if errorlevel %s echo rc%s. >> %s.rc\r\n' $e $e $n >> "$B"; done
done
CONF=$(mktemp /tmp/dbXXXX.conf)
cat > $CONF <<EOC
[sdl]
output=surface
[cpu]
cycles=max
core=dynamic
[dosbox]
memsize=32
[mixer]
nosound=true
[autoexec]
mount c $D/orig
c:
call run.bat
exit
EOC
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 1200 dosbox -conf $CONF -noconsole >/dev/null 2>&1 || true
rm -f $CONF
