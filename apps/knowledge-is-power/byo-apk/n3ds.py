"""Files for the New Nintendo 3DS: smaller pictures, one file with all assets, and the artwork of the program.

Its screens are 240 pixels high, about a fifth of what the pictures of the original are made for, so nearly all of
them shrink. That saves the time and the memory that the console does not have.
"""
import io
import json
import struct

from PIL import Image

STEP = 4                # units of the original per texel of a sprite
KEEP = 64               # Sprites up to this size stay: some are soft shadows that the game stretches over the screen.
WIDTH = 512             # of an atlas
# The longest side that a picture keeps, by the beginning of its name; the console shows none of them larger.
LIMITS = {"glitter_": 256, "avatar_": 256, "plain_": 256, "door_": 256, "logo_": 400, "freeze_": 256, "crack_": 256, "splat_": 256, "bit_": 128,
          "explosion": 128, "mask_target": 96, "ar_": 256, "filter_snow": 256, "filter_": 1024, "ui_pyramid": 512, "ui_kip_scroll_1": 256, "ui_": 256}
GRAIN = 512             # the glitter keeps its scale, so a part of it is cut out

MAGIC = b"PLPK"
SMDH_SIZE = 0x36C0


def _resize(image, width, height):
    """Averages over the area; clear pixels do not colour their neighbours."""
    return image.convert("RGBa").resize((width, height), Image.BOX).convert("RGBA")


def _png(image):
    out = io.BytesIO()
    image.save(out, "PNG")
    return out.getvalue()


def picture(name, data):
    image = Image.open(io.BytesIO(data)).convert("RGBA")
    if name == "glitter":
        return _png(image.crop((0, 0, min(GRAIN, image.width), min(GRAIN, image.height))))
    limit = next((size for start, size in LIMITS.items() if name.startswith(start)), 256)
    most = max(image.size)
    if most <= limit:
        return data
    return _png(_resize(image, max(1, round(image.width * limit / most)), max(1, round(image.height * limit / most))))


def atlas(data, sprites):
    """The atlas with every sprite made smaller. Sizes in `sprites` stay those of the original; "t" says where the
    texels are: x, y, width, height and the borders. Borders shrink on their own, so that they still end on a texel."""
    image = Image.open(io.BytesIO(data)).convert("RGBA")
    parts = []
    for name, s in sprites.items():
        step = 1 if max(s["w"], s["h"]) <= KEEP else min(STEP, max(1, min(s["w"], s["h"]) // 4))

        def cells(start, size, first, last):
            edges = [0, first, size - last, size] if first + last <= size else [0, 0, size, size]
            return [(start + a, start + b, (b - a + step - 1) // step) for a, b in zip(edges, edges[1:])]

        xs, ys = cells(s["x"], s["w"], s["bl"], s["br"]), cells(s["y"], s["h"], s["bt"], s["bb"])
        small = Image.new("RGBA", (sum(c[2] for c in xs), sum(c[2] for c in ys)))
        y = 0
        for top, bottom, high in ys:
            x = 0
            for left, right, wide in xs:
                if wide and high:
                    small.paste(_resize(image.crop((left, top, right, bottom)), wide, high), (x, y))
                x += wide
            y += high
        parts.append((name, small, (xs[0][2], xs[2][2], ys[0][2], ys[2][2])))
    parts.sort(key=lambda p: (-p[1].height, p[0]))
    out, placed, x, y, row = {}, [], 0, 0, 0
    for name, small, borders in parts:
        if x + small.width > WIDTH:
            x, y, row = 0, y + row, 0
        out[name] = dict(sprites[name], t=[x, y, small.width, small.height, *borders])
        placed.append((small, (x, y)))
        x += small.width
        row = max(row, small.height)
    whole = Image.new("RGBA", (WIDTH, y + row))
    for small, at in placed:
        whole.paste(small, at)
    return _png(whole), {name: out[name] for name in sprites}


def shrink(entries):
    """The assets of convert() in the sizes for this console."""
    rects = {}
    for path, data, role in entries:
        if path == "atlas.json":
            rects = json.loads(data)
            left = len(rects)
            continue
        if role == "atlas":
            name = path[6:-4]
            data, rects[name] = atlas(data, rects[name])
            yield path, data, role
            left -= 1
            if not left:
                yield "atlas.json", json.dumps(rects, separators=(",", ":")).encode(), "atlas"
            continue
        yield path, picture(path[4:-4], data) if path.startswith("tex/") else data, role


def archive(files):
    """All assets in one file, since the card takes long to open each of many: PLPK, the number of files, then for
    each of them, in the order of their names, the offset, the size and the name with a zero byte; then the data."""
    files = sorted((path.encode(), data) for path, data in files)
    at = 8 + sum(9 + len(path) for path, _ in files)
    head, body = [MAGIC, struct.pack("<I", len(files))], []
    for path, data in files:
        head.append(struct.pack("<II", at, len(data)) + path + b"\0")
        body.append(data)
        at += len(data)
    return b"".join(head + body)


def _tiled(image, size):
    """Pixels in groups of 8x8 along a curve that goes through them in the shape of a Z, two bytes each."""
    small = image.resize((size, size), Image.LANCZOS).convert("RGB")
    px, out = small.load(), bytearray()
    for top in range(0, size, 8):
        for left in range(0, size, 8):
            for i in range(64):
                x = (i & 1) | (i >> 1 & 2) | (i >> 2 & 4)
                y = (i >> 1 & 1) | (i >> 2 & 2) | (i >> 3 & 4)
                r, g, b = px[left + x, top + y]
                out += struct.pack("<H", r >> 3 << 11 | g >> 2 << 5 | b >> 3)
    return bytes(out)


def with_artwork(program, icon, titles):
    """The program (3DSX) with the icon and the names of the app; `titles`: number of the system language -> name."""
    if program[:4] != b"3DSX" or len(program) < 0x2C or struct.unpack_from("<H", program, 4)[0] < 0x2C:
        raise ValueError("to nie jest plik 3DSX z opisem programu")
    at, size = struct.unpack_from("<II", program, 0x20)
    if size != SMDH_SIZE or program[at:at + 4] != b"SMDH" or at + size > len(program):
        raise ValueError("uszkodzony opis programu 3DSX")
    out = bytearray(program)
    for language, title in titles.items():
        for offset, room in ((0, 0x80), (0x80, 0x100)):
            place = at + 8 + 0x200 * language + offset
            out[place:place + room] = title.encode("utf-16-le")[:room - 2].ljust(room, b"\0")
    image = Image.open(io.BytesIO(icon)).convert("RGBA")
    flat = Image.new("RGB", image.size, (255, 255, 255))
    flat.paste(image, mask=image.getchannel("A"))
    pictures = _tiled(flat, 24) + _tiled(flat, 48)
    out[at + 0x2040:at + SMDH_SIZE] = pictures
    return bytes(out)
