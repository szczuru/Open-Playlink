#!/usr/bin/env python3
"""BYO-APK: prepares the assets of the UNO port from the user's own APK.

  python uno_assets.py verify  app.apk
  python uno_assets.py extract app.apk --out DIR
  python uno_assets.py build   app.apk --target switch|vita|ios|deck --program BUILT --out FILE
"""
import io
import json
import os
import re
import struct
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
for folder in ("../../../shared/byo", "../../knowledge-is-power/byo-apk"):      # on the web page all files are in one folder
    if os.path.isdir(os.path.join(HERE, folder)):
        sys.path.append(os.path.join(HERE, folder))

import package as kit  # noqa: E402
import audio  # noqa: E402
import mono  # noqa: E402
import scene  # noqa: E402
import screens  # noqa: E402
import unity  # noqa: E402

LETTERS = "LiberationSans-Bold.ttf"         # part of the project; for letters that the fonts of the app lack
SCALE = {"ios": 1, "deck": 0.75, "switch": 0.75, "vita": 0.5}   # of the pictures: the screens have 1440 lines, the devices fewer
LARGEST = {"ios": 2048, "deck": 1024, "switch": 1024, "vita": 1024}     # side of a texture of the meshes
SCENES = {"menu": "level1", "lobby": "level2", "match": "level3", "loading": "level4", "online": "level6", "tutorial": "level8"}
PREFIXES = ("prefabs/ui/", "prefabs/ingame/", "prefabs/tutorial/", "theme/", "loading/")
TEXTURES = ("loading/", "texture/titlescreen/title_page", "texture/titlescreen/ui_bg_light")
LEFT = ("prefabs/ingame/gamescene", "prefabs/ui/uplaypopup", "prefabs/ui/teaser", "prefabs/ui/splashscreen", "prefabs/ui/playercard/", "prefabs/ui/contactinformation",
        "prefabs/ui/titlescreen/wifihotspot", "prefabs/ui/titlescreen/enterip")
ATLASES = ("GameUI", "Common1", "Common", "CommonBg", "GameBgUI", "MatchSetup", "HUDResources", "PauseMenuResources", "atlas_ThemePicker", "HelpOption", "TutorialResources", "SpecialRuleBook",
           "ChooseAvaChangeName")
LANGUAGES = ("pt", "nl", "en", "fr", "de", "it", "ja", "ru", "zh", "es", "zt")     # in the order of the app; the last one is traditional Chinese


class Uno(kit.Game):
    program = "uno"
    title = "UNO"
    package = "com.ubisoft.unoplaylink"
    certificate = "4e4bfc3ad8ed8073ead723ba9953e1667d8a4446130d4f1b7f60ddb5d86183ee"
    apks = {"2147362df93d19b2f88922baacde085cc9963e8ea4b9879170771d22cade5e37": "1.0.2"}
    icon = "res/drawable-xxxhdpi-v4/app_icon.png"

    def convert(self, apk_path, extra_path, target):
        with zipfile.ZipFile(apk_path) as z:
            yield from convert(z, target)


def compact(value):
    return json.dumps(value, ensure_ascii=False, separators=(",", ":")).encode()


def shrunk(image, k):
    """Smaller, without the colour of what cannot be seen."""
    import numpy as np
    from PIL import Image
    if k >= 1:
        return image
    size = max(1, round(image.width * k)), max(1, round(image.height * k))
    a = np.asarray(image.convert("RGBA")).astype(np.float32) / 255
    a[..., :3] *= a[..., 3:]
    planes = [np.asarray(Image.fromarray(a[..., i]).resize(size, Image.LANCZOS)) for i in range(4)]
    b = np.clip(np.stack(planes, axis=-1), 0, 1)
    b[..., :3] = np.where(b[..., 3:] > 1 / 512, b[..., :3] / np.maximum(b[..., 3:], 1 / 512), 0)
    return Image.fromarray((np.clip(b, 0, 1) * 255 + 0.5).astype(np.uint8))


def packed(image, clear=True):
    from PIL import Image
    out = io.BytesIO()
    if clear and image.mode == "RGBA" and image.getextrema()[3][0] < 255:
        image.save(out, "PNG", compress_level=6)
    else:
        Image.merge("RGB", image.convert("RGBA").split()[:3]).save(out, "JPEG", quality=92)
    return out.getvalue()


def decoded(game, at):
    from PIL import Image
    image = screens.decoded(*screens.texture_of(game, at))
    return (image if isinstance(image, Image.Image) else Image.fromarray(image)).convert("RGBA")


