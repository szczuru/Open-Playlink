"""Lossless repack of single-sample FSB5/Vorbis banks into Ogg Vorbis.

FSB5 drops the Vorbis setup header and stores only its CRC32. The headers
themselves are in the Unity player library of the same APK, so nothing has to
be shipped with this tool.
"""
import struct
import zlib

RATES = {1: 8000, 2: 11000, 3: 11025, 4: 16000, 5: 22050, 6: 24000, 7: 32000, 8: 44100, 9: 48000}
BLOCKS = (256, 2048)


class SetupHeaders:
    """Table entry: u64 data, u32 size, u32 crc, u64 base, u32 offset, u32 length (both u64 are u32 in a library of 32 bits).
    With a base header, `data` replaces `length` bytes at `offset` of the base."""

    def __init__(self, library):
        self.lib, self.cache = library, {}

    def get(self, crc):
        if crc not in self.cache:
            self.cache[crc] = self._find(crc)
        return self.cache[crc]

    def _find(self, crc):
        lib, key, p = self.lib, struct.pack("<I", crc), -1
        while True:
            p = lib.find(key, p + 1)
            if p < 0:
                raise ValueError("brak nagłówka Vorbis %08x w libunity.so" % crc)
            if p < 12 or p + 20 > len(lib):
                continue
            if lib[4] == 1:
                data, size, _, base, off, length = struct.unpack_from("<6I", lib, p - 8)
            else:
                data, size, _, base, off, length = struct.unpack_from("<QIIQII", lib, p - 12)
            if not 16 < size < 65536 or data + size > len(lib) + 65536:
                continue
            if base:
                out = bytearray(lib[base:base + size])
                if len(out) != size or off + length > size:
                    continue
                out[off:off + length] = lib[data:data + length]
            else:
                out = lib[data:data + size]
            if zlib.crc32(bytes(out)) == crc:
                return bytes(out)


def _mode_flags(setup):
    """Block flag of every mode. Modes are last in the header, so read it backwards."""
    value = int.from_bytes(setup, "little")
    top = value.bit_length() - 1  # framing bit

    def bits(at, n):
        return (value >> at) & ((1 << n) - 1)

    flags, p = [], top
    while p >= 47 and len(flags) < 64:
        p -= 41  # blockflag:1 windowtype:16 transformtype:16 mapping:8
        if bits(p + 1, 32) != 0:
            break
        flags.insert(0, bits(p, 1))
        if bits(p - 6, 6) + 1 == len(flags):
            best = list(flags)
            if len(flags) >= 2 or bits(p - 6, 6) == 0:
                return best
    raise ValueError("nie rozpoznano trybów Vorbis")


_CRC = []
for _i in range(256):
    _c = _i << 24
    for _ in range(8):
        _c = ((_c << 1) ^ 0x04C11DB7 if _c & 0x80000000 else _c << 1) & 0xFFFFFFFF
    _CRC.append(_c)


