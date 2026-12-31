#!/usr/bin/env python3
"""BYO-APK: prepares the assets of the Wordhunters port from the user's own APK.

  python wordhunters_assets.py verify  app.apk
  python wordhunters_assets.py extract app.apk --out DIR
  python wordhunters_assets.py build   app.apk --target switch|vita|ios|deck --program BUILT --out FILE
"""
import json
import os
import random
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
import postcards  # noqa: E402
import screens  # noqa: E402
import ugui  # noqa: E402
import unity  # noqa: E402

LETTERS = "LiberationSans-Bold.ttf"         # part of the project; for letters that the fonts of the app lack
FIRST = "sharedassets0.assets"
FONT, SOUND, WORDS = 128, 83, 49
# The languages of the texts in the order of the app; those of the puzzles are fewer.
LANGUAGES = ("en", "fr", "it", "de", "es", "en-us", "es-us", "ru", "pl", "pt-br")
PUZZLES = ("en", "us", "fr", "de", "it", "es")


class Wordhunters(kit.Game):
    program = "wordhunters"
    title = "Wordhunters"
    package = "com.thumbfood.wordhunters"
    certificate = "0837feb2dd4fd30701f83b89afa022347e1c8bd1bb24a0af2a045883f95fd6db"
    apks = {"a0a53dd178079cfec6b3c80a945fb7df15dc8781b02c6da8b249473bc9620dcd": "4.50.7"}
    icon = "res/mipmap-xxxhdpi-v4/app_icon.png"
    titles = {17: "Łowcy słów"}

    def convert(self, apk_path, extra_path, target):
        with zipfile.ZipFile(apk_path) as z:
            yield from convert(z, target)


class Screens(screens.Screens):
    # What the port does itself, what only the PS4 did, and development.
    skip = screens.Screens.skip + ("I2.Loc.CustomLocalizeCallback", "MovieRecorder", "PatternPreviewer", "TouchableHandler", "DictionaryComponent", "PlayerStatusListener",
                                   "GameManager", "GameStateIndicator", "UIGuide", "Draggable", "DropTarget", "LetterTile", "WordTile", "UnityEngine.EventSystems")
    fonts = ("Rasa-Medium", "Oswald-Regular", "Bungee-Regular", "Tangerine-Bold", "Roboto-Light", "RuslanDisplay", "Tangerine-Regular", "Norican-Regular", "Oswald-Bold",
             "Roboto-Black_large", "Oswald-ExtraLight", "SuezOne-Regular", "Oswald-SemiBold", "Roboto-Black", "Pacifico-Regular", "Oswald-Medium", "BungeeInline-Regular",
             "Limelight-Regular", "BowlbyOne-Regular", "BreeSerif-Regular")
    older = raws = plain = True

    def __init__(self, game, classes):
        super().__init__(game, classes)
        self.effects, self.sounds = {}, {}

    def refer(self, base, link):
        at = self.scene.follow(base, link)
        if at and "unity" not in at[0]:
            f = self.game.file(at[0])
            if f.objects[at[1]][0] == SOUND:
                name = f.reader(at[1]).string()
                self.sounds[name] = at
                return "a:" + name
        return super().refer(base, link)

    def part(self, at, kind, node):
        short = kind.split(".")[-1]
        if short.endswith(("_Device", "_PS4", "_StartState")) or short.startswith("GameManager"):
            return
        if short in ("OverlayTexture", "DepthEffect", "CurveEffect", "SkewEffect", "BetterOutline", "SoftShadow"):
            self.effects.setdefault(node["id"], []).append((short, self.fields(at)))
            return
        if short == "Localize":
            node.setdefault("x", {})[short] = {"term": self.fields(at)["mTerm"]}
            return
        # Some objects have several of the same kind, such as sounds for different events: "AudioFeedback", "AudioFeedback 2" ...
        before = node.get("x", {}).pop(short, None) if short.endswith("Feedback") or short == "Throb" else None
        super().part(at, kind, node)
        if before is not None:
            x, n = node["x"], 2
            while "%s %d" % (short, n) in x:
                n += 1
            x["%s %d" % (short, n)] = x[short]
            x[short] = before


