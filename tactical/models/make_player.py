#!/usr/bin/env python3
"""Makes what the players look like, out of the files of poly.pizza (CREDITS.md):

  held_<gun>.glb  each gun without a sight, the middle of its lens at the origin
  sight_<n>.glb   the sights, to put at the same place: dot, holo, combat, scope,
                  and scope_view, what one sees through that last one
  arms_<gun>.glb  the arms that hold it, for one's own view, in the axes of the gun
  player.glb      swat.glb with its Death and Idle_Gun, and more clips. Of the
                  legs, under hips that don't
                  swing the gun: Walk_<n>, Run_<n>, Low_<n> (crouched), n the way
                  they go in eighths of a turn to the right, 0 ahead; Crouch, Air.
                  Of the upper body, both hands on each gun: <gun> (at the hip),
                  _Crouch, _Aim (its lens at the eye), _Aim_Crouch, _Sprint (held
                  low, swinging), _Reload. Those that move last a second: the game sets
                  their speed, and steps go on from one clip to another

usage: make_player.py DIR
DIR: where swat.glb, rifle_west.glb and the guns are, and where
to write. Prints the table of Arsenal.hpp's `in_hands`,
and that of SoldierShape.hpp.
Needs numpy. No environment variable.
example: make_player.py tactical/models"""
import json
import struct
import sys

import numpy as np

SCALE = 0.98  # of the character, for one of the rifle (Level.hpp)
# In the axes of the rifle: it points at -z, y up. In meters.
GRIP = np.array([0.0, -0.075, 0.112])
GUARD = np.array([0.0, -0.004, -0.125])
# The middle of the sight's lens: the origin of held_*.glb, arms_*.glb and sight_*.glb.
LENS = np.array([0.0, 0.079, 0.02])
# Seconds of a clip that is one pose: the renderer reads 60 a second of each.
STILL = 0.05
LENS_OVER_RAIL = 0.038
# The other guns: they point at +x, in units of their own.
#   size: meters in a unit; grip, guard, rail: where the hands and the sight go;
#   sight: its size, as Gun::sight_size (Arsenal.hpp); top: what is higher goes
#   ahead: how much further it is held, in meters
GUNS = {
    "smg": dict(size=0.17, grip=(0.0, -0.05), guard=(1.25, 0.38), rail=(0.55, 0.88), sight=1.0, ahead=0.0),
    "shotgun": dict(size=0.17, grip=(-0.05, -0.05), guard=(1.6, -0.12), rail=(0.75, 0.3), sight=1.0, ahead=-0.05),
    "sniper": dict(size=0.17, grip=(-0.85, 0.1), guard=(0.5, 0.25), rail=(-0.3, 0.65), sight=1.0, ahead=0.0, top=0.655),
    "pistol": dict(size=0.12, grip=(-0.05, 0.0), guard=(0.1, -0.2), rail=(0.15, 0.7), sight=0.75, ahead=0.08),
    "smg_compact": dict(size=0.15, grip=(0.0, -0.05), guard=(1.5, 0.32), rail=(0.6, 0.72), sight=1.0, ahead=0.0),
}
# The rifle in the character's axes: it points at +z.
STANDING = np.array([-0.08, 1.47, 0.505])
CROUCHED = np.array([-0.08, 1.31, 0.72])
# At the hip: lower, out to the right, closer.
AT_HIP = np.array([-0.05, -0.14, -0.06])

