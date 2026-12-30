"""Reads what Unreal Engine 4.19 puts into a cooked game: the pak archive and its packages (.uasset + .uexp)."""
import struct
import zlib


class Pak:
    """An unencrypted pak archive of version 4 or older."""

    def __init__(self, data):
        self.data, self.files = data, {}
        magic, version, at, size = struct.unpack_from("<IIqq", data, len(data) - 44)
        if magic != 0x5A6F12E1 or version > 4:
            raise ValueError("nieobsługiwany pak (%#x, %d)" % (magic, version))
        r = Reader(data, at)
        root = r.string().replace("../../../", "")
        for _ in range(r.get("i")):
            name = root + r.string()
            off, size, full, method = r.get("3qi")
            r.at += 20
            blocks = []
            if method:
                blocks = [r.get("2q") for _ in range(r.get("i"))]
            encrypted, _ = r.get("BI")
            if encrypted or method not in (0, 1):
                raise ValueError("nieobsługiwany plik w pak: " + name)
            self.files[name] = off, full, blocks

    def read(self, name):
        off, full, blocks = self.files[name]
        if blocks:
            out = b"".join(zlib.decompress(self.data[a:b]) for a, b in blocks)
        else:
            out = bytes(self.data[off + 53:off + 53 + full])
        if len(out) != full:
            raise ValueError("uszkodzony plik w pak: " + name)
        return out

    def package(self, path):
        bulk = path + ".ubulk"
        return Package(self.read(path + ".uasset"), self.read(path + ".uexp"), self.read(bulk) if bulk in self.files else b"")


class Reader:
    def __init__(self, data, at=0):
        self.data, self.at = data, at

    def get(self, form):
        v = struct.unpack_from("<" + form, self.data, self.at)
        self.at += struct.calcsize("<" + form)
        return v[0] if len(v) == 1 else v

    def string(self):
        n = self.get("i")
        if n >= 0:
            s = bytes(self.data[self.at:self.at + max(0, n - 1)]).decode("latin1")
            self.at += n
        else:
            s = bytes(self.data[self.at:self.at - 2 * n - 2]).decode("utf-16-le", "replace")
            self.at -= 2 * n
        return s


NATIVE = {"LinearColor": "4f", "Vector2D": "2f", "Color": "4B", "Guid": "4I", "IntPoint": "2i", "Vector": "3f",
          "RichCurveKey": "3B6f", "Box2D": "4fB", "IntVector": "3i"}


class Ref:
    """A reference to an object: number in the package, class and name."""

    def __init__(self, number, kind, name, path):
        self.number, self.kind, self.name, self.path = number, kind, name, path

    def __bool__(self):
        return self.number != 0


