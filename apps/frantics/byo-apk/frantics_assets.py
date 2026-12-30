#!/usr/bin/env python3
"""BYO-APK: prepares the assets of the Frantics port from the user's own APK.

  python frantics_assets.py verify  app.apk
  python frantics_assets.py extract app.apk --out DIR
  python frantics_assets.py build   app.apk --target switch|vita|ios|deck --program BUILT --out FILE
"""
import csv
import io
import json
import math
import os
import struct
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
for folder in ("../../../shared/byo", "../../knowledge-is-power/byo-apk"):      # on the web page all files are in one folder
    if os.path.isdir(os.path.join(HERE, folder)):
        sys.path.append(os.path.join(HERE, folder))

import package as kit  # noqa: E402
import animation  # noqa: E402
import audio  # noqa: E402
import bundle  # noqa: E402
import mono  # noqa: E402
import ugui  # noqa: E402
import unity  # noqa: E402

LETTERS = "LiberationSans-Bold.ttf"         # part of the project; for letters that the fonts of the app lack
BUNDLES = "assets/Bundles/"
STYLES = ("Client_GrandstanderClassicBold_FatText", "Client_GrandstanderClassicRegular_ThinText", "Client_JunkyardPlush_ButtonText", "Client_JunkyardPlush_ToolTip",
          "Client_JunkyardPlush_TopBarTitle")
ANIMATOR, GAME_OBJECT, SPRITES = 95, 1, 687078895
# Scripts that the port does not need: Unity's own work, other machines' work and development.
SKIP = ("TMPro.TMP_FontAsset", "TMPro.TMP_SubMeshUI", "UnityEngine.EventSystems.", "KnapNok.Audio.", "KnapNok.ObjectPool", "NapNok.Build", "WWS", "ClientAITestRunner", "Runtime",
        "Frantics.NetworkDebugger", "Frantics.Core.MyNetworkManager", "UnityEngine.UI.GraphicRaycaster", "Frantics.Avatars.AvatarInfo/")
RULES = ("GameControlsMode", "Sabotage", "Missions", "GameSpecificMissions", "CallVibrationDuration", "CallVibrationInterval", "MessageVibrationDuration", "RaceStartVibrationLength",
         "m_FrameDefinitions", "m_EngineDefinitions", "m_WheelDefinitions", "m_BoostItemDefinitions", "m_BoosterDefinitions", "m_SpecialDefinitions")


class Frantics(kit.Game):
    program = "frantics"
    title = "Frantics"
    package = "com.playstation.frantics"
    certificate = "69d3595a7efec5818e299c6c8d71b06f701a07a49ed77401f022e5f738723fe4"
    apks = {"3abf3d79096cf8b6fb986c254737dc2c339fafb532dc59f5306e8caf37a5131e": "1.8"}
    icon = "res/mipmap-xxxhdpi-v4/app_icon.png"
    titles = {}

    def convert(self, apk_path, extra_path, target):
        with zipfile.ZipFile(apk_path) as z:
            yield from convert(z, target)


def compact(value):
    return json.dumps(value, ensure_ascii=False, separators=(",", ":")).encode()


