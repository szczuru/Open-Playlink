#!/usr/bin/env python3
"""BYO-APK: prepares the assets of the Melbits World port from the user's own APK.

  python melbits_assets.py verify  app.apk
  python melbits_assets.py extract app.apk --out DIR
  python melbits_assets.py build   app.apk --target switch|vita|ios|deck --program BUILT --out FILE
"""
import io
import json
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
import figures  # noqa: E402
import mono  # noqa: E402
import screens  # noqa: E402
import ugui  # noqa: E402
import unity  # noqa: E402

LETTERS = "LiberationSans-Bold.ttf"         # part of the project; for letters that the fonts of the app lack
SCENE, FIRST = "level1", "sharedassets0.assets"
FONT, SOUND, CANVAS, OVERRIDE, CONTROLLER = 128, 83, 223, 221, 91
UNUSED = ("GoogleAnalyticsClient", "FirebaseAnalyticsSender", "SendToGoogleForms", "SimpleGoogleAnalytics")       # statistics: the port sends none
LINKS = ("linkForAndroid", "linkForIOS", "termsAndConditionsLink")
STATES = ("idle", "Thanks", "dance", "appear")              # the ones of a Melbit that the phone shows


class Melbits(kit.Game):
    program = "melbits-world"
    title = "Melbits World"
    package = "com.melbot.melbitsworldplaylinkps4"
    certificate = "81ef005d28ad24815399d4f18c105b358a61d8f2a65b42b84ba54264408b5ef7"
    apks = {"40c4d703f68bb4a574a70921dfd54d263a4293c1efdf72192d35c588f140199c": "1.9"}
    icon = "res/drawable-xxxhdpi-v4/app_icon.png"

    def convert(self, apk_path, extra_path, target):
        with zipfile.ZipFile(apk_path) as z:
            yield from convert(z, target)


class Screens(screens.Screens):
    # What the port does itself, and development.
    skip = screens.Screens.skip + ("I2.Loc.LocalizeTarget", "Reporter", "UnityEngine.EventSystems", "SaveGameAsset", "MelbitsFactory", "NatCam", "AnimatorControllerWrapper", "MergedBone")
    fonts = ("Roboto-BlackItalic", "ROBOTO-MEDIUM", "ROBOTO-BOLDITALIC", "Melbittt", "ROBOTO-MEDIUMITALIC")
    older = raws = plain = True

    def __init__(self, game, classes):
        super().__init__(game, classes)
        self.scene = ugui.Scene(game, SCENE)
        self.sounds = {}

    def refer(self, base, link):
        at = self.scene.follow(base, link)
        if at and "unity" not in at[0]:
            f = self.game.file(at[0])
            if f.objects[at[1]][0] == SOUND:
                name = f.reader(at[1]).string()
                self.sounds[name] = at
                return "a:" + name
            if f.objects[at[1]][0] in (114, 1, 4, 224) and at[0] != SCENE and self.owner(at)[1] and self.apart(at):
                return None                                 # a figure or an effect
        return super().refer(base, link)

    def apart(self, at):
        """Prefabs without a rectangle at the top belong to the 3D world."""
        part = self.scene.object(*self.owner(at))[2][0]
        while self.transform((at[0], part))[3]:
            part = self.transform((at[0], part))[3]
        return self.game.file(at[0]).objects[part][0] != ugui.RECT

    def node(self, here):
        node = super().node(here)
        f = self.game.file(here[0])
        for part in self.scene.object(here[0], self.transform(here)[0])[2]:
            if f.objects[part][0] == CANVAS:
                r = f.reader(part)
                ugui.pointer(r)
                on, mode = ugui.flag(r), r.unpack("i")
                ugui.pointer(r), r.unpack("f"), r.unpack("5B"), r.align(), r.unpack("2i")
                node.setdefault("x", {})["Canvas"] = dict(node.get("x", {}).get("Canvas", {}), order=r.unpack("h"), camera=int(mode == 1), on=int(on))
        return node

    def part(self, at, kind, node):
        short = kind.split(".")[-1]
        if short == "Localize":
            node.setdefault("x", {})[short] = {"term": self.fields(at)["mTerm"]}
            return
        if short == "CanvasScaler":
            v = self.fields(at)
            node.setdefault("x", {}).setdefault("Canvas", {}).update(size=ugui.shorter(v["m_ReferenceResolution"]), match=ugui.shorter(v["m_MatchWidthOrHeight"]))
            return
        if short in UNUSED:
            return
        super().part(at, kind, node)
        for link in LINKS:
            node.get("x", {}).get(short, {}).pop(link, None)
        if short == "Button" and self.script(at)[2]:
            calls = []
            for c in self.fields(at)["m_OnClick"]["m_PersistentCalls"]["m_Calls"]:
                target = self.scene.follow(at[0], c["m_Target"])
                if target and c["m_MethodName"]:
                    owner = self.refer(at[0], c["m_Target"])
                    args = c["m_Arguments"]
                    mode = c["m_Mode"]
                    value = {2: self.refer(at[0], args["m_ObjectArgument"]), 3: args["m_IntArgument"], 4: ugui.shorter(args["m_FloatArgument"]), 5: args["m_StringArgument"], 6: args["m_BoolArgument"]}.get(mode)
                    calls.append([(self.script(target)[0] or "").split(".")[-1] if self.game.file(target[0]).objects[target[1]][0] == ugui.BEHAVIOUR else "", c["m_MethodName"], value, owner])
            node.setdefault("x", {})["Button"] = calls


