"""Puts assets and artwork into a PS Vita package (VPK, a ZIP file).

The published VPK has neither, because they belong to the owners of the game.
"""
import io
import zipfile

ASSETS = "kip/"     # read by the port as app0:kip/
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


def pack(package, picture, assets):
    """The VPK with artwork and (relative path, bytes) of every asset."""
    new = dict(artwork(picture))
    new.update((ASSETS + path, data) for path, data in assets)
    out = io.BytesIO()
    with zipfile.ZipFile(io.BytesIO(package)) as old, zipfile.ZipFile(out, "w") as z:
        if "eboot.bin" not in old.namelist():
            raise ValueError("to nie jest pakiet VPK")
        for name in old.namelist():
            if name not in new and not name.endswith("/"):
                z.writestr(name, old.read(name), zipfile.ZIP_DEFLATED)
        for name, data in new.items():      # pictures and sounds are compressed already
            z.writestr(name, data, zipfile.ZIP_STORED)
    return out.getvalue()
