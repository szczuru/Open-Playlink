"""What differs between the releases of the game that share this port: where the APK keeps its pictures, texts and screens."""
import re

LANGUAGES = "ar cs da de el en en-us es es-mx fi fr fr-ca hu it nl no pl pt pt-br ru sv tr".split()

# Tablet variants, test buttons, the camera, timelines, and visuals that the port places by its own rules.
DROP = (r"Tablet|tablet|Debug|PassPlay|PassGame|TabletUI|MobileUI|Version|ArEffects|AR EFFECTS|Timeline|Particle|Sparkle|\(off\)|^FX"
        r"|FullScreenArea|TopBarViewTemplate\(Clone\)|^Paint|Conceal|Critter|ScratchPanel|ExplosionEffect|BombBoundary|LiveFeed|"
        r"FlashpointsVisual|SwitchedOffForNow|RainbowBackground|^PowerPlayTemplates$|^Effects$|^Layouts$|^FaceGuide$|Marketing|Prototype")

SCREENS = {     # name used by the port: (container, beginning of the object name[, path of a part of it])
    "initial": ("Screens", "01 "), "joined": ("Screens", "03 "), "name": ("Screens", "04 "), "trivia": ("Screens", "08 "),
    "category": ("Screens", "09 "), "power": ("Screens", "10 "), "confirm": ("Screens", "15 "), "avatar": ("Screens", "18 "),
    "overrule": ("Screens", "19 "), "sorting": ("Screens", "21 "), "linking": ("Screens", "22 "),
    "holding": ("Screens", "30 "), "tv": ("Screens", "33 "), "continue": ("Screens", "40 "), "help": ("Screens", "41 "),
    "ip": ("Screens", "45 "), "ps4": ("Screens", "46 "), "back": ("Overlays", "05 "), "popup": ("Overlays", "19 "),
    "fact": ("Overlays", "20 PartyGameFact"), "pause": ("Overlays", "35 "), "options": ("Overlays", "37 "), "status": ("Overlays", "50 "),
    "lost": ("Overlays", "96 "), "topbar": ("ViewTemplates", "TopBarViewTemplate"),
}

SOUNDS = """START_BUTTON_HELD START_BUTTON_FULL POWER_PLAY_BOMB_TRIGGERED POWER_PLAY_FREEZE_CRACK POWER_PLAY_PAINT_WIPE
INITIAL_LOGO_APPEAR JOIN_PS4_BUTTON_CLICKED PROFILE_NAME_SELECTED PROFILE_NAME_TO_CHAR_SELECT PROFILE_CHARACTER_RESERVED
PROFILE_AVATAR_TO_CONFIRM PROFILE_PHOTO_AREA_TRANSITION TAKE_PHOTO MISC_CAMERA_BUTTONS
AVATAR_SELECT CONFIRM_BUTTON_CLICKED PROFILE_CONFIRM_OUTRO GENERIC_BUTTON_CLICKED BACK_BUTTON_CLICKED
CONTINUE_BUTTON_ARRIVE CONTINUE_BUTTON_SELECT CATEGORY_SELECT_APPEAR CHOOSE_CATEGORY_SELECT POWER_PICK_APPEAR
VETO_BUTTON_CLICKED POWER_PLAY_SELECT_SLOT_SELECT POWER_PLAY_SELECT_TARGET POWER_PLAY_CONFIRM_TARGET ANSWER_SELECT
ANSWER_WRONG CHALLENGE_ANSWER_CORRECT CHALLENGE_ANSWER_WRONG CHALLENGE_SELECT_ITEM KNOWLEDGE_SCROLL_CLICK""".split()


class Edition:
    drop = re.compile(DROP)
    languages = LANGUAGES
    atlases = ["GUISharedNewAtlas", "GUIKipARGB", "GUIKipVersatile", "GuiKipTintMaskAtlas", "GUIKipGlitter", "GUIAdditive", "AnimagicAtlas"]
    icon = "res/drawable-xxxhdpi-v4/app_icon.png"
    sound_numbers = {}      # in the sequel the sound table has numbers instead of names
    timelines = False       # export the animations of the scene as data
    cracks = True
    photo_effects = True
    # What the materials of the screens draw, by the number of the file with their shader.
    shaders = {"sunburst": {22, 10}, "spiral": {32, 8}, "circle": {45}, "glitter": {49}}

    def pictures(self):
        """Pictures of the characters: file name -> resource."""
        out = {}
        for kind, folder in (("avatar_", "avatarwithoutline_"), ("plain_", "avatarnooutline_"), ("glitter_", "avatarglitteroutline_")):
            out.update({kind + a: "controlledimages/avatars/" + folder + a for a in self.avatars})
        for i in range(1, self.doors + 1):
            out["door_%02d" % i] = "controlledimages/doors/door_%02d" % i
            out["door_glitter_%02d" % i] = "controlledimages/doors/door_glitter_%02d" % i
        return out