def string(data, o):
    n = struct.unpack_from("<i", data, o)[0]
    if not 0 <= n < 20000:
        raise ValueError
    return data[o + 4:o + 4 + n].decode("utf-8"), o + 4 + n + 3 & ~3


def texts(data):
    """({term: texts in all languages}, codes of the languages) of I2 Localization: the terms begin where the first plausible one is, the languages stand before them"""
    def term(o):
        name, o = string(data, o)
        if not 0 <= struct.unpack_from("<i", data, o)[0] < 20:
            raise ValueError
        _, o = string(data, o + 4)
        n = struct.unpack_from("<i", data, o)[0]
        if not 0 <= n < 40:
            raise ValueError
        o += 4
        words = []
        for _ in range(n):
            s, o = string(data, o)
            words.append(s)
        o = o + 4 + struct.unpack_from("<i", data, o)[0] + 3 & ~3
        n = struct.unpack_from("<i", data, o)[0]
        o += 4
        for _ in range(n):
            _, o = string(data, o)
        return name, words, o

    for start in range(0, len(data) - 8, 4):
        n = struct.unpack_from("<i", data, start)[0]
        if not 50 < n < 3000:
            continue
        try:
            o, out = start + 4, {}
            for _ in range(n):
                name, words, o = term(o)
                out[name] = words
        except (ValueError, struct.error, UnicodeDecodeError):
            continue
        if len(out) < n // 2:                               # a row of zeros
            continue
        count = max(len(w) for w in out.values())
        for at in range(0, start, 4):                       # [name, code, flags] of every language
            if struct.unpack_from("<i", data, at)[0] != count:
                continue
            try:
                codes, p = [], at + 4
                for _ in range(count):
                    name, p = string(data, p)
                    code, p = string(data, p)
                    if not name or not 2 <= len(code) <= 7:
                        raise ValueError
                    codes.append(code)
                    p += 4
                return out, codes
            except (ValueError, struct.error, UnicodeDecodeError):
                continue
    raise ValueError("brak tekstów / no texts")


def truetype(data):
    """The file of the font within the object of Unity."""
    for mark in (b"\0\1\0\0", b"OTTO"):
        at = data.find(mark)
        while at >= 4:
            size = struct.unpack_from("<i", data, at - 4)[0]
            if 1000 < size <= len(data) - at and struct.unpack_from(">H", data, at + 4)[0] < 40:
                return data[at:at + size]
            at = data.find(mark, at + 1)
    return None


def script(out, base, name, owner=None):
    """The first component of this class, of this object"""
    for p in out.game.file(base).of_class(ugui.BEHAVIOUR):
        kind, o, _, _ = out.script((base, p))
        if kind and kind.split(".")[-1] == name and owner in (None, o):
            return base, p
    raise ValueError("brak skryptu " + name)


def place_of(out, at):
    return at[0], out.scene.object(*at)[2][0]


