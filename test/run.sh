#!/bin/sh
# Usage: run.sh <llvm-mingw bin folder> <GTAIV.exe> <output folder>
# Builds the plugin and its test, and runs every case at the same time.
cd "$(dirname "$0")/.." || exit 1
"$1/i686-w64-mingw32-clang" -O2 -Wall -Wextra -mstackrealign -msse2 -shared -static -s -o AppRecipes.RadioVolume.asi radio_volume.c || exit 1
"$1/i686-w64-mingw32-clang" -O1 -Wall -Wextra -static -o "$3/test_radio_volume.exe" test/test_radio_volume.c || exit 1
for m in normal off unknown chained; do
    mkdir -p "$3/t-$m"
    cp AppRecipes.RadioVolume.asi AppRecipes.RadioVolume.ini "$3/t-$m/"
    [ $m = off ] && sed -i 's/Enabled=1/Enabled=0/' "$3/t-$m/AppRecipes.RadioVolume.ini"
    (timeout 60 "$3/test_radio_volume.exe" "$2" "$3/t-$m/AppRecipes.RadioVolume.asi" $m > "$3/t-$m/out.txt" 2>&1; echo "exit $?" >> "$3/t-$m/out.txt") &
done
wait
for m in normal off unknown chained; do
    echo "=== $m"
    cat "$3/t-$m/out.txt"
    echo "--- log and saved volume"
    head -4 "$3/t-$m/AppRecipes.RadioVolume.log"
    grep ChangeDb= "$3/t-$m/AppRecipes.RadioVolume.ini"
done
