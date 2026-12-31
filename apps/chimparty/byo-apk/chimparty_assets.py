#!/usr/bin/env python3
"""BYO-APK: prepares the assets of the Chimparty port from the user's own APK.

  python chimparty_assets.py verify  app.apk
  python chimparty_assets.py extract app.apk --out DIR
  python chimparty_assets.py build   app.apk --target switch|vita|ios|deck --program BUILT --out FILE
"""
import csv
import io
import os
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
for folder in ("../../../shared/byo", "../../knowledge-is-power/byo-apk"):      # on the web page all files are in one folder
    if os.path.isdir(os.path.join(HERE, folder)):
        sys.path.append(os.path.join(HERE, folder))

import package as kit  # noqa: E402
import audio  # noqa: E402
import bundle  # noqa: E402
import letters  # noqa: E402
import mono  # noqa: E402
import screens  # noqa: E402
import ugui  # noqa: E402
import unity  # noqa: E402
from screens import compact, decoded, picture, scene_sprite  # noqa: E402

LETTERS = "LiberationSans-Bold.ttf"         # part of the project; for letters that the fonts of the app lack
BUNDLES = "assets/Bundles/"
SCENE = "level2"
FONT = "bango_pro SDF"
STYLES = tuple(FONT + " " + s for s in ("DropShadow", "Material", "MetallicDropShadow", "DropShadowBig", "BevelDropShadow", "BevelDropShadow_new"))
# Scripts that the port does not need: Unity's own work, other machines' work and development.
SKIP = ("TMPro.TMP_FontAsset", "TMPro.TMP_SubMeshUI", "UnityEngine.EventSystems.", "UnityEngine.UI.GraphicRaycaster", "NapNok.Audio.", "NapNok.ObjectPool", "NapNok.Build",
        "Chimparty.Core.MyNetworkManager", "Chimparty.Audio.")


class Chimparty(kit.Game):
    program = "chimparty"
    title = "Chimparty"
    package = "com.napnokgames.chimparty"
    certificate = "69d3595a7efec5818e299c6c8d71b06f701a07a49ed77401f022e5f738723fe4"
    apks = {"09a9263cbea923dca121bc315a53203266d57b73b2c882977799f7c3baf8d154": "1.2"}
    icon = "res/mipmap-xxxhdpi-v4/app_icon.png"
    titles = {}

    def convert(self, apk_path, extra_path, target):
        with zipfile.ZipFile(apk_path) as z:
            yield from convert(z, target)


class Screens(screens.Screens):
    skip = SKIP
    styles = STYLES
    plain = packed = True


def fonts(z, table, small):
    wanted = [(code.strip().lower(), i, c["ReplacementFontName"], style.replace(FONT, c["ReplacementFontName"], 1))
              for c in table["m_FontConfigs"][0]["LangConfigs"] for code in c["ForLangCodes"].split(",") for i, style in enumerate(STYLES)]
    return letters.fonts(bundle.Bundle(z.read(BUNDLES + "Fonts")), wanted, len(STYLES), small)


def texts(game):
    for key in sorted(game.resources):
        lang = key.split("/")[-1]
        if key.startswith("naploc/") and len(lang) == 5:
            rows = csv.reader(io.StringIO(unity.read_text(game.resource(key)).decode("utf-8-sig")), delimiter=";")
            yield lang, {r[1]: (r[3] or r[2]).replace("\\n", "\n") for r in rows if len(r) > 3}


