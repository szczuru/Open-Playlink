"""Turns the cooked UMG widgets of the game into a small JSON description of the screens, read by port/core/widgets.cpp.

The names of the fields are short; they are explained where that file reads them.
"""
import re

import unreal

ALIGN = {"HAlign_Fill": 0, "VAlign_Fill": 0, "HAlign_Left": 1, "VAlign_Top": 1, "HAlign_Center": 2, "VAlign_Center": 2, "HAlign_Right": 3, "VAlign_Bottom": 3}
VISIBILITY = {"Visible": 0, "Collapsed": 1, "Hidden": 2, "HitTestInvisible": 3, "SelfHitTestInvisible": 4}
DRAW = {"NoDrawType": 0, "Box": 1, "Border": 2, "Image": 3}
JUSTIFY = {"Left": 0, "Center": 1, "Right": 2}
WHITE = (1.0, 1.0, 1.0, 1.0)
SLOT_PADDING = (4.0, 2.0, 4.0, 2.0)
FONTS = {"PlayMoviesMainFont": "main", "PlayMoviesSubFont": "sub"}
SETTINGS = ("CardNumber", "IsHiddenAgenda", "IsGoldenHiddenAgenda", "IsPossiblePrediction", "IsRoleCard", "IsTrustCard", "SlotID", "TimeToHold", "Timeout")


def key(name):
    """The name of a text without what all of them have in common."""
    return re.sub(r"^APP_|_(OSD_HUD_)?_?000001$", "", name)


def short(v):
    """Numbers with five digits, so that the file stays small."""
    if isinstance(v, bool):
        return v
    if isinstance(v, float):
        v = float("%.5g" % v)
        return int(v) if v == int(v) else v
    if isinstance(v, (list, tuple)):
        return [short(x) for x in v]
    if isinstance(v, dict):
        return {a: short(b) for a, b in v.items()}
    return v


def plain(v):
    return v.split("::")[-1] if isinstance(v, str) else v


def margin(v, default=(0.0, 0.0, 0.0, 0.0)):
    if v is None:
        return list(default)
    return [v.get(k, d) for k, d in zip(("Left", "Top", "Right", "Bottom"), default)]


def colour(v, default=WHITE):
    return list(v or default)


