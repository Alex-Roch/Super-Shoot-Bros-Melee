#!/bin/bash
# Stage the SD/USB card layout for the Wii build.
#
#   tools/wii/stage_card.sh <card root> <path to your pak*.pk3 directory> [options]
#
#   <card root>   the mounted card, e.g. /e (MSYS2), /media/usb, or a staging
#                 directory you copy over afterwards
#   <pak dir>     directory holding Quake III Arena pak0..pak8.pk3 (baseq3) or
#                 OpenArena pak0..pak6-patch088.pk3 (baseoa)
#
# Options:
#   --game baseq3|baseoa   game directory (default: baseq3; use baseoa for OpenArena)
#   --debug                use the debug DOL (engine/build-wii-debug/boot.dol)
#   --patch-data DIR       existing clone of clover-moe/spearmint-patch-data
#                          (cloned into ../spearmint-patch-data if absent)
#   --gamedir NAME         data directory on the card (default: newgame; must
#                          match WII_GAMEDIR used for the DOL)
#   --image FILE           write into a raw FAT32 SD image (Dolphin's WiiSD.raw)
#                          with mtools instead of a directory; <card root> is
#                          then a staging directory that is created if needed.
#                          A missing image is created with --image-size.
#   --image-size SIZE      size for a newly created image (default 2G)
#   --dolphin              stage into the SD sync folder your Dolphin uses
#                          (found the way Dolphin finds its user folder, and
#                          read from its Dolphin.ini); <card root> is ignored.
#                          Needs no mtools: enable Config > Wii > SD Card
#                          Settings > "Automatically Sync with Folder". For a
#                          portable Dolphin set DOLPHIN_USER_DIR=<its User dir>.
#   --clean                delete apps/newgame and the data directory from the
#                          card (or image) first, so nothing from an earlier
#                          staging is left behind
#
# Before copying, the script refuses game code that is older than the
# sources (rebuild it), game code from before the pad menus, and a DOL
# built for another game directory than --game (WII_BASEGAME must match).
# It prints the build stamp it copies; the title screen shows the same one.
#
# Result (for --game baseq3):
#   <card>/apps/newgame/boot.dol, meta.xml
#   <card>/newgame/baseq3/pak*.pk3                 (copied)
#   <card>/newgame/baseq3/vm/mint-cgame.qvm, mint-game.qvm
#   <card>/newgame/baseq3/wii.cfg
#   <card>/newgame/baseq3/zz-newgame-content.pk3   (content/, packaged each run)
#   <card>/newgame/baseq3/<spearmint-patch-data/baseq3 contents>
#   <card>/newgame/baseq3/<spearmint-patch-data/fallback-data contents>
#   <card>/newgame/fonts/*.ttf
#
# Run from anywhere; paths are resolved relative to the repository.
set -euo pipefail

usage() { sed -n '2,/^# Run from anywhere/p' "$0"; exit 1; }

[ $# -ge 2 ] || usage
CARD=$1; PAKDIR=$2; shift 2
GAME=baseq3
DEBUG=0
PATCHDATA=""
GAMEDIR=newgame
IMAGE=""
IMAGESIZE=2G
DOLPHIN=0
CLEAN=0
while [ $# -gt 0 ]; do
	case $1 in
		--game) GAME=$2; shift 2;;
		--debug) DEBUG=1; shift;;
		--patch-data) PATCHDATA=$2; shift 2;;
		--gamedir) GAMEDIR=$2; shift 2;;
		--image) IMAGE=$2; shift 2;;
		--image-size) IMAGESIZE=$2; shift 2;;
		--dolphin) DOLPHIN=1; shift;;
		--clean) CLEAN=1; shift;;
		*) echo "unknown option $1"; usage;;
	esac
done

