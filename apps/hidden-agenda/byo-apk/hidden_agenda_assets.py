#!/usr/bin/env python3
"""BYO-APK: prepares the assets of the Hidden Agenda port from the user's own APK.

  python hidden_agenda_assets.py verify  app.apk
  python hidden_agenda_assets.py extract app.apk --out DIR
  python hidden_agenda_assets.py build   app.apk --target switch|vita|ios --program BUILT --out FILE
"""
import io
import json
import os
import re
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
for folder in ("../../../shared/byo", "../../knowledge-is-power/byo-apk"):      # on the web page all files are in one folder
    if os.path.isdir(os.path.join(HERE, folder)):
        sys.path.append(os.path.join(HERE, folder))

import package as kit  # noqa: E402
import unreal  # noqa: E402

CONTENT = "SMG014Client/Content/"
UI = CONTENT + "UI/"
SCREENS = ("BigScoreTicker", "CarWindow", "CardChoiceText", "ColourChoice", "ColourChoiceButton", "FrontEnd", "GenericSync", "GoldenHiddenAgenda",
           "HiddenAgendas", "HoldToContinue", "InGame", "LensFlare", "LogBook", "LogBookEntry", "LogBookParagraph", "NameEntryScreen",
           "NotConnectedScreen", "PauseMenu", "PlotSynopsisEntry", "PredictionChoiceCards", "PublisherLegal", "ReconnectScreen",
           "RoleChoiceCards", "RulesEntry", "ServerInformation", "ServerListScreen", "SingleCard", "SupermassiveLegal", "TrustChoiceCards", "loadingicon")
# Pictures that the logic of the screens picks by itself.
PICKED = ("Card_Face_Hidden_Agenda", "Card_Face_Golden_Agenda", "Card_Face_Trust", "hiddenagenda_card_banner", "goal_card_banner", "roles_card_banner",
          "Icon_Trust", "Icon_Takeover", "ParagraphBorder", "blanksquare", "false_witness_logo_en", "false_witness_logo_japanese",
          "false_witness_logo_polish", "false_witness_logo_russian", "false_witness_logo_spanish")
SOUNDS = ("app_intro_music_1", "app_sfx_gen_connect_2")       # besides those of the screens
FLARE_TURN = 0.7        # LensFlare: value of "Green", the colour that InGame uses


class HiddenAgenda(kit.Game):
    program = "hidden-agenda"
    title = "Hidden Agenda"
    package = "com.playstation.hiddenagenda"
    certificate = "73b1dc6b4e9bd52e96c4a740554b7d8733ccc0042c14d72b82b336dcac8e6bf9"
    apks = {"5641762b30a2ea3536c0267f5c8574ac21e9cc2bc217c38cdf7f2b52f3b53432": "1.07"}
    icon = "res/drawable-xhdpi-v4/icon.png"
    # Names under which the game was sold, by number of the system language of the Vita.
    titles = {17: "Ukryty Plan"}

    def convert(self, apk_path, extra_path, target):
        with zipfile.ZipFile(apk_path) as z:
            obb = z.read("assets/main.obb.png")
        with zipfile.ZipFile(io.BytesIO(obb)) as z:
            name, = [n for n in z.namelist() if n.endswith(".pak")]
            pak = unreal.Pak(z.read(name))
        del obb
        yield from convert(pak, target)


def turned(pixels, turn):
    """HueShift of the engine: turns colours around the grey axis."""
    import numpy as np
    angle = turn * 2 * np.pi
    c, s, k = np.cos(angle), np.sin(angle), (1 - np.cos(angle)) / 3
    r = s / np.sqrt(3)
    matrix = np.array([[c + k, k - r, k + r], [k + r, c + k, k - r], [k - r, k + r, c + k]])
    linear = (pixels[..., :3] / 255.0) ** 2.2
    out = pixels.copy()
    out[..., :3] = np.round(np.clip(linear @ matrix.T, 0, 1) ** (1 / 2.2) * 255)
    return out


