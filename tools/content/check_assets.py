#!/usr/bin/env python3
"""Check game content against the engine's loading rules and the Wii budgets.

  tools/content/check_assets.py [options] CONTENT [RUNTIME ...]

  CONTENT    the directory or pk3 being checked, normally content/. Only the
             assets in it (and in --build) are checked.
  RUNTIME    other directories or pk3s that will be present at run time, such
             as stock paks during development. They are only used to resolve
             references (a skin naming a stock texture, a map using a stock
             shader); a reference resolved there is reported, since that data
             does not ship with the game.

Options:
  --build DIR   compiled maps (.bsp/.aas) from tools/content/build.sh
                (default: build/content/out under the repository, if present)
  --no-build    check CONTENT alone (for a packaged pk3)
  --strict      treat warnings as errors

Errors are things the engine refuses or replaces at run time (a character
that falls back to the default model, a texture over 1024). Warnings are
budget overruns from FEATURE_PLAN.md and docs/CONTENT.md, and things that
work but cost memory. Exit status is 1 when there are errors.

Python 3.6 or later, no packages needed.
"""

import argparse
import os
import re
import struct
import sys
import zipfile

# ---- budgets (docs/CONTENT.md) ----
CHAR_TRIS = 1200             # triangles per character, three parts together
CHAR_HUNK = 1536 * 1024      # MD3 bytes per character (loaded as is into the hunk)
CHAR_FRAMES = 200            # frames per part; the plan aims at about 150
TEX_RECOMMENDED = 256        # per character part, per weapon, per HUD atlas
TEX_MAX = 1024               # the renderer's limit on the Wii
WEAPON_TRIS = 300
MAP_TRIS = 5000              # world triangles: the whole of an open arena is in view
MAP_LIGHTMAPS = 8
MAP_BYTES = 6 * 1024 * 1024  # about 6 MB of hunk for map content was the measured baseline
MAP_SPAWNS = 8

IMAGE_EXTS = (".tga", ".jpg", ".jpeg", ".png")
SURF_NODRAW = 0x80
NUM_REQUIRED_ANIMS = 25      # BOTH_DEATH1 .. LEGS_TURN; six team gestures may follow
NUM_ALL_ANIMS = 31
FIRST_LEGS_ANIM = 13         # LEGS_WALKCR
FIRST_TORSO_ONLY = 6         # TORSO_GESTURE
ANIM_NAMES = [
    "BOTH_DEATH1", "BOTH_DEAD1", "BOTH_DEATH2", "BOTH_DEAD2", "BOTH_DEATH3", "BOTH_DEAD3",
    "TORSO_GESTURE", "TORSO_ATTACK", "TORSO_ATTACK2", "TORSO_DROP", "TORSO_RAISE",
    "TORSO_STAND", "TORSO_STAND2",
    "LEGS_WALKCR", "LEGS_WALK", "LEGS_RUN", "LEGS_BACK", "LEGS_SWIM", "LEGS_JUMP", "LEGS_LAND",
    "LEGS_JUMPB", "LEGS_LANDB", "LEGS_IDLE", "LEGS_IDLECR", "LEGS_TURN",
    "TORSO_GETFLAG", "TORSO_GUARDBASE", "TORSO_PATROL", "TORSO_FOLLOWME",
    "TORSO_AFFIRMATIVE", "TORSO_NEGATIVE",
]
# shader image names the renderer makes itself
BUILTIN_IMAGES = ("$lightmap", "$whiteimage", "*white", "$deluxemap", "*default", "-")


# =====================================================================
# file system: directories and pk3s, case-insensitive like the engine's
# =====================================================================

class Source:
    def __init__(self, path):
        self.path = path
        self.files = {}          # lower-case game path -> real name
        if os.path.isdir(path):
            self.zip = None
            for root, _dirs, names in os.walk(path):
                for n in names:
                    full = os.path.join(root, n)
                    rel = os.path.relpath(full, path).replace(os.sep, "/")
                    self.files[rel.lower()] = full
        elif zipfile.is_zipfile(path):
            self.zip = zipfile.ZipFile(path)
            for info in self.zip.infolist():
                if not info.is_dir():
                    self.files[info.filename.lower()] = info.filename
        else:
            raise SystemExit("not a directory or pk3: %s" % path)

    def read(self, key):
        real = self.files[key]
        if self.zip:
            return self.zip.read(real)
        with open(real, "rb") as f:
            return f.read()

    def size(self, key):
        real = self.files[key]
        if self.zip:
            return self.zip.getinfo(real).file_size
        return os.path.getsize(real)


