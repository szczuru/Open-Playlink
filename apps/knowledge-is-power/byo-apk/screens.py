"""Turns the screens of the user's own APK into ui.json: trees of widgets that the port draws and fills with the state of the game."""
import json
import re

import layout
import timelines
import unity

SHARED = "sharedassets1.assets"
KINDS = {"UIWidget": 1, "UISprite": 2, "UITexture": 3, "UILabel": 4}
# Pictures that the tool writes under their own names anyway.
KNOWN = [(r"avatarWithOutline_(\w+)", r"avatar_\1"), (r"(door_\d+|door_glitter_\d+)", r"\1"), (r"avatarNoOutline_(\w+)", r"plain_\1"),
         (r"avatarGlitterOutline_(\w+)", r"glitter_\1"), (r"mainLogoNoGlitter_(\w+)", "logo_en")]
WHITE = (1.0, 1.0, 1.0, 1.0)


def read_material(r):
    m = {"name": r.string(), "shader": r.unpack("iq")[0]}
    r.string()
    r.unpack("I")
    r.unpack("2B")
    r.align()
    r.unpack("i")
    for _ in range(r.unpack("i")):
        r.string(), r.string()
    for _ in range(r.unpack("i")):
        r.string()
    m["textures"] = {}
    for _ in range(r.unpack("i")):
        name = r.string()
        m["textures"][name] = r.unpack("iq")[1]
        r.unpack("4f")
    m["floats"] = {r.string(): r.unpack("f") for _ in range(r.unpack("i"))}
    m["colours"] = {r.string(): r.unpack("4f") for _ in range(r.unpack("i"))}
    return m


def short(values, digits=2):
    out = [round(v, digits) for v in values]
    return [int(v) if v == int(v) else v for v in out]


