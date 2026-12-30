"""Screens made with Unity's own UI (uGUI): reads the tree of objects of a scene and writes it for shared/core/ugui.cpp.

A node is {"n": name, "a": anchors, "p": position, "s": size, "v": pivot, ...}; numbers equal to the usual ones are left out.
"""
import math

TRANSFORM, BEHAVIOUR, SCRIPT, SPRITE, RECT, GROUP = 4, 114, 115, 213, 224, 225


def pointer(r):
    return r.unpack("iq")


def flag(r):
    v = r.unpack("B")
    r.align()
    return bool(v)


def shorter(v):
    """Numbers as they were typed, not as a float keeps them."""
    if isinstance(v, (tuple, list)):
        return [shorter(x) for x in v]
    v = float("%.6g" % v) if abs(v) > 1e-4 else 0.0
    return int(v) if v == int(v) else v


def colour(c):
    return "%02x%02x%02x%02x" % tuple(max(0, min(255, int(x * 255 + 0.5))) for x in c)


class Scene:
    """A file with objects, and what the pointers in it mean."""

    def __init__(self, game, name):
        self.game, self.name, self.file = game, name, game.file(name)
        self.scripts = {}

    def follow(self, base, link):
        """(name of the file, number) of what a pointer in the file `base` means; None when empty."""
        file_id, path = link
        if not path:
            return None
        return (base if file_id == 0 else self.game.file(base).externals[file_id - 1].split("/")[-1], path)

    def script(self, base, path):
        """(name of the class, object, whether it is on, reader of its fields)"""
        r = self.game.file(base).reader(path)
        owner, on = pointer(r), flag(r)
        at = self.follow(base, pointer(r))
        r.string()
        if at is None:
            return None, owner[1], on, r
        if at not in self.scripts:
            s = self.game.file(at[0]).reader(at[1])
            s.string()
            s.unpack("i")
            s.pos += 16
            self.scripts[at] = s.string()
        return self.scripts[at], owner[1], on, r

    def object(self, base, path):
        """(name, whether it is on, its parts)"""
        r = self.game.file(base).reader(path)
        parts = [pointer(r)[1] for _ in range(r.unpack("i"))]
        r.unpack("I")
        name = r.string()
        r.unpack("H")
        return name, bool(r.unpack("B")), parts


def transform(r, rect):
    """(object, values, children, parent)"""
    owner = pointer(r)[1]
    out = {"turn": r.unpack("4f"), "place": r.unpack("3f"), "scale": r.unpack("3f")}
    children = [pointer(r)[1] for _ in range(r.unpack("i"))]
    parent = pointer(r)[1]
    if rect:
        for key in ("low", "high", "at", "size", "pivot"):
            out[key] = r.unpack("2f")
    return owner, out, children, parent


def calls(r):
    """UnityEvent: [(object, method, kind of the argument, object, int, float, string, bool)]"""
    out = []
    for _ in range(r.unpack("i")):
        target = pointer(r)[1]
        method, mode, thing = r.string(), r.unpack("i"), pointer(r)[1]
        r.string()
        n, f, s, b = r.unpack("i"), r.unpack("f"), r.string(), flag(r)
        if r.unpack("i"):                       # not switched off
            out.append((target, method, mode, thing, n, f, s, b))
    r.string()                                  # the type of the event
    return out


def graphic(r):
    pointer(r)
    values = {"c": colour(r.unpack("4f"))}
    if not flag(r):
        values["through"] = 1                   # fingers do not see it
    calls(r)
    return values


def image(r):
    """(values, sprite)"""
    v = graphic(r)
    sprite = pointer(r)
    kind = r.unpack("i")
    keep, centre = flag(r), flag(r)
    method, amount, clockwise, origin = r.unpack("i"), r.unpack("f"), flag(r), r.unpack("i")
    if kind:
        v["t"] = kind
    if keep:
        v["keep"] = 1
    if not centre:
        v["hollow"] = 1
    if kind == 3:
        v["fill"] = [method, shorter(amount), int(clockwise), origin]
    return v, sprite


def text(r):
    """(values, font)"""
    v = graphic(r)
    font = pointer(r)
    v["z"], style = r.unpack("2i")
    fit, low, high, v["l"] = flag(r), r.unpack("i"), r.unpack("i"), r.unpack("i")
    flag(r), flag(r)
    wrap, over, spacing = r.unpack("i"), r.unpack("i"), r.unpack("f")
    if fit:
        v["fit"] = [low, high]
    if wrap:
        v["long"] = 1                           # one line, however long
    if over:
        v["tall"] = 1                           # as many lines as there are
    if spacing != 1:
        v["gap"] = shorter(spacing)
    v["w"] = r.string()
    return v, font


def button(r):
    """What a button does: (number of the picture that it changes, colours, other pictures while chosen, pressed and switched off, whether it is on, calls)"""
    r.unpack("i")
    for _ in range(4):
        pointer(r)
    transition = r.unpack("i")
    colours = [colour(r.unpack("4f")) for _ in range(4)]
    r.unpack("2f")
    sprites = [pointer(r) for _ in range(3)]
    for _ in range(4):
        r.string()
    on = flag(r)
    target = pointer(r)[1]
    return target if transition in (1, 2) else 0, colours if transition == 1 else None, sprites if transition == 2 else None, on, calls(r)