class FS:
    """Own sources are checked; runtime sources only resolve references."""

    def __init__(self, own, runtime):
        self.own = own
        self.runtime = runtime

    def find(self, path):
        key = path.lower().replace("\\", "/")
        for s in self.own:
            if key in s.files:
                return s, key, True
        for s in self.runtime:
            if key in s.files:
                return s, key, False
        return None, key, False

    def exists(self, path):
        return self.find(path)[0] is not None

    def read(self, path):
        s, key, _ = self.find(path)
        return s.read(key) if s else None

    def size(self, path):
        s, key, _ = self.find(path)
        return s.size(key) if s else 0

    def own_files(self, prefix="", suffix=""):
        out = set()
        for s in self.own:
            for k in s.files:
                if k.startswith(prefix) and k.endswith(suffix):
                    out.add(k)
        return sorted(out)

    def find_image(self, name):
        """The renderer tries the named extension, then the others."""
        base = strip_ext(name)
        for ext in IMAGE_EXTS:
            s, key, own = self.find(base + ext)
            if s:
                return key, own
        return None, False


def strip_ext(name):
    root, ext = os.path.splitext(name)
    return root if ext.lower() in IMAGE_EXTS + (".pcx", ".bmp") else name


# =====================================================================
# report
# =====================================================================

class Report:
    def __init__(self):
        self.errors = 0
        self.warnings = 0
        self.section = None
        self.printed = None
        self.runtime_refs = set()

    def begin(self, title):
        self.flush()
        self.section = title

    def flush(self):
        """One line for the references this section resolved from runtime data."""
        if self.runtime_refs:
            refs = sorted(self.runtime_refs)
            more = ", ..." if len(refs) > 3 else ""
            self._out("", "%d image(s) come from runtime data, not this content: %s%s" % (
                len(refs), ", ".join(refs[:3]), more))
        self.runtime_refs = set()

    def runtime(self, path):
        self.runtime_refs.add(path)

    def _out(self, tag, msg):
        if self.printed != self.section:
            print("\n" + self.section)
            self.printed = self.section
        print("  %-5s %s" % (tag, msg))

    def error(self, msg):
        self.errors += 1
        self._out("ERROR", msg)

    def warn(self, msg):
        self.warnings += 1
        self._out("warn", msg)

    def info(self, msg):
        self._out("", msg)


# =====================================================================
# parsers
# =====================================================================

def image_size(data):
    """(width, height) of a TGA, PNG or JPEG, or None."""
    if data[:8] == b"\x89PNG\r\n\x1a\n" and len(data) >= 24:
        return struct.unpack(">II", data[16:24])
    if data[:2] == b"\xff\xd8":
        i = 2
        while i + 9 < len(data):
            if data[i] != 0xFF:
                i += 1
                continue
            marker = data[i + 1]
            if marker in (0xD8, 0x01) or 0xD0 <= marker <= 0xD7:
                i += 2
                continue
            seglen = struct.unpack(">H", data[i + 2:i + 4])[0]
            if 0xC0 <= marker <= 0xCF and marker not in (0xC4, 0xC8, 0xCC):
                h, w = struct.unpack(">HH", data[i + 5:i + 9])
                return w, h
            i += 2 + seglen
        return None
    if len(data) >= 18 and data[2] in (1, 2, 3, 9, 10, 11):
        return struct.unpack("<HH", data[12:16])
    return None


def pow2(n):
    return n > 0 and (n & (n - 1)) == 0


