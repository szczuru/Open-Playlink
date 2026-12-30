#!/usr/bin/env python3
"""Składa stronę: python web/build_site.py KATALOG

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
    out.mkdir(parents=True, exist_ok=True)
    for name in PAGE:
        shutil.copy(ROOT / "web" / name, out / name)
    apps = []
    for path in sorted(ROOT.glob("apps/*/app.json")):
        app = json.loads(path.read_text(encoding="utf-8"))
        files = out / "apps" / app["id"]
        (files / "tool").mkdir(parents=True, exist_ok=True)
        app["files"] = []
        # The tool of the app and the files it shares with others, all in one folder.
        sources = sorted((path.parent / app.pop("tool")).glob("*.py")) + [path.parent / name for name in app.pop("shared", [])]
        for source in sources:
            if not source.name.startswith("test_"):
                shutil.copy(source, files / "tool" / source.name)
                app["files"].append(source.name)
        for name, target in app["targets"].items():
            if target:
                source = path.parent / target["runtime"]
                if name == "ios" and not source.exists():       # GitHub had no Mac and there is no older one: shown as planned
                    print("%s: brak programu na iOS" % app["id"])
                    app["targets"][name] = None
                    continue
                target["runtime"] = name + source.suffix
                shutil.copy(source, files / target["runtime"])      # a missing build stops everything
        apps.append(app)
    (out / "apps.json").write_text(json.dumps({"apps": apps}, ensure_ascii=False), encoding="utf-8")
    print("%s: %s" % (out, ", ".join("%s %s" % (a["id"], a["version"]) for a in apps)))


if __name__ == "__main__":
    main()