class Package:
    def __init__(self, head, body, bulk=b""):
        self.data, self.bulk = head + body, bulk
        r = Reader(self.data)
        if r.get("I") != 0x9E2A83C1:
            raise ValueError("to nie jest pakiet Unreala")
        r.get("4i")
        custom = r.get("i")
        r.at += 20 * custom
        r.get("i")
        r.string()
        _, names, names_at, _, _, exports, exports_at, imports, imports_at, _ = r.get("I9i")
        r.at = names_at
        self.names = []
        for _ in range(names):
            self.names.append(r.string())
            r.get("i")
        r.at = imports_at
        self.imports = []
        for _ in range(imports):
            self.name(r)
            kind, outer, name = self.name(r), r.get("i"), self.name(r)
            self.imports.append((kind, outer, name))
        r.at = exports_at
        self.exports = []
        for _ in range(exports):
            kind, _, _, outer = r.get("4i")
            name = self.name(r)
            _, size, off = r.get("I2q")
            r.at += 60
            self.exports.append((kind, outer, name, off, size))
        self.cache = {}

    def name(self, r):
        i, n = r.get("2i")
        return self.names[i] + ("_%d" % (n - 1) if n else "")

    def object_name(self, i):
        return None if i == 0 else self.imports[-i - 1][2] if i < 0 else self.exports[i - 1][2]

    def path(self, i):
        out = []
        while i:
            _, outer, name = self.imports[-i - 1] if i < 0 else self.exports[i - 1][:3]
            out.append(name)
            i = outer
        return ".".join(reversed(out))

    def kind(self, i):
        return self.imports[-i - 1][0] if i < 0 else self.object_name(self.exports[i - 1][0])

    def find(self, kind):
        return [i for i in range(1, len(self.exports) + 1) if self.kind(i) == kind]

    def reference(self, r):
        i = r.get("i")
        return Ref(i, self.kind(i) if i else None, self.object_name(i), self.path(i) if i else "")

    def properties(self, i):
        """Properties of an object that differ from those of its class."""
        if i not in self.cache:
            r = Reader(self.data, self.exports[i - 1][3])
            self.cache[i] = self.read_properties(r)
            self.cache[-i] = r.at
        return self.cache[i]

    def rest(self, i):
        """What an object stores after its properties."""
        self.properties(i)
        _, _, _, off, size = self.exports[i - 1]
        return self.data[self.cache[-i]:off + size]

    def read_properties(self, r):
        out = {}
        while True:
            name = self.name(r)
            if name == "None":
                return out
            kind = self.name(r)
            size, index = r.get("2i")
            extra = None
            if kind == "StructProperty":
                extra = self.name(r)
                r.at += 16
            elif kind == "BoolProperty":
                extra = bool(r.get("B"))
            elif kind in ("ByteProperty", "EnumProperty", "ArrayProperty"):
                extra = self.name(r)
            elif kind == "MapProperty":
                extra = self.name(r), self.name(r)
            if r.get("B"):
                r.at += 16
            start = r.at
            try:
                value = self.value(r, kind, extra, size)
            except (NotImplementedError, struct.error, IndexError):
                value = bytes(self.data[start:start + size])        # not needed by the port
            r.at = start + size
            out[name if index == 0 else "%s[%d]" % (name, index)] = value

    def value(self, r, kind, extra=None, size=0, element=False):
        if kind == "IntProperty":
            return r.get("i")
        if kind == "FloatProperty":
            return r.get("f")
        if kind == "BoolProperty":
            return bool(r.get("B")) if element else extra
        if kind == "ByteProperty":
            return self.name(r) if size == 8 else r.get("B")
        if kind in ("EnumProperty", "NameProperty"):
            return self.name(r)
        if kind in ("ObjectProperty", "ClassProperty"):
            return self.reference(r)
        if kind in ("StrProperty", "SoftObjectProperty"):
            return r.string()
        if kind == "TextProperty":
            _, history = r.get("Ib")
            if history == -1:
                return ""
            if history == 0:
                r.string()
                r.string()
                return r.string()
            raise NotImplementedError(kind)
        if kind == "StructProperty":
            return r.get(NATIVE[extra]) if extra in NATIVE else self.read_properties(r)
        if kind == "ArrayProperty":
            count = r.get("i")
            if extra == "StructProperty":
                self.name(r)
                self.name(r)
                r.get("2i")
                struct_name = self.name(r)
                r.at += 16
                if r.get("B"):
                    r.at += 16
                return [self.value(r, extra, struct_name, 0, True) for _ in range(count)]
            return [self.value(r, extra, None, 0, True) for _ in range(count)]
        if kind == "MapProperty":
            r.get("i")
            return {self.value(r, extra[0], None, 0, True): self.value(r, extra[1], None, 0, True) for _ in range(r.get("i"))}
        raise NotImplementedError(kind)


def texture(package):
    """(width, height, format, bytes) of the largest picture of a Texture2D."""
    i = package.find("Texture2D")[0]
    r = Reader(package.rest(i), 8)
    if r.get("i") == 0:         # is it cooked?
        raise ValueError("tekstura bez danych")
    form = package.name(r)
    r.get("4i")                 # where the next format starts, width, height, slices
    r.string()
    first = None
    for _ in range(r.get("2i")[1]):
        _, flags, _, size, off = r.get("iIiiq")
        if flags & 0x40:        # here
            data = r.data[r.at:r.at + size]
            r.at += size
        else:                   # in the .ubulk file, one after another
            first = off if first is None else first
            data = package.bulk[off - first:off - first + size]
        w, h = r.get("2i")
        if len(data) == size:
            return w, h, form, bytes(data)
    raise ValueError("tekstura bez danych")


def sound(package):
    """(Ogg file, volume, length in seconds) of a SoundWave."""
    i = package.find("SoundWave")[0]
    data = package.rest(i)
    start = data.index(b"OggS")
    size = struct.unpack_from("<i", data, start - 16)[0]
    p = package.properties(i)
    return data[start:start + size], p.get("Volume", 1.0), p.get("Duration", 0.0)