# Dolphin: with "Config > Wii > SD Card Settings > Automatically Sync with
# Folder" ticked, starting a game copies the sync folder into Dolphin's SD
# image and stopping it copies the image back over the folder. Unticked (the
# default), games see the image as it is. The user folder is looked up in
# Dolphin's own order (Source/Core/UICommon/UICommon.cpp, SetUserDirectory),
# and the sync folder and switches are read from its Dolphin.ini.
unixpath() { cygpath -u "$1" 2>/dev/null || printf '%s\n' "$1"; }
DOLPHIN_NOTES=""
if [ $DOLPHIN = 1 ]; then
	DUSER=${DOLPHIN_USER_DIR:-${DOLPHIN_EMU_USERPATH:-}}
	DCONFIG=""
	if [ -n "$DUSER" ]; then
		DUSER=$(unixpath "$DUSER")
	elif [ -n "${APPDATA:-}" ]; then
		# Windows: the registry's UserConfigPath (Dolphin writes it when it
		# picks AppData), then Documents\Dolphin Emulator, then AppData
		REGPATH=$(MSYS2_ARG_CONV_EXCL='*' reg query 'HKCU\Software\Dolphin Emulator' /v UserConfigPath 2>/dev/null \
			| tr -d '\r' | sed -n 's/^ *UserConfigPath  *REG_[A-Z_]*  *//p' || true)
		DOCS=$(cygpath -O 2>/dev/null || true)
		if [ -n "$REGPATH" ]; then
			DUSER=$(unixpath "$REGPATH")
		elif [ -n "$DOCS" ] && [ -d "$DOCS/Dolphin Emulator" ]; then
			DUSER="$DOCS/Dolphin Emulator"
		else
			DUSER="$(unixpath "$APPDATA")/Dolphin Emulator"
		fi
	elif [ "$(uname)" = Darwin ]; then
		DUSER="$HOME/Library/Application Support/Dolphin"
	elif [ -d "$HOME/.dolphin-emu" ]; then
		DUSER="$HOME/.dolphin-emu"
	else
		DUSER="${XDG_DATA_HOME:-$HOME/.local/share}/dolphin-emu"
		DCONFIG="${XDG_CONFIG_HOME:-$HOME/.config}/dolphin-emu"
	fi
	DUSER=${DUSER%/}
	DINI="${DCONFIG:-$DUSER/Config}/Dolphin.ini"
	# keys are unique across Dolphin.ini's sections; the file has CRLFs on Windows
	dini() { tr -d '\r' < "$DINI" | sed -n "s/^$1 *= *//p" | tail -1; }
	CARD="$DUSER/Load/WiiSDSync"
	if [ -f "$DINI" ]; then
		SYNCDIR=$(dini WiiSDCardSyncFolder)
		[ -z "$SYNCDIR" ] || CARD=$(unixpath "$SYNCDIR")
		CARD=${CARD%/}
		case $(dini WiiSDCardEnableFolderSync) in
			[Tt]rue) ;;
			*) DOLPHIN_NOTES="${DOLPHIN_NOTES}
FOLDER SYNC IS OFF in this Dolphin, so games boot its old SD image and never
see what was just staged: tick Config > Wii > SD Card Settings > 'Automatically
Sync with Folder' (and 'Insert SD Card'), then start the game.";;
		esac
		case $(dini WiiSDCard) in
			[Ff]alse) DOLPHIN_NOTES="${DOLPHIN_NOTES}
'Insert SD Card' is off: tick it in Config > Wii > SD Card Settings.";;
		esac
	else
		DOLPHIN_NOTES="${DOLPHIN_NOTES}
No Dolphin.ini at $DINI, so this may not be the folder your Dolphin
uses. Check Config > Wii > SD Card Settings > 'SD Sync Folder' and pass that
folder as <card root> without --dolphin."
	fi
	echo "Dolphin user folder: $DUSER"
	echo "Dolphin SD sync folder: $CARD"
	mkdir -p "$CARD"
