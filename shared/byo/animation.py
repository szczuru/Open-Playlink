"""Animations of Unity 2018: the states of an animator and the curves of its clips, written for shared/core/animator.cpp.

An animator is {"p": {parameter: [kind, value]}, "s": [state], "any": [transition], "d": first state}; a state {"n": name, "c": clip, "v": speed, "by": parameter that multiplies it, "t": [transition]};
a transition [to, length, offset, end of the state or -1, fixed length, [[how, parameter, value], ...], whether it may lead to its own state]. Lengths that are not fixed are parts of the state.
A clip is {"l": length, "r": whether it repeats, "k": [[way of the object, property, [[time, a, b, c, d], ...]], ...]}: value = ((a t + b) t + c) t + d after that time.
"""
import binascii
import struct

import ugui


def crc(text):
    return binascii.crc32(text.encode()) & 0xFFFFFFFF


PROPERTIES = {crc(name + "." + axis): name + "." + axis for names, axes in (
    (("m_AnchoredPosition", "m_SizeDelta", "m_AnchorMin", "m_AnchorMax", "m_Pivot", "m_LocalPosition"), "xyz"), (("m_Color", "m_fontColor"), "rgba")) for name in names for axis in axes}
PROPERTIES.update({crc(name): name for name in ("m_IsActive", "m_Alpha", "m_Enabled", "m_FillAmount", "m_Sprite")})
MOVES = {1: ("m_LocalPosition", "xyz"), 2: ("rotation", "xyzw"), 3: ("scale", "xyz"), 4: ("euler", "xyz")}


def _list(r, item):
    return [item() for _ in range(r.unpack("i"))]


def _numbers(r, kind):
    n = r.unpack("i")
    v = struct.unpack_from("<%d%s" % (n, kind), r.data, r.pos)
    r.pos += 4 * n
    return v


def _flags(r, n):
    v = [r.unpack("B") for _ in range(n)]
    r.align()
    return v


def _condition(r):
    mode, event, value, _ = r.unpack("2I2f")
    return mode, event, value


def _transition(r):
    conditions = _list(r, lambda: _condition(r))
    to = r.unpack("I")
    r.unpack("3I")
    length, offset, end = r.unpack("3f")
    has_end, fixed = _flags(r, 2)
    r.unpack("i")
    again = _flags(r, 2)[1]
    return to, length, offset, end if has_end else -1, fixed, conditions, again


def _blend(r):
    r.unpack("3I")
    _numbers(r, "I"), _numbers(r, "f")
    _list(r, lambda: r.unpack("2f")), _numbers(r, "f"), _list(r, lambda: r.unpack("2f")), _numbers(r, "f"), _list(r, lambda: _numbers(r, "I")), _numbers(r, "I"), _flags(r, 1)
    clip = r.unpack("I")
    r.unpack("2f"), _flags(r, 1)
    return clip


def _state(r):
    transitions = _list(r, lambda: _transition(r))
    _numbers(r, "i")
    trees = _list(r, lambda: _list(r, lambda: _blend(r)))
    if len(trees) > 1 or any(len(t) > 1 for t in trees):
        raise ValueError("nieobsługiwana animacja: mieszanie klipów")
    ids = r.unpack("8I")
    name, by = ids[0], ids[4]                   # the parameter that multiplies the speed
    speed, _ = r.unpack("2f")
    if not _flags(r, 4)[1]:
        speed = -speed or -1e-3                 # told apart below: leaves what it does not move as it is
    return name, trees[0][0] if trees and trees[0] else 0xFFFFFFFF, speed, transitions, by


