#!/bin/bash
# Build zz-newgame-content.pk3 from the content/ tree (docs/CONTENT.md).
#
#   tools/content/build.sh [--force] [--no-maps] [--no-check] [--runtime PATH]...
#
# 1. Compiles each content/maps/<name>.map whose .bsp is missing or older
#    than the .map: q3map2 -meta, -vis, -light -fast -samplesize $SAMPLESIZE,
#    then bspc -bsp2aas for bots. Work files go to build/content/work/, the
#    .bsp and .aas to build/content/out/maps/.
# 2. Zips the files the game loads from content/ and build/content/out/ into
#    build/content/zz-newgame-content.pk3. Sources (.map, .blend, .xcf, .psd,
#    .ase, .obj, .md, ...) stay out.
# 3. Runs check_assets.py on the pk3. Errors fail the build; warnings do not.
#
# Options:
#   --force         recompile every map
#   --no-maps       package only, compile nothing (no map tools needed)
#   --no-check      skip the asset check
#   --runtime PATH  a directory or pk3 present at run time (stock paks during
#                   development): the check resolves references against it.
#                   Repeatable. It is never packaged.
#
# Environment:
#   Q3MAP2, BSPC    tool paths (default: tools/content/bin/, from setup.sh)
#   Q3MAP2_FS       extra q3map2 search paths, e.g. "-fs_basepath /games/quake3"
#                   to compile a blockout against stock textures
#   SAMPLESIZE      lightmap sample size (default 32; larger = fewer lightmaps)
set -euo pipefail

REPO=$(cd "$(dirname "$0")/../.." && pwd)
SRC=$REPO/content
OUT=$REPO/build/content
COMPILED=$OUT/out
WORK=$OUT/work
PK3=$OUT/zz-newgame-content.pk3
Q3MAP2=${Q3MAP2:-$REPO/tools/content/bin/q3map2}
BSPC=${BSPC:-$REPO/tools/content/bin/bspc}
Q3MAP2_FS=${Q3MAP2_FS:-}
SAMPLESIZE=${SAMPLESIZE:-32}

FORCE=0
MAPS=1
CHECK=1
RUNTIME=()
while [ $# -gt 0 ]; do
	case $1 in
		--force) FORCE=1; shift;;
		--no-maps) MAPS=0; shift;;
		--no-check) CHECK=0; shift;;
		--runtime) RUNTIME+=("$2"); shift 2;;
		*) sed -n '2,31p' "$0"; exit 1;;
	esac
done

[ -d "$SRC" ] || { echo "no content/ directory in $REPO"; exit 1; }
mkdir -p "$COMPILED/maps" "$WORK/maps"

# ---- 1. maps ----
shopt -s nullglob nocaseglob
maps=("$SRC"/maps/*.map)
shopt -u nocaseglob
if [ $MAPS = 1 ] && [ ${#maps[@]} -gt 0 ]; then
	for tool in "$Q3MAP2" "$BSPC"; do
		[ -x "$tool" ] || { echo "missing $tool (run tools/content/setup.sh, or set Q3MAP2 / BSPC; --no-maps packages without compiling)"; exit 1; }
	done
	for src in "${maps[@]}"; do
		name=$(basename "$src"); name=${name%.*}
		bsp=$COMPILED/maps/$name.bsp
		if [ $FORCE = 0 ] && [ -f "$bsp" ] && [ "$bsp" -nt "$src" ] && [ -f "$COMPILED/maps/$name.aas" ]; then
			echo "map $name: up to date"
			continue
		fi
		echo "map $name: compiling"
		# compile a copy so q3map2's .prt/.srf/.bsp do not land in the source tree
		cp "$src" "$WORK/maps/$name.map"
		m=$WORK/maps/$name.map
		log=$WORK/maps/$name.log
		# content/ is searched as a game directory under the repository root
		fs=(-fs_basepath "$REPO" -fs_game content $Q3MAP2_FS)
		{
			"$Q3MAP2" "${fs[@]}" -meta "$m" &&
			"$Q3MAP2" "${fs[@]}" -vis "$m" &&
			"$Q3MAP2" "${fs[@]}" -light -fast -samplesize "$SAMPLESIZE" "$m" &&
			"$BSPC" -bsp2aas "$WORK/maps/$name.bsp"
		} > "$log" 2>&1 || { tail -30 "$log"; echo "map $name: failed, full log in $log"; exit 1; }
		grep -iE "leaked|^\s*warning" "$log" | head -5 || true
		cp "$WORK/maps/$name.bsp" "$COMPILED/maps/"
		cp "$WORK/maps/$name.aas" "$COMPILED/maps/"
		echo "map $name: done"
	done
elif [ ${#maps[@]} -gt 0 ]; then
	echo "skipping ${#maps[@]} map(s) (--no-maps); packaging the last compiled .bsp/.aas"
fi

# ---- 2. package ----
# what the game loads; anything else in content/ is a source file
ship() {
	find . -type f \( \
		-iname '*.tga' -o -iname '*.jpg' -o -iname '*.jpeg' -o -iname '*.png' -o \
		-iname '*.shader' -o -iname '*.arena' -o -iname '*.skin' -o -iname '*.cfg' -o \
		-iname '*.md3' -o -iname '*.iqm' -o -iname '*.bsp' -o -iname '*.aas' -o \
		-iname '*.wav' -o -iname '*.ogg' -o -iname '*.opus' -o \
		-iname '*.txt' -o -iname '*.settings' -o -iname '*.ttf' -o -iname '*.roq' -o \
		\( -path './botfiles/*' \( -iname '*.c' -o -iname '*.h' \) \) \
	\) ! -name 'README*' | LC_ALL=C sort
}
src_files=$(cd "$SRC" && ship)
out_files=$(cd "$COMPILED" && ship)
if [ -z "$src_files$out_files" ]; then
	echo "nothing to package: content/ has no game files yet"
	rm -f "$PK3"
	exit 0
fi
rm -f "$PK3.tmp"
[ -z "$src_files" ] || ( cd "$SRC" && printf '%s\n' "$src_files" | zip -q -X -9 "$PK3.tmp" -@ )
[ -z "$out_files" ] || ( cd "$COMPILED" && printf '%s\n' "$out_files" | zip -q -X -9 "$PK3.tmp" -@ )
mv "$PK3.tmp" "$PK3"
echo "wrote $PK3 ($(unzip -Z1 "$PK3" | wc -l | tr -d ' ') files, $(( $(wc -c < "$PK3") / 1024 )) KB)"

# ---- 3. check ----
if [ $CHECK = 1 ]; then
	PY=$(command -v python3 || command -v python || true)
	if [ -z "$PY" ]; then
		echo "python3 not found; skipping tools/content/check_assets.py"
	else
		"$PY" "$REPO/tools/content/check_assets.py" --no-build "$PK3" ${RUNTIME[@]+"${RUNTIME[@]}"}
	fi
fi