def parse_md3(data):
    if len(data) < 108 or data[:4] != b"IDP3":
        return None
    (version,) = struct.unpack("<i", data[4:8])
    flags, frames, tags, surfs, skins, ofs_frames, ofs_tags, ofs_surfs, ofs_end = \
        struct.unpack("<9i", data[72:108])
    m = {"version": version, "frames": frames, "tags": [], "surfaces": [], "bytes": len(data)}
    for t in range(tags):          # tag names repeat each frame; frame 0 is enough
        o = ofs_tags + t * 112
        m["tags"].append(data[o:o + 64].split(b"\0")[0].decode("latin-1").lower())
    o = ofs_surfs
    for _ in range(surfs):
        if data[o:o + 4] != b"IDP3":
            return None
        name = data[o + 4:o + 68].split(b"\0")[0].decode("latin-1")
        sflags, sframes, shaders, verts, tris, ofs_tri, ofs_sh, ofs_st, ofs_xyz, send = \
            struct.unpack("<10i", data[o + 68:o + 108])
        shader_names = []
        for s in range(shaders):
            so = o + ofs_sh + s * 68
            shader_names.append(data[so:so + 64].split(b"\0")[0].decode("latin-1"))
        m["surfaces"].append({"name": name, "verts": verts, "tris": tris, "shaders": shader_names})
        o += send
    return m


def tokenize(text):
    """Quake-style tokens with line numbers; // and /* */ comments skipped."""
    tokens = []
    i, line, n = 0, 1, len(text)
    while i < n:
        c = text[i]
        if c == "\n":
            line += 1
            i += 1
        elif c.isspace():
            i += 1
        elif text.startswith("//", i):
            while i < n and text[i] != "\n":
                i += 1
        elif text.startswith("/*", i):
            end = text.find("*/", i + 2)
            end = n if end < 0 else end + 2
            line += text.count("\n", i, end)
            i = end
        elif c == '"':
            end = text.find('"', i + 1)
            end = n if end < 0 else end
            tokens.append((text[i + 1:end], line))
            i = end + 1
        elif c in "{}":
            tokens.append((c, line))
            i += 1
        else:
            j = i
            while j < n and not text[j].isspace() and text[j] not in '{}"':
                j += 1
            tokens.append((text[i:j], line))
            i = j
    return tokens


def parse_shaders(text):
    """name -> {"images": [...], "flags": set()} for one shader script."""
    shaders = {}
    toks = tokenize(text)
    i = 0
    while i < len(toks):
        name = toks[i][0]
        if i + 1 >= len(toks) or toks[i + 1][0] != "{":
            i += 1
            continue
        i += 2
        depth = 1
        sh = {"images": [], "flags": set()}
        while i < len(toks) and depth:
            tok, line = toks[i]
            low = tok.lower()
            if tok == "{":
                depth += 1
            elif tok == "}":
                depth -= 1
            elif low in ("map", "clampmap", "videomap") and i + 1 < len(toks):
                if low != "videomap":
                    sh["images"].append(toks[i + 1][0])
                i += 1
            elif low == "animmap" and i + 2 < len(toks):
                i += 2           # skip the frequency
                while i < len(toks) and toks[i][1] == line and toks[i][0] not in "{}":
                    sh["images"].append(toks[i][0])
                    i += 1
                continue
            elif low == "skyparms" and i + 1 < len(toks):
                far = toks[i + 1][0]
                if far != "-":
                    for side in ("rt", "bk", "lf", "ft", "up", "dn"):
                        sh["images"].append("%s_%s" % (far, side))
                i += 1
            elif depth == 1:
                sh["flags"].add(low)
            i += 1
        shaders[name.lower()] = sh
    return shaders


def parse_infos(text):
    """{ key value ... } blocks (arena files, bots.txt, map entities)."""
    out, cur = [], None
    toks = [t for t, _ in tokenize(text)]
    i = 0
    while i < len(toks):
        t = toks[i]
        if t == "{":
            cur = {}
        elif t == "}":
            if cur is not None:
                out.append(cur)
            cur = None
        elif cur is not None and i + 1 < len(toks):
            cur[t.lower()] = toks[i + 1]
            i += 1
        i += 1
    return out


def parse_skin(text):
    """(surface, image) pairs; tag_ lines have no image."""
    out = []
    for line in text.splitlines():
        line = line.strip()
        if "," not in line:
            continue
        surf, img = line.split(",", 1)
        img = img.strip().strip('"')
        if img:
            out.append((surf.strip().lower(), img))
    return out


