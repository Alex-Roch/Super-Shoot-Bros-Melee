# Feature plan: third-person view, maps, characters and weapons, simplified UI

Status: plan only, no code written. Every file and line reference below was
read in this tree (engine `c48bdf60`, game `482d5283`, with the Wii changes).

Scope note on content: items 2 to 4 are written as engine and pipeline work
that takes **original or properly licensed** meshes, textures and UI art.
The plan does not cover importing the ripped commercial models and textures
linked in the request; the pipeline itself is the same for any source mesh,
so nothing below depends on where the art comes from.

Order of work recommended: 1 (third person) -> 4a (HUD) -> 3 (one character,
one weapon) -> 2 (one map) -> 4b (menus) -> more content. Third person
changes what every later asset needs (no first-person hand models, the
player's own model is always on screen), so it goes first.

All four items are game-side (QVM and data). The desktop build stays the
regression harness (`docs/DESKTOP_BASELINE.md`): each step must run four
seats on desktop before it is tried on Dolphin or hardware.

---

## 1. Third-person default view

### What already exists

Spearmint already has a per-seat third-person camera and a third-person
crosshair. This item is mostly defaults and tuning, not new systems.

| Piece | Where |
|---|---|
| Per-seat cvars `cg_thirdPerson`, `cg_thirdPersonRange`, `cg_thirdPersonAngle`, `cg_thirdPersonHeight`, `cg_thirdPersonSmooth` (seat 2 is `2cg_thirdPerson`, and so on) | `game/code/cgame/cg_main.c:553-557` |
| Decision per seat, per frame (`renderingThirdPerson`) | `cg_view.c:1137` |
| Camera placement, wall collision trace | `CG_OffsetThirdPersonView`, `cg_view.c:333` |
| First-person origin and axis kept for aiming | `cg.firstPersonViewOrg/Axis`, `cg_view.c:442, 857-863` |
| Third-person crosshair: traces from the first-person eye along the aim direction and draws a sprite at the hit point | `CG_DrawThirdPersonCrosshair`, `cg_draw.c:1998`, called at `cg_draw.c:3040` |
| 2D crosshair suppressed in third person | `cg_draw.c:1862, 1932` |
| Own model shown or hidden (`RF_ONLY_MIRROR`) | `cg_players.c:2230`, `cg_weapons.c:1398` |
| View kick, bob, damage blob disabled in third person | `cg_view.c:458, 481, 1147` |
| Sound listener "inside own head" flag | `cg_view.c:1172` |

Shots are fired by the server from the eye (`CalcMuzzlePoint`,
`game/code/game/g_weapon.c`), not from the camera. The existing crosshair
sprite is placed where that eye trace lands, so it shows the true impact
point. Gameplay, prediction, bots and hit detection need no change.

### Steps

1. **Defaults.** In `cg_main.c:553-554` set `cg_thirdPerson` default to
   `1`, raise `cg_thirdPersonRange` (40 is too close; start at 80 to 100)
   and remove `CVAR_CHEAT` from range and angle so they can be tuned from
   `data/wii.cfg`. Add the four seats' values to `wii.cfg` as well, since
   there is no console on the Wii.
2. **Camera feel** in `CG_OffsetThirdPersonView`:
   * It halves view pitch (`refdefViewAngles[PITCH] *= 0.5`) and aims at a
     point 512 units ahead (`FOCUS_DISTANCE`). That makes the crosshair
     sprite drift up and down the screen as the player looks around. Either
     accept it, or orbit the camera on the full pitch around a pivot above
     the shoulder so the aim point stays near screen centre. Recommended:
     full-pitch orbit with a small sideways offset (over the shoulder), so
     the player model does not cover the crosshair.
   * Add a side offset cvar rather than abusing `cg_thirdPersonAngle`,
     which also rotates yaw (`cg_view.c:418`).
   * When the collision trace pulls the camera inside roughly 24 units of
     the player, hide the own model (reuse the `RF_ONLY_MIRROR` path) so
     the view is not filled by the back of a head in corridors.
3. **Crosshair.** Keep the sprite approach. Check two things:
   * It uses `RF_DEPTHHACK | RF_CROSSHAIR` (`tr_backend.c:729-734`); on GX
     this goes through `GXBE_DepthRange` (`renderergx/tr_gx.c:637`). Confirm
     on Dolphin that the sprite draws on top of world geometry.
   * When the eye trace hits something close (player against a wall) the
     sprite jumps toward the camera. Clamp a minimum distance.
   * `CG_ScanForCrosshairEntity` (name display) should trace from
     `firstPersonViewOrg`, not `refdef.vieworg`; verify and fix if needed.
4. **Zoom.** `+zoom` in third person just narrows FOV. Decide: disable zoom,
   or switch that seat to first person while zoom is held (set
   `renderingThirdPerson` false when `cg.cur_lc->zoomed`).
5. **Things that only made sense in first person.** Damage direction
   indicators, view kick and the damage blob are off in third person; add a
   simple HUD hit flash (item 4a) so players still notice damage. Skip
   registering `_hand.md3` models in `CG_RegisterWeapon`
   (`cg_weapons.c:660`) when first person is not offered at all.
6. **Cost.** Each view now draws its own player too: 16 player draws per
   frame with four seats instead of 12, minus four first-person weapons.
   Two extra traces per seat per frame. Measure with `com_speeds 1` on the
   debug DOL; this is why character triangle budgets in item 3 are tight.

Acceptance: four seats on desktop, each with a visible own character, the
crosshair sprite on the impact point for hitscan and projectile weapons,
no camera clipping through walls, death cam and spectator still correct.

---

## 2. New default maps

### Constraints set by this engine

* Only Quake III BSP loads (other BSP loaders were cut, `BUILD_WII.md`
  section 10). A model file is not a map: a map needs collision brushes,
  visibility data, lightmaps, entities and an AAS file for bots.
* Budgets (Wii): about 6 MB of hunk for map content was the measured
  baseline; `WII_MAX_DRAWSURFS` 0x4000 (`wii_platform.h:144`); 1024
  entities; `SHADER_MAX_VERTEXES` 1201 per batch; textures power of two,
  at most 1024, loaded at `r_picmip 1` and 16 bit; the scene is rendered
  four times per frame at 30 fps on a 729 MHz CPU with software transform
  in the frontend. Target about 3,000 to 5,000 world triangles in view and
  very few shader stages (single stage plus lightmap).
* Scale: a player is 30 x 30 x 56 units, jump height about 45, step 18.

### Pipeline (build once, reuse for every map)

1. **Tooling.** Add `tools/content/` with a setup script that fetches
   NetRadiant-custom (editor plus `q3map2`) and a `bspc` build (mint-arena's
   bspc or `bnoordhuis/bspc`) on the desktop host. Add a top-level
   `content/` source tree (`maps/*.map`, `textures/`, `scripts/*.shader`,
   `models/`) and a `make content` step that compiles and zips to
   `zz-newgame-content.pk3`. Extend `tools/wii/stage_card.sh` to copy it.
2. **From a mesh to a map**, two workable routes:
   * *Rebuild as brushes* (recommended for arenas): load the mesh into
     Blender only as a size and shape reference, then build the playable
     geometry in the editor from brushes and patches. Gives clean
     collision, real vis, small lightmaps, working bots.
   * *Mesh as `misc_model`*: export the mesh from Blender as ASE or OBJ,
     place it in a `.map`, and hand-build clip brushes around it (do not
     rely on q3map2 auto-clip for anything players stand on). Faster for
     organic shapes; costs more triangles and bakes vertex light or large
     lightmaps. Decimate and merge materials in Blender first.
3. **Compile.** `q3map2 -meta`, `-vis`, `-light -fast -samplesize 32` (keep
   lightmap count low), then `bspc -bsp2aas` for bots.
4. **Design rules for four-seat splitscreen.** Open, floating-platform
   style arenas are a good fit for small screens but give vis nothing to
   cull, so the whole map is drawn in every view: keep the total triangle
   count at the in-view budget above. Add a `trigger_hurt` kill floor under
   the platforms, at least eight `info_player_deathmatch` spawns, and item
   and weapon placements. Use a cheap skybox (the port already forces
   `r_fastsky 0`; six 256 or 512 textures).
5. **Registration.** One `scripts/<map>.arena` per map (read by
   `UI_LoadArenas`, `q3_ui/ui_gameinfo.c:176-205`), a `levelshots/<map>`
   image (used at `ui_startserver.c:215`), and bot lists per arena.
6. **Default map.** The menus of item 4b list arenas from the `.arena`
   files, so nothing is hard-coded; if a boot-to-map shortcut is wanted,
   add it to the command line in `engine/code/wii/wii_main.c:197`.

Acceptance: `meminfo` on the debug DOL shows hunk headroom with four seats
and two bots; bots navigate; no falling out of the world; 30 fps holds in
the worst view on hardware (Dolphin does not reproduce the CPU limit).

---

## 3. New character and weapon assets

### How the game loads them today

* **Players**: three MD3 files per character, `lower.md3`, `upper.md3`,
  `head.md3`, joined by tags (`tag_torso`, `tag_head`, `tag_weapon`), with
  `animation.cfg` listing frame ranges in a fixed order, `.skin` files and
  an icon (`CG_RegisterPlayerModelname`, `cg_players.c:706-770`).
  Defaults for seats 1 to 4 are `DEFAULT_MODEL`..`DEFAULT_MODEL4` in
  `game/code/game/bg_public.h:879-888`; the baseline measured 13 MB of hunk
  for four distinct stock models.
* **Weapons**: world model path from `bg_itemlist` (`bg_misc.c`), plus
  `_flash.md3`, `_barrel.md3`, `_hand.md3` beside it (`CG_RegisterWeapon`,
  `cg_weapons.c:634-663`), icons, and sounds.
* MD3 is vertex animation: every frame stores every vertex (8 bytes per
  vertex per frame). 1,200 vertices x 200 frames is about 1.9 MB before
  textures. The renderer also has IQM (skeletal) compiled into the Wii
  build (`tr_model_iqm.c` in `Makefile.wii`), but CGame's player code is
  built around the three-part MD3 layout.

### Recommended approach

**Phase A, no code:** produce three-part MD3 characters and MD3 weapons at
the stock paths, so everything loads unchanged.

1. In Blender, start from a rigged source character. Retarget or author the
   Quake III animation set: death x3, gesture, attack, attack2, drop, raise,
   stand, stand2 for the torso; walk-crouch, walk, run, back, swim, jump,
   land, jump-back, land-back, idle, idle-crouch, turn for the legs.
2. Split the mesh at the waist and neck into the three parts, add the three
   tag triangles, and export each part with a Blender MD3 exporter. Write
   `animation.cfg` to match. Characters that do not split cleanly (short
   or round bodies) can use `fixedlegs` / `fixedtorso` and `headoffset`
   in `animation.cfg` (`cg_players.c:211-237`).
3. Budgets per character: at most about 1,200 triangles total, one 256 x
   256 texture per part (or one shared), animations sampled at 10 to 15
   fps for about 150 frames total. Aim for under 1.5 MB of hunk each so
   four distinct characters fit; no LOD files (LOD 1 and 2 are cut).
4. Weapons: one MD3 each with `tag_weapon` and `tag_flash`, at most about
   300 triangles, shared texture atlas. With third person as the only view
   the `_hand.md3` models are not needed (see item 1 step 5).
5. Scale check: the collision box is fixed at 30 x 30 x 56 in
   `bg_pmove.c` / `g_client.c`. Characters that are much shorter or wider
   either get scaled art or a per-character box; the second is a gameplay
   change touching prediction and bots, so start with scaled art.
6. Set `DEFAULT_MODEL*` and the `2model`..`4model` defaults in
   `mint-game.settings`, add bot definitions (`scripts/bots.txt`,
   `botfiles/bots/*`) for the new characters, and replace the icons used
   by the HUD and menus.

**Phase B, only if memory forces it:** single-mesh skeletal players via
IQM. Needs a rewrite of the player entity code (`CG_Player`,
`CG_PlayerAnimation`, tag attachment by bone) and CPU skinning in the
frontend for 16 player draws a frame. Do not start here.

**Weapon behaviour** (fire rate, damage, projectiles) lives in
`g_weapon.c`, `g_missile.c`, `bg_pmove.c` (`PM_Weapon`) and `bg_misc.c`.
Reskinning needs none of it; new weapon types are a separate design task.

Acceptance: `meminfo` with four distinct characters and all weapons on the
target map stays inside the 32 MB hunk; animations play without foot slide
in the third-person camera; bots use the new characters.

---

## 4. New, simplified UI

### What is there now

* The menus are `q3_ui` (43 files, about 25,000 lines) compiled **into the
  cgame QVM** (`game/Makefile:1200` onward). Most of it is unusable or
  pointless on this build: server browser, network, mods, demos,
  cinematics, keyboard controls, config load/save, video settings.
* Menu navigation already accepts all four pads (`ui_qmenu.c:469-478,
  822`), and `togglemenu` is bound to START for every seat.
* The HUD is `CG_Draw2D` / `CG_DrawStatusBar` (`cg_draw.c:373`) with
  per-viewport placement (`CG_SetScreenPlacement`) and
  `cg_splitviewTextScale`.
* Rendering limits that shape the art: 640 x 480 virtual coordinates,
  480i output, each quadrant is 320 x 240 real pixels; textures power of
  two and 16 bit (`r_texturebits 16`: gradients band and alpha is coarse),
  so use flat colours, hard edges and thick outlines. UI shaders need
  `nopicmip` and `nomipmaps`.

### 4a. HUD (do right after item 1)

Replace `CG_DrawStatusBar` with a small per-seat HUD sized for a quadrant:
character icon, health (and armour) as one large number or bar, current
weapon icon with ammo, score. Add the hit flash from item 1. Remove the 3D
head and 3D ammo models from the HUD (`CG_DrawStatusBarHead`,
`cg_draw.c:273`); they cost a scene render per seat. Keep the scoreboard
but restyle it. All art goes in one or two 256 x 256 atlases declared in
`scripts/hud.shader`.

### 4b. Menus

Write a small new menu set on top of the existing widget framework
(`menuframework_s` in `ui_qmenu.c`, drawing helpers in `ui_atoms.c`), and
remove the unused menu files from the cgame object list in
`game/Makefile` (this also shrinks the QVM and the JIT's compile memory,
which is a real budget on the Wii).

Flow:

1. **Title**: press START.
2. **Rules**: mode (free for all, team), frag limit, time limit, bot count
   and skill. Maps to `g_gametype`, `fraglimit`, `timelimit`, `addbot`.
3. **Players**: four panels. A pad joins with START (sets its bit in
   `cl_localPlayers`), then picks a character with the stick (sets
   `model` / `2model` / `3model` / `4model` and `headmodel`). Character
   list comes from `models/players/*/icon_*` as `ui_playermodel.c` does
   now. Each panel only listens to its own pad's key range.
4. **Stage**: grid of level shots from the arena list (`UI_LoadArenas`).
5. **Start**: reuse the launch code at the end of `ui_startserver.c`
   (`ServerOptions_Start`).
6. **Pause** (`UIMENU_INGAME`, `ui_atoms.c:676`): resume, restart, quit to
   title. **Results** (`UIMENU_POSTGAME`): placings, then back to Players.

Notes for the implementer:

* Keep `UI_SetActiveMenu` and the `UIMENU_*` entry points
  (`ui_atoms.c:668`) so the engine and CGame side need no change.
* Fonts: the build uses runtime FreeType. If `meminfo` shows the glyph
  atlases hurting, pre-render one display font to `fontImage_*` files as
  `BUILD_WII.md` section 10 already suggests.
* Sounds: menu move, accept, back; small 22 kHz WAVs (`s_khz 22`).
* `game/ui/*.txt` and `code/ui` are the Team Arena script UI and are not
  built (`BUILD_MISSIONPACK=0`); ignore them.

Acceptance: from power-on to a four-player match using only GameCube pads,
no dead-end screens, each seat can pick a character independently, pause
and results work, and the cgame QVM is smaller than before.

---

## Risks and open decisions

| Item | Risk | Mitigation |
|---|---|---|
| Whole project | The Wii build has compiled but never been linked or booted (`README.md`) | Do the first boot on stock test content before any of this lands; otherwise new-feature bugs and port bugs are indistinguishable |
| 1 | Sprite crosshair misbehaves on the GX depth-range path | Test early in Dolphin; fallback is projecting the hit point to 2D and drawing with `CG_DrawPic` |
| 1, 3 | 16 player draws per frame blow the CPU budget | Triangle and frame budgets in item 3; measure with `com_speeds 1` |
| 2 | Open arenas defeat vis | Hard total triangle budget per map |
| 3 | Vertex-animated characters exceed hunk | Frame-rate reduction first, IQM (phase B) last |
| 4 | Per-pad character select needs input routed by seat inside one menu | Key ranges per pad already exist (`K_JOY_*`, `K_2JOY_*`, ...) |

Decisions wanted from the project owner before implementation:

1. Camera style: centred chase camera or over-the-shoulder.
2. Zoom in third person: removed, or temporary first person.
3. Whether first person stays available as an option (decides whether
   weapon hand models are needed at all).
4. Source of the art for items 2 to 4 (original, commissioned, or openly
   licensed packs), which sets the art style the HUD and menus follow.
