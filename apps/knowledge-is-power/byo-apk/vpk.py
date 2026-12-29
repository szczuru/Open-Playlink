"""Puts assets and artwork into a PS Vita package (VPK, a ZIP file).

The published VPK has neither, because they belong to the owners of the game.
"""
import io
import struct
import zipfile

ASSETS = "kip/"     # read by the port as app0:kip/
# The name of the app where it was translated, by the number of the system language. The rest use the English one.
TITLES = {3: "Saber es Poder", 4: "Wissen ist Macht", 5: "Sapere è Potere", 7: "Saber é Poder", 8: "Знание - сила",
          16: "Wiedza to Potęga", 17: "Conhecimento é Poder"}
TEMPLATE = b"""<?xml version="1.0" encoding="utf-8"?>
<livearea style="a1" format-ver="01.00" content-rev="1">
  <livearea-background><image>bg0.png</image></livearea-background>
  <gate><startup-image>startup.png</startup-image></gate>
</livearea>
"""


def _png(image):
    """The Vita installs only pictures with a palette of at most 256 colours."""
    out = io.BytesIO()
    image.convert("RGB").quantize(256).save(out, "PNG")
    return out.getvalue()


def artwork(picture):
    """(path, bytes) of the bubble and the LiveArea, made from the launcher icon (PNG bytes)."""
    from PIL import Image
    icon = Image.open(io.BytesIO(picture)).convert("RGBA")

    def scene(width, height, side, colour):
        image = Image.new("RGB", (width, height), colour)
        small = icon.resize((side, side), Image.LANCZOS)
        image.paste(small, ((width - side) // 2, (height - side) // 2), small)
        return _png(image)

    dark = (29, 42, 68)
    yield "sce_sys/icon0.png", scene(128, 128, 128, (255, 255, 255))
    yield "sce_sys/livearea/contents/bg0.png", _png(Image.new("RGB", (840, 500), dark))
    yield "sce_sys/livearea/contents/startup.png", scene(280, 158, 158, dark)
    yield "sce_sys/livearea/contents/template.xml", TEMPLATE


def with_titles(sfo):
    """param.sfo with the names of the app in other languages."""
    magic, version, keys, values, count = struct.unpack_from("<4s4I", sfo)
    if magic != b"\0PSF":
        raise ValueError("uszkodzony plik param.sfo")
    entries = {}
    for i in range(count):
        key, kind, length, room, at = struct.unpack_from("<2H3I", sfo, 20 + 16 * i)
        name = sfo[keys + key:sfo.index(b"\0", keys + key)].decode()
        entries[name] = (kind, length, sfo[values + at:values + at + room])
    for language, title in TITLES.items():
        text = title.encode("utf-8") + b"\0"
        for name, room in (("TITLE_%02d" % language, 128), ("STITLE_%02d" % language, 52)):
            entries[name] = (0x0204, len(text), text.ljust(room, b"\0"))
    index, names, data = b"", b"", b""
    for name, (kind, length, value) in sorted(entries.items()):     # the system expects this order
        index += struct.pack("<2H3I", len(names), kind, length, len(value), len(data))
        names += name.encode() + b"\0"
        data += value.ljust((len(value) + 3) & ~3, b"\0")
    names = names.ljust((len(names) + 3) & ~3, b"\0")
    keys = 20 + len(index)
    return struct.pack("<4s4I", magic, version, keys, keys + len(names), len(entries)) + index + names + data


def pack(package, picture, assets):
    """The VPK with artwork and (relative path, bytes) of every asset."""
    new = dict(artwork(picture))
    new.update((ASSETS + path, data) for path, data in assets)
    out = io.BytesIO()
    with zipfile.ZipFile(io.BytesIO(package)) as old, zipfile.ZipFile(out, "w") as z:
        if "eboot.bin" not in old.namelist():
            raise ValueError("to nie jest pakiet VPK")
        if "sce_sys/param.sfo" in old.namelist():
            new["sce_sys/param.sfo"] = with_titles(old.read("sce_sys/param.sfo"))
        for name in old.namelist():
            if name not in new and not name.endswith("/"):
                z.writestr(name, old.read(name), zipfile.ZIP_DEFLATED)
        for name, data in new.items():      # pictures and sounds are compressed already
            z.writestr(name, data, zipfile.ZIP_STORED)
    return out.getvalue()
