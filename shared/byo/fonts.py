"""Makes TrueType fonts smaller: keeps the outlines of the characters a port can show."""
import struct

import numpy as np

KEEP = (b"OS/2", b"cmap", b"cvt ", b"fpgm", b"glyf", b"head", b"hhea", b"hmtx", b"loca", b"maxp", b"name", b"post", b"prep")


def _tables(font):
    count = struct.unpack_from(">H", font, 4)[0]
    return {font[p:p + 4]: struct.unpack_from(">II", font, p + 8) for p in range(12, 12 + 16 * count, 16)}


def _characters(font, at):
    """(character, glyph) pairs of the best Unicode table."""
    best = None
    for i in range(struct.unpack_from(">H", font, at + 2)[0]):
        platform, _, off = struct.unpack_from(">HHI", font, at + 4 + 8 * i)
        kind = struct.unpack_from(">H", font, at + off)[0]
        if platform in (0, 3) and kind in (4, 12) and (best is None or kind > best[0]):
            best = kind, at + off
    kind, p = best
    if kind == 12:
        for i in range(struct.unpack_from(">I", font, p + 12)[0]):
            first, last, glyph = struct.unpack_from(">III", font, p + 16 + 12 * i)
            for c in range(first, last + 1):
                yield c, glyph + c - first
        return
    n = struct.unpack_from(">H", font, p + 6)[0] // 2
    ends = struct.unpack_from(">%dH" % n, font, p + 14)
    starts = struct.unpack_from(">%dH" % n, font, p + 16 + 2 * n)
    deltas = struct.unpack_from(">%dH" % n, font, p + 16 + 4 * n)
    at_ranges = p + 16 + 6 * n
    ranges = struct.unpack_from(">%dH" % n, font, at_ranges)
    for i in range(n):
        for c in range(starts[i], ends[i] + 1):
            if ranges[i]:
                q = at_ranges + 2 * i + ranges[i] + 2 * (c - starts[i])
                glyph = struct.unpack_from(">H", font, q)[0] if q + 2 <= len(font) else 0
                glyph = (glyph + deltas[i]) & 0xFFFF if glyph else 0
            else:
                glyph = (c + deltas[i]) & 0xFFFF
            if glyph and c != 0xFFFF:
                yield c, glyph


def _cmap(pairs):
    """A table of format 12 with these characters."""
    groups = []
    for c, g in sorted(pairs):
        if groups and groups[-1][1] == c - 1 and groups[-1][2] + c - groups[-1][0] == g:
            groups[-1][1] = c
        else:
            groups.append([c, c, g])
    body = b"".join(struct.pack(">III", *g) for g in groups)
    return struct.pack(">HHHHI", 0, 1, 3, 10, 12) + struct.pack(">HHIII", 12, 0, 16 + len(body), 0, len(groups)) + body


def subset(font, wanted):
    """The font with the characters for which wanted(code) is true. Glyphs keep their numbers; the others become empty."""
    tables = _tables(font)

    def table(name):
        off, size = tables[name]
        return font[off:off + size]

    pairs = [(c, g) for c, g in _characters(font, tables[b"cmap"][0]) if wanted(c)]
    head, count = table(b"head"), struct.unpack_from(">H", table(b"maxp"), 4)[0]
    wide = struct.unpack_from(">h", head, 50)[0]
    loca = np.frombuffer(table(b"loca"), ">u4" if wide else ">u2")[:count + 1].astype(np.int64) * (1 if wide else 2)
    glyf = table(b"glyf")
    keep, queue = set(), [0] + [g for _, g in pairs]
    while queue:
        g = queue.pop()
        if g in keep or g >= count:
            continue
        keep.add(g)
        a, b = loca[g], loca[g + 1]
        if b > a and struct.unpack_from(">h", glyf, a)[0] < 0:      # made of other glyphs
            p = a + 10
            while True:
                flags, part = struct.unpack_from(">HH", glyf, p)
                queue.append(part)
                p += 4 + (4 if flags & 1 else 2) + (2 if flags & 8 else 4 if flags & 0x40 else 8 if flags & 0x80 else 0)
                if not flags & 0x20:
                    break
    outlines, places = [], np.zeros(count + 1, np.int64)
    at = 0
    for g in range(count):
        places[g] = at
        if g in keep:
            data = glyf[loca[g]:loca[g + 1]]
            data += b"\0" * (-len(data) % 4)
            outlines.append(data)
            at += len(data)
    places[count] = at
    new = {name: table(name) for name in KEEP if name in tables}
    new[b"glyf"] = b"".join(outlines)
    new[b"loca"] = places.astype(">u4").tobytes()
    new[b"cmap"] = _cmap(pairs)
    new[b"post"] = struct.pack(">I", 0x30000) + table(b"post")[4:32] if b"post" in tables else b""      # without names of glyphs
    new[b"head"] = head[:50] + struct.pack(">h", 1) + head[52:]
    new = {k: v for k, v in new.items() if v}
    n = len(new)
    power = 1 << (n.bit_length() - 1)
    out = [struct.pack(">IHHHH", 0x10000, n, power * 16, power.bit_length() - 1, n * 16 - power * 16)]
    at, body = 12 + 16 * n, []
    for name in sorted(new):
        data = new[name] + b"\0" * (-len(new[name]) % 4)
        total = int(np.frombuffer(data, ">u4").sum(dtype=np.uint64)) & 0xFFFFFFFF
        out.append(struct.pack(">4sIII", name, total, at, len(new[name])))
        body.append(data)
        at += len(data)
    return b"".join(out + body)


def eastern(c):
    """Chinese, Japanese and Korean characters and their punctuation: most of the size of a large font."""
    return 0x2E80 <= c < 0xA4D0 or 0xA960 <= c < 0xA980 or 0xAC00 <= c < 0xD800 or 0xF900 <= c < 0xFB00 or 0xFE30 <= c < 0xFE50 or 0xFF00 <= c < 0xFFF0 or c >= 0x20000
