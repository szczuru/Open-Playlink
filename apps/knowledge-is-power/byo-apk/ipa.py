"""Puts assets and an icon into an iOS app package (IPA, a ZIP file).

The published IPA has neither, because they belong to the owners of the game.
It is not signed: the program that installs it signs it, with these files in it.
"""
import io
import zipfile

ICONS = {       # names listed in Info.plist -> pixels
    "AppIcon60x60@2x.png": 120, "AppIcon60x60@3x.png": 180,
    "AppIcon76x76@2x~ipad.png": 152, "AppIcon83.5x83.5@2x~ipad.png": 167,
}


def icons(picture):
    """(name, bytes) of the icons, made from the launcher icon (PNG bytes). iOS wants them opaque."""
    from PIL import Image
    icon = Image.open(io.BytesIO(picture)).convert("RGBA")
    for name, size in ICONS.items():
        small = icon.resize((size, size), Image.LANCZOS)
        flat = Image.new("RGB", small.size, (255, 255, 255))
        flat.paste(small, mask=small.getchannel("A"))
        out = io.BytesIO()
        flat.save(out, "PNG")
        yield name, out.getvalue()


def pack(package, picture, assets, folder):
    """The IPA with the icons and (relative path, bytes) of every asset."""
    out = io.BytesIO()
    with zipfile.ZipFile(io.BytesIO(package)) as old, zipfile.ZipFile(out, "w") as z:
        apps = {n.split("/")[1] for n in old.namelist() if n.startswith("Payload/") and n.split("/")[1].endswith(".app")}
        if len(apps) != 1:
            raise ValueError("to nie jest pakiet IPA")
        root = "Payload/%s/" % apps.pop()
        new = {root + name: data for name, data in icons(picture)}
        new.update((root + folder + "/" + path, data) for path, data in assets)       # read by the port from its bundle
        for item in old.infolist():
            if item.filename not in new:
                z.writestr(item, old.read(item), zipfile.ZIP_DEFLATED)      # keeps the mark of an executable file
        for name, data in new.items():      # pictures and sounds are compressed already
            item = zipfile.ZipInfo(name, (2020, 1, 1, 0, 0, 0))
            item.create_system = 3          # Unix
            item.external_attr = 0o100644 << 16
            z.writestr(item, data, zipfile.ZIP_STORED)
    return out.getvalue()
