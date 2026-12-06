# Building and testing the Wii port

Status (2026-09-06): every Wii source file compiles for PowerPC and the
symbol audit finds nothing unresolved, but **no DOL has been linked or run
yet**: this sandbox has no devkitPPC and cannot reach devkitPro's package
host. The first link and the first boot happen on your machine. Expect a
short tail of link errors and boot bugs; the logging is there to find them.

## 1. Host prerequisites

* devkitPro with `devkitPPC`, `wii-dev` (libogc, libfat, libasnd). Build from
  the devkitPro shell (MSYS2 on Windows, or a shell with `DEVKITPRO` and
  `DEVKITPPC` exported on Linux/macOS). No portlibs are needed: zlib, jpeg
  and FreeType come from `engine/code`. The Windows installer sets
  `DEVKITPRO=/opt/devkitpro`, which only its own MSYS2 shell can see; in Git
  Bash or a separate MSYS2 (a `MINGW64` prompt), first run
  `export DEVKITPRO=/c/devkitPro DEVKITPPC=/c/devkitPro/devkitPPC`.
* A host C compiler and `make` for the QVM tools (`game/`).
* For `stage_card.sh` to pack the game's own maps (`content/`) into a pk3:
  `zip`, Python 3, or on Windows 10 and 11 the built-in `tar.exe`, which it
  uses when the other two are missing (Git Bash has no `zip`).
* Dolphin for iteration, and an RVL-001 Wii (the model with GameCube ports)
  running the Homebrew Channel for real testing.

## 2. Build the QVMs (host)

```
make -C game -j8 BUILD_GAME_SO=0 BUILD_GAME_QVM=1 BUILD_MISSIONPACK=0
```

Output: `game/build/release-<platform>/baseq3/vm/mint-cgame.qvm` and
`mint-game.qvm`. These carry the Wii trims (1024 entities, 8 poly buffers)
and must be paired with this tree's engine on desktop too.

The title screen shows the build time of the game code in its lower right
corner ("BUILD Dec  6 2026 20:17:51"); every build updates it, and
`stage_card.sh` prints the stamp it copies. A title screen without it, or
the old Quake III style main menu, means an old QVM is being loaded.

