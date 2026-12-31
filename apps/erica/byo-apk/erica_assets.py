#!/usr/bin/env python3
"""BYO-APK: prepares the assets of the Erica port from the user's own APK.

  python erica_assets.py verify  app.apk
  python erica_assets.py extract app.apk --out DIR
  python erica_assets.py build   app.apk --target switch|vita|ios|deck --program BUILT --out FILE
"""
import io
import json
import os
import re
import sys
import xml.etree.ElementTree as ElementTree
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
for folder in ("../../../shared/byo", "../../knowledge-is-power/byo-apk"):      # on the web page all files are in one folder
    if os.path.isdir(os.path.join(HERE, folder)):
        sys.path.append(os.path.join(HERE, folder))

import package as kit  # noqa: E402

LETTERS = "LiberationSans-Bold.ttf"         # part of the project; for letters that the fonts of the app lack
DATA = "assets/data/"

# name in the port: (file, longest side it is shown with on a screen of 1080 lines)
PICTURES = {
    "scrub": ("gui/key_1a_drag/key_1a_drag_cone", 760),
    "swipe": ("gui/key_1c_swipe/key_1c_swipe_mask", 760),
    "wipe": ("gui/key_6_wipe/key_6_wipe_mask", 520),
    "phone": ("prompt_phone", 587),
    "tap": ("prompt_tap", 587),
    "exit": ("prompt_exit", 512),
    "pause": ("phone_pause", 256),
    "play": ("play", 512),
    "developer": ("frontend/flavour logo mobile static", 1280),
    "presents": ("frontend/SIE_Presents_HD_Portrait", 1080),
}
TEXTS = ("tap-capitalised", "drag-to-explore-capitalised", "exit-capitalised", "start-erica", "start-ps4", "no-ps4-detected", "make-sure-wifi",
         "use-hotspot", "choose-your-ps4", "connect-start")
# Arabic is left out: its letters would have to be joined, from right to left.
LANGUAGES = {"en": "en", "us": "en-us", "BrPt": "pt-br", "bu": "bg", "nl": "nl", "fr": "fr", "Deut": "de", "el": "el", "hu": "hu", "Ital": "it",
             "EsMx": "es-mx", "pl": "pl", "Port": "pt", "Russ": "ru", "es": "es"}


class Erica(kit.Game):
    program = "erica"
    title = "Erica"
    package = "com.flavourworks.ericapairing"
    certificate = "dbf50a256715106f7a095151fe490a9f080d80efb1f06655fbd7424c02d84ecb"
    apks = {"551ca51ab7f38c793bf987e9d02c1d2bdf4f851d37f9cebf64ac8480cebf556d": "1.1"}
    icon = "res/mipmap-xxxhdpi-v4/ic_launcher.png"

    def convert(self, apk_path, extra_path, target):
        with zipfile.ZipFile(apk_path) as z:
            yield from convert(z, target)


def picture(z, name, target):
    from PIL import Image
    path, longest = PICTURES[name]
    image = Image.open(io.BytesIO(z.read(DATA + "textures/" + path + ".png")))
    if name == "presents":                  # two lines in the middle of a black page
        middle = image.height // 2
        image = image.crop((0, middle - 200, image.width, middle + 200))
    if name == "wipe":                      # a mask: how bright it is says how much is seen
        light = image.convert("L")
        image = Image.new("RGBA", image.size, (255, 255, 255, 0))
        image.putalpha(light)
    elif name in ("presents", "developer"):
        image = image.convert("RGB")
    else:
        image = image.convert("RGBA")
    if target == "vita":                    # its screen has 544 lines
        longest = longest * 6 // 10
    if max(image.size) > longest:
        image = image.resize([max(1, s * longest // max(image.size)) for s in image.size], Image.LANCZOS)
    out = io.BytesIO()
    image.save(out, "PNG", optimize=True)
    return out.getvalue()


def texts(z):
    found = {language: {} for language in LANGUAGES.values()}
    key = None
    with z.open(DATA + "localization/lamsSubtitles.xml") as f:
        for event, e in ElementTree.iterparse(f, events=("start", "end")):
            if event == "start":
                if e.tag == "source":
                    key = e.get("unique_name")
            elif e.tag == "translations":
                if key in TEXTS:
                    for t in e:
                        text = (t.findtext("text") or "").strip()
                        if t.get("lang") in LANGUAGES and text:
                            found[LANGUAGES[t.get("lang")]][key] = " ".join(text.split())
                e.clear()
    if any(key not in found["en"] for key in TEXTS):
        raise ValueError("brak tekstów aplikacji")
    legal = re.search("\u00a92019 Sony[^\0]*".encode(), z.read("lib/arm64-v8a/liberica_pairing.so")).group().decode()
    return {language: dict(found["en"], **table, legal=legal) for language, table in found.items()}


def convert(z, target):
    for name in PICTURES:
        yield "img/" + name, picture(z, name, target), "Grafika"
    yield "texts.json", json.dumps(texts(z), ensure_ascii=False, separators=(",", ":")).encode(), "Teksty"
    for name, weight in (("title", "Demi"), ("text", "Medium")):
        yield "font/%s.ttf" % name, z.read(DATA + "fonts/AvenirNextW1G-%s.ttf" % weight), "Font"
    for folder in (HERE, os.path.join(HERE, "../../../shared/fonts")):
        if os.path.isfile(os.path.join(folder, LETTERS)):
            with open(os.path.join(folder, LETTERS), "rb") as f:
                yield "font/more.ttf", f.read(), "Font projektu (Liberation Sans)"
            break
    else:
        raise ValueError("brak pliku " + LETTERS)


GAME = Erica()


def build(apk_path, target, program, progress=None):
    return kit.build(GAME, apk_path, target, program, progress)


if __name__ == "__main__":
    sys.exit(kit.main(GAME))
