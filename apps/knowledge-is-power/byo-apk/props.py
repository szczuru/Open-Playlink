"""The things the camera puts on a player's face: hats, moustaches, backgrounds and make-up.

Every character gets one file made of plain triangles in the space of the head model of the
original (the nose bridge is the origin, 1 is about the height of a face). `face.bin` holds
what finds the face: the detector and the 68-point model that come with the app.
"""
import re
import struct

import numpy as np

import unity

TRANSFORM, MESH_RENDERER, MESH_FILTER, SKINNED = 4, 23, 33, 137
SCENE = "sharedassets1.assets"
# FaceVisibility of the original: which prefabs a character wears and where they are fixed.
NOSE_BRIDGE, NOSE_TIP, NOSE_BASE, MOUSTACHE, BACKGROUND = 27, 30, 33, 209, 255
WORN = {
    "hotdog": (("HotDog", NOSE_BRIDGE), ("HotDogBackground", BACKGROUND), ("MouthBulge_HotDog", NOSE_BASE), ("HotDogMoustache", MOUSTACHE)),
    "mountaineer": (("MountaineerHat", NOSE_BRIDGE), ("MoutaineerMoustache", MOUSTACHE), ("MountaineerMask", NOSE_BRIDGE)),
    "spaceman": (("SpaceHelmet", NOSE_BRIDGE), ("SpacemanBackground", BACKGROUND), ("MouthBulge_Spaceman", NOSE_BASE), ("SpacemanMoustache", MOUSTACHE)),
    "scientist": (("ScientistHead", NOSE_BRIDGE), ("ScientistNose", NOSE_TIP), ("MouthBulge_Scientist", NOSE_BASE), ("ScientistBackground", BACKGROUND)),
    "wizard": (("WizardHat", NOSE_BRIDGE), ("WizardMoustache", MOUSTACHE)),
    "cowgirl": (("CowgirlHat", NOSE_BRIDGE),),
    "princess": (("PrincessHat", NOSE_BRIDGE),),
    "skulllady": (("LoverHair", NOSE_BRIDGE), ("LoverGlasses", NOSE_BRIDGE)),
}
MORPH = {"hotdog": 0.3, "spaceman": 0.3, "scientist": 0.6}      # strength of the bigger mouth
PAINT = {"scientist": 0.4, "cowgirl": 0.2}      # how much of the make-up covers the skin instead of tinting it
# What a part does to the picture, by the shader of its material.
HIDE, SOLID, CUTOUT, BLEND, MAKEUP, BULGE = range(6)
UNLIT, TWO_SIDED, GLASS = 1, 2, 4
SHADERS = {
    "1f2e935a6f": (SOLID, 0), "60af11d209": (BLEND, TWO_SIDED), "3668bc0581": (CUTOUT, TWO_SIDED),
    "f6a6d37672": (BLEND, UNLIT | TWO_SIDED), "e75727d955": (BLEND, UNLIT | TWO_SIDED),
    "cca0549ac3": (BLEND, GLASS), "4301d40f4f": (BLEND, 0),
    "a5660bf929": (MAKEUP, UNLIT | TWO_SIDED), "a2f35f157e": (MAKEUP, UNLIT | TWO_SIDED), "4fcf474f76": (MAKEUP, UNLIT | TWO_SIDED),
    "f1e827495f": (BULGE, UNLIT | TWO_SIDED), "eeaeae0a66": (BULGE, UNLIT | TWO_SIDED),
}