def melbits(out, world, small):
    """What a Melbit is made of, with the numbers that the PS4 uses: CRC-32 of "pack_name"."""
    game, scene = out.game, out.scene
    packs = {}
    for link in out.fields(script(out, SCENE, "SaveGameAssetProvider"))["saveGameAssetPacks"]:
        at = scene.follow(SCENE, link)
        v = out.fields(at)
        entries = {}
        for item in v["saveGameAssets"]:
            thing = next(x for x in item.values() if isinstance(x, tuple))
            name = next(x for x in item.values() if isinstance(x, str))
            entries[animation.crc("%s_%s" % (out.names[at], name))] = scene.follow(at[0], thing)
        packs[out.names[at]] = entries
    parts = {"bodies": {}, "arms": {}, "faces": {}, "palettes": {}, "sheets": {}, "ears": {}, "props": {}, "sounds": {}, "moves": {}, "shapes": {}}
    pictures = []
    for number, at in packs["BodyMaterials"].items():
        parts["bodies"][number] = world.material(at)[0]
    for number, at in packs["Arms"].items():
        parts["arms"][number] = world.mesh(at, [None] * len(world.read_parts(at)))
    for number, at in packs["FaceMeshes"].items():
        parts["faces"][number] = world.mesh(at, [None] * len(world.read_parts(at)))
    for number, at in packs["FacePalettes"].items():
        parts["palettes"][number] = [ugui.shorter(v[:3]) for v in out.fields(at).values() if isinstance(v, tuple) and len(v) == 4]
    names = {}
    for number, at in packs["FaceTextures"].items():
        image = screens.decoded(*screens.texture_of(game, at)).convert("RGBA")
        names[at] = number
        if small and image.width > 512:
            image = figures.Image.merge("RGBA", [c.resize((512, 512)) for c in image.split()])          # the last one is no transparency
        file = "face-%d" % len(pictures)
        pictures.append(("img/" + file, screens.picture(image), "Twarz"))
        parts["sheets"][number] = file
    for number, at in packs["HeadProps"].items():
        parts["ears"][number] = world.tree(place_of(out, at))
    for number, at in packs["SfxPacks"].items():
        parts["sounds"][number] = [out.refer(at[0], link) for link in out.fields(at)["_audioClips"][:2]]
    seen = {}
    for number, at in packs["Props"].items():
        v = out.fields(at)
        shapes = []
        for link in v["prefabs"]:
            thing = scene.follow(at[0], link)
            if thing and thing not in seen:
                seen[thing] = world.tree(place_of(out, thing))
            shapes.append(seen.get(thing))
        palette = scene.follow(at[0], v["palette"])
        prop = {"n": out.names[at], "on": shapes, "type": v["type"], "at": v["bipParentType"], "with": v["compatibleWithType"], "ears": 1 - v["hideEars"], "back": v["bShowBack"],
                "not": [names[t] for t in (scene.follow(at[0], link) for link in v["incompatibleFaces"]) if t in names]}
        if palette:
            prop["c"] = [ugui.shorter(c[:3]) for c in out.fields(palette).values() if isinstance(c, tuple) and len(c) == 4]
        icon = scene.follow(at[0], v["icon"])
        if icon:
            prop["icon"] = out.sprite(icon)
        parts["props"][number] = prop

    # Movements: a controller of its own, which replaces the clips of the common one.
    common = {}
    for p in game.file(FIRST).of_class(CONTROLLER):
        r = game.file(FIRST).reader(p)
        if r.string() == "melbit_adult_hub":
            control, clips = animation.controller(game.file(FIRST).reader(p))
            clips = [scene.follow(FIRST, c) for c in clips]
            common = {s["n"]: clips[s["c"]] for s in control["s"] if s["n"] in STATES}
    ways = None
    for number, at in packs["MelbitPrefabs"].items():
        top = place_of(out, at)
        name = scene.object(*at)[0]
        if "ClientSelection" not in name:
            continue
        base = out.fields(script(out, at[0], "ProceduralBase", at[1]))
        model = out.owner((at[0], base["_bodyAnimator"][1]))
        if ways is None:
            ways = {}

            def walk(p, way):
                for c in out.transform((at[0], p))[2]:
                    n = way + scene.object(at[0], out.transform((at[0], c))[0])[0]
                    ways[animation.crc(n)] = n
                    walk(c, n + "/")
            walk(place_of(out, model)[1], "")
        parts["shapes"][number] = dict(world.tree(top), kind=base["_shape"])
    for number, at in packs["AnimatorControllers"].items():
        f = game.file(at[0])
        r = f.reader(at[1])
        name = r.string()
        if not name.endswith("_hub") or f.objects[at[1]][0] != OVERRIDE:
            continue
        ugui.pointer(r)
        instead = {}
        for _ in range(r.unpack("i")):
            old, new = scene.follow(at[0], ugui.pointer(r)), scene.follow(at[0], ugui.pointer(r))
            instead[old] = new or old
        parts["moves"][number] = [world.movement(instead.get(common[s], common[s]), ways) for s in STATES]
    faces = {}
    for p in game.file(FIRST).of_class(CONTROLLER):
        r = game.file(FIRST).reader(p)
        if r.string() == "MelbitFaceController":
            control, clips = animation.controller(game.file(FIRST).reader(p))
            for s in control["s"]:
                if s["n"] in ("face_idle", "face_laught", "face_happy"):
                    at = scene.follow(FIRST, clips[s["c"]])
                    faces[s["n"]] = frames(game.file(at[0]).reader(at[1]))
    parts["expressions"] = faces
    return parts, pictures