def texts(data):
    """{term: texts in all languages} of I2 Localization: the terms begin where the first plausible one is"""
    def string(o):
        n = struct.unpack_from("<i", data, o)[0]
        if not 0 <= n < 20000:
            raise ValueError
        return data[o + 4:o + 4 + n].decode("utf-8"), o + 4 + n + 3 & ~3

    def term(o):
        name, o = string(o)
        kind = struct.unpack_from("<i", data, o)[0]
        if not 0 <= kind < 20:
            raise ValueError
        _, o = string(o + 4)
        n = struct.unpack_from("<i", data, o)[0]
        if not 0 <= n < 40:
            raise ValueError
        o += 4
        words = []
        for _ in range(n):
            s, o = string(o)
            words.append(s)
        o = o + 4 + struct.unpack_from("<i", data, o)[0] + 3 & ~3
        n = struct.unpack_from("<i", data, o)[0]
        o += 4
        for _ in range(n):
            _, o = string(o)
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
            return out
        except (ValueError, struct.error, UnicodeDecodeError):
            pass
    raise ValueError("brak tekstów / no texts")


def with_polish(all_texts):
    """The Polish texts that the app lacks: a translation that is part of this project. What the app has stays."""
    with open(os.path.join(HERE, "polish.json"), encoding="utf-8") as f:
        more = json.load(f)
    at = LANGUAGES.index("pl")
    for name, text in more.items():
        if name in all_texts and not all_texts[name][at].strip():
            all_texts[name][at] = text
    return all_texts


def words_of(text):
    for w in text.replace("\t", "").replace("\r", "").replace(" ", "").split("\n"):
        if w:
            yield w.upper()


def scrambled(word):
    letters = list(word)
    dice = random.Random(word)
    while "".join(letters) == word and len(set(letters)) > 1:
        dice.shuffle(letters)
    return "".join(letters)


def scene_roots(out):
    f = out.game.file("level0")
    for p, (cls, *_) in f.objects.items():
        if cls in (ugui.TRANSFORM, ugui.RECT):
            owner, _, _, parent = out.transform(("level0", p))
            if not parent:
                yield p