class Kip(Edition):
    program = "kip"
    title = "Knowledge is Power"
    package = "com.playstation.knowledge"
    certificate = "e40eef2863aed5965284184a06de06f7117f4b80452ce3ad0e79423d2b8a1e16"
    apks = {"b8382fe09858b5eabf953322ecefd0485db67c15c8e283ef083b89fc0e15892d": "1.5 (10508)"}
    # The name of the app where it was translated, by the number of the system language of the Vita. The rest use the English one.
    titles = {3: "Saber es Poder", 4: "Wissen ist Macht", 5: "Sapere è Potere", 7: "Saber é Poder", 8: "Знание - сила",
              16: "Wiedza to Potęga", 17: "Conhecimento é Poder"}
    # The same for the New 3DS, whose languages have other numbers and do not include Polish.
    titles_3ds = {3: "Wissen ist Macht", 4: "Sapere è Potere", 5: "Saber es Poder", 9: "Saber é Poder", 10: "Знание - сила"}
    avatars = ["cowgirl", "hotdog", "mountaineer", "princess", "scientist", "skulllady", "spaceman", "wizard"]
    doors = 10
    screens = dict(SCREENS, guess=("Screens", "20 "), frame=("Overlays", "16 "))
    fonts = {"title": "Museo Cyrl 700", "body": "CaeciliaET-Bold"}
    facts = "KIP_Fact_Text"
    sounds = SOUNDS + ["GUESSTIMATE_CONFIRM", "GUESSTIMATE_SLIDER_MOVE"]
    # Pictures of the main scene. The look of the photo for every character is a table of colours, a darker or
    # coloured rim, and snow for the mountaineer.
    scene = {"splat_%d" % i: "PaintSplat%02d" % i for i in range(1, 5)}
    scene.update({"bit_%d" % i: "PaintBit%02d" % i for i in (1, 2, 4)})
    scene.update({"glitter": "Glitter_Combo4", "mask_target": "powerPlayTargetCircleMask", "explosion": "Explosion"})
    scene.update({"filter_" + a: "LUT_" + n for a, n in (
        ("cowgirl", "Cowgirl"), ("hotdog", "HotDog"), ("mountaineer", "Mountaineer"), ("princess", "Princess"),
        ("scientist", "Scientist"), ("skulllady", "Lover"), ("spaceman", "Spaceman"), ("wizard", "Wizard"))})
    scene.update({"filter_rim": "VignetteMask", "filter_snow": "Mountaineer_SnowCircleSettled"})
    scene.update({"freeze_%d" % i: "Freeze%d" % i for i in range(1, 6)})
    resources = {}


