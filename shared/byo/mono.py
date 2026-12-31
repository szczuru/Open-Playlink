"""Fields of the scripts of a Unity game: reads them with a table of the classes ({class: [[field, kind], ...]}), made once from the metadata of the game.

Kinds: a letter of `struct`, "s" text, "P" pointer, "curve", "gradient", ["[", kind] list, {"c": class} contents of a class. Follows Unity 2018.
"""
import json


class Classes:
    def __init__(self, path, weights=True):
        self.key = "4fi2f" if weights else "4f"         # Unity 2017 knows no weights
        with open(path, encoding="utf-8") as f:
            self.table = json.load(f)

    def read(self, r, name):
        return {field: self._value(r, kind) for field, kind in self.table[name]}

    def _value(self, r, kind):
        if isinstance(kind, dict):
            return self.read(r, kind["c"])
        if isinstance(kind, list):
            n, inner = r.unpack("i"), kind[1]
            if not 0 <= n < 200000:
                raise ValueError("lista z %d elementami" % n)
            if inner in ("B", "b", "h", "H"):
                v = [r.unpack(inner) for _ in range(n)]
                r.align()
                return v
            return [self._value(r, inner) for _ in range(n)]
        if kind == "s":
            return r.string()
        if kind == "P":
            return r.unpack("iq")
        if kind in ("B", "b", "h", "H"):
            v = r.unpack(kind)
            r.align()
            return v
        if kind == "curve":                     # time, value, slopes in and out, how they are weighted, two weights
            keys = [r.unpack(self.key)[:4] for _ in range(r.unpack("i"))]
            r.unpack("3i")
            return keys
        if kind == "gradient":
            colours = [r.unpack("4f") for _ in range(8)]
            r.unpack("8H"), r.unpack("8H"), r.unpack("i"), r.unpack("B"), r.unpack("B"), r.align()
            return colours
        return r.unpack(kind)
