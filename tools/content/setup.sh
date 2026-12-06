#!/bin/bash
# Fetch and build the map tools for the content pipeline (docs/CONTENT.md).
#
#   tools/content/setup.sh [--editor]
#
# Builds, from pinned revisions:
#   q3map2   from NetRadiant-custom (Garux/netradiant-custom): BSP, vis, light
#   bspc     (bnoordhuis/bspc): bot navigation files (.aas)
# into tools/content/src/, and puts wrappers in tools/content/bin/, where
# tools/content/build.sh looks for them. Both directories are git-ignored.
#
#   --editor   also build the NetRadiant-custom editor and fetch its Quake III
#              game pack (needs Qt 5 and network access during the build).
#              On Windows the prebuilt release is simpler: download it from
#              https://github.com/Garux/netradiant-custom/releases and set
#              Q3MAP2 to its q3map2.exe when running build.sh.
#
# Host packages:
#   Debian/Ubuntu: build-essential git pkg-config libglib2.0-dev libxml2-dev
#                  libpng-dev libjpeg-dev zlib1g-dev libassimp-dev
#                  (--editor: qtbase5-dev libqt5svg5-dev)
#   MSYS2 (MINGW64 shell): pacman -S git make mingw-w64-x86_64-{gcc,pkgconf,
#                  glib2,libxml2,libpng,libjpeg-turbo,zlib,assimp}
#                  (--editor: mingw-w64-x86_64-qt5-base mingw-w64-x86_64-qt5-svg)
#   macOS (Homebrew): pkg-config glib libxml2 libpng jpeg-turbo assimp
#
# Override the revisions with NRC_REV / BSPC_REV, the job count with JOBS.
set -euo pipefail

NRC_URL=https://github.com/Garux/netradiant-custom.git
NRC_REV=${NRC_REV:-8216133984031afaa9a857b56ea66dd9c3d54b26}
BSPC_URL=https://github.com/bnoordhuis/bspc.git
BSPC_REV=${BSPC_REV:-6c11357e6d79a89e88cda2fe0e67c99a8923e116}
JOBS=${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}

EDITOR=0
while [ $# -gt 0 ]; do
	case $1 in
		--editor) EDITOR=1; shift;;
		*) sed -n '2,29p' "$0"; exit 1;;
	esac
done

HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$HERE/src
BIN=$HERE/bin
mkdir -p "$SRC" "$BIN"

# clone once, then check out the pinned revision
fetch() {
	local url=$1 rev=$2 dir=$3
	if [ ! -d "$dir/.git" ]; then
		echo "cloning $url"
		git clone -q "$url" "$dir"
	fi
	git -C "$dir" fetch -q origin "$rev" 2>/dev/null || git -C "$dir" fetch -q origin
	git -C "$dir" checkout -q "$rev"
}

# a wrapper rather than a symlink: MSYS2 copies symlinks, and q3map2 on
# Windows finds its DLLs next to the real executable
wrap() {
	local name=$1 target=$2
	printf '#!/bin/sh\nexec "%s" "$@"\n' "$target" > "$BIN/$name"
	chmod +x "$BIN/$name"
	echo "  $BIN/$name -> $target"
}

# ---- q3map2 (and optionally the editor) ----
fetch "$NRC_URL" "$NRC_REV" "$SRC/netradiant-custom"
if [ $EDITOR = 1 ]; then
	make -C "$SRC/netradiant-custom" -j"$JOBS" BUILD=release DOWNLOAD_GAMEPACKS=yes
else
	make -C "$SRC/netradiant-custom" -j"$JOBS" BUILD=release DOWNLOAD_GAMEPACKS=no binaries-q3map2
fi
Q3MAP2_BIN=
for f in "$SRC"/netradiant-custom/install/q3map2.exe "$SRC"/netradiant-custom/install/q3map2.*; do
	if [ -f "$f" ] && [ -x "$f" ]; then Q3MAP2_BIN=$f; break; fi
done
[ -n "$Q3MAP2_BIN" ] || { echo "q3map2 was not built; see the make output above"; exit 1; }

# ---- bspc ----
fetch "$BSPC_URL" "$BSPC_REV" "$SRC/bspc"
make -C "$SRC/bspc" -j"$JOBS"
BSPC_BIN=
for f in "$SRC"/bspc/bspc.exe "$SRC"/bspc/bspc; do
	if [ -f "$f" ] && [ -x "$f" ]; then BSPC_BIN=$f; break; fi
done
[ -n "$BSPC_BIN" ] || { echo "bspc was not built; see the make output above"; exit 1; }

echo
echo "tools:"
wrap q3map2 "$Q3MAP2_BIN"
wrap bspc "$BSPC_BIN"
if [ $EDITOR = 1 ]; then
	echo "  editor: $(ls "$SRC"/netradiant-custom/install/radiant.* 2>/dev/null | head -1)"
	echo "  In the editor pick the Quake III Arena game and point the engine path at the"
	echo "  directory that holds content/ (the repository root), with content as the mod."
fi
echo
echo "Next: tools/content/build.sh   (or: make content)"
