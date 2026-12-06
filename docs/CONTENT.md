# Content pipeline: maps, characters, weapons, menu and HUD art

The game's own content lives in `content/`, laid out exactly as the game
sees it. One command compiles the maps, packs everything the game loads
into `build/content/zz-newgame-content.pk3`, and checks the result against
the engine's rules and the Wii budgets. `tools/wii/stage_card.sh` copies
that pk3 to the card; the `zz` prefix sorts it after the stock paks, so a
file in it replaces a stock file of the same name.

Only original art, or art whose licence allows it, goes into `content/`
(see `LICENSING_NOTE.md`). Stock Quake III or OpenArena data stays test data
and is never copied into `content/`.

## 1. Quick start

Once, to fetch and build the map tools (section 3):

```bash
tools/content/setup.sh
```

Every time content changes:

```bash
make content
```

Then stage the card as usual (`docs/BUILD_WII.md`, section 4), or copy the
pk3 into a desktop run directory's game folder to test there.
`tools/wii/stage_card.sh` packs `content/` itself on every run (without
compiling `.map` files), so maps that are committed as `.bsp`, such as the
ones `obj2bsp.py` makes, need no `make content` before staging. Packing
uses the first of `zip`, Python 3 or Windows' own `tar.exe` that it finds,
so Git Bash on Windows 10 or 11 needs nothing extra.

## 2. The content tree

| Path in `content/` | What | Section |
|---|---|---|
| `maps/<map>.map` | map source from the editor (compiled by `make content`, the `.map` itself is not shipped) | 4 |
| `scripts/<map>.arena` | registers a map with the Stage screen | 4 |
| `levelshots/<map>.png` | the map's picture on the Stage screen | 4, 7 |
| `textures/<set>/<name>.tga` | map textures | 4 |
| `env/<sky>/sky_rt.tga` ... | skybox images | 4 |
| `scripts/*.shader` | shaders (sky, effects); plain textures need none | 4 |
| `models/players/<name>/` | a character: three MD3s, `animation.cfg`, skins, icons | 5 |
| `scripts/characters.txt` | optional roster: which characters the Players screen offers, in order | 5 |
| `scripts/bots.txt`, `botfiles/` | bots for the new characters | 5 |
| `models/weapons2/<weapon>/` | weapon models, at the stock paths | 6 |
| `icons/iconw_<weapon>.tga` | weapon icons (HUD weapon panel) | 6 |
| `menu/title.png`, `menu/background.png` | title logo and menu backdrop | 7 |
| `hud/atlas.tga` | HUD art | 7 |
| `sound/`, `music/` | sounds, at the stock paths they replace | |

Packed: `.tga .jpg .jpeg .png .shader .arena .skin .cfg .md3 .iqm .bsp .aas
.wav .ogg .opus .txt .settings .ttf .roq`, and `.c`/`.h` under `botfiles/`.
Everything else (`.map`, `.blend`, `.xcf`, `.psd`, `.ase`, `.obj`, notes)
stays out, so working files can live beside the assets.

Templates for the text files are in `tools/content/templates/`.

## 3. Tools