fi
if [ -n "$IMAGE" ]; then
	# MSYS2 ships mtools only as a MinGW package (/mingw64/bin), which the
	# plain MSYS and devkitPro shells do not have on PATH.
	if ! command -v mcopy >/dev/null && [ -x /mingw64/bin/mcopy.exe ]; then
		PATH=/mingw64/bin:$PATH
	fi
	command -v mcopy >/dev/null || {
		echo "mtools (mcopy/mformat) is required for --image."
		echo "  MSYS2:  pacman -S mingw-w64-x86_64-mtools"
		echo "  Debian: apt install mtools      macOS: brew install mtools"
		echo "Or skip mtools entirely: --dolphin stages into Dolphin's sync folder."
		exit 1
	}
	mkdir -p "$CARD"
fi

# Native (MinGW) mtools wants Windows paths; cygpath -m gives C:/... form.
hostpath() { if command -v cygpath >/dev/null; then cygpath -m "$1"; else printf '%s' "$1"; fi; }

REPO=$(cd "$(dirname "$0")/../.." && pwd)
if [ $DEBUG = 1 ]; then
	DOL=$REPO/engine/build-wii-debug/boot.dol
else
	DOL=$REPO/engine/build-wii/boot.dol
fi
# the newest QVM build, if there are several (another compiler, an old WSL build)
QVMS=$(ls -t "$REPO"/game/build/release-*/baseq3/vm/mint-cgame.qvm 2>/dev/null || true)
QVMDIR=
[ -z "$QVMS" ] || QVMDIR=$(dirname "$(printf '%s\n' "$QVMS" | head -1)")

# ---- preflight ----
fail=0
[ -f "$DOL" ] || { echo "missing $DOL (run: cd engine && make -f Makefile.wii$([ $DEBUG = 1 ] && echo ' debug'))"; fail=1; }
[ -n "$QVMDIR" ] && [ -f "$QVMDIR/mint-cgame.qvm" ] && [ -f "$QVMDIR/mint-game.qvm" ] \
	|| { echo "missing QVMs (run: make -C game BUILD_GAME_SO=0 BUILD_GAME_QVM=1 BUILD_MISSIONPACK=0)"; fail=1; }
[ -d "$PAKDIR" ] && ls "$PAKDIR"/pak0.pk3 >/dev/null 2>&1 \
	|| { echo "no pak0.pk3 in $PAKDIR"
	     echo "  point <pak dir> at your Quake III Arena baseq3 directory, e.g."
	     echo "    /c/Program Files (x86)/Steam/steamapps/common/Quake 3 Arena/baseq3"
	     echo "    /c/GOG Games/Quake III Arena/baseq3"
	     echo "    /c/Program Files (x86)/Quake III Arena/baseq3   (CD install)"
	     echo "  or your OpenArena baseoa directory with --game baseoa"; fail=1; }
[ -d "$CARD" ] || { echo "card root $CARD does not exist"; fail=1; }
[ $fail = 0 ] || exit 1

# the game's own maps, characters and art (docs/CONTENT.md), packaged fresh
# from content/ each time so a pull never stages an old pk3. Maps made with
# obj2bsp.py are committed as .bsp, so this needs only zip or Python.
CONTENT_PK3=$REPO/build/content/zz-newgame-content.pk3
if [ -d "$REPO/content" ]; then
	echo "packaging content/ (tools/content/build.sh --no-maps --no-check)"
	"$REPO/tools/content/build.sh" --no-maps --no-check \
		|| { echo "could not package content/; the game's own maps would be missing, so stopping"; exit 1; }
fi

# ---- is this the build you think it is? ----
if [ "$(printf '%s\n' "$QVMS" | wc -l)" -gt 1 ]; then
	echo "note: several QVM builds; using the newest, $QVMDIR"
fi
# the title screen draws this stamp (game/code/q3_ui/ui_menu.c)
STAMP=$(LC_ALL=C grep -a -o 'NEWGAME BUILD [ -~]*' "$QVMDIR/mint-cgame.qvm" | head -1 || true)
if [ -z "$STAMP" ]; then
	echo "$QVMDIR/mint-cgame.qvm is from before the pad menus (it has no build stamp)."
	echo "Delete game/build and rebuild the game code (docs/BUILD_WII.md, section 2)."
	exit 1
