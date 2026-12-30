"""Decoders for the texture formats in use (ETC1, ETC2 RGB, ETC2+EAC, raw) and a PNG writer."""
import struct
import zlib

import numpy as np

_MOD = np.array([[2, 8], [5, 17], [9, 29], [13, 42], [18, 60], [24, 80], [33, 106], [47, 183]])
_MOD = np.stack([_MOD[:, 0], _MOD[:, 1], -_MOD[:, 0], -_MOD[:, 1]], 1)
_DIST = np.array([3, 6, 11, 16, 23, 32, 41, 64])
_EAC = np.array([
    [-3, -6, -9, -15, 2, 5, 8, 14], [-3, -7, -10, -13, 2, 6, 9, 12], [-2, -5, -8, -13, 1, 4, 7, 12],
    [-2, -4, -6, -13, 1, 3, 5, 12], [-3, -6, -8, -12, 2, 5, 7, 11], [-3, -7, -9, -11, 2, 6, 8, 10],
    [-4, -7, -8, -11, 3, 6, 7, 10], [-3, -5, -8, -11, 2, 4, 7, 10], [-2, -6, -8, -10, 1, 5, 7, 9],
    [-2, -5, -8, -10, 1, 4, 7, 9], [-2, -4, -8, -10, 1, 3, 7, 9], [-2, -5, -7, -10, 1, 4, 6, 9],
    [-3, -4, -7, -10, 2, 3, 6, 9], [-1, -2, -3, -10, 0, 1, 2, 9], [-4, -6, -8, -9, 3, 5, 7, 8],
    [-3, -5, -7, -9, 2, 4, 6, 8]])
# Texel i of a block is at x = i // 4, y = i % 4 (column order).
_X, _Y = np.arange(16) // 4, np.arange(16) % 4


def _x4(v):
    return v * 17


def _x5(v):
    return (v << 3) | (v >> 2)


def _x6(v):
    return (v << 2) | (v >> 4)


def _x7(v):
    return (v << 1) | (v >> 6)


def _rgb_blocks(blocks, etc2):
    """N 8-byte blocks -> N x 16 x 3 (texels in column order)"""
    v = blocks.reshape(-1, 8).astype(np.int64)
    hi = (v[:, 0] << 24) | (v[:, 1] << 16) | (v[:, 2] << 8) | v[:, 3]
    lo = (v[:, 4] << 24) | (v[:, 5] << 16) | (v[:, 6] << 8) | v[:, 7]

    def bits(word, top, n):
        return (word >> (top - n + 1)) & ((1 << n) - 1)

    i = np.arange(16)
    index = (((lo[:, None] >> (16 + i)) & 1) << 1) | ((lo[:, None] >> i) & 1)
    diff, flip = bits(hi, 1, 1) == 1, bits(hi, 0, 1) == 1

    base5 = np.stack([bits(hi, 31, 5), bits(hi, 23, 5), bits(hi, 15, 5)], 1)
    delta = np.stack([bits(hi, 26, 3), bits(hi, 18, 3), bits(hi, 10, 3)], 1)
    delta = np.where(delta > 3, delta - 8, delta)
    second = base5 + delta
    a4 = np.stack([bits(hi, 31, 4), bits(hi, 23, 4), bits(hi, 15, 4)], 1)
    b4 = np.stack([bits(hi, 27, 4), bits(hi, 19, 4), bits(hi, 11, 4)], 1)
    c1 = np.where(diff[:, None], _x5(base5), _x4(a4))
    c2 = np.where(diff[:, None], _x5(second & 31), _x4(b4))
    half = np.where(flip[:, None], _Y[None] >= 2, _X[None] >= 2)
    table = np.where(half, bits(hi, 4, 3)[:, None], bits(hi, 7, 3)[:, None])
    # index bits (msb, lsb): 0 -> +small, 1 -> +large, 2 -> -small, 3 -> -large
    out = np.where(half[..., None], c2[:, None], c1[:, None]) + _MOD[table, index][..., None]
    if not etc2:
        return np.clip(out, 0, 255)

    bad = (second < 0) | (second > 31)
    t_mode = diff & bad[:, 0]
    h_mode = diff & ~bad[:, 0] & bad[:, 1]
    planar = diff & ~bad[:, 0] & ~bad[:, 1] & bad[:, 2]

    if t_mode.any():
        h, ix = hi[t_mode], index[t_mode]
        a = _x4(np.stack([(bits(h, 28, 2) << 2) | bits(h, 25, 2), bits(h, 23, 4), bits(h, 19, 4)], 1))
        b = _x4(np.stack([bits(h, 15, 4), bits(h, 11, 4), bits(h, 7, 4)], 1))
        d = _DIST[(bits(h, 3, 2) << 1) | bits(h, 0, 1)][:, None]
        paint = np.stack([a, b + d, b, b - d], 1)
        out[t_mode] = np.take_along_axis(paint, ix[..., None], 1)
    if h_mode.any():
        h, ix = hi[h_mode], index[h_mode]
        a = np.stack([bits(h, 30, 4), (bits(h, 26, 3) << 1) | bits(h, 20, 1),
                      (bits(h, 19, 1) << 3) | bits(h, 17, 3)], 1)
        b = np.stack([bits(h, 14, 4), bits(h, 10, 4), bits(h, 6, 4)], 1)
        va, vb = (a[:, 0] << 8 | a[:, 1] << 4 | a[:, 2]), (b[:, 0] << 8 | b[:, 1] << 4 | b[:, 2])
        d = _DIST[(bits(h, 2, 1) << 2) | (bits(h, 0, 1) << 1) | (va >= vb)][:, None]
        a, b = _x4(a), _x4(b)
        paint = np.stack([a + d, a - d, b + d, b - d], 1)
        out[h_mode] = np.take_along_axis(paint, ix[..., None], 1)
    if planar.any():
        h, l = hi[planar], lo[planar]
        o = np.stack([_x6(bits(h, 30, 6)), _x7((bits(h, 24, 1) << 6) | bits(h, 22, 6)),
                      _x6((bits(h, 16, 1) << 5) | (bits(h, 12, 2) << 3) | bits(h, 9, 3))], 1)
        ho = np.stack([_x6((bits(h, 6, 5) << 1) | bits(h, 0, 1)), _x7(bits(l, 31, 7)), _x6(bits(l, 24, 6))], 1)
        ve = np.stack([_x6(bits(l, 18, 6)), _x7(bits(l, 12, 7)), _x6(bits(l, 5, 6))], 1)
        x, y = _X[None, :, None], _Y[None, :, None]
        out[planar] = (x * (ho - o)[:, None] + y * (ve - o)[:, None] + 4 * o[:, None] + 2) >> 2
    return np.clip(out, 0, 255)