def group(r):
    """Horizontal and VerticalLayoutGroup: padding left, right, top, bottom; alignment; spacing; expand and control in both directions"""
    pad = r.unpack("4i")
    align, gap = r.unpack("i"), r.unpack("f")
    return shorter(pad + (align, gap)) + [int(flag(r)) for _ in range(4)]


class Exporter:
    """`extra(name, reader, node, exporter)` writes what the app's own scripts know; it returns False for the ones that are not needed."""

    def __init__(self, scene, extra=None):
        self.scene, self.extra = scene, extra
        self.sprites, self.names, self.fonts, self.ids = {}, {}, [], {}
        self.nodes = {}

    def sprite(self, at):
        """Name under which the picture is kept."""
        if at is None or at[0].startswith("unity"):
            return None
        if at not in self.names:
            name = base = self.scene.game.file(at[0]).reader(at[1]).string().replace(" ", "_")
            n = 1
            while name in self.sprites:
                n += 1
                name = "%s~%d" % (base, n)
            self.names[at], self.sprites[name] = name, at
        return self.names[at]

    def font(self, at):
        if at not in self.fonts:
            self.fonts.append(at)
        return self.fonts.index(at)

    def tree(self, base, path):
        file = self.scene.game.file(base)
        cls = file.objects[path][0]
        owner, t, children, _ = transform(file.reader(path), cls == RECT)
        name, on, parts = self.scene.object(base, owner)
        node = {"n": name}
        self.ids[owner] = node
        if not on:
            node["off"] = 1
        if cls == RECT:
            for key, short, usual in (("low", "a", (0.5, 0.5)), ("high", "b", None), ("at", "p", (0, 0)), ("size", "s", (0, 0)), ("pivot", "v", (0.5, 0.5))):
                if t[key] != (usual or t["low"]):
                    node[short] = shorter(t[key])
        else:
            node["p"] = shorter(t["place"][:2])
        if t["scale"][:2] != (1, 1):
            node["k"] = shorter(t["scale"][:2])
        x, y, z, w = t["turn"]
        if abs(z) > 1e-5:
            node["r"] = shorter(math.degrees(2 * math.atan2(z, w)))
        for part in parts:
            self.part(base, part, file.objects[part][0], node)
            self.nodes[part] = node
        kids = [self.tree(base, c) for c in children]
        if kids:
            node["o"] = kids
        return node

    def part(self, base, path, cls, node):
        if cls == GROUP:
            r = self.scene.game.file(base).reader(path)
            pointer(r)
            if flag(r):
                alpha = r.unpack("f")
                if alpha != 1:
                    node["alpha"] = shorter(alpha)
        if cls != BEHAVIOUR:
            return
        name, _, on, r = self.scene.script(base, path)
        if name == "Image":
            v, sprite = image(r)
            v["i"] = self.sprite(self.scene.follow(base, sprite))
            if v["i"] is None:
                del v["i"]
            if not on:
                v["off"] = 1
            node["image"] = v
        elif name == "Text":
            v, font = text(r)
            v["f"] = self.font(self.scene.follow(base, font))
            if not on:
                v["off"] = 1
            node["text"] = v
        elif name == "Button":
            target, colours, others, active, what = button(r)
            node["button"] = {"on": [[m, self.scene.object(base, obj)[0] if mode == 2 and obj else ""] for _, m, mode, obj, *_ in what]}
            if target:
                node["button"]["target"] = target
            if colours:
                node["button"]["c"] = colours
            if others:
                node["button"]["other"] = [self.sprite(self.scene.follow(base, s)) or "" for s in others]
            if not active:
                node["button"]["off"] = 1
        elif not on:
            return
        elif name in ("HorizontalLayoutGroup", "VerticalLayoutGroup"):
            node["row" if name[0] == "H" else "column"] = group(r)
        elif name == "ContentSizeFitter":
            node["fitter"] = list(r.unpack("2i"))
        elif name == "AspectRatioFitter":
            node["aspect"] = shorter((r.unpack("i"), r.unpack("f")))
        elif name == "LayoutElement":
            ignore = flag(r)
            node["element"] = [int(ignore)] + shorter(r.unpack("6f"))       # width and height: least, wanted, stretch
        elif name in ("RectMask2D", "Mask"):
            node["mask"] = 1
        elif self.extra:
            self.extra(name, r, node, self)

    def finish(self, tree):
        """Pointers to other nodes become ways to them: numbers of children, from the root."""
        way = {}

        def walk(node, here):
            way[id(node)] = here
            for i, kid in enumerate(node.get("o", ())):
                walk(kid, here + [i])

        walk(tree, [])

        def fix(node):
            b = node.get("button")
            if b and "target" in b:
                target = self.nodes.get(b["target"])
                if target is None or id(target) not in way:
                    del b["target"]
                else:
                    b["target"] = way[id(target)]
            for kid in node.get("o", ()):
                fix(kid)

        fix(tree)
        return tree


def sprite(r):
    """Values of a Sprite: name, rectangle on its texture (from the bottom), border (left, bottom, right, top), pixels per unit, pivot"""
    return {"name": r.string(), "rect": r.unpack("4f"), "offset": r.unpack("2f"), "border": r.unpack("4f"), "ppu": r.unpack("f"), "pivot": r.unpack("2f")}