def _page(packets, granule, serial, seq, flags):
    lacing = b"".join(b"\xff" * (len(p) // 255) + bytes([len(p) % 255]) for p in packets)
    head = struct.pack("<4sBBqIII", b"OggS", 0, flags, granule, serial, seq, 0) + bytes([len(lacing)]) + lacing
    page = bytearray(head + b"".join(packets))
    crc = 0
    for b in page:
        crc = ((crc << 8) & 0xFFFFFFFF) ^ _CRC[(crc >> 24) ^ b]
    struct.pack_into("<I", page, 22, crc)
    return bytes(page)


def fsb_to_ogg(bank, headers):
    magic, version, count, head_size, name_size, data_size, mode = struct.unpack_from("<4s6I", bank, 0)
    if magic != b"FSB5" or count != 1 or mode != 15:
        raise ValueError("oczekiwano pojedynczej próbki FSB5/Vorbis")
    p = 60 if version else 64
    base = p + head_size + name_size
    bits = struct.unpack_from("<Q", bank, p)[0]
    p += 8
    more, rate, channels = bits & 1, RATES[(bits >> 1) & 15], ((bits >> 5) & 1) + 1
    offset, samples = ((bits >> 6) & 0xFFFFFFF) * 16, bits >> 34
    crc = None
    while more:
        chunk = struct.unpack_from("<I", bank, p)[0]
        p += 4
        more, size, kind = chunk & 1, (chunk >> 1) & 0xFFFFFF, chunk >> 25
        if kind == 1:
            channels = bank[p]
        elif kind == 2:
            rate = struct.unpack_from("<I", bank, p)[0]
        elif kind == 11:
            crc = struct.unpack_from("<I", bank, p)[0]
        p += size
    setup = headers.get(crc)
    modes = _mode_flags(setup)
    mode_bits = (len(modes) - 1).bit_length()

    ident = b"\x01vorbis" + struct.pack("<IBIiiiBB", 0, channels, rate, 0, 0, 0, 0xB8, 1)
    vendor = b"byo-apk"
    comment = b"\x03vorbis" + struct.pack("<I", len(vendor)) + vendor + struct.pack("<IB", 0, 1)

    packets, p, end = [], base + offset, min(len(bank), base + data_size)
    while p + 2 <= end:
        n = struct.unpack_from("<H", bank, p)[0]
        if n == 0 or p + 2 + n > end:
            break
        packets.append(bank[p + 2:p + 2 + n])
        p += 2 + n
    if not packets:
        raise ValueError("pusta próbka")

    pages = [_page([ident], 0, 1, 0, 2)]
    seq = 1
    for body in (comment, setup):
        pages.append(_page([body], 0, 1, seq, 0))
        seq += 1
    granule, previous, batch, segments = 0, 0, [], 0
    for i, packet in enumerate(packets):
        block = BLOCKS[modes[(packet[0] >> 1) & ((1 << mode_bits) - 1)]]
        need = len(packet) // 255 + 1
        if segments + need > 255:
            pages.append(_page(batch, granule, 1, seq, 0))
            seq, batch, segments = seq + 1, [], 0
        if previous:
            granule += (previous + block) // 4
        previous = block
        batch.append(packet)
        segments += need
    pages.append(_page(batch, min(granule, samples), 1, seq, 4))
    return b"".join(pages)


_STEPS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371,
          408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132,
          7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]


def adpcm_to_wav(bank, rate, channels):
    """IMA ADPCM in an FSB5 bank: blocks of 36 bytes for each channel, which begin with a sample and the number of the step."""
    import numpy as np
    magic, version, count, head_size, name_size, data_size, mode = struct.unpack_from("<4s6I", bank, 0)
    if magic != b"FSB5" or count != 1 or mode != 7:
        raise ValueError("oczekiwano pojedynczej próbki FSB5/IMA ADPCM")
    p = 60 if version else 64
    samples = struct.unpack_from("<Q", bank, p)[0] >> 34
    blocks = data_size // (36 * channels)
    a = np.frombuffer(bank, np.uint8, blocks * 36 * channels, p + head_size + name_size).reshape(blocks, 9, channels, 4).transpose(0, 2, 1, 3)
    value = a[:, :, 0, :2].copy().view("<i2")[..., 0].astype(np.int32)
    index = np.minimum(a[:, :, 0, 2].astype(np.int32), 88)
    data = a[:, :, 1:].reshape(blocks, channels, 32)
    steps, change = np.array(_STEPS, np.int32), np.array([-1, -1, -1, -1, 2, 4, 6, 8], np.int32)
    out = np.empty((blocks, 64, channels), "<i2")
    for i in range(64):
        out[:, i] = value
        code = (data[:, :, i // 2] >> (4 * (i & 1)) & 15).astype(np.int32)
        step = steps[index]
        move = (step >> 3) + (step >> 2) * (code & 1) + (step >> 1) * (code >> 1 & 1) + step * (code >> 2 & 1)
        value = np.clip(value + np.where(code & 8, -move, move), -32768, 32767)
        index = np.clip(index + change[code & 7], 0, 88)
    body = out.reshape(-1, channels)[:samples].tobytes()
    return struct.pack("<4sI8sIHHIIHH4sI", b"RIFF", 36 + len(body), b"WAVEfmt ", 16, 1, channels, rate, rate * channels * 2, channels * 2, 16, b"data", len(body)) + body