class Screens:
    """Trees of objects with everything that their scripts know. Objects are "#number", pictures "s:name", other data "d:name"."""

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
            if root[0].startswith("level"):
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
        if not kind or kind.startswith(SKIP) or kind not in self.classes.table:
            return None
        key = self.names[at] or "%s-%d" % at
        if key not in self.data:
            self.data[key] = None
            self.data[key] = self.settle(at, kind, self.fields(at))
        return "d:" + key

    def settle(self, at, kind, values):
        if kind.endswith("Rules"):
            values = {k: v for k, v in values.items() if k in RULES}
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
        _, _, z, w = t["turn"]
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
            if kind and not kind.startswith(SKIP) and kind != "SpriteLoader":
                self.part((here[0], part), kind, node)
        node.pop("late", None)
        kids = [self.node((here[0], c)) for c in children]
        if kids:
            node["o"] = kids
        return node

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
            node["image"] = dict(self.graphic(v, on), raw=1)
        elif short == "TextMeshProUGUI":
            node["text"] = self.text(at, v, on)
        elif short == "Text":
            f = v["m_FontData"]
            out = dict(self.graphic(v, on), f=1, z=f["m_FontSize"], l=f["m_Alignment"], w=v["m_Text"])
            if f["m_BestFit"]:
                out["fit"] = [f["m_MinSize"], f["m_MaxSize"]]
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
        style = self.game.file(style[0]).reader(style[1]).string() if style else STYLES[0]
        low, across = v["m_textAlignment"] >> 8, v["m_textAlignment"] & 255
        colour = v["m_fontColor"]
        out = {"c": ugui.colour(colour), "f": STYLES.index(style) if style in STYLES else 1, "z": ugui.shorter(v["m_fontSize"]), "w": v["m_text"],
               "l": {1: 0, 2: 3, 4: 6}.get(low, 3) + {1: 0, 2: 1, 4: 2}.get(across, 1)}
        if v["m_enableVertexGradient"]:
            corners = v["m_fontColorGradient"]
            out["c2"] = [ugui.colour([a * b for a, b in zip(colour, corners[k])]) for k in ("topLeft", "bottomLeft")]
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
            clip, pictures = animation.clip(self.game.file(at[0]).reader(at[1]), ways)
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


# --- pictures -------------------------------------------------------------------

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


def atlas_sprites(z, small):
    """(name, picture, values) of all sprites of the atlases"""
    from PIL import Image
    b = bundle.Bundle(z.read(BUNDLES + "SpriteAtlasClient_" + ("lowres" if small else "master")))
    where, textures = {}, {}
    for n in b.of_class(SPRITES):
        for row in b.read(n)["m_RenderDataMap"]:
            where[json.dumps(row["first"])] = row["second"]

    def texture(n):
        if n not in textures:
            v = b.read(n)
            stream = v["m_StreamData"]
            data = b.streams[stream["path"].split("/")[-1]][stream["offset"]:stream["offset"] + stream["size"]] if stream["size"] else v["image data"]
            textures[n] = decoded(v["m_Width"], v["m_Height"], v["m_TextureFormat"], data)
        return textures[n]

    for n in b.of_class(ugui.SPRITE):
        v = b.read(n)
        at = where.get(json.dumps(v["m_RenderDataKey"])) or v["m_RD"]
        if not at["texture"]["m_PathID"]:
            continue
        whole, r, off, size = texture(at["texture"]["m_PathID"]), at["textureRect"], at["textureRectOffset"], v["m_Rect"]
        w, h = round(size["width"]), round(size["height"])
        x, y, cw, ch = int(r["x"]), int(r["y"]), math.ceil(r["x"] + r["width"] - 0.01) - int(r["x"]), math.ceil(r["y"] + r["height"] - 0.01) - int(r["y"])
        cut = whole.crop((x, whole.height - y - ch, x + cw, whole.height - y))
        if (cw, ch) != (w, h):
            full = Image.new("RGBA", (w, h))
            full.paste(cut, (int(off["x"]), h - int(off["y"]) - ch))
            cut = full
        yield v["m_Name"], cut, (v["m_PixelsToUnits"], [v["m_Border"][k] for k in "xyzw"])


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
    width, height, kind, data = texture_of(game, texture)
    whole = decoded(width, height, kind, data)
    x, y, w, h = rect
    return whole.crop((round(x), whole.height - round(y + h), round(x + w), whole.height - round(y))), (ppu, border)


def texture_of(game, at):
    """(width, height, format, bytes)"""
    r = game.file(at[0]).reader(at[1])
    r.string(), r.unpack("i"), ugui.flag(r)
    width, height, _, kind, _ = r.unpack("5i")
    r.unpack("2B"), r.align(), r.unpack("5if5i")            # how it is sampled
    size = r.unpack("i")
    data = r.data[r.pos:r.pos + size]
    r.pos += size
    r.align()
    offset, size = r.unpack("2I")
    source = r.string()
    return width, height, kind, game.raw(source.split("/")[-1])[offset:offset + size] if size else data


