"""APK identity checks: package/version from the binary manifest and a full
cryptographic verification of APK Signature Scheme v2 (standard library only).

A valid signature proves that the file is the publisher's unmodified release.
It cannot prove that the person running this tool obtained it legally.
"""
import hashlib
import struct
import zipfile

PACKAGE = "com.playstation.knowledge"
SIGNER_CERT_SHA256 = "e40eef2863aed5965284184a06de06f7117f4b80452ce3ad0e79423d2b8a1e16"
# Releases whose asset layout this tool was written against.
KNOWN_APKS = {
    "b8382fe09858b5eabf953322ecefd0485db67c15c8e283ef083b89fc0e15892d": "1.5 (10508)",
}

V2_BLOCK_ID = 0x7109871A
CHUNK = 1 << 20
# signature algorithm id -> (hash name, DigestInfo prefix) for RSA PKCS#1 v1.5
RSA_PKCS1 = {
    0x0103: ("sha256", bytes.fromhex("3031300d060960864801650304020105000420")),
    0x0104: ("sha512", bytes.fromhex("3051300d060960864801650304020305000440")),
}


class ApkError(Exception):
    pass


# --- binary AndroidManifest.xml ---------------------------------------------

def _axml_strings(data, off):
    _, head, _, count, _, flags, start, _ = struct.unpack_from("<HHIIIIII", data, off)
    out = []
    for i in range(count):
        p = off + start + struct.unpack_from("<I", data, off + head + 4 * i)[0]
        if flags & 0x100:  # UTF-8: char count, byte count, bytes
            p += 2 if data[p] & 0x80 else 1
            n = data[p]
            p += 1
            if n & 0x80:
                n = ((n & 0x7F) << 8) | data[p]
                p += 1
            out.append(data[p:p + n].decode("utf-8", "replace"))
        else:
            n = struct.unpack_from("<H", data, p)[0]
            p += 2
            if n & 0x8000:
                n = ((n & 0x7FFF) << 16) | struct.unpack_from("<H", data, p)[0]
                p += 2
            out.append(data[p:p + 2 * n].decode("utf-16-le", "replace"))
    return out


def read_manifest(data):
    """Attributes of the <manifest> element of a compiled AndroidManifest.xml."""
    if struct.unpack_from("<HH", data, 0) != (3, 8):
        raise ApkError("AndroidManifest.xml nie jest skompilowanym XML-em Androida")
    off, strings = 8, []
    while off + 8 <= len(data):
        kind, _, size = struct.unpack_from("<HHI", data, off)
        if size < 8:
            break
        if kind == 0x0001:
            strings = _axml_strings(data, off)
        elif kind == 0x0102:  # start element
            name = struct.unpack_from("<i", data, off + 20)[0]
            astart, asize, acount = struct.unpack_from("<HHH", data, off + 24)
            if strings[name] != "manifest":
                raise ApkError("Pierwszy element manifestu to nie <manifest>")
            attrs = {}
            for i in range(acount):
                p = off + 16 + astart + i * asize
                _, aname, raw, _, _, dtype, value = struct.unpack_from("<iiiHBBI", data, p)
                attrs[strings[aname]] = strings[raw] if raw >= 0 else (
                    strings[value] if dtype == 3 else value)
            return attrs
        off += size
    raise ApkError("Brak elementu <manifest>")


# --- APK Signature Scheme v2 -------------------------------------------------

def _lp(buf, p):
    n = struct.unpack_from("<I", buf, p)[0]
    if p + 4 + n > len(buf):
        raise ApkError("Uszkodzony blok podpisu")
    return buf[p + 4:p + 4 + n], p + 4 + n


def _lp_list(buf):
    out, p = [], 0
    while p < len(buf):
        item, p = _lp(buf, p)
        out.append(item)
    return out


def _der(buf, p):
    """(tag, content start, content end) of one DER element."""
    tag, n = buf[p], buf[p + 1]
    p += 2
    if n & 0x80:
        k = n & 0x7F
        n = int.from_bytes(buf[p:p + k], "big")
        p += k
    return tag, p, p + n


def _rsa_key(spki):
    _, p, _ = _der(spki, 0)          # SubjectPublicKeyInfo
    _, _, alg_end = _der(spki, p)    # AlgorithmIdentifier
    tag, p, _ = _der(spki, alg_end)  # BIT STRING
    if tag != 3:
        raise ApkError("Nieobsługiwany klucz publiczny")
    _, p, _ = _der(spki, p + 1)      # RSAPublicKey
    _, a, b = _der(spki, p)
    _, c, d = _der(spki, b)
    return int.from_bytes(spki[a:b], "big"), int.from_bytes(spki[c:d], "big")


