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
import audio  # noqa: E402
import bundle  # noqa: E402
import mono  # noqa: E402
import screens  # noqa: E402
import ugui  # noqa: E402
import unity  # noqa: E402
from screens import compact, decoded, picture, scene_sprite  # noqa: E402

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


class Screens(screens.Screens):
    skip = SKIP
    styles = STYLES
    rules = RULES

# --- pictures -------------------------------------------------------------------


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
