#!/bin/bash
# Run the native wasm over every T*.WLD; outputs in <casedir>/native
D=$(cd "$1" && pwd); W=$2; P=$3
mkdir -p "$D/native"
for f in "$D"/FIX*.WLD; do
  n=$(basename "$f" .WLD)
  cp "$f" "$D/native/$n.wld"
  ( cd "$D/native" && "$W" /p=$P $n.wld $n.bwd > /dev/null )
done
for f in "$D"/T*.WLD; do
  n=$(basename "$f" .WLD)
  cp "$f" "$D/native/$n.wld"
  ( cd "$D/native" && "$W" /p=$P $n.wld $n.bwd > $n.OUT; echo $? > $n.RC )
done
