"""The screens of UNO PlayLink: trees of objects in three dimensions with their NGUI widgets, meshes, colliders and animators, written for port/core/tree.cpp.

A node: {"n": name, "i": number that others name it by, "p": place, "q": turn, "s": scale, "off": 1, "o": [nodes below]} and, when it has them,
  "w": [width, height, depth, pivot], "c": colour, "a": [[number, part, distance] * 4], "ah": 1 (anchored whenever shown)
  "img": picture, "t": kind of sprite, "flip", "fill": [direction, part, inverted], "mid": 0, "uv"
  "txt" or "key": words, "f": size of the letters, "ov", "al", "ml": lines, "ef": [kind, colour, x, y], "sp": [x, y], "one": single line
  "pan": [depth, alpha, clipping, x, y, w, h, soft x, soft y], "grid", "scroll", "box": [size, middle], "btn": {...}, "act": name of the script that hears touches
  "m": [mesh, [materials]], "b": [numbers of bones], "sr": [picture, w, h, pivot x, pivot y, order, colour], "ps": material, "an": animator, "cam": [fov, near, far, depth, colour]
"""
import json
import re
import struct

import animation
import numpy as np
import props
import unity

GAME_OBJECT, TRANSFORM, CAMERA, MATERIAL, RENDERER, FILTER, TEXTURE, MESH, SHADER, BOX, ANIMATOR, BEHAVIOUR, SKINNED, PARTICLES, PARTICLE_RENDERER, SPRITE_RENDERER, SPRITE = (
    1, 4, 20, 21, 23, 33, 28, 43, 48, 65, 95, 114, 137, 198, 199, 212, 213)
OPAQUE, BLEND, ADD = 0, 1, 2
# How the shaders join a texture with what lies behind, and which colours multiply it (the first one twice).
SHADERS = {
    "Uno/CardShader": (OPAQUE, "", "_Color"), "Uno/MenuItem": (OPAQUE, "", "_Color"), "Uno/MenuItemB": (OPAQUE, "", "_Color"), "Uno/MenuItemZoff": (OPAQUE, "", "_Color"),
    "Uno/CardShader_Effect": (OPAQUE, "", ""), "Uno/CardShader_Alpha": (BLEND, "", "_Color"), "Uno/Particles/OpaqueFadeIn": (BLEND, "", "_Color"),
    "Uno/Alpha Blend": (BLEND, "", ""), "Uno/Alpha Blend Zoff": (BLEND, "", ""), "Uno/Alpha Blend Double Face": (BLEND, "", ""),
    "Particles/Alpha Blended": (BLEND, "_TintColor", ""), "Uno/Overlay/Transparent": (BLEND, "_TintColor", ""), "Uno/Particles/Alpha Blend": (BLEND, "_TintColor", ""),
    "Uno/Transparent/Color": (BLEND, "_TintColor", ""), "Uno/Deck/Transparent Color": (BLEND, "_TintColor", ""), "Uno/Particles/AlphaDiffuse": (BLEND, "_TintColor", ""),
    "Uno/Menu/MenuCardShadowAlphaBlend": (BLEND, "_TintColor", "_Color"), "Uno/Overlay/TransparentZoff": (BLEND, "", "_TintColor"),
    "Particles/Additive": (ADD, "_TintColor", ""), "Uno/Transparent/Additive": (ADD, "_TintColor", ""), "Uno/Particles/Additive": (ADD, "_TintColor", ""),
    "Uno/Particles/AdditiveZoff": (ADD, "_TintColor", ""), "Uno/Overlay/Additive": (ADD, "_TintColor", ""), "Uno/Deck/Additive": (ADD, "_TintColor", ""), "Uno/Additive (Soft)": (ADD, "", ""),
    "Shader Forge/Particle": (ADD, "", ""), "Shader Forge/LookTV": (ADD, "", "_Color"), "Shader Forge/CardDeckGlow_01": (ADD, "", ""),
}
# Those of them that hide what lies behind them, although they can be seen through.
SHAPES = ("Uno/CardShader_Alpha", "Uno/Particles/OpaqueFadeIn", "Uno/Alpha Blend")
NAMES = re.compile(rb"[A-Z][\w ]*/[\w /\-\(\)]+")
WIDGETS = ("UISprite", "UILabel", "UITexture", "UIWidget")
TOUCHED = ("TouchAction", "GameTouchAction", "GlobalButtonCtrl", "WildChoose", "LobbyPlayerCardTouchAction")
QUAD = {10209: "plane", 10210: "quad", 10202: "cube"}

