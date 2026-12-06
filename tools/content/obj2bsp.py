#!/usr/bin/env python3
"""Turn a textured OBJ model into a playable map: a floating stage.

    tools/content/obj2bsp.py mapsrc/<name> [--out content]

mapsrc/<name>/map.json says which OBJ to use and how (see docs/CONTENT.md,
"Maps from a 3D model"). The tool writes, under content/:

    maps/<name>.bsp                the map
    textures/<name>/<texture>.png  the model's textures, power-of-two sized
    scripts/<name>.arena           the Stage screen entry

The map is the model, scaled and stood on its base, floating over a kill
floor, inside a gradient backdrop. No q3map2 is involved:

* The model's triangles are stored as Spearmint terrain surfaces
  (MST_TERRAIN, surface type 6 in this engine's Quake III BSP loader). The
  renderer draws them like any triangle soup and the collision code builds
  patch-style facets from them (CM_GenerateTriangleSoupCollide), so what
  players see is exactly what they stand on. Facets collide from the front
  only, so the model must face outward (the tool checks).
* Lighting is baked into the vertex colours (sun, sky and ambient terms);
  the renderer multiplies them by 4 on load (r_mapOverBrightBits 2 with no
  hardware gamma), so they are stored at a quarter.
* Spawn points and items are placed automatically on the largest flat
  walkable area, away from its edges.

There is no .aas, so bots cannot move on these maps.

Needs Python 3 with numpy and Pillow.
"""
import argparse
import json
import math
import os
import struct
import sys

import numpy as np
from PIL import Image

MST_TRIANGLE_SOUP = 3
MST_TERRAIN = 6                 # Spearmint: a triangle soup that is solid

CONTENTS_SOLID = 0x1
CONTENTS_TRIGGER = 0x40000000
SURF_NOIMPACT = 0x10
SURF_NOMARKS = 0x20
SURF_NODRAW = 0x80
SURF_NODLIGHT = 0x20000

LIGHTMAP_BY_VERTEX = -3

# CM_GenerateTriangleSoupCollide allows 1024 facets and 2048 planes per
# surface; a triangle adds up to about 13 planes (its own, 3 borders, axial
# and edge bevels), so keep chunks well under 2048 / 13.
CHUNK_TRIS = 96
LEAF_SURFACES = 8               # BSP leaves hold at most this many surfaces
OVERBRIGHT = 4.0                # vertex colours are multiplied by this on load


def fail(msg):
    sys.exit("obj2bsp: " + msg)


# ---------------------------------------------------------------- OBJ ----

def load_mtl(path):
    mats = {}
    cur = None
    for line in open(path, encoding="utf-8", errors="replace"):
        p = line.split()
        if not p:
            continue
        if p[0] == "newmtl":
            cur = mats.setdefault(" ".join(p[1:]), {"Kd": (1.0, 1.0, 1.0), "map": None})
        elif cur is not None and p[0] == "Kd":
            cur["Kd"] = tuple(float(x) for x in p[1:4])
        elif cur is not None and p[0] == "map_Kd":
            cur["map"] = os.path.basename(" ".join(p[1:]).replace("\\", "/"))
    return mats


def load_obj(path):
    V, VT, VN = [], [], []
    tris = []           # (material, [(v, vt, vn) x 3])
    mtllib = None
    mat = None
    for line in open(path, encoding="utf-8", errors="replace"):
        p = line.split()
        if not p:
            continue
        k = p[0]
        if k == "v":
            V.append([float(x) for x in p[1:4]])
        elif k == "vt":
            VT.append([float(x) for x in p[1:3]])
        elif k == "vn":
            VN.append([float(x) for x in p[1:4]])
        elif k == "usemtl":
            mat = " ".join(p[1:])
        elif k == "mtllib":
            mtllib = " ".join(p[1:])
        elif k == "f":
            corners = []
            for c in p[1:]:
                idx = (c.split("/") + ["", ""])[:3]
                def ref(s, n):
                    if not s:
                        return -1
                    i = int(s)
                    return i - 1 if i > 0 else n + i
                corners.append((ref(idx[0], len(V)), ref(idx[1], len(VT)), ref(idx[2], len(VN))))
            for i in range(1, len(corners) - 1):
                tris.append((mat, [corners[0], corners[i], corners[i + 1]]))
    return np.array(V, float), np.array(VT, float).reshape(-1, 2), np.array(VN, float).reshape(-1, 3), tris, mtllib


