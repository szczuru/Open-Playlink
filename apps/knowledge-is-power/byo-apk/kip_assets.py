#!/usr/bin/env python3
"""BYO-APK: przygotowuje assety portu z legalnie posiadanego APK użytkownika.

  python kip_assets.py verify  gra.apk
  python kip_assets.py build   gra.apk --program kip.vpk --target vita --out gotowe.vpk
  python kip_assets.py extract gra.apk --out KATALOG [--target switch|vita|ios|deck|n3ds] [--nro kip.nro]

Narzędzie nie zawiera żadnych assetów i nie używa sieci.
"""
import argparse
import hashlib
import io
import json
import os
import re
import sys
import zipfile

import apkverify
import editions

FORMAT = 1
EDITION = editions.KIP          # decades_assets.py chooses the other one


def folder(target):
    """Katalog danych aplikacji względem katalogu wyjściowego: na karcie SD, w ux0: albo w <Documents>."""
    return {"switch": "switch/", "vita": "data/", "ios": "", "deck": "", "n3ds": "3ds/"}[target] + EDITION.program


TARGETS = ("deck", "ios", "n3ds", "switch", "vita")
CAMERAS = ("vita", "ios", "n3ds")       # these can take a photo, so they need what follows the player's face

# Kanał czerwony tekstury pęknięć mówi, przy którym stuknięciu widać daną rysę (cztery poziomy).
CRACK_LEVELS = (84, 139, 214, 255)

HERE = os.path.dirname(os.path.realpath(__file__))
FORBIDDEN = [HERE, os.path.join(os.path.dirname(HERE), "port")]


def inside(path, parent):
    path, parent = os.path.normcase(path), os.path.normcase(parent)
    return path == parent or path.startswith(parent + os.sep)


def check_output(out, root):
    real = os.path.realpath(out)
    for bad in FORBIDDEN:
        if inside(real, os.path.realpath(bad)) or inside(os.path.realpath(root), os.path.realpath(bad)):
            raise apkverify.ApkError("Katalog wyjściowy nie może leżeć w źródłach portu: " + bad)
    if os.path.isdir(root) and os.listdir(root) and not os.path.isfile(os.path.join(root, "manifest.json")):
        raise apkverify.ApkError("Katalog %s istnieje i nie pochodzi z tego narzędzia" % root)


def convert(apk_path, target):
    """Yields (relative path, bytes, role) for every asset the port uses."""
    if target == "n3ds":
        import n3ds
        return n3ds.shrink(assets(apk_path, target))
    return assets(apk_path, target)


def assets(apk_path, target):
    import audio
    import layout as scripts
    import props
    import screens
    import textures
    import unity

    with zipfile.ZipFile(apk_path) as z:
        game = unity.Game(z)
        scene = game.file("sharedassets1.assets")

        rects = unity.read_atlases(scene)
        yield "atlas.json", json.dumps({a: rects[a] for a in EDITION.atlases}, separators=(",", ":")).encode(), "atlas"
        for name in EDITION.atlases:
            yield "atlas/%s.png" % name, to_png(textures, unity, game.named("sharedassets1.assets", unity.TEXTURE, name)), "atlas"
        for name, key in list(EDITION.pictures().items()) + list(EDITION.resources.items()):
            yield "tex/%s.png" % name, to_png(textures, unity, game.resource(key)), "texture"
        for name, obj in EDITION.scene.items():
            yield "tex/%s.png" % name, to_png(textures, unity, game.named("sharedassets1.assets", unity.TEXTURE, obj)), "texture"

        # Układ ekranów i obrazy, których używają tylko one.
        layout = screens.Exporter(game, EDITION)
        yield "ui.json", layout.export(), "layout"
        for name, (file, path_id) in layout.textures.items():
            yield "tex/%s.png" % name, to_png(textures, unity, game.file(file).reader(path_id)), "texture"

        _, w, h, fmt, data = unity.read_texture(game.named("sharedassets1.assets", unity.TEXTURE, "ice_cracks"))
        for i, picture in enumerate(cracks(textures.decode(w, h, fmt, data)), 1):
            yield "tex/crack_%d.png" % i, textures.png(picture), "texture"

        for name, obj in EDITION.fonts.items():
            yield "font/%s.ttf" % name, unity.read_font(game.named("sharedassets0.assets", unity.FONT, obj)), "font"

        for lang in EDITION.languages:
            if "localisation/apptext_%s.loc" % lang not in game.resources:
                continue
            text = unity.read_text(game.resource("localisation/apptext_%s.loc" % lang)).decode("utf-8-sig")
            # Pytania APP… należą do trybu Quick Quiz, którego port nie ma.
            lines = [l.rstrip("\r") for l in text.split("\n")]
            lines = [l for l in lines[1:] if "\t" in l and not re.match(r"APP\d", l)]
            yield "str/%s.tsv" % lang, ("\n".join(lines) + "\n").encode(), "text"
            logo = next((k for k in ("localisedlogoimages/mainlogonoglitter_" + n for n in (lang.replace("-", ""), lang)) if k in game.resources), None)
            if logo:
                try:
                    yield "tex/logo_%s.png" % lang, to_png(textures, unity, game.resource(logo)), "texture"
                except ValueError as e:
                    print("  pominięto logo %s: %s" % (lang, e))

        if target in CAMERAS and EDITION.photo_effects:
            yield from props.export(game, z, textures, scripts.script_names(game))

        facts = unity.read_text(game.named("sharedassets1.assets", unity.TEXT, EDITION.facts)).decode("utf-8-sig")
        ids = [c[1] for c in (l.rstrip("\r").split("\t") for l in facts.split("\n")) if len(c) >= 3]
        yield "facts.txt", ("\n".join(ids) + "\n").encode(), "text"

        headers = audio.SetupHeaders(z.read("lib/arm64-v8a/libunity.so"))
        table = json.loads(unity.read_text(game.resource("audio/sounddata")).decode("utf-8-sig"))
        paths = {s["soundEvent"]: s["soundPath"] for s in table["sounds"]}
        for event in EDITION.sounds:
            key = "audio/sounds/" + paths[EDITION.sound_numbers.get(event, event)].lower()
            # Ścieżka może wskazywać plik albo folder z wariantami losowanymi przy odtwarzaniu.
            clips = [key] if key in game.resources else sorted(k for k in game.resources if k.startswith(key + "/"))
            if not clips:
                raise KeyError(key)
            for i, clip in enumerate(clips, 1):
                source, off, size = unity.read_audio(game.resource(clip))
                bank = game.raw(source.rsplit("/", 1)[-1])[off:off + size]
                yield "snd/%s_%d.ogg" % (event, i), audio.fsb_to_ogg(bank, headers), "sound"


