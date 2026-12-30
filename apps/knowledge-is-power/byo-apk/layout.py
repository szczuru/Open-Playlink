"""Reads the screens of the app (NGUI widgets of the main scene) as plain trees with resolved anchors."""
import math
import struct

import unity

TRANSFORM, SCRIPT = 4, 115
WIDTH, HEIGHT = 2048.0, 1152.0          # GUI units of a 16:9 screen
WIDGETS = {"UIWidget", "UISprite", "UITexture", "UILabel", "UI2DSprite"}


class Node:
    def __init__(self):
        self.name, self.active, self.parent, self.children = "", True, None, []
        self.pos, self.rot, self.scale = [0.0, 0.0], 0.0, (1.0, 1.0)
        self.kind, self.colour, self.pivot, self.w, self.h, self.depth = None, None, 4, 0, 0, 0
        self.anchors, self.keep_aspect, self.aspect = [], 0, 1.0
        self.panel, self.clip = None, None
        self.scripts, self.data = [], {}

    def path(self):
        return (self.parent.path() + "/" if self.parent else "") + self.name

    def walk(self):
        yield self
        for c in self.children:
            yield from c.walk()

    def find(self, name):
        return next((n for n in self.walk() if n.name == name), None)


def script_names(game):
    out, f = {}, game.file("globalgamemanagers.assets")
    for p in f.of_class(SCRIPT):
        r = f.reader(p)
        r.string()
        r.unpack("i")
        r.pos += 16
        out[p] = r.string()
    return out