# ------------------------------------------------------------ helpers ----

def pow2_floor(n, cap):
    p = 1
    while p * 2 <= min(n, cap):
        p *= 2
    return p


def convert_texture(src, dst, cap):
    im = Image.open(src)
    has_alpha = im.mode in ("RGBA", "LA") or (im.mode == "P" and "transparency" in im.info)
    im = im.convert("RGBA" if has_alpha else "RGB")
    if has_alpha and im.getchannel("A").getextrema()[0] == 255:
        im = im.convert("RGB")
    w, h = pow2_floor(im.width, cap), pow2_floor(im.height, cap)
    if (w, h) != im.size:
        im = im.resize((w, h), Image.LANCZOS)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    im.save(dst, optimize=True)
    return im.size


def ray_down(tri_xy, tri_z, tri_n, x, y):
    """Highest surface under (x, y): (z, normal) or None. tri_xy: (n,3,2)."""
    a, b, c = tri_xy[:, 0], tri_xy[:, 1], tri_xy[:, 2]
    v0, v1 = b - a, c - a
    v2 = np.array([x, y]) - a
    den = v0[:, 0] * v1[:, 1] - v1[:, 0] * v0[:, 1]
    ok = np.abs(den) > 1e-9
    den = np.where(ok, den, 1.0)
    s = (v2[:, 0] * v1[:, 1] - v1[:, 0] * v2[:, 1]) / den
    t = (v0[:, 0] * v2[:, 1] - v2[:, 0] * v0[:, 1]) / den
    hit = ok & (s >= -1e-6) & (t >= -1e-6) & (s + t <= 1 + 1e-6)
    if not hit.any():
        return None
    z = tri_z[:, 0] + s * (tri_z[:, 1] - tri_z[:, 0]) + t * (tri_z[:, 2] - tri_z[:, 0])
    z = np.where(hit, z, -1e30)
    i = int(np.argmax(z))
    return float(z[i]), tri_n[i]


# --------------------------------------------------------------- main ----

