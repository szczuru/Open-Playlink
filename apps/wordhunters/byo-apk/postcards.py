"""Names of cities as Unity drew them on the postcards of Wordhunters: letters that are bent, slanted, made thick and outlined. The program gets them
as ready pictures.
"""
import io

import numpy as np


def curve(keys, t):
    """An AnimationCurve: time, value, slopes in and out."""
    t = np.asarray(t, float)
    out = np.where(t <= keys[0][0], keys[0][1], keys[-1][1]).astype(float)
    for a, b in zip(keys, keys[1:]):
        d = b[0] - a[0]
        if d <= 0:
            continue
        s = np.clip((t - a[0]) / d, 0, 1)
        v = (2 * s ** 3 - 3 * s ** 2 + 1) * a[1] + (s ** 3 - 2 * s ** 2 + s) * d * a[3] + (3 * s ** 2 - 2 * s ** 3) * b[1] + (s ** 3 - s ** 2) * d * b[2]
        out = np.where((t >= a[0]) & (t <= b[0]), v, out)
    return out


def lines(font, text, width):
    """Broken at spaces where it is wider."""
    rows = []
    for word in text.split():
        if rows and font.getlength(rows[-1] + " " + word) <= width:
            rows[-1] += " " + word
        else:
            rows.append(word)
    return rows


def fitted(data, text, size, w, h, low, high):
    """(font, lines, height of a line): the largest letters that fit"""
    from PIL import ImageFont
    for s in range(int(high), int(low) - 1, -2):
        font = ImageFont.truetype(io.BytesIO(data), s)
        up, down = font.getmetrics()
        rows = lines(font, text, w)
        if len(rows) * (up + down) <= h and max(font.getlength(r) for r in rows) <= w:
            return font, rows, up + down
    return font, rows, up + down


def shifted(a, x, y):
    """Moved right and down by parts of a pixel."""
    out = a
    for axis, by in ((1, x), (0, y)):
        n = int(np.floor(by))
        part = by - n
        out = (1 - part) * np.roll(out, n, axis) + part * np.roll(out, n + 1, axis)
    return out


def moved(points, box, extras):
    """Where CurveEffect and SkewEffect put the corners of the letters; `box`: around all of them"""
    x0, y0, x1, y1 = box
    out = []
    for x, y in points:
        for kind, e in extras:
            u, v = (x - x0) / max(x1 - x0, 1), (y1 - y) / max(y1 - y0, 1)
            if kind == "CurveEffect":
                y -= float(curve(e["m_Curve"], u)) * e["m_Strength"]
            elif kind == "SkewEffect":
                a, b, c, d = (e["m_%sOffset" % corner] for corner in ("LowerLeft", "LowerRight", "UpperLeft", "UpperRight"))
                dx, dy = ((a[i] * (1 - u) + b[i] * u) * (1 - v) + (c[i] * (1 - u) + d[i] * u) * v for i in (0, 1))
                x, y = x + dx, y - dy
        out.append((x, y))
    return out


def laid(size, letter, corners):
    """The picture of a letter drawn into a larger one with its corners (from the upper left one, clockwise) at `corners`."""
    from PIL import Image
    w, h = letter.size
    rows, right = [], []
    for (x, y), (u, v) in zip(corners, ((0, 0), (w, 0), (w, h), (0, h))):
        rows += [[x, y, 1, 0, 0, 0, -u * x, -u * y], [0, 0, 0, x, y, 1, -v * x, -v * y]]
        right += [u, v]
    way = np.linalg.solve(np.array(rows, float), np.array(right, float))
    return np.asarray(letter.transform(size, Image.PERSPECTIVE, tuple(way), Image.BICUBIC), np.float32) / 255


def draw(font_data, text, node, extras):
    """(picture, middle of it from the middle of the text's rectangle, y up); `node`: of screens.py, `extras`: the scripts in their order"""
    from PIL import Image, ImageDraw, ImageFilter
    w, h = node["s"]
    t = node["text"]
    if "fit" in t:
        font, rows, step = fitted(font_data, text, t["z"], w, h, *t["fit"])
    else:
        font, rows, step = fitted(font_data, text, t["z"], w, 9999, t["z"], t["z"])
    step *= t.get("gap", 1)
    m = 160                                     # room around for what sticks out
    W, H = int(w + 2 * m), int(h + 2 * m)
    across, down = t["l"] % 3, t["l"] // 3
    y = m + (h - step * len(rows)) * down / 2
    letters = []
    for r in rows:
        x = m + (w - font.getlength(r)) * across / 2
        for i, c in enumerate(r):
            left, top, right, bottom = font.getbbox(c)
            if right > left and bottom > top:
                image = Image.new("L", (right - left + 4, bottom - top + 4))
                ImageDraw.Draw(image).text((2 - left, 2 - top), c, font=font, fill=255)
                at = x + font.getlength(r[:i + 1]) - font.getlength(c)
                letters.append((image, at + left - 2, y + top - 2))
        y += step
    box = [f(v) for f, v in zip((min, min, max, max), zip(*((x, y, x + i.width, y + i.height) for i, x, y in letters)))]
    face = np.zeros((H, W), np.float32)
    for image, x, y in letters:
        corners = moved(((x, y), (x + image.width, y), (x + image.width, y + image.height), (x, y + image.height)), box, extras)
        face = np.maximum(face, laid((W, H), image, corners))
    everything, layers = face, [(face, colour(t["c"]))]          # the first one lies on top
    for kind, e in extras:
        if kind == "DepthEffect":
            dx, dy = e["m_EffectDirectionAndDepth"]
            n = max(2, int(max(abs(dx), abs(dy))))
            thick = np.zeros_like(face)
            for i in range(1, n + 1):
                thick = np.maximum(thick, shifted(face, dx * i / n, -dy * i / n))
            layers.append((thick, e["m_EffectColor"]))
            everything = np.maximum(everything, thick)
        elif kind == "BetterOutline":
            dx, dy = e["m_EffectDistance"]
            wide = everything
            for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1)):
                wide = np.maximum(wide, shifted(everything, a * dx, -b * dy))
            layers.append((wide, e["m_EffectColor"]))
            everything = wide
        elif kind == "SoftShadow":
            dx, dy = e["m_EffectDistance"]
            soft = Image.fromarray((np.clip(shifted(everything, dx, -dy), 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(e["m_BlurSpread"]))
            layers.append((np.asarray(soft, np.float32) / 255, e["m_EffectColor"]))
    rgb, alpha = np.zeros((H, W, 3), np.float32), np.zeros((H, W), np.float32)
    for mask, c in reversed(layers):
        a = np.clip(mask, 0, 1) * c[3]
        alpha2 = a + alpha * (1 - a)
        rgb = np.where(alpha2[..., None] > 0, (np.array(c[:3]) * a[..., None] + rgb * (alpha * (1 - a))[..., None]) / np.maximum(alpha2, 1e-6)[..., None], 0)
        alpha = alpha2
    out = Image.fromarray((np.dstack([rgb, alpha]) * 255 + 0.5).astype(np.uint8), "RGBA")
    ys, xs = np.nonzero(alpha > 0.01)
    if not len(xs):
        return Image.new("RGBA", (2, 2)), (0, 0)
    l, r, u, b = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
    return out.crop((l, u, r, b)), ((l + r) / 2 - W / 2, H / 2 - (u + b) / 2)


def colour(text):
    v = [int(text[i:i + 2], 16) / 255 for i in range(0, len(text), 2)]
    return v if len(v) == 4 else v + [1.0]