class Scene:
    def __init__(self, game, name="level1"):
        self.game, self.file, self.nodes = game, game.file(name), {}
        self.transforms, self.behaviours = {}, {}
        # The sequel has a newer NGUI: the material belongs to every widget, panels have two more fields.
        self.newer = b"\0generateUV2\0" in game.raw("Managed/Metadata/global-metadata.dat")
        names, f = script_names(game), self.file
        objects = {}
        for p in f.of_class(unity.GAME_OBJECT):
            r = f.reader(p)
            r.pos = 4 + 12 * r.unpack("i") + 4
            objects[p] = (r.string(), bool((r.unpack("H"), r.unpack("B"))[1]))
        parents = {}
        for p in f.of_class(TRANSFORM):
            r = f.reader(p)
            owner = r.unpack("iq")[1]
            v = r.unpack("10f")
            kids = [r.unpack("iq")[1] for _ in range(r.unpack("i"))]
            n = Node()
            n.name, n.active = objects[owner]
            n.pos, n.scale = [v[4], v[5]], (v[7], v[8])
            n.rot = math.degrees(math.atan2(2 * (v[3] * v[2] + v[0] * v[1]), 1 - 2 * (v[1] ** 2 + v[2] ** 2)))
            n.kids = kids
            n.flip = v[1]
            self.transforms[p], self.nodes[owner] = n, n
        for n in self.transforms.values():
            n.children = [self.transforms[k] for k in n.kids if k in self.transforms]
            for c in n.children:
                c.parent = n
        for p in f.of_class(unity.BEHAVIOUR):
            r = f.reader(p)
            owner = r.unpack("iq")[1]
            enabled = r.unpack("B")
            r.align()
            file_id, script = r.unpack("iq")
            r.string()
            cls = names.get(script) if file_id and "globalgamemanagers.assets" in f.externals[file_id - 1] else None
            n = self.nodes.get(owner)
            if n is None or cls is None:
                continue
            self.behaviours[p] = (cls, n, r.data[r.pos:])
            n.scripts.append((cls, p))
            if cls in WIDGETS:
                self.widget(n, cls, r, enabled)
            elif cls == "UIPanel":
                self.panel(n, r)
            elif cls == "ConstantLocalisedLabel":
                r.unpack("i")
                n.data["id"] = r.string()

    def rect(self, r):
        out = [r.unpack("iqfi")[1:] for _ in range(4)]     # left, right, bottom, top: (transform, relative, absolute)
        r.unpack("i")
        return out if any(a[0] for a in out) else []

    def widget(self, n, cls, r, enabled):
        n.anchors, n.kind = self.rect(r), cls if enabled else "UIWidget"
        n.colour = r.unpack("4f")
        n.pivot, n.w, n.h, n.depth = r.unpack("4i")
        material = self.ref(r) if self.newer else None
        r.unpack("2i")
        n.keep_aspect, n.aspect = r.unpack("if")
        d = n.data
        if cls in ("UISprite", "UITexture"):
            d["type"], d["dir"], d["fill"], d["invert"], d["flip"], d["gradient"] = r.unpack("iifiii")
            d["top"], d["bottom"] = r.unpack("4f"), r.unpack("4f")
            r.pos += 4 * 4
            d["tangent"] = (r.unpack("i"), *r.unpack("4f"))
            d["radius"], d["fidelity"], d["sides"], d["inner"], d["outer"], d["box"], d["cx"], d["cy"] = r.unpack("3i2fi2f")
            r.pos += 8 * 4
            if cls == "UISprite":
                d["atlas"], d["sprite"], d["centre"] = self.ref(r), r.string(), r.unpack("i")
            else:
                d["uv"] = r.unpack("4f")
                d["texture"] = self.ref(r)
                d["material"] = material if self.newer else self.ref(r)
                d["shader"] = self.ref(r)
                d["border"] = r.unpack("4f")
        elif cls == "UILabel":
            r.unpack("i")
            d["font"], _ = self.ref(r), self.ref(r)
            d["text"] = r.string()
            d["size"], d["style"], d["align"], _, d["lines"], d["effect"] = r.unpack("6i")
            d["effect_colour"] = r.unpack("4f")
            r.unpack("i")
            d["effect_distance"] = r.unpack("2f")
            d["overflow"] = r.unpack("i")
            r.pos += 4 + (0 if self.newer else 12) + 4 + 32
            d["spacing"] = r.unpack("2i")

    def panel(self, n, r):
        n.anchors = self.rect(r)
        tail = r.data[r.pos:]
        alpha_at = 8 * 4 + 4 + (8 if self.newer else 0)        # flags, render queue, clip texture
        n.panel_alpha, clipping = struct.unpack_from("<fi", tail, alpha_at + 12 - 0)
        n.data["clipping"] = clipping
        x, y, w, h, sx, sy = struct.unpack_from("<6f", tail, alpha_at + 20)
        n.panel = struct.unpack_from("<i", tail, alpha_at + 44)[0]
        n.clip = (x, y, w, h)

    def ref(self, r):
        file_id, path_id = r.unpack("iq")
        if not path_id:
            return None
        return (self.file.externals[file_id - 1].rsplit("/", 1)[-1] if file_id else "level1", path_id)

    # ---- geometry ----------------------------------------------------------------------------------------------
    def resolve(self, root):
        """Applies the anchors of everything below `root`, which fills the screen."""
        for n in root.walk():
            n.world = self.matrix(n)
            if n.anchors:
                self.anchor(n)
                n.world = self.matrix(n)

    @staticmethod
    def matrix(n):
        a = math.radians(n.rot)
        c, s = math.cos(a), math.sin(a)
        local = (c * n.scale[0], s * n.scale[0], -s * n.scale[1], c * n.scale[1], n.pos[0], n.pos[1])
        return multiply(n.parent.world, local) if n.parent is not None and hasattr(n.parent, "world") else local

    @staticmethod
    def box(n):
        """Local rectangle (left, bottom, right, top)."""
        if n.kind:
            px, py = (n.pivot % 3) / 2, 1 - (n.pivot // 3) / 2
            return -px * n.w, -py * n.h, (1 - px) * n.w, (1 - py) * n.h
        if n.panel is not None and n.data.get("clipping"):
            x, y, w, h = n.clip
            return x - w / 2, y - h / 2, x + w / 2, y + h / 2
        if n.panel is not None:
            return -WIDTH / 2, -HEIGHT / 2, WIDTH / 2, HEIGHT / 2
        return 0.0, 0.0, 0.0, 0.0

    def anchor(self, n):
        inverse = invert(n.parent.world)
        old = self.box(n)
        c, s = math.cos(math.radians(n.rot)), math.sin(math.radians(n.rot))
        sides = [n.pos[0] + old[0] * n.scale[0], n.pos[0] + old[2] * n.scale[0], n.pos[1] + old[1] * n.scale[1], n.pos[1] + old[3] * n.scale[1]]
        for i, (target, relative, absolute) in enumerate(n.anchors):
            t = self.transforms.get(target)
            if t is None:
                continue
            if not hasattr(t, "world"):
                t.world = self.matrix(t)
            l, b, r, u = self.box(t)
            if i < 2:
                p = apply(t.world, l + (r - l) * relative, (b + u) / 2)
                sides[i] = apply(inverse, *p)[0] + absolute
            else:
                p = apply(t.world, (l + r) / 2, b + (u - b) * relative)
                sides[i] = apply(inverse, *p)[1] + absolute
        w, h = sides[1] - sides[0], sides[3] - sides[2]
        if n.keep_aspect == 1 and n.aspect:       # based on width
            h = w / n.aspect
        elif n.keep_aspect == 2:
            w = h * n.aspect
        cx, cy = (sides[0] + sides[1]) / 2, (sides[2] + sides[3]) / 2
        if n.kind:
            n.w, n.h = max(w, 2), max(h, 2)
            px, py = (n.pivot % 3) / 2 - 0.5, 0.5 - (n.pivot // 3) / 2
            n.pos = [cx + px * n.w, cy + py * n.h]
        elif n.clip:
            n.clip = (cx - n.pos[0], cy - n.pos[1], w, h)


def multiply(p, q):
    return (p[0] * q[0] + p[2] * q[1], p[1] * q[0] + p[3] * q[1], p[0] * q[2] + p[2] * q[3], p[1] * q[2] + p[3] * q[3],
            p[0] * q[4] + p[2] * q[5] + p[4], p[1] * q[4] + p[3] * q[5] + p[5])


def apply(m, x, y):
    return m[0] * x + m[2] * y + m[4], m[1] * x + m[3] * y + m[5]


def invert(m):
    d = m[0] * m[3] - m[1] * m[2] or 1e-9
    a, b, c, e = m[3] / d, -m[1] / d, -m[2] / d, m[0] / d
    return a, b, c, e, -(a * m[4] + c * m[5]), -(b * m[4] + e * m[5])