class Decades(Edition):
    program = "decades"
    title = "Knowledge is Power - Decades"
    package = "com.playstation.kipdecades"
    certificate = "a5e0f7aabb027c465b578bdd57bf6f93afd34a1a07ed7dd38c303a145bf5e62d"
    apks = {"877c21a0baf6e88d526acff64683746259f359a432434291b1cea5c8f629a60e": "1.4 (10404)"}
    titles = {2: "Knowledge is Power: Generations", 3: "Saber es Poder: Generaciones", 4: "Wissen ist Macht: Dekaden",
              5: "Sapere è Potere: I Decenni", 7: "Saber é Poder: Gerações", 8: "Знание - сила: Эпохи",
              16: "Wiedza to Potęga: Dekady", 17: "Conhecimento é Poder: Décadas"}
    shaders = {"sunburst": set(), "spiral": {30, 8}, "circle": {46}, "glitter": {14}}
    photo_effects = False       # the hats and beards of the sequel are not converted yet, only the colours of the photo
    avatars = ["country", "electro", "fashion", "gamer", "hiphop", "internet", "popcorn", "rocker"]
    doors = 1
    atlases = Edition.atlases + ["GUIKipPPIcon"]
    screens = dict(
        SCREENS, ordering=("Screens", "23 "), missing=("Screens", "24 "), matching=("Screens", "25 "), odd=("Screens", "26 "),
        cog=("Overlays", "40 "), before=("Overlays", "41 "), hint=("Overlays", "97 "),
        locks=("Screens", "08 ", "HotspotGlobalVisual P12"), bug=("Screens", "08 ", "MilleniumBugGlobalVisual P15"),
        zip=("Screens", "08 ", "ZipAnswerVisual 60"), disco=("Screens", "08 ", "DiscoInfernoGlobalVisual 18"),
        floor=("Screens", "08 ", "DiscoInfernoAnswerVisual"))
    fonts = {"title": "Hipopotam Studio - MrDumDum-Heavy", "body": "FedraSansArabicAR+LT-Medium"}
    facts = "KIP2_Fact_Text"
    scene = {"splat_%d" % i: "PaintSplat%02d" % i for i in range(1, 5)}
    scene.update({"bit_%d" % i: "PaintBit%02d" % i for i in (1, 2, 4)})
    scene.update({"glitter": "ColouredGlitterBen", "mask_target": "powerPlayTargetCircleMask", "explosion": "Explosion",
                  "filter_rim": "VignetteMask", "chain_line": "stripe_ben_wide", "prism_face": "UV_SpinnerFace_AOtest", "prism_stripes": "prismstripes",
                  "zip_top": "zip_top", "zip_bottom": "zip_bottom", "zip_left": "zip_left", "zip_right": "zip_right"})
    scene.update({"filter_" + a: "LUT_" + n for a, n in (
        ("country", "Country"), ("electro", "Electro"), ("fashion", "Fashion"), ("gamer", "Gamer"),
        ("hiphop", "HipHop"), ("internet", "Internet"), ("popcorn", "Popcorn"), ("rocker", "Rocker"))})
    resources = {"freeze_%d" % i: "controlledimages/powerplays/freeze/iceblock_%d" % i for i in range(1, 6)}
    sound_numbers = {
        "JOIN_PS4_BUTTON_CLICKED": 0, "GENERIC_BUTTON_CLICKED": 1, "CONFIRM_BUTTON_CLICKED": 3, "AVATAR_SELECT": 4,
        "MISC_CAMERA_BUTTONS": 8, "CHALLENGE_ANSWER_CORRECT": 13, "CHALLENGE_ANSWER_WRONG": 14, "CHALLENGE_SELECT_ITEM": 15,
        "START_BUTTON_HELD": 16, "START_BUTTON_FULL": 17, "VETO_BUTTON_CLICKED": 20, "CATEGORY_SELECT_APPEAR": 21,
        "CHOOSE_CATEGORY_SELECT": 22, "ANSWER_SELECT": 23, "POWER_PICK_APPEAR": 24, "TAKE_PHOTO": 28,
        "POWER_PLAY_BOMB_TRIGGERED": 31, "POWER_PLAY_FREEZE_CRACK": 32, "POWER_PLAY_PAINT_WIPE": 33, "POWER_PLAY_LOCKDOWN_CLICK": 34,
        "POWER_PLAY_ZIP_END": 39, "POWER_PLAY_SELECT_SLOT_SELECT": 40, "POWER_PLAY_CONFIRM_TARGET": 42, "POWER_PLAY_SELECT_TARGET": 43,
        "BACK_BUTTON_CLICKED": 55, "CONTINUE_BUTTON_ARRIVE": 57, "CONTINUE_BUTTON_SELECT": 58, "KNOWLEDGE_SCROLL_CLICK": 70,
        "ANSWER_WRONG": 80, "INITIAL_LOGO_APPEAR": 90, "PROFILE_NAME_SELECTED": 151, "PROFILE_NAME_TO_CHAR_SELECT": 153,
        "PROFILE_PHOTO_AREA_TRANSITION": 154, "PROFILE_CHARACTER_RESERVED": 155, "PROFILE_AVATAR_TO_CONFIRM": 156,
        "PROFILE_CONFIRM_OUTRO": 158, "POWER_PLAY_SCRAMBLE_APPEAR": 200, "POWER_PLAY_SCRAMBLE_FINISHED": 202, "POWER_PLAY_BUG_TAP": 251,
        "CHALLENGE_CHAINING_CORRECT": 400, "CHALLENGE_CHAINING_INCORRECT": 401, "CHALLENGE_CHAINING_SUCCESS": 402,
        "CHALLENGE_COMPLETING_CORRECT": 403, "CHALLENGE_COMPLETING_INCORRECT": 404, "CHALLENGE_ELIMINATING_CORRECT": 405,
        "CHALLENGE_ELIMINATING_INCORRECT": 406, "CHALLENGE_ELIMINATING_SLIDE_IN": 407, "CHALLENGE_MATCHING_CORRECT": 410,
        "CHALLENGE_MATCHING_INCORRECT": 411, "CHALLENGE_MATCHING_NEW_ANSWER_APPEAR": 412}
    sounds = list(sound_numbers)
    timelines = True


KIP, DECADES = Kip(), Decades()