`tools/content/setup.sh` clones pinned revisions of
[NetRadiant-custom](https://github.com/Garux/netradiant-custom) (for
`q3map2`) and [bspc](https://github.com/bnoordhuis/bspc) (bot navigation)
into `tools/content/src/`, builds them, and puts wrappers in
`tools/content/bin/`. Both directories are git-ignored. The host packages
for Debian/Ubuntu, MSYS2 and macOS are listed at the top of the script.

`setup.sh --editor` also builds the NetRadiant-custom editor (needs Qt 5).
On Windows the prebuilt release is simpler: download it from the
NetRadiant-custom releases page, choose the Quake III Arena game, and set
`Q3MAP2` to its `q3map2.exe` when running the build. In the editor, the
engine path is the repository root and the mod directory is `content`, so
the texture browser shows `content/textures`.

`build.sh` finds the tools in `tools/content/bin/`, or wherever `Q3MAP2`
and `BSPC` point.

## 4. Maps

### Building

Two routes, as in `FEATURE_PLAN.md` item 2:

* **Brushes** (recommended for arenas): load the mesh into Blender only as
  a size and shape reference, and build the playable geometry in the
  editor from brushes and patches. Clean collision, real vis, small
  lightmaps, working bots.
* **Mesh as `misc_model`**: export the mesh from Blender as ASE or OBJ into
  `content/models/mapobjects/`, place it with a `misc_model` entity, and
  hand-build clip brushes (`common/clip`) around everything players stand
  on; do not rely on q3map2's automatic clipping. Decimate and merge
  materials in Blender first. The mesh is baked into the BSP, so the
  `.ase`/`.obj` is not shipped.
* **A whole model as the stage** (no editor, no q3map2): `obj2bsp.py`
  turns a textured OBJ into a floating stage (next section). The model
  itself is the floor and the collision. This is how `gamecube` is made.

### Maps from a 3D model

```bash
tools/content/obj2bsp.py mapsrc/<map>
```

`mapsrc/<map>/` holds the model (`.obj`, `.mtl`, the textures the `.mtl`
names) and a `map.json`. The tool writes `content/maps/<map>.bsp`,
`content/textures/<map>/*.png` and `content/scripts/<map>.arena`; commit
them with the sources, since the card is staged from `content/`. Then make
the levelshot (Registering, step 2). It needs Python 3 with numpy and
Pillow (`pip install numpy pillow`).

What it builds: the model scaled and stood on its base, floating over a
`trigger_hurt` kill floor, inside a gradient backdrop box. Lighting is
baked into the vertex colours. Spawn points and items are placed on the
largest flat walkable area, away from its edges, and spread out. The
results camera looks at the stage from above one corner.

How: each material's triangles are stored in chunks of 96 as Spearmint
terrain surfaces (BSP surface type 6). The renderer draws them as vertex-lit
triangle soup, and the collision code builds facets from the same triangles,
so players stand on exactly what they see. Facets are solid from the front
only: the model must be closed and face outward (the tool stops if it faces
inward). There is no vis data and no `.aas`, so bots cannot move on these
maps. The open stage is drawn whole in every view anyway. The asset check
warns about the missing vis data and `.aas` on these maps; both are
expected.

`map.json` keys (`mapsrc/gamecube/map.json` is a full example):

| Key | Default | Meaning |
|---|---|---|
| `obj` | (required) | the OBJ file in this folder |
| `scale` | (required) | game units per model unit. A player is 56 units tall; measure the model and pick a scale that makes the top a good arena |
| `name` | folder name | map name (`map gamecube`) |
| `longname` | `name` | name on the Stage screen |
| `type` | `ffa team` | modes the map appears in |
| `order` | none | Stage screen position: arenas with an order come first, lowest first, and the first one is preselected |
| `up` | `y` | the model's up axis, `y` (most exporters) or `z` |
| `yaw` | 0 | turn the model about the vertical, in degrees |
| `mtl` | from the OBJ | material library, if the OBJ does not name it |
| `textures` | from the MTL | `{"material": "file.png"}`, to override or supply a material's texture |
| `uv_fallback` | none | `{"material": [u, v]}`: one texture coordinate for a material whose UVs are missing or broken, to give it a single colour from its texture |
| `max_texture` | 512 | textures are resized to a power of two no larger than this |
| `spawns` | 8 | spawn points |
| `edge_margin` | 96 | how far spawns and items stay from an edge |
| `items` | none | list of `{"classname": ..., "count": n, "center": true}`; `center` puts the item at the middle of the stage |
| `light` | sun 0.55, sky 0.15, ambient 0.5 | `sun_dir` (towards the sun), `sun`, `sky`, `ambient` |
| `kill_depth` | 256 | how far below the stage the kill floor starts |
| `backdrop` | purple | `top`, `horizon`, `bottom` colours (0 to 255) and `half_size` of the box |
| `worldspawn` | none | extra worldspawn keys |

Models: triangles or polygons, `v`/`vt`/`vn`, one `map_Kd` per material.
Keep to the triangle budget below; decimate first if needed.

### Compiling

`make content` compiles each `content/maps/<map>.map` whose `.bsp` is
missing or older:

```
q3map2 -fs_basepath <repo> -fs_game content -meta   <map>
q3map2 -fs_basepath <repo> -fs_game content -vis    <map>
q3map2 -fs_basepath <repo> -fs_game content -light -fast -samplesize 32 <map>
bspc -bsp2aas <map>.bsp
```

Work files go to `build/content/work/maps/` (with a `.log` per map); the
`.bsp` and `.aas` to `build/content/out/maps/`. `--force` recompiles
everything. `SAMPLESIZE=64 make content` halves the lightmap resolution
when there are too many lightmaps. To block out with stock textures, point
q3map2 at the stock data too: `Q3MAP2_FS="-fs_basepath /games/quake3"`.
Ship the final map with its own textures.

### Rules for four-seat splitscreen

| Rule | Why |
|---|---|
| About 3,000 to 5,000 world triangles in total | open arenas give vis nothing to cull, so the whole map is drawn in every view, four times a frame at 30 fps on a 729 MHz CPU |
| Single-stage shaders plus the lightmap; most textures need no shader at all | every stage is another pass in each of the four views |
| At most about 8 lightmaps (`-samplesize 32` or more) | lightmaps are textures held for the whole match |
| Textures power of two, 256 or smaller for most, never over 1024 | loaded at `r_picmip 1` and 16 bit; other sizes are resampled at load |
| A `trigger_hurt` kill floor under the platforms (`dmg` 1000) | no falling forever |
| At least 8 `info_player_deathmatch` | four players plus bots |
| Item and weapon placements | the arena is otherwise empty |
| An `info_player_intermission` with a good view | the results camera and the levelshot use it |
| A cheap skybox: six 256 or 512 images (`tools/content/templates/sky.shader`) | the port forces `r_fastsky 0` |

Scale: a player is 30 x 30 x 56 units, jumps about 45 units and steps 18.

### Registering

1. `scripts/<map>.arena` (template `map.arena`): `map`, `longname`, and
   `type` with `ffa`, `team` or both. The Stage screen lists every arena
   whose `type` has the chosen mode; nothing in the code names a map.
2. `levelshots/<map>.png`: after `make content`, run

   ```bash
   tools/content/levelshot.sh <map> <desktop run dir>
   ```

   It starts the desktop engine on the map, moves to the
   `info_player_intermission` point, hides the HUD and saves a 256 x 256
   shot of the 4:3 view into `content/levelshots/`. Run `make content`
   again to pack it. Any 256 x 256 image works as well.
3. The `.aas` from bspc, so bots can play. An arena's `bots` key lists the
   bots that suit it (names from `scripts/bots.txt`); a match takes its
   bots from that list first, then at random.

## 5. Characters

### Files

`models/players/<name>/`:

| File | Notes |
|---|---|
| `lower.md3`, `upper.md3`, `head.md3` | the body split at the waist and neck. Tags: `tag_torso` in `lower.md3`; `tag_head` and `tag_weapon` in `upper.md3` |
| `animation.cfg` | frame ranges in a fixed order (template `animation.cfg`, which explains the numbering) |
| `lower_default.skin`, `upper_default.skin`, `head_default.skin` | surface name to texture: `l_legs,models/players/<name>/body.tga` |
| `*_red.skin`, `*_blue.skin` | team colours. Without them a team game cannot load the character and uses the default team model instead |
| `icon_default.tga`, `icon_red.tga`, `icon_blue.tga` | portraits for the Players screen, HUD, scoreboard and results; 64 x 64 or 128 x 128. The Players screen lists characters by `icon_default` |

The animation set is Quake III's: three deaths (each with a held last
frame), gesture, attack, attack2, drop, raise, stand and stand2 for the
torso; walk-crouch, walk, run, back, swim, jump, land, jump-back,
land-back, idle, idle-crouch and turn for the legs. Characters that do not
split cleanly can use `fixedlegs` / `fixedtorso` and `headoffset`.