def read_mesh(r):
    """Vertices (positions, normals, texture coordinates), triangles of every material, bones."""
    name = r.string()
    subs = [r.unpack("IIiIII6f") for _ in range(r.unpack("i"))]
    for _ in range(4):
        if r.unpack("i"):
            raise ValueError("siatka %s: nieobsługiwane kształty" % name)
    n = r.unpack("i")
    bind = np.frombuffer(r.data, "<f4", 16 * n, r.pos).reshape(n, 4, 4).astype("f8")
    r.pos += 64 * n
    n = r.unpack("i")
    r.pos += 4 * n + 4 + 4
    index = "<u4" if r.unpack("i") else "<u2"
    indices = np.frombuffer(r.blob(), index)
    n = r.unpack("i")
    skin = np.frombuffer(r.data, np.dtype([("w", "<f4", 4), ("b", "<i4", 4)]), n, r.pos)
    r.pos += 32 * n
    r.unpack("i")
    count = r.unpack("i")
    channels = [r.unpack("4B") for _ in range(r.unpack("i"))]
    data = r.blob()
    kinds = {0: ("<f4", 4), 1: ("<f2", 2), 2: ("u1", 1)}
    size = {}
    for stream, offset, fmt, width in channels:
        if width:
            size[stream] = max(size.get(stream, 0), offset + kinds[fmt][1] * width)
    base, at = {}, 0
    for stream in sorted(size):
        size[stream] = (size[stream] + 3) & ~3
        base[stream] = at
        at = (at + size[stream] * count + 15) & ~15

    def channel(i, width):
        if i >= len(channels) or not channels[i][3]:
            return np.zeros((count, width))
        stream, offset, fmt, have = channels[i]
        kind, step = kinds[fmt]
        return np.ndarray((count, have), kind, data, base[stream] + offset, (size[stream], step))[:, :width].astype("f8")

    width = indices.itemsize
    faces = [indices[s[0] // width:s[0] // width + s[1]].reshape(-1, 3).astype("i4") + s[3] for s in subs]
    return channel(0, 3), channel(1, 3), channel(3, 2), faces, bind, skin


def sphere():
    """The built-in sphere, only used to hide things behind a head."""
    rows, cols = 10, 16
    a, b = np.meshgrid(np.linspace(0, np.pi, rows + 1), np.linspace(0, 2 * np.pi, cols + 1), indexing="ij")
    n = np.stack([np.sin(a) * np.cos(b), np.cos(a), np.sin(a) * np.sin(b)], -1).reshape(-1, 3)
    i = (np.arange(rows)[:, None] * (cols + 1) + np.arange(cols)).ravel()
    faces = np.concatenate([np.stack([i, i + 1, i + cols + 1], 1), np.stack([i + 1, i + cols + 2, i + cols + 1], 1)])
    return n * 0.5, n, np.zeros((len(n), 2)), [faces], np.zeros((0, 4, 4)), []


def quad():
    p = np.array([(-0.5, -0.5, 0), (0.5, -0.5, 0), (-0.5, 0.5, 0), (0.5, 0.5, 0)], "f8")
    return p, np.tile([0.0, 0.0, -1.0], (4, 1)), p[:, :2] + 0.5, [np.array([(0, 3, 1), (3, 0, 2)])], np.zeros((0, 4, 4)), []


BUILT_IN = {10207: sphere, 10210: quad}


def matrix(q, p, s):
    x, y, z, w = q
    m = np.eye(4)
    m[:3, :3] = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                          [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                          [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]) * s
    m[:3, 3] = p
    return m


class Objects:
    """Game objects of one file with their transforms in three dimensions."""

    def __init__(self, game, name):
        self.game, self.file = game, game.file(name)
        self.parts, self.names, self.active = {}, {}, {}
        for p in self.file.of_class(unity.GAME_OBJECT):
            r = self.file.reader(p)
            self.parts[p] = [r.unpack("iq")[1] for _ in range(r.unpack("i"))]
            r.unpack("i")
            self.names[p] = r.string()
            r.unpack("H")
            self.active[p] = bool(r.unpack("B"))
        self.local, self.owner, self.parent, self.children = {}, {}, {}, {}
        for p in self.file.of_class(TRANSFORM):
            r = self.file.reader(p)
            self.owner[p] = r.unpack("iq")[1]
            v = r.unpack("10f")
            self.local[p] = matrix(v[:4], v[4:7], v[7:])
            self.children[p] = [r.unpack("iq")[1] for _ in range(r.unpack("i"))]
            self.parent[p] = r.unpack("iq")[1]

    def root(self, name):
        return next(t for t, o in self.owner.items() if self.names[o] == name and not self.parent[t])

    def world(self, t):
        m = self.local[t]
        while self.parent[t] in self.local:
            t = self.parent[t]
            m = self.local[t] @ m
        return m

    def visible(self, t):
        if self.active[self.owner[t]]:
            yield t
            for c in self.children[t]:
                yield from self.visible(c)


def material(r):
    out = {"name": r.string(), "shader": r.unpack("iq")}
    r.string()
    r.pos += 4 + 2
    r.align()
    r.unpack("i")
    for _ in range(r.unpack("i")):
        r.string(), r.string()
    for _ in range(r.unpack("i")):
        r.string()
    out["textures"] = {r.string(): (r.unpack("iq"), r.unpack("4f")) for _ in range(r.unpack("i"))}
    out["numbers"] = {r.string(): r.unpack("f") for _ in range(r.unpack("i"))}
    out["colours"] = {r.string(): r.unpack("4f") for _ in range(r.unpack("i"))}
    return out


class Exporter:
    def __init__(self, game, scripts):
        self.game, self.objects, self.scripts = game, Objects(game, SCENE), scripts
        self.file = self.objects.file
        self.textures = {}      # path id -> file name
        self.landmarks = self.head()

    def head(self):
        """Landmark number -> its place on the head model."""
        level, out = Objects(self.game, "level1"), {}
        for t, o in level.owner.items():
            for p in level.parts[o]:
                if level.file.objects[p][0] == unity.BEHAVIOUR:
                    r = level.file.reader(p)
                    r.pos = 16
                    if self.scripts.get(r.unpack("iq")[1]) == "LandmarkPlace":
                        r.string()
                        out[r.unpack("i")] = level.local[t][:3, 3]
        if not set(range(68)) - {7, 9} <= set(out) | set(range(17)):
            raise ValueError("model głowy bez punktów twarzy")
        return out

    def renderer(self, path_id, skinned):
        r = self.file.reader(path_id)
        r.pos = 12
        enabled = r.unpack("B")
        r.pos = 56
        materials = [r.unpack("iq")[1] for _ in range(r.unpack("i"))]
        if not skinned:
            return enabled, materials, None, []
        r.pos += 4 + 3 * 12 + 8 + 4 + 4
        mesh = r.unpack("iq")
        return enabled, materials, mesh, [r.unpack("iq")[1] for _ in range(r.unpack("i"))]

    def look(self, path_id):
        m = material(self.file.reader(path_id))
        file_id, shader = m["shader"]
        guid = self.file.externals[file_id - 1].rsplit("/", 1)[-1][:10] if file_id else ""
        if m["name"] == "RobHead_Head":
            return HIDE, UNLIT | TWO_SIDED, -1, (1, 1, 1, 1), (1, 1, 0, 0), 0.0
        kind, flags = SHADERS.get(guid, (SOLID, UNLIT if m["name"].endswith("_Base") else 0))
        if kind == SOLID and m["numbers"].get("_Mode") == 1:       # the standard shader as "cutout"
            kind = CUTOUT
        colour = m["colours"].get("_Color", (1, 1, 1, 1))
        if flags & GLASS:
            colour = tuple(3 * c for c in m["colours"]["_ColourInternal"][:3]) + (1,)
        (tex_file, texture), scale = m["textures"].get("_MainTex", ((0, 0), (1, 1, 0, 0)))
        if texture and not tex_file:
            self.textures.setdefault(texture, "ar_%d" % len(self.textures))
        else:
            texture = -1
        if kind == MAKEUP and m["name"] == "ScientistMask":
            colour = m["colours"]["_Colour"]
        return kind, flags, texture, colour, scale, m["numbers"].get("_Cutoff", 0.5)

    def bones(self, t):
        """Bone transform -> landmark that moves it (FaceMaskMover)."""
        out = {}
        for p in self.objects.parts[self.objects.owner[t]]:
            if self.file.objects[p][0] != unity.BEHAVIOUR:
                continue
            r = self.file.reader(p)
            r.pos = 16
            if self.scripts.get(r.unpack("iq")[1]) != "FaceMaskMover":
                continue
            r.string()
            for _ in range(r.unpack("i")):
                r.string()
                landmark = r.unpack("i")
                out[r.unpack("iq")[1]] = landmark
        return out

    def parts(self, prefab, anchor):
        o, movers = self.objects, {}
        root = o.root(prefab)
        inverse = np.eye(4)
        if anchor == BACKGROUND:        # stands 5 in front of the camera; the head space looks at the camera from 2.5
            inverse[:3, 3] = (0, 0, -2.5)
        for t in o.visible(root):
            movers.update(self.bones(t))
        for t in o.visible(root):
            own = o.parts[o.owner[t]]
            kinds = {self.file.objects[p][0]: p for p in own}
            if SKINNED in kinds:
                enabled, materials, mesh, bones = self.renderer(kinds[SKINNED], True)
            elif MESH_RENDERER in kinds and MESH_FILTER in kinds:
                enabled, materials, _, bones = self.renderer(kinds[MESH_RENDERER], False)
                r = self.file.reader(kinds[MESH_FILTER])
                r.pos = 12
                mesh = r.unpack("iq")
            else:
                continue
            if not enabled or not mesh[1] or (mesh[0] and mesh[1] not in BUILT_IN):
                continue
            pos, normal, uv, faces, bind, skin = BUILT_IN[mesh[1]]() if mesh[0] else read_mesh(self.file.reader(mesh[1]))
            moved = []
            if bones and len(skin):
                places = [inverse @ o.world(b) for b in bones]
                for m, b in zip(places, bones):
                    if b in movers:         # the original puts these right on the points of the face
                        m[:3, 3] = self.landmarks[movers[b]]
                each = np.stack(places) @ bind
                m = np.einsum("vk,vkij->vij", skin["w"].astype("f8"), each[skin["b"]])
                landmark = np.array([movers.get(b, 255) for b in bones])[skin["b"]]
                if (landmark != 255).any():
                    moved = (np.where(skin["w"] > 0, landmark, 255), skin["w"])
            else:
                m = np.broadcast_to(inverse @ o.world(t), (len(pos), 4, 4))
            pos = np.einsum("vij,vj->vi", m[:, :3, :3], pos) + m[:, :3, 3]
            normal = np.einsum("vij,vj->vi", np.linalg.inv(m[:, :3, :3]).transpose(0, 2, 1), normal)
            normal /= np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-9)
            turned = np.linalg.det(m[0, :3, :3]) < 0
            for i, tri in enumerate(faces):
                if not len(tri) or not materials:
                    continue
                kind, flags, texture, colour, scale, cutoff = self.look(materials[min(i, len(materials) - 1)])
                yield dict(anchor=anchor, kind=kind, flags=flags, texture=texture, colour=colour, cutoff=cutoff, pos=pos, normal=normal,
                           uv=uv * scale[:2] + scale[2:], faces=tri[:, ::-1] if turned else tri, moved=moved)

    def character(self, avatar):
        parts = [p for prefab, anchor in WORN[avatar] for p in self.parts(prefab, anchor)]
        used = sorted({p["texture"] for p in parts} - {-1})
        out = [struct.pack("<4s2fI", b"KAR1", MORPH.get(avatar, 0.0), PAINT.get(avatar, 0.0), len(used))]
        for t in used:
            name = self.textures[t].encode()
            out.append(struct.pack("<B", len(name)) + name)
        out.append(struct.pack("<I", len(parts)))
        for p in parts:
            need, faces = np.unique(p["faces"], return_inverse=True)
            if len(need) > 65535:
                raise ValueError("za duża siatka")
            out.append(struct.pack("<4Bi5f2I", p["anchor"], p["kind"], p["flags"], len(p["moved"]) > 0,
                                   used.index(p["texture"]) if p["texture"] != -1 else -1, *p["colour"], p["cutoff"], len(need), faces.size))
            v = np.zeros(len(need), np.dtype([("p", "<f4", 3), ("uv", "<f4", 2), ("n", "i1", 4)]))
            v["p"], v["uv"] = p["pos"][need], p["uv"][need]
            v["uv"][:, 1] = 1 - v["uv"][:, 1]           # pictures start at the top
            v["n"][:, :3] = np.round(p["normal"][need] * 127)
            out.append(v.tobytes())
            if len(p["moved"]):
                out.append(p["moved"][0][need].astype("u1").tobytes() + np.round(p["moved"][1][need] * 255).astype("u1").tobytes())
            out.append(faces.astype("<u2").tobytes())
        return b"".join(out)


def numbers(data):
    """All integers of a dlib file: a byte with the sign and the length, then the value."""
    data = np.frombuffer(data, "u1")
    padded = np.append(data, np.zeros(16, "u1"))
    starts, at, step = [], 0, 1 << 19
    while at < len(data):       # follow the chain of lengths by doubling
        piece = data[at:at + step + 16]
        end = min(step, len(piece))
        jump = np.append(np.minimum(np.arange(len(piece)) + 1 + (piece & 15), len(piece)), len(piece)).astype("i4")
        first, found = jump, np.zeros(1, "i4")
        while found[-1] < end:
            found = np.concatenate([found, jump[found]])
            jump = jump[jump]
        found = found[found < end]
        starts.append(found.astype("i8") + at)
        at += int(first[found[-1]])
    starts = np.concatenate(starts)
    length = data[starts] & 15
    out = np.zeros(len(starts), "i8")
    for k in range(int(length.max())):
        out |= np.where(length > k, padded[starts + 1 + k].astype("i8") << (8 * k), 0)
    return np.where(data[starts] & 128, -out, out)


def face_model(data):
    """The 68-point model with its leaves rounded to 8 bits: 4 MB instead of 25."""
    v = numbers(data)

    def reals(at, count):
        a = v[at:at + 2 * count].reshape(count, 2)
        return a[:, 0] * np.exp2(a[:, 1].astype("f8"))

    if v[0] != 1 or tuple(abs(v[1:3])) != (136, 1):
        raise ValueError("nieznany model twarzy")
    out = [reals(3, 136).astype("<f4").tobytes()]
    at = 3 + 272
    cascades, at = int(v[at]), at + 1
    trees = int(v[at])
    # split count, 3 splits of (pixel, pixel, threshold), leaf count, 4 leaves of (size, size, 136 values)
    tree = 1 + 3 * 4 + 1 + 4 * (2 + 272)
    body = []
    for _ in range(cascades):
        if v[at] != trees:
            raise ValueError("nieznany model twarzy")
        block = v[at + 1:at + 1 + trees * tree].reshape(trees, tree)
        if (block[:, 0] != 3).any() or (block[:, 13] != 4).any():
            raise ValueError("nieznany model twarzy")
        split = block[:, 1:13].reshape(trees, 3, 4)
        leaves = block[:, 14:].reshape(trees, 4, 274)[:, :, 2:].reshape(trees, 4, 136, 2)
        leaves = leaves[..., 0] * np.exp2(leaves[..., 1].astype("f8"))
        scale = np.maximum(np.abs(leaves).max(axis=(1, 2)) / 127, 1e-12)
        t = np.zeros(trees, np.dtype([("pixels", "<u2", 6), ("limits", "<f4", 3), ("scale", "<f4"), ("leaves", "i1", (4, 136))]))
        t["pixels"] = split[:, :, :2].reshape(trees, 6)
        t["limits"] = split[:, :, 2] * np.exp2(split[:, :, 3].astype("f8"))
        t["scale"], t["leaves"] = scale, np.round(leaves / scale[:, None, None])
        body.append(t.tobytes())
        at += 1 + trees * tree
    if v[at] != cascades:
        raise ValueError("nieznany model twarzy")
    at += 1
    anchors = []
    for _ in range(cascades):
        n = int(v[at])
        anchors.append(v[at + 1:at + 1 + n])
        at += 1 + n
    if v[at] != cascades:
        raise ValueError("nieznany model twarzy")
    at += 1
    deltas = []
    for _ in range(cascades):
        n = int(v[at])
        deltas.append(reals(at + 1, 2 * n))
        at += 1 + 4 * n
    pixels = len(anchors[0])
    out.insert(0, struct.pack("<3I", cascades, trees, pixels))
    for a, d, b in zip(anchors, deltas, body):
        p = np.zeros(pixels, np.dtype([("at", "<f4", 2), ("near", "<u4")]))
        p["near"], p["at"] = a, d.reshape(-1, 2)
        out += [p.tobytes(), b]
    return b"".join(out)


def face_detector(xml):
    """OpenCV cascade with local binary patterns (32x32) as plain numbers."""
    text = re.sub(r"<!--.*?-->", "", xml.decode("utf-8"), flags=re.S)
    rects = [tuple(map(int, m.split())) for m in re.findall(r"<rect>\s*([^<]+?)\s*</rect>", text)]
    stages, out = text[text.index("<stages>"):text.index("</stages>")].split("<maxWeakCount>")[1:], []
    for s in stages:
        limit = float(re.search(r"<stageThreshold>\s*([^<\s]+)", s).group(1))
        nodes = [m.split() for m in re.findall(r"<internalNodes>\s*([^<]+?)\s*</internalNodes>", s)]
        leaves = [m.split() for m in re.findall(r"<leafValues>\s*([^<]+?)\s*</leafValues>", s)]
        out.append(struct.pack("<fI", limit, len(nodes)))
        for node, leaf in zip(nodes, leaves):
            out.append(struct.pack("<4B8i2f", *rects[int(node[2])], *map(int, node[3:11]), float(leaf[0]), float(leaf[1])))
    return struct.pack("<I", len(stages)) + b"".join(out)


def face_file(archive, landmarks):
    """Everything that finds a face: head model, detector, 68-point model."""
    cascade = next(n for n in archive.namelist() if n.startswith("assets/FaceDetectionData/Cascades/") and "_Left" not in n and "_Right" not in n)
    places = b"".join(struct.pack("<i3f", k, *v) for k, v in sorted(landmarks.items()))
    detector = face_detector(archive.read(cascade))
    return b"".join([b"KFD1", struct.pack("<I", len(landmarks)), places, struct.pack("<I", len(detector)), detector,
                     face_model(archive.read("assets/sp_human_face_68_for_mobile.dat"))])


def picture(textures, reader):
    """A texture, not larger than the camera picture needs."""
    from PIL import Image
    _, w, h, fmt, data = unity.read_texture(reader)
    image = textures.decode(w, h, fmt, data)
    limit = 512
    if max(w, h) > limit:
        k = limit / max(w, h)
        image = np.asarray(Image.fromarray(image).resize((max(1, round(w * k)), max(1, round(h * k))), Image.BOX))
    return textures.png(image)


def export(game, archive, textures, scripts):
    """(path, bytes, role) of every file."""
    e = Exporter(game, scripts)
    yield "ar/face.bin", face_file(archive, e.landmarks), "camera"
    for avatar in WORN:
        yield "ar/%s.bin" % avatar, e.character(avatar), "camera"
    f = game.file(SCENE)
    for path_id, name in e.textures.items():
        yield "tex/%s.png" % name, picture(textures, f.reader(path_id)), "camera"
