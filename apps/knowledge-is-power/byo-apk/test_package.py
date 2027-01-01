#!/usr/bin/env python3
"""Test pakowania na Switcha, Vitę, iOS, Steam Decka i New 3DS, bez APK: python test_package.py [plik.nro]"""
import io
import struct
import sys
import zipfile

from PIL import Image

import deck
import editions
import ipa
import n3ds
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

    # A param.sfo with one number and one text, as vita-mksfoex writes it.
    sfo = struct.pack("<4s4I2H3I2H3I", b"\0PSF", 0x101, 52, 72, 2, 0, 0x0404, 4, 4, 0, 11, 0x0204, 5, 8, 4) + b"ATTRIBUTE2\0TITLE\0\0\0\0" + struct.pack("<I8s", 12, b"Name")
    base = io.BytesIO()
    with zipfile.ZipFile(base, "w") as z:
        z.writestr("eboot.bin", b"program")
        z.writestr("sce_sys/param.sfo", sfo)
    made = zipfile.ZipFile(io.BytesIO(vpk.pack(base.getvalue(), png.getvalue(), [("tex/a.png", b"a"), ("manifest.json", b"{}")], "kip", editions.KIP.titles)))
    assert made.testzip() is None and len(set(made.namelist())) == len(made.namelist()) == 8
    assert made.read("eboot.bin") == b"program" and made.read("kip/tex/a.png") == b"a"
    titles = made.read("sce_sys/param.sfo")
    _, _, keys, values, count = struct.unpack_from("<4s4I", titles)
    found, order = {}, []
    for i in range(count):
        key, kind, length, room, at = struct.unpack_from("<2H3I", titles, 20 + 16 * i)
        order.append(titles[keys + key:titles.index(b"\0", keys + key)].decode())
        found[order[-1]] = titles[values + at:values + at + length]
        assert length <= room and values + at + room <= len(titles) and at % 4 == 0
    assert order == sorted(order) and count == 2 + 2 * len(editions.KIP.titles)
    assert found["ATTRIBUTE2"] == struct.pack("<I", 12) and found["TITLE"] == b"Name\0" and found["TITLE_16"] == "Wiedza to Potęga\0".encode()
    for name, size in (("icon0.png", (128, 128)), ("livearea/contents/bg0.png", (840, 500)), ("livearea/contents/startup.png", (280, 158))):
        picture = Image.open(io.BytesIO(made.read("sce_sys/" + name)))
        assert (picture.size, picture.mode) == (size, "P"), name
    for edition in (editions.KIP, editions.DECADES):      # the package has room for so many bytes
        assert all(len(t.encode()) < 52 for t in edition.titles.values())
    print("pakiet VPK: OK")

    base, app = io.BytesIO(), "Payload/KnowledgeIsPower.app/"
    with zipfile.ZipFile(base, "w") as z:
        program = zipfile.ZipInfo(app + "KnowledgeIsPower")
        program.create_system, program.external_attr = 3, 0o100755 << 16
        z.writestr(program, b"program")
        z.writestr(app + "Info.plist", b"plist")
    made = zipfile.ZipFile(io.BytesIO(ipa.pack(base.getvalue(), png.getvalue(), [("tex/a.png", b"a")], "kip")))
    assert made.testzip() is None and len(set(made.namelist())) == len(made.namelist()) == 7
    assert made.getinfo(app + "KnowledgeIsPower").external_attr >> 16 == 0o100755
    assert made.read(app + "KnowledgeIsPower") == b"program" and made.read(app + "kip/tex/a.png") == b"a"
    for name, size in ipa.ICONS.items():
        picture = Image.open(io.BytesIO(made.read(app + name)))
        assert (picture.size, picture.mode) == ((size, size), "RGB"), name
    try:
        ipa.pack(png_zip(), png.getvalue(), [], "kip")
        raise AssertionError("przyjęto plik bez aplikacji")
    except ValueError:
        pass
    print("pakiet IPA: OK")

    made = zipfile.ZipFile(io.BytesIO(deck.pack(b"\x7fELF program", png.getvalue(), [("tex/a.png", b"a")], "Some Game", "kip")))
    assert made.testzip() is None and sorted(made.namelist()) == ["Some Game/" + n for n in ("README.txt", "Some Game", "data/tex/a.png", "icon.png")]
    assert made.getinfo("Some Game/Some Game").external_attr >> 16 == 0o100755 and made.getinfo("Some Game/icon.png").external_attr >> 16 == 0o100644
    assert "Open-Playlink/kip/" in made.read("Some Game/README.txt").decode()
    try:
        deck.pack(png_zip(), png.getvalue(), [], "Some Game", "kip")
        raise AssertionError("przyjęto plik, który nie jest programem")
    except ValueError:
        pass
    print("paczka na Steam Decka: OK")

    smdh = b"SMDH" + b"\0" * (n3ds.SMDH_SIZE - 4)
    program = struct.pack("<4s2H4I", b"3DSX", 0x2C, 8, 0, 0, 0, 0).ljust(0x20, b"\0") + struct.pack("<3I", 0x30, n3ds.SMDH_SIZE, 0) + b"CODE" + smdh + b"END"
    made = n3ds.with_artwork(program, png.getvalue(), editions.KIP.titles_3ds)
    assert len(made) == len(program) and made[:0x30] == program[:0x30] and made[-3:] == b"END"
    assert made[0x30 + 8 + 0x200 * 3:].startswith("Wissen ist Macht\0".encode("utf-16-le")) and made[0x30 + 8:0x30 + 0x208] == b"\0" * 0x200
    assert any(made[0x30 + 0x2040:0x30 + 0x24C0]) and any(made[0x30 + 0x24C0:0x30 + 0x36C0])
    try:
        n3ds.with_artwork(png_zip(), png.getvalue(), {})
        raise AssertionError("przyjęto plik, który nie jest programem")
    except ValueError:
        pass
    files = [("tex/b.png", b"bb"), ("a.txt", b"a"), ("tex/ą.png", b"")]
    pak, at, names = n3ds.archive(files), 8, []
    assert pak[:4] == b"PLPK" and struct.unpack_from("<I", pak, 4)[0] == 3
    for _ in files:
        start, size = struct.unpack_from("<2I", pak, at)
        end = pak.index(b"\0", at + 8)
        names.append(pak[at + 8:end])
        assert pak[start:start + size] == dict(files)[names[-1].decode()]
        at = end + 1
    assert names == sorted(names)
    sheet = Image.new("RGBA", (200, 120), (10, 200, 30, 255))
    whole = {"x": 0, "y": 0, "w": 160, "h": 100, "bl": 22, "br": 22, "bt": 10, "bb": 10, "pl": 0, "pr": 0, "pt": 0, "pb": 0}
    out = io.BytesIO()
    sheet.save(out, "PNG")
    small, rects = n3ds.atlas(out.getvalue(), {"big": whole, "dot": dict(whole, x=170, w=20, h=20, bl=0, br=0, bt=0, bb=0)})
    x, y, w, h, left, right, top, bottom = rects["big"]["t"]
    assert (w, h) == (left + right + 29, top + bottom + 20) and left == right == 6 and rects["big"]["w"] == 160
    assert rects["dot"]["t"][2:4] == [20, 20]           # small ones stay as they are
    assert Image.open(io.BytesIO(small)).crop((x, y, x + w, y + h)).getcolors() == [(w * h, (10, 200, 30, 255))]
    print("paczka na New 3DS: OK")


if __name__ == "__main__":
    main()
