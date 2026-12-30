"""Reads the maps of the game out of its native library: messages `TTPBMap` of Protocol Buffers behind the symbols MapData_*."""
import struct

BOARD = {3: ("width", "int", False), 4: ("height", "int", False)}
AMOUNT = {1: ("color", "string", False), 2: ("quantity", "int", False)}
GLOBAL = {3: ("largeboard", BOARD, False), 6: ("stations", "int", False), 7: ("trains", "int", False), 11: ("long_tickets", "bool", False),
          12: ("ticketstart_long", "int", False), 13: ("ticketstart_short", "int", False), 14: ("ticketminstart", "int", False),
          15: ("ticketmin", "int", False), 19: ("bonus", {1: ("name", "string", False), 2: ("score", "int", False)}, True),
          20: ("doubleroutes", "int", False), 21: ("maxplayers", "int", False), 24: ("deck", {2: ("quantity", AMOUNT, True)}, False),
          26: ("lococard", "bool", False), 29: ("ticket", "int", False), 34: ("wagonScale", "float", False), 36: ("cardstart", "int", False),
          37: ("cardstart_special", AMOUNT, True)}
CITY = {1: ("name", "string", False), 2: ("x", "int", False), 3: ("y", "int", False), 8: ("is_country", "bool", False), 9: ("land", "string", False)}
ENDS = {1: ("city1", "string", False), 2: ("city2", "string", False)}
OPTIONS = {1: ("tunnel", "bool", False), 2: ("ferry", "int", False), 3: ("mountain", "int", True), 4: ("ignore_other_route", "bool", False),
           5: ("forbidden_route", ENDS, True)}
POSITION = {1: ("centerx", "int", False), 2: ("centery", "int", False), 3: ("orientation", "int", False)}
ROUTE = {**ENDS, 3: ("nbr_train", "int", False), 4: ("color", "string", False), 5: ("options", OPTIONS, False), 6: ("position", POSITION, True)}
TICKET = {**ENDS, 3: ("score", "int", False), 4: ("type", "int", False),
          5: ("country", {1: ("country", "string", False), 2: ("score", "int", False)}, True)}
PIECE = {1: ("nbr_train", "int", False), 2: ("color", "string", False)}
# number -> (name, kind, repeated); a dictionary as kind is a message
SCHEMA = {1: ("global", GLOBAL, False), 2: ("city", CITY, True), 3: ("route", ROUTE, True), 4: ("ticket", TICKET, True), 5: ("trackpiece", PIECE, True)}


def _symbols(elf):
    """name -> bytes of the exported data objects that begin with MapData_"""
    shoff, = struct.unpack_from("<Q", elf, 0x28)
    size, count = struct.unpack_from("<HH", elf, 0x3A)
    sections = [struct.unpack_from("<IIQQQQIIQQ", elf, shoff + size * i) for i in range(count)]
    loads = [s for s in sections if s[3] and s[1] != 8]
    out = {}
    for s in sections:
        if s[1] != 11:              # .dynsym
            continue
        names = sections[s[6]][4]
        for at in range(s[4], s[4] + s[5], 24):
            name, _, _, _, value, length = struct.unpack_from("<IBBHQQ", elf, at)
            if elf[names + name:names + name + 8] != b"MapData_":
                continue
            text = elf[names + name:elf.index(b"\0", names + name)].decode()
            for t in loads:
                if t[3] <= value < t[3] + t[5]:
                    out[text] = elf[t[4] + value - t[3]:t[4] + value - t[3] + length]
    return out


def _varint(b, p):
    value = shift = 0
    while True:
        c = b[p]
        p += 1
        value |= (c & 127) << shift
        shift += 7
        if c < 128:
            return value, p


def _decode(b, schema):
    out, p = {}, 0
    while p < len(b):
        tag, p = _varint(b, p)
        number, wire = tag >> 3, tag & 7
        if wire == 0:
            value, p = _varint(b, p)
            if value >> 63:
                value -= 1 << 64
        elif wire == 2:
            size, p = _varint(b, p)
            if p + size > len(b):
                raise ValueError("ucięte dane mapy")
            value = b[p:p + size]
            p += size
        elif wire in (1, 5):
            size = 8 if wire == 1 else 4
            value, = struct.unpack_from("<d" if wire == 1 else "<f", b, p)
            p += size
        else:
            raise ValueError("nieznany zapis mapy")
        if number not in schema:
            continue
        name, kind, repeated = schema[number]
        if isinstance(kind, dict):
            value = _decode(value, kind)
        elif kind == "string":
            value = value.decode()
        elif wire == 2:                 # packed numbers
            q = 0
            while q < len(value):
                v, q = _varint(value, q)
                out.setdefault(name, []).append(v)
            continue
        elif kind == "bool":
            value = bool(value)
        if repeated:
            out.setdefault(name, []).append(value)
        else:
            out[name] = value
    return out


def read(library):
    """name of the map -> its description"""
    out = {}
    for name, data in _symbols(library).items():
        if len(name) == len("MapData_us"):
            for end in (len(data), len(data) - 1):          # some have a zero behind them
                try:
                    out[name[-2:]] = _decode(data[:end], SCHEMA)
                    break
                except (ValueError, IndexError, UnicodeDecodeError):
                    pass
    return out