def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("src", help="mapsrc/<name> directory with map.json")
    ap.add_argument("--out", default=None, help="content directory (default: <repo>/content)")
    args = ap.parse_args()

    src = os.path.abspath(args.src)
    repo = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    out = os.path.abspath(args.out or os.path.join(repo, "content"))
    cfg = json.load(open(os.path.join(src, "map.json")))
    name = cfg.get("name", os.path.basename(src)).lower()
    texdir = "textures/%s" % name

    V, VT, VN, tris, mtllib = load_obj(os.path.join(src, cfg["obj"]))
    mats = load_mtl(os.path.join(src, cfg.get("mtl", mtllib or ""))) if (cfg.get("mtl") or mtllib) else {}
    print("%s: %d vertices, %d triangles, %d materials" % (cfg["obj"], len(V), len(tris), len(mats)))

    # ---- placement: model up axis -> +Z, scale, centre on X/Y, base on z = 0 ----
    up = cfg.get("up", "y").lower()
    if up == "y":
        R = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], float)     # (x, y, z) -> (x, -z, y)
    elif up == "z":
        R = np.eye(3)
    else:
        fail("up must be y or z")
    yaw = math.radians(cfg.get("yaw", 0))
    Ryaw = np.array([[math.cos(yaw), -math.sin(yaw), 0], [math.sin(yaw), math.cos(yaw), 0], [0, 0, 1]])
    R = Ryaw @ R
    scale = float(cfg["scale"])
    P = (V @ R.T) * scale
    lo, hi = P.min(0), P.max(0)
    offset = np.array([-(lo[0] + hi[0]) / 2, -(lo[1] + hi[1]) / 2, -lo[2]])
    P += offset
    N = VN @ R.T if len(VN) else VN
    lo, hi = P.min(0), P.max(0)
    print("stage size %.0f x %.0f x %.0f units (scale %g)" % (hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2], scale))

    # ---- triangles: positions, normals, uvs; OBJ is counter-clockwise from the
    # front, Quake III surfaces are clockwise, so corners 1 and 2 swap ----
    fallback_uv = cfg.get("uv_fallback", {})
    T = []          # dicts per triangle
    dropped = 0
    for mat, cs in tris:
        cs = [cs[0], cs[2], cs[1]]
        p = P[[c[0] for c in cs]]
        fn = np.cross(p[2] - p[0], p[1] - p[0])          # front normal of a clockwise triangle
        area = np.linalg.norm(fn) / 2
        if area < 1e-3:
            dropped += 1
            continue
        fn /= 2 * area
        uv = []
        for c in cs:
            if c[1] >= 0 and np.all(np.isfinite(VT[c[1]])) and np.all(np.abs(VT[c[1]]) < 1e4):
                u, v = VT[c[1]]
            else:
                u, v = fallback_uv.get(mat, [0.5, 0.5])
            uv.append((u, 1.0 - v))
        nrm = []
        for c in cs:
            n = N[c[2]] if c[2] >= 0 else fn
            ln = np.linalg.norm(n)
            nrm.append(n / ln if ln > 1e-9 else fn)
        T.append({"mat": mat, "p": p, "uv": uv, "n": nrm, "fn": fn, "area": area, "key": cs})
    if dropped:
        print("dropped %d degenerate triangles" % dropped)

    # facets collide from the front only: the model has to face outward
    vol = sum(np.dot(t["p"][0], np.cross(t["p"][2], t["p"][1])) for t in T) / 6
    if vol <= 0:
        fail("the model faces inward (negative volume); flip its normals in the modelling tool")

    # ---- shaders and textures ----
    shaders = []                     # (name, surfaceFlags, contentFlags)
    shader_of = {}
    os.makedirs(os.path.join(out, texdir), exist_ok=True)
    tex_cap = int(cfg.get("max_texture", 512))
    tex_names = cfg.get("textures", {})
    for mat in sorted({t["mat"] for t in T}, key=lambda m: (m is None, m or "")):
        m = mats.get(mat, {"Kd": (1, 1, 1), "map": None})
        file = tex_names.get(mat, m["map"])
        if file:
            base = os.path.splitext(os.path.basename(file))[0].lower()
            path = os.path.join(src, file)
            if not os.path.exists(path):
                fail("material %s: texture %s not found in %s" % (mat, file, src))
            size = convert_texture(path, os.path.join(out, texdir, base + ".png"), tex_cap)
            print("texture %s/%s.png %dx%d (material %s)" % (texdir, base, size[0], size[1], mat))
        else:
            base = "white"
            Image.new("RGB", (8, 8), (255, 255, 255)).save(os.path.join(out, texdir, "white.png"))
        sname = "%s/%s" % (texdir, base)
        if sname not in [s[0] for s in shaders]:
            shaders.append((sname, 0, CONTENTS_SOLID))
        shader_of[mat] = [s[0] for s in shaders].index(sname)
    backdrop_shader = len(shaders)
    Image.new("RGB", (8, 8), (255, 255, 255)).save(os.path.join(out, texdir, "backdrop.png"))
    shaders.append(("%s/backdrop" % texdir, SURF_NOIMPACT | SURF_NOMARKS | SURF_NODLIGHT, 0))
    trigger_shader = len(shaders)
    shaders.append(("textures/common/trigger", SURF_NODRAW, CONTENTS_TRIGGER))

    # ---- baked lighting ----
    light = cfg.get("light", {})
    sun = np.array(light.get("sun_dir", [-0.35, 0.45, 0.82]), float)
    sun /= np.linalg.norm(sun)
    sun_k = light.get("sun", 0.55)
    sky_k = light.get("sky", 0.15)
    amb_k = light.get("ambient", 0.5)

    def vcolor(n, kd):
        m = amb_k + sky_k * n[2] + sun_k * max(0.0, float(np.dot(n, sun)))
        c = [min(255, int(round(m * k * 255 / OVERBRIGHT))) for k in kd]
        return c + [255]

    # ---- surfaces: per material, spatial chunks of CHUNK_TRIS ----
    verts = []          # (xyz, st, normal, rgba)
    indexes = []
    surfaces = []       # dict: shader, type, firstVert, numVerts, firstIndex, numIndexes, mins, maxs

    def add_surface(shader, stype, tri_list):
        vmap = {}
        first_vert, first_index = len(verts), len(indexes)
        for corners in tri_list:
            for (xyz, st, n, rgba, key) in corners:
                if key not in vmap:
                    vmap[key] = len(verts) - first_vert
                    verts.append((xyz, st, n, rgba))
                indexes.append(vmap[key])
        pts = np.array([verts[i][0] for i in range(first_vert, len(verts))])
        surfaces.append({"shader": shader, "type": stype, "firstVert": first_vert,
                         "numVerts": len(verts) - first_vert, "firstIndex": first_index,
                         "numIndexes": len(indexes) - first_index,
                         "mins": pts.min(0), "maxs": pts.max(0)})

    def chunks(items, cen):
        if len(items) <= CHUNK_TRIS:
            return [items]
        c = cen[items]
        axis = int(np.argmax(c.max(0) - c.min(0)))
        order = np.argsort(c[:, axis], kind="stable")
        half = len(items) // 2
        return chunks(items[order[:half]], cen) + chunks(items[order[half:]], cen)

    by_mat = {}
    for i, t in enumerate(T):
        by_mat.setdefault(t["mat"], []).append(i)
    cen_all = np.array([t["p"].mean(0) for t in T])
    for mat, idx in sorted(by_mat.items(), key=lambda kv: shader_of[kv[0]]):
        kd = mats.get(mat, {"Kd": (1, 1, 1)})["Kd"]
        for ch in chunks(np.array(idx), cen_all):
            tl = []
            for i in ch:
                t = T[i]
                tl.append([(t["p"][k], t["uv"][k], t["n"][k], vcolor(t["n"][k], kd),
                            (t["key"][k][0], tuple(np.round(t["uv"][k], 5)), tuple(np.round(t["n"][k], 4))))
                           for k in range(3)])
            add_surface(shader_of[mat], MST_TERRAIN, tl)
    model_surfaces = len(surfaces)

    # ---- backdrop: a box around the stage, vertical gradient, facing in ----
    bd = cfg.get("backdrop", {})
    top_c = np.array(bd.get("top", [40, 30, 80]), float)
    hor_c = np.array(bd.get("horizon", [120, 100, 170]), float)
    bot_c = np.array(bd.get("bottom", [12, 10, 28]), float)
    half = float(bd.get("half_size", 4096))
    cz = hi[2]                                  # horizon at the stage top
    zlo, zhi = cz - half, cz + half
    levels = [zlo, cz - half * 0.35, cz - half * 0.08, cz, cz + half * 0.08, cz + half * 0.35, zhi]

    def grad(z):
        e = (z - cz) / half                     # -1 .. 1
        if e >= 0:
            c = hor_c + (top_c - hor_c) * min(1.0, e / 0.6)
        else:
            c = hor_c + (bot_c - hor_c) * min(1.0, -e / 0.5)
        return [int(round(min(255, x) / OVERBRIGHT)) for x in c] + [255]

    bd_tris = []
    corners2d = [(-half, -half), (half, -half), (half, half), (-half, half)]

    def bv(x, y, z, key):
        n = -np.array([x, y, z - cz]); n /= np.linalg.norm(n)
        return (np.array([x, y, z]), (0.5, 0.5), n, grad(z), key)

    for w in range(4):
        (x0, y0), (x1, y1) = corners2d[w], corners2d[(w + 1) % 4]
        for j in range(len(levels) - 1):
            za, zb = levels[j], levels[j + 1]
            a = bv(x0, y0, za, ("w", w, j, 0)); b = bv(x1, y1, za, ("w", w, j, 1))
            c = bv(x1, y1, zb, ("w", w, j + 1, 1)); d = bv(x0, y0, zb, ("w", w, j + 1, 0))
            # walls run counter-clockwise seen from above; seen from inside,
            # a, b, c is clockwise (Quake III front faces are clockwise)
            bd_tris += [[a, b, c], [a, c, d]]
    for z, key in ((zhi, "top"), (zlo, "bot")):
        q = [bv(x, y, z, (key, i)) for i, (x, y) in enumerate(corners2d)]
        if key == "top":
            bd_tris += [[q[0], q[1], q[2]], [q[0], q[2], q[3]]]
        else:
            bd_tris += [[q[0], q[2], q[1]], [q[0], q[3], q[2]]]
    add_surface(backdrop_shader, MST_TRIANGLE_SOUP, bd_tris)

    # ---- entities ----
    tri_p = np.array([t["p"] for t in T])
    tri_n = np.array([t["fn"] for t in T])
    walk = tri_n[:, 2] > 0.7
    tri_xy, tri_z = tri_p[:, :, :2], tri_p[:, :, 2]
    # the main floor: the height with the most walkable area
    areas = {}
    for t, w in zip(T, walk):
        if w:
            h = round(float(t["p"][:, 2].mean()) / 4) * 4
            areas[h] = areas.get(h, 0) + t["area"]
    floor_z = max(areas, key=areas.get)
    margin = float(cfg.get("edge_margin", 96))
    # height map of the stage seen from above, 16 units a cell; a spot is a
    # candidate when every cell within the margin is the main floor
    cell = 16.0
    xs = np.arange(lo[0] + cell / 2, hi[0], cell)
    ys = np.arange(lo[1] + cell / 2, hi[1], cell)
    flat = np.zeros((len(xs), len(ys)), bool)
    hz = np.full((len(xs), len(ys)), np.nan)
    tmin, tmax = tri_xy.min(1), tri_xy.max(1)
    for i, x in enumerate(xs):
        col = (tmin[:, 0] <= x) & (tmax[:, 0] >= x)
        cx, cz_, cn = tri_xy[col], tri_z[col], tri_n[col]
        cmin, cmax = tmin[col], tmax[col]
        for j, y in enumerate(ys):
            sel = (cmin[:, 1] <= y) & (cmax[:, 1] >= y)
            h = ray_down(cx[sel], cz_[sel], cn[sel], x, y) if sel.any() else None
            if h:
                hz[i, j] = h[0]
                flat[i, j] = abs(h[0] - floor_z) <= 6 and h[1][2] > 0.9
    r = int(math.ceil(margin / cell))
    disk = [(di, dj) for di in range(-r, r + 1) for dj in range(-r, r + 1) if (di * di + dj * dj) * cell * cell <= margin * margin]
    cands = []
    for i in range(0, len(xs), 2):
        for j in range(0, len(ys), 2):
            if all(0 <= i + di < len(xs) and 0 <= j + dj < len(ys) and flat[i + di, j + dj] for di, dj in disk):
                cands.append((xs[i], ys[j], hz[i, j]))
    if not cands:
        fail("no flat area for spawn points (lower edge_margin?)")
    C = np.array(cands)
    centre = C[:, :2].mean(0)
    print("floor at z=%.0f, %d candidate spots" % (floor_z, len(C)))

    placed = []

    def farthest(from_pts):
        if not from_pts:
            d = np.linalg.norm(C[:, :2] - centre, axis=1)
        else:
            F = np.array(from_pts)[:, :2]
            d = np.min(np.linalg.norm(C[:, None, :2] - F[None], axis=2), axis=1)
        return C[int(np.argmax(d))]

    ents = []
    nspawn = int(cfg.get("spawns", 8))
    for _ in range(nspawn):
        p = farthest(placed)
        placed.append(p)
        yaw_deg = math.degrees(math.atan2(centre[1] - p[1], centre[0] - p[0]))
        ents.append({"classname": "info_player_deathmatch",
                     "origin": "%d %d %d" % (p[0], p[1], p[2] + 25), "angle": "%d" % round(yaw_deg)})
    for it in cfg.get("items", []):
        for _ in range(int(it.get("count", 1))):
            if it.get("center"):
                p = C[int(np.argmin(np.linalg.norm(C[:, :2] - centre, axis=1)))]
            else:
                p = farthest(placed)
            placed.append(p)
            ents.append({"classname": it["classname"], "origin": "%d %d %d" % (p[0], p[1], p[2] + 16)})
    # end-of-match camera over a corner of the stage, looking at its centre
    ip = np.array([lo[0] * 0.9, lo[1] * 0.9, floor_z + (hi[0] - lo[0]) * 0.45])
    d = np.array([centre[0], centre[1], floor_z]) - ip
    pitch = math.degrees(math.atan2(-d[2], math.hypot(d[0], d[1])))
    ents.append({"classname": "info_player_intermission", "origin": "%d %d %d" % tuple(ip),
                 "angles": "%d %d 0" % (round(pitch), round(math.degrees(math.atan2(d[1], d[0]))))})

    # kill floor: a trigger_hurt slab under the whole backdrop
    kill_top = -float(cfg.get("kill_depth", 256))
    kmins = np.array([-half, -half, zlo - 64.0])
    kmaxs = np.array([half, half, kill_top])
    ents.append({"classname": "trigger_hurt", "model": "*1", "dmg": "9999"})

    world = {"classname": "worldspawn", "message": cfg.get("longname", name)}
    world.update(cfg.get("worldspawn", {}))
    ent_text = ""
    for e in [world] + ents:
        ent_text += "{\n" + "".join('"%s" "%s"\n' % kv for kv in e.items()) + "}\n"

    # ---- BSP tree over the surfaces ----
    planes = []

    def plane_index(normal, dist):
        for i in range(0, len(planes), 2):
            if planes[i][0] == normal and abs(planes[i][1] - dist) < 1e-3:
                return i
        planes.append((normal, dist))
        planes.append((tuple(-x for x in normal), -dist))
        return len(planes) - 2

    smins = np.array([s["mins"] for s in surfaces]) - 2
    smaxs = np.array([s["maxs"] for s in surfaces]) + 2
    nodes, leafs, leafsurfs = [], [], []

    def build(items, cmins, cmaxs, depth):
        if len(items) > LEAF_SURFACES and depth < 16:
            ext = cmaxs - cmins
            for axis in np.argsort(-ext):
                cen = (smins[items, axis] + smaxs[items, axis]) / 2
                split = float(np.median(cen))
                split = round(split)
                if not (cmins[axis] < split < cmaxs[axis]):
                    continue
                front = [i for i in items if smaxs[i, axis] > split]
                back = [i for i in items if smins[i, axis] < split]
                if len(front) == len(items) and len(back) == len(items):
                    continue
                n = [0.0, 0.0, 0.0]; n[axis] = 1.0
                ni = len(nodes)
                nodes.append(None)
                fmins, bmaxs = cmins.copy(), cmaxs.copy()
                fmins[axis] = split; bmaxs[axis] = split
                c0, b0 = build(front, fmins, cmaxs, depth + 1)
                c1, b1 = build(back, cmins, bmaxs, depth + 1)
                bb = (np.minimum(b0[0], b1[0]), np.maximum(b0[1], b1[1]))
                nodes[ni] = (plane_index(tuple(n), float(split)), c0, c1, bb)
                return ni, bb
        li = len(leafs)
        if items:
            bb = (smins[items].min(0), smaxs[items].max(0))
        else:
            bb = (cmins, cmaxs)
        leafs.append((len(leafsurfs), len(items), bb))
        leafsurfs.extend(items)
        return -(li + 1), bb

    wmins = np.minimum(smins.min(0), kmins) - 16
    wmaxs = np.maximum(smaxs.max(0), kmaxs) + 16
    root, rbb = build(list(range(len(surfaces))), wmins, wmaxs, 0)
    if root < 0:            # everything in one leaf: the collision code wants a node
        leafs.append((len(leafsurfs), 0, (wmins, wmins)))
        nodes.append((plane_index((0.0, 0.0, 1.0), float(wmins[2] - 1)), root, -len(leafs), rbb))

    # trigger brush: sides -x +x -y +y -z +z, the order CM_BoundBrush reads
    brushsides = []
    for axis in range(3):
        n = [0.0, 0.0, 0.0]; n[axis] = -1.0
        brushsides.append((plane_index(tuple(n), -float(kmins[axis])), trigger_shader))
        n = [0.0, 0.0, 0.0]; n[axis] = 1.0
        brushsides.append((plane_index(tuple(n), float(kmaxs[axis])), trigger_shader))
    brushes = [(0, 6, trigger_shader)]

    # ---- write ----
    def ints(*v):
        return struct.pack("<%di" % len(v), *[int(x) for x in v])

    lumps = [b""] * 17
    lumps[0] = ent_text.encode("ascii") + b"\0"
    lumps[1] = b"".join(struct.pack("<64sii", s.encode("ascii"), f, c) for s, f, c in shaders)
    lumps[2] = b"".join(struct.pack("<4f", n[0], n[1], n[2], d) for n, d in planes)
    lumps[3] = b"".join(ints(p, c0, c1, *np.floor(bb[0]), *np.ceil(bb[1])) for p, c0, c1, bb in nodes)
    lumps[4] = b"".join(ints(0, 0, *np.floor(bb[0]), *np.ceil(bb[1]), fs, ns, 0, 0) for fs, ns, bb in leafs)
    lumps[5] = ints(*leafsurfs)
    lumps[6] = b""
    mm0, mm1 = smins.min(0), smaxs.max(0)
    lumps[7] = (struct.pack("<6f", *mm0, *mm1) + ints(0, len(surfaces), 0, 0) +
                struct.pack("<6f", *kmins, *kmaxs) + ints(len(surfaces), 0, 0, 1))
    lumps[8] = b"".join(ints(*b) for b in brushes)
    lumps[9] = b"".join(ints(*s) for s in brushsides)
    lumps[10] = b"".join(struct.pack("<3f2f2f3f4B", *xyz, *st, 0.0, 0.0, *n, *rgba) for xyz, st, n, rgba in verts)
    lumps[11] = ints(*indexes)
    lumps[13] = b"".join(
        ints(s["shader"], -1, s["type"], s["firstVert"], s["numVerts"], s["firstIndex"], s["numIndexes"],
             LIGHTMAP_BY_VERTEX, 0, 0, 0, 0) + struct.pack("<12f", *([0.0] * 12)) + ints(0, 0)
        for s in surfaces)
    data = bytearray(b"IBSP" + ints(46) + b"\0" * (17 * 8))
    for i, lump in enumerate(lumps):
        while len(data) % 4:
            data.append(0)
        struct.pack_into("<ii", data, 8 + i * 8, len(data), len(lump))
        data += lump
    bsp_path = os.path.join(out, "maps", name + ".bsp")
    os.makedirs(os.path.dirname(bsp_path), exist_ok=True)
    open(bsp_path, "wb").write(data)

    arena = os.path.join(out, "scripts", name + ".arena")
    os.makedirs(os.path.dirname(arena), exist_ok=True)
    with open(arena, "w", newline="\n") as f:
        f.write("// generated by tools/content/obj2bsp.py from mapsrc/%s/map.json\n" % os.path.basename(src))
        f.write("{\nmap \"%s\"\nlongname \"%s\"\ntype \"%s\"\n" % (name, cfg.get("longname", name), cfg.get("type", "ffa team")))
        if "order" in cfg:
            f.write("order \"%d\"\n" % cfg["order"])
        f.write("}\n")

    print("wrote %s: %d surfaces (%d model, terrain), %d triangles, %d vertices, %d leaves, %d entities, %d KB"
          % (os.path.relpath(bsp_path, repo), len(surfaces), model_surfaces, len(indexes) // 3, len(verts),
             len(leafs), len(ents) + 1, len(data) // 1024))
    print("wrote %s" % os.path.relpath(arena, repo))


if __name__ == "__main__":
    main()
