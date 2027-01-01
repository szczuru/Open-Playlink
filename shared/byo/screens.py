"""Screens of a Unity game made of its own UI: trees of objects with what their scripts know, pictures, animations. A game says what is its own
by a class of its own (see `Screens`). Follows Unity 2018.
"""
import io
import json
import math
import struct

import animation
import ugui

ANIMATOR, GAME_OBJECT = 95, 1


def compact(value):
    return json.dumps(value, ensure_ascii=False, separators=(",", ":")).encode()


class Screens:
    """Trees of objects with everything that their scripts know. Objects are "#number", pictures "s:name", other data "d:name"."""

    skip = ("UnityEngine.EventSystems.", "UnityEngine.UI.GraphicRaycaster")         # scripts that the port does not need
    styles = ("",)                  # names of the materials of TextMeshPro
    rules = ()                      # what is kept of the scripts called ...Rules
    fonts = ()                      # names of the fonts of plain texts
    older = False                   # before Unity 2018.3
    raws = False                    # with the pictures of RawImage
    plain = False                   # objects of the scenes may be meant too
    packed = False                  # pictures lie in atlases of the old packer

    def __init__(self, game, classes):
        self.game, self.classes = game, classes
        self.scene = ugui.Scene(game, "level0")
        self.names, self.kinds = {}, {}
        self.trees, self.numbers, self.data, self.queue = {}, {}, {}, []
        self.sprites, self.used = {}, {}
        self.animators, self.animator_names = {}, {}

    # --- objects

    def script(self, at):
        """(full name of the class, object, whether it is on, reader at its fields)"""
        r = self.game.file(at[0]).reader(at[1])
        owner, on = ugui.pointer(r)[1], ugui.flag(r)
        what = self.scene.follow(at[0], ugui.pointer(r))
        name = r.string()
        if what is None:
            return None, owner, on, r
        if what not in self.kinds:
            s = self.game.file(what[0]).reader(what[1])
            s.string(), s.unpack("i")
            s.pos += 16
            kind, space = s.string(), s.string()
            self.kinds[what] = space + "." + kind if space else kind
        self.names[at] = name
        return self.kinds[what], owner, on, r

    def fields(self, at):
        kind, _, _, r = self.script(at)
        return self.classes.read(r, kind)

    def transform(self, at):
        f = self.game.file(at[0])
        return ugui.transform(f.reader(at[1]), f.objects[at[1]][0] == ugui.RECT)

    def owner(self, at):
        """(file, object) that this part belongs to"""
        cls = self.game.file(at[0]).objects[at[1]][0]
        if cls == GAME_OBJECT:
            return at
        if cls in (ugui.TRANSFORM, ugui.RECT):
            return at[0], self.transform(at)[0]
        if cls in (ugui.BEHAVIOUR, ugui.GROUP, ANIMATOR, 222, 223, 20, 82):
            return at[0], ugui.pointer(self.game.file(at[0]).reader(at[1]))[1]
        return None

    def number(self, at):
        """Number of an object; its whole tree is written later."""
        if at not in self.numbers:
            here = at[0], self.scene.object(*at)[2][0]
            while self.transform(here)[3]:
                here = at[0], self.transform(here)[3]
            root = at[0], self.transform(here)[0]
            if root[0].startswith("level") and not self.plain:
                return None
            self.add(root[1], here)
        return self.numbers[at]

    def add(self, name, here):
        """Numbers all objects below."""
        def walk(at):
            owner, _, children, _ = self.transform(at)
            self.numbers[at[0], owner] = len(self.numbers) + 1
            for c in children:
                walk((at[0], c))
        walk(here)
        self.queue.append(here)

    def refer(self, base, link):
        at = self.scene.follow(base, link)
        if at is None or "unity" in at[0]:
            return None
        cls = self.game.file(at[0]).objects[at[1]][0]
        if cls == ugui.SPRITE:
            return "s:" + self.sprite(at)
        owner = self.owner(at)
        if owner and owner[1]:
            n = self.number(owner)
            return "#%d" % n if n else None
        if cls != ugui.BEHAVIOUR:
            return None
        kind, _, _, _ = self.script(at)
        if not kind or kind.startswith(self.skip) or kind not in self.classes.table:
            return None
        key = self.names[at] or "%s-%d" % at
        if key not in self.data:
            self.data[key] = None
            self.data[key] = self.settle(at, kind, self.fields(at))
        return "d:" + key

    def settle(self, at, kind, values):
        if kind.endswith("Rules"):
            values = {k: v for k, v in values.items() if k in self.rules}
        out = self.resolve(at[0], values)
        out["class"] = kind.split(".")[-1]
        return out

    def resolve(self, base, v):
        if isinstance(v, dict):
            return {k: self.resolve(base, x) for k, x in v.items()}
        if isinstance(v, list):
            return [self.resolve(base, x) for x in v]
        if isinstance(v, tuple) and len(v) == 2 and isinstance(v[0], int) and isinstance(v[1], int):
            return self.refer(base, v) if 0 <= v[0] < 10000 else None
        return v if isinstance(v, (str, int)) else ugui.shorter(v)

    def sprite(self, at):
        if at not in self.used:
            name = base = self.game.file(at[0]).reader(at[1]).string()
            n = 1
            while name in self.sprites:             # the same picture lies in several files
                n += 1
                name = "%s~%d" % (base, n)
            self.sprites[name], self.used[at] = at, name
        return self.used[at]

    # --- trees

    def write(self):
        while self.queue:
            here = self.queue.pop(0)
            tree = self.node(here)
            self.trees[str(tree["id"])] = tree

    def node(self, here):
        owner, t, children, _ = self.transform(here)
        name, on, parts = self.scene.object(here[0], owner)
        node = {"n": name, "id": self.numbers[here[0], owner]}
        if not on:
            node["off"] = 1
        if "at" in t:
            for key, short, usual in (("low", "a", (0.5, 0.5)), ("high", "b", None), ("at", "p", (0, 0)), ("size", "s", (0, 0)), ("pivot", "v", (0.5, 0.5))):
                if t[key] != (usual or t["low"]):
                    node[short] = ugui.shorter(t[key])
        else:
            node["p"] = ugui.shorter(t["place"][:2])
        if t["scale"][:2] != (1, 1):
            node["k"] = ugui.shorter(t["scale"][:2])
        x, y, z, w = t["turn"]
        if x * x + y * y > 0.5:                             # seen from behind: that is how pictures are mirrored
            node["k"] = ugui.shorter([t["scale"][0] * (-1 if y * y > 0.5 else 1), t["scale"][1] * (-1 if x * x > 0.5 else 1)])
            z = 0
        if abs(z) > 1e-5:
            node["r"] = ugui.shorter(math.degrees(2 * math.atan2(z, w)))
        kinds = {}
        for part in parts:
            cls = self.game.file(here[0]).objects[part][0]
            if cls == ugui.GROUP:
                r = self.game.file(here[0]).reader(part)
                ugui.pointer(r)
                if ugui.flag(r):
                    node["alpha"] = ugui.shorter(r.unpack("f"))
            elif cls == ANIMATOR:
                self.animator(here, part, node)
            elif cls == ugui.BEHAVIOUR:
                kinds[part] = self.script((here[0], part))[0]
        if "SpriteLoader" in kinds.values():        # takes the picture of this name from the atlases
            node["late"] = 1
        for part, kind in kinds.items():
            if kind and not kind.startswith(self.skip) and kind != "SpriteLoader":
                self.part((here[0], part), kind, node)
        node.pop("late", None)
        kids = [self.node((here[0], c)) for c in children]
        if kids:
            node["o"] = kids
        return node

    def font(self, base, f):
        if not self.fonts:
            return 1
        at = self.scene.follow(base, f["m_Font"])
        name = self.game.file(at[0]).reader(at[1]).string() if at and "unity" not in at[0] else ""
        return self.fonts.index(name) if name in self.fonts else 0

    def graphic(self, v, on):
        out = {"c": ugui.colour(v["m_Color"])}
        if not v["m_RaycastTarget"]:
            out["through"] = 1
        if not on:
            out["off"] = 1
        return out

    def part(self, at, kind, node):
        _, _, on, r = self.script(at)
        if kind not in self.classes.table:
            return
        v = self.classes.read(r, kind)
        short = kind.split(".")[-1]
        flags = lambda *names: [int(v[n]) for n in names]  # noqa: E731
        if short == "Image":
            out = self.graphic(v, on)
            sprite = self.scene.follow(at[0], v["m_Sprite"])
            if sprite and "unity" not in sprite[0]:
                out["i"] = self.sprite(sprite)
                if "late" in node:
                    self.late.add(out["i"])
            if v["m_Type"]:
                out["t"] = v["m_Type"]
            if v["m_PreserveAspect"]:
                out["keep"] = 1
            if not v["m_FillCenter"]:
                out["hollow"] = 1
            if v["m_Type"] == 3:
                out["fill"] = [v["m_FillMethod"], ugui.shorter(v["m_FillAmount"]), v["m_FillClockwise"], v["m_FillOrigin"]]
            node["image"] = out
        elif short == "RawImage":
            node["image"] = out = dict(self.graphic(v, on), raw=1)
            texture = self.scene.follow(at[0], v["m_Texture"]) if self.raws else None
            if texture and "unity" not in texture[0]:
                name = self.game.file(texture[0]).reader(texture[1]).string()
                out["i"] = "t:%s:%s" % (name, ":".join("%g" % round(x, 4) for x in v["m_UVRect"]))
                self.sprites[out["i"]] = texture, v["m_UVRect"]
        elif short == "TextMeshProUGUI":
            node["text"] = self.text(at, v, on)
        elif short == "Text":
            f = v["m_FontData"]
            out = dict(self.graphic(v, on), f=self.font(at[0], f), z=f["m_FontSize"], l=f["m_Alignment"], w=v["m_Text"])
            if f["m_BestFit"]:
                out["fit"] = [f["m_MinSize"], f["m_MaxSize"]]
            if self.fonts and f["m_HorizontalOverflow"]:
                out["long"] = 1
            if self.fonts and f["m_VerticalOverflow"]:
                out["tall"] = 1
            node["text"] = out
        elif short == "Button":
            colours = v["m_Colors"]
            b = node["button"] = {"on": []}
            if not v["m_Interactable"]:
                b["off"] = 1
            target = self.refer(at[0], v["m_TargetGraphic"])
            if target:
                b["who"] = int(target[1:])
            if v["m_Transition"] == 1:
                b["c"] = [ugui.colour(colours[c]) for c in ("m_NormalColor", "m_HighlightedColor", "m_PressedColor", "m_DisabledColor")]
            elif v["m_Transition"] == 3:
                b["moves"] = 1
        elif not on:
            return
        elif short in ("HorizontalLayoutGroup", "VerticalLayoutGroup"):
            node["row" if short[0] == "H" else "column"] = ugui.shorter(v["m_Padding"] + (v["m_ChildAlignment"], v["m_Spacing"])) + flags(
                "m_ChildForceExpandWidth", "m_ChildForceExpandHeight", "m_ChildControlWidth", "m_ChildControlHeight")
        elif short == "GridLayoutGroup":
            node["grid"] = ugui.shorter(v["m_Padding"] + (v["m_ChildAlignment"], v["m_StartCorner"], v["m_StartAxis"]) + v["m_CellSize"] + v["m_Spacing"] + (
                v["m_Constraint"], v["m_ConstraintCount"]))
        elif short == "ContentSizeFitter":
            node["fitter"] = flags("m_HorizontalFit", "m_VerticalFit")
        elif short == "AspectRatioFitter":
            node["aspect"] = ugui.shorter((v["m_AspectMode"], v["m_AspectRatio"]))
        elif short == "LayoutElement":
            node["element"] = flags("m_IgnoreLayout") + ugui.shorter([v[k] for k in (
                "m_MinWidth", "m_MinHeight", "m_PreferredWidth", "m_PreferredHeight", "m_FlexibleWidth", "m_FlexibleHeight")])
        elif short in ("RectMask2D", "Mask"):
            node["mask"] = 1
            if short == "Mask":
                node["shape"] = v["m_ShowMaskGraphic"] + 1      # cut to the picture; 2: which is seen too
        elif short not in ("CanvasScaler", "Outline"):
            v = {k: x for k, x in v.items() if not k.startswith(("m_On", "m_Navigation", "m_SpriteState", "m_AnimationTriggers", "m_Colors", "delegates"))}
            node.setdefault("x", {})[short] = self.resolve(at[0], v)

    def text(self, at, v, on):
        style = self.scene.follow(at[0], v["m_sharedMaterial"])
        style = self.game.file(style[0]).reader(style[1]).string() if style else self.styles[0]
        low, across = v["m_textAlignment"] >> 8, v["m_textAlignment"] & 255
        colour = v["m_fontColor"]
        out = {"c": ugui.colour(colour), "f": self.styles.index(style) if style in self.styles else 1, "z": ugui.shorter(v["m_fontSize"]), "w": v["m_text"],
               "l": {1: 0, 2: 3, 4: 6}.get(low, 3) + {1: 0, 2: 1, 4: 2}.get(across, 1)}
        if v["m_enableVertexGradient"]:
            corners = v["m_fontColorGradient"]
            out["c2"] = [ugui.colour([a * b for a, b in zip(colour if colour[3] else (*colour[:3], 1), corners[k])]) for k in ("topLeft", "bottomLeft")]
        if not v["m_RaycastTarget"]:
            out["through"] = 1
        if not on:
            out["off"] = 1
        if v["m_enableAutoSizing"]:
            out["fit"] = ugui.shorter((v["m_fontSizeMin"], v["m_fontSizeMax"]))
        if not v["m_enableWordWrapping"]:
            out["long"] = 1
        if v["m_overflowMode"] == 0:
            out["tall"] = 1
        if v["m_fontStyle"] & 16:
            out["upper"] = 1
        if v["m_fontStyle"] & 4:
            out["under"] = 1
        if v["m_lineSpacing"]:
            out["extra"] = ugui.shorter(v["m_lineSpacing"])
        if any(v["m_margin"]):
            out["margin"] = ugui.shorter(v["m_margin"])     # left, top, right, bottom
        return out

    # --- animations

    def animator(self, here, part, node):
        r = self.game.file(here[0]).reader(part)
        ugui.pointer(r)
        on = ugui.flag(r)
        ugui.pointer(r)
        control = self.scene.follow(here[0], ugui.pointer(r))
        if control is None:
            return
        ways = {animation.crc(""): ""}

        def walk(at, way):
            for c in self.transform(at)[2]:
                name = way + self.scene.object(here[0], self.transform((here[0], c))[0])[0]
                ways.setdefault(animation.crc(name), name)
                walk((here[0], c), name + "/")
        walk(here, "")
        # The same animator may move different trees.
        out, clips = animation.controller(self.game.file(control[0]).reader(control[1]))
        out["clips"] = []
        for link in clips:
            at = self.scene.follow(control[0], link)
            clip, pictures = animation.clip(self.game.file(at[0]).reader(at[1]), ways, self.older)
            pictures = [self.refer(at[0], p) for p in pictures]
            for way, what, keys in clip["k"]:
                if what == "m_Sprite":
                    for k in keys:
                        k[1:] = [pictures[int(k[4])]]
            clip["k"] = [k for k in clip["k"] if k[1] not in ("euler.x", "euler.y", "scale.z", "m_LocalPosition.z")]
            out["clips"].append(clip)
        key = compact(out)
        if key not in self.animator_names:
            self.animator_names[key] = len(self.animator_names)
            self.animators[str(self.animator_names[key])] = out
        node["moves"] = self.animator_names[key] if on else -1

    late = set()