### Budgets

| | Budget |
|---|---|
| Triangles, three parts together | about 1,200 |
| Textures | one 256 x 256 per part, or one shared |
| Frames | about 150 at 10 to 15 fps (an MD3 stores every vertex in every frame) |
| MD3 bytes, three parts together | under 1.5 MB, so four distinct characters fit the hunk |
| LOD models | none (`_1`/`_2` LODs are cut) |

Scale: the collision box is fixed at 30 x 30 x 56. In model space the feet
are at z = -24 and the top of the box at +32; characters much shorter or
wider are scaled to fit rather than given another box.

### Exporting from Blender

Retarget or author the animation set on the rigged character, split the
mesh into the three parts, add the tag triangles, and export each part
with a Blender MD3 exporter, sampling the timeline at 10 to 15 fps. Write
`animation.cfg` to match the exported frame ranges, then run
`make content-check`: it reports frame ranges that run past the end of a
part, missing tags, skins naming surfaces the model does not have, and
missing textures.

### Making them the game's characters

* `scripts/characters.txt` (template `characters.txt`) lists the
  characters on the Players screen, in order. Without it the screen lists
  every character on disk, stock test models included.
* Defaults for console games and fallbacks: the `cvarDefault` lines in
  `tools/content/templates/game-settings.txt` go into the staged
  `mint-game.settings`. Matches started from the menus set each seat's
  model themselves.