def convert(z, target):
    game = unity.Game(z)
    small = target == "vita"                                # its screen has 544 lines
    out = Screens(game, mono.Classes(os.path.join(HERE, "wordhunters_schema.json")))
    out.late = set()
    for p in list(scene_roots(out)):                        # numbers first: objects mean one another
        out.add("scene", ("level0", p))
    # The scene knows the copies that the game makes while it runs only by the scripts which make them.
    for p in game.file("level0").of_class(ugui.BEHAVIOUR):
        kind = out.script(("level0", p))[0]
        if kind and kind.endswith("Pattern"):
            out.resolve("level0", out.fields(("level0", p)))
    out.write()
    trees = {k: t for k, t in out.trees.items() if t["n"] in ("MainCanvas",) or t["n"].startswith("PF_")}

    all_texts = with_polish(texts(unity_text(game)))
    faces = {}
    for number in game.file(FIRST).of_class(FONT):
        r = game.file(FIRST).reader(number)
        faces[r.string()] = truetype(r.data)
    images, sprites = [], {}

    def add(name, image, values):
        ppu, (left, bottom, right, top) = values
        file = "%d" % len(sprites)
        sprites[name] = [file, *ugui.shorter((image.width, image.height, ppu / 100, left, top, right, bottom))]
        images.append(("img/" + file, screens.picture(image), "Grafika"))

    # The names of the cities, once for every different one.
    cities = {}
    for tree in trees.values():
        for node in tree.get("o", ()):
            term = node.get("x", {}).get("LocalizeToPuzzleLang", {})
            if "text" not in node or not term:
                continue
            done = {}
            for lang in PUZZLES:
                said = all_texts[term["Term"]]
                text = said[LANGUAGES.index({"us": "en-us"}.get(lang, lang))] or said[0]
                if term["UpperCase"]:
                    text = text.upper()
                if text not in done:
                    face = faces.get(out.fonts[node["text"]["f"]])
                    image, middle = postcards.draw(face, text, node, out.effects.get(node["id"], []))
                    k = 0.42 if small else 0.75
                    image = image.resize([max(1, round(s * k)) for s in image.size])
                    name = "city-%d-%d" % (node["id"], len(done))
                    done[text] = name, middle
                    add(name, image, (100 * k, (0, 0, 0, 0)))
                cities.setdefault(str(node["id"]), {})[lang] = [done[text][0], *ugui.shorter(done[text][1])]
    yield "screens.json", screens.compact({"trees": trees, "cities": cities, "moves": out.animators}), "Układy ekranów"

    limit = 420 if small else 840
    for name, at in out.sprites.items():
        if name.startswith("t:"):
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
        add(name, image, values)
    yield from images
    yield "sprites.json", screens.compact(sprites), "Rozmiary grafik"

    for i, lang in enumerate(LANGUAGES):
        said = {k: v[i] for k, v in all_texts.items() if len(v) > i and v[i].strip()}
        if len(said) > 100:
            yield "text/%s.json" % lang, screens.compact({k: said.get(k) or v[0] for k, v in all_texts.items() if v and v[0]}), "Teksty"

    f = game.file(FIRST)
    assets = {}
    for p in f.of_class(WORDS):
        r = f.reader(p)
        name = r.string()
        assets[name] = r.string()
    for lang in PUZZLES:
        easy = sorted(set(words_of(assets[lang + "_easy"])))
        never = set(words_of(assets[lang + "_never"]))
        yield "words/%s.easy" % lang, "\n".join(easy).encode(), "Słowa do zagadek"
        yield "words/%s.all" % lang, b"\n" + b"\n".join(sorted(w.encode() for w in never.union(easy))) + b"\n", "Słownik"
        for n in range(5, 10):
            table = assets.get("%s_anagrams_%d" % (lang, n))
            # The app has no Spanish list with 8 letters and takes the German one by mistake.
            pairs = [line.split() for line in table.split("\n")] if table else [(scrambled(w), w) for w in easy if len(w) == n]
            yield "words/%s.%d" % (lang, n), "\n".join("%s %s" % tuple(p) for p in pairs if len(p) == 2 and len(p[0]) == len(p[1])).encode(), "Anagramy"

    used = set()

    def see(node):
        if "text" in node and "LocalizeToPuzzleLang" not in node.get("x", {}):      # those are pictures
            used.add(node["text"]["f"])
        for kid in node.get("o", ()):
            see(kid)

    for tree in trees.values():
        see(tree)
    for n in sorted(used | {0}):
        if faces.get(out.fonts[n]):
            yield "font/%d.ttf" % n, faces[out.fonts[n]], "Font"
    headers = audio.SetupHeaders(z.read("lib/arm64-v8a/libunity.so"))
    names = []
    for p in f.of_class(SOUND):
        name = f.reader(p).string()
        source, offset, size = unity.read_audio(f.reader(p))
        names.append(name)
        yield "snd/%s.ogg" % name, audio.fsb_to_ogg(game.raw(source.split("/")[-1])[offset:offset + size], headers), "Dźwięk"
    yield "sounds.json", screens.compact(names), "Lista dźwięków"
    for folder in (HERE, os.path.join(HERE, "../../../shared/fonts")):
        if os.path.isfile(os.path.join(folder, LETTERS)):
            with open(os.path.join(folder, LETTERS), "rb") as file:
                yield "font/more.ttf", file.read(), "Font projektu (Liberation Sans)"
            break
    else:
        raise ValueError("brak pliku " + LETTERS)


def unity_text(game):
    f = game.file(game.resources["i2languages"][0].split("/")[-1])
    start, size = max((v[1:3] for v in f.objects.values()), key=lambda v: v[1])
    return f.data[start:start + size]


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


GAME = Wordhunters()


def build(apk_path, target, program, progress=None):
    return kit.build(GAME, apk_path, target, program, progress)


if __name__ == "__main__":
    sys.exit(kit.main(GAME))
