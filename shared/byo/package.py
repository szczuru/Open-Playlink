"""Common part of the BYO-APK tools: checks the user's own files and puts the converted assets into a finished package.

An app describes itself with a `Game`: what it accepts, what the port calls its files, and a function that converts.
The tool contains no assets and does not use the network.
"""
import argparse
import hashlib
import io
import json
import os
import shutil
import sys
import tempfile
import zipfile

import apkverify

TARGETS = ("deck", "ios", "switch", "vita")


class Game:
    program = ""        # name of the program and of its data folder
    title = ""          # name of the program for the Steam Deck, which Steam shows
    package = ""
    certificate = ""
    apks = {}           # SHA-256 -> version, the releases that were studied
    icon = ""           # path in the APK
    titles = {}         # number of a Vita language -> name of the app
    extra = None        # (what it is, SHA-256) of a second file that the app needs, e.g. an OBB
    format = 1

    def convert(self, apk_path, extra_path, target):
        """Yields (relative path, bytes, role) for every asset the port uses."""
        raise NotImplementedError


def _sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while True:
            part = f.read(1 << 20)
            if not part:
                return h.hexdigest()
            h.update(part)


def check(game, apk_path, extra_path=None):
    info = apkverify.verify(apk_path, game)
    if not info["known"]:
        raise apkverify.ApkError("Nieznane wydanie aplikacji: %s / Unknown release" % info["versionName"])
    if game.extra:
        what, digest = game.extra
        if not extra_path:
            raise apkverify.ApkError("Potrzebny jest też %s / %s is needed too" % (what, what))
        if _sha256(extra_path) != digest:
            raise apkverify.ApkError("Inny plik niż oczekiwany %s / Not the expected %s" % (what, what))
    return info


def xapk(path, folder):
    """(APK, OBB or None) out of an XAPK, which is a ZIP with both; (path, None) for a plain APK."""
    with zipfile.ZipFile(path) as z:
        names = z.namelist()
        if "AndroidManifest.xml" in names:
            return path, None
        apks = sorted((n for n in names if n.endswith(".apk") and "/" not in n), key=lambda n: -z.getinfo(n).file_size)
        if not apks:
            raise apkverify.ApkError("To nie jest plik APK / This is not an APK file")
        found = [apks[0]] + [n for n in names if n.startswith("Android/obb/") and os.path.basename(n).startswith("main.") and n.endswith(".obb")][:1]
        out = []
        for name, ours in zip(found, ("app.apk", "extra.obb")):         # the names in the file are not used
            out.append(os.path.join(folder, ours))
            with z.open(name) as source, open(out[-1], "wb") as target:
                shutil.copyfileobj(source, target, 1 << 20)
        return out[0], out[1] if len(out) > 1 else None


def convert(game, info, apk_path, extra_path, target, progress=None):
    entries = []
    for entry in game.convert(apk_path, extra_path, target):
        entries.append(entry)
        if progress:
            progress(len(entries))
    files = [{"path": rel, "size": len(data), "sha256": hashlib.sha256(data).hexdigest(), "role": role} for rel, data, role in entries]
    manifest = json.dumps({"format": game.format, "target": target, "apkSha256": info["sha256"], "apkVersion": info["versionName"], "files": files}, indent=1)
    return [(rel, data) for rel, data, _ in entries] + [("manifest.json", manifest.encode())]


def pack(game, apk_path, files, target, program):
    """The finished package: a ZIP for the SD card of the Switch, a VPK for the Vita, an IPA for iOS or a ZIP for the Steam Deck."""
    with zipfile.ZipFile(apk_path) as z:
        icon = z.read(game.icon)
    if target == "vita":
        import vpk
        return vpk.pack(program, icon, files, game.program, game.titles)
    if target == "ios":
        import ipa
        return ipa.pack(program, icon, files, game.program)
    if target == "deck":
        import deck
        return deck.pack(program, icon, files, game.title, game.program)
    import nro
    root = "switch/" + game.program
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w", zipfile.ZIP_STORED) as z:     # pictures and sounds are compressed already
        z.writestr("%s/%s.nro" % (root, game.program), nro.with_icon(program, nro.jpeg(icon)))
        for rel, data in files:
            z.writestr(root + "/" + rel, data)
    return out.getvalue()


def build(game, apk_path, target, program, progress=None, extra_path=None):
    """Used by the web page and by `build` below."""
    if target not in TARGETS:
        raise ValueError("brak portu na to urządzenie: " + target)
    info = check(game, apk_path, extra_path)
    return pack(game, apk_path, convert(game, info, apk_path, extra_path, target, progress), target, program)


def extract(game, info, args):
    """Writes the assets to an empty folder or over an earlier result of this tool."""
    root = os.path.realpath(args.out)
    if os.path.isdir(root) and os.listdir(root) and not os.path.isfile(os.path.join(root, "manifest.json")):
        raise apkverify.ApkError("Katalog %s istnieje i nie pochodzi z tego narzędzia" % root)
    here = os.path.realpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
    if os.path.normcase(root + os.sep).startswith(os.path.normcase(here + os.sep)) and "out" not in os.path.relpath(root, here).split(os.sep):
        raise apkverify.ApkError("Katalog wyjściowy nie może leżeć w źródłach portu (wyjątek: out/)")
    files = convert(game, info, args.apk, args.extra, args.target)     # everything first: an error leaves no half of a folder
    for rel, data in files:
        path = os.path.join(root, *rel.split("/"))
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(data)
    print("Zapisano %d plików (%.1f MB) do %s" % (len(files), sum(len(d) for _, d in files) / 1e6, root))


def main(game):
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser(description="BYO-APK: przygotowuje assety portu z legalnie posiadanego APK użytkownika.")
    sub = ap.add_subparsers(dest="command", required=True)
    for name, text in (("verify", "sprawdź podpis, pakiet i wersję"), ("extract", "zapisz same assety do katalogu"),
                       ("build", "złóż gotową paczkę: program, ikona i assety w jednym pliku")):
        p = sub.add_parser(name, help=text)
        p.add_argument("apk")
        if game.extra:
            p.add_argument("extra", nargs="?", help=game.extra[0] + "; w XAPK jest już w środku")
        else:
            p.set_defaults(extra=None)
        if name != "verify":
            p.add_argument("--out", required=True)
            p.add_argument("--target", choices=TARGETS, default="switch")
        if name == "build":
            p.add_argument("--program", required=True, help="zbudowany program z port/platform/")
    args = ap.parse_args()
    folder = None
    try:
        if zipfile.is_zipfile(args.apk):
            folder = tempfile.mkdtemp()
            args.apk, inside = xapk(args.apk, folder)
            args.extra = args.extra or inside
        info = check(game, args.apk, args.extra)
        print("Pakiet:   %(package)s\nWersja:   %(versionName)s (%(versionCode)s)\nSHA-256:  %(sha256)s\nPodpis:   prawidłowy" % info)
        if args.command == "extract":
            extract(game, info, args)
        elif args.command == "build":
            with open(args.program, "rb") as f:
                program = f.read()
            package = pack(game, args.apk, convert(game, info, args.apk, args.extra, args.target), args.target, program)
            with open(args.out, "wb") as f:
                f.write(package)
            print("Zapisano %s (%.1f MB)" % (args.out, len(package) / 1e6))
    except (apkverify.ApkError, OSError) as e:
        print("Błąd: %s" % e, file=sys.stderr)
        return 1
    finally:
        if folder:
            shutil.rmtree(folder, ignore_errors=True)
    return 0