TYPES = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
WIDTHS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def matrix_of(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def quaternion_of(m):
    k = np.array([[m[0, 0] - m[1, 1] - m[2, 2], 0, 0, 0],
                  [m[0, 1] + m[1, 0], m[1, 1] - m[0, 0] - m[2, 2], 0, 0],
                  [m[0, 2] + m[2, 0], m[1, 2] + m[2, 1], m[2, 2] - m[0, 0] - m[1, 1], 0],
                  [m[2, 1] - m[1, 2], m[0, 2] - m[2, 0], m[1, 0] - m[0, 1], m[0, 0] + m[1, 1] + m[2, 2]]])
    values, vectors = np.linalg.eigh(k)
    return vectors[:, values.argmax()]


def turn(axis, degrees):
    a = np.radians(degrees) / 2
    return matrix_of([*(np.array(axis, float) / np.linalg.norm(axis) * np.sin(a)), np.cos(a)])


def unit(v):
    return v / np.linalg.norm(v)


def between(a, b):
    """The shortest turn from a to b."""
    a, b = unit(a), unit(b)
    axis = np.cross(a, b)
    s = np.linalg.norm(axis)
    return np.eye(3) if s < 1e-9 else turn(axis, np.degrees(np.arctan2(s, a @ b)))


class File:
    def __init__(self, path):
        data = open(path, "rb").read()
        length = struct.unpack("<I", data[12:16])[0]
        self.json = json.loads(data[20:20 + length])
        self.data = bytearray(data[28 + length:])
        self.nodes = self.json["nodes"]
        self.parent = {c: i for i, n in enumerate(self.nodes) for c in n.get("children", [])}
        self.named = {n.get("name"): i for i, n in enumerate(self.nodes)}

    def read(self, index):
        a = self.json["accessors"][index]
        view = self.json["bufferViews"][a["bufferView"]]
        kind = np.dtype(TYPES[a["componentType"]])
        width = WIDTHS[a["type"]]
        start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        stride = view.get("byteStride", kind.itemsize * width)
        rows = np.lib.stride_tricks.as_strided(np.frombuffer(self.data, np.uint8, offset=start),
                                               (a["count"], kind.itemsize * width), (stride, 1))
        return np.ascontiguousarray(rows).view(kind).reshape(a["count"], width).copy()

    def add(self, values, kind, target=None):
        values = np.asarray(values)
        self.data += b"\0" * (-len(self.data) % 4)
        view = {"buffer": 0, "byteOffset": len(self.data), "byteLength": values.nbytes}
        if target:
            view["target"] = target
        self.data += values.tobytes()
        self.json["bufferViews"].append(view)
        code = next(c for c, t in TYPES.items() if np.dtype(t) == values.dtype)
        a = {"bufferView": len(self.json["bufferViews"]) - 1, "componentType": code, "count": len(values), "type": kind}
        if values.dtype == np.float32:
            flat = values.reshape(len(values), -1)
            a["min"], a["max"] = flat.min(0).tolist(), flat.max(0).tolist()
        self.json["accessors"].append(a)
        return len(self.json["accessors"]) - 1

    def save(self, path):
        self.data += b"\0" * (-len(self.data) % 4)
        self.json["buffers"] = [{"byteLength": len(self.data)}]
        text = json.dumps(self.json, separators=(",", ":")).encode()
        text += b" " * (-len(text) % 4)
        with open(path, "wb") as out:
            out.write(b"glTF" + struct.pack("<II", 2, 28 + len(text) + len(self.data)) + struct.pack("<I", len(text))
                      + b"JSON" + text + struct.pack("<I", len(self.data)) + b"BIN\0" + self.data)


class Pose:
    """The nodes at a moment of a clip, turned and moved in the model's axes."""

    def __init__(self, file, clip=None, time=0.0):
        self.file = file
        self.local = [[np.array(n.get("translation", [0, 0, 0]), float), np.array(n.get("rotation", [0, 0, 0, 1]), float),
                       np.array(n.get("scale", [1, 1, 1]), float)] for n in file.nodes]
        for channel, times, values in curves(file, clip) if clip else ():
            k = int(np.clip(np.searchsorted(times, time) - 1, 0, len(times) - 1))
            n = min(k + 1, len(times) - 1)
            f = 0 if n == k else np.clip((time - times[k]) / (times[n] - times[k]), 0, 1)
            a, b = values[k].astype(float), values[n].astype(float)
            part = ("translation", "rotation", "scale").index(channel["path"])
            if part == 1 and a @ b < 0:
                b = -b
            v = a + (b - a) * f
            self.local[channel["node"]][part] = unit(v) if part == 1 else v

    def world(self, node):
        if isinstance(node, str):
            node = self.file.named[node]
        t, r, s = self.local[node]
        m = np.eye(4)
        m[:3, :3] = matrix_of(r) * s
        m[:3, 3] = t
        return self.world(self.file.parent[node]) @ m if node in self.file.parent else m

    def place(self, bone):
        return self.world(bone)[:3, 3]

    def axes(self, bone):
        m = self.world(bone)[:3, :3]
        return m / np.linalg.norm(m, axis=0)

    def set_axes(self, bone, axes):
        node = self.file.named[bone]
        self.local[node][1] = quaternion_of(self.axes(self.file.parent[node]).T @ axes)

    def turn(self, bone, by):
        self.set_axes(bone, by @ self.axes(bone))

    def move(self, bone, to):
        node = self.file.named[bone]
        self.local[node][0] = (np.linalg.inv(self.world(self.file.parent[node])) @ np.append(to, 1))[:3]

    def reach(self, upper, lower, end, to, toward, length=None):
        """Bends a limb so that `end` is there, its elbow or knee `toward`."""
        a, b, c = self.place(upper), self.place(lower), self.place(end)
        first = np.linalg.norm(b - a)
        second = length or np.linalg.norm(c - b)
        way = to - a
        away = np.linalg.norm(way)
        if away > (first + second) * 0.999:
            print(f"  {end}: {(away - first - second) * 100:.1f} cm too far")
            away = (first + second) * 0.999
        along = (first ** 2 - second ** 2 + away ** 2) / (2 * away)
        aside = unit(toward - unit(way) * (toward @ unit(way)))
        joint = a + unit(way) * along + aside * np.sqrt(max(first ** 2 - along ** 2, 0))
        self.turn(upper, between(b - a, joint - a))
        b = self.place(lower)
        # The bone points at its end, also when that isn't its child (a foot).
        self.turn(lower, between(self.axes(lower)[:, 1], a + unit(way) * away - b))


def curves(file, clip):
    animation = next(a for a in file.json["animations"] if a["name"] == "CharacterArmature|" + clip)
    for c in animation["channels"]:
        s = animation["samplers"][c["sampler"]]
        yield c["target"], file.read(s["input"])[:, 0], file.read(s["output"])


def skinned(file, pose):
    """Of each primitive: vertices, normals, triangles, material, and the bone each vertex follows."""
    for i, node in enumerate(file.nodes):
        if "mesh" not in node:
            continue
        for p in file.json["meshes"][node["mesh"]]["primitives"]:
            v = file.read(p["attributes"]["POSITION"]).astype(float)
            n = file.read(p["attributes"]["NORMAL"]).astype(float)
            if "skin" in node:
                skin = file.json["skins"][node["skin"]]
                binds = file.read(skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1)
                moves = np.stack([pose.world(j) @ b for j, b in zip(skin["joints"], binds)])
                joints = file.read(p["attributes"]["JOINTS_0"]).astype(int)
                weights = file.read(p["attributes"]["WEIGHTS_0"]).astype(float)
                m = np.einsum("vk,vkab->vab", weights / weights.sum(1, keepdims=True), moves[joints])
                follows = np.array(skin["joints"])[joints[np.arange(len(v)), weights.argmax(1)]]
                follows = np.array([file.nodes[f]["name"] for f in follows])
            else:
                m = np.repeat(pose.world(i)[None], len(v), 0)
                follows = np.array([""] * len(v))
            v = np.einsum("vab,vb->va", m, np.c_[v, np.ones(len(v))])[:, :3]
            n = np.einsum("vab,vb->va", m[:, :3, :3], n)
            n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
            yield v, n, file.read(p["indices"]).reshape(-1, 3).astype(int), file.json["materials"][p["material"]], follows


def save_still(path, parts):
    """`parts`: vertices, normals, triangles, material name, color."""
    out = File.__new__(File)
    out.data = bytearray()
    out.json = {"asset": {"version": "2.0", "generator": "make_player.py"}, "scene": 0, "scenes": [{"nodes": [0]}],
                "nodes": [{"mesh": 0, "name": "Model"}], "meshes": [{"primitives": []}], "materials": [], "bufferViews": [], "accessors": []}
    by_color = {}
    for v, n, triangles, name, color in parts:
        by_color.setdefault((name, tuple(color)), []).append((v, n, triangles))
    for (name, color), pieces in by_color.items():
        start = np.cumsum([0] + [len(v) for v, _, _ in pieces])
        used, triangles = np.unique(np.concatenate([t + s for (_, _, t), s in zip(pieces, start)]), return_inverse=True)
        v = np.concatenate([p[0] for p in pieces])[used].astype(np.float32)
        n = np.concatenate([p[1] for p in pieces])[used].astype(np.float32)
        out.json["meshes"][0]["primitives"].append({
            "attributes": {"POSITION": out.add(v, "VEC3", 34962), "NORMAL": out.add(n, "VEC3", 34962)},
            "indices": out.add(triangles.reshape(-1, 1).astype(np.uint16), "SCALAR", 34963), "material": len(out.json["materials"])})
        out.json["materials"].append({"name": name, "pbrMetallicRoughness": {"baseColorFactor": list(color), "metallicFactor": 0.0, "roughnessFactor": 0.6}})
    out.save(path)


# Lighter than they are: all black once in the game.
COLORS = {
    "M_PCL_Flat_Black_Lighter": (0.13, 0.135, 0.145, 1), "M_PCL_Flat_Black": (0.075, 0.078, 0.085, 1),
    "M_PCL_Flat_Grey_Darker": (0.24, 0.215, 0.17, 1), "M_PCL_Flat_Grey_Dark": (0.3, 0.3, 0.31, 1),
    "Swat": (0.17, 0.205, 0.27, 1), "Swat_Black": (0.085, 0.088, 0.095, 1),
}


def make_rifle(rifle, path):
    parts = []
    pose = Pose(rifle)
    for v, n, triangles, material, follows in skinned(rifle, pose):
        # The sight takes the place of the others.
        kept = ~np.isin(follows, ["Rear Sights", "Front Sights"])[triangles].any(1)
        name = material["name"]
        parts.append((v - LENS, n, triangles[kept], name, COLORS.get(name, material["pbrMetallicRoughness"]["baseColorFactor"])))
    save_still(path, parts)


def make_sight(name, path):
    """In the axes of the rifle, the middle of the lens at the origin."""
    dark, light, mark = (0.075, 0.078, 0.085, 1), (0.2, 0.205, 0.22, 1), (0.6, 0.09, 0.05, 1)
    corners, shades, normals = [], [], []

    def quad(a, b, c, d, color, smooth=None):
        corners.append((a, b, c, d))
        shades.append(color)
        normals.append(smooth)

    def box(low, high, color):
        (x, y, z), (u, v, w) = low, high
        quad((x, y, w), (u, y, w), (u, v, w), (x, v, w), color)
        quad((u, y, z), (x, y, z), (x, v, z), (u, v, z), color)
        quad((u, y, w), (u, y, z), (u, v, z), (u, v, w), color)
        quad((x, y, z), (x, y, w), (x, v, w), (x, v, z), color)
        quad((x, v, w), (u, v, w), (u, v, z), (x, v, z), color)
        quad((x, y, z), (u, y, z), (u, y, w), (x, y, w), color)

    def tube(inside, outside, front, back, color, sides=32):
        for k in range(sides):
            (c, s), (d, t) = ((np.cos(a), np.sin(a)) for a in 2 * np.pi * np.array([k, k + 1]) / sides)
            quad((c * outside, s * outside, back), (c * outside, s * outside, front), (d * outside, t * outside, front), (d * outside, t * outside, back), color)
            quad((d * inside, t * inside, back), (d * inside, t * inside, front), (c * inside, s * inside, front), (c * inside, s * inside, back), color)
            quad((c * inside, s * inside, back), (c * outside, s * outside, back), (d * outside, t * outside, back), (d * inside, t * inside, back), color)
            quad((d * inside, t * inside, front), (d * outside, t * outside, front), (c * outside, s * outside, front), (c * inside, s * inside, front), color)

    def lathe(profile, color, middle=(0.0, 0.0), axis="z", sides=48):
        """A closed outline of (along, radius), clockwise, turned around an axis through `middle`: round, its edges sharp."""
        def put(along, radius, c, s_):
            p = (middle[0] + c * radius, middle[1] + s_ * radius)
            return (p[0], p[1], along) if axis == "z" else (along, p[1], -p[0])
        for (z, q), (w, t) in zip(profile, profile[1:] + profile[:1]):
            out, back = unit(np.array([w - z, q - t]) if (w, t) != (z, q) else np.array([1.0, 0.0]))
            for k in range(sides):
                (c, s_), (d, e) = ((np.cos(a), np.sin(a)) for a in 2 * np.pi * np.array([k, k + 1]) / sides)
                n, m = ((c * out, s_ * out, back) if axis == "z" else (back, s_ * out, -c * out) for c, s_ in ((c, s_), (d, e)))
                quad(put(z, q, c, s_), put(z, q, d, e), put(w, t, d, e), put(w, t, c, s_), color, (n, m, m, n))

    def rounded(width, height, corner, y=0.0, n=6):
        """Half sizes, from the right, up."""
        return [(sx * (width - corner) + corner * np.cos(a), y + sy * (height - corner) + corner * np.sin(a))
                for sx, sy, start in ((1, 1, 0.0), (-1, 1, 0.5), (-1, -1, 1.0), (1, -1, 1.5)) for a in np.pi * (start + np.linspace(0, 0.5, n))]

    def skin(loops, color):
        """Between outlines of as many points, each at its z, the last the furthest from the front."""
        for (low, z), (high, w) in zip(loops, loops[1:]):
            for k in range(len(low)):
                j = (k + 1) % len(low)
                quad((*low[k], z), (*low[j], z), (*high[j], w), (*high[k], w), color)

    def shrunk(outline, by):
        middle = np.mean(outline, 0)
        return [tuple(p - np.sign(p - middle) * np.minimum(by, abs(p - middle))) for p in np.array(outline)]

    def solid(outline, front, back, color, bevel=0.0015):
        """An outline turning left, its edges broken."""
        small = shrunk(outline, bevel)
        skin([(small, front), (outline, front + bevel), (outline, back - bevel), (small, back)], color)
        x, y = np.mean(outline, 0)
        for k in range(len(small)):
            a, b = small[k], small[(k + 1) % len(small)]
            quad((x, y, back), (*a, back), (*b, back), (x, y, back), color)
            quad((x, y, front), (*b, front), (*a, front), (x, y, front), color)

    rail = -LENS_OVER_RAIL
    if name == "dot":
        tube(0.0155, 0.0175, -0.016, 0.012, dark)
        box((-0.007, rail, -0.014), (0.007, -0.016, 0.010), dark)
        box((-0.012, rail, -0.018), (0.012, rail + 0.005, 0.014), light)
        box((0.017, -0.004, -0.006), (0.0215, 0.004, 0.002), mark)
    elif name == "holo":
        # A thin window with round corners, in a hood longer at the top, on a low body.
        def hood(width, height, thick, front, back, color):
            inside, outside = rounded(width, height, 0.005), rounded(width + thick, height + thick, 0.006)
            edge = 0.0006
            skin([(shrunk(outside, edge), front), (outside, front + edge), (outside, back - edge), (shrunk(outside, edge), back), (inside, back)], color)
            skin([(inside, back), (inside, front), (shrunk(outside, edge), front)], color)
        hood(0.0190, 0.0150, 0.0016, -0.012, 0.010, dark)
        hood(0.0200, 0.0160, 0.0012, -0.004, 0.002, light)
        body = [(0.0125, rail + 0.004), (0.0185, -0.0285), (0.0185, -0.0200), (0.0165, -0.0151), (-0.0165, -0.0151), (-0.0185, -0.0200), (-0.0185, -0.0285), (-0.0125, rail + 0.004)]
        solid(body, -0.036, 0.0098, dark, 0.0015)
        solid([(0.0105, rail), (0.0105, rail + 0.005), (-0.0105, rail + 0.005), (-0.0105, rail)], -0.032, 0.008, light)
        for x in -0.0075, 0.0075:
            lathe([(0.009, 0.0), (0.009, 0.0034), (0.0110, 0.0034), (0.0116, 0.0028), (0.0116, 0.0)], light, (x, -0.0238), sides=20)
        lathe([(0.012, 0.0), (0.012, 0.0045), (0.0205, 0.0045), (0.0215, 0.0035), (0.0215, 0.0)], light, (0.018, rail + 0.0065), "x", 20)
    elif name == "combat":
        # Wider ahead: from behind, one sees through it and not its inside.
        lathe([(-0.052, 0.0250), (-0.052, 0.0262), (-0.0505, 0.0272), (-0.036, 0.0272), (-0.030, 0.0243), (-0.012, 0.0222), (0.002, 0.0207), (0.004, 0.0207), (0.0145, 0.0207),
               (0.0160, 0.0198), (0.0160, 0.0186), (0.0140, 0.0180)], dark)
        for z in -0.0465, -0.0425:
            lathe([(z, 0.0270), (z, 0.0277), (z + 0.002, 0.0277), (z + 0.002, 0.0270)], light)
        lathe([(0.0085, 0.0205), (0.0085, 0.0212), (0.0115, 0.0212), (0.0115, 0.0205)], light)
        # What lights the reticle, on top; the settings, above and aside.
        solid([(0.0030, 0.0218), (0.0022, 0.0248), (-0.0022, 0.0248), (-0.0030, 0.0218)], -0.024, -0.004, light, 0.0008)
        solid([(0.0011, 0.0243), (0.0011, 0.0256), (-0.0011, 0.0256), (-0.0011, 0.0243)], -0.022, -0.006, mark, 0.0004)
        lathe([(0.0212, 0.0), (0.0212, 0.0058), (0.0250, 0.0058), (0.0262, 0.0046), (0.0262, 0.0)], light, (0.012, 0.0), "x", 24)
        solid([(0.0075, rail + 0.003), (0.0055, -0.0225), (-0.0055, -0.0225), (-0.0075, rail + 0.003)], -0.034, 0.004, dark)
        solid([(0.0125, rail), (0.0125, rail + 0.0045), (-0.0125, rail + 0.0045), (-0.0125, rail)], -0.038, 0.002, dark)
    elif name == "scope":
        tube(0.0100, 0.0120, -0.120, 0.050, dark)
        tube(0.0150, 0.0185, 0.040, 0.085, dark)
        tube(0.0170, 0.0205, -0.175, -0.110, dark)
        box((-0.006, 0.010, -0.030), (0.006, 0.020, -0.018), light)
        box((0.010, -0.006, -0.030), (0.020, 0.006, -0.018), light)
        for z in -0.075, 0.015:
            box((-0.008, rail, z), (0.008, -0.010, z + 0.014), light)
    elif name == "scope_view":
        tube(0.0160, 0.2, -0.001, 0.001, (0.0, 0.0, 0.0, 1), 64)
    parts = []
    for q, color, smooth in zip(np.array(corners, float), shades, normals):
        n = np.cross(q[2] - q[0], q[3] - q[1])
        if not n.any():
            continue
        parts.append((q, np.array(smooth, float) if smooth else np.repeat(unit(n)[None], 4, 0), np.array([[0, 1, 2], [0, 2, 3]]), str(color[0]), color))
    save_still(path, parts)


def make_gun(gun, name, path):
    """Returns where its lens and its guard are, in the axes of the rifle, its grip on the rifle's."""
    turned = np.array([[0.0, 0.0, 1.0], [0.0, 1.0, 0.0], [-1.0, 0.0, 0.0]])
    of = GUNS[name]
    grip = np.array([*of["grip"], 0.0])

    def place(points):
        return (points - grip) @ turned.T * of["size"] + GRIP

    rail = place(np.array([*of["rail"], 0.0]))
    lens = rail + np.array([0.0, LENS_OVER_RAIL, 0.0]) * of["sight"]
    top = of.get("top", np.inf)
    parts = [(place(v) - lens, n @ turned.T, triangles[~(v[triangles][:, :, 1] > top).all(1)], material["name"], material["pbrMetallicRoughness"]["baseColorFactor"])
             for v, n, triangles, material, _ in skinned(gun, Pose(gun))]

    def area(part):
        a, b, c = (part[0][part[2][:, k]] for k in range(3))
        return np.linalg.norm(np.cross(b - a, c - a), axis=1).sum()

    # The game paints the first two (weapon_colors, Style.hpp).
    parts.sort(key=area, reverse=True)
    parts = [part for part in parts if len(part[2])]
    save_still(path, parts)
    return lens, place(np.array([*of["guard"], 0.0]))


FLIP = np.diag([-1.0, 1.0, -1.0])  # the rifle's axes in the character's
EYE = np.array([-0.032, 0.115, 0.11])  # the right one, from the Head bone, in its axes


def hold(file, crouched, lens=LENS, guard=GUARD, ahead=0.0, stride=None, aimed=False, reload=None, own=False):
    """Both hands on the gun, the left shoulder ahead. `stride`: running, 0 to 1 of a cycle, the gun low and across.
    `aimed`: the eye behind the lens. `reload`: 0 to 1 of it, the left hand to the magazine, the belt and back.
    `own`: as one sees one's arms, close behind the gun."""
    swing = np.sin(2 * np.pi * stride) if stride is not None else 0.0
    turned = np.eye(3) if stride is None else turn([0, 1, 0], 38 + 7 * swing) @ turn([1, 0, 0], 32)
    pose = Pose(file, "Idle_Gun_Pointing")
    hand = pose.axes("Wrist.R")  # around a grip
    head = pose.axes("Head")
    for bone, yaw, bend in ("Abdomen", -12, 22), ("Torso", -12, 14), ("Chest", -11, 4):
        pose.turn(bone, turn([0, 1, 0], yaw + 3 * swing))
        if crouched:
            pose.turn(bone, turn([1, 0, 0], bend))
    # Down on the stock when aiming.
    pose.set_axes("Head", turn([0, 0, 1], 17 if aimed else 6) @ turn([1, 0, 0], 12 if aimed else 6) @ head)
    pose.turn("Shoulder.L", turn([0, 1, 0], -18))

    origin = (CROUCHED if crouched else STANDING) + np.array([0.0, 0.0, ahead])
    if stride is not None:
        origin = origin + np.array([0.05 + 0.03 * swing, -0.13 + 0.015 * np.cos(4 * np.pi * stride), -0.05])
    elif aimed:
        eye = pose.place("Head") + pose.axes("Head") @ EYE
        origin = np.array([*(eye - FLIP @ lens / SCALE)[:2], origin[2] - 0.03])
    elif not own:
        origin = origin + AT_HIP
    busy = 0.0
    if reload is not None:
        # The muzzle up and the magazine to the left, for as long as the hand is busy.
        busy = np.interp(reload, [0.0, 0.15, 0.8, 1.0], [0.0, 1.0, 1.0, 0.0])
        pushed = np.interp(reload, [0.6, 0.66, 0.74], [0.0, 1.0, 0.0])
        turned = turn([1, 0, 0], -16 * busy - 5 * pushed) @ turn([0, 0, 1], -24 * busy)
        origin = origin + np.array([0.03, -0.02 + 0.02 * pushed, -0.05]) * busy
    grip = origin + FLIP @ GRIP / SCALE

    def on_gun(point):
        return grip + turned @ FLIP @ (point - GRIP) / SCALE

    pose.reach("UpperArm.R", "LowerArm.R", "Wrist.R", on_gun(GRIP) + turned @ np.array([-0.012, 0.012, -0.072]), np.array([-0.75, -0.9, -0.2]))
    pose.set_axes("Wrist.R", turned @ turn([1, 0, 0], 12) @ hand)
    # The left one is the right one in a mirror: its fingers closed the same, its palm up.
    mirror = np.diag([-1.0, 1.0, 1.0])
    for finger in "Index", "Middle", "Ring", "Pinky", "Thumb":
        for k in "1234":
            right, left = file.named.get(finger + k + ".R"), file.named.get(finger + k + ".L")
            if right is not None and left is not None:
                x, y, z, w = pose.local[right][1]
                pose.local[left][1] = np.array([x, -y, -z, w])
    palm = mirror @ (hand.T @ np.array([1.0, 0.0, 0.0]))
    fingers = turned @ unit(np.array([-0.45, 0.12, 0.88]))
    up = turned @ unit(np.array([-0.25, 1.0, 0.0]))
    at = on_gun(guard) + turned @ np.array([0.035, -0.05, -0.055])
    if reload is not None:
        magazine = on_gun(GRIP + np.array([0.0, -0.05, -0.12])) + turned @ np.array([0.03, -0.05, -0.05])
        belt = np.array([0.17, 1.02, 0.14])
        at = np.array([np.interp(reload, [0.0, 0.18, 0.27, 0.40, 0.46, 0.60, 0.74, 0.92],
                                 [at[k], magazine[k], magazine[k] - 0.10 * (k == 1), belt[k], belt[k], magazine[k], magazine[k], at[k]]) for k in range(3)])
    pose.reach("UpperArm.L", "LowerArm.L", "Wrist.L", at, np.array([0.55, -1.0, 0.0]))
    axes = between(pose.axes("Wrist.L")[:, 1], fingers) @ pose.axes("Wrist.L")
    now = axes @ palm
    wanted = unit(up - fingers * (up @ fingers))
    now = unit(now - fingers * (now @ fingers))
    angle = np.degrees(np.arctan2(np.cross(now, wanted) @ fingers, now @ wanted))
    pose.set_axes("Wrist.L", turn(fingers, angle) @ axes)
    return pose


def steady(file, clip, time):
    """The clip, its hips turned as when it stands: they only carry the back."""
    pose = Pose(file, clip, time)
    pose.set_axes("Hips", Pose(file, "Idle_Gun").axes("Hips"))
    return pose


def feet_of(pose):
    return {side: pose.place("Foot" + side) for side in (".L", ".R")}


def stand_on(pose, feet, lengths, knees):
    """Puts the feet there, which no leg holds in this file, and bends the legs to them."""
    for side, foot in feet.items():
        delta = foot - pose.place("Foot" + side)
        pose.move("Foot" + side, foot)
        if "PT" + side in pose.file.named:
            pose.move("PT" + side, pose.place("PT" + side) + delta)
    for side, foot in feet.items():
        pose.reach("UpperLeg" + side, "LowerLeg" + side, "Foot" + side, foot, knees[side], lengths[side])


def lengths_of(file):
    pose = Pose(file, "Idle_Gun")
    return {side: np.linalg.norm(foot - pose.place("LowerLeg" + side)) for side, foot in feet_of(pose).items()}


def step(file, gait, way, phase):
    """`gait`: Walk, Run or Low. `way`: eighths of a turn to the right of ahead. `phase`: 0 to 1, the same foot down in all."""
    back, side = way in (3, 4, 5), way in (2, 6)
    clip = ("Run_Right" if way == 2 else "Run_Left") if side else "Run_Back" if back and gait == "Run" else "Run" if gait == "Run" else "Walk"
    if clip == "Walk":
        phase = 0.55 + (-phase if back else phase)
    pose = steady(file, clip, max(t[-1] for _, t, _ in curves(file, clip)) * (phase % 1.0))
    # Between two ways, the legs go to one side and the feet follow, less.
    aside = {1: -45, 3: 45, 5: -45, 7: 45}.get(way, 0)
    if gait != "Low" and not aside and not (side and gait == "Walk"):
        return pose
    feet, knees = feet_of(pose), {}
    middle = np.array([0.0, 0.0, 0.05])
    size = np.array([0.8, 0.45, 1.0]) if side and gait != "Run" else np.ones(3)
    if gait == "Low":
        size = size * np.array([0.9 if side else 1.1, 1.0, 0.7])
    for leg, x in (".L", 1.0), (".R", -1.0):
        foot = middle + (feet[leg] - middle) * size
        # Each around its own side, not to cross.
        own = np.array([0.08 * x, 0.0, 0.05])
        feet[leg] = own + turn([0, 1, 0], aside) @ (foot - own)
        if aside:
            pose.turn("Foot" + leg, turn([0, 1, 0], aside * 0.6))
        knees[leg] = turn([0, 1, 0], aside * 0.7) @ np.array([0.35 * x if gait == "Low" else 0.1 * x, 0.3, 1.0])
    pose.move("Body", pose.place("Body") + (np.array([0.0, -0.4, -0.12]) if gait == "Low" else np.array([0.0, -0.02, 0.0])))
    stand_on(pose, feet, lengths_of(file), knees)
    return pose


def crouch(file):
    """The hips low and back, the knees ahead, one foot too."""
    pose = steady(file, "Idle_Gun", 0.0)
    feet = feet_of(pose)
    feet[".L"] = feet[".L"] + np.array([0.02, 0.0, 0.22])
    feet[".R"] = feet[".R"] + np.array([-0.02, 0.0, -0.2])
    pose.move("Body", pose.place("Body") + np.array([0.0, -0.4, -0.12]))
    stand_on(pose, feet, lengths_of(file), {".L": np.array([0.35, 0.3, 1.0]), ".R": np.array([-0.35, 0.3, 1.0])})
    return pose


def in_the_air(file):
    """The knees up, one more than the other, the toes down."""
    pose = steady(file, "Idle_Gun", 0.0)
    feet = feet_of(pose)
    feet[".L"] = feet[".L"] + np.array([0.0, 0.30, 0.06])
    feet[".R"] = feet[".R"] + np.array([0.0, 0.16, -0.22])
    for side in feet:
        pose.turn("Foot" + side, turn([1, 0, 0], 28))
    stand_on(pose, feet, lengths_of(file), {".L": np.array([0.15, 0.3, 1.0]), ".R": np.array([-0.15, 0.3, 1.0])})
    return pose


def add_clip(file, name, times, poses, bones):
    samplers, channels = [], []
    keys = file.add(np.array(times, np.float32).reshape(-1, 1), "SCALAR")
    ends = file.add(np.array([times[0], times[-1]], np.float32).reshape(-1, 1), "SCALAR")
    for bone in bones:
        node = file.named[bone]
        for part, path, kind in (0, "translation", "VEC3"), (1, "rotation", "VEC4"), (2, "scale", "VEC3"):
            values = np.array([p.local[node][part] for p in poses], np.float32)
            if part == 1:
                for k in range(1, len(values)):
                    if values[k] @ values[k - 1] < 0:
                        values[k] = -values[k]
            still = np.abs(values - values[0]).max() < 1e-5
            channels.append({"sampler": len(samplers), "target": {"node": node, "path": path}})
            samplers.append({"input": ends if still else keys, "output": file.add(values[[0, -1]] if still else values, kind), "interpolation": "LINEAR"})
    file.json["animations"].append({"name": "CharacterArmature|" + name, "samplers": samplers, "channels": channels})


def main():
    if len(sys.argv) != 2 or sys.argv[1] in ("-h", "--help"):
        print(__doc__)
        sys.exit(0 if sys.argv[1:2] in (["-h"], ["--help"]) else 2)
    out = sys.argv[1]
    swat, rifle = File(f"{out}/swat.glb"), File(f"{out}/rifle_west.glb")
    make_rifle(rifle, out + "/held_rifle.glb")
    for name in "dot", "holo", "combat", "scope", "scope_view":
        make_sight(name, f"{out}/sight_{name}.glb")
    # Lens, guard, how far ahead.
    guns = {"rifle": (LENS, GUARD, 0.0)}
    for name, of in GUNS.items():
        guns[name] = (*make_gun(File(f"{out}/{name}.glb"), name, f"{out}/held_{name}.glb"), of["ahead"])
    for material in swat.json["materials"]:
        if material["name"] in COLORS:
            material["pbrMetallicRoughness"]["baseColorFactor"] = list(COLORS[material["name"]])

    joints = [swat.nodes[j]["name"] for j in swat.json["skins"][0]["joints"]]
    kept = ("UpperArm", "LowerArm", "Wrist", "Index", "Middle", "Ring", "Pinky", "Thumb")
    cycle = np.linspace(0, 1, 21)
    upper = []
    for name, (lens, guard, ahead) in guns.items():
        print(name)
        poses = [hold(swat, low, lens, guard, ahead, aimed=aimed) for aimed in (False, True) for low in (False, True)]
        standing = poses[0]
        origin = STANDING + AT_HIP + np.array([0.0, 0.0, ahead])
        arms, seen, there = [], hold(swat, False, lens, guard, ahead, own=True), STANDING + np.array([0.0, 0.0, ahead])
        for v, n, triangles, material, follows in skinned(swat, seen):
            mine = np.char.startswith(follows[:, None].astype(str), kept)[triangles.reshape(-1)].any(1).reshape(-1, 3).all(1)
            color = material["pbrMetallicRoughness"]["baseColorFactor"]
            arms.append(((v - there) @ FLIP * SCALE - lens, n @ FLIP, triangles[mine], material["name"], color))
        save_still(f"{out}/arms_{name}.glb", [a for a in arms if len(a[2])])
        title = name.capitalize()
        upper += [(title + end, [0.0, STILL], [pose] * 2) for end, pose in zip(("", "_Crouch", "_Aim", "_Aim_Crouch"), poses)]
        upper += [(title + "_Sprint", cycle, [hold(swat, False, lens, guard, ahead, stride=t) for t in cycle]),
                  (title + "_Reload", cycle, [hold(swat, False, lens, guard, ahead, reload=t) for t in cycle])]
        if name == "rifle":
            shapes = poses
        # y and z exchanged, which also turns the other way.
        wrist = standing.axes("Wrist.R")
        x, y, z = wrist.T @ (origin + FLIP @ lens / SCALE - standing.place("Wrist.R")) * SCALE * 100
        a, b, c, w = quaternion_of(wrist.T @ FLIP)
        print(f"  from Wrist.R {x:.2f}, {z:.2f}, {y:.2f}, turned (wxyz) {w:.4f}, {-a:.4f}, {-c:.4f}, {-b:.4f}")

    # In the order of Level.hpp's `player` and of Arsenal.hpp's kGuns.
    legs = [(f"{gait}_{way}", cycle, [step(swat, gait, way, t) for t in cycle]) for gait in ("Walk", "Run", "Low") for way in range(8)]
    legs += [("Crouch", [0.0, STILL], [crouch(swat)] * 2), ("Air", [0.0, STILL], [in_the_air(swat)] * 2)]
    # Of its own, those the game plays: each one makes it longer to load.
    swat.json["animations"] = [a for a in swat.json["animations"] if a["name"].split("|")[1] in ("Death", "Idle_Gun")]
    for name, times, poses in legs + upper:
        add_clip(swat, name, times, poses, joints)
    swat.save(out + "/player.glb")

    # The arms and head of SoldierShape.hpp, from its Chest at the hip, aiming.
    for title, pose, low in zip(("standing", "crouched", "standing, aiming", "crouched, aiming"), shapes, (False, True) * 2):
        print(title)
        for bone in "Abdomen", "Torso", "Chest", "Neck", "Head", "UpperArm.L", "LowerArm.L", "Wrist.L", "UpperArm.R", "LowerArm.R", "Wrist.R":
            place = pose.place(bone) + (pose.axes("Head") @ np.array([0.0, 0.114 / SCALE, 0.0]) if bone == "Head" else 0.0)
            place = place + (crouch(swat).place("Abdomen") - pose.place("Abdomen") if low else 0.0)
            print(f"  {bone:11s} {{ {-place[0] * SCALE * 100:.0f}, {place[2] * SCALE * 100:.0f}, {place[1] * SCALE * 100:.0f} }}")


main()