def virus_moves(out, world, viruses):
    """{controller: {step: number of the movement}}"""
    def down(node, name):
        if node["n"] == name:
            return node
        return next(filter(None, (down(k, name) for k in node.get("o", ()))), None)

    def ways(node, way, found):
        for k in node.get("o", ()):
            found[animation.crc(way + k["n"])] = way + k["n"]
            ways(k, way + k["n"] + "/", found)
        return found

    found = {}
    game, file = out.game, "sharedassets1.assets"
    for controller, node in (("virus_1_app", down(viruses["accel"], "virus_1_screen")), ("virus_3_app", down(down(viruses["tap"], "virus_3_screen1"), "Model"))):
        for p in game.file(file).of_class(CONTROLLER):
            if game.file(file).reader(p).string() != controller:
                continue
            control, clips = animation.controller(game.file(file).reader(p))
            found[controller] = {s["n"]: world.movement(out.scene.follow(file, clips[s["c"]]), ways(node, "", {})) for s in control["s"] if s["c"] >= 0}
    return found


def frames(r):
    """The pictures of a face: [length, [[time, number of the picture], ...]]"""
    name = "frame"
    animation.PROPERTIES[animation.crc(name)] = name
    clip, _ = animation.clip(r, Any(), True)
    for _, what, keys in clip["k"]:
        if what == name:
            return [clip["l"], [[k[0], round(k[4])] for k in keys]]
    raise ValueError("brak mimiki")


class Any(dict):
    def __contains__(self, key):
        return True

    def __missing__(self, key):
        return ""


