"""APK identity checks: package/version from the binary manifest and a full
cryptographic verification of its signature, scheme v2 or the older v1 (standard library only).

A valid signature proves that the file is the publisher's unmodified release.
It cannot prove that the person running this tool obtained it legally.
"""
import base64
import hashlib
import re
import struct
import zipfile

V2_BLOCK_ID = 0x7109871A
CHUNK = 1 << 20
# signature algorithm id -> (hash name, DigestInfo prefix) for RSA PKCS#1 v1.5
RSA_PKCS1 = {
    0x0103: ("sha256", bytes.fromhex("3031300d060960864801650304020105000420")),
    0x0104: ("sha512", bytes.fromhex("3051300d060960864801650304020305000440")),
}
# The old scheme allows MD5 too; the list of known files (SHA-256) is what decides then.
V1_DIGESTS = {"sha256": RSA_PKCS1[0x0103][1], "sha1": bytes.fromhex("3021300906052b0e03021a05000414"),
              "md5": bytes.fromhex("3020300c06082a864886f70d020505000410")}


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


def _children(buf, p, end):
    while p < end:
        tag, a, b = _der(buf, p)
        yield tag, p, a, b
        p = b


def _sections(text):
    """The parts of a META-INF file: (its bytes, its attributes). Long lines go on after a space."""
    for part in re.findall(rb"(?:[^\r\n]+(?:\r\n|\n|\r))+(?:\r\n|\n|\r)?", text):
        lines = re.sub(rb"(?:\r\n|\n|\r) ", b"", part).decode("utf-8").splitlines()
        yield part, dict(line.split(": ", 1) for line in lines if ": " in line)


def verify_v1(path):
    """Verifies the older signature, of every file in the APK; returns the certificate SHA-256."""
    with zipfile.ZipFile(path) as z:
        names = z.namelist()
        signer, = [n for n in names if re.fullmatch(r"META-INF/[^/]+\.RSA", n)] or [None]
        if signer is None:
            raise ApkError("Brak podpisu APK (plik przepakowany?)")
        p7, sf, manifest = z.read(signer), z.read(signer[:-3] + "SF"), z.read("META-INF/MANIFEST.MF")
        _, a, b = _der(p7, 0)
        content = list(_children(p7, a, b))[1]                      # after the kind of the content
        _, a, b = _der(p7, content[2])                              # SignedData
        parts = list(_children(p7, a, b))
        certs, signers = [x for x in parts if x[0] == 0xA0][0], parts[-1]
        _, at, _, end = next(_children(p7, certs[2], certs[3]))
        cert = p7[at:end]
        _, a, b = _der(cert, 0)
        _, a, b = _der(cert, a)
        fields = [x for x in _children(cert, a, b) if x[0] != 0xA0]
        spki = cert[fields[5][1]:fields[5][3]]
        _, _, a, b = next(_children(p7, signers[2], signers[3]))
        info = list(_children(p7, a, b))
        if any(x[0] == 0xA0 for x in info):
            raise ApkError("Nieobsługiwany rodzaj podpisu")
        signature = [p7[x[2]:x[3]] for x in info if x[0] == 4][0]
        n, e = _rsa_key(spki)
        k = (n.bit_length() + 7) // 8
        plain = pow(int.from_bytes(signature, "big"), e, n).to_bytes(k, "big")
        tails = [b"\0" + prefix + hashlib.new(name, sf).digest() for name, prefix in V1_DIGESTS.items()]
        if plain not in [b"\0\x01" + b"\xff" * (k - 2 - len(tail)) + tail for tail in tails]:
            raise ApkError("Podpis APK jest nieprawidłowy")

        def right(attributes, key, data):
            found = [(name, attributes[label + key]) for name, label in (("sha256", "SHA-256"), ("sha1", "SHA1")) if label + key in attributes]
            return found and all(base64.b64decode(v) == hashlib.new(name, data).digest() for name, v in found)

        if not right(next(_sections(sf))[1], "-Digest-Manifest", manifest):
            raise ApkError("Spis plików APK nie zgadza się z podpisem")
        listed = {attributes["Name"]: attributes for _, attributes in _sections(manifest) if "Name" in attributes}
        for name in names:
            if name.endswith("/") or name.startswith("META-INF/"):
                continue
            if name not in listed or not right(listed[name], "-Digest", z.read(name)):
                raise ApkError("Zawartość APK nie zgadza się z podpisem (plik zmodyfikowany): " + name)
    return hashlib.sha256(cert).hexdigest()


def verify(path, edition):
    """Full check against what `edition` (editions.py) expects. Returns a dict describing the APK or raises ApkError."""
    with open(path, "rb") as f:
        apk = f.read()
    try:
        cert = verify_v1(path) if getattr(edition, "old_signature", False) else verify_v2(apk)
    except (zipfile.BadZipFile, KeyError, struct.error, IndexError, ValueError) as e:
        raise ApkError("Nie można sprawdzić podpisu APK: %s" % e)
    if cert != edition.certificate:
        raise ApkError("APK podpisany innym certyfikatem niż oryginalny wydawca: " + cert)
    try:
        with zipfile.ZipFile(path) as z:
            names = z.namelist()
            manifest = read_manifest(z.read("AndroidManifest.xml"))
    except (zipfile.BadZipFile, KeyError, struct.error, IndexError) as e:
        raise ApkError("Nie można odczytać APK: %s" % e)
    if len(names) != len(set(names)):
        raise ApkError("APK zawiera zduplikowane wpisy")
    if manifest.get("package") != edition.package:
        raise ApkError("To inna aplikacja: %s" % manifest.get("package"))
    digest = hashlib.sha256(apk).hexdigest()
    return {
        "package": manifest["package"],
        "versionName": str(manifest.get("versionName")),
        "versionCode": manifest.get("versionCode"),
        "sha256": digest,
        "certSha256": cert,
        "known": digest in edition.apks,
    }
