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
#    build/content/zz-newgame-content.pk3 with zip, else Python 3, else
#    Windows' tar.exe. Sources (.map, .blend, .xcf, .psd, .ase, .obj, .md,
#    ...) stay out.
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
#   WINTAR          a bsdtar to pack with when there is no zip or Python
#                   (default: tar.exe in %SYSTEMROOT%\System32 on Windows)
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
		*) sed -n '2,30p' "$0"; exit 1;;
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
# a Python that runs (Windows has python3 stubs that only open the Store)
find_python() {
	local p
	for p in python3 python py; do
		if command -v "$p" >/dev/null 2>&1 && "$p" -c 'import zipfile' >/dev/null 2>&1; then
			echo "$p"; return
		fi
	done
}
PY=$(find_python)
# Windows 10 and 11 ship bsdtar as tar.exe, which can write zip files
WINTAR=${WINTAR:-}
if [ -z "$WINTAR" ] && command -v cygpath >/dev/null 2>&1; then
	t="$(cygpath -u "${SYSTEMROOT:-C:\\Windows}")/System32/tar.exe"
	[ -x "$t" ] && WINTAR=$t
fi
# a path a native Windows program understands (unchanged elsewhere)
native() { if command -v cygpath >/dev/null 2>&1; then cygpath -m "$1"; else printf '%s\n' "$1"; fi; }

# the archive names: one list per source directory, without the leading ./
src_list=$(printf '%s\n' "$src_files" | sed -n 's|^\./||p')
out_list=$(printf '%s\n' "$out_files" | sed -n 's|^\./||p')
nfiles=$(printf '%s\n%s\n' "$src_list" "$out_list" | grep -c . || true)

rm -f "$PK3.tmp"
if command -v zip >/dev/null 2>&1; then
	[ -z "$src_list" ] || ( cd "$SRC" && printf '%s\n' "$src_list" | zip -q -X -9 "$PK3.tmp" -@ )
	[ -z "$out_list" ] || ( cd "$COMPILED" && printf '%s\n' "$out_list" | zip -q -X -9 "$PK3.tmp" -@ )
elif [ -n "$PY" ]; then
	# Python's zipfile, run in each directory with the names on stdin
	pyzip() {
		"$PY" -c 'import sys, zipfile
z = zipfile.ZipFile(sys.argv[1], "a", zipfile.ZIP_DEFLATED)
for line in sys.stdin:
    f = line.rstrip("\r\n")
    if f:
        z.write(f, f)
z.close()' "$(native "$1")"
	}
	[ -z "$src_list" ] || ( cd "$SRC" && printf '%s\n' "$src_list" | pyzip "$PK3.tmp" )
	[ -z "$out_list" ] || ( cd "$COMPILED" && printf '%s\n' "$out_list" | pyzip "$PK3.tmp" )
elif [ -n "$WINTAR" ]; then
	# one run over a name list; a "-C" line changes directory for the names after it
	list=$OUT/pk3-files.txt
	{
		[ -z "$src_list" ] || { echo -C; native "$SRC"; printf '%s\n' "$src_list"; }
		[ -z "$out_list" ] || { echo -C; native "$COMPILED"; printf '%s\n' "$out_list"; }
	} > "$list"
	"$WINTAR" -c --format zip -f "$(native "$PK3.tmp")" -T "$(native "$list")"
	rm -f "$list"
else
	echo "packaging content/ needs zip, Python 3, or Windows' tar.exe, and none was found. Either:"
	echo "  - install Python 3 (python.org; tick \"Add python.exe to PATH\"), or"
	echo "  - install zip (Debian/Ubuntu: sudo apt install zip; MSYS2: pacman -S zip)"
	exit 1
fi
# whatever wrote it, the archive must hold every file
if [ -n "$PY" ]; then
	got=$("$PY" -c 'import sys, zipfile; z = zipfile.ZipFile(sys.argv[1]); print(len(z.namelist()) if z.testzip() is None else -1)' "$(native "$PK3.tmp")")
elif command -v unzip >/dev/null 2>&1; then
	got=$(unzip -Z1 "$PK3.tmp" | grep -c . || true)
elif [ -n "$WINTAR" ]; then
	got=$("$WINTAR" -t -f "$(native "$PK3.tmp")" | grep -c . || true)
else
	got=$nfiles
fi
[ "$got" = "$nfiles" ] || { echo "packaging failed: $PK3.tmp holds $got files, expected $nfiles"; exit 1; }
mv "$PK3.tmp" "$PK3"
echo "wrote $PK3 ($nfiles files, $(( $(wc -c < "$PK3") / 1024 )) KB)"

# ---- 3. check ----
if [ $CHECK = 1 ]; then
	if [ -z "$PY" ]; then
		echo "python3 not found; skipping tools/content/check_assets.py"
	else
		"$PY" "$REPO/tools/content/check_assets.py" --no-build "$PK3" ${RUNTIME[@]+"${RUNTIME[@]}"}
	fi
fi