fi
NEWER=$(find "$REPO/game/code" \( -name '*.c' -o -name '*.h' \) -newer "$QVMDIR/mint-cgame.qvm" 2>/dev/null | head -1 || true)
if [ -n "$NEWER" ]; then
	echo "the QVMs in $QVMDIR are older than the game sources (${NEWER#$REPO/}, ...)."
	echo "Rebuild them first: make -C game BUILD_GAME_SO=0 BUILD_GAME_QVM=1 BUILD_MISSIONPACK=0"
	exit 1
fi
# the DOL loads <data dir>/<WII_BASEGAME>/; staging another directory would
# leave it running whatever an earlier staging put there
DOLGAME=$(LC_ALL=C grep -a -o 'com_basegame [A-Za-z0-9_]*' "$DOL" | head -1 | cut -d' ' -f2 || true)
if [ -n "$DOLGAME" ] && [ "$DOLGAME" != "$GAME" ]; then
	echo "$DOL loads $DOLGAME/, but this staging is for $GAME/."
	echo "Either stage with --game $DOLGAME, or rebuild the DOL for $GAME:"
	echo "  make -C engine -f Makefile.wii clean"
	echo "  make -C engine -f Makefile.wii$([ $DEBUG = 1 ] && echo ' debug') WII_BASEGAME=$GAME"
	exit 1
fi
if [ -n "$(find "$REPO/engine/code" \( -name '*.c' -o -name '*.h' \) -newer "$DOL" 2>/dev/null | head -1 || true)" ]; then
	echo "warning: $DOL is older than the engine sources; rebuild it (make -C engine -f Makefile.wii)"
fi

if [ -z "$PATCHDATA" ]; then
	PATCHDATA=$REPO/../spearmint-patch-data
	if [ ! -d "$PATCHDATA" ]; then
		echo "cloning spearmint-patch-data into $PATCHDATA"
		git clone -q --depth 1 https://github.com/clover-moe/spearmint-patch-data.git "$PATCHDATA"
	fi
fi
[ -d "$PATCHDATA/$GAME" ] || { echo "no $GAME directory in $PATCHDATA"; exit 1; }

DATA=$CARD/$GAMEDIR
APP=$CARD/apps/newgame

echo "staging to $CARD (game dir $GAME, data root $GAMEDIR)"
echo "game code: $STAMP"
if [ $CLEAN = 1 ]; then
	echo "removing the previous staging: $APP $DATA"
	rm -rf "$APP" "$DATA"
fi
mkdir -p "$APP" "$DATA/$GAME/vm" "$DATA/fonts"

# ---- Homebrew Channel entry ----
cp "$DOL" "$APP/boot.dol"
cat > "$APP/meta.xml" <<EOF
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<app version="1">
  <name>newgame</name>
  <coder>Alex Roch</coder>
  <version>0.1 ($( [ $DEBUG = 1 ] && echo debug || echo release ))</version>
  <release_date>$(date +%Y%m%d)000000</release_date>
  <short_description>4-player splitscreen arena FPS (GameCube pads)</short_description>
  <long_description>Spearmint engine with a native GX renderer. Plug in up to four GameCube controllers; each pad joins with START on the Players screen. Data lives in /$GAMEDIR on this card.</long_description>
  <ahb_access/>
</app>
EOF