* Bots: one entry per bot in `scripts/bots.txt` (template `bots.txt`); a
  personality file under `botfiles/bots/` or a stock one while testing.

## 6. Weapons

Weapons keep the stock paths and behaviour, so a new model replaces a stock
one without code: `models/weapons2/<weapon>/<weapon>.md3` (for example
`rocketl/rocketl.md3`, `plasma/plasma.md3`, `machinegun/machinegun.md3`),
an optional `<weapon>_flash.md3` muzzle flash, and the icon
`icons/iconw_<weapon>` named in `bg_itemlist` (`game/code/game/bg_misc.c`;
for example `iconw_rocket`, `iconw_plasma`).

* One MD3 with `tag_flash` at the muzzle; the origin is the grip, +X
  forward, as it sits on the character's `tag_weapon`.
* At most about 300 triangles, textures from a shared atlas.
* No `_hand.md3`: there is no first-person view.

New weapon behaviour (fire rate, damage, projectiles) is code in
`g_weapon.c`, `g_missile.c` and `bg_pmove.c`, a separate design task.

## 7. Menu and HUD art

All of it is optional; without it the menus and HUD draw flat panels.
Images are drawn in 640 x 480 virtual coordinates; on the Wii the screen is
480i or 576i, and a quadrant is a quarter of that, so fine detail and thin
lines do not survive.

| Image | Size | Drawn |
|---|---|---|
| `menu/title` | 512 x 256, with alpha | the title screen, in place of the text title |
| `menu/background` | 512 x 512 or 512 x 256 | stretched behind every menu screen |
| `levelshots/<map>` | 256 x 256 | Stage screen cells (4:3, so the shot is squeezed back) |
| `models/players/<name>/icon_default` | 64 x 64 or 128 x 128 | Players screen, HUD portrait, scoreboard, results |
| `icons/iconw_<weapon>` | 64 x 64 | HUD weapon panel |
| `hud/atlas` | 256 x 256, with alpha | HUD panels, frames, bars and the hit flash |

A plain image needs no shader: 2D images load without mipmaps or picmip.
A shader of the same name replaces the image; for `hud/atlas` it must keep
`nopicmip` and `nomipmaps` (template `hud.shader`).

### HUD atlas regions

The HUD draws these pixel rectangles of `hud/atlas` (`hudArtRegions` in
`game/code/cgame/cg_draw.c`):

| Region | x, y, w, h | Use | Colour |
|---|---|---|---|
| Panel | 0, 0, 256, 96 | background of the status, weapon and score panels, stretched | drawn as is |
| Frame | 0, 96, 96, 96 | frame around the portrait and panels | tinted with the seat or team colour |
| Bar | 96, 96, 160, 16 | health and armour bar fill, stretched to the value | tinted with the bar colour |
| Flash | 0, 192, 64, 64 | hit flash, stretched down the left edge of the view (112 x 480) and mirrored for the right | tinted red |

Tinted regions should be white or grey on transparency: the tint
multiplies them. The rest of the atlas is unused.

## 8. Checking

`make content` ends by running `tools/content/check_assets.py` on the
pk3; `make content-check` runs it on `content/` without packing. Errors
fail the build: things the engine refuses or replaces (a character that
falls back to the default model, a missing texture that would draw as a
checkerboard, an `animation.cfg` past the end of a part, a map without an
`.arena` entry). Warnings are the budgets above.

During development, pass the stock paks so references to stock files are
resolved and listed rather than reported missing:

```bash
tools/content/build.sh --runtime /games/quake3/baseq3/pak0.pk3
```

## 9. Not verified yet

* `setup.sh` was written against the pinned sources but not run in the
  environment that wrote it, which does not build downloaded third-party
  code. Expect to adjust package names on the first run, and bspc on
  MSYS2 in particular.
* The map compile commands in `build.sh` are the standard q3map2 and bspc
  ones but have not been run on a map from this tree yet. The packaging,
  the checks, `levelshot.sh` and the menu and HUD art hooks were tested on
  the desktop build with OpenArena data.
* Memory: `meminfo` on the debug DOL with four distinct characters and the
  target map is the acceptance test for both budgets above (Dolphin or
  hardware).
* `obj2bsp.py` maps (`gamecube`) were played on the desktop build: rendering,
  walking, jumping, item pickups, the kill floor, and four-seat splitscreen.
  On the Wii they go through the same renderer front end and collision code.
  They have not yet been run in Dolphin or on hardware.