def parse_bsp(data):
    if len(data) < 8 + 17 * 8:
        return None
    ident, version = data[:4], struct.unpack("<i", data[4:8])[0]
    lumps = [struct.unpack("<ii", data[8 + i * 8:16 + i * 8]) for i in range(17)]

    def lump(i):
        o, l = lumps[i]
        return data[o:o + l]

    b = {"ident": ident, "version": version, "bytes": len(data)}
    b["entities"] = lump(0).split(b"\0")[0].decode("latin-1")
    sh = lump(1)
    b["shaders"] = [(sh[i:i + 64].split(b"\0")[0].decode("latin-1"), struct.unpack("<i", sh[i + 64:i + 68])[0])
                    for i in range(0, len(sh) - 71, 72)]
    surfs = lump(13)
    b["surfaces"] = len(surfs) // 104
    patches = 0
    used = set()          # shaders on drawn surfaces; brush-only ones never load
    for i in range(0, len(surfs) - 103, 104):
        shader, _fog, stype = struct.unpack("<iii", surfs[i:i + 12])
        used.add(shader)
        if stype == 2:
            patches += 1
    b["patches"] = patches
    b["used_shaders"] = [b["shaders"][i] for i in sorted(used) if 0 <= i < len(b["shaders"])]
    b["triangles"] = lumps[11][1] // 4 // 3
    b["lightmaps"] = lumps[14][1] // (128 * 128 * 3)
    b["lightmap_bytes"] = lumps[14][1]
    b["vis_bytes"] = lumps[16][1]
    return b


# =====================================================================
# checks
# =====================================================================

def check_texture(fs, rep, path, what, recommended=TEX_RECOMMENDED):
    """A referenced image: present, power of two, within size."""
    key, own = fs.find_image(path)
    if not key:
        rep.error("%s: missing image %s (draws as the default checkerboard)" % (what, path))
        return
    if not own:
        rep.runtime(key)
        return
    size = image_size(fs.read(key))
    if not size:
        rep.warn("%s: cannot read the size of %s" % (what, key))
        return
    w, h = size
    if w > TEX_MAX or h > TEX_MAX:
        rep.error("%s: %s is %dx%d, over the %d limit" % (what, key, w, h, TEX_MAX))
    elif not pow2(w) or not pow2(h):
        rep.warn("%s: %s is %dx%d, not a power of two (resampled at load, blurrier and slower)" % (what, key, w, h))
    elif recommended and max(w, h) > recommended:
        rep.warn("%s: %s is %dx%d, over the %d budget" % (what, key, w, h, recommended))


def check_shader_ref(fs, shaders, rep, name, what):
    """A shader name: declared in a script, or an image of that name."""
    sh = shaders.get(strip_ext(name).lower())
    if sh:
        for img in sh["images"]:
            if img.lower() not in BUILTIN_IMAGES and not img.startswith("$"):
                check_texture(fs, rep, img, what + " (" + name + ")", recommended=0)
        return
    check_texture(fs, rep, name, what, recommended=0)


def load_all_shaders(fs):
    shaders = {}
    for src in fs.runtime[::-1] + fs.own[::-1]:     # own content wins
        for k in sorted(src.files):
            if k.startswith("scripts/") and k.endswith(".shader"):
                shaders.update(parse_shaders(src.read(k).decode("latin-1")))
    return shaders