# ---- game data ----
echo "copying paks from $PAKDIR"
cp -v "$PAKDIR"/*.pk3 "$DATA/$GAME/"

echo "copying QVMs from $QVMDIR"
cp -v "$QVMDIR"/mint-cgame.qvm "$QVMDIR"/mint-game.qvm "$DATA/$GAME/vm/"
# QVMs zipped by hand (docs/BUILD_WII.md section 4) would go stale here
if [ -f "$DATA/$GAME/zz-newgame-vm.pk3" ]; then
	echo "removing $DATA/$GAME/zz-newgame-vm.pk3 (old packed QVMs)"
	rm -f "$DATA/$GAME/zz-newgame-vm.pk3"
fi

echo "copying config"
cp -v "$REPO/data/wii.cfg" "$DATA/$GAME/wii.cfg"

# "zz" sorts the content pk3 after the stock paks so its files win
if [ -f "$CONTENT_PK3" ]; then
	echo "copying content"
	cp -v "$CONTENT_PK3" "$DATA/$GAME/"
else
	rm -f "$DATA/$GAME/zz-newgame-content.pk3"
	echo "content/ has no game files yet; staging stock data only"
fi

echo "copying spearmint-patch-data ($GAME, fallback-data, fonts)"
cp -r "$PATCHDATA/$GAME/." "$DATA/$GAME/"
cp -r "$PATCHDATA/fallback-data/." "$DATA/$GAME/"
cp "$PATCHDATA"/fonts/*.ttf "$DATA/fonts/"

# ---- summary ----
echo
echo "done. Card layout:"
( cd "$CARD" && find "apps/newgame" "$GAMEDIR" -maxdepth 2 | sort | sed 's/^/  /' )

if [ -n "$IMAGE" ]; then
	if [ ! -f "$IMAGE" ]; then
		echo "creating $IMAGESIZE FAT32 image $IMAGE"
		truncate -s "$IMAGESIZE" "$IMAGE"
		mformat -i "$(hostpath "$IMAGE")" -F ::
	else
		# Dolphin creates WiiSD.raw at 128 MB by default; the Q3 paks alone
		# are about 470 MB. Refuse rather than let mcopy fail half way.
		need=$(du -sb "$CARD/apps" "$CARD/$GAMEDIR" | awk '{s+=$1} END {print s}')
		have=$(stat -c %s "$IMAGE")
		if [ "$have" -lt $((need + 16 * 1024 * 1024)) ]; then
			echo "$IMAGE is $((have / 1048576)) MB but the card contents need about $((need / 1048576)) MB."
			echo "Delete the image (this script recreates it at --image-size) or pass a new path,"
			echo "and set Dolphin's Config > Wii > 'SD Card File Size' to match or to Auto."
			exit 1
		fi
	fi
	if [ $CLEAN = 1 ]; then
		mdeltree -i "$(hostpath "$IMAGE")" ::/apps/newgame 2>/dev/null || true
		mdeltree -i "$(hostpath "$IMAGE")" "::/$GAMEDIR" 2>/dev/null || true
	elif mdir -i "$(hostpath "$IMAGE")" "::/$GAMEDIR/$GAME/zz-newgame-vm.pk3" >/dev/null 2>&1; then
		mdel -i "$(hostpath "$IMAGE")" "::/$GAMEDIR/$GAME/zz-newgame-vm.pk3"
	fi
	echo "writing card contents into $IMAGE"
	# mtools: -s recurses, -o overwrites, -m preserves times; ::/ is the image root
	mcopy -i "$(hostpath "$IMAGE")" -s -o -m "$(hostpath "$CARD/apps")" "$(hostpath "$CARD/$GAMEDIR")" ::/
	mdir -i "$(hostpath "$IMAGE")" ::/
	echo
	echo "Dolphin: Config > Wii > SD Card, tick 'Insert SD Card', and point 'SD Card Path' at $IMAGE"
	echo "(or copy it over Load/WiiSD.raw). Boot engine/build-wii/boot.dol with File > Open."
fi

if [ $DOLPHIN = 1 ]; then
	echo
	echo "Staged into Dolphin's SD sync folder: $CARD"
	echo "Boot engine/build-wii/boot.dol (or apps/newgame/boot.dol there) with File > Open."
	echo "Stage only while no game runs in Dolphin: stopping a game copies its SD image"
	echo "back over this folder."
	[ -z "$DOLPHIN_NOTES" ] || printf '\n%s\n' "${DOLPHIN_NOTES#?}"
fi
echo
echo "The title screen should show: ${STAMP#NEWGAME }"
echo "On the Wii: Homebrew Channel -> newgame. Press START, then each pad joins with START on the Players screen."
echo "Debug logs (debug DOL only): $GAMEDIR/boot.txt, diag.txt, crash.txt on the card."
