#!/bin/bash
# Regression tests: compare the native wasm / stripwld with the output of the
# original DOS programs (recorded under expected/).
#
#   ./run_tests.sh <wasm> <stripwld> <dir containing MW2.PRJ>
#
# The project file is the one from the MechWarrior 2: Mercenaries CD
# (\MERCS\MW2.PRJ) - it is needed because WASM looks names up in it.
#
# Cases listed in known_ub.txt deliberately leave out required fields; the
# original then reads uninitialised memory, so those results are reported
# but not counted as failures.

set -u
WASM=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
STRIP=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
PRJ=${3:-${MW2PROJ:-}}
HERE=$(cd "$(dirname "$0")" && pwd)

if [ -z "$PRJ" ] || [ ! -e "$PRJ/MW2.PRJ" -a ! -e "$PRJ/mw2.prj" ]; then
  echo "usage: $0 <wasm> <stripwld> <directory with MW2.PRJ from the Mercenaries CD>"
  exit 2
fi
PRJ=$(cd "$PRJ" && pwd)

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
cp "$HERE"/cases/*.WLD "$TMP"/

pass=0; fail=0; ub=0
cd "$TMP"
for f in FIX*.WLD; do
  n=${f%.WLD}
  "$WASM" /p="$PRJ" $n.WLD $n.bwd > /dev/null
  if cmp -s $n.bwd "$HERE/expected/$n.bwd"; then pass=$((pass+1)); else echo "FAIL $n (fixture)"; fail=$((fail+1)); fi
done
for f in T*.WLD; do
  n=${f%.WLD}
  mv $f $n.wld
  "$WASM" /p="$PRJ" $n.wld $n.bwd > $n.out 2>/dev/null
  rc=$?
  problems=""
  if [ -e "$HERE/expected/$n.bwd" ]; then
    cmp -s $n.bwd "$HERE/expected/$n.bwd" || problems="$problems bwd"
  else
    [ -e $n.bwd ] && problems="$problems bwd-should-not-exist"
  fi
  [ "$rc" = "$(cat "$HERE/expected/$n.rc")" ] || problems="$problems exit-code($rc)"
  cmp -s $n.out "$HERE/expected/$n.out" || problems="$problems console"
  if [ -z "$problems" ]; then
    pass=$((pass+1))
  elif grep -qx "$n" "$HERE/known_ub.txt"; then
    ub=$((ub+1))
  else
    echo "FAIL $n:$problems"
    fail=$((fail+1))
  fi
done

# stripwld: batch file output for a small test mission
mkdir -p sw/mercs && cp -r "$HERE/stripwld/TMIS" sw/ && ln -s "$PRJ/MW2.PRJ" sw/mercs/MW2.PRJ 2>/dev/null || cp "$PRJ"/[Mm][Ww]2.[Pp][Rr][Jj] sw/mercs/MW2.PRJ
cd sw
i=0
while IFS= read -r args; do
  i=$((i+1))
  # shellcheck disable=SC2086
  "$STRIP" $args > s$i.txt 2>/dev/null
  if cmp -s s$i.txt "$HERE/stripwld/expected/s$i.txt"; then pass=$((pass+1)); else echo "FAIL stripwld case $i ($args)"; fail=$((fail+1)); fi
done < "$HERE/stripwld/cases.txt"

echo "passed $pass, failed $fail, known undefined-behaviour cases $ub"
[ $fail -eq 0 ]