class Pieces:
    """What `screens.scene_sprite` needs."""
    packed = True

    def __init__(self, game, trees):
        self.game, self.scene = game, trees


def atlases(game, trees):
    """{name: (file, number)} of the atlases that the code takes pictures from by name"""
    out = {}
    for path in trees.names():
        try:
            f = trees.objects(path)[0]
        except (KeyError, ValueError, IndexError, scene.struct.error):
            continue
        for p in f.of_class(scene.BEHAVIOUR):
            try:
                kind, _, _ = trees.script((path, p))
            except (KeyError, IndexError, ValueError, scene.struct.error):
                continue
            if kind == "UIAtlas":
                out.setdefault(trees.atlas_name((path, p)), (path, p))
    return out


def words(library):
    """{language: {key: text}}. The app keeps its texts in the code: a method makes the whole table, a key and then the eleven texts of an array."""
    at = library.index(b"BSJB")             # the metadata of the library: its heap of texts
    n = struct.unpack_from("<I", library, at + 12)[0]
    p = at + 16 + n + 4
    for _ in range(struct.unpack_from("<H", library, at + 16 + n + 2)[0]):
        offset, size = struct.unpack_from("<2I", library, p)
        end = library.index(b"\0", p + 8)
        if library[p + 8:end] == b"#US":
            heap = library[at + offset:at + offset + size]
        p += 8 + (end - p - 8) // 4 * 4 + 4

    def text(token):
        p = token & 0xFFFFFF
        n = heap[p]
        if n & 0xC0 == 0xC0:
            n, p = (n & 0x1F) << 24 | heap[p + 1] << 16 | heap[p + 2] << 8 | heap[p + 3], p + 3
        elif n & 0x80:
            n, p = (n & 0x3F) << 8 | heap[p + 1], p + 1
        return heap[p + 1:p + n].decode("utf-16-le")
    out = {code: {} for code in LANGUAGES}
    # ldstr key, stfld, ldloc, then an array of eleven: dup, its place, ldstr text, stelem.ref
    item = rb"\x25(?:[\x16-\x1e]|\x1f.)\x72(...)\x70\xa2"
    for m in re.finditer(rb"\x72(...)\x70\x7d....(?:[\x06-\x09]|\x11.)\x1f\x0b\x8d....((?:" + item.replace(b"(...)", b"...") + rb"){1,11})", library, re.S):
        key = text(int.from_bytes(m[1], "little"))
        for t in re.finditer(item, m[2], re.S):
            place = t[0][1] - 0x16 if t[0][1] != 0x1F else t[0][2]
            out[LANGUAGES[place]][key] = text(int.from_bytes(t[1], "little"))
    if len(out["en"]) < 1000:
        raise ValueError("nie znaleziono tekstów")
    return out


