#!/usr/bin/env python3
"""BYO-APK: prepares the assets of the Ticket to Ride port from the user's own APK and the OBB file that belongs to it.

  python ticket_to_ride_assets.py verify  app.apk main.obb
  python ticket_to_ride_assets.py extract app.apk main.obb --out DIR
  python ticket_to_ride_assets.py build   app.apk main.obb --target switch|vita|ios --program BUILT --out FILE
"""
import html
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

COLOURS = ("Yellow", "Green", "Red", "Blue", "Purple")
CARDS = {"red": "red", "green": "green", "blue": "blue", "white": "white", "black": "black", "orange": "brown", "purple": "purple", "yellow": "yellow",
         "loco": "loco"}
# map -> map whose picture it uses, pictures of its tickets, of its train cards
STYLE = {"as": ("as", "as", "us"), "ch": ("ch", "ch", "us"), "eu": ("eu", "eu", "eu"), "in": ("in", "in", "us"), "us": ("us", "us", "us"),
         "u1": ("us", "u2", "us"), "u2": ("us", "u2", "us"), "u3": ("us", "u2", "us"), "nc": ("nc", "nc", "nc"), "pa": ("pa", "pa", "us"),
         "e1": ("eu", "e2", "eu"), "e2": ("eu", "e2", "eu"), "e3": ("eu", "e2", "eu"), "uk": ("uk", "uk", "uk"), "ua": ("uk", "uk", "uk"),
         "de": ("de", "de", "de"), "fr": ("fr", "fr", "us"), "ow": ("ow", "ow", "us"), "mu": ("mu", "mu", "us")}
THUMBS = {"as": "Asia", "ch": "Swiss", "eu": "Europe", "in": "India", "us": "US", "u1": "US-1910Classic", "u2": "US-1910Mega", "u3": "US-1910BigCities",
          "nc": "Nordic", "pa": "Pennsylvania", "e1": "Europe-1912Expanded", "e2": "Europe-1912Mega", "e3": "Europe-1912BigCities",
          "uk": "UnitedKingdom", "ua": "UnitedKingdomAdvanced", "de": "Germany", "fr": "France", "ow": "OldWest"}