def picture(image):
    import numpy as np
    from PIL import Image
    a = np.asarray(image)
    out = io.BytesIO()
    if a.shape[2] == 4 and a[..., 3].min() < 255:
        image.save(out, "PNG", compress_level=6)
    else:
        Image.fromarray(np.ascontiguousarray(a[..., :3])).save(out, "JPEG", quality=92)
    return out.getvalue()


def decoded(width, height, kind, data):
    """A picture with its first row on top."""
    import numpy as np
    import textures
    from PIL import Image
    a = textures.decode(width, height, kind, data)
    if a.shape[2] == 2:
        a = np.dstack([a[..., :1]] * 3 + [a[..., 1:]])
    return Image.fromarray(np.ascontiguousarray(a))


def scene_sprite(screens, at):
    """(picture, values) of a sprite of the scenes"""
    game = screens.game
    f = game.file(at[0])
    r = f.reader(at[1])
    r.string()
    rect, _, border, ppu, _ = r.unpack("4f"), r.unpack("2f"), r.unpack("4f"), r.unpack("f"), r.unpack("2f")
    r.unpack("I"), ugui.flag(r)
    r.pos += 24                                             # the key within an atlas
    for _ in range(r.unpack("i")):
        r.string()
    ugui.pointer(r)
    texture = screens.scene.follow(at[0], ugui.pointer(r))
    ugui.pointer(r)
    if texture is None:
        return None
    kept = game.__dict__.setdefault("textures", {})         # the last ones: many sprites share an atlas
    whole = kept.pop(texture, None) or decoded(*texture_of(game, texture))
    kept[texture] = whole
    if len(kept) > 6:
        del kept[next(iter(kept))]
    found = packed_sprite(r, whole, rect, getattr(game, "before2018", False)) if screens.packed else None
    x, y, w, h = rect
    return found or whole.crop((round(x), whole.height - round(y + h), round(x + w), whole.height - round(y))), (ppu, border)


