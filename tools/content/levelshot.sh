#!/bin/bash
# Make the Stage-screen image for a map: content/levelshots/<map>.png.
#
#   tools/content/levelshot.sh <map> <basepath> [--game baseq3|baseoa] [--size N] [--out DIR]
#
#   <map>        a map in build/content/zz-newgame-content.pk3 (make content first)
#                or in the game data
#   <basepath>   a desktop run directory holding <game>/ with the paks and QVMs,
#                e.g. the run/ directory made by tools/desktop/setup.sh
#
# Runs the desktop engine on the map with cheats, goes to the intermission
# point (place an info_player_intermission where the shot should be taken),
# hides the HUD and saves a square N x N thumbnail (default 256) of the 4:3
# view, the same "levelshot" path the stock menus used. --out writes it
# somewhere other than content/levelshots/. Needs xvfb-run when
# there is no display. Set ENGINE to use a binary other than the newest
# engine/build/release-*/spearmint_*.
set -euo pipefail

[ $# -ge 2 ] || { sed -n '2,18p' "$0"; exit 1; }
MAP=$1; BASE=$(cd "$2" && pwd); shift 2
GAME=baseoa
SIZE=256
OUTDIR=
while [ $# -gt 0 ]; do
	case $1 in
		--game) GAME=$2; shift 2;;
		--size) SIZE=$2; shift 2;;
		--out) OUTDIR=$2; shift 2;;
		*) sed -n '2,18p' "$0"; exit 1;;
	esac
done

REPO=$(cd "$(dirname "$0")/../.." && pwd)
ENGINE=${ENGINE:-$(ls -t "$REPO"/engine/build/release-*/spearmint_* 2>/dev/null | head -1 || true)}
[ -n "$ENGINE" ] && [ -x "$ENGINE" ] || { echo "no desktop engine (build engine/ for the desktop, or set ENGINE)"; exit 1; }
[ -d "$BASE/$GAME" ] || { echo "no $GAME/ in $BASE"; exit 1; }

HOMEDIR=$(mktemp -d)
trap 'rm -rf "$HOMEDIR"' EXIT
mkdir -p "$HOMEDIR/$GAME"
PK3=$REPO/build/content/zz-newgame-content.pk3
[ -f "$PK3" ] && cp "$PK3" "$HOMEDIR/$GAME/"

# "levelshot" sends the client to the intermission and hides the 2D; the
# engine queues its own screenshot behind the rest of this script, so the
# script takes it explicitly and quits before that one runs
cat > "$HOMEDIR/$GAME/levelshot-helper.cfg" <<EOF
wait 1500
levelshot
wait 30
screenshotPNG levelshot $SIZE
wait 10
quit
EOF

RUN=()
[ -n "${DISPLAY:-}" ] || RUN=(xvfb-run -a -s "-screen 0 1280x960x24")
${RUN[@]+"${RUN[@]}"} timeout 180 "$ENGINE" \
	+set fs_basepath "$BASE" +set fs_homepath "$HOMEDIR" +set fs_game "$GAME" \
	+set r_mode -1 +set r_customwidth 1024 +set r_customheight 768 +set r_fullscreen 0 \
	+set s_initsound 0 +set sv_pure 0 +set com_introplayed 1 \
	+devmap "$MAP" +exec levelshot-helper.cfg > "$HOMEDIR/log.txt" 2>&1 || true

SHOT=$(ls "$HOMEDIR/$GAME"/levelshots/"${MAP}"_small.* 2>/dev/null | head -1 || true)
if [ -z "$SHOT" ]; then
	grep -iE "error|couldn't|can't" "$HOMEDIR/log.txt" | head -5 || true
	echo "no levelshot was written for $MAP"
	exit 1
fi
OUTDIR=${OUTDIR:-$REPO/content/levelshots}
mkdir -p "$OUTDIR"
cp "$SHOT" "$OUTDIR/$MAP.png"
echo "wrote $OUTDIR/$MAP.png (${SIZE}x${SIZE})"