# name in the port -> name in the OBB, width on the stage of 1280 units. $ stands for each colour of the players.
PICTURES = {
    "notebook": ("dialogue-box_Big", 816), "deco": ("deco-frame", 640), "dialog": ("dialogue-box_Medium", 640), "wallet": ("wallet-support-player", 900),
    "gears": ("small-bg-gear-decoration-Left", 508), "panel": ("map-support-ps4", 613), "ring": ("avatar-ring-ps4", 281), "bulb": ("avatar-bulb-ps4", 209),
    "namebox": ("game-title-support", 540), "flag_on": ("button-first-player-On", 116), "flag_off": ("button-first-player-Off", 116),
    "play_on": ("button-Big-Green", 295), "play_off": ("button-Big-Disable", 295), "button_green": ("button-Green", 210), "button_red": ("button-Red", 210),
    "button_blue": ("button-Blue", 210), "back": ("small-button-deploy-down", 73), "change": ("small-button-change-map", 154),
    "warning": ("warning-icon", 81), "add": ("AddPLayer", 110), "ring_human": ("small-ring-avatar-Human", 180), "ring_bot": ("small-ring-avatar-Bot", 180),
    "ring_floor": ("ring-avatar-Bot-bg", 120), "deck_cards": ("deck-cardLevel-50", 156), "deck_tickets": ("deck-destiLevel-50", 156),
    "deck_short": ("ticket-back-short", 125), "deck_long": ("ticket-back-long", 125), "ticket_back": ("ticket-icon-Back", 48), "no_card": ("emptyDeckCard", 125),
    "ticket_done": ("ticket-DoneFrame", 150), "ticket_todo": ("ticket-ToDoFrame", 150), "ticket_light": ("ticketHighlights", 150),
    "column": ("Support_Cards", 157), "column_$": ("cards-support-$", 140), "opponent_human_$": ("small-support-opponent-Human-Horizontal-$", 178),
    "opponent_bot_$": ("small-support-opponent-Bot-Horizontal-$", 178), "opponent_light_$": ("small-support-opponent-highlight-Horizontal-$", 178),
    "icon_card": ("small-icon-card", 40), "icon_ticket": ("small-icon-ticket", 40), "icon_ok": ("ticket-counter-done-icon", 60),
    "icon_no": ("ticket-counter-not-done-icon", 60), "face_human_$": ("avatar-human-$", 100), "face_huntingbot_$": ("avatar-huntingbot-$", 130),
    "face_vanderbot_$": ("avatar-vanderbot-$", 130), "face_stanbot_$": ("avatar-jane-$", 130), "face_loughbot_$": ("avatar-margot-$", 130),
    "face_$": ("local-player-big-avatar-$", 232), "choice_$": ("choice-$", 130), "choice_on_$": ("choice-$-selected", 130), "ribbon_$": ("ruban-score-$", 301),
    "watch": ("support-train-player", 218), "train_$": ("train-$", 138), "banner": ("small-your-turn_horizontal", 534), "station_$": ("station-$", 45),
    "tower_$": ("station-$-Big", 100), "city_ok": ("cityHighlightOK", 60), "city_ko": ("cityHighlightKO", 60), "city_on": ("cityHighlightSelected", 60),
    "glow_ok": ("cityGlowOK", 120), "glow_on": ("cityGlowSelected", 120), "podium": ("podium", 536), "place_1": ("number-1", 60), "place_2": ("number-2", 60),
    "place_3": ("number-3", 60), "place_4": ("number-4", 60), "place_5": ("number-5", 60), "halo": ("halo", 320), "share_back": ("shares-card-back", 125),
    "hand_$": ("T2R-dialogue-playerHand-$", 640), "taken": ("techno-card-taken", 150), "mandala": ("Bonus-tickets-mandala-validated", 60),
    "wagons_$": ("wagons-$", 640),
}
RAILROADS = ("BRnP", "JCL", "WM", "NYCentral", "LehighValley", "ReadingLines", "Erie", "BnO", "Pennsylvania")
BONUSES = {"bonus_explorer": "AsianExplorer", "bonus_double": "DoubleHeading", "bonus_beam": "EqualisingBeam", "bonus_risky": "RiskyContracts",
           "bonus_tickets": "GlobeTrotter", "bonus_tickets_de": "GermanGlobeTrotter", "bonus_tickets_nc": "NordicGlobeTrotter",
           "bonus_longest": "LongestRoute", "bonus_longest_in": "IndianLongestRoute", "bonus_longest_mu": "MiniUSALongestRoute"}
SOUNDS = ("ButtonClick", "GSU_F_BotOff", "GSU_F_BotOn", "IG_F_Cant", "IG_F_Ferry", "IG_F_GoalCard", "IG_F_GoalSet", "IG_F_Mountain", "IG_F_Station",
          "IG_F_TunnelFree", "IG_F_TunnelTax", "IG_F_WagonCard", "IG_J_PlayerTurnOff", "IG_J_PlayerTurnOn", "Intro_J_ConnectFail", "Intro_J_Connected2",
          "Intro_J_Disconnected", "SS_J_GoalNo_Var", "SS_J_GoalYes_Var", "SS_J_LongestRoad", "card_dealt3", "cash_register3", "putTrackPiece",
          "startGame", "ticketCompletedVictory", "victoryJingle") + tuple("IG_F_Drop_%d" % n for n in range(1, 11))
LANGUAGES = ("en", "fr", "de", "it", "es")
TEXTS = ("localizedStrings", "standardStrings", "errorMessages")
UNUSED = re.compile("Achiev|Tuto|Shop|Facebook|Twitter|Account|Chat|Rematch|Login|Rules|Purchase|GameCenter|CreateGame|JoinGame|Observ|Resume.*Session|"
                    "SettingsScreen|News|Buddies|HintId|StatusBanner|Camera|WifiDirect|Highscore|RankScore|Credits|EULA", re.I)


class TicketToRide(kit.Game):
    program = "ticket-to-ride"
    title = "Ticket to Ride"
    package = "com.daysofwonder.tt.androidPlayLink"
    certificate = "12cea2966d45de83581c65e2412a058f5a56f9fab4bc91396302c114904d1157"
    apks = {"95eff803c42132ad96cba69ae8e1f15ec1dfa28ab8bb557d395f31c9020d9bff": "2.7.2"}
    extra = ("OBB (main.6472.com.daysofwonder.tt.androidPlayLink.obb)", "3e8f2fb753b4f143f6f904acc270f81e648214318e0caf147a2ac03f6b5637cf")
    icon = "res/drawable-xxxhdpi-v4/icon_playlink.png"
    titles = {17: "Wsiąść do Pociągu"}

    def convert(self, apk_path, extra_path, target):
        with zipfile.ZipFile(apk_path) as apk, zipfile.ZipFile(extra_path) as obb:
            yield from convert(apk, obb, target)


