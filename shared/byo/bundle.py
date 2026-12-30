"""Unity's asset bundles (UnityFS): files inside, and objects read with the description of types that the bundle brings along."""
import struct

from unity import Reader

COMMON = ("AABB|AnimationClip|AnimationCurve|AnimationState|Array|Base|BitField|bitset|bool|char|ColorRGBA|Component|data|deque|double|dynamic_array|FastPropertyName|first|float|"
          "Font|GameObject|Generic Mono|GradientNEW|GUID|GUIStyle|int|list|long long|map|Matrix4x4f|MdFour|MonoBehaviour|MonoScript|m_ByteSize|m_Curve|m_EditorClassIdentifier|"
          "m_EditorHideFlags|m_Enabled|m_ExtensionPtr|m_GameObject|m_Index|m_IsArray|m_IsStatic|m_MetaFlag|m_Name|m_ObjectHideFlags|m_PrefabInternal|m_PrefabParentObject|m_Script|"
          "m_StaticEditorFlags|m_Type|m_Version|Object|pair|PPtr<Component>|PPtr<GameObject>|PPtr<Material>|PPtr<MonoBehaviour>|PPtr<MonoScript>|PPtr<Object>|PPtr<Prefab>|"
          "PPtr<Sprite>|PPtr<TextAsset>|PPtr<Texture>|PPtr<Texture2D>|PPtr<Transform>|Prefab|Quaternionf|Rectf|RectInt|RectOffset|second|set|short|size|SInt16|SInt32|SInt64|SInt8|"
          "staticvector|string|TextAsset|TextMesh|Texture|Texture2D|Transform|TypelessData|UInt16|UInt32|UInt64|UInt8|unsigned int|unsigned long long|unsigned short|vector|Vector2f|"
          "Vector3f|Vector4f|m_ScriptingClassIdentifier|Gradient|Type*|int2_storage|int3_storage|BoundsInt|m_CorrespondingSourceObject|m_PrefabInstance|m_PrefabAsset|").replace("|", "\0").encode()
PLAIN = {"bool": "B", "SInt8": "b", "UInt8": "B", "char": "B", "SInt16": "h", "short": "h", "UInt16": "H", "unsigned short": "H", "SInt32": "i", "int": "i", "UInt32": "I",
         "unsigned int": "I", "Type*": "I", "SInt64": "q", "long long": "q", "UInt64": "Q", "unsigned long long": "Q", "float": "f", "double": "d"}