for field in ("mColor", "material._Color", "material._TintColor", "m_Color"):
    for axis in "rgba":
        animation.PROPERTIES[animation.crc(field + "." + axis)] = field + "." + axis
for field in ("material._BrightnessAmount", "mWidth", "mHeight", "mFillAmount", "m_Enabled"):
    animation.PROPERTIES[animation.crc(field)] = field


def short(v):
    v = round(float(v), 5)
    return int(v) if v == int(v) else v


def shorts(v):
    return [short(x) for x in v]


def colour(c):
    return "%02x%02x%02x%02x" % tuple(min(255, max(0, round(float(x) * 255))) for x in c)


class Trees:
    def __init__(self, game, classes):
        self.game, self.classes = game, classes
        self.files = {}
        self.out = {}
        self.data, self.meshes, self.mesh_numbers = bytearray(), [], {}
        self.materials, self.material_numbers = [], {}
        self.textures = {}                  # key -> [(file, number), whether its transparency counts]
        self.sprites = set()                # (atlas, name of the sprite)
        self.pieces = {}                    # key -> (file, number) of a sprite of Unity
        self.animators, self.animator_numbers = [], {}
        self.clips, self.clip_numbers = [], {}
        self.shaders = {}
        self.named, self.prefabs, self.tables, self.skipped = {}, {}, {}, []

    # --- objects

    def objects(self, name):
        if name not in self.files:
            f = self.game.file(name)
            gos, ts = {}, {}
            for p in f.of_class(GAME_OBJECT):
                r = f.reader(p)
                parts = [r.unpack("iq")[1] for _ in range(r.unpack("i"))]
                r.unpack("i")
                text = r.string()
                r.unpack("H")
                gos[p] = text, bool(r.unpack("B")), parts
            for p in f.of_class(TRANSFORM) + f.of_class(224):
                r = f.reader(p)
                owner, v = r.unpack("iq")[1], r.unpack("10f")
                ts[p] = owner, v, [r.unpack("iq")[1] for _ in range(r.unpack("i"))], r.unpack("iq")[1]
            self.files[name] = f, [e.rsplit("/", 1)[-1] for e in f.externals], gos, ts
        return self.files[name]

    def follow(self, base, link):
        """(file, number) or None"""
        if not link[1]:
            return None
        return (self.objects(base)[1][link[0] - 1] if link[0] else base), link[1]

    def reader(self, at):
        return self.game.file(at[0]).reader(at[1])

    def script(self, at):
        """(class, whether it is on, reader of its fields)"""
        r = self.reader(at)
        r.unpack("iq")
        on = r.unpack("B")
        r.align()
        link = self.follow(at[0], r.unpack("iq"))
        r.string()
        if link is None:
            return "", on, r
        q = self.reader(link)
        q.string(), q.unpack("i")
        q.pos += 16
        return q.string(), on, r

    def top(self, at):
        """The transform of an object."""
        f, _, gos, ts = self.objects(at[0])
        return next(p for p in gos[at[1]][2] if f.objects[p][0] in (TRANSFORM, 224))

    def find(self, name, way):
        """An object of a scene by its way."""
        _, _, gos, ts = self.objects(name)
        parts = way.split("/")
        level = [t for t, v in ts.items() if v[3] not in ts]
        for i, part in enumerate(parts):
            t = next(t for t in level if gos[ts[t][0]][0] == part)
            level = ts[t][2]
        return name, ts[t][0]

    # --- trees

    def add(self, key, at, skip=()):
        f, _, gos, ts = self.objects(at[0])
        numbers, wanted = {}, set()
        root = self.top(at)

        def count(t):
            owner = ts[t][0]
            numbers[owner] = numbers[t] = len(numbers)
            for p in gos[owner][2]:
                numbers[p] = numbers[t]
            for c in ts[t][2]:
                count(c)
        count(root)

        def number(link):
            if link[0] or link[1] not in numbers:
                return -1
            wanted.add(numbers[link[1]])
            return numbers[link[1]]

        def node(t):
            owner, v, children, _ = ts[t]
            name, on, parts = gos[owner]
            out = {"n": name, "i": numbers[t]}
            if any(abs(x) > 1e-6 for x in v[4:7]):
                out["p"] = shorts(v[4:7])
            if abs(v[3]) < 0.999999:
                out["q"] = shorts(v[:4])
            if any(abs(x - 1) > 1e-5 for x in v[7:]):
                out["s"] = shorts(v[7:])
            if not on:
                out["off"] = 1
            for p in parts:
                self.part(at[0], p, f.objects[p][0], out, number, t)
            kids = [node(c) for c in children if gos[ts[c][0]][0] not in skip]
            if kids:
                out["o"] = kids
            return out
        tree = node(root)

        def clean(n):
            if n["i"] not in wanted:
                del n["i"]
            for c in n.get("o", ()):
                clean(c)
        clean(tree)
        self.out[key] = tree

    def part(self, base, p, kind, out, number, t):
        if kind == BEHAVIOUR:
            self.behaviour(base, p, out, number)
        elif kind == FILTER:
            r = self.reader((base, p))
            r.unpack("iq")
            mesh = self.follow(base, r.unpack("iq"))
            if mesh:
                out["m"] = [self.mesh(mesh), out.get("m", [0, []])[1]]
        elif kind in (RENDERER, SKINNED):
            on, materials, mesh, bones = self.renderer(base, p, kind == SKINNED)
            materials = [self.material(m) if m else -1 for m in materials]
            if mesh:
                out["m"] = [self.mesh(mesh), materials]
                out["b"] = [number((0, b)) for b in bones]
            else:
                out["m"] = [out.get("m", [-1])[0], materials]
            if not on:
                out["hid"] = 1
        elif kind == BOX:
            r = self.reader((base, p))
            out["box"] = shorts(struct.unpack_from("<6f", r.data, len(r.data) - 24))
        elif kind == ANIMATOR:
            r = self.reader((base, p))
            r.unpack("iq")
            on = r.unpack("B")
            r.align(), r.unpack("iq")
            control = self.follow(base, r.unpack("iq"))
            if control:
                number_of = self.animator(control, self.ways(base, t))
                if number_of >= 0:
                    out["an"] = number_of
                if not on:
                    out["still"] = 1
        elif kind == CAMERA:
            r = self.reader((base, p))
            r.unpack("iq"), r.unpack("B"), r.align(), r.unpack("I")
            ground, _, (near, far, fov) = r.unpack("4f"), r.unpack("4f"), r.unpack("3f")
            out["cam"] = shorts((fov, near, far)) + [colour(ground)]
        elif kind == PARTICLE_RENDERER:
            r = self.reader((base, p))
            r.pos = 56
            found = [self.follow(base, r.unpack("iq")) for _ in range(r.unpack("i"))]
            if found and found[0]:
                out["ps"] = self.material(found[0])
        elif kind == SPRITE_RENDERER:
            r = self.reader((base, p))
            r.pos = 56
            for _ in range(r.unpack("i")):
                r.unpack("iq")
            r.unpack("2H"), r.unpack("iq"), r.unpack("iq"), r.unpack("iq"), r.unpack("i"), r.unpack("2h")
            order = struct.unpack_from("<h", r.data, r.pos - 2)[0]
            sprite = self.follow(base, r.unpack("iq"))
            if sprite:
                out["sr"] = [self.piece(sprite), order, colour(r.unpack("4f"))]

    def behaviour(self, base, p, out, number):
        kind, on, r = self.script((base, p))
        if kind in WIDGETS:
            v = self.classes.read(r, kind)
            out["w"] = [v["mWidth"], v["mHeight"], v["mDepth"], v["mPivot"]]
            c = colour(v["mColor"])
            if c != "ffffffff":
                out["c"] = c
            sides = [v[k + "Anchor"] for k in ("left", "right", "bottom", "top")]
            if any(s["target"][1] for s in sides):
                out["a"] = [[number(s["target"]) if s["target"][1] else -2, short(s["relative"]), s["absolute"]] for s in sides]
                if v["updateAnchors"]:
                    out["ah"] = v["updateAnchors"]
            if v["keepAspectRatio"]:
                out["ratio"] = [v["keepAspectRatio"], short(v["aspectRatio"])]
            if not on:
                out["hid"] = 1
            if kind == "UISprite":
                at = self.follow(base, v["mAtlas"])
                if at and v["mSpriteName"]:
                    out["img"] = self.picture(at, v["mSpriteName"])
                elif at:
                    out["atl"] = self.atlas_name(at)
                if not v["mFillCenter"] or not v["centerType"]:
                    out["mid"] = 0
            if kind == "UITexture":
                at = self.follow(base, v["mTexture"])
                out["img"] = self.texture(at, True) if at else ""
                if v["mRect"] != (0, 0, 1, 1):
                    out["uv"] = shorts(v["mRect"])
            if kind in ("UISprite", "UITexture"):
                if v["mType"]:
                    out["t"] = v["mType"]
                if v["mType"] == 3:
                    out["fill"] = [v["mFillDirection"], short(v["mFillAmount"]), v["mInvert"]]
                if v["mFlip"]:
                    out["flip"] = v["mFlip"]
            if kind == "UILabel":
                out["f"] = v["mFontSize"]
                out.setdefault("txt", v["mText"])
                for key, short_key, usual in (("mOverflow", "ov", 0), ("mAlignment", "al", 0), ("mMaxLineCount", "ml", 0), ("mFontStyle", "st", 0)):
                    if v[key] != usual:
                        out[short_key] = v[key]
                if v["mEffectStyle"]:
                    out["ef"] = [v["mEffectStyle"], colour(v["mEffectColor"])] + shorts(v["mEffectDistance"])
                gap = (v["mFloatSpacingX"], v["mFloatSpacingY"]) if v["mUseFloatSpacing"] else (v["mSpacingX"], v["mSpacingY"])
                if any(gap):
                    out["sp"] = shorts(gap)
                if v["mApplyGradient"]:
                    out["grad"] = [colour(v["mGradientTop"]), colour(v["mGradientBottom"])]
        elif kind == "PlayLinkLocalization":
            v = self.classes.read(r, kind)
            if v["LocalizationKey"] and not v["IsSetLocalizationKeyInCode"] and not v["IsOnlySetFont"]:
                out["key"] = v["LocalizationKey"]
        elif kind == "UIPanel":
            v = self.classes.read(r, kind)
            out["pan"] = [v["mDepth"], short(v["mAlpha"]), v["mClipping"]] + (shorts([a + b for a, b in zip(v["mClipRange"], list(v["mClipOffset"]) + [0, 0])]) + shorts(v["mClipSoftness"]) if v["mClipping"] else [])
        elif kind == "UIButton":
            v = self.classes.read(r, kind)
            out["btn"] = {k: x for k, x in (("h", v["hoverSprite"]), ("p", v["pressedSprite"]), ("d", v["disabledSprite"]), ("pc", colour(v["pressed"])), ("dc", colour(v["disabledColor"])),
                                            ("on", number(v["tweenTarget"]) if v["tweenTarget"][1] else -1), ("t", short(v["duration"]))) if x not in ("", -1)}
        elif kind == "UIGrid":
            v = self.classes.read(r, kind)
            out["grid"] = [v["arrangement"], v["maxPerLine"], short(v["cellWidth"]), short(v["cellHeight"]), v["pivot"]]
        elif kind == "UIScrollView":
            out["scroll"] = self.classes.read(r, kind)["movement"]
        elif kind == "TweenScale" and on:
            v = self.classes.read(r, kind)
            out["tw"] = [v["style"], short(v["delay"]), short(v["duration"]), shorts(v["from"]), shorts(v["to"])]
        elif kind in TOUCHED:
            out["act"] = kind

    def renderer(self, base, p, skinned):
        r = self.reader((base, p))
        r.unpack("iq")
        on = r.unpack("B")
        r.pos = 56
        materials = [self.follow(base, r.unpack("iq")) for _ in range(r.unpack("i"))]
        if not skinned:
            return on, materials, None, []
        r.pos += 4 + 36 + 8 + 4 + 4
        mesh = self.follow(base, r.unpack("iq"))
        return on, materials, mesh, [r.unpack("iq")[1] for _ in range(r.unpack("i"))]

    # --- meshes: places 3 x int16 (of the size), u and v 2 x int16 (of 8192), 4 bones and 4 weights uint8 for each corner, then the triangles

    def mesh(self, at):
        if at in self.mesh_numbers:
            return self.mesh_numbers[at]
        if "unity" in at[0]:
            name, bind, skin = QUAD.get(at[1], "quad"), [], []
            k = 5 if name == "plane" else 0.5
            places = np.array([(-k, 0, -k), (k, 0, -k), (-k, 0, k), (k, 0, k)] if name == "plane" else [(-k, -k, 0), (k, -k, 0), (-k, k, 0), (k, k, 0)], "f8")
            uv = np.array([(1, 1), (0, 1), (1, 0), (0, 0)] if name == "plane" else [(0, 0), (1, 0), (0, 1), (1, 1)], "f8")
            faces = [np.array([(0, 2, 1), (1, 2, 3)], "i4") if name == "plane" else np.array([(0, 3, 1), (3, 0, 2)], "i4")]
        else:
            r = self.reader(at)
            name = r.string()
            r.pos = 0
            places, _, uv, faces, bind, skin = props.read_mesh(r)
        size = float(np.abs(places).max()) or 1.0
        v = np.zeros(len(places), np.dtype([("p", "<i2", 3), ("uv", "<i2", 2), ("b", "u1", 4), ("w", "u1", 4)]))
        v["p"] = np.round(places / size * 32767)
        v["uv"] = np.round(np.clip(uv, -3.9, 3.9) * 8192)
        if len(skin):
            v["b"] = skin["b"]
            w = np.round(skin["w"] * 255)
            w[:, 0] += 255 - w.sum(1)
            v["w"] = w
        while len(self.data) % 4:
            self.data.append(0)
        entry = {"n": name, "at": len(self.data), "v": len(v), "s": size, "t": [len(f) for f in faces]}
        self.data += v.tobytes()
        for f in faces:
            self.data += f.astype("<u2").tobytes()
        if len(bind):
            # Unity keeps a matrix by columns.
            entry["b"] = [shorts(b[:3].reshape(-1)) for b in bind]
        self.mesh_numbers[at] = len(self.meshes)
        self.meshes.append(entry)
        return self.mesh_numbers[at]

    # --- materials

    def shader(self, at):
        if at not in self.shaders:
            m = NAMES.search(self.reader(at).data) if "unity" not in at[0] else None
            self.shaders[at] = m.group().decode() if m else ""
        return self.shaders[at]

    def material(self, at):
        if at in self.material_numbers:
            return self.material_numbers[at]
        if "unity" in at[0]:
            self.materials.append({"n": "", "k": OPAQUE})
        else:
            r = self.reader(at)
            r.string()
            shader = self.follow(at[0], r.unpack("iq"))
            r.string(), r.unpack("I"), r.unpack("2B"), r.align()
            queue = r.unpack("i")
            r.pos = 0
            v = props.material(r)
            kind, twice, once = SHADERS.get(self.shader(shader) if shader else "", (BLEND, "", ""))
            out = {"n": v["name"], "k": kind}
            if self.shader(shader) in SHAPES if shader else False:
                out["s"] = 1
            if queue > 0:
                out["q"] = queue
            # A colour that counts once and one that counts twice; animations move them.
            if once in v["colours"]:
                out["c"] = shorts(v["colours"][once])
            if twice in v["colours"]:
                out["d"] = shorts(v["colours"][twice])
            link, place = v["textures"].get("_MainTex", ((0, 0), (1, 1, 0, 0)))
            texture = self.follow(at[0], link)
            if texture:
                out["t"] = self.texture(texture, kind != OPAQUE or "MenuItem" in self.shader(shader))
            if tuple(place) != (1, 1, 0, 0):
                out["o"] = shorts(place)
            self.materials.append(out)
        self.material_numbers[at] = len(self.materials) - 1
        return self.material_numbers[at]

    def texture(self, at, clear):
        if "unity" in at[0]:
            return ""
        for key, v in self.textures.items():
            if v[0] == at:
                v[1] |= clear
                return key
        name = re.sub(r"[^\w\-]", "_", self.reader(at).string())
        key, n = "t_" + name, 1
        while key in self.textures:
            n += 1
            key = "t_%s~%d" % (name, n)
        self.textures[key] = [at, clear]
        return key

    # --- sprites

    def atlas_name(self, at):
        if "unity" in at[0]:
            return ""
        r = self.reader(at)
        return self.objects(at[0])[2][r.unpack("iq")[1]][0]

    def picture(self, at, name):
        self.sprites.add((at, name))
        return "%s/%s" % (self.atlas_name(at), name)

    def piece(self, at):
        name = re.sub(r"[^\w\-]", "_", self.reader(at).string())
        key = "s_" + name
        n = 1
        while key in self.pieces and self.pieces[key] != at:
            n += 1
            key = "s_%s~%d" % (name, n)
        self.pieces[key] = at
        return key

    # --- animators

    def ways(self, base, t):
        _, _, gos, ts = self.objects(base)
        out = {animation.crc(""): ""}

        def walk(t, way):
            for c in ts[t][2]:
                name = way + gos[ts[c][0]][0]
                out.setdefault(animation.crc(name), name)
                walk(c, name + "/")
        walk(t, "")
        return out

    def animator(self, at, ways):
        try:
            table, links = animation.controller(self.reader(at))
        except ValueError:                  # several layers: the code plays the clips itself
            self.skipped.append(self.reader(at).string())
            return -1
        table["clips"] = []
        for link in links:
            clip = self.follow(at[0], link)
            table["clips"].append(self.clip(clip, ways) if clip else -1)
        key = json.dumps(table)
        if key not in self.animator_numbers:
            self.animator_numbers[key] = len(self.animators)
            self.animators.append(table)
        return self.animator_numbers[key]

    def clip(self, at, ways):
        v, _ = animation.clip(self.reader(at), ways, True)
        v["n"] = self.reader(at).string()
        key = json.dumps(v)
        if key not in self.clip_numbers:
            self.clip_numbers[key] = len(self.clips)
            self.clips.append(v)
        return self.clip_numbers[key]

    # --- whole files

    def scene(self, key, name):
        """All objects of a scene that stand for themselves, below one of no place."""
        _, _, gos, ts = self.objects(name)
        tops = []
        for t, v in ts.items():
            if v[3] not in ts:
                self.add(key, (name, v[0]))
                tops.append(self.out.pop(key))
        for i, top in enumerate(tops):
            self.out["%s/%s" % (key, top["n"])] = top

    def value(self, base, v):
        """A field of a script, with numbers and names for what it points to."""
        if isinstance(v, dict):
            return {k: self.value(base, x) for k, x in v.items()}
        if isinstance(v, list):
            return [self.value(base, x) for x in v]
        if isinstance(v, tuple) and len(v) == 2 and isinstance(v[0], int) and isinstance(v[1], int):
            at = self.follow(base, v)
            if at is None or "unity" in at[0]:
                return None
            kind = self.game.file(at[0]).objects[at[1]][0]
            if kind == MESH:
                return self.mesh(at)
            if kind == MATERIAL:
                return self.material(at)
            if kind == TEXTURE:
                return self.texture(at, False)
            if kind != GAME_OBJECT:
                return None
            name = self.objects(at[0])[2][at[1]][0]
            if at[0] == base:
                return name
            if self.prefabs.setdefault(at, name) is name and "item/" + name not in self.out:
                self.out["item/" + name] = None
                self.add("item/" + name, at)
                for p in self.objects(at[0])[2][at[1]][2]:
                    if self.game.file(at[0]).objects[p][0] == BEHAVIOUR:
                        kind, _, r = self.script((at[0], p))
                        if kind in ("TSManager", "MTSManager"):
                            self.tables[name] = self.value(at[0], self.classes.read(r, kind)["Themes"])
            return name
        return shorts([v])[0] if isinstance(v, float) else v

    def menus(self, name, alone=None):
        """{menu: its cards} of all scripts of a file or of one of them."""
        out = {}
        for p in self.objects(name)[0].of_class(BEHAVIOUR) if alone is None else [alone]:
            kind, _, r = self.script((name, p))
            if kind in ("MenuManager", "LocalLobbyCtrl", "LobbyMenuManager", "MenuItemMeta"):
                v = self.classes.read(r, kind)
                for menu in v["data" if kind == "MenuItemMeta" else "editableMenuList"]:
                    menu = self.value(name, menu)
                    out[menu.pop("menuID")] = menu
                if "ThemeDeck" in v:
                    self.tables["decks"] = [self.value(name, v["ThemeDeck"]), self.value(name, v["ThemeMat"])]
        return out

    def draw_deck(self, name):
        """What the deck of a match looks like in each theme."""
        for p in self.objects(name)[0].of_class(BEHAVIOUR):
            kind, _, r = self.script((name, p))
            if kind == "CardDeck":
                self.tables["draw"] = self.value(name, self.classes.read(r, kind)["ThemeMat"])

    def atlas(self, at):
        """(texture, {sprite: rectangle and borders})"""
        v = self.classes.read(self.script(at)[2], "UIAtlas")
        material = self.follow(at[0], v["material"])
        r = self.reader(material)
        link = props.material(r)["textures"]["_MainTex"][0]
        return self.follow(material[0], link), {s["name"]: s for s in v["mSprites"]}

    def names(self):
        """The files of the game."""
        out = set()
        for path in self.game.names:
            if path.startswith(unity.DATA):
                name = path[len(unity.DATA):].split(".split")[0]
                if "/" not in name and not name.endswith((".resS", ".resource", ".dll", ".dat", ".config", ".xml")) and name != "unity default resources":
                    out.add(name)
        return sorted(out)

    def font(self, wanted):
        for name in self.names():
            try:
                f = self.game.file(name)
                found = f.of_class(128)
            except (ValueError, KeyError, IndexError, struct.error):
                continue
            for p in found:
                if f.reader(p).string() == wanted:
                    return unity.read_font(f.reader(p))
        raise ValueError("brak fontu " + wanted)
