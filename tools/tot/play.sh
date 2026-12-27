#!/bin/sh
# Watch (or play) a one-map Test of Time scenario (docs/TOT.md, Try it).
#
#   CIVTOT_HOME=... CIVMGE_HOME=... tools/tot/play.sh [--play] [--seed N] [FOLDER/FILE.scn]
#
# CIVTOT_HOME: the Test of Time folder.  CIVMGE_HOME: a Multiplayer Gold
# folder (RULES.TXT, TERRAIN1.GIF, Tiles.dll ...); without it the HD art of
# `make hd-art` stands in for its pictures.  Both are only read: the game runs
# in a copy, TOT_PLAY (default ~/civ2-tot), made the first time, to which the
# scenario's folder is added.  A copy made without CIVMGE_HOME is made anew
# once that is set; the old one stays as ~/civ2-tot.old (.old2 ...).  FOLDER/FILE is looked for in CIVTOT_HOME and its
# Scenario folder; default FallRome/ROMFALL.scn.  --play: the main menu, for
# Begin Scenario, instead of the watched game.  --seed N: that game again, as
# recorded in docs/tot-games.
set -e
here=$(cd "$(dirname "$0")/../.." && pwd)
play=${TOT_PLAY:-$HOME/civ2-tot}
watch=1
while :; do
    case "$1" in
    --play) watch=; shift ;;
    --seed)
        case "$2" in ''|*[!0-9]*) echo "--seed needs a number" >&2; exit 1 ;; esac
        export CIV2_SEED="$2"; shift 2 ;;
    --*) echo "no option $1" >&2; exit 1 ;;
    *) break ;;
    esac
done
# whether a folder has Multiplayer Gold's pictures (in any case: a disk of Windows)
has_mge() { [ -n "$(find -L "$1" -maxdepth 1 -iname TERRAIN1.GIF 2>/dev/null | head -n 1)" ]; }
file=${1:-FallRome/ROMFALL.scn}
folder=$(dirname "$file")
[ -x "$here/build/OpenCiv2" ] || { echo "not built yet: make build HD_ART= OWN_ASSETS=   (in $here)" >&2; exit 1; }
[ -n "$CIVTOT_HOME" ] && [ -d "$CIVTOT_HOME" ] || { echo "set CIVTOT_HOME to the Test of Time folder" >&2; exit 1; }
from=
for d in "$CIVTOT_HOME" "$CIVTOT_HOME/Scenario"; do
    [ -n "$from" ] || [ ! -f "$d/$file" ] || from=$d/$folder
done
[ -n "$from" ] || { echo "no $file in $CIVTOT_HOME or its Scenario folder" >&2; exit 1; }
if [ -n "$CIVMGE_HOME" ]; then
    [ -d "$CIVMGE_HOME" ] || { echo "no folder $CIVMGE_HOME (CIVMGE_HOME)" >&2; exit 1; }
    has_mge "$CIVMGE_HOME" || { echo "no TERRAIN1.GIF in $CIVMGE_HOME (CIVMGE_HOME): not a Multiplayer Gold folder" >&2; exit 1; }
fi
if [ ! -d "$play" ] || { [ -n "$CIVMGE_HOME" ] && ! has_mge "$play"; }; then
    new=$(mktemp -d "$play.new.XXXXXX")
    if [ -n "$CIVMGE_HOME" ]; then
        cp -rL "$CIVMGE_HOME/." "$new/"
    elif [ ! -d "$here/data/native/hd" ]; then
        rmdir "$new"
        echo "neither CIVMGE_HOME (a Multiplayer Gold folder) nor the HD art (make hd-art): docs/TOT.md, Try it" >&2
        exit 1
    fi
    chmod -R u+rwX "$new"
    # (CIV.INI: the question about the heralds' memory answered)
    cp "$here/harness/CIV2.DAT" "$here/harness/CIV.INI" "$new/"
    if [ -d "$play" ]; then
        old=$play.old; n=2
        while [ -e "$old" ]; do old=$play.old$n; n=$((n + 1)); done
        mv "$play" "$old"
        echo "$play was made without Multiplayer Gold: made anew; the old one, with its saved games, is $old"
    fi
    mv "$new" "$play"
fi
if has_mge "$play"; then
    echo "pictures: Multiplayer Gold's ($play), and the scenario's own"
else
    echo "pictures: OpenCiv2's HD art, and the scenario's own (set CIVMGE_HOME for Multiplayer Gold's)"
fi
[ -d "$play/$folder" ] || { cp -rL "$from" "$play/$folder"; chmod -R u+w "$play/$folder"; }
export CIV2_DATA="$here/data/native"
if [ -n "$watch" ]; then
    exec "$here/build/OpenCiv2" "$play" --hd=0 --watch "--load=$(echo "$file" | tr / '\\')"
fi
exec "$here/build/OpenCiv2" "$play" --hd=0