def convert(z, target):
    game = unity.Game(z)
    game.before2018 = True
    small = target == "vita"                                # its screen has 544 lines
    out = Screens(game, mono.Classes(os.path.join(HERE, "melbits_schema.json"), False))
    f = game.file(SCENE)
    roots = [p for p, (cls, *_) in f.objects.items() if cls in (ugui.TRANSFORM, ugui.RECT) and not out.transform((SCENE, p))[3]]
    for p in roots:                                         # numbers first: objects mean one another
        out.add("scene", (SCENE, p))
    out.write()

    world = figures.Figures(out)
    parts, faces = melbits(out, world, small)
    viruses = {}
    for name, key in (("VirusAccelEvent", "accel"), ("VirusTapEvent", "tap"), ("VirusVoxelEvent", "voxel")):
        for p in f.of_class(1):
            if out.scene.object(SCENE, p)[0] == name:
                viruses[key] = world.tree(place_of(out, (SCENE, p)), lambda n: n.startswith("Canvas"))
    viruses["moves"] = virus_moves(out, world, viruses)
    cubes = next(p for p in f.of_class(1) if out.scene.object(SCENE, p)[0] == "voxel_ (1)")
    part = next(p for p in out.scene.object(SCENE, cubes)[2] if f.objects[p][0] == figures.RENDERER)
    viruses["snot"] = world.material(world.renderer((SCENE, part), False)[1][0])[0]
    keep = {k: t for k, t in out.trees.items()}
    yield "screens.json", screens.compact({"trees": keep, "moves": out.animators, "data": out.data}), "Układy ekranów"
    yield "models.json", screens.compact({"meshes": world.meshes, "materials": world.materials, "moves": world.moves, "melbits": parts, "viruses": viruses}), "Postacie"
    yield "models.bin", bytes(world.data), "Siatki i ruchy postaci"
    yield from faces

    sprites = {}
    limit = 512 if small else 1024
    for name, at in out.sprites.items():
        if name.startswith("t:"):
            if max(at[1][2:]) > 1.5:                        # one tile of a pattern: the port repeats it
                image = screens.raw_picture(out, at[0], (0, 0, 1, 1))
                image = image.resize((limit // 2, limit // 2))
                values = (limit / 2 / (4096 / at[1][2]) * 100, (0, 0, 0, 0))
            else:
                image, values = screens.raw_picture(out, *at), (100, (0, 0, 0, 0))
        else:
            found = screens.scene_sprite(out, at)
            if not found:
                continue
            image, values = found
        size = max(image.size)
        if size > limit:
            k = limit / size
            image, values = image.resize([max(1, round(s * k)) for s in image.size]), (values[0] * k, [b * k for b in values[1]])
        ppu, (left, bottom, right, top) = values
        file = "%d" % len(sprites)
        sprites[name] = [file, *ugui.shorter((image.width, image.height, ppu / 100, left, top, right, bottom))]
        yield "img/" + file, screens.picture(image), "Grafika"
        if name == "DefaulAvatarSelphie":                   # of a player without a photo: it goes to the PS4
            face, jpeg = image.convert("RGBA"), io.BytesIO()
            back = figures.Image.new("RGBA", face.size, (255, 255, 255, 255))
            back.alpha_composite(face)
            back.convert("RGB").resize((256, 256)).save(jpeg, "JPEG", quality=85)
            yield "avatar.jpg", jpeg.getvalue(), "Grafika"
    yield "sprites.json", screens.compact(sprites), "Rozmiary grafik"

    words = game.file(game.resources["i2languages"][0].split("/")[-1])
    start, size = max((v[1:3] for v in words.objects.values()), key=lambda v: v[1])
    all_texts, languages = texts(words.data[start:start + size])
    for i, lang in enumerate(languages):
        said = {k: v[i] for k, v in all_texts.items() if len(v) > i and v[i].strip()}
        if len(said) > 50:
            yield "text/%s.json" % lang.lower(), screens.compact({k: said.get(k) or v[0] for k, v in all_texts.items() if v and v[0]}), "Teksty"
    # The game has no Polish: a translation that is part of this project.
    with open(os.path.join(HERE, "polish.json"), encoding="utf-8") as f:
        polish = json.load(f)
    yield "text/pl.json", screens.compact({k: polish.get(k) or v[0] for k, v in all_texts.items() if v and v[0]}), "Teksty"

    for file in (FIRST, "sharedassets1.assets"):
        for number in game.file(file).of_class(FONT):
            r = game.file(file).reader(number)
            name = r.string()
            if name in out.fonts:
                yield "font/%d.ttf" % out.fonts.index(name), truetype(r.data), "Font"
    headers = audio.SetupHeaders(z.read("lib/arm64-v8a/libunity.so"))
    heard = {}
    for name, at in out.sounds.items():
        r = game.file(at[0]).reader(at[1])
        source, offset, size = unity.read_audio(r)
        bank = game.raw(source.split("/")[-1])[offset:offset + size]
        if struct.unpack_from("<I", bank, 24)[0] == 7:
            r = game.file(at[0]).reader(at[1])
            r.string()
            _, channels, rate, _ = r.unpack("4i")
            heard[name], data = name + ".wav", audio.adpcm_to_wav(bank, rate, channels)
        else:
            heard[name], data = name + ".ogg", audio.fsb_to_ogg(bank, headers)
        yield "snd/" + heard[name], data, "Dźwięk"
    yield "sounds.json", screens.compact(heard), "Lista dźwięków"
    for folder in (HERE, os.path.join(HERE, "../../../shared/fonts")):
        if os.path.isfile(os.path.join(folder, LETTERS)):
            with open(os.path.join(folder, LETTERS), "rb") as file:
                yield "font/more.ttf", file.read(), "Font projektu (Liberation Sans)"
            break
    else:
        raise ValueError("brak pliku " + LETTERS)


GAME = Melbits()


def build(apk_path, target, program, progress=None):
    return kit.build(GAME, apk_path, target, program, progress)


if __name__ == "__main__":
    sys.exit(kit.main(GAME))