def font():
    for folder in (HERE, os.path.join(HERE, "../../../shared/fonts")):
        path = os.path.join(folder, "LiberationSans-Bold.ttf")
        if os.path.isfile(path):
            with open(path, "rb") as f:
                return f.read()
    raise FileNotFoundError("LiberationSans-Bold.ttf")


def convert(apk, obb, target):
    from PIL import Image
    import maps

    where = {}
    for name in obb.namelist():
        folder, _, file = name.rpartition("/")
        if folder.endswith(("-hd", "/sounds")) or folder.endswith("lproj"):
            where["en" if folder.endswith("en.lproj") else folder.rsplit("/", 1)[-1], file] = name
    folders = ("common-hd", "small-hd", "16-9-hd", "maps-small-hd", "tickets-small-hd", "track-pieces-small-hd")
    vita = target == "vita"
    sharp = 0.75 if vita else 1.5           # pixels of the screen for a unit of the stage

    def find(file):
        for folder in folders:
            if (folder, file) in where:
                return where[folder, file]
        raise KeyError(file)

    def load(file):
        image = Image.open(io.BytesIO(obb.read(find(file))))
        return image.convert("RGBA") if image.mode == "P" else image

    def fit(image, width):
        """Smaller when the screen shows it smaller."""
        w = round(width * sharp)
        if image.width <= w:
            return image
        if image.mode not in ("RGB", "L"):
            image = image.convert("RGBA").convert("RGBa").resize((w, max(1, round(image.height * w / image.width))), Image.LANCZOS)
            return image.convert("RGBA")
        return image.resize((w, max(1, round(image.height * w / image.width))), Image.LANCZOS)

    def png(image):
        out = io.BytesIO()
        image.save(out, "PNG", compress_level=6)
        return out.getvalue()

    def jpeg(image):
        out = io.BytesIO()
        image.convert("RGB").save(out, "JPEG", quality=90)
        return out.getvalue()

    # --- backgrounds: made of many pictures in the original, of one here; 200 units on both sides are for wide phones ---
    s = 0.75 if vita else 1.15

    def paste(to, image, x, y, w, h):
        image = image.convert("RGBA").resize((round(w * s), round(h * s)), Image.LANCZOS)
        to.paste(image, (round((x + 200) * s), round(y * s)), image)

    size = round(1680 * s), round(720 * s)
    station = load("bg-station-outside-blur.jpg")
    yield "img/station", jpeg(station.resize((round(1560 * s), round(720 * s)), Image.LANCZOS)), "Tło"
    wood = Image.new("RGB", size)
    paste(wood, load("play-panel-support.jpg"), -319, -447, 1920, 2035)
    yield "img/wood", jpeg(wood), "Tło"
    table = Image.new("RGB", size)
    for i in range(7):
        paste(table, load("bg-pattern.jpg"), -200 + 256 * i, -133, 257, 987)
    paste(table, load("top-wooden-bar.png"), -260, 40, 1800, 62)
    paste(table, load("bottom-wooden-bar.png"), -260, 620, 1800, 60)
    for colour in COLOURS:
        one = table.copy()
        cloth = load("Bottom_Verti_%s.png" % colour)
        cloth = cloth.crop((0, 74, cloth.width, cloth.height))
        for x in (-200, 640):
            paste(one, cloth, x, -110, 841, 204)
            paste(one, cloth, x, 630, 841, 204)
        yield "img/table_%s" % colour, jpeg(one), "Tło"

    # the frame of the map: corners, with a bit of each side between them
    corner, part = 102, Image.new("RGBA", (round(300 * s), round(300 * s)))
    for y, side in ((1, "Top"), (280, "Bottom")):
        paste(part, load("border-map-%s.png" % side), -200 + corner, y, 300 - 2 * corner, 19)
    for x, side in ((0, "Left"), (289, "Right")):
        paste(part, load("border-map-%s.png" % side), -200 + x, corner, 11, 300 - 2 * corner)
    for x, side in ((0, "Left"), (300 - corner, "Right")):
        for y, end in ((0, "Top"), (300 - corner, "Bottom")):
            paste(part, load("border-map-corner-%s-%s.png" % (end, side)), -200 + x, y, corner, corner)
    yield "img/frame", png(part), "Ramka mapy"

    for name, (file, width) in PICTURES.items():
        for colour in COLOURS if "$" in name else ("",):
            image = load(file.replace("$", colour) + ".png")
            if "wagons" in name and image.width != 960:
                raise ValueError("nieznany układ wagonów")
            yield "img/" + name.replace("$", colour), png(fit(image, width)), "Grafika"
    for i, name in enumerate(RAILROADS):
        yield "img/railroad_%d" % i, png(fit(load(name + "-icon.png"), 90)), "Grafika"
    for name, file in BONUSES.items():
        yield "img/" + name, png(fit(load(file + "BonusCard.png"), 160)), "Karta premii"
    for folder, file in sorted(where):
        if folder == "track-pieces-small-hd" and (found := re.fullmatch(r"trackpiece-(\d)-(\w+)Color\.png", file)):
            yield "img/piece_%s_%s" % (found[1], found[2]), png(fit(load(file), 60)), "Odcinek toru"

    for style in sorted({s[2] for s in STYLE.values()}):
        for colour, file in CARDS.items():
            yield "img/card_%s_%s" % (style, colour), png(fit(load("%s_WagonCard_%s.png" % (style, file)), 160)), "Karta wagonu"
    for file in sorted(f for folder, f in where if folder == "tickets-small-hd" and f.endswith("-small.png")):
        image = load(file)
        yield "img/ticket_" + file[:-len("-small.png")].lower(), png(fit(image, 190 if image.width > image.height else 122)), "Bilet"

    # --- maps ---
    data = maps.read(apk.read("lib/arm64-v8a/libt2r.so"))
    if "ua" not in data and "uk" in data:
        data["ua"] = data["uk"]
    for name in sorted({s[0] for s in STYLE.values()}):
        yield "img/map_" + name, obb.read(find("%sMap%s-small.jpg" % (name, "LowRes" if vita else ""))), "Mapa"
    for name, file in THUMBS.items():
        yield "img/thumb_" + name, jpeg(fit(load("map-small-%s.png" % file), 500)), "Miniatura mapy"
    for name, (picture, tickets, cards) in STYLE.items():
        if name not in data:
            raise ValueError("brak mapy " + name)
        data[name]["style"] = {"map": picture, "tickets": tickets, "cards": cards}
        yield "map/%s.json" % name, json.dumps(data[name], ensure_ascii=False, separators=(",", ":")).encode(), "Mapa: miasta, trasy, bilety"

    for name in SOUNDS:
        with_sounds = apk if "assets/sounds/%s.ogg" % name in apk.namelist() else obb
        yield "snd/%s.ogg" % name, with_sounds.read("assets/sounds/%s.ogg" % name), "Dźwięk"

    texts = {}
    for language in LANGUAGES:
        texts[language] = {}
        for file in TEXTS:
            path = "assets/%s.lproj/%s.xml" % (language, file)
            # not quite XML in places, so a parser refuses it
            source = re.sub("<!--.*?-->", "", (apk if path in apk.namelist() else obb).read(path).decode("utf-8-sig"), flags=re.S)
            for key, text in re.findall(r'<string\s+key="([^"]+)"[^>]*>(.*?)</string>', source, re.S):
                if text and not UNUSED.search(key):
                    text = re.sub(r"\s*\n\s*", " ", html.unescape(text).strip()).replace("\\n", "\n").replace("\\'", "'").replace('\\"', '"')
                    texts[language].setdefault(key, text)
    yield "texts.json", json.dumps(texts, ensure_ascii=False, separators=(",", ":")).encode(), "Teksty"
    yield "font/main.ttf", font(), "Font (Liberation Sans, licencja OFL)"


GAME = TicketToRide()


def build(apk_path, target, program, progress=None, extra_path=None):
    return kit.build(GAME, apk_path, target, program, progress, extra_path)


if __name__ == "__main__":
    sys.exit(kit.main(GAME))