def convert(z, target):
    game = unity.Game(z)
    game.before2018 = True
    k = SCALE[target]
    trees = scene.Trees(game, mono.Classes(os.path.join(HERE, "uno_schema.json"), weights=False))

    for key, level in SCENES.items():
        trees.scene(key, level)
    menus = {}
    for name in (game.resources["prefabs/ui/mainmenu/spawnmanager"][0], "level2", "level6"):
        menus.update(trees.menus(name))
    menus.update(trees.menus(*game.resources["meta/mainmenu/menuitemmeta"]))
    card = tuple(game.resources["theme/common/cards/common_card"])
    for key in sorted(game.resources):
        at = game.resources[key]
        kind = game.file(at[0]).objects[at[1]][0]
        if not key.startswith(PREFIXES + TEXTURES) or key.startswith(LEFT):
            continue
        if kind == scene.GAME_OBJECT:
            trees.add(key, tuple(at))
        elif kind == scene.MATERIAL and "/cards/" in key:
            trees.named[key] = trees.material(tuple(at))
        elif kind == scene.TEXTURE and key.startswith(TEXTURES) and not key.endswith("_pad"):
            trees.named[key] = trees.texture(tuple(at), True)
        elif kind == 74 and key.startswith("theme/common/animation/cardsaniamtion/") and "playcards/" not in key and not re.search("left|right|top", key):
            trees.named["clip/" + key.rsplit("/", 1)[-1].strip()] = trees.clip(tuple(at), trees.ways(card[0], trees.top(card)))
        elif key.endswith("cardsmesh"):     # every card has a mesh that takes its part of the picture
            for p in game.file(at[0]).of_class(scene.MESH):
                trees.named["card/" + trees.reader((at[0], p)).string()] = trees.mesh((at[0], p))
        elif key.endswith("numbersmesh"):   # the digits that count the cards to draw
            for p in game.file(at[0]).of_class(scene.MESH):
                trees.named["digit/" + trees.reader((at[0], p)).string()] = trees.mesh((at[0], p))
    trees.named["mesh/quad"] = trees.mesh(("unity default resources", 10210))
    trees.draw_deck(game.resources["theme/common/carddeck/drawcard"][0])

    for name, at in sorted(atlases(game, trees).items()):
        if name in ATLASES:
            for sprite in trees.atlas(at)[1]:
                trees.sprites.add((at, sprite))

    sizes = {}
    number = 0
    for at in sorted({a for a, _ in trees.sprites}):
        texture, sprites = trees.atlas(at)
        sheet = decoded(game, texture)
        title = trees.atlas_name(at)
        for _, name in sorted(s for s in trees.sprites if s[0] == at):
            key = "%s/%s" % (title, name)
            if name not in sprites or key in sizes:
                continue
            v = sprites[name]
            part = sheet.crop((v["x"], v["y"], v["x"] + v["width"], v["y"] + v["height"]))
            file = "a%d" % number
            number += 1
            sizes[key] = [file, v["width"], v["height"]] + [v[a + b] for a in ("border", "padding") for b in ("Left", "Top", "Right", "Bottom")]
            yield "img/" + file, packed(shrunk(part, k)), "Grafika"
    pieces = Pieces(game, trees)
    for key, at in sorted(trees.pieces.items()):
        image, (ppu, _) = screens.scene_sprite(pieces, at)
        sizes[key] = [key, scene.short(image.width / ppu), scene.short(image.height / ppu)]
        yield "img/" + key, packed(shrunk(image.convert("RGBA"), k)), "Grafika"
    for key, (at, clear) in sorted(trees.textures.items()):
        image = decoded(game, at)
        sizes[key] = [key, image.width, image.height]
        most = max(image.size)
        small = target == "vita" and most == 512 and not re.search("bg|circle", key, re.I)      # icons and lights: there they are never larger than 200 lines
        part = 0.5 if small else 1 if most <= 512 else k if most <= 1024 else 1
        yield "img/" + key, packed(shrunk(image, min(1, LARGEST[target] / most, part)), clear), "Grafika"

    yield "trees.txt", b"".join(key.encode() + b"\t" + compact(tree) + b"\n" for key, tree in trees.out.items()), "Układy ekranów"
    yield "scene.json", compact({"meshes": trees.meshes, "materials": trees.materials, "pictures": sizes, "named": trees.named, "tables": trees.tables, "menus": menus}), "Opis siatek i grafiki"
    # A line for each, since few of them are needed at a time.
    yield "moves.txt", b"".join([b"a%d\t" % i + compact(a) + b"\n" for i, a in enumerate(trees.animators)] + [b"c%d\t" % i + compact(c) + b"\n" for i, c in enumerate(trees.clips)]), "Animacje"
    yield "meshes.bin", bytes(trees.data), "Siatki kart"

    for name in ("HelveticaLTStd-Bold", "SourceHanSansCN-Bold"):
        yield "font/%s" % name.split("-")[0], trees.font(name), "Font"
    for place in (HERE, os.path.join(HERE, "../../../shared/fonts")):
        if os.path.isfile(os.path.join(place, LETTERS)):
            with open(os.path.join(place, LETTERS), "rb") as file:
                yield "font/more", file.read(), "Font projektu (Liberation Sans)"
            break
    else:
        raise ValueError("brak pliku " + LETTERS)

    for code, table in words(z.read(unity.DATA + "Managed/Assembly-CSharp.dll")).items():
        yield "text/%s.json" % code, compact(table), "Teksty"

    headers = audio.SetupHeaders(z.read(next(n for n in z.namelist() if n.endswith("/libunity.so"))))
    for key in sorted(game.resources):
        if key.startswith("sound/"):
            source, off, size = unity.read_audio(game.resource(key))
            yield "snd/%s.ogg" % key.split("/")[-1], audio.fsb_to_ogg(game.raw(source.rsplit("/", 1)[-1])[off:off + size], headers), "Dźwięk"


GAME = Uno()


def build(apk_path, target, program, progress=None):
    """Used by the web page."""
    return kit.build(GAME, apk_path, target, program, progress)


if __name__ == "__main__":
    sys.exit(kit.main(GAME))