def cracks(rgba):
    """White pictures of the ice after 1-4 taps."""
    for level in CRACK_LEVELS:
        out = rgba.copy()
        out[..., :3] = 255
        out[..., 3] = out[..., 3] * (rgba[..., 0] <= level)
        yield out


def to_png(textures, unity, reader):
    _, w, h, fmt, data = unity.read_texture(reader)
    return textures.png(textures.decode(w, h, fmt, data))


def describe(info):
    print("Pakiet:      %(package)s\nWersja:      %(versionName)s (%(versionCode)s)\nSHA-256:     %(sha256)s\n"
          "Certyfikat:  %(certSha256)s\nPodpis:      prawidłowy (v2, cały plik)" % info)
    print("Wydanie:     " + ("znane, obsługiwane" if info["known"] else "NIEZNANE, układ assetów może się różnić"))


def manifest_of(entries, target, info):
    files = [{"path": rel, "size": len(data), "sha256": hashlib.sha256(data).hexdigest(), "role": role} for rel, data, role in entries]
    return json.dumps({"format": FORMAT, "target": target, "apkSha256": info["sha256"], "apkVersion": info["versionName"], "files": files},
                      indent=1).encode()


def program_with_icon(apk_path, program):
    """The Switch program (NRO) with the icon of the user's own APK."""
    import nro
    with zipfile.ZipFile(apk_path) as z:
        return nro.with_icon(program, nro.jpeg(z.read(EDITION.icon)))


def build(apk_path, target, program, progress=None):
    """The finished package (bytes) with the program and the assets: a ZIP for the
    SD card of the Switch or the New 3DS, a VPK for the Vita, an IPA for iOS or a ZIP for the Steam Deck. Used by the web page."""
    if target not in TARGETS:
        raise ValueError("brak portu na to urządzenie: " + target)
    info = apkverify.verify(apk_path, EDITION)
    if not info["known"]:
        raise apkverify.ApkError("Nieznane wydanie aplikacji: %s" % info["versionName"])
    entries = []
    for entry in convert(apk_path, target):
        entries.append(entry)
        if progress:
            progress(len(entries))
    manifest = manifest_of(entries, target, info)
    if target == "n3ds":
        import n3ds
        with zipfile.ZipFile(apk_path) as z:
            program = n3ds.with_artwork(program, z.read(EDITION.icon), EDITION.titles_3ds)
        out, root = io.BytesIO(), folder(target)
        with zipfile.ZipFile(out, "w", zipfile.ZIP_STORED) as z:
            z.writestr("%s/%s.3dsx" % (root, EDITION.program), program)
            z.writestr(root + "/assets.pak", n3ds.archive([(rel, data) for rel, data, _ in entries] + [("manifest.json", manifest)]))
        return out.getvalue()
    if target != "switch":
        import deck
        import ipa
        import vpk
        with zipfile.ZipFile(apk_path) as z:
            icon = z.read(EDITION.icon)
        files = [(rel, data) for rel, data, _ in entries] + [("manifest.json", manifest)]
        if target == "deck":
            return deck.pack(program, icon, files, EDITION.title, EDITION.program)
        return vpk.pack(program, icon, files, EDITION.program, EDITION.titles) if target == "vita" else ipa.pack(program, icon, files, EDITION.program)
    root = folder(target)
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w", zipfile.ZIP_STORED) as z:     # pictures and sounds are compressed already
        z.writestr("%s/%s.nro" % (root, EDITION.program), program_with_icon(apk_path, program))
        for rel, data, _ in entries:
            z.writestr(root + "/" + rel, data)
        z.writestr(root + "/manifest.json", manifest)
    return out.getvalue()


