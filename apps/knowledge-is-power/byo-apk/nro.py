"""Puts an icon into a Switch homebrew file (NRO).

The published NRO has no icon, because the artwork belongs to the owners of the
game. This module adds the one from the user's own APK.
"""
import io
import struct

SIZE = 256      # hbmenu expects a 256x256 JPEG
HEADER = struct.Struct("<4sI6Q")    # ASET, version, (offset, size) of icon, NACP and RomFS


def jpeg(picture):
    """The launcher icon (PNG bytes) as the JPEG that hbmenu shows."""
    from PIL import Image
    image = Image.open(io.BytesIO(picture)).convert("RGBA").resize((SIZE, SIZE), Image.LANCZOS)
    flat = Image.new("RGB", image.size, (255, 255, 255))
    flat.paste(image, mask=image.getchannel("A"))
    out = io.BytesIO()
    flat.save(out, "JPEG", quality=92, progressive=False)
    return out.getvalue()


def with_icon(nro, icon):
    """The NRO with its icon replaced; the program, NACP and RomFS stay the same."""
    if len(nro) < 0x20 or nro[0x10:0x14] != b"NRO0":
        raise ValueError("to nie jest plik NRO")
    end = struct.unpack_from("<I", nro, 0x18)[0]
    if end > len(nro):
        raise ValueError("ucięty plik NRO")
    nacp = romfs = b""
    if nro[end:end + 4] == b"ASET":
        _, _, _, _, nacp_at, nacp_size, romfs_at, romfs_size = HEADER.unpack_from(nro, end)
        nacp = nro[end + nacp_at:end + nacp_at + nacp_size]
        romfs = nro[end + romfs_at:end + romfs_at + romfs_size]
    parts, at = [], HEADER.size
    for part in (icon, nacp, romfs):
        parts += [at if part else 0, len(part)]
        at += len(part)
    return nro[:end] + HEADER.pack(b"ASET", 0, *parts) + icon + nacp + romfs
