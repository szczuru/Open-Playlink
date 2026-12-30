"""Minimal reader for the Unity 2017.4 serialized files (format 17) in the APK."""
import re
import struct

DATA = "assets/bin/Data/"
GAME_OBJECT, MATERIAL, TEXTURE, TEXT, AUDIO, BEHAVIOUR, FONT, RESOURCES = 1, 21, 28, 49, 83, 114, 128, 147


class Reader:
    def __init__(self, data, pos=0):
        self.data, self.pos = data, pos

    def unpack(self, fmt):
        v = struct.unpack_from("<" + fmt, self.data, self.pos)
        self.pos += struct.calcsize("<" + fmt)
        return v[0] if len(v) == 1 else v

    def align(self):
        self.pos += -self.pos % 4

    def blob(self):
        n = self.unpack("i")
        if n < 0 or self.pos + n > len(self.data):
            raise ValueError("bad length")
        v = self.data[self.pos:self.pos + n]
        self.pos += n
        self.align()
        return v

    def string(self):
        return self.blob().decode("utf-8")

    def cstring(self):
        e = self.data.index(b"\0", self.pos)
        v = self.data[self.pos:e].decode("utf-8")
        self.pos = e + 1
        return v


class SerializedFile:
    def __init__(self, data):
        _, _, version, base = struct.unpack_from(">IIII", data, 0)
        if version != 17:
            raise ValueError("nieobsługiwany format pliku Unity: %d" % version)
        self.data, self.objects, self.externals = data, {}, []
        r = Reader(data, 20)
        self.unity = r.cstring()
        r.unpack("i")
        if r.unpack("B"):
            raise ValueError("plik z type tree nie jest obsługiwany")
        types = []
        for _ in range(r.unpack("i")):
            cls, _, _ = r.unpack("iBh")
            r.pos += 32 if cls == BEHAVIOUR else 16
            types.append(cls)
        for _ in range(r.unpack("i")):
            r.align()
            path_id, off, size, t = r.unpack("qIIi")
            self.objects[path_id] = (types[t], off + base, size)
        for _ in range(r.unpack("i")):
            r.unpack("i")
            r.align()
            r.unpack("q")
        for _ in range(r.unpack("i")):
            r.cstring()
            r.pos += 20
            self.externals.append(r.cstring())

    def reader(self, path_id):
        """Reader limited to one object. Objects are 8-aligned, so alignment is preserved."""
        _, off, size = self.objects[path_id]
        return Reader(self.data[off:off + size])

    def of_class(self, cls):
        return [p for p, o in self.objects.items() if o[0] == cls]


class Game:
    def __init__(self, archive):
        self.zip = archive
        self.names = set(archive.namelist())
        self.files = {}
        main = self.file("globalgamemanagers")
        self.resources = {}
        r = main.reader(main.of_class(RESOURCES)[0])
        for _ in range(r.unpack("i")):
            key = r.string()
            file_id, path_id = r.unpack("iq")
            self.resources[key] = (main.externals[file_id - 1], path_id)

    def raw(self, name):
        full = DATA + name
        if full in self.names:
            return self.zip.read(full)
        parts, i = [], 0
        while "%s.split%d" % (full, i) in self.names:
            parts.append(self.zip.read("%s.split%d" % (full, i)))
            i += 1
        if not parts:
            raise KeyError("brak w APK: " + full)
        return b"".join(parts)

    def file(self, name):
        if name not in self.files:
            self.files[name] = SerializedFile(self.raw(name))
        return self.files[name]

    def resource(self, key):
        name, path_id = self.resources[key]
        return self.file(name).reader(path_id)

    def named(self, name, cls, wanted):
        """Reader of the object of class `cls` called `wanted` in file `name`."""
        f = self.file(name)
        for p in f.of_class(cls):
            r = f.reader(p)
            if r.string() == wanted:
                r.pos = 0
                return r
        raise KeyError("brak obiektu %s w %s" % (wanted, name))


def read_text(r):
    r.string()
    return r.blob()


def read_font(r):
    """TrueType/OpenType data embedded in a Font object, located by its length prefix."""
    d = r.data
    for m in re.finditer(rb"\x00\x01\x00\x00|OTTO|true", d):
        p = m.start()
        if p < 4:
            continue
        n = struct.unpack_from("<I", d, p - 4)[0]
        if n < 1000 or p + n > len(d):
            continue
        tables = struct.unpack_from(">H", d, p + 4)[0]
        tags = {d[p + 12 + 16 * i:p + 16 + 16 * i] for i in range(tables)}
        if {b"cmap", b"head"} <= tags:
            return d[p:p + n]
    raise ValueError("brak danych fontu")


def read_texture(r, old=False):
    """(name, width, height, format, level-0 bytes); `old`: of Unity 5"""
    name = r.string()
    if not old:
        r.unpack("i")
        r.unpack("B")
        r.align()
    w, h, _, fmt, _ = r.unpack("5i")
    r.unpack("3B")   # isReadable, + alignment / streaming flags
    r.align()
    # The image blob is the last length-prefixed array before the (empty) stream reference.
    d = r.data
    need = LEVEL0[fmt](w, h) if fmt in LEVEL0 else 0
    for p in range(r.pos, min(len(d) - 4, r.pos + 80), 4):
        n = struct.unpack_from("<I", d, p)[0]
        if n and n >= need and p + 4 + n <= len(d) and len(d) - (p + 4 + n) <= 20:
            return name, w, h, fmt, d[p + 4:p + 4 + n]
    raise ValueError("tekstura %s: nieznany układ danych" % name)


def _blocks(w, h):
    return ((w + 3) // 4) * ((h + 3) // 4)


LEVEL0 = {
    1: lambda w, h: w * h, 3: lambda w, h: w * h * 3, 4: lambda w, h: w * h * 4,
    34: lambda w, h: _blocks(w, h) * 8, 45: lambda w, h: _blocks(w, h) * 8,
    47: lambda w, h: _blocks(w, h) * 16,
}


def read_audio(r):
    """(resource name, offset, size) of the FSB5 bank of an AudioClip."""
    r.string()
    r.unpack("4if")
    r.unpack("3B")
    r.align()
    r.unpack("i")
    r.unpack("2B")
    r.align()
    source = r.string()
    off, size = r.unpack("QQ")
    return source, off, size


SPRITE_FIELDS = ("x", "y", "w", "h", "bl", "br", "bt", "bb", "pl", "pr", "pt", "pb")


def read_atlases(f):
    """NGUI UIAtlas components of a file: {atlas name: {sprite: rectangle/borders/padding}}"""
    out = {}
    for path_id in f.of_class(BEHAVIOUR):
        r = f.reader(path_id)
        try:
            _, owner = r.unpack("iq")
            r.unpack("B")
            r.align()
            r.unpack("iq")
            r.string()
            material_file, material = r.unpack("iq")
            count = r.unpack("i")
            if material_file or not 1 <= count <= 2000 or f.objects.get(material, (0,))[0] != MATERIAL:
                continue
            sprites = {}
            for _ in range(count):
                name = r.string()
                values = r.unpack("12i")
                if not name or min(values) < -4096 or max(values) > 4096:
                    raise ValueError
                sprites[name] = dict(zip(SPRITE_FIELDS, values))
            g = f.reader(owner)
            g.pos = 4 + 12 * g.unpack("i") + 4
            out[g.string()] = sprites
        except (ValueError, struct.error, UnicodeDecodeError, KeyError):
            continue
    return out