# --- texts ----------------------------------------------------------------------

def fonts(z, table, small):
    """{file: bytes} and for every language the font, shadow and thickness of the five styles"""
    import numpy as np
    from PIL import Image
    b = bundle.Bundle(z.read(BUNDLES + "FontAtlasClient"))
    assets, materials = {}, {}
    for n in b.of_class(ugui.BEHAVIOUR):
        v = b.read(n)
        if "m_FaceInfo" in v:
            assets[v["m_Name"]] = v
    for n in b.of_class(21):
        v = b.read(n)
        p = v["m_SavedProperties"]
        materials.setdefault(v["m_Name"], ({x["first"]: x["second"] for x in p["m_Floats"]}, {x["first"]: x["second"] for x in p["m_Colors"]}, v["m_ShaderKeywords"]))
    files, languages, numbers = {}, {}, {}

    def number(name):
        if name in numbers:
            return numbers[name]
        v = assets[name]
        i = v["m_fontInfo"]
        t = b.read(v["atlas"]["m_PathID"])
        w, h, data = t["m_Width"], t["m_Height"], t["image data"]
        if not data:
            s = t["m_StreamData"]
            data = b.streams[s["path"].split("/")[-1]][s["offset"]:s["offset"] + s["size"]]
        a = np.frombuffer(data, np.uint8, w * h).reshape(h, w)[::-1]
        padding, size = i["Padding"], 1
        if padding >= 20 and small:                         # very large letters
            size = 2
            a = np.asarray(Image.fromarray(np.ascontiguousarray(a)).resize((w // 2, h // 2), Image.BOX))
        out = io.BytesIO()
        Image.fromarray(np.ascontiguousarray(a)).save(out, "PNG", compress_level=6)
        glyphs = v["m_glyphInfoList"]
        k = i["Scale"] / i["PointSize"]                     # to parts of the size of the text
        head = struct.pack("<4s2i5f", b"SDF1", len(glyphs), len(out.getvalue()), size * i["PointSize"] / i["Scale"], (padding + 1) / size,
                           i["Ascender"] * k, -i["Descender"] * k, i["LineHeight"] * k)
        rows = [struct.pack("<I7f", c["id"], c["x"] / size, c["y"] / size, c["width"] / size, c["height"] / size, c["xOffset"] * k, c["yOffset"] * k, c["xAdvance"] * k)
                for c in sorted(glyphs, key=lambda c: c["id"])]
        numbers[name] = len(numbers)
        files["font/%d.sdf" % numbers[name]] = head + b"".join(rows) + out.getvalue()
        return numbers[name]

    for config in table["m_FontConfigs"]:
        style = STYLES.index(config["DefaultFontMaterialName"])
        for c in config["LanguageFontBundleConfig"]:
            reals, colours, words = materials[c["FontMaterialName"]]
            shade = colours["_UnderlayColor"]
            ratio, spread = reals["_ScaleRatioC"], reals["_GradientScale"]
            i = assets[c["FontAssetName"]]["m_fontInfo"]
            per = ratio * spread * i["Scale"] / i["PointSize"]
            face = colours["_FaceColor"]
            v = [number(c["FontAssetName"]), ugui.shorter(reals["_FaceDilate"] * reals["_ScaleRatioA"] / 2), ugui.colour([face[k] for k in "rgba"])]
            if "UNDERLAY_ON" in words:
                v += [ugui.colour([shade[k] for k in "rgba"])] + ugui.shorter((
                    reals["_UnderlayOffsetX"] * per, -reals["_UnderlayOffsetY"] * per, reals["_UnderlayDilate"] * ratio / 2, reals["_UnderlaySoftness"] * ratio))
            for code in c["LangCode"].split(","):
                languages.setdefault(code.strip().lower(), [None] * len(STYLES))[style] = v
    return files, languages


def texts(game):
    for key in sorted(game.resources):
        lang = key.split("/")[-1]
        if key.startswith("naploc/") and len(lang) == 5:
            rows = csv.reader(io.StringIO(unity.read_text(game.resource(key)).decode("utf-8-sig")), delimiter=";")
            yield lang, {r[1]: r[3] or r[2] for r in rows if len(r) > 3}


# --- all ------------------------------------------------------------------------

def convert(z, target):
    game = unity.Game(z)
    small = target == "vita"                                # its screen has 544 lines
    path = os.path.join(HERE, "frantics_schema.json")
    out = Screens(game, mono.Classes(path))
    out.late = set()

    roots = {}
    for level, name, below in (("level1", "ServerSelect", None), ("level5", "ClientObjects", "GenericClientUI")):
        f = game.file(level)
        for p, (cls, _, _) in f.objects.items():
            if cls in (ugui.TRANSFORM, ugui.RECT):
                owner, _, _, parent = out.transform((level, p))
                if not parent and out.scene.object(level, owner)[0] == name:
                    here = level, p
                    if below:
                        here = next((level, c) for c in out.transform(here)[2] if out.scene.object(level, out.transform((level, c))[0])[0] == below)
                    out.add(name, here)
                    roots[below or name] = out.numbers[level, out.transform(here)[0]]

    # What each minigame sets: its object for the screens and the list of the games.
    table = game.resources["rules/enabledgames"]
    table = table[0].split("/")[-1], table[1]
    levels = {}
    for g in out.fields(table)["m_gamesToPlay"]:
        rules = out.refer(table[0], g["gameRules"])
        levels[g["levelName"]] = {"title": g["displayName"], "about": g["Description"], "colour": ugui.colour(g["UIColor"]), "type": g["GameType"], "difficulty": g["Difficulty"],
                                  "gyro": g["UseGyro"], "modes": g["UsesMultipleGameModes"], "rules": rules, "off": g["disabled"]}
    build = game.file("globalgamemanagers")
    r = build.reader(build.of_class(141)[0])
    scenes = [r.string().split("/")[-1].split(".")[0] for _ in range(r.unpack("i"))]
    for i, scene in enumerate(scenes):
        if i < 2:
            continue
        level, f = "level%d" % i, game.file("level%d" % i)
        entry = levels[scene.split("_")[0]]
        for p in f.of_class(ugui.BEHAVIOUR):
            kind = out.script((level, p))[0]
            if kind == "Frantics.UIClient.UIClientGeneric":
                v = out.fields((level, p))
                entry["settings"] = out.refer(level, v["m_Setting"])
                entry["attention"] = v["GetUsersAttentionWhenControlsAreEnabled"]
            elif kind and kind.endswith("ClientManager"):
                entry["manager"] = out.resolve(level, out.fields((level, p)))

    # Objects that live through the whole program.
    font_table = sounds = None
    first = "sharedassets1.assets"
    lasting = {}
    for p in game.file(first).of_class(ugui.BEHAVIOUR):
        kind, _, _, _ = out.script((first, p))
        if kind == "Frantics.Core.FontManager":
            font_table = out.fields((first, p))
        elif kind == "KnapNok.Audio.AudioManagerData":
            sounds = out.fields((first, p))["m_SavedTree"]
        elif kind in ("Frantics.Core.AvatarDistributor", "Frantics.Boosts.BoostItemFactory", "VibrationManager", "Frantics.Core.SecretMissionManager"):
            lasting[kind.split(".")[-1]] = out.resolve(first, out.fields((first, p)))
    flow = game.resources["rules/flow/flowdefault"]
    lasting["Flow"] = out.resolve("", {k: v for k, v in out.fields((flow[0].split("/")[-1], flow[1])).items() if not isinstance(v, (tuple, list)) or isinstance(v, list) and "Curve" in k})
    out.write()
    yield "screens.json", compact({"trees": out.trees, "roots": roots, "levels": levels, "data": out.data, "lasting": lasting, "moves": out.animators}), "Układy i animacje ekranów"

    sprites = {}

    def add(name, image, values, late=False):
        ppu, (left, bottom, right, top) = values
        file = "%d" % len(sprites)
        sprites[name] = [file, *ugui.shorter((image.width, image.height, ppu / 100, left, top, right, bottom))]
        return "img/" + file, picture(image), "Grafika"

    for name, image, values in atlas_sprites(z, small):
        if name not in sprites:
            yield add(name, image, values)
    for name, at in out.sprites.items():
        base = name.split("~")[0]
        if base in sprites and (name in out.late or name != base):
            sprites.setdefault(name, sprites[base])
            continue
        if name in sprites:
            continue
        found = scene_sprite(out, at)
        if found:
            image, values = found
            limit = 512 if small else 2048
            if max(image.size) > limit:
                k = limit / max(image.size)
                values = values[0] * k, [b * k for b in values[1]]
                image = image.resize([max(1, round(s * k)) for s in image.size])
            yield add(name, image, values)
    for lang in ("en-gb", "ar-ar", "ja-jp", "ru-ru"):       # the name of the game in other letters
        b = bundle.Bundle(z.read(BUNDLES + "ImageClient_" + lang))
        for n in b.of_class(28):
            v = b.read(n)
            s = v["m_StreamData"]
            data = b.streams[s["path"].split("/")[-1]][s["offset"]:s["offset"] + s["size"]] if s["size"] else v["image data"]
            yield add("logo-" + lang, decoded(v["m_Width"], v["m_Height"], v["m_TextureFormat"], data), (100, (0, 0, 0, 0)))
            break
    yield "sprites.json", compact(sprites), "Rozmiary grafik"

    files, languages = fonts(z, font_table, small)
    for name, data in files.items():
        yield name, data, "Font"
    yield "fonts.json", compact(languages), "Style tekstów"
    for lang, words in texts(game):
        yield "text/%s.json" % lang, compact(words), "Teksty"

    headers = audio.SetupHeaders(z.read("lib/arm64-v8a/libunity.so"))
    wanted, kinds, done = {}, {}, {}
    for s in sounds:
        for clip in s["m_AudioData"]:
            wanted.setdefault(clip.lower(), []).append(s)
    for name in sorted(z.namelist()):
        if not name.startswith(BUNDLES + "AudioClient"):
            continue
        lang = name[len(BUNDLES + "AudioClient") + 1:]
        b = bundle.Bundle(z.read(name))
        for row in b.read(b.of_class(142)[0])["m_Container"]:
            clip = row["first"].lower()
            number = row["second"]["asset"]["m_PathID"]
            if b.objects.get(number, (0,))[0] != 83:
                continue
            v = b.read(number)["m_Resource"]
            data = b.streams[v["m_Source"].split("/")[-1]][v["m_Offset"]:v["m_Offset"] + v["m_Size"]]
            file = ("%s/" % lang if lang else "") + clip.split("/")[-1].rsplit(".", 1)[0]
            yield "snd/%s.ogg" % file, audio.fsb_to_ogg(data, headers), "Dźwięk"
            # Spoken words are listed once, with "*" for the language.
            for s in wanted.get(clip, ()) if lang in ("", "en-gb") else ():
                e = kinds.setdefault("%08x" % (s["m_UniqueId"] & 0xFFFFFFFF), {"name": s["m_ID"], "volume": ugui.shorter(s["m_Volume"]), "loop": int(s["m_Loop"]), "files": []})
                e["files"].append(file.replace("en-gb/", "*/"))
    yield "sounds.json", compact(kinds), "Lista dźwięków"
    for folder in (HERE, os.path.join(HERE, "../../../shared/fonts")):
        if os.path.isfile(os.path.join(folder, LETTERS)):
            with open(os.path.join(folder, LETTERS), "rb") as f:
                yield "font/more.ttf", f.read(), "Font projektu (Liberation Sans)"
            break
    else:
        raise ValueError("brak pliku " + LETTERS)


GAME = Frantics()


def build(apk_path, target, program, progress=None):
    return kit.build(GAME, apk_path, target, program, progress)


if __name__ == "__main__":
    sys.exit(kit.main(GAME))
