"""The screens of That's You! (NGUI widgets of one Unity scene) as one tree for the port: widgets with their anchors, buttons, and the sequences of
the original that move them.
"""
import math

import unity

SCENE = "level1"
GAME_OBJECT, TRANSFORM = 1, 4
KINDS = {"UIWidget": 1, "UISprite": 2, "UITexture": 3, "UILabel": 4}
# Parts of the screens that the port does not show: other devices, development, three-dimensional models, the making of questions.
DROP = ("Debug", "3D", "UserInputRelayer", "shareLockButton", "SocialShare", "NonVisualButton")
KEEP = {"Overlays": (5, 9, 10, 15, 19, 20, 25, 30, 34, 35, 37, 40, 50, 96), "Screens": (1, 3, 4, 5, 6, 7, 8, 10, 11, 12, 14, 15, 16, 17, 20, 30, 31, 32, 33, 34, 40, 41, 45, 46)}


def short(v, digits=3):
    if isinstance(v, (list, tuple)):
        return [short(x, digits) for x in v]
    v = round(v, digits)
    return int(v) if v == int(v) else v


def colour(c):
    return "%02x%02x%02x%02x" % tuple(max(0, min(255, round(x * 255))) for x in c)


class Scene:
    def __init__(self, game, classes):
        self.game, self.classes, self.file = game, classes, game.file(SCENE)
        self.names, self.scripts, self.owner = {}, {}, {}       # GameObject -> its name; -> [(class, path)]; component -> GameObject
        self.place, self.kids, self.up = {}, {}, {}
        self.sprites, self.textures, self.fonts, self.atlases = set(), {}, [], {}
        f, classnames = self.file, {}
        externals = [e.rsplit("/", 1)[-1] for e in f.externals]
        self.externals = externals
        for p in f.of_class(GAME_OBJECT):
            r = f.reader(p)
            parts = [r.unpack("iq")[1] for _ in range(r.unpack("i"))]
            r.unpack("i")
            name = r.string()
            r.unpack("H")
            self.names[p] = (name, bool(r.unpack("B")))
            for c in parts:
                self.owner[c] = p
        transforms = {}
        for p in f.of_class(TRANSFORM):
            r = f.reader(p)
            owner = r.unpack("iq")[1]
            v = r.unpack("10f")
            kids = [r.unpack("iq")[1] for _ in range(r.unpack("i"))]
            transforms[p] = owner
            turn = math.degrees(math.atan2(2 * (v[3] * v[2] + v[0] * v[1]), 1 - 2 * (v[1] ** 2 + v[2] ** 2)))
            self.place[owner] = (v[4], v[5]), turn, (v[7], v[8])
            self.kids[owner] = kids
        for owner, kids in self.kids.items():
            self.kids[owner] = [transforms[k] for k in kids if k in transforms]
            for k in self.kids[owner]:
                self.up[k] = owner
        self.values = {}
        for p in f.of_class(unity.BEHAVIOUR):
            r = f.reader(p)
            owner = r.unpack("iq")[1]
            on = r.unpack("B")
            r.align()
            file_id, script = r.unpack("iq")
            r.string()
            at = externals[file_id - 1], script
            if at not in classnames:
                s = game.file(at[0]).reader(at[1])
                s.string(), s.unpack("i")
                s.pos += 16
                name = s.string()
                space = s.string()
                classnames[at] = (space + "." if space else "") + name
            self.scripts.setdefault(owner, []).append((classnames[at], p, bool(on)))
            self.values[p] = classnames[at], r.pos

    def fields(self, p):
        cls, at = self.values[p]
        r = self.file.reader(p)
        r.pos = at
        return self.classes.read(r, cls)

    def script(self, owner, cls):
        return next((self.fields(p) for c, p, _ in self.scripts.get(owner, ()) if c == cls), None)

    def node_of(self, pointer):
        """The GameObject that a pointer to it or to one of its components means."""
        p = pointer[1]
        return p if p in self.names else self.owner.get(p, 0)

    def for_phone(self, owner):
        v = self.script(owner, "GuiViewDeviceSpecificContainer")
        if v and v["supportedDeviceTypes"] == [2]:
            return False
        name = self.names[owner][0]
        return not name.lower().startswith("tablet") and name != "tablet"

    # --- pictures ---
    def outside(self, pointer):
        return self.externals[pointer[0] - 1] if pointer[0] else SCENE

    def sprite(self, pointer, name):
        if not pointer[1] or not name:
            return ""
        self.atlases.setdefault(pointer[1], self.outside(pointer))
        self.sprites.add((pointer[1], name))
        return "%d_%s" % (pointer[1], name)

    def texture(self, pointer):
        if not pointer[1]:
            return ""
        at = self.outside(pointer), pointer[1]
        if at[0] == SCENE or self.game.file(at[0]).objects[at[1]][0] != unity.TEXTURE:
            return ""
        name = self.game.file(at[0]).reader(at[1]).string().lower().replace(" ", "_")
        self.textures[name] = at
        return name

    # --- tree ---
    def tree(self, owner, level=0, group=None):
        name, on = self.names[owner]
        if name.startswith(DROP) or not self.for_phone(owner):
            return None
        (x, y), turn, scale = self.place[owner]
        o = {"n": name, "i": owner}
        # The app switches the parts for a phone on and those for a tablet off.
        if not on and not self.script(owner, "GuiViewDeviceSpecificContainer"):
            o["off"] = 1
        if x or y:
            o["p"] = short((x, y), 2)
        if abs(turn) > 0.01:
            o["r"] = short(turn, 2)
        if short(scale) != [1, 1]:
            o["s"] = short(scale)
        for cls, p, enabled in self.scripts.get(owner, ()):
            self.part(o, owner, cls, p, enabled)
        kids = []
        for k in self.kids[owner]:
            if group in KEEP and int(self.names[k][0].split()[0].rstrip("abc") if self.names[k][0][:2].isdigit() else -1) not in KEEP[group]:
                continue
            t = self.tree(k, level + 1, self.names[k][0] if self.names[k][0] in KEEP else None)
            if t:
                kids.append(t)
        if kids:
            o["o"] = kids
        return o

    def part(self, o, owner, cls, p, enabled):
        if cls in KINDS:
            v = self.fields(p)
            o["k"] = KINDS[cls] if enabled else 1
            o["z"], o["d"] = [v["mWidth"], v["mHeight"]], v["mDepth"]
            if v["mPivot"] != 4:
                o["v"] = v["mPivot"]
            if v["mColor"] != (1.0, 1.0, 1.0, 1.0):
                o["c"] = colour(v["mColor"])
            if v["keepAspectRatio"]:
                o["R"] = [v["keepAspectRatio"], short(v["aspectRatio"], 4)]
            self.anchors(o, v)
            if cls in ("UISprite", "UITexture"):
                if v["mType"]:
                    o["t"] = v["mType"]
                if v["mFlip"]:
                    o["x"] = v["mFlip"]
                if v["mType"] == 3:
                    o["f"] = [v["mFillDirection"], short(v["mFillAmount"]), v["mInvert"]]
                if v["centerType"] == 0 and v["mType"] in (1, 4):
                    o["h"] = 1              # a frame
            if cls == "UISprite":
                o["g"] = self.sprite(v["mAtlas"], v["mSpriteName"])
            elif cls == "UITexture":
                o["g"] = self.texture(v["mTexture"])
                if v["mRect"] != (0.0, 0.0, 1.0, 1.0):
                    o["u"] = short(v["mRect"], 4)
            elif cls == "UILabel":
                font = self.outside(v["mTrueTypeFont"]), v["mTrueTypeFont"][1]
                if font not in self.fonts:
                    self.fonts.append(font)
                o["F"], o["S"], o["J"], o["O"] = self.fonts.index(font), v["mFontSize"], v["mAlignment"], v["mOverflow"]
                o["l"] = v["mText"]
                if v["mMaxLineCount"]:
                    o["N"] = v["mMaxLineCount"]
                if v["mEffectStyle"]:
                    o["E"] = [v["mEffectStyle"], colour(v["mEffectColor"]), *short(v["mEffectDistance"])]
                if v["mSpacingY"]:
                    o["Y"] = v["mSpacingY"]
        elif cls == "UIPanel":
            v = self.fields(p)
            o["P"] = v["mDepth"]
            if v["mAlpha"] != 1:
                o["a"] = short(v["mAlpha"])
            if v["mClipping"]:
                o["C"] = short(v["mClipRange"])
                o["Co"] = short(v["mClipOffset"])
            self.anchors(o, v)
        elif cls in ("ConstantLocalisedLabel", "DynamicLocalisedLabel", "SlottedDynamicLocalisedLabel"):
            v = self.fields(p)
            o["L"] = v.get("stringId") or v.get("initialStringId") or ""
        elif cls in ("LocalisedLogoImage", "LocalisedLogoSprite"):
            o["logo"] = self.fields(p)["logoType"]
        elif cls == "ScreenWidthResponseView":
            v = self.fields(p)
            o["W"] = [v["insetFromEdges"], v["maxWidth"]]
        elif cls in ("ButtonInteractionView", "ButtonInteractionToggleView"):
            v = self.fields(p)
            o["B"] = [v["chosenProfile"], *(self.targets(v.get(k)) for k in ("targetObjectManager", "toggleTargetObjectManager") if k in v)]
        elif cls in ("GuiScreenTransition", "GuiOverlayTransition"):
            v = self.fields(p)
            if cls == "GuiScreenTransition":
                o["T"] = [v["transitionType"], v["transitionState"], self.node_of(v["sequence"]) or owner, self.node_of(v["resetSequence"])]
            else:
                o["T"] = [v["overlayTransitionType"], v["transitionType"], owner, 0]
        elif cls in ("Sequence", "GuiBackgroundSequence"):
            v = self.fields(p)
            o["Q"] = [int(v["runConcurrently"]), int(v["resetOnBegin"])]
        elif cls == "TransitionController":
            o["M"] = self.timeline(self.fields(p)["timeline"])
        elif cls.endswith(("SequenceStep", "InitialiseStep")):
            step = self.step(owner, cls, self.fields(p))
            if step:
                o["q"] = step

    def anchors(self, o, v):
        a = [v[k + "Anchor"] for k in ("left", "right", "bottom", "top")]
        if any(x["target"][1] for x in a):
            o["A"] = [[self.node_of(x["target"]), short(x["relative"]), x["absolute"]] for x in a] + [v["updateAnchors"]]

    def targets(self, manager):
        return [[self.node_of(t["targetWidget"]) or self.node_of(t["targetsObject"]), t["targetId"], colour(t["normalColour"])] for t in manager["targetObjectList"]]

    # --- sequences ---
    def timeline(self, v):
        rows = []
        for e in v["entries"]:
            p = e["transitionActor"][1]
            if p in self.values:
                a = self.actor(p)
                if a:
                    rows.append([short(e["startTime"]), short(e["endTime"]), a])
        return {"d": short(v["state"]["transitionDuration"]), "back": int(v["reverseOut"]), "e": rows}

    def step(self, owner, cls, v):
        if cls == "TransitionControllerSequenceStep":
            return ["move", v["intendedTransitionState"], int(v["initialise"]), self.timeline(v["timeline"])]
        if cls == "TransitionInitialiserSequenceStep":
            found = [self.actor(p) for k in self.kids[owner] if self.names[k][1] for c, p, _ in self.scripts.get(k, ()) if "TransitionActor" in c and "Condition" not in c and "Corrector" not in c]
            return ["init", v["intendedTransitionState"], [a for a in found if a]]
        if cls == "InitialiseTransitionTimelineSequenceStep":
            return ["start", v["initialiseTo"], self.node_of(v["target"])]
        if cls == "WaitSequenceStep":
            return ["wait", short(v["duration"])]
        if cls == "SoundSequenceStep":
            return ["sound", v["soundEvent"], v["soundAction"]]
        if cls == "SetGameObjectEnabledSequenceStep":
            return ["show", [self.node_of(p) for p in v["gameObjects"]], int(v["objectsEnabled"])]
        if cls == "WaitForSequenceSequenceStep":
            return ["after", self.node_of(v["targetSequence"])]
        return ["other", cls]

    def actor(self, p):
        owner = self.owner[p]
        conditions = []
        for c, q, _ in self.scripts.get(owner, ()):
            if c == "DeviceTypeTransitionActorCondition" and self.fields(q)["deviceType"] == 2:
                return None
            if c == "TransitioningStateTransitionActorCondition":
                conditions.append(["state", self.fields(q)["stateToGoAt"]])
            elif c.endswith("ActorCondition") and c != "DeviceTypeTransitionActorCondition":
                conditions.append([c])
        cls, v = self.values[p][0], self.fields(p)

        def out(kind, target, first, last, curve=None, **more):
            a = {"k": kind, "t": self.node_of(target), "out": first, "in": last}
            if curve:
                a["c"] = short([x for k in curve for x in k], 4)
            if conditions:
                a["w"] = conditions
            a.update({k: 1 for k, x in more.items() if x})
            return a
        if cls in ("SoundTransitionActor", "JokerEarnedSoundTransitionActor"):
            return out("sound", (0, 0), v["sound"], v["soundType"])
        if cls == "NGUIWidgetScreenSideSlideTransitionActor":         # from the top or the bottom of the screen
            edge = 1024 if v["side"] == 0 else -1024
            for k in ("posIn", "posOut"):
                v[k] = v[k][0], v[k][1] + edge
        if cls in ("ObjectSlideTransitionActor", "ObjectSlideToPosTransitionActor", "NGUIWidgetScreenSideSlideTransitionActor"):
            return out("pos", v["targetTransform"], short(v["posOut"][:2], 2), short(v["posIn"][:2], 2), v["transitionCurve"], keep=v["dontInitialise"], now="ToPos" in cls)
        if cls in ("ObjectSlideToObjectTransitionActor", "ObjectSlideBetweenObjectsTransitionActor"):
            a = out("to", v["targetTransform"], self.node_of(v.get("outTransform", (0, 0))), self.node_of(v.get("inTransform", v.get("slideToObject"))), v["transitionCurve"], keep=v["dontInitialise"])
            return a
        if cls in ("ObjectScaleTransitionActor", "ObjectScaleFromCurrentTransitionActor"):
            return out("scale", v["target"], short(v["outScale"][:2]), short(v["inScale"][:2]), v["curve"], keep=v["dontInitialise"], now="Current" in cls)
        if cls == "ObjectRotationTransitionActor":
            return out("turn", v["target"], short(v["rotationOut"]), short(v["rotationIn"]), v["transitionCurve"])
        if cls == "ObjectActivityTransitionActor":
            return out("on", v["target"], 0, int(v["activate"]))
        if cls in ("NGUIWidgetColourTransitionActor", "NGUIWidgetToColourTransitionActor"):
            return out("colour", v["sprite"], colour(v["colourOut"]), colour(v["colourIn"]), v["transitionCurve"], hide=v["switchOffWhenInvisible"], now="ToColour" in cls,
                       keep=v.get("dontSetOnInitialise"))
        if cls == "NGUIWidgetSizeTransitionActor":
            return out("size", v["widget"], short(v["sizeOut"]), short(v["sizeIn"]), v["transitionCurve"], noX=v["freezeX"], noY=v["freezeY"])
        if cls == "NGUIWidgetSizeCopyTransitionActor":
            return out("sizeof", v["widget"], self.node_of(v["outWidget"]), self.node_of(v["inWidget"]), v["transitionCurve"], noX=v["freezeX"], noY=v["freezeY"])
        if cls == "NGUISpriteFillTransitionActor":
            return out("fill", v["sprite"], short(v["fillOut"]), short(v["fillIn"]), v["transitionCurve"])
        if cls == "NGUILabelChangeLocalisedTextTransitionActor":
            return out("say", v["label"], "", v["stringId"])
        if cls in ("ZoomBackgroundUVTransitionActor", "ZoomBackgroundUVFromPointUVTransitionActor"):
            return out("ground", (0, 0), short(v["outRect"], 4), short(v["inRect"], 4), v["curve"], point="Point" in cls)
        return None


def read(game, classes):
    s = Scene(game, classes)
    root = next(p for p, (n, _) in s.names.items() if n == "NGUIRoot")
    s.names[root] = "NGUIRoot", True
    s.place[root] = (0, 0), 0, (1, 1)
    return s, s.tree(root)