def controller(r):
    """(description of an animator with numbers of clips, pointers to the clips)"""
    r.string(), r.unpack("I")

    def layer():
        r.unpack("5I"), _list(r, lambda: r.unpack("If")), r.unpack("Iif"), _flags(r, 2)

    _list(r, layer)
    machines = []
    for _ in range(r.unpack("i")):
        states, anywhere = _list(r, lambda: _state(r)), _list(r, lambda: _transition(r))
        selectors = _list(r, lambda: (_list(r, lambda: (r.unpack("I"), _list(r, lambda: _condition(r)))), r.unpack("I"), _flags(r, 1)))
        machines.append((states, anywhere, selectors, r.unpack("2I")[0]))
    values = _list(r, lambda: r.unpack("3I"))
    _list(r, lambda: r.unpack("3f")), _list(r, lambda: r.unpack("4f")), _list(r, lambda: r.unpack("3f"))
    reals, wholes = _numbers(r, "f"), _numbers(r, "i")
    truths = _flags(r, r.unpack("i"))
    names = dict(_list(r, lambda: (r.unpack("I"), r.string())))
    clips = _list(r, lambda: ugui.pointer(r))
    if len(machines) != 1:
        raise ValueError("nieobsługiwana animacja: %d warstw" % len(machines))
    states, anywhere, selectors, first = machines[0]

    def way(to):                                # 30000: the entry of the machine, which leads to the first state here
        if to >= 30000:
            to = first
        return to

    def transition(t):
        to, length, offset, end, fixed, conditions, again = t
        return [way(to)] + ugui.shorter((length, offset, end)) + [int(fixed), [[mode, names[event], ugui.shorter(value)] for mode, event, value in conditions], again]

    out = {"p": {names[key]: [kind, ugui.shorter({1: reals, 3: wholes}.get(kind, truths)[at])] for key, kind, at in values}, "d": first, "any": [transition(t) for t in anywhere],
           "s": [{"n": names[name], "c": -1 if clip == 0xFFFFFFFF else clip, "v": ugui.shorter(abs(speed)), "keep": int(speed < 0), "t": [transition(t) for t in transitions], **({"by": names[by]} if by else {})} for name, clip, speed, transitions, by in states]}
    return out, clips


def _place(r):
    r.unpack("10f")


def clip(r, ways, older=False):
    """ways: checksum -> way of an object below the animator; older: before Unity 2018.3"""
    r.string()
    _flags(r, 3)
    if any(r.unpack("i") for _ in range(7)):
        raise ValueError("nieobsługiwana animacja: stary zapis")
    r.unpack("fi6fI")
    _place(r), r.unpack("7f"), _list(r, lambda: (_place(r), r.unpack("6f")))
    for _ in range(2):
        _place(r), _numbers(r, "f"), r.unpack("4f")
    _numbers(r, "f"), _list(r, lambda: r.unpack("3f"))
    for _ in range(4):
        _place(r)
    r.unpack("3f")
    stream, streamed = _numbers(r, "I"), r.unpack("I")
    frames, dense, rate, begin = r.unpack("iIff")
    samples, constant = _numbers(r, "f"), _numbers(r, "f")
    if older:
        _list(r, lambda: r.unpack("3I"))
    start, stop = r.unpack("2f")
    r.unpack("4f")
    _numbers(r, "i"), _list(r, lambda: r.unpack("2f")), _numbers(r, "f")
    repeats = _flags(r, 11)[1]
    bindings = _list(r, lambda: (r.unpack("2I"), ugui.pointer(r), r.unpack("i"), r.unpack("2B"), r.align()))
    pictures = _list(r, lambda: ugui.pointer(r))
    if not older:
        _flags(r, 2)
    events = _list(r, lambda: (r.unpack("f"), r.string(), r.string(), ugui.pointer(r), r.unpack("f"), r.unpack("i"), r.unpack("i")))

    curves = [[] for _ in range(streamed + dense + len(constant))]
    data, at = struct.pack("<%dI" % len(stream), *stream), 0
    while at < len(data):
        time, count = struct.unpack_from("<fi", data, at)
        at += 8
        for _ in range(count):
            index, *k = struct.unpack_from("<i4f", data, at)
            at += 20
            if time < 1e30:
                curves[index].append([max(time, start) if time > -1e30 else start] + k)
    for i in range(dense):
        v = samples[i::dense]
        curves[streamed + i] = [[begin + n / rate, 0, 0, (v[min(n + 1, frames - 1)] - v[n]) * rate, v[n]] for n in range(frames)]
    for i, v in enumerate(constant):
        curves[streamed + dense + i] = [[start, 0, 0, 0, v]]

    tracks, at = [], 0
    for (path, attribute), _, kind, (_, picture), _ in bindings:
        if kind == 4 and attribute in MOVES:
            name, axes = MOVES[attribute]
            parts = [name + "." + a for a in axes]
        else:
            parts = [PROPERTIES.get(attribute, "")]
        for part in parts:
            keys, last = [], None
            for k in curves[at]:                # the first stands for everything before the clip
                if keys and k[0] <= keys[-1][0]:
                    keys.pop()
                if picture:
                    k = [k[0], 0, 0, 0, k[4]]
                if keys and k[1:] == last and not any(k[1:4]):
                    continue
                keys.append(ugui.shorter(k))
                last = k[1:]
            at += 1
            if part and path in ways:
                tracks.append([ways[path], part, keys])
    return {"l": ugui.shorter(stop - start), "b": ugui.shorter(start), "r": int(repeats), "k": tracks, "e": [[ugui.shorter(e[0]), e[1]] for e in events]}, pictures