def _alpha_blocks(blocks):
    v = blocks.reshape(-1, 8).astype(np.int64)
    word = np.zeros(len(v), np.int64)
    for i in range(2, 8):
        word = (word << 8) | v[:, i]
    index = (word[:, None] >> (45 - 3 * np.arange(16))) & 7
    return np.clip(v[:, 0:1] + _EAC[v[:, 1] & 15][np.arange(len(v))[:, None], index] * (v[:, 1:2] >> 4), 0, 255)


def _untile(texels, w, h):
    bw, bh = (w + 3) // 4, (h + 3) // 4
    c = texels.shape[2]
    # column order: axis 2 is x, axis 3 is y
    img = texels.reshape(bh, bw, 4, 4, c).transpose(0, 3, 1, 2, 4).reshape(bh * 4, bw * 4, c)
    return img[:h, :w]


def decode(w, h, fmt, data):
    """Top-down uint8 image; 2 channels (white + alpha), 3 or 4."""
    raw = np.frombuffer(data, np.uint8)
    n = ((w + 3) // 4) * ((h + 3) // 4)
    if fmt == 1:
        a = raw[:w * h].reshape(h, w)
        img = np.stack([np.full_like(a, 255), a], 2)
    elif fmt in (3, 4):
        c = fmt
        img = raw[:w * h * c].reshape(h, w, c)
    elif fmt == 5:                              # alpha first
        img = raw[:w * h * 4].reshape(h, w, 4)[..., [1, 2, 3, 0]]
    elif fmt in (2, 7, 13):                     # 16 bits: ARGB 4444, RGB 565, RGBA 4444
        v = np.frombuffer(data, "<u2", w * h).reshape(h, w).astype(np.uint32)
        if fmt == 7:
            img = np.stack([(v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31], 2)
        else:
            img = np.stack([(v >> k & 15) * 17 for k in ((8, 4, 0, 12) if fmt == 2 else (12, 8, 4, 0))], 2)
    elif fmt in (34, 45):
        img = _untile(_rgb_blocks(raw[:n * 8], fmt == 45), w, h)
    elif fmt == 47:
        b = raw[:n * 16].reshape(-1, 16)
        img = _untile(np.concatenate([_rgb_blocks(b[:, 8:], True), _alpha_blocks(b[:, :8])[..., None]], 2), w, h)
    else:
        raise ValueError("nieobsługiwany format tekstury %d" % fmt)
    return img[::-1].astype(np.uint8)  # Unity stores rows bottom-up


def png(img):
    h, w, c = img.shape
    rows = np.zeros((h, w * c + 1), np.uint8)
    rows[:, 1:] = img.reshape(h, -1)

    def chunk(tag, body):
        return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body))

    head = struct.pack(">IIBBBBB", w, h, 8, {2: 4, 3: 2, 4: 6}[c], 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(rows.tobytes(), 6)) + chunk(b"IEND", b"")
