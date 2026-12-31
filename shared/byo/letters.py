"""Fonts of TextMeshPro out of a bundle of a Unity 2018 game: distance fields as .sdf files and how each style looks in each language."""
import io
import struct

import ugui


def fonts(b, wanted, count, small):
    """{file: bytes} and {language: [style, ...]}; `wanted` are (language, number of the style, font, material)."""
    import numpy as np
    from PIL import Image
    assets, materials = {}, {}
    for n in b.of_class(ugui.BEHAVIOUR):
        v = b.read(n)
        if "m_FaceInfo" in v or "m_fontInfo" in v:
            assets[v["m_Name"]] = v
    for n in b.of_class(21):
        v = b.read(n)
        p = v["m_SavedProperties"]
        materials.setdefault(v["m_Name"], ({x["first"]: x["second"] for x in p["m_Floats"]}, {x["first"]: x["second"] for x in p["m_Colors"]}, v["m_ShaderKeywords"]))
    files, languages, numbers = {}, {}, {}

    def number(name):
        if name in numbers:
            return numbers[name]
        v = assets[name]
        i = v["m_fontInfo"]
        t = b.read(v["atlas"]["m_PathID"])
        w, h, data = t["m_Width"], t["m_Height"], t["image data"]
        if not data:
            s = t["m_StreamData"]
            data = b.streams[s["path"].split("/")[-1]][s["offset"]:s["offset"] + s["size"]]
        a = np.frombuffer(data, np.uint8, w * h).reshape(h, w)[::-1]
        padding, size = i["Padding"], 1
        if padding >= 20 and small:                         # very large letters
            size = 2
            a = np.asarray(Image.fromarray(np.ascontiguousarray(a)).resize((w // 2, h // 2), Image.BOX))
        out = io.BytesIO()
        Image.fromarray(np.ascontiguousarray(a)).save(out, "PNG", compress_level=6)
        glyphs = v["m_glyphInfoList"]
        k = i["Scale"] / i["PointSize"]                     # to parts of the size of the text
        head = struct.pack("<4s2i5f", b"SDF1", len(glyphs), len(out.getvalue()), size * i["PointSize"] / i["Scale"], (padding + 1) / size,
                           i["Ascender"] * k, -i["Descender"] * k, i["LineHeight"] * k)
        rows = [struct.pack("<I7f", c["id"], c["x"] / size, c["y"] / size, c["width"] / size, c["height"] / size, c["xOffset"] * k, c["yOffset"] * k, c["xAdvance"] * k)
                for c in sorted(glyphs, key=lambda c: c["id"])]
        numbers[name] = len(numbers)
        files["font/%d.sdf" % numbers[name]] = head + b"".join(rows) + out.getvalue()
        return numbers[name]

    for code, style, font, material in wanted:
        reals, colours, words = materials[material]
        shade = colours["_UnderlayColor"]
        ratio, spread = reals["_ScaleRatioC"], reals["_GradientScale"]
        i = assets[font]["m_fontInfo"]
        per = ratio * spread * i["Scale"] / i["PointSize"]
        face = colours["_FaceColor"]
        v = [number(font), ugui.shorter(reals["_FaceDilate"] * reals["_ScaleRatioA"] / 2), ugui.colour([face[k] for k in "rgba"])]
        if "UNDERLAY_ON" in words:
            v += [ugui.colour([shade[k] for k in "rgba"])] + ugui.shorter((
                reals["_UnderlayOffsetX"] * per, -reals["_UnderlayOffsetY"] * per, reals["_UnderlayDilate"] * ratio / 2, reals["_UnderlaySoftness"] * ratio))
        languages.setdefault(code, [None] * count)[style] = v
    return files, languages