def extract(args, info):
    if not info["known"] and not args.allow_unknown_version:
        raise apkverify.ApkError("Nieznane wydanie. Aby spróbować mimo to, dodaj --allow-unknown-version")
    if args.nro and args.target != "switch":
        raise apkverify.ApkError("--nro dotyczy tylko Switcha")
    program = None
    if args.nro:
        with open(args.nro, "rb") as f:
            program = program_with_icon(args.apk, f.read())
    root = os.path.join(args.out, *folder(args.target).split("/"))
    check_output(args.out, root)
    old = []
    try:
        with open(os.path.join(root, "manifest.json"), encoding="utf-8") as f:
            old = [e["path"] for e in json.load(f)["files"]]
    except (OSError, ValueError, KeyError, TypeError):
        pass
    # Najpierw cała konwersja w pamięci: błąd nie zostawia połowicznego katalogu.
    entries = list(convert(args.apk, args.target))
    for rel, data, _ in entries:
        path = os.path.join(root, *rel.split("/"))
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(data)
    # Usuń tylko pliki zapisane przez wcześniejsze uruchomienie tego narzędzia.
    current = {rel for rel, _, _ in entries}
    for rel in old:
        path = os.path.realpath(os.path.join(root, *rel.split("/")))
        if rel not in current and inside(path, os.path.realpath(root)) and os.path.isfile(path):
            os.remove(path)
    with open(os.path.join(root, "manifest.json"), "wb") as f:
        f.write(manifest_of(entries, args.target, info))
    if program:
        with open(os.path.join(root, EDITION.program + ".nro"), "wb") as f:
            f.write(program)
        print("Zapisano program z ikoną: %s" % os.path.join(root, EDITION.program + ".nro"))
    print("Zapisano %d plików (%.1f MB) do %s" % (len(entries), sum(len(d) for _, d, _ in entries) / 1e6, root))


def main():
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="command", required=True)
    v = sub.add_parser("verify", help="sprawdź podpis, pakiet i wersję")
    v.add_argument("apk")
    x = sub.add_parser("extract", help="sprawdź APK i przygotuj assety")
    x.add_argument("apk")
    x.add_argument("--out", required=True, help="katalog wyjściowy, np. karta SD lub pusty folder")
    x.add_argument("--target", choices=sorted(TARGETS), default="switch")
    x.add_argument("--nro", help="program na Switcha; zostanie zapisany obok assetów z ikoną z APK")
    x.add_argument("--allow-unknown-version", action="store_true",
                   help="przyjmij inne wydanie z prawidłowym podpisem wydawcy")
    b = sub.add_parser("build", help="złóż gotową paczkę: program, ikona i assety w jednym pliku")
    b.add_argument("apk")
    b.add_argument("--program", required=True, help="zbudowany program z port/platform/")
    b.add_argument("--out", required=True, help="plik wynikowy: ZIP na kartę SD (Switch, New 3DS) lub dla Steam Decka, VPK (Vita) albo IPA (iOS)")
    b.add_argument("--target", choices=sorted(TARGETS), default="switch")
    args = ap.parse_args()
    try:
        info = apkverify.verify(args.apk, EDITION)
        describe(info)
        if args.command == "extract":
            extract(args, info)
        elif args.command == "build":
            with open(args.program, "rb") as f:
                program = f.read()
            package = build(args.apk, args.target, program)
            with open(args.out, "wb") as f:
                f.write(package)
            print("Zapisano %s (%.1f MB)" % (args.out, len(package) / 1e6))
    except (apkverify.ApkError, OSError) as e:
        print("Błąd: %s" % e, file=sys.stderr)
        return 1
    except ModuleNotFoundError as e:
        print("Błąd: brak modułu %s (pip install -r requirements.txt)" % e.name, file=sys.stderr)
        return 1
    except (KeyError, ValueError) as e:
        print("Błąd: APK ma nieoczekiwany układ assetów: %s" % e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
