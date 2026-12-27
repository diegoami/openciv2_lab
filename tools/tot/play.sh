#!/bin/sh
# Watch (or play) a one-map Test of Time scenario (docs/TOT.md, Try it).
#
#   CIVTOT_HOME=... CIVMGE_HOME=... tools/tot/play.sh [--play] [FOLDER/FILE.scn]
#
# CIVTOT_HOME: the Test of Time folder.  CIVMGE_HOME: a Multiplayer Gold
# folder (RULES.TXT, TERRAIN1.GIF, Tiles.dll ...); without it the HD art of
# `make hd-art` stands in for its pictures.  Both are only read: the game runs
# in a copy, TOT_PLAY (default ~/civ2-tot), made the first time, to which the
# scenario's folder is added.  FOLDER/FILE is looked for in CIVTOT_HOME and its
# Scenario folder; default FallRome/ROMFALL.scn.  --play: the main menu, for
# Begin Scenario, instead of the watched game.
set -e
here=$(cd "$(dirname "$0")/../.." && pwd)
play=${TOT_PLAY:-$HOME/civ2-tot}
watch=1
[ "$1" != --play ] || { watch=; shift; }
file=${1:-FallRome/ROMFALL.scn}
folder=$(dirname "$file")
[ -x "$here/build/OpenCiv2" ] || { echo "not built yet: make build HD_ART= OWN_ASSETS=   (in $here)" >&2; exit 1; }
[ -n "$CIVTOT_HOME" ] && [ -d "$CIVTOT_HOME" ] || { echo "set CIVTOT_HOME to the Test of Time folder" >&2; exit 1; }
from=
for d in "$CIVTOT_HOME" "$CIVTOT_HOME/Scenario"; do
    [ -n "$from" ] || [ ! -f "$d/$file" ] || from=$d/$folder
done
[ -n "$from" ] || { echo "no $file in $CIVTOT_HOME or its Scenario folder" >&2; exit 1; }
if [ ! -d "$play" ]; then
    if [ -n "$CIVMGE_HOME" ]; then
        [ -d "$CIVMGE_HOME" ] || { echo "no folder $CIVMGE_HOME (CIVMGE_HOME)" >&2; exit 1; }
        cp -rL "$CIVMGE_HOME" "$play.new"
        chmod -R u+w "$play.new"
    elif [ -d "$here/data/native/hd" ]; then
        mkdir "$play.new"
    else
        echo "neither CIVMGE_HOME (a Multiplayer Gold folder) nor the HD art (make hd-art): docs/TOT.md, Try it" >&2
        exit 1
    fi
    # (CIV.INI: the question about the heralds' memory answered)
    cp "$here/harness/CIV2.DAT" "$here/harness/CIV.INI" "$play.new/"
    mv "$play.new" "$play"
fi
[ -d "$play/$folder" ] || { cp -rL "$from" "$play/$folder"; chmod -R u+w "$play/$folder"; }
export CIV2_DATA="$here/data/native"
if [ -n "$watch" ]; then
    exec "$here/build/OpenCiv2" "$play" --hd=0 --watch "--load=$(echo "$file" | tr / '\\')"
fi
exec "$here/build/OpenCiv2" "$play" --hd=0
