#!/usr/bin/env python3
"""Składa stronę: python web/build_site.py KATALOG [WERSJA [WERSJA_VITA]]

Vita ma własny zapis wersji (NN.NN), pozostałe platformy używają wspólnego.
Kopiuje pliki strony oraz narzędzie i zbudowane programy każdej aplikacji z apps/*/app.json.
"""
import json
import pathlib
import shutil
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
PAGE = ("index.html", "style.css", "main.js", "worker.js")


def main():
    out = pathlib.Path(sys.argv[1])
    version = sys.argv[2] if len(sys.argv) > 2 else "dev"
    versions = {"vita": sys.argv[3]} if len(sys.argv) > 3 else {}
    out.mkdir(parents=True, exist_ok=True)
    for name in PAGE:
        shutil.copy(ROOT / "web" / name, out / name)
    apps = []
    for path in sorted(ROOT.glob("apps/*/app.json")):
        app = json.loads(path.read_text(encoding="utf-8"))
        files = out / "apps" / app["id"]
        (files / "tool").mkdir(parents=True, exist_ok=True)
        app["files"] = []
        for source in sorted((path.parent / app.pop("tool")).glob("*.py")):
            if not source.name.startswith("test_"):
                shutil.copy(source, files / "tool" / source.name)
                app["files"].append(source.name)
        for name, target in app["targets"].items():
            if target:
                source = path.parent / target["runtime"]
                target["runtime"] = name + source.suffix
                target["version"] = versions.get(name, version)
                shutil.copy(source, files / target["runtime"])      # a missing build stops everything
        apps.append(app)
    (out / "apps.json").write_text(json.dumps({"version": version, "apps": apps}, ensure_ascii=False), encoding="utf-8")
    print("%s: %d aplikacji, wersja %s" % (out, len(apps), version))


if __name__ == "__main__":
    main()