def decode(package):
    """Height x width x RGBA."""
    import numpy as np
    import textures
    w, h, form, data = unreal.texture(package)
    if form == "PF_B8G8R8A8":
        return np.frombuffer(data, np.uint8).reshape(h, w, 4)[..., [2, 1, 0, 3]].copy()
    if form == "PF_ETC1":
        rgb = textures.decode(w, h, 34, data)[::-1]      # that decoder is made for Unity, which stores rows from the bottom
        return np.dstack([rgb, np.full((h, w), 255, np.uint8)])
    if form == "PF_FloatRGBA":
        linear = np.clip(np.frombuffer(data, np.float16).reshape(h, w, 4).astype(np.float32), 0, 1)
        linear[..., :3] **= 1 / 2.2
        return np.round(linear * 255).astype(np.uint8)
    raise ValueError("nieobsługiwany format tekstury: " + form)


def picture(pixels, limit):
    """JPEG for pictures without transparent places, otherwise PNG."""
    from PIL import Image
    image = Image.fromarray(pixels)
    if max(image.size) > limit:
        image = image.resize([max(1, s * limit // max(image.size)) for s in image.size], Image.LANCZOS)
    out = io.BytesIO()
    if pixels[..., 3].min() == 255 and min(image.size) > 32:
        image.convert("RGB").save(out, "JPEG", quality=92)
    else:
        image.save(out, "PNG", optimize=True)
    return out.getvalue()


def convert(pak, target):
    import fonts
    import images
    import widgets

    where = {}
    for name in pak.files:
        if name.endswith(".uasset"):
            where.setdefault(name.rsplit("/", 1)[1][:-7], name[:-7])

    flares = {}
    for name in ("Glow", "Pentagon", "SpikeBall", "Streak"):
        flares["MI_LF_%s_01" % name] = "T_LF_Blue_" + name
    out = widgets.Exporter(flares)
    screens = {name: out.widget(pak.package(UI + name)) for name in SCREENS}
    yield "ui.json", json.dumps({"widgets": screens, "pictures": images.LOG_BOOK}, ensure_ascii=False, separators=(",", ":")).encode(), "Układy i animacje ekranów"

    limit = 512 if target == "vita" else 1024
    for name in sorted(out.images | set(PICKED) | set(images.LOG_BOOK.values()) | {"Button", "Button_Pressed"}):
        if name in ("Button", "Button_Pressed"):
            yield "img/%s" % name, pak.read("Engine/Content/Slate/Common/%s.png" % name), "Przycisk"
            continue
        pixels = decode(pak.package(where[name]))
        if name in flares.values():
            pixels = turned(pixels, FLARE_TURN)
        wide = 1024 if name.startswith("false_witness") or name == "underline" else limit
        yield "img/%s" % name, picture(pixels, wide if not name.startswith("Card_") else 1024), "Grafika"

    volumes = {}
    for name in sorted(out.sounds | set(SOUNDS)):
        data, volume, _ = unreal.sound(pak.package(where[name]))
        if volume > 0:
            volumes[name] = round(volume, 3)
            yield "snd/%s.ogg" % name, data, "Dźwięk"
    yield "sounds.json", json.dumps(volumes).encode(), "Głośność dźwięków"

    texts = {}
    for name in pak.files:
        found = re.fullmatch(re.escape(CONTENT) + r"Locale/([a-z]{2})[-_]([A-Z]+)\.uasset", name)
        if found and found[1] != "ar":          # the port cannot write from right to left
            entries = pak.package(name[:-7]).properties(1)["LocaleTextEntries"]
            texts["%s-%s" % (found[1], found[2])] = {widgets.key(k): v["Text"] for k, v in entries.items()}
    yield "texts.json", json.dumps(texts, ensure_ascii=False, separators=(",", ":")).encode(), "Teksty"

    western = lambda c: c < 0x590 or 0x1E00 <= c < 0x2800           # noqa: E731
    bold, regular = pak.read(CONTENT + "Font/ArialUnicode-Bold.ufont"), pak.read(CONTENT + "Font/ARIALUNI.ufont")
    yield "font/main.ttf", fonts.subset(bold, western), "Font"
    yield "font/sub.ttf", fonts.subset(regular, western), "Font"
    yield "font/plain.ttf", pak.read("Engine/Content/EngineFonts/Faces/RobotoBold.ufont"), "Font"
    yield "font/east.ttf", fonts.subset(regular, fonts.eastern), "Font (chiński, japoński, koreański)"


GAME = HiddenAgenda()


def build(apk_path, target, program, progress=None):
    return kit.build(GAME, apk_path, target, program, progress)


if __name__ == "__main__":
    sys.exit(kit.main(GAME))