def packed_sprite(r, whole, rect, older=False):
    """A sprite out of an atlas of Unity's old packer, None when it has its own texture; `r` stands behind its textures. Others may lie within its rectangle: its mesh says what belongs to it."""
    from PIL import Image, ImageChops, ImageDraw
    for _ in range(r.unpack("i")):                          # the parts of the mesh
        r.pos += 48
    n = r.unpack("i")
    corners = r.unpack("%dH" % (n // 2))
    r.pos -= n
    r.pos += (n + 3) // 4 * 4
    if older:
        r.unpack("I")                                       # which channels it has
    count = r.unpack("I")
    channels = [r.unpack("4B") for _ in range(r.unpack("i"))]
    size = r.unpack("i")
    data = r.data[r.pos:r.pos + size]
    r.pos += (size + 3) // 4 * 4
    if not older:
        n = r.unpack("i")
        r.pos += 64 * n
    x, y, w, h = r.unpack("4f")
    dx, dy, _, _ = r.unpack("4f")
    how, tx, ox, ty, oy = r.unpack("I4f")
    if not how & 1:
        return None
    # All that belongs to the first stream lies together.
    step = sum(c[3] * 4 for c in channels if c[0] == 0 and c[3])
    points = [struct.unpack_from("<2f", data, step * i + channels[0][1]) for i in range(count)]
    left, top = math.floor(x), whole.height - math.ceil(y + h)
    cut = whole.crop((left, top, math.ceil(x + w), whole.height - math.floor(y)))
    mask = Image.new("L", cut.size)
    draw = ImageDraw.Draw(mask)
    spots = [(px * tx + ox - left, whole.height - (py * ty + oy) - top) for px, py in points]
    for i in range(0, len(corners) - 2, 3):
        three = [spots[c] for c in corners[i:i + 3]]
        draw.polygon(three, fill=255)
        draw.line(three + three[:1], fill=255, width=3)
    if cut.mode == "RGB":
        cut = cut.convert("RGBA")
    cut.putalpha(ImageChops.multiply(cut.getchannel("A"), mask))
    turn = how >> 2 & 15
    if turn:
        cut = cut.transpose({1: Image.FLIP_LEFT_RIGHT, 2: Image.FLIP_TOP_BOTTOM, 3: Image.ROTATE_180, 4: Image.ROTATE_270}[turn])
    full = Image.new("RGBA", (max(1, round(rect[2])), max(1, round(rect[3]))))
    full.paste(cut, (math.floor(dx), full.height - math.floor(dy) - cut.height))
    return full


def texture_of(game, at):
    """(width, height, format, bytes)"""
    r = game.file(at[0]).reader(at[1])
    r.string(), r.unpack("i"), ugui.flag(r)
    width, height, _, kind, _ = r.unpack("5i")
    if getattr(game, "before2018", False):                  # set by the tool of the app; how it is sampled
        r.unpack("B"), r.align(), r.unpack("4if5i")
    else:
        r.unpack("2B"), r.align(), r.unpack("5if5i")
    size = r.unpack("i")
    data = r.data[r.pos:r.pos + size]
    r.pos += size
    r.align()
    offset, size = r.unpack("2I")
    source = r.string()
    return width, height, kind, game.raw(source.split("/")[-1])[offset:offset + size] if size else data


def raw_picture(screens, texture, part):
    """The part of a texture that a RawImage shows."""
    whole = decoded(*texture_of(screens.game, texture))
    x, y, w, h = part
    if tuple(part) == (0, 0, 1, 1):
        return whole
    return whole.crop((round(x * whole.width), round((1 - y - h) * whole.height), round((x + w) * whole.width), round((1 - y) * whole.height)))
