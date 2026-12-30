"""Reads the animations of the screens: lists of (start, end, what changes, on which node, from, to, curve)."""
import layout
import unity

CONTROLLERS = {"TimelineController", "TimelineControllerSequenceStep"}
WIDTH, HEIGHT = layout.WIDTH, layout.HEIGHT


def curve(r):
    keys = [r.unpack("4f") for _ in range(r.unpack("i"))]
    r.unpack("3i")
    return keys


def flag(r):
    v = r.unpack("B")
    r.align()
    return bool(v)


def by_screen(r, dimension):
    """from, to, target and curve of an actor whose values depend on the size of the screen."""
    ends = {}
    r.unpack("iq")

    def data():
        return r.unpack("i"), r.unpack("3f")

    order = ("max_from", "min_from", "max_to", "min_to") if dimension == WIDTH else ("max_to", "min_to", None, "max_from", "min_from")
    target = None
    for name in order:
        if name is None:
            target = r.unpack("iq")[1]
        else:
            ends[name] = data()
    if target is None:
        target = r.unpack("iq")[1]
    keys = curve(r)

    def at(which):
        (d1, v1), (d0, v0) = ends["max_" + which], ends["min_" + which]
        t = min(max((dimension - d0) / (d1 - d0), 0), 1) if d1 != d0 else 0
        return tuple(a + (b - a) * t for a, b in zip(v0, v1))
    return at("from"), at("to"), target, keys


def ref(r):
    return r.unpack("iq")[1]


def actor(cls, r):
    """(kind, target, from, to, curve, sets the first value before it starts) or None when the port does not play it."""
    if cls in ("ObjectSlideTimelineActor", "ObjectSlideToPosTimelineActor"):
        a, b, c, t = r.unpack("3f"), r.unpack("3f"), curve(r), ref(r)
        return "pos", t, a[:2], b[:2], c, not flag(r)
    if cls == "ObjectRotationTimelineActor":
        a, b, c, t = r.unpack("3f"), r.unpack("3f"), curve(r), ref(r)
        return "rot", t, a[2:], b[2:], c, not flag(r)
    if cls in ("ObjectScaleTimelineActor", "ObjectScaleToSizeTimelineActor"):
        b, a, c, t = r.unpack("3f"), r.unpack("3f"), curve(r), ref(r)
        return "scale", t, None if "ToSize" in cls else a[:2], b[:2], c, not flag(r)
    if cls == "ObjectActivityTimelineActor":
        on = flag(r)
        return "on", ref(r), (int(on),), (int(on),), [], False
    if cls in ("NGUIWidgetColourTimelineActor", "NGUIWidgetFromColourTimelineActor"):
        a, b, c = r.unpack("4f"), r.unpack("4f"), curve(r)
        flag(r)
        t = ref(r)
        return "colour", t, None if "From" in cls else a, b, c, "From" not in cls
    if cls == "NGUIWidgetAlphaTimelineActor":
        a, b, c = r.unpack("f"), r.unpack("f"), curve(r)
        return "alpha", ref(r), (a,), (b,), c, True
    if cls == "NGUIWidgetSizeTimelineActor":
        b, a = r.unpack("2f"), r.unpack("2f")
        frozen = [flag(r) for _ in range(4)]
        c = curve(r)
        return ("size", ref(r), a, b, c, True) if not any(frozen) else None
    if cls == "NGUISpriteAnimationPlayTimelineActor":
        t = ref(r)
        return "frames", t, None, None, [], flag(r)
    if cls in ("ObjectSlideByScreenHeightTimelineActor", "ObjectSlideByScreenWidthTimelineActor", "ObjectScaleByScreenHeightTimelineActor"):
        a, b, t, c = by_screen(r, WIDTH if "Width" in cls else HEIGHT)
        return "scale" if "Scale" in cls else "pos", t, a[:2], b[:2], c, True
    return None


def entries(scene, data, shift=0.0, depth=0):
    r = unity.Reader(data)
    found = [(r.unpack("2f"), ref(r)) for _ in range(r.unpack("i"))]
    length = r.unpack("f")
    out = []
    for (start, end), path_id in found:
        if path_id not in scene.behaviours:
            continue
        cls, _, body = scene.behaviours[path_id]
        if cls == "TimelineControlTimelineActor" and depth < 3:     # starts another timeline
            other = scene.behaviours.get(ref(unity.Reader(body)))
            if other:
                out += entries(scene, other[2], shift + start, depth + 1)[0]
            continue
        a = actor(cls, unity.Reader(body))
        if a is None:
            continue
        kind, target, first, last, keys, begins = a
        if target in scene.behaviours:
            cls, node, body = scene.behaviours[target]
            if kind == "frames":        # UISpriteAnimation: pictures "<prefix>01", "<prefix>02"… at a steady rate
                q = unity.Reader(body)
                q.unpack("i")
                rate, first = q.unpack("i"), q.string()
                last = [rate, int(flag(q))]
        else:
            node = scene.transforms.get(target) or scene.nodes.get(target)
        if node is not None:
            out.append((shift + start, shift + end, kind, node, first, last, keys, begins))
    return out, length


def numbers(values, digits=3):
    if values is None or isinstance(values, str):
        return values
    out = [round(v, digits) if abs(v) < 1e6 else 0 for v in values]
    return [int(v) if v == int(v) else v for v in out]


def collect(scene, root, marks):
    """Timelines below `root` by their path. Every node they move gets a number in `marks`."""
    out, names = {}, {}

    def walk(n, path):
        for cls, path_id in n.scripts:
            if cls in CONTROLLERS and path not in names:
                names[path] = path_id
        for c in n.children:
            walk(c, (path + "/" if path else "") + c.name.strip())

    walk(root, "")
    for path, path_id in names.items():
        found, length = entries(scene, scene.behaviours[path_id][2])
        lines = []
        for start, end, kind, node, first, last, keys, begins in sorted(found, key=lambda e: e[0]):
            mark = marks.setdefault(node, len(marks) + 1)
            line = [round(start, 3), round(end, 3), kind, mark, numbers(first), numbers(last), int(begins)]
            if keys:
                line.append(numbers([v for k in keys for v in k], 4))
            lines.append(line)
        if lines:
            out[path] = [round(length, 3), lines]
    return out
