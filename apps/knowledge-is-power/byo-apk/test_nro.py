#!/usr/bin/env python3
"""Test wstawiania ikony, bez APK: python test_nro.py [plik.nro]"""
import io
import struct
import sys

from PIL import Image

import nro


def parts(data):
    end = struct.unpack_from("<I", data, 0x18)[0]
    magic, _, *v = nro.HEADER.unpack_from(data, end)
    assert magic == b"ASET"
    return data[:end], [data[end + v[i]:end + v[i] + v[i + 1]] for i in (0, 2, 4)]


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


if __name__ == "__main__":
    main()