def lz4(src, size):
    out, i, end = bytearray(), 0, len(src)
    while i < end:
        token = src[i]
        i += 1
        n = token >> 4
        if n == 15:
            while True:
                n += src[i]
                i += 1
                if src[i - 1] != 255:
                    break
        out += src[i:i + n]
        i += n
        if i >= end:
            break
        back = src[i] | src[i + 1] << 8
        i += 2
        n = token & 15
        if n == 15:
            while True:
                n += src[i]
                i += 1
                if src[i - 1] != 255:
                    break
        n += 4
        at = len(out) - back
        if back >= n:
            out += out[at:at + n]
        else:
            out += (bytes(out[at:]) * (n // back + 1))[:n]
    if len(out) != size:
        raise ValueError("uszkodzona paczka Unity")
    return bytes(out)


def _open(kind, data, size):
    if kind == 0:
        return data
    if kind in (2, 3):
        return lz4(data, size)
    raise ValueError("nieobsługiwana kompresja paczki Unity: %d" % kind)


def files(data):
    """{name: bytes} of a UnityFS file"""
    if data[:8] != b"UnityFS\0":
        raise ValueError("to nie jest paczka Unity")
    i = 12
    for _ in range(2):
        i = data.index(b"\0", i) + 1
    _, packed, full, flags = struct.unpack_from(">qIII", data, i)
    i += 20
    if flags & 0x80:
        table = data[-packed:]
    else:
        table = data[i:i + packed]
        i += packed
    table = _open(flags & 63, table, full)
    count, p, blocks = struct.unpack_from(">I", table, 16)[0], 20, []
    for _ in range(count):
        size, packed, how = struct.unpack_from(">IIH", table, p)
        blocks.append(_open(how & 63, data[i:i + packed], size))
        i += packed
        p += 10
    whole = b"".join(blocks)
    count, p, out = struct.unpack_from(">I", table, p)[0], p + 4, {}
    for _ in range(count):
        at, size, _ = struct.unpack_from(">qqI", table, p)
        end = table.index(b"\0", p + 20)
        out[table[p + 20:end].decode()] = whole[at:at + size]
        p = end + 1
    return out


class Bundle:
    """The serialised file of a bundle. objects: number -> (class, start, size, tree)"""

    def __init__(self, data):
        inside = files(data)
        self.name = next(n for n in inside if "." not in n)
        self.data = d = inside[self.name]
        self.streams = {n.split("/")[-1]: v for n, v in inside.items() if n != self.name}
        _, _, version, base = struct.unpack_from(">IIII", d, 0)
        if version != 17:
            raise ValueError("nieobsługiwany format pliku Unity: %d" % version)
        r = Reader(d, 20)
        r.cstring()
        r.unpack("i")
        described = r.unpack("B")
        if not described:
            raise ValueError("paczka Unity bez opisu typów")
        types = []
        for _ in range(r.unpack("i")):
            cls, _, _ = r.unpack("iBh")
            r.pos += 32 if cls == 114 else 16
            count, size = r.unpack("2i")
            rows = [struct.unpack_from("<HBBIIiii", d, r.pos + 24 * k) for k in range(count)]
            r.pos += 24 * count
            names = d[r.pos:r.pos + size]
            r.pos += size

            def word(at):
                pool, at = (COMMON, at & 0x7FFFFFFF) if at >> 31 else (names, at)
                return pool[at:pool.index(b"\0", at)].decode()
            nodes = [(level, word(kind), word(name), flags) for _, level, _, kind, name, _, _, flags in rows]
            types.append((cls, self._tree(nodes, 0)[0]))
        self.objects = {}
        for _ in range(r.unpack("i")):
            r.align()
            number, start, size, kind = r.unpack("qIIi")
            self.objects[number] = (types[kind][0], start + base, size, types[kind][1])

    def _tree(self, nodes, i):
        level, kind, name, flags = nodes[i]
        kids, k = [], i + 1
        while k < len(nodes) and nodes[k][0] > level:
            kid, k = self._tree(nodes, k)
            kids.append(kid)
        return (kind, name, bool(flags & 0x4000), kids), k

    def of_class(self, cls):
        return [p for p, o in self.objects.items() if o[0] == cls]

    def read(self, number):
        _, start, size, tree = self.objects[number]
        return self._value(Reader(self.data[start:start + size]), tree)

    def _value(self, r, node):
        kind, _, align, kids = node
        if kind in PLAIN:
            v = r.unpack(PLAIN[kind])
        elif kind == "string":
            v = r.string()
            align = False
        elif kind == "TypelessData":
            n = r.unpack("i")
            v = r.data[r.pos:r.pos + n]
            r.pos += n
        elif len(kids) == 1 and kids[0][0] == "Array":
            v = self._list(r, kids[0])
            align = align or kids[0][2]
        elif kind == "Array":
            v = self._list(r, node)
        else:
            v = {k[1]: self._value(r, k) for k in kids}
        if align:
            r.align()
        return v

    def _list(self, r, node):
        n, kind = r.unpack("i"), node[3][1]
        if kind[0] in PLAIN and not kind[2]:
            f = PLAIN[kind[0]]
            v = struct.unpack_from("<%d%s" % (n, f), r.data, r.pos)
            r.pos += n * struct.calcsize(f)
            return v
        return [self._value(r, kind) for _ in range(n)]