class Exporter:
    def __init__(self, hue_shifts):
        self.images = set()             # names of all pictures that the screens use
        self.sounds = set()
        self.hue_shifts = hue_shifts    # material -> picture with its colours turned

    def image(self, ref):
        name = self.hue_shifts.get(ref.name, ref.name)
        self.images.add(name)
        return name

    def brush(self, v, picture="", draw=3, frame=(0.0, 0.0, 0.0, 0.0), tint=WHITE):
        """`picture`, `draw`, `frame` and `tint` are what the class of the widget has when the brush does not say."""
        v = v or {}
        size = v.get("ImageSize", (32.0, 32.0))
        ref = v.get("ResourceObject")
        tint_value = v.get("TintColor") or {}
        out = {"i": self.image(ref) if ref else picture, "z": list(size), "d": DRAW[plain(v["DrawAs"])] if "DrawAs" in v else draw,
               "c": colour(tint_value.get("SpecifiedColor"), tint)}
        out["m"] = margin(v.get("Margin"), frame)
        if not any(out["m"]) and out["d"] == 1:
            out["d"] = 3
        if out["d"] != 1 and out["d"] != 2:
            del out["m"]
        if plain(tint_value.get("ColorUseRule")) == "UseColor_Foreground":
            out["f"] = 1
        return out

    def sound(self, style):
        ref = ((style or {}).get("PressedSlateSound") or {}).get("ResourceObject")
        if not ref:
            return None
        self.sounds.add(ref.name)
        return ref.name

    def slot(self, package, ref):
        p, kind = package.properties(ref.number), ref.kind
        if kind == "CanvasPanelSlot":
            data = p.get("LayoutData", {})
            anchors = data.get("Anchors", {})
            out = {"o": margin(data.get("Offsets"), (0.0, 0.0, 100.0, 30.0)),
                   "a": list(anchors.get("Minimum", (0.0, 0.0))) + list(anchors.get("Maximum", (0.0, 0.0)))}
            if any(data.get("Alignment", ())):
                out["l"] = list(data["Alignment"])
            if p.get("bAutoSize"):
                out["s"] = 1
            if p.get("ZOrder"):
                out["q"] = p["ZOrder"]
            return out
        middle = kind in ("ButtonSlot", "ScaleBoxSlot")
        default = 2 if middle else 1 if kind == "OverlaySlot" else 0
        out = {"h": ALIGN[plain(p["HorizontalAlignment"])] if "HorizontalAlignment" in p else default,
               "v": ALIGN[plain(p["VerticalAlignment"])] if "VerticalAlignment" in p else default}
        pad = margin(p.get("Padding"), SLOT_PADDING if kind in ("ButtonSlot", "BorderSlot") else (0.0,) * 4)
        if any(pad):
            out["p"] = pad
        size = p.get("Size")
        if isinstance(size, dict) and plain(size.get("SizeRule")) == "Fill":
            out["f"] = size.get("Value", 1.0)
        if kind == "GridSlot":
            out["g"] = [p.get("Column", 0), p.get("Row", 0)]
        return out

    def node(self, package, i):
        kind, p = package.kind(i), package.properties(i)
        out = {"t": kind, "n": package.object_name(i)}
        if "Visibility" in p:
            out["v"] = VISIBILITY[plain(p["Visibility"])]
        move = p.get("RenderTransform")
        if move:
            out["r"] = list(move.get("Translation", (0.0, 0.0))) + [move.get("Angle", 0.0)] + list(move.get("Scale", (1.0, 1.0))) + list(move.get("Shear", (0.0, 0.0)))
        if "RenderTransformPivot" in p:
            out["o"] = list(p["RenderTransformPivot"])
        if kind == "Image":
            out["b"], out["c"] = self.brush(p.get("Brush")), colour(p.get("ColorAndOpacity"))
        elif kind == "Border":
            out["b"], out["c"] = self.brush(p.get("Background")), colour(p.get("BrushColor"))
            out["k"] = colour(p.get("ContentColorAndOpacity"))
            out["p"] = margin(p.get("Padding"), SLOT_PADDING)
        elif kind == "Button":
            style = p.get("WidgetStyle", {})
            out["b"] = self.brush(style.get("Normal"), "Button", 1, (0.25,) * 4)
            out["b2"] = self.brush(style.get("Pressed"), "Button_Pressed", 1, (0.25,) * 4)
            out["c"], out["k"] = colour(p.get("BackgroundColor")), colour(p.get("ColorAndOpacity"))
            out["p"] = margin(style.get("NormalPadding"), (2.0, 2.0, 2.0, 2.0))
            out["x"] = self.sound(style)
        elif kind == "TextBlock":
            font, tint = p.get("Font", {}), p.get("ColorAndOpacity", {})
            ref = font.get("FontObject")
            out["x"] = p.get("Text", "") if isinstance(p.get("Text", ""), str) else ""
            out["c"] = colour(tint.get("SpecifiedColor"))
            out["f"], out["z"] = FONTS.get(ref.name if ref else "", "plain"), font.get("Size", 24)
            out["j"] = JUSTIFY[plain(p.get("Justification", "Left"))]
            out["m"] = margin(p.get("Margin"))
            if p.get("AutoWrapText"):
                out["w"] = 1
            if p.get("WrapTextAt"):
                out["w2"] = p["WrapTextAt"]
            if p.get("MinDesiredWidth"):
                out["w3"] = p["MinDesiredWidth"]
        elif kind == "ScaleBox":
            out["d"] = {"Both": 0, "DownOnly": 1, "UpOnly": 2}[plain(p.get("StretchDirection", "Both"))]
        elif kind == "Spacer":
            out["z"] = list(p.get("Size", (1.0, 1.0)))
        elif kind == "ProgressBar":
            style = p.get("WidgetStyle", {})
            out["b"], out["b2"] = self.brush(style.get("BackgroundImage")), self.brush(style.get("FillImage"))
            out["c"] = colour(p.get("FillColorAndOpacity"))
        elif kind == "GridPanel":
            out["f"], out["g"] = p.get("ColumnFill", []), p.get("RowFill", [])
        elif kind.endswith("_C"):
            out["u"] = {k: p[k] for k in SETTINGS if k in p}
            for name in ("Name", "Description"):
                if isinstance(p.get(name), dict):
                    out["u"][name] = key(p[name]["Key"])
            for name in ("Texture", "DescriptionTexture"):
                if name in p:
                    out["u"][name] = self.image(p[name])
            out["p"] = margin(p.get("Padding"))
        children = []
        for ref in p.get("Slots", []):
            content = package.properties(ref.number).get("Content")
            if content:
                child = self.node(package, content.number)
                child["s"] = self.slot(package, ref)
                children.append(child)
        if children:
            out["y"] = children
        return out

    @staticmethod
    def channel(curve):
        """Keys of a curve: [interpolation, time, value, tangent before, tangent after]; without keys its only value."""
        if curve is None:
            return None
        keys = []
        for k in curve.get("Keys", []):
            keys.append([k[0], k[3], k[4], k[5], k[7]] if not isinstance(k, dict) else [1, k.get("Time", 0.0), k.get("Value", 0), 0, 0])
        if keys:
            return keys
        value = curve.get("DefaultValue", 3.5e38)
        return value if value < 3e38 else None

    def track(self, package, i):
        kind, p = package.kind(i), package.properties(i)
        for section in p.get("Sections") or p.get("AudioSections", []):
            q = package.properties(section.number)
            if kind == "MovieScene2DTransformTrack":
                names = ("Translation", "Translation[1]", "Rotation", "Scale", "Scale[1]", "Shear", "Shear[1]")
                yield {"k": "move", "c": [self.channel(q.get(n)) for n in names]}
            elif kind == "MovieSceneColorTrack":
                yield {"k": "colour", "c": [self.channel(q.get(n + "Curve")) for n in ("Red", "Green", "Blue", "Alpha")]}
            elif kind == "MovieSceneWidgetMaterialTrack":
                for scalar in q.get("ScalarParameterNamesAndCurves", []):
                    if scalar["ParameterName"] == "Opacity":
                        yield {"k": "opacity", "c": [self.channel(scalar["ParameterCurve"])]}
            elif kind == "MovieSceneMarginTrack":
                yield {"k": "offsets", "c": [self.channel(q.get(n + "Curve")) for n in ("Left", "Top", "Right", "Bottom")]}
            elif kind == "MovieSceneVectorTrack":
                yield {"k": "from" if p["PropertyPath"].endswith("Minimum") else "to", "c": [self.channel(q.get("Curves")), self.channel(q.get("Curves[1]"))]}
            elif kind == "MovieSceneByteTrack":
                yield {"k": "visibility", "c": [self.channel(q["ByteCurve"])]}
            elif kind == "MovieSceneEventTrack":
                data = q["EventData"]
                yield {"k": "event", "e": [[t, v["EventName"]] for t, v in zip(data.get("KeyTimes", []), data.get("KeyValues", []))]}
            elif kind == "MovieSceneAudioTrack" and q.get("Sound"):
                self.sounds.add(q["Sound"].name)
                yield {"k": "sound", "e": [[max(0.0, q.get("StartTime", 0.0)), q["Sound"].name]]}

    def animation(self, package, i):
        p = package.properties(i)
        scene = package.properties(p["MovieScene"].number)
        names = {}
        for b in p.get("AnimationBindings", []):
            names[b["AnimationGuid"]] = b["WidgetName"]
        tracks, end = [], 0.0
        for owner, refs in [(None, scene.get("MasterTracks", []))] + [(names.get(b["ObjectGuid"]), b.get("Tracks", [])) for b in scene.get("ObjectBindings", [])]:
            for ref in refs:
                for section in package.properties(ref.number).get("Sections", []):
                    end = max(end, package.properties(section.number).get("EndTime", 0.0))
                for track in self.track(package, ref.number):
                    if owner:
                        track["w"] = owner
                    tracks.append(track)
        bound = scene.get("PlaybackRange", {}).get("UpperBound", {})
        return {"l": bound.get("Value", end) if isinstance(bound, dict) else end, "t": tracks}

    def widget(self, package):
        """Layout and animations of one widget class."""
        out = {"a": {}}
        for i in range(1, len(package.exports) + 1):
            kind, path = package.kind(i), package.path(i)
            if path.count(".") != 1 or not path.split(".")[0].endswith("_C"):
                continue
            if kind == "WidgetTree":
                out["r"] = self.node(package, package.properties(i)["RootWidget"].number)
            elif kind == "WidgetAnimation":
                name = package.object_name(i)
                out["a"][name[:-5] if name.endswith("_INST") else name] = self.animation(package, i)
        for i in range(1, len(package.exports) + 1):
            if package.object_name(i).startswith("Default__"):
                pad = package.properties(i).get("Padding")
                if pad:
                    out["p"] = margin(pad)
        return short(out)
