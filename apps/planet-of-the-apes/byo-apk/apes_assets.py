#!/usr/bin/env python3
"""BYO-APK: prepares the assets of the Planet of the Apes: Last Frontier port from the user's own APK.

  python apes_assets.py verify  app.apk
  python apes_assets.py extract app.apk --out DIR
  python apes_assets.py build   app.apk --target switch|vita|ios|deck --program BUILT --out FILE
"""
import io
import json
import os
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
for folder in ("../../../shared/byo", "../../knowledge-is-power/byo-apk"):      # on the web page all files are in one folder
    if os.path.isdir(os.path.join(HERE, folder)):
        sys.path.append(os.path.join(HERE, folder))

import package as kit  # noqa: E402
import ugui  # noqa: E402
import unity  # noqa: E402

LETTERS = "LiberationSans-Bold.ttf"         # part of the project; for letters that the fonts of the app lack


class Apes(kit.Game):
    program = "planet-of-the-apes"
    title = "Planet of the Apes: Last Frontier"
    package = "com.imaginati.potawar"
    certificate = "7455c6f83964947f3dc0bc574993b13f214b0b12e1772399712abd67e5087199"
    old_signature = True
    apks = {"47d8d3c7e91548a8773e065ee92c2dbce645eebbc79b1e13f3ad1ba36e06e296": "1.1.1"}
    icon = "res/drawable-xxxhdpi-v4/app_icon.png"
    titles = {17: "Planeta Małp: Ostatnia granica"}

    def convert(self, apk_path, extra_path, target):
        with zipfile.ZipFile(apk_path) as z:
            yield from convert(unity.Game(z), target)


def scripts(name, r, node, out):
    """The app's own scripts."""
    if name == "Localize":
        node["tags"] = dict(node.get("tags", {}), say=r.string())
    elif name == "UICircle":
        v = ugui.graphic(r)
        r.unpack("iqif")
        r.unpack("i")
        ugui.flag(r)
        v["full"], v["thick"] = int(ugui.flag(r)), ugui.shorter(r.unpack("f"))
        node["circle"] = v
    elif name == "UseCurrentHeightForLayout":
        node["own"] = 1
    elif name == "ControlButton":
        node["tags"], node["handler"] = {"key": r.string()}, 1
    elif name == "ChoiceButton":
        node["tags"], node["handler"] = {"choice": r.string()}, 1
    elif name == "JoinButton":
        node["tags"], node["handler"] = {"join": ""}, 1


def sprite_of(game, key):
    """Where the sprite of a resource is: the list names either the sprite or its texture."""
    file_name, path = game.resources[key]
    file_name = file_name.split("/")[-1]
    f = game.file(file_name)
    sprites = f.of_class(ugui.SPRITE)
    if path in sprites or len(sprites) == 1:
        return file_name, path if path in sprites else sprites[0]
    for p in sprites:
        r = f.reader(p)
        ugui.sprite(r)
        r.unpack("I")
        ugui.flag(r)
        if r.unpack("iq") == (0, path):
            return file_name, p
    raise ValueError("brak grafiki " + key)


def picture(game, at, limit):
    """(file, width, height) of a sprite, which is a whole texture here."""
    import numpy as np
    from PIL import Image
    import textures
    file = game.file(at[0])
    r = file.reader(at[1])
    v = ugui.sprite(r)
    r.unpack("I")
    ugui.flag(r)
    link = r.unpack("iq")
    if link[1]:
        texture = (file if link[0] == 0 else game.file(file.externals[link[0] - 1].split("/")[-1])).reader(link[1])
    else:                                       # alone in its file
        texture = file.reader(file.of_class(unity.TEXTURE)[0])
    found = textures.decode(*unity.read_texture(texture, old=True)[1:])
    if found.shape[2] == 2:
        found = np.dstack([found[..., :1]] * 3 + [found[..., 1:]])
    image = Image.fromarray(np.ascontiguousarray(found))
    if max(image.size) > limit:
        image = image.resize([max(1, s * limit // max(image.size)) for s in image.size], Image.LANCZOS)
    out = io.BytesIO()
    if found.shape[2] == 3 or found[..., 3].min() == 255:
        image.convert("RGB").save(out, "JPEG", quality=92)
    else:
        image.save(out, "PNG", optimize=True)
    return out.getvalue(), v


def convert(game, target):
    scene = ugui.Scene(game, "level0")
    file = scene.file
    out = ugui.Exporter(scene, scripts)
    screens = {}
    for path, (cls, _, _) in file.objects.items():
        if cls != ugui.RECT:
            continue
        owner, _, _, parent = ugui.transform(file.reader(path), True)
        if parent and file.objects[parent][0] == ugui.TRANSFORM and scene.object("level0", ugui.transform(file.reader(parent), False)[0])[0] == "Screens":
            name = scene.object("level0", owner)[0]
            screens[name] = out.finish(out.tree("level0", path))
    yield "screens.json", json.dumps(screens, ensure_ascii=False, separators=(",", ":")).encode(), "Układy ekranów"

    small = target == "vita"                    # its screen has 544 lines
    sprites = {}

    def add(name, at, limit):
        data, v = picture(game, at, limit)
        left, bottom, right, top = v["border"]
        sprites[name] = [name, *ugui.shorter((v["rect"][2], v["rect"][3], v["ppu"] / 100, left, top, right, bottom))]
        return "img/" + name, data, "Grafika"

    for name in sorted(out.sprites):
        yield add(name, out.sprites[name], 512 if small and name != "TheImaginarium" else 1024)
    for key in sorted(game.resources):
        kind = key.split("/")[0]
        if kind in ("backgrounds", "thumbnails"):
            limit = {"backgrounds": 512 if small else 1024, "thumbnails": 256 if small else 512}[kind]
            yield add(key.replace("/", "-"), sprite_of(game, key), limit)
    yield "sprites.json", json.dumps(sprites, separators=(",", ":")).encode(), "Rozmiary grafik"

    texts = {}
    for key in sorted(game.resources):
        if key.startswith("localisation/"):
            table = {}
            for line in unity.read_text(game.resource(key)).decode("utf-8-sig").splitlines():
                if line.strip() and not line.startswith("//") and "=" in line:
                    name, value = line.split("=", 1)
                    table[name.strip()] = value.strip().replace("\\n", "\n")
            texts[key.split("/")[1]] = table
    yield "texts.json", json.dumps(texts, ensure_ascii=False, separators=(",", ":")).encode(), "Teksty"

    for i, (name, path) in enumerate(out.fonts):
        yield "font/%d.otf" % i, unity.read_font(game.file(name).reader(path)), "Font"
    for folder in (HERE, os.path.join(HERE, "../../../shared/fonts")):
        if os.path.isfile(os.path.join(folder, LETTERS)):
            with open(os.path.join(folder, LETTERS), "rb") as f:
                yield "font/more.ttf", f.read(), "Font projektu (Liberation Sans)"
            break
    else:
        raise ValueError("brak pliku " + LETTERS)


GAME = Apes()


def build(apk_path, target, program, progress=None):
    return kit.build(GAME, apk_path, target, program, progress)


if __name__ == "__main__":
    sys.exit(kit.main(GAME))
