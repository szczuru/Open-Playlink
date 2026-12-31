"""The 3D figures of Melbits World: trees of objects with their meshes, materials and movements, made small and simple for port/core/figure.cpp.

`Figures.tree(at)` describes a tree: {"n": name, "p": place, "q": turn, "k": scale, "off", "d": [mesh, [material, ...]], "b": [way of a bone, ...], "o": [...]}.
Meshes and movements lie in one file of numbers:
  mesh       vertices of 22 bytes: place 3 x int16 (of the size of the mesh), normal 3 x int8, colour uint8, u and v uint16, 4 bones uint8, 4 weights uint8; then uint16 corners
  movement   for every moment and object: place 3 x int16 (of the size of the movement), turn 4 x int16, scale 3 x int16 (of 8)
"""
import math
import struct

import animation
import numpy as np
import screens
import ugui
from PIL import Image

MATERIAL, FILTER, RENDERER, SKINNED, TRANSFORM = 21, 33, 23, 137, 4
RATE = 30
TINTED = "face"                             # a material of three colours, given while the app runs


def multiply(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx, aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


def euler(x, y, z):
    """Unity turns around z, then x, then y."""
    x, y, z = (math.radians(v) / 2 for v in (x, y, z))
    return multiply(multiply((0, math.sin(y), 0, math.cos(y)), (math.sin(x), 0, 0, math.cos(x))), (0, 0, math.sin(z), math.cos(z)))


class Figures:
    def __init__(self, out):
        self.out, self.game, self.scene = out, out.game, out.scene
        self.data = bytearray()
        self.meshes, self.mesh_numbers = [], {}
        self.materials, self.material_numbers = [], {}
        self.moves, self.move_numbers = [], {}
        self.textures, self.kinds = {}, {}
        self.picture = None                 # of the material of three colours

    # --- meshes

    def read_mesh(self, at):
        r = self.game.file(at[0]).reader(at[1])
        name = r.string()
        parts = [r.unpack("IIiIII6f") for _ in range(r.unpack("i"))]
        for size in (40, 12):               # shapes that nothing here has
            n = r.unpack("i")
            r.pos += size * n
            if n:
                raise ValueError("nieobsługiwana siatka: " + name)
        if r.unpack("i") or r.unpack("i"):
            raise ValueError("nieobsługiwana siatka: " + name)
        binds = [r.unpack("16f") for _ in range(r.unpack("i"))]
        n = r.unpack("i")
        r.pos += 4 * n + 4                  # sums of the names of the bones
        if r.unpack("4B")[0] or r.unpack("i"):
            raise ValueError("nieobsługiwana siatka: " + name)
        n = r.unpack("i")
        corners = np.frombuffer(r.data, "<u2", n // 2, r.pos)
        r.pos += (n + 3) // 4 * 4
        n = r.unpack("i")
        skin = np.frombuffer(r.data, np.dtype([("w", "<f4", 4), ("b", "<i4", 4)]), n, r.pos)
        r.pos += 32 * n
        r.unpack("I")
        count = r.unpack("I")
        channels = [r.unpack("4B") for _ in range(r.unpack("i"))]
        n = r.unpack("i")
        raw = r.data[r.pos:r.pos + n]
        steps = {}
        for stream, _, _, size in channels:
            steps[stream] = steps.get(stream, 0) + 4 * size
        begin, starts = 0, {}
        for stream in sorted(steps):
            starts[stream] = begin
            begin = begin + steps[stream] * count + 15 & ~15

        def channel(i):
            stream, offset, _, size = channels[i]
            if not size:
                return None
            return np.stack([np.frombuffer(raw, "<f4", 1, starts[stream] + offset + 4 * k + v * steps[stream])[0] for v in range(count) for k in range(size)]).reshape(count, size)

        return name, parts, binds, corners, skin, channel(0), channel(1), channel(3)

    def mesh(self, at, palettes):
        """Number of a mesh whose parts take their colours from the pictures `palettes`: a list of materials, one for each part."""
        key = at, tuple(palettes)
        if key in self.mesh_numbers:
            return self.mesh_numbers[key]
        name, parts, binds, corners, skin, places, normals, uv = self.read_mesh(at)
        size = float(np.abs(places).max()) or 1.0
        v = np.zeros(len(places), np.dtype([("p", "<i2", 3), ("n", "i1", 3), ("c", "u1"), ("uv", "<u2", 2), ("b", "u1", 4), ("w", "u1", 4)]))
        v["p"] = np.round(places / size * 32767)
        if normals is not None:
            v["n"] = np.round(normals / np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-6) * 127)
        if uv is not None:
            v["uv"] = np.round(np.clip(uv, 0, 1) * 65535)
        if len(skin):
            v["b"] = skin["b"]
            w = np.round(skin["w"] * 255)
            w[:, 0] += 255 - w.sum(1)
            v["w"] = w
        colours = []
        lists = []
        for part, palette in zip(parts, palettes):
            first, n, kind = part[0] // 2, part[1], part[2]
            c = corners[first:first + n].reshape(-1, 3)
            if kind:
                raise ValueError("nieobsługiwana siatka: " + name)
            lists.append(c)
            if palette is None or uv is None:
                continue
            image = self.textures[palette]
            # The picture is a table of plain colours: a triangle has the one in its middle.
            h, w = image.shape[:2]
            middle = uv[c].mean(1) % 1
            found = image[np.minimum(((1 - middle[:, 1]) * h).astype(int), h - 1), np.minimum((middle[:, 0] * w).astype(int), w - 1), :3]
            colours.append((c, found))
        table = []
        if colours:
            # Corners between two colours become two corners.
            index = {}
            extra, fresh = [], []
            for c, found in colours:
                n = c.astype(np.int64).copy()
                for t in range(len(c)):
                    colour = tuple(int(x) for x in found[t])
                    if colour not in table:
                        table.append(colour)
                    number = table.index(colour)
                    for k in range(3):
                        old = int(c[t, k])
                        if (old, number) not in index:
                            index[old, number] = len(extra)
                            extra.append(old)
                            fresh.append(number)
                        n[t, k] = index[old, number]
                lists[[id(x) for x in lists].index(id(c))] = n
            if len(table) > 250 or len(extra) > 65535:
                raise ValueError("za dużo kolorów: " + name)
            v = v[extra]
            v["c"] = fresh
        while len(self.data) % 4:
            self.data.append(0)
        entry = {"n": name, "at": len(self.data), "v": len(v), "s": ugui.shorter(size), "t": [len(c) for c in lists]}
        self.data += v.tobytes()
        for c in lists:
            self.data += c.astype("<u2").tobytes()
        if binds:
            entry["b"] = [[round(x, 5) for row in range(3) for x in b[row * 4:row * 4 + 4]] for b in binds]
        if table:
            entry["c"] = ["%02x%02x%02x" % c for c in table]
        self.mesh_numbers[key] = len(self.meshes)
        self.meshes.append(entry)
        return self.mesh_numbers[key]

    # --- materials

    def material(self, at):
        """(number, texture that is a table of colours)"""
        if at in self.material_numbers:
            return self.material_numbers[at]
        r = self.game.file(at[0]).reader(at[1])
        name = r.string()
        shader = self.scene.follow(at[0], ugui.pointer(r))
        r.string(), r.unpack("I"), r.unpack("2B"), r.align(), r.unpack("i")
        for _ in range(r.unpack("i")):
            r.string(), r.string()
        for _ in range(r.unpack("i")):
            r.string()
        textures = {}
        for _ in range(r.unpack("i")):
            key = r.string()
            textures[key] = self.scene.follow(at[0], ugui.pointer(r))
            r.unpack("4f")
        floats = {r.string(): r.unpack("f") for _ in range(r.unpack("i"))}
        colours = {r.string(): r.unpack("4f") for _ in range(r.unpack("i"))}
        texture = textures.get("_MainTex")
        rgb = lambda key: ugui.shorter(colours.get(key, (1, 1, 1, 1))[:3])  # noqa: E731
        out = {"n": name, "c": rgb("_Color"), "h": rgb("_HColor"), "s": rgb("_SColor"), "r": ugui.shorter((floats.get("_RampThreshold", 0.5), floats.get("_RampSmooth", 0.1)))}
        shader_name = self.shader(shader)
        if "Tint" in shader_name:
            out["face"] = 1
            self.picture = texture
            texture = None
        elif "Multiply" in shader_name:
            out["shadow"] = 1
            texture = None
        elif not shader_name.startswith("tcp"):
            out["flat"] = 1                 # not lit
        if texture and texture not in self.textures:
            self.textures[texture] = np.asarray(screens.decoded(*screens.texture_of(self.game, texture)).convert("RGB"))
        self.material_numbers[at] = len(self.materials), texture
        self.materials.append(out)
        return self.material_numbers[at]

    def shader(self, at):
        if at is None or "unity" in at[0]:
            return ""
        if at not in self.kinds:
            f = self.game.file(at[0])
            _, start, size = f.objects[at[1]]
            data = bytes(f.data[start:start + size])
            self.kinds[at] = "tcp" if b"_RampThreshold" in data else next((k for k in ("Melbit Tint", "Particles/Multiply") if k.encode() in data), "other")
            if b"Melbit Tint" in data:
                self.kinds[at] = "Melbit Tint"
        return self.kinds[at]

    # --- trees

    def renderer(self, at, skinned):
        """(whether it is on, materials, mesh, bones)"""
        r = self.game.file(at[0]).reader(at[1])
        ugui.pointer(r)
        on = r.unpack("7B")[0]
        r.align(), r.unpack("2H"), r.unpack("8f")
        materials = [self.scene.follow(at[0], ugui.pointer(r)) for _ in range(r.unpack("i"))]
        if not skinned:
            return on, materials, None, []
        r.unpack("2H")
        for _ in range(3):
            ugui.pointer(r)
        r.unpack("i"), r.unpack("2h"), r.unpack("i"), r.unpack("2B"), r.align()
        mesh = self.scene.follow(at[0], ugui.pointer(r))
        return on, materials, mesh, [ugui.pointer(r)[1] for _ in range(r.unpack("i"))]

    def tree(self, at, skip=lambda name: False):
        """`at`: a transform. Bones are ways from the top."""
        ways = {}

        def walk(p, way):
            for c in self.out.transform((at[0], p))[2]:
                name = way + self.scene.object(at[0], self.out.transform((at[0], c))[0])[0]
                ways[c] = name
                walk(c, name + "/")
        ways[at[1]] = ""
        walk(at[1], "")

        def node(p):
            owner, t, children, _ = self.out.transform((at[0], p))
            name, on, parts = self.scene.object(at[0], owner)
            out = {"n": name, "p": ugui.shorter(t["place"]), "q": [round(x, 5) for x in t["turn"]]}
            if tuple(t["scale"]) != (1, 1, 1):
                out["k"] = ugui.shorter(t["scale"])
            if not on:
                out["off"] = 1
            mesh = None
            for part in parts:
                cls = self.game.file(at[0]).objects[part][0]
                if cls == FILTER:
                    r = self.game.file(at[0]).reader(part)
                    ugui.pointer(r)
                    mesh = self.scene.follow(at[0], ugui.pointer(r))
            for part in parts:
                cls = self.game.file(at[0]).objects[part][0]
                if cls not in (RENDERER, SKINNED):
                    continue
                shown, materials, own, bones = self.renderer((at[0], part), cls == SKINNED)
                mesh = own or mesh
                if not mesh or "unity" in mesh[0]:
                    continue
                known = [self.material(m) if m and "unity" not in m[0] else (-1, None) for m in materials]
                n = len(self.read_parts(mesh))
                known = (known + known[-1:] * n)[:n] if known else [(-1, None)] * n
                out["d"] = [self.mesh(mesh, [k[1] for k in known]), [k[0] for k in known]]
                if not shown:
                    out["d"].append(0)
                if bones:
                    out["b"] = [ways.get(b, "") for b in bones]
            kids = [node(c) for c in children if not skip(self.scene.object(at[0], self.out.transform((at[0], c))[0])[0])]
            if kids:
                out["o"] = kids
            return out

        return node(at[1])

    def read_parts(self, at):
        r = self.game.file(at[0]).reader(at[1])
        r.string()
        return [r.unpack("IIiIII6f") for _ in range(r.unpack("i"))]

    # --- movements

    def movement(self, at, ways):
        """Number of a clip; `ways`: checksum -> way of an object. Also what it says of other things: {way: {property: keys}}."""
        if at in self.move_numbers:
            return self.move_numbers[at]
        r = self.game.file(at[0]).reader(at[1])
        clip, _ = animation.clip(r, ways, True)
        count = max(2, round(clip["l"] * RATE) + 1)
        tracks = {}
        for way, what, keys in clip["k"]:
            if way:
                tracks.setdefault(way, {})[what] = keys
        names = sorted(tracks)
        moments = clip["b"] + np.arange(count) * clip["l"] / (count - 1)
        table = np.zeros((count, len(names), 10))
        table[:, :, 6] = 1
        table[:, :, 7:] = 1
        has = []

        def sample(keys):
            times = np.array([k[0] for k in keys])
            values = np.array([k[1:] for k in keys], float)
            i = np.clip(np.searchsorted(times, moments + 1e-6, "right") - 1, 0, len(keys) - 1)
            t = np.maximum(moments - times[i], 0)
            a, b, c, d = values[i].T
            return ((a * t + b) * t + c) * t + d

        for n, name in enumerate(names):
            have = tracks[name]
            flags = 0
            for k, axis in enumerate("xyz"):
                if "m_LocalPosition." + axis in have:
                    table[:, n, k] = sample(have["m_LocalPosition." + axis])
                    flags |= 1
                if "scale." + axis in have:
                    table[:, n, 7 + k] = sample(have["scale." + axis])
                    flags |= 4
            if "rotation.x" in have:
                q = np.stack([sample(have["rotation." + a]) for a in "xyzw"], 1)
                flags |= 2
            elif "euler.x" in have:
                q = np.array([euler(*v) for v in np.stack([sample(have["euler." + a]) for a in "xyz"], 1)])
                flags |= 2
            else:
                q = None
            if q is not None:
                q /= np.linalg.norm(q, axis=1, keepdims=True)
                for i in range(1, len(q)):
                    if (q[i] * q[i - 1]).sum() < 0:
                        q[i] = -q[i]
                table[:, n, 3:7] = q
            has.append(flags)
        size = float(np.abs(table[:, :, :3]).max()) or 1.0
        table[:, :, :3] *= 32767 / size
        table[:, :, 3:7] *= 32767
        table[:, :, 7:] = np.clip(table[:, :, 7:] * 4096, -32767, 32767)
        while len(self.data) % 4:
            self.data.append(0)
        entry = {"n": self.game.file(at[0]).reader(at[1]).string(), "at": len(self.data), "f": count, "l": clip["l"], "r": clip["r"], "s": ugui.shorter(size), "w": names, "h": has}
        self.data += np.round(table).astype("<i2").tobytes()
        self.move_numbers[at] = len(self.moves)
        self.moves.append(entry)
        return self.move_numbers[at]