def check_characters(fs, rep):
    dirs = sorted({k.split("/")[2] for k in fs.own_files("models/players/") if k.count("/") >= 3})
    for name in dirs:
        base = "models/players/%s/" % name
        rep.begin("character %s" % name)
        parts = {}
        for part in ("lower", "upper", "head"):
            data = fs.read(base + part + ".md3")
            if data is None:
                rep.error("missing %s.md3" % part)
                continue
            m = parse_md3(data)
            if not m:
                rep.error("%s.md3 is not an MD3 file" % part)
                continue
            parts[part] = m
        if len(parts) < 3:
            continue

        need_tags = {"lower": ["tag_torso"], "upper": ["tag_head", "tag_weapon"], "head": []}
        for part, tags in need_tags.items():
            for t in tags:
                if t not in parts[part]["tags"]:
                    rep.error("%s.md3 has no %s" % (part, t))

        tris = sum(s["tris"] for m in parts.values() for s in m["surfaces"])
        md3_bytes = sum(m["bytes"] for m in parts.values())
        frames = {p: m["frames"] for p, m in parts.items()}
        rep.info("%d triangles, %d KB of MD3, frames lower %d upper %d head %d" % (
            tris, md3_bytes // 1024, frames["lower"], frames["upper"], frames["head"]))
        if tris > CHAR_TRIS:
            rep.warn("%d triangles, budget %d" % (tris, CHAR_TRIS))
        if md3_bytes > CHAR_HUNK:
            rep.warn("%d KB of MD3 (hunk), budget %d KB" % (md3_bytes // 1024, CHAR_HUNK // 1024))
        for p in ("lower", "upper"):
            if frames[p] > CHAR_FRAMES:
                rep.warn("%s.md3 has %d frames; sample animations at 10-15 fps (about 150 frames)" % (p, frames[p]))

        check_animation_cfg(fs, rep, base, frames)

        # skins and icons; team games use the red and blue ones, and a
        # character missing them falls back to the default model there
        for skin in ("default", "red", "blue"):
            missing = [p for p in ("lower", "upper", "head") if not fs.exists("%s%s_%s.skin" % (base, p, skin))]
            if missing:
                msg = "no %s skin for %s" % (skin, ", ".join(missing))
                if skin == "default":
                    rep.error(msg)
                else:
                    rep.warn(msg + " (team games fall back to the default model)")
                continue
            for p in ("lower", "upper", "head"):
                text = fs.read("%s%s_%s.skin" % (base, p, skin)).decode("latin-1")
                surfs = {s["name"].lower() for s in parts[p]["surfaces"]}
                for surf, img in parse_skin(text):
                    if surf not in surfs and not surf.startswith("tag_"):
                        rep.warn("%s_%s.skin names surface %s, which %s.md3 does not have" % (p, skin, surf, p))
                    check_texture(fs, rep, img, "%s_%s.skin" % (p, skin))
        for icon in ("default", "red", "blue"):
            key, _ = fs.find_image(base + "icon_" + icon)
            if not key:
                if icon == "default":
                    rep.error("no icon_default image (the Players screen lists characters by it)")
                else:
                    rep.warn("no icon_%s image (the HUD portrait is blank in team games)" % icon)
            else:
                check_texture(fs, rep, key, "icon_" + icon, recommended=128)


def check_animation_cfg(fs, rep, base, frames):
    data = fs.read(base + "animation.cfg")
    if data is None:
        rep.error("missing animation.cfg")
        return
    toks = [t for t, _ in tokenize(data.decode("latin-1"))]
    i = 0
    while i < len(toks) and not toks[i][:1].isdigit():
        word = toks[i].lower()
        i += {"footsteps": 2, "sex": 2, "headoffset": 4}.get(word, 1)
        if word not in ("footsteps", "sex", "headoffset", "fixedlegs", "fixedtorso"):
            rep.warn("animation.cfg: unknown token %s" % toks[i - 1])
    anims = []
    while i + 3 < len(toks) and len(anims) < NUM_ALL_ANIMS:
        try:
            first, num, loop = int(toks[i]), int(toks[i + 1]), int(toks[i + 2])
            fps = float(toks[i + 3])
        except ValueError:
            break
        anims.append((first, abs(num), loop, fps))
        i += 4
    if len(anims) < NUM_REQUIRED_ANIMS:
        rep.error("animation.cfg has %d animations; the engine needs %d (BOTH_DEATH1 to LEGS_TURN)" % (
            len(anims), NUM_REQUIRED_ANIMS))
        return
    skip = anims[FIRST_LEGS_ANIM][0] - anims[FIRST_TORSO_ONLY][0]
    for n, (first, num, loop, fps) in enumerate(anims):
        last = first + max(num, 1) - 1
        if FIRST_LEGS_ANIM <= n < NUM_REQUIRED_ANIMS:
            models = [("lower", last - skip)]
        elif n < FIRST_TORSO_ONLY:
            models = [("lower", last), ("upper", last)]
        else:
            models = [("upper", last)]
        for part, f in models:
            if f >= frames[part]:
                rep.error("animation.cfg %s ends at frame %d; %s.md3 has %d frames" % (
                    ANIM_NAMES[n], f, part, frames[part]))
        if loop > num:
            rep.warn("animation.cfg %s loops %d frames of %d" % (ANIM_NAMES[n], loop, num))


def check_weapons(fs, rep):
    for k in fs.own_files("models/weapons2/", ".md3"):
        stem = os.path.basename(k)[:-4]
        if "_flash" in stem or stem.endswith(("_hand", "_barrel")):
            continue
        rep.begin("weapon %s" % k)
        m = parse_md3(fs.read(k))
        if not m:
            rep.error("not an MD3 file")
            continue
        tris = sum(s["tris"] for s in m["surfaces"])
        rep.info("%d triangles, %d frames, tags %s" % (tris, m["frames"], ", ".join(m["tags"]) or "none"))
        if "tag_flash" not in m["tags"]:
            rep.warn("no tag_flash (the muzzle flash is drawn at the model origin)")
        if tris > WEAPON_TRIS:
            rep.warn("%d triangles, budget %d" % (tris, WEAPON_TRIS))
        flash = k[:-4] + "_flash.md3"
        if not fs.exists(flash):
            rep.info("no %s (no muzzle flash model)" % os.path.basename(flash))


def check_maps(fs, rep, shaders, arenas, bots):
    arena_maps = {a.get("map", "").lower(): a for a in arenas}
    for k in fs.own_files("maps/", ".bsp"):
        name = os.path.basename(k)[:-4]
        rep.begin("map %s" % name)
        b = parse_bsp(fs.read(k))
        if not b or b["ident"] != b"IBSP" or b["version"] != 46:
            rep.error("not a Quake III BSP (IBSP version 46); only that format loads")
            continue
        rep.info("%d world triangles, %d surfaces (%d patches), %d lightmaps, %d shaders, %d KB" % (
            b["triangles"], b["surfaces"], b["patches"], b["lightmaps"], len(b["used_shaders"]), b["bytes"] // 1024))
        if b["triangles"] > MAP_TRIS:
            rep.warn("%d world triangles; an open arena is drawn whole in every view, budget %d" % (
                b["triangles"], MAP_TRIS))
        if b["lightmaps"] > MAP_LIGHTMAPS:
            rep.warn("%d lightmaps; raise -samplesize or cut lit area (budget %d)" % (b["lightmaps"], MAP_LIGHTMAPS))
        if b["bytes"] > MAP_BYTES:
            rep.warn("BSP is %d KB, over the %d KB measured hunk headroom" % (b["bytes"] // 1024, MAP_BYTES // 1024))
        if not b["vis_bytes"]:
            rep.warn("no vis data (compile with -vis)")

        ents = parse_infos(b["entities"])
        classes = [e.get("classname", "") for e in ents]
        spawns = classes.count("info_player_deathmatch")
        if spawns < MAP_SPAWNS:
            rep.warn("%d info_player_deathmatch, want at least %d for four players and bots" % (spawns, MAP_SPAWNS))
        if "trigger_hurt" not in classes:
            rep.warn("no trigger_hurt (kill floor under the platforms)")
        weapons = [c for c in classes if c.startswith("weapon_")]
        if not weapons:
            rep.warn("no weapon placements")

        for s, flags in b["used_shaders"]:
            if flags & SURF_NODRAW or s.lower() == "noshader" or s.lower().startswith("textures/common/"):
                continue
            check_shader_ref(fs, shaders, rep, s, "surface")

        if not fs.exists("maps/%s.aas" % name):
            rep.warn("no maps/%s.aas (bots cannot play; run bspc -bsp2aas)" % name)
        key, _ = fs.find_image("levelshots/" + name)
        if not key:
            rep.warn("no levelshots/%s image (the Stage screen shows a blank cell)" % name)
        else:
            check_texture(fs, rep, key, "levelshot", recommended=512)
        if name.lower() not in arena_maps:
            rep.error("no .arena entry (the Stage screen will not list it)")


def check_arenas(fs, rep, bots):
    arenas = []
    files = fs.own_files("scripts/", ".arena") + [k for k in fs.own_files("scripts/arenas.txt")]
    for k in files:
        rep.begin("arena file %s" % k)
        infos = parse_infos(fs.read(k).decode("latin-1"))
        if not infos:
            rep.error("no { map ... } block")
        for a in infos:
            m = a.get("map")
            if not m:
                rep.error("an entry has no map key")
                continue
            if not fs.exists("maps/%s.bsp" % m):
                rep.warn("map %s: no maps/%s.bsp in this content (built yet?)" % (m, m))
            types = a.get("type", "")
            if "ffa" not in types and "team" not in types:
                rep.warn("map %s: type \"%s\" lists neither ffa nor team (shown as ffa only)" % (m, types))
            if not a.get("longname"):
                rep.info("map %s: no longname (the Stage screen shows the file name)" % m)
            for bot in a.get("bots", "").split():
                if bots is not None and bot.lower() not in bots:
                    rep.warn("map %s: bot %s is not in scripts/bots.txt" % (m, bot))
            arenas.append(a)
    return arenas


def load_bots(fs):
    data = fs.read("scripts/bots.txt")
    if data is None:
        return None
    return {b.get("name", "").lower(): b for b in parse_infos(data.decode("latin-1"))}


def check_bots(fs, rep, bots):
    if not fs.find("scripts/bots.txt")[2]:
        return
    rep.begin("scripts/bots.txt")
    for name, b in sorted(bots.items()):
        model = b.get("model", "").split("/")[0]
        if model and not fs.exists("models/players/%s/lower.md3" % model):
            rep.error("bot %s uses model %s, which does not exist" % (name, model))
        if b.get("aifile") and not fs.exists(b["aifile"]):
            rep.warn("bot %s: aifile %s not found" % (name, b["aifile"]))


def check_roster(fs, rep):
    data = fs.read("scripts/characters.txt")
    if data is None:
        return
    rep.begin("scripts/characters.txt")
    names = [t for t, _ in tokenize(data.decode("latin-1"))]
    if not names:
        rep.warn("empty; the Players screen falls back to every character on disk")
    for n in names:
        if not fs.exists("models/players/%s/lower.md3" % n):
            rep.error("character %s does not exist (skipped by the menus)" % n)


def check_ui_art(fs, rep, shaders):
    rep.begin("menu and HUD art")
    key, own = fs.find_image("menu/title")
    if key and own:
        size = image_size(fs.read(key))
        if size and size != (512, 256):
            rep.warn("%s is %dx%d; the title screen draws it as 512x256" % ((key,) + size))
        check_texture(fs, rep, key, "menu/title", recommended=512)
    key, own = fs.find_image("menu/background")
    if key and own:
        check_texture(fs, rep, key, "menu/background", recommended=512)

    # a bare hud/atlas image needs no shader: 2D images load without mipmaps
    # or picmip. A shader of that name must ask for both itself.
    atlas = shaders.get("hud/atlas")
    key, own = fs.find_image("hud/atlas")
    images = []
    if atlas:
        for flag in ("nopicmip", "nomipmaps"):
            if flag not in atlas["flags"]:
                rep.warn("hud/atlas shader lacks %s (r_picmip 1 would halve it)" % flag)
        images = [i for i in atlas["images"] if i.lower() not in BUILTIN_IMAGES]
    elif key and own:
        images = [key]
    for img in images:
        ikey, _ = fs.find_image(img)
        if not ikey:
            rep.error("hud/atlas shader names missing image %s (the HUD would draw the checkerboard)" % img)
            continue
        size = image_size(fs.read(ikey))
        if size and size != (256, 256):
            rep.error("%s is %dx%d; the HUD regions are laid out on 256x256" % ((ikey,) + size))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("content")
    ap.add_argument("runtime", nargs="*")
    ap.add_argument("--build")
    ap.add_argument("--no-build", action="store_true")
    ap.add_argument("--strict", action="store_true")
    args = ap.parse_args()

    repo = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    build = args.build or os.path.join(repo, "build", "content", "out")
    own = [Source(args.content)]
    if not args.no_build and os.path.isdir(build):
        own.append(Source(build))
    fs = FS(own, [Source(p) for p in args.runtime])
    rep = Report()

    shaders = load_all_shaders(fs)
    bots = load_bots(fs)
    check_characters(fs, rep)
    check_weapons(fs, rep)
    arenas = check_arenas(fs, rep, bots)
    check_maps(fs, rep, shaders, arenas, bots)
    if bots is not None:
        check_bots(fs, rep, bots)
    check_roster(fs, rep)
    check_ui_art(fs, rep, shaders)

    rep.flush()
    print("\n%d error(s), %d warning(s)" % (rep.errors, rep.warnings))
    if rep.errors or (args.strict and rep.warnings):
        sys.exit(1)


if __name__ == "__main__":
    main()
