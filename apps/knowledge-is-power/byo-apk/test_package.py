#!/usr/bin/env python3
"""Test pakowania na Switcha, Vitę i iOS, bez APK: python test_package.py [plik.nro]"""
import io
import struct
import sys
import zipfile

from PIL import Image

import ipa
import nro
import vpk


def parts(data):
    end = struct.unpack_from("<I", data, 0x18)[0]
    magic, _, *v = nro.HEADER.unpack_from(data, end)
    assert magic == b"ASET"
    return data[:end], [data[end + v[i]:end + v[i] + v[i + 1]] for i in (0, 2, 4)]


def png_zip():
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w") as z:
        z.writestr("a.txt", b"a")
    return out.getvalue()


def main():
    program = b"\0" * 16 + b"NRO0" + struct.pack("<II", 0, 0x40) + b"\7" * 0x24
    old = program + nro.HEADER.pack(b"ASET", 0, 56, 3, 59, 4, 63, 2) + b"OLD" + b"NACP" + b"FS"
    samples = [old, program]
    if len(sys.argv) > 1:
        samples.append(open(sys.argv[1], "rb").read())
    png = io.BytesIO()
    Image.new("RGBA", (192, 192), (200, 30, 90, 128)).save(png, "PNG")
    icon = nro.jpeg(png.getvalue())
    picture = Image.open(io.BytesIO(icon))
    assert (picture.size, picture.format, picture.mode) == ((256, 256), "JPEG", "RGB")
    for data in samples:
        new = nro.with_icon(data, icon)
        code, (got, nacp, romfs) = parts(new)
        assert got == icon and data.startswith(code)
        if data is not program:
            _, (_, nacp0, romfs0) = parts(data)
            assert (nacp, romfs) == (nacp0, romfs0)
        assert nro.with_icon(new, icon) == new
    print("ikona w NRO: OK (%d plików)" % len(samples))

    base = io.BytesIO()
    with zipfile.ZipFile(base, "w") as z:
        z.writestr("eboot.bin", b"program")
        z.writestr("sce_sys/param.sfo", b"sfo")
    made = zipfile.ZipFile(io.BytesIO(vpk.pack(base.getvalue(), png.getvalue(), [("tex/a.png", b"a"), ("manifest.json", b"{}")])))
    assert made.testzip() is None and len(set(made.namelist())) == len(made.namelist()) == 8
    assert made.read("eboot.bin") == b"program" and made.read("sce_sys/param.sfo") == b"sfo" and made.read("kip/tex/a.png") == b"a"
    for name, size in (("icon0.png", (128, 128)), ("livearea/contents/bg0.png", (840, 500)), ("livearea/contents/startup.png", (280, 158))):
        picture = Image.open(io.BytesIO(made.read("sce_sys/" + name)))
        assert (picture.size, picture.mode) == (size, "P"), name
    print("pakiet VPK: OK")

    base, app = io.BytesIO(), "Payload/KnowledgeIsPower.app/"
    with zipfile.ZipFile(base, "w") as z:
        program = zipfile.ZipInfo(app + "KnowledgeIsPower")
        program.create_system, program.external_attr = 3, 0o100755 << 16
        z.writestr(program, b"program")
        z.writestr(app + "Info.plist", b"plist")
    made = zipfile.ZipFile(io.BytesIO(ipa.pack(base.getvalue(), png.getvalue(), [("tex/a.png", b"a")])))
    assert made.testzip() is None and len(set(made.namelist())) == len(made.namelist()) == 7
    assert made.getinfo(app + "KnowledgeIsPower").external_attr >> 16 == 0o100755
    assert made.read(app + "KnowledgeIsPower") == b"program" and made.read(app + "kip/tex/a.png") == b"a"
    for name, size in ipa.ICONS.items():
        picture = Image.open(io.BytesIO(made.read(app + name)))
        assert (picture.size, picture.mode) == ((size, size), "RGB"), name
    try:
        ipa.pack(png_zip(), png.getvalue(), [])
        raise AssertionError("przyjęto plik bez aplikacji")
    except ValueError:
        pass
    print("pakiet IPA: OK")


if __name__ == "__main__":
    main()