class Exporter:
    def __init__(self, game, edition):
        self.game, self.edition, self.marks = game, edition, {}
        self.scene = layout.Scene(game)
        self.palette_of = {}        # node -> [number of a colour in the palette of the current room, keeps its own alpha]
        for cls, n, body in self.scene.behaviours.values():
            if cls == "SetColourView":
                r = unity.Reader(body)
                target, kind, _, _, keep = r.unpack("iq")[1], r.unpack("i"), r.unpack("B"), r.align(), r.unpack("B")
                if target in self.scene.behaviours:
                    self.palette_of[self.scene.behaviours[target][1]] = [kind, int(keep)]
        self.root = next(n for n in self.scene.transforms.values() if n.name == "NGUIRoot")
        self.root.pos, self.root.scale, self.root.parent = [0.0, 0.0], (1.0, 1.0), None
        self.scene.resolve(self.root)
        self.materials, self.numbers, self.textures, self.atlases = [], {}, {}, {}

    def atlas(self, ref):
        if ref not in self.atlases:
            f = self.game.file(ref[0])
            r = f.reader(ref[1])
            self.atlases[ref] = None
            r.unpack("iq"), r.unpack("B"), r.align(), r.unpack("iq"), r.string()
            m = read_material(f.reader(r.unpack("iq")[1]))
            if m["name"]:
                r = f.reader(m["textures"]["_MainTex"])
                self.atlases[ref] = r.string()
        return self.atlases[ref]

    def material(self, ref):
        """Number of the material, or None for a plain picture."""
        if not ref or ref[0] == "level1":
            return None
        if ref not in self.numbers:
            m = read_material(self.game.file(ref[0]).reader(ref[1]))
            f, c, s, out = m["floats"], m["colours"], m["shader"], None
            kinds = self.edition.shaders
            if s in kinds["sunburst"] | kinds["spiral"]:
                out = {"k": "rays", "n": round(f["_NumSegments"]), "a": short(c["_ColorA"], 3), "b": short(c["_ColorB"], 3)}
                if s in kinds["spiral"]:
                    out["curve"], out["twist"] = round(f["_Curve"], 3), round(f["_CentralTwist"], 3)
            elif s in kinds["circle"]:
                out = {"k": "circle", "in": f["_InnerRadius"], "out": f["_OuterRadius"], "stretch": round(f["_Stretch"], 3),
                       "o": short(c["_Centre"][:2], 3), "a": short(c["_ColorA"], 3), "b": short(c["_ColorB"], 3), "c": short(c["_ColorC"], 3)}
            elif s in kinds["glitter"]:
                out = {"k": "glitter"}
            if out:
                self.materials.append(out)
            self.numbers[ref] = len(self.materials) - 1 if out else None
        return self.numbers[ref]

    def texture(self, ref):
        if not ref or ref[0] == "level1":
            return None
        r = self.game.file(ref[0]).reader(ref[1])
        name = r.string()
        if name in ("sunburstBand", "Default-Checker", "WhiteSquare") or name.startswith(("placeholder", "PrototypeBG")):
            return None
        for pattern, file in KNOWN:
            if re.fullmatch(pattern, name):
                return re.sub(pattern, file, name).lower()
        file = "ui_" + name.lower()
        self.textures[file] = ref
        return file

    def node(self, n):
        children = [c for c in (self.node(c) for c in n.children if not self.edition.drop.search(c.name)) if c]
        if not children and not n.kind:
            return None
        o = {"n": n.name}
        if n in self.marks:
            o["I"] = self.marks[n]      # moved by a timeline
        if n in self.palette_of:
            o["q"] = self.palette_of[n]
        if not n.active and not n.name.lower().startswith("mobile"):     # the app switches the phone variant on
            o["a"] = 0
        if any(n.pos):
            o["p"] = short(n.pos)
        if abs(n.rot) > 0.01:
            o["r"] = round(n.rot, 2)
        if n.scale != (1.0, 1.0):
            o["s"] = short(n.scale, 3)
        if n.panel is not None:
            o["P"], o["A"] = n.panel, round(n.panel_alpha, 3)
            if n.data.get("clipping"):
                o["C"] = short(n.clip)
        d = n.data
        kind = KINDS.get(n.kind, 0)
        if kind == 2 and not (d["atlas"] and d["sprite"]):
            kind = 1
        if kind:
            o["k"], o["z"], o["d"] = kind, short((n.w, n.h)), n.depth
            if n.pivot != 4:
                o["v"] = n.pivot
            if tuple(n.colour) != WHITE:
                o["c"] = short(n.colour, 3)
        if kind in (2, 3):
            if d["type"]:
                o["m"] = d["type"]
            if d["flip"]:
                o["x"] = d["flip"]
            if d["type"] == 3:
                o["f"] = [d["dir"], round(d["fill"], 3), d["invert"]]
            if d["type"] in (5, 6):
                o["R"] = d["radius"]
            if d["type"] in (7, 9):
                o["i"], o["o"] = short((d["inner"], d["outer"]), 3), short((d["cx"], d["cy"]), 3)
        if kind == 2:
            o["g"] = "%s:%s" % (self.atlas(d["atlas"]), d["sprite"])
            mode, _, _, dodge, adds = d["tangent"]
            if mode == 2 and "Versatile" in o["g"] and (dodge or adds):      # how the colour is applied: added, or as a colour dodge
                o["T"] = 2 if dodge else 1
        elif kind == 3:
            t, m = self.texture(d["texture"]), self.material(d["material"])
            if t:
                o["t"] = t
            if m is not None:
                o["M"] = m
            if tuple(d["uv"]) != (0.0, 0.0, 1.0, 1.0):
                o["u"] = short(d["uv"], 4)
        elif kind == 4:
            o["S"], o["J"], o["O"] = d["size"], d["align"], d["overflow"]
            if d.get("id"):
                o["L"] = d["id"]
            else:
                o["l"] = d["text"]
            if d["lines"]:
                o["N"] = d["lines"]
            if d["effect"]:
                o["E"] = [d["effect"]] + short(d["effect_colour"], 3) + short(d["effect_distance"])
            if d["spacing"][1]:
                o["Y"] = d["spacing"][1]
        if children:
            o["ch"] = children
        return o

    def export(self):
        out = {"format": 1, "screens": {}}
        if self.edition.timelines:
            out["timelines"] = {}
        for name, (where, begins, *part) in self.edition.screens.items():
            parent = next(c for c in self.root.children if c.name == where)
            n = next((c for c in parent.children if c.name.startswith(begins)), None)
            if n is None:
                raise KeyError("brak ekranu " + begins)
            for step in part:       # a visual inside the screen
                n = n.find(step)
                if n is None:
                    raise KeyError("brak elementu " + step)
            n.active = True
            if self.edition.timelines:
                out["timelines"][name] = timelines.collect(self.scene, n, self.marks)
            out["screens"][name] = self.node(n)
        out["materials"] = self.materials
        for cls, n, body in self.scene.behaviours.values():
            if cls == "PartyGameColourProvider":        # colours of every room and activity
                r = unity.Reader(body)
                out["palette"] = [[r.unpack("i")] + short(r.unpack("28f"), 4) for _ in range(r.unpack("i"))]
        return json.dumps(out, separators=(",", ":"), ensure_ascii=False).encode("utf-8")