def convert(z, target):
    game = unity.Game(z)
    small = target == "vita"                                # its screen has 544 lines
    out = Screens(game, mono.Classes(os.path.join(HERE, "chimparty_schema.json")))

    def resource(key):
        file, number = game.resources[key]
        file = file.split("/")[-1]
        return out.resolve(file, out.fields((file, number)))

    f = game.file(SCENE)
    for p, (cls, _, _) in f.objects.items():
        if cls in (ugui.TRANSFORM, ugui.RECT):
            owner, _, _, parent = out.transform((SCENE, p))
            if not parent and out.scene.object(SCENE, owner)[0] == "ClientContext":
                out.add("ClientContext", (SCENE, p))

    font_table = sounds = None
    lasting = {}
    for level in (SCENE, "sharedassets2.assets"):
        for p in game.file(level).of_class(ugui.BEHAVIOUR):
            kind = (out.script((level, p))[0] or "").split(".")[-1]
            if kind == "FontManager":
                font_table = out.fields((level, p))
            elif kind == "AudioManagerData":
                sounds = out.fields((level, p))["m_SavedTree"]
            elif kind == "AvatarDistributor":
                lasting[kind] = out.resolve(level, out.fields((level, p)))
    flow = resource("rules/flow/flowdefault")
    lasting["Flow"] = {k: v for k, v in flow.items() if k.startswith("ControlButton")}
    lasting["Themes"] = {str(t["Theme"]): [t["Background"], t["Decal"]] for t in resource("rules/themeicons/themeassetsettings")["m_ThemeAssets"]}
    lasting["Games"] = [dict({k: g[k] for k in ("displayName", "levelName", "coreMechanic", "disabled", "GameIcon", "VisibleOnClient", "OrderInGameList", "IsTeamGame")},
                             themes=[[t["Theme"], t["Disabled"], t["VisibleOnClient"]] for t in g["availableThemes"]]) for g in resource("rules/enabledgames")["m_gamesToPlay"]]
    out.write()
    yield "screens.json", compact({"trees": out.trees, "data": out.data, "lasting": lasting, "moves": out.animators}), "Układy i animacje ekranów"

    sprites = {}

    def add(name, image, values):
        ppu, (left, bottom, right, top) = values
        file = "%d" % len(sprites)
        sprites[name] = [file, *ugui.shorter((image.width, image.height, ppu / 100, left, top, right, bottom))]
        return "img/" + file, picture(image), "Grafika"

    for name, at in out.sprites.items():
        found = scene_sprite(out, at)
        if found:
            image, values = found
            limit = 512 if small else 2048
            if max(image.size) > limit:
                k = limit / max(image.size)
                values = values[0] * k, [b * k for b in values[1]]
                image = image.resize([max(1, round(s * k)) for s in image.size])
            yield add(name, image, values)
    file, number = game.resources["dummypics/avatar_default_selfie"]        # sent when there is no camera
    yield add("selfie", scene_sprite(out, (file.split("/")[-1], number))[0].convert("RGB").resize((256, 256)), (100, (0, 0, 0, 0)))
    for name in sorted(z.namelist()):                       # the name of the game in other letters
        if name.startswith(BUNDLES + "LocalizedImages_"):
            b = bundle.Bundle(z.read(name))
            for n in b.of_class(28):
                v = b.read(n)
                s = v["m_StreamData"]
                data = b.streams[s["path"].split("/")[-1]][s["offset"]:s["offset"] + s["size"]] if s["size"] else v["image data"]
                yield add("logo-" + name[-5:], decoded(v["m_Width"], v["m_Height"], v["m_TextureFormat"], data), (100, (0, 0, 0, 0)))
    yield "sprites.json", compact(sprites), "Rozmiary grafik"

    files, languages = fonts(z, font_table, small)
    for name, data in files.items():
        yield name, data, "Font"
    yield "fonts.json", compact({k: v for k, v in languages.items() if "naploc/" + k in game.resources}), "Style tekstów"
    for lang, words in texts(game):
        yield "text/%s.json" % lang, compact(words), "Teksty"

    b = bundle.Bundle(z.read(BUNDLES + "AudioClient"))
    clips, kinds = {}, {}
    for row in b.read(b.of_class(142)[0])["m_Container"]:
        number = row["second"]["asset"]["m_PathID"]
        if b.objects.get(number, (0,))[0] == 83 and "missingsound" not in row["first"].lower():
            clip = b.read(number)
            v = clip["m_Resource"]
            data = b.streams[v["m_Source"].split("/")[-1]][v["m_Offset"]:v["m_Offset"] + v["m_Size"]]
            clips[row["first"].lower()] = file = row["first"].lower().split("/")[-1].rsplit(".", 1)[0]
            yield "snd/%s.wav" % file, audio.adpcm_to_wav(data, clip["m_Frequency"], clip["m_Channels"]), "Dźwięk"
    for s in sounds:
        files = [clips[c.lower()] for c in s["m_AudioData"] if c.lower() in clips]
        if files:
            kinds["%08x" % (s["m_UniqueId"] & 0xFFFFFFFF)] = {"name": s["m_ID"], "volume": ugui.shorter(s["m_Volume"]), "loop": int(s["m_Loop"]), "files": files}
    yield "sounds.json", compact(kinds), "Lista dźwięków"
    for folder in (HERE, os.path.join(HERE, "../../../shared/fonts")):
        if os.path.isfile(os.path.join(folder, LETTERS)):
            with open(os.path.join(folder, LETTERS), "rb") as f:
                yield "font/more.ttf", f.read(), "Font projektu (Liberation Sans)"
            break
    else:
        raise ValueError("brak pliku " + LETTERS)


GAME = Chimparty()


def build(apk_path, target, program, progress=None):
    return kit.build(GAME, apk_path, target, program, progress)


if __name__ == "__main__":
    sys.exit(kit.main(GAME))