def _rsa_verify(spki, algorithm, signature, message):
    name, prefix = RSA_PKCS1[algorithm]
    n, e = _rsa_key(spki)
    k = (n.bit_length() + 7) // 8
    tail = prefix + hashlib.new(name, message).digest()
    expected = b"\0\x01" + b"\xff" * (k - len(tail) - 3) + b"\0" + tail
    return len(signature) == k and \
        pow(int.from_bytes(signature, "big"), e, n).to_bytes(k, "big") == expected


def _content_digest(apk, block_start, cd_start, eocd_start, name):
    eocd = bytearray(apk[eocd_start:])
    struct.pack_into("<I", eocd, 16, block_start)
    chunks = []
    for part in (memoryview(apk)[:block_start], memoryview(apk)[cd_start:eocd_start], bytes(eocd)):
        for p in range(0, len(part), CHUNK):
            c = part[p:p + CHUNK]
            h = hashlib.new(name, b"\xa5" + struct.pack("<I", len(c)))
            h.update(c)
            chunks.append(h.digest())
    return hashlib.new(name, b"\x5a" + struct.pack("<I", len(chunks)) + b"".join(chunks)).digest()


def verify_v2(apk):
    """Verifies the v2 signature over the whole file; returns the certificate SHA-256."""
    eocd = apk.rfind(b"PK\x05\x06", max(0, len(apk) - 65557))
    if eocd < 0:
        raise ApkError("To nie jest plik ZIP/APK")
    cd = struct.unpack_from("<I", apk, eocd + 16)[0]
    if apk[cd - 16:cd] != b"APK Sig Block 42":
        raise ApkError("Brak bloku podpisu APK (plik przepakowany?)")
    size = struct.unpack_from("<Q", apk, cd - 24)[0]
    start = cd - size - 8
    if start < 0 or struct.unpack_from("<Q", apk, start)[0] != size:
        raise ApkError("Uszkodzony blok podpisu")
    p, block = start + 8, None
    while p < cd - 24:
        n, ident = struct.unpack_from("<QI", apk, p)
        if ident == V2_BLOCK_ID:
            block = apk[p + 12:p + 8 + n]
        p += 8 + n
    if block is None:
        raise ApkError("Brak podpisu w schemacie v2")

    signers = _lp_list(_lp(block, 0)[0])
    if len(signers) != 1:
        raise ApkError("Oczekiwano jednego podpisującego, jest %d" % len(signers))
    signed, p = _lp(signers[0], 0)
    signatures, p = _lp(signers[0], p)
    spki, _ = _lp(signers[0], p)
    digests, p = _lp(signed, 0)
    certs, _ = _lp(signed, p)
    cert = _lp_list(certs)[0]
    if spki not in cert:
        raise ApkError("Klucz publiczny nie pochodzi z certyfikatu")

    usable = [(struct.unpack_from("<I", s)[0], _lp(s, 4)[0]) for s in _lp_list(signatures)]
    usable = [u for u in usable if u[0] in RSA_PKCS1]
    if not usable:
        raise ApkError("Nieobsługiwany algorytm podpisu")
    declared = {struct.unpack_from("<I", d)[0]: _lp(d, 4)[0] for d in _lp_list(digests)}
    for algorithm, signature in usable:
        if not _rsa_verify(spki, algorithm, signature, signed):
            raise ApkError("Podpis APK jest nieprawidłowy")
        if _content_digest(apk, start, cd, eocd, RSA_PKCS1[algorithm][0]) != declared.get(algorithm):
            raise ApkError("Zawartość APK nie zgadza się z podpisem (plik zmodyfikowany)")
    return hashlib.sha256(cert).hexdigest()


def verify(path):
    """Full check. Returns a dict describing the APK or raises ApkError."""
    with open(path, "rb") as f:
        apk = f.read()
    cert = verify_v2(apk)
    if cert != SIGNER_CERT_SHA256:
        raise ApkError("APK podpisany innym certyfikatem niż oryginalny wydawca: " + cert)
    try:
        with zipfile.ZipFile(path) as z:
            names = z.namelist()
            manifest = read_manifest(z.read("AndroidManifest.xml"))
    except (zipfile.BadZipFile, KeyError, struct.error, IndexError) as e:
        raise ApkError("Nie można odczytać APK: %s" % e)
    if len(names) != len(set(names)):
        raise ApkError("APK zawiera zduplikowane wpisy")
    if manifest.get("package") != PACKAGE:
        raise ApkError("To inna aplikacja: %s" % manifest.get("package"))
    digest = hashlib.sha256(apk).hexdigest()
    return {
        "package": manifest["package"],
        "versionName": str(manifest.get("versionName")),
        "versionCode": manifest.get("versionCode"),
        "sha256": digest,
        "certSha256": cert,
        "known": digest in KNOWN_APKS,
    }
