#!/usr/bin/env python3
"""BYO-APK: prepares the assets of the That's You! port from the user's own APK.

  python thats_you_assets.py verify  app.apk
  python thats_you_assets.py extract app.apk --out DIR
  python thats_you_assets.py build   app.apk --target switch|vita|ios|deck --program BUILT --out FILE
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
import audio  # noqa: E402
import mono  # noqa: E402
import scene  # noqa: E402
import textures  # noqa: E402
import unity  # noqa: E402

LETTERS = "LiberationSans-Bold.ttf"         # part of the project; for letters that the fonts of the app lack
SCALE = {"ios": 1, "deck": 0.7, "switch": 0.7, "vita": 0.5}     # of the pictures: the screens have 2048 units, the devices fewer lines
LIST = "sharedassets1.assets"
# eCameraEffect -> its map; the two mirrors are formulas
MAPS = {2: "Warp", 3: "Shrink", 4: "Stretch", 5: "Kaleidoscope", 6: "Bulge", 7: "Twist", 9: "Square", 10: "Grid", 11: "Hourglass"}
MATERIALS = {2: "CameraFeedWarp", 3: "CameraFeedShrink", 4: "CameraFeedStretch", 5: "CameraFeedKaleido", 6: "CameraFeedBulge", 7: "CameraFeedTwist",
             9: "CameraFeedSquare", 10: "CameraFeedGrid", 11: "CameraFeedHourglass"}
MAP = 128                                   # points of a map along each side
SILENT = ("PASS_PLAY_", "INTRO_SLIDES_", "TRASH_", "CHALLENGE_", "OPTIONS_")
KEPT = ("PASS_PLAY_START_BUTTON",)


# The numbers by which the screens call the sounds.
EVENTS = {
    "JOIN_PS4_BUTTON_CLICKED": 0, "GENERIC_BUTTON_CLICKED": 1, "PROFILE_CARD_SELECT": 2, "CONFIRM_BUTTON_CLICKED": 3, "PROFILE_CARD_TRANSITION": 4,
    "TAKE_PHOTO_CONFIRM_SLIDE_IN": 5, "TAKE_PHOTO_CONFIRM_SLIDE_OUT": 6, "NAME_ENTRY_CARD_SLIDE_UP": 7, "NAME_ENTRY_CARD_SLIDE_DOWN": 8,
    "SWIPE_TO_CONFIRM_TUTORIAL": 9, "CONFIRM_SWIPE": 10, "CAMERA_OVERLAY_OPEN_SLIDE_IN": 11, "CAMERA_OVERLAY_CLOSES": 12,
    "CAMERA_OVERLAY_CLOSED_SLIDE_IN": 13, "CAMERA_OVERLAY_CLOSED_SLIDE_OUT": 14, "START_BUTTON_CLICKED": 15, "START_BUTTON_HELD": 16,
    "START_BUTTON_FULL": 17, "ANSWER_SELECT": 18, "GAIN_JOKER": 22, "USE_JOKER_CONTAINER_SLIDE_IN": 23, "USE_JOKER_CONTAINER_SLIDE_OUT": 24,
    "TOGGLE_JOKER": 25, "TAKE_PHOTO": 28, "TICKET_CLICKED": 29, "CROP_BUTTON_CLICKED": 30, "DRAWING_TOOL_ARRIVE": 31, "DRAWING_TOOL_BRUSH_SELECT": 32,
    "DRAWING_TOOL_SIZE_SELECT": 33, "DRAWING_TOOL_OPEN_SIZE_POPUP": 34, "DRAWING_TOOL_CLOSE_SIZE_POPUP": 35, "DRAWING_TOOL_COLOUR_SELECT": 36,
    "DRAWING_TOOL_SPRAY_CAN_SELECT": 37, "DRAWING_TOOL_ERASER_SELECT": 38, "DRAWING_TOOL_HAND_SELECT": 39, "DRAWING_TOOL_LEAVE": 40,
    "START_DRAW_BRUSH": 41, "STOP_DRAW_BRUSH": 43, "START_DRAW_SPRAY_CAN": 44, "STOP_DRAW_SPRAY_CAN": 46, "START_DRAW_ERASE": 47,
    "STOP_DRAW_ERASE": 49, "DRAWING_TOOL_MAGNIFY_MOVE_END": 51, "BACK_BUTTON_CLICKED": 55, "INITIAL_SCREEN_INTRO_TICKETS_ENTER": 56,
    "CONTINUE_BUTTON_ARRIVE": 57, "CONTINUE_BUTTON_SELECT": 58, "INITIAL_SCREEN_INTRO_BADGE_DROP": 59, "INITIAL_SCREEN_INTRO_MUSIC": 60,
    "INITIAL_SCREEN_INTRO_PLAY_BUTTON": 61, "PASS_PLAY_START_BUTTON": 67, "CHAT_RETURN_TO_GAME": 78, "PROFILE_POLAROID_DROP": 79, "CROP_ZOOM_IN": 80,
    "CROP_ZOOM_OUT": 81, "CONFIRM_PROFILE_CARD_MOVE_TILT": 82, "CONFIRM_PROFILE_CARD_LAND": 83, "CONFIRM_PROFILE_CARD_PICK_UP": 84,
    "CONFIRM_PROFILE_CONFIRM_SWISH": 85, "INITIAL_SCREEN_OUTRO_TICKETS_EXIT": 88, "INITIAL_SCREEN_INTRO_PLAY_BUTTON2": 93, "CARDS_SWOOSH_DOWN": 94,
    "PLAY_JOKER_ADDED_CREATIVE": 160, "PLAY_JOKER_ADDED_CRIME": 161, "PLAY_JOKER_ADDED_FAMILY": 162, "PLAY_JOKER_ADDED_FEAR": 163,
    "PLAY_JOKER_ADDED_FUN": 164, "PLAY_JOKER_ADDED_GOINGOUT": 165, "PLAY_JOKER_ADDED_HOME": 166, "PLAY_JOKER_ADDED_LOVE": 167,
    "PLAY_JOKER_ADDED_SCHOOL": 168, "PLAY_JOKER_ADDED_TRAVEL": 169, "PLAY_JOKER_ADDED_WILD": 170, "PLAY_JOKER_SLIDE_IN_FABRIC": 171,
    "PLAY_JOKER_SLIDE_IN_FORMICA": 172, "PLAY_JOKER_SLIDE_IN_WOOD": 173, "PLAY_JOKER_SLIDE_OUT_FABRIC": 174, "PLAY_JOKER_SLIDE_OUT_FORMICA": 175,
    "PLAY_JOKER_SLIDE_OUT_WOOD": 176,
}


class ThatsYou(kit.Game):
    program = "thats-you"
    title = "That's You!"
    package = "com.playstation.iwyk"
    certificate = "e40eef2863aed5965284184a06de06f7117f4b80452ce3ad0e79423d2b8a1e16"
    apks = {"6bf13282cd189e3a960e56fff0f8f5acd1e4460d831d0c21ee022c55889379d5": "1.6"}
    icon = "res/drawable-xxxhdpi-v4/app_icon.png"
    titles = {17: "To Jesteś Ty!"}

    def convert(self, apk_path, extra_path, target):
        with zipfile.ZipFile(apk_path) as z:
            yield from convert(z, target)


def compact(value):
    return json.dumps(value, ensure_ascii=False, separators=(",", ":")).encode()


def loose(text):
    """Values of a list in the data of the app, whose JSON has commas too many."""
    out, quoted = [], False
    for i, c in enumerate(text):
        if c == '"' and text[i - 1] != "\\":
            quoted = not quoted
        if c == "," and not quoted and text[i + 1:].lstrip()[:1] in ("}", "]"):
            continue
        out.append(c)
    return json.loads("".join(out))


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


def packed(image):
    from PIL import Image
    out = io.BytesIO()
    if image.mode == "RGBA" and image.getextrema()[3][0] < 255:
        image.save(out, "PNG", compress_level=6)
    else:
        Image.merge("RGB", image.convert("RGBA").split()[:3]).save(out, "JPEG", quality=92)
    return out.getvalue()


def decoded(r):
    """(name, picture with its first row on top)"""
    from PIL import Image
    name, w, h, fmt, data = unity.read_texture(r)
    a = textures.decode(w, h, fmt, data)
    return name, (a if isinstance(a, Image.Image) else Image.fromarray(a)).convert("RGBA")


def atlas(f, number):
    """(material's texture, {sprite: rectangle and borders})"""
    r = f.reader(number)
    r.unpack("iq"), r.unpack("B"), r.align(), r.unpack("iq"), r.string()
    material = r.unpack("iq")[1]
    sprites = {}
    for _ in range(r.unpack("i")):
        name = r.string()
        sprites[name] = dict(zip(unity.SPRITE_FIELDS, r.unpack("12i")))
    return material_of(f, material)["_MainTex"][1], sprites


def material_of(f, number):
    r = f.reader(number)
    r.string(), r.unpack("iq"), r.string(), r.unpack("I"), r.unpack("2B"), r.align(), r.unpack("i")
    for _ in range(r.unpack("i")):
        r.string(), r.string()
    for _ in range(r.unpack("i")):
        r.string()
    out = {}
    for _ in range(r.unpack("i")):
        name = r.string()
        out[name] = r.unpack("iq")
        r.unpack("4f")
    for _ in range(r.unpack("i")):
        name = r.string()
        out[name] = r.unpack("f")
    return out


def camera_map(game, effect):
    """Where every point of the picture comes from in that of the camera: MAP x MAP pairs of parts of 65535, the first row on top."""
    import numpy as np
    f = game.file(LIST)
    smoothing = next(material_of(f, p)["_Smoothing"] for p in f.of_class(unity.MATERIAL) if f.reader(p).string() == MATERIALS[effect])
    _, image = decoded(game.named(LIST, unity.TEXTURE, MAPS[effect]))
    a = np.asarray(image.convert("RGBA")).astype(np.float32)[::-1] / 255        # from below, as the chips count

    def at(shift):
        h, w = a.shape[:2]
        t = (np.arange(MAP) + 0.5) / MAP + shift
        x, y = np.clip(t * w - 0.5, 0, w - 1.001), np.clip(t * h - 0.5, 0, h - 1.001)
        i, j = x.astype(int), y.astype(int)
        fx, fy = (x - i)[None, :, None], (y - j)[:, None, None]
        top = a[j][:, i] * (1 - fx) + a[j][:, i + 1] * fx
        low = a[j + 1][:, i] * (1 - fx) + a[j + 1][:, i + 1] * fx
        return top * (1 - fy) + low * fy
    if effect in (2, 6, 9):                 # the shader without smoothing
        c = at(0)
    else:
        c = (at(-smoothing * 0.01) + at(smoothing * 0.01)) / 2
    u = c[..., 1] * 0.7544379 + c[..., 0] * 0.2514793
    v = 1 - (c[..., 3] * 0.7544379 + c[..., 2] * 0.2514793)
    return (np.clip(np.stack([u, v], axis=-1)[::-1], 0, 1) * 65535 + 0.5).astype("<u2").tobytes()


def profiles(game):
    """Buttons: {name: [pressed, chosen]}, each [seconds, seconds back, {part: change}]"""
    out = {}
    for p in json.loads(unity.read_text(game.resource("buttonprofiles/buttonprofiles"))):
        changes = [None, None]
        for t in p["transitionList"]:
            parts = {}
            for part in t["targetList"]:
                d, change = part["data"], {}
                for key, short in (("colourField", "c"), ("scaleField", "s"), ("positionField", "p")):
                    v = d.get(key)
                    if v and v["usingField"]:
                        x = v[key[:-5]]
                        change[short] = scene.colour([x[k] for k in "rgba"]) if short == "c" else [scene.short(x["x"]), scene.short(x["y"])] if short == "p" else x
                parts[part["id"]] = change
            changes[t["type"]] = [t["transitionDuration"], t["transitionDuration"] if t["isOutDurationSameAsIn"] else t["uniqueOutTransitionDuration"], parts]
        out[p["name"]] = changes
    return out


def baseline(font):
    """Where the letters stand in a line, in parts of the size: NGUI puts the bracket in the middle of it."""
    from PIL import ImageFont
    box = ImageFont.truetype(io.BytesIO(font), 1000).getbbox(")", anchor="ls")
    return (1000 - box[1] - box[3]) / 2000


def convert(z, target):
    game = unity.Game(z)
    k = SCALE[target]
    s, tree = scene.read(game, mono.Classes(os.path.join(HERE, "thats_you_schema.json"), weights=False))

    sizes = {}
    f = game.file(LIST)
    for number in sorted(s.atlases):
        texture, sprites = atlas(f, number)
        _, sheet = decoded(f.reader(texture))
        for a, name in sorted(s.sprites):
            if a != number or name not in sprites:
                continue
            v = sprites[name]
            part = sheet.crop((v["x"], v["y"], v["x"] + v["w"], v["y"] + v["h"]))
            key = "%d_%s" % (number, name)
            sizes[key] = [v["w"], v["h"], v["bl"], v["bt"], v["br"], v["bb"], v["pl"], v["pt"], v["pr"], v["pb"]]
            yield "img/" + key, packed(shrunk(part, k)), "Grafika"
    pictures = {name: game.file(at[0]).reader(at[1]) for name, at in s.textures.items() if not name.startswith(("mainlogo", "passplay", "book_", "card_debug"))}
    cards = {c["cardId"]: c["cardTexturePath"].lower() for c in loose(unity.read_text(game.resource("cards/carddata")).decode("utf-8-sig"))["cards"]}
    scenarios = {}
    for v in loose(unity.read_text(game.resource("scenarios/scenariodata")).decode("utf-8-sig"))["scenarios"]:
        path = v["backgroundTexturePath"].lower()
        if path in game.resources:
            scenarios[v["scenarioId"]] = [path.split("/")[-1], v["backgroundTextureWidth"], v["uvRectX"], v["uvRectY"], v["uvRectWidth"], v["uvRectHeight"], v["backgroundType"]]
            pictures[path.split("/")[-1]] = game.resource(path)
    for path in cards.values():
        pictures[path.split("/")[-1]] = game.resource(path)
    for key in game.resources:
        if key.startswith("localisedlogoimages/") and "passplay" not in key:
            pictures[key.split("/")[-1]] = game.resource(key)
    grounds = {v[0] for v in scenarios.values()}
    for name, r in sorted(pictures.items()):
        _, image = decoded(r)
        sizes[name] = [image.width, image.height] + [0] * 8
        # The background fills the whole screen, which is wider than the rest.
        yield "img/" + name, packed(shrunk(image, min(1, k * 1.4) if name in grounds else k)), "Grafika"

    cards = {c: path.split("/")[-1] for c, path in cards.items()}
    baselines = []
    for i, (name, number) in enumerate(s.fonts):
        try:
            font = unity.read_font(game.file(name).reader(number))
        except (ValueError, KeyError):      # Arial, which belongs to the phone
            baselines.append(0.76)
            continue
        baselines.append(round(baseline(font), 4))
        yield "font/%d.ttf" % i, font, "Font"
    yield "screens.json", compact({"tree": tree, "pictures": sizes, "buttons": profiles(game), "cards": cards, "scenarios": scenarios, "baselines": baselines}), "Układy i animacje ekranów"

    for place in (HERE, os.path.join(HERE, "../../../shared/fonts")):
        if os.path.isfile(os.path.join(place, LETTERS)):
            with open(os.path.join(place, LETTERS), "rb") as file:
                yield "font/more.ttf", file.read(), "Font projektu (Liberation Sans)"
            break
    else:
        raise ValueError("brak pliku " + LETTERS)

    for key in sorted(game.resources):
        if key.startswith("localisation/apptext_") and "_dbg" not in key and "_gbr" not in key:
            lines = [line.rstrip("\r") for line in unity.read_text(game.resource(key)).decode("utf-8-sig").split("\n")[1:]]
            yield "text/%s.tsv" % key.split("_", 1)[1][:-4], ("\n".join(line for line in lines if "\t" in line) + "\n").encode(), "Teksty"

    if target in ("vita", "ios"):           # the ones with a camera
        for effect in MAPS:
            yield "fx/%d.map" % effect, camera_map(game, effect), "Efekt aparatu"

    headers = audio.SetupHeaders(z.read("lib/arm64-v8a/libunity.so"))
    table, done = [], set()
    for v in loose(unity.read_text(game.resource("audio/sounddata")).decode("utf-8-sig"))["sounds"]:
        event, path = v["soundEvent"], v["soundPath"].lower()
        files = []
        if path and (event in KEPT or not event.startswith(SILENT)):
            key = "audio/sounds/" + path
            # The path means a file or a folder with several, of which one is chosen each time.
            for clip in [key] if key in game.resources else sorted(r for r in game.resources if r.startswith(key + "/")):
                name = clip.split("/")[-1]
                files.append(name)
                if name not in done:
                    done.add(name)
                    source, off, size = unity.read_audio(game.resource(clip))
                    yield "snd/%s.ogg" % name, audio.fsb_to_ogg(game.raw(source.rsplit("/", 1)[-1])[off:off + size], headers), "Dźwięk"
        if files:
                table.append([EVENTS.get(event, -1), event, int(v["type"] == "LOOPING"), files])
    yield "sounds.json", compact(table), "Lista dźwięków"


GAME = ThatsYou()


def build(apk_path, target, program, progress=None):
    """Used by the web page."""
    return kit.build(GAME, apk_path, target, program, progress)


if __name__ == "__main__":
    sys.exit(kit.main(GAME))