On desktop the engine loads a native `mint-cgame_<arch>.dll`/`.so` in the
game directory (or the home path's) before any QVM (`vm_cgame 0`): delete
old native game libraries there, or start with `+set vm_cgame 2 +set vm_game 2`.

## 3. Build the DOL

```
cd engine
make -f Makefile.wii            # release: engine/build-wii/boot.dol
make -f Makefile.wii debug      # boot.txt / diag.txt / crash.txt logging
```

Options: `WII_VM_NATIVE=0` (interpreter instead of the PowerPC JIT),
`WII_MAXFPS=60`, `WII_GX_PROFILE=1` (GP counters in `diag.txt`, debug
build), `WII_GAMEDIR=name` (data directory, default `newgame`),
`WII_BASEGAME=dir` (default `baseq3`). Changing an option rebuilds the
objects (`build-wii/options.txt` records them).

`WII_BASEGAME` must be the directory you stage with `stage_card.sh --game`:
the DOL reads its paks and QVMs only from `<data dir>/<WII_BASEGAME>/`. A
DOL built for `baseq3` keeps loading whatever an earlier staging left in
`baseq3/` after you stage `baseoa/`; `stage_card.sh` refuses that mismatch.
With OpenArena data: `make -f Makefile.wii WII_BASEGAME=baseoa`.

### Rebuilding from scratch

From the repository root in the devkitPro shell, for OpenArena data
(drop `WII_BASEGAME=baseoa` and use `--game baseq3` for Quake III data):

```
git checkout claude/wii-4player-fps-oxx3a6 && git pull
rm -rf game/build
make -C engine -f Makefile.wii clean
make -C game -j8 BUILD_GAME_SO=0 BUILD_GAME_QVM=1 BUILD_MISSIONPACK=0
make -C engine -f Makefile.wii -j8 WII_BASEGAME=baseoa
tools/wii/stage_card.sh <card root> <dir with pak*.pk3> --game baseoa --clean
```

`--clean` deletes `apps/newgame` and the data directory on the card (or
in the SD image with `--image`, or Dolphin's sync folder with `--dolphin`)
before copying, so nothing from an earlier staging survives.

Compile-only check without devkitPPC (what this sandbox ran):

```
sudo apt-get install gcc-powerpc-linux-gnu
git clone --depth 1 https://github.com/devkitPro/libogc ../libogc
git clone --depth 1 https://github.com/devkitPro/libfat ../libfat
# libogc/libfat need generated version headers:
printf '#define _LIBFAT_MAJOR_ 1\n#define _LIBFAT_MINOR_ 1\n#define _LIBFAT_PATCH_ 5\n#define _LIBFAT_STRING "libFAT"\n' > ../libfat/include/libfatversion.h
sed 's/@LIBOGC_MAJOR@/2/;s/@LIBOGC_MINOR@/9/;s/@LIBOGC_PATCH@/0/;s/@LIBOGC_VER@/2.9.0/' ../libogc/libversion.h.in > ../libogc/gc/ogc/libversion.h
make -f Makefile.wii check LIBOGC_SRC=../libogc LIBFAT_SRC=../libfat
make -f Makefile.wii check-debug LIBOGC_SRC=../libogc LIBFAT_SRC=../libfat   # WII_DEBUG paths
tools/wii/check_qgl.sh          # every GL entry point the frontend calls is wired
```

## 4. Card layout

`tools/wii/stage_card.sh <card root> <dir with pak*.pk3> [--game baseoa] [--debug] [--clean]`
builds the whole layout below in one step (it clones spearmint-patch-data
if needed); `--image` and `--dolphin` target Dolphin's SD card instead,
see section 6. It refuses QVMs older than the game sources or from before
the pad menus, and a DOL built for another `--game` (section 3). The
manual layout:

```
<dev>:/apps/newgame/boot.dol           (<dev> is sd: or usb:; SD is probed first)
<dev>:/apps/newgame/meta.xml           (optional HBC metadata)
<dev>:/newgame/baseq3/pak*.pk3         test content (Quake III Arena)
<dev>:/newgame/baseq3/vm/mint-cgame.qvm
<dev>:/newgame/baseq3/vm/mint-game.qvm
<dev>:/newgame/baseq3/wii.cfg          from data/wii.cfg (binds for four seats)
<dev>:/newgame/baseq3/zz-newgame-content.pk3  the game's own maps and art, packed from content/ (docs/CONTENT.md)
<dev>:/newgame/baseq3/mint-game.settings  from spearmint-patch-data/baseq3 (plus its scripts/ and models/)
<dev>:/newgame/baseq3/<fallback-data contents>   from spearmint-patch-data/fallback-data
<dev>:/newgame/fonts/*.ttf             from spearmint-patch-data/fonts
```

For OpenArena content use `baseoa/` with `spearmint-patch-data/baseoa` and
build with `WII_BASEGAME=baseoa`. Configs, `qkey` and logs are written next
to the pk3s (`fs_homepath` = `fs_basepath`).

The QVMs can also be zipped into a pk3 (`vm/mint-cgame.qvm`, `vm/mint-game.qvm`
inside `zz-newgame-vm.pk3`) once they stop changing every hour.

## 5. Running

* The game boots to the title screen and is driven from the pads only:
  Title (START) -> Rules (mode, frag limit, time limit, bots, bot skill)
  -> Players (one panel per pad; START joins, stick picks the character,
  up/down the team in team games, A readies) -> Stage (a grid of the
  `.arena` maps for the mode) -> match. B backs out of every screen.
* START during a match opens the pause menu (resume, restart, quit to
  title); restart and quit ask again. The match pauses while it is up.
* A few seconds into the intermission the results screen opens: placings,
  then play again, back to Players (same rules, same pads), or quit.
* The last rules, seats, teams and stage are kept in the archived
  `ui_match*` cvars, so the next match starts where the last one left off.
* Pad 1 is seat 1 and always plays. The shared screens (title, rules,
  stage, pause, results) answer any pad; each Players panel listens only
  to its own pad.
* Binds are per seat by *command name*: `+attack` acts on seat 1, `+2attack`
  on seat 2, `2weapnext` on seat 2 and so on (`Com_LocalPlayerCvarName`).
  `data/wii.cfg` binds `2JOY_*` keys to the `2`-prefixed commands; a bind
  of `2JOY_A` to plain `+moveup` would make pad 2 drive player 1.
* Pads 2-4: join on the Players screen with START. During a match, START
  on an unused pad drops in (`CG_DropInSeat` in the cgame) and the empty
  quadrant says so. Console equivalents: `2dropin`, `3dropin`, `4dropin`,
  `Ndropout`.
* Desktop testing without pads: `ui_padkey <seat> <button>` presses a pad
  button through the normal key path (menus, drop-in). Bound commands such
  as START's `togglemenu` are queued behind the rest of a script, so a test
  script that wants the pause menu runs `togglemenu` itself.
* Four seats from the start: `set cl_localPlayers 15; map q3dm1` in the
  console (the value is a bitmask, reset to 1 after each connect).
* Hold LEFT on pad 1 at boot for 240p NTSC, RIGHT for 264p PAL; default is
  the console's preferred 480i/576i, which four quadrants need.
* Press the POWER button to power off; RESET returns to the Homebrew Channel.

## 6. Dolphin

Dolphin boots the DOL directly (File > Open) and homebrew sees only the
emulated SD card (libfat via SDIO), never a USB drive, so the data has to
be inside Dolphin's SD image. Two ways to get it there with the same
script, both from the MSYS2 shell. The sync folder needs no extra tools
and is the recommended loop; the raw image needs mtools, which MSYS2 only
ships as a MinGW package (`pacman -S mingw-w64-x86_64-mtools`; the script
finds it in `/mingw64/bin` from any MSYS2 shell):

1. **Write the raw image directly.** `--image FILE` stages into `<card
   root>` as usual and then copies `apps/` and `newgame/` into the FAT32
   image with mtools; a missing image is created at `--image-size`
   (default 2G). Use the `/c/...` path form:

   ```
   tools/wii/stage_card.sh /tmp/card /c/Games/Quake3/baseq3 --debug \
       --image "/c/Users/Alex/AppData/Roaming/Dolphin Emulator/Load/WiiSD.raw"
   ```

   Dolphin's own `WiiSD.raw` is 128 MB by default and the Quake III paks
   need about 470 MB; the script refuses an image that is too small.
   Delete it first (the script recreates it) and set Config > Wii > "SD
   Card File Size" to the same size, or write to a new file and point "SD
   Card Path" at it. Tick "Insert SD Card".

2. **Sync folder.** `--dolphin` stages into the folder named in Config >
   Wii > SD Card Settings > "SD Sync Folder" (`<card root>` is ignored).
   It finds Dolphin's user folder the way Dolphin does: on Windows the
   registry, then `Documents\Dolphin Emulator` if it exists (older
   installs), then `AppData\Roaming\Dolphin Emulator`; set
   `DOLPHIN_USER_DIR` for a portable Dolphin. It prints the folder and
   warns when Dolphin.ini has folder sync off, which is Dolphin's default:
   then games boot the old `WiiSD.raw` and never see the new files. With
   "Insert SD Card" and "Automatically Sync with Folder" ticked and "SD
   Card File Size" at Auto, starting a game rebuilds `WiiSD.raw` from the
   folder and stopping it writes the image back over the folder, so stage
   only while no game is running:

   ```
   tools/wii/stage_card.sh . /c/Games/Quake3/baseq3 --debug --dolphin
   ```

   This is the easier loop for iterating: rerun the script after each
   DOL build and just restart the game in Dolphin.

Then map four GameCube controllers (Controllers > GameCube Controllers,
"Standard Controller" on ports 1-4) and open `engine/build-wii-debug/boot.dol`.

Logs: only the **debug** DOL writes `newgame/boot.txt`, `diag.txt` and
`crash.txt` (stage with `--debug`, and open `build-wii-debug/boot.dol`,
not `build-wii/boot.dol`). They land in the SD image; read them with
`mcopy -i WiiSD.raw ::/newgame/diag.txt -` or, with the sync folder,
from `Load/WiiSDSync/newgame/` after you *stop* the emulation (Dolphin
writes the image back to the folder on stop, not while running).
`diag.txt` holds everything the engine printed, including the memory
lines. There is no in-game console on the Wii build: it has no keyboard,
so configuration goes through `wii.cfg` and `+set` in `wii_main.c`, and
diagnostics through the log files.

Dolphin does not reproduce memory exhaustion, cache coherency or IOS
timing, so treat it as a fast-iteration tool only.

## 7. Debugging on hardware

Build with `make -f Makefile.wii debug`. On the card after a run:

* `<dev>:/newgame/boot.txt`: boot timeline; the last line names the step
  that did not return.
* `<dev>:/newgame/diag.txt`: engine console output (`com_logfile 2`),
  `Sys_Error` text, JIT `mmap` slot log, GX backend warnings, and the GP
  profiler windows with `WII_GX_PROFILE=1`.
* `<dev>:/newgame/crash.txt`: written at boot and overwritten by
  `Sys_Error`; if it still says "main() started", the console died before
  any error path ran (usually a GX FIFO hang or a stack overflow).
* A `Sys_Error` also switches back to the text console and waits for START.

In-game: `meminfo` (hunk high-water marks), `hunklog` (debug build),
`com_speeds 1` (frame breakdown to `diag.txt`), `r_showImages 1`,
`r_speeds 1`.

## 8. Memory layout and the QVM compiler

Wii memory as this build uses it (Dolphin and a retail Wii are the same
to within a megabyte):

| Region | Size | Holds |
|---|---|---|
| MEM1 (24 MB) | 10.5 MB | DOL text, data and bss (static arrays: `cl_main` 1.8 MB, `cl_cin` 1.5 MB, `snd_dma` 1.1 MB, the 512 KB stack) |
| MEM1 | 1.5 MB | two XFBs, GX FIFO, libogc |
| MEM1 | rest (about 12 MB) | libogc malloc arena, part 1 |
| MEM2 bump (Arena2 minus 10 MB, 41 MB on a 51 MB Arena2) | 32 MB | hunk (`com_hunkMegs`): both VM data segments (8 MB each), BSP, models, shader text, sounds (`com_soundMegs 2`), render lists |
| MEM2 bump | 6 MB | zone (`com_zoneMegs`): `svs.clients` (about 1.6 MB), parse entities (1 MB), pk3 directories, cvars, strings |
| MEM2 bump | 3 MB | JIT code buffers (1.3 MB cgame + 1.5 MB game; overflow goes to malloc) |
| MEM2 | 10 MB | libogc malloc arena, part 2 (GX textures, FreeType, libfat, the instruction pointer tables, zip state) |

Measured on the desktop build of this tree (oa_dm1, 3 bots): the game VM
uses 1.37 MB of its heap with three bots (about 430 KB per bot, all bot
AI data lives in the game VM in mint-arena), the cgame heap is unused,
map content on the hunk is about 6 MB, and botlib adds about 1 MB.
`vm_gameHeapMegs 5` keeps the game segment at 8 MB; a 4 MB segment
(`vm_gameHeapMegs 1`) works for at most three bots.

The boot console and `diag.txt` print the actual arena sizes.

The PowerPC JIT needs 12.3 MB (mint-cgame) and 14.4 MB (mint-game) of
temporary memory per compile, measured by running the compiler under
qemu-ppc. That does not fit in the malloc arena next to a loaded map, so:

* the compiler's node arena is carved out of hunk temp memory while the
  hunk has room (it falls back to malloc chunk by chunk), and
* compiled code and its pointer table are kept across `VM_Free` in a
  cache keyed by VM name and a checksum of the QVM image (`vm_powerpc.c`,
  `VM_CompiledCache*`). Each QVM is compiled once per boot, when the hunk
  is nearly empty; every later map load reuses the code. A changed
  `.qvm` on the card is detected and recompiled.

The console line `VM <name>: compiler used N KB of hunk temp memory and
M KB of heap` shows which path was taken; M should be 0.

## 9. What to expect at first boot, in order

1. Link errors from newlib/libogc API drift (the sandbox could not link).
2. `boot.txt` stopping before "Com_Init done": filesystem paths or the MEM2
   bump. `Wii_MEM2_Init` takes 40 MB off the top of Arena2; if libogc on
   your toolchain reserves more for IOS, lower `WII_MEM2_BUMP_MAX`.
3. A black screen after "Com_Init done": GX. `r_clear 1` paints the
   viewport magenta if the copy path works at all.
4. Textures wrong or flickering: cache flush on a new buffer path. Every GX
   array must come from `GXBE_DrawTess`'s ring or be `DCFlushRange`d.
5. Pad 2-4 not joining: check that `2dropin` from the console works first;
   then that `IN_Frame` sees the channel (`PAD_ScanPads` connected mask).

## 10. Features cut for the first playable, and the recommendation on each

| Cut | Saves | Recommendation |
|---|---|---|
| Wiimote, Nunchuk, Classic Controller, Wii U GamePad, USB HID pads, USB keyboard | Bluetooth stack, USB stack, about 1.5k lines of input code, a class of hangs | Keep cut. The brief fixes GameCube-only. |
| Networking (sockets, LAN browser, downloads, master servers) | libogc network init, `net_ip.c`, cURL | Keep cut for the first playable; the donor's shim exists if LAN play is ever wanted. |
| OpenAL, Ogg Vorbis, Opus, MP3, VoIP, Mumble | about 1 MB of code, decode CPU | Keep cut. Test content is WAV. Music later means Vorbis or pre-decoded WAV; decide when there is music. |
| OpenGL2 renderer, AVI capture, autoupdater, non-Q3 BSP loaders | code size | Keep cut. |
| Stencil shadows (`cg_shadows 2`), `r_measureOverdraw`, GL fog (`r_useGlFog`), wireframe | GX has no stencil and no user clip planes | Keep cut. Blob shadows (`cg_shadows 1`) are a CGame choice for later. |
| Model LOD levels 1 and 2 | 30-50% of player model hunk | Keep cut; `r_lodbias` is meaningless on this backend anyway. |
| Four distinct default player models | 13 MB measured on desktop | Ship one or two models; set `2model`..`4model` in `mint-game.settings`. |
| 65536 draw surfaces, 4096 entities, 128 poly buffers, 32-deep snapshot history | about 45 MB of the 84 MB desktop hunk | Done. Reverse only with a measured reason. |
| Bots | game VM heap (AAS route cache) | Keep, but with `max_routingcache 1024` and two bots until hardware numbers exist. |
| FreeType runtime fonts | about 500 KB code plus glyph atlases | Keep for now; pre-render to `fontImage_*` files if `meminfo` shows the atlases. |
| 60 fps cap | nothing to save; it is the target | Start at 30. Four `R_RenderView` passes on a 729 MHz core will not hold 60. |
| Music, cinematics, demos, screenshots | already compiled in; cost nothing until used | No action. |

Features deliberately kept: drop-in/drop-out, per-seat binds and analog
settings, bots, the in-game console (via the CGame console; a USB keyboard
is not needed because `wii.cfg` and `+set` cover configuration).
