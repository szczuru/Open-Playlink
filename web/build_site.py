#!/usr/bin/env python3
"""Składa stronę.

    python web/build_site.py KATALOG [--branch dev]     strona z apps/*/app.json: pliki, narzędzia i zbudowane programy
    python web/build_site.py --copy ADRES KATALOG       przepisuje stronę, która już działa pod adresem

GitHub Pages ma jedną stronę na repozytorium i zawsze podmienia ją całą. Dlatego publikacja z `main` (katalog główny)
przepisuje działającą część `dev/`, a publikacja z `dev` przepisuje resztę.
"""
import argparse
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import time
import urllib.error
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent
PAGE = ("index.html", "style.css", "main.js", "worker.js")


def commit():
    r = subprocess.run(["git", "rev-parse", "--short=7", "HEAD"], cwd=ROOT, capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else ""


def build(out, branch):
    out.mkdir(parents=True, exist_ok=True)
    stamp = commit()
    for name in PAGE:
        text = (ROOT / "web" / name).read_text(encoding="utf-8")
        if name == "index.html":        # a new version must not meet old files that the browser has kept
            text = re.sub(r'"(style\.css|main\.js)"', r'"\1?v=%s"' % stamp, text)
            if branch != "main":
                text = text.replace("<title>Open-Playlink", '<meta name="robots" content="noindex">\n<title>[%s] Open-Playlink' % branch, 1)
        (out / name).write_text(text, encoding="utf-8", newline="\n")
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
                target["runtime"] = name                    # no suffix: download managers would take a .vpk away from the page
                shutil.copy(source, files / target["runtime"])      # a missing build stops everything
        apps.append(app)
    site = {"branch": branch, "commit": stamp, "date": time.strftime("%Y-%m-%d"), "page": list(PAGE), "apps": apps}
    (out / "apps.json").write_text(json.dumps(site, ensure_ascii=False), encoding="utf-8")
    print("%s: %s" % (out, ", ".join("%s %s" % (a["id"], a["version"]) for a in apps)))


def fetch(url):
    for attempt in range(4):
        try:
            # The number makes every address new, so that no copy on the way answers.
            with urllib.request.urlopen("%s?copy=%s" % (url, os.environ.get("GITHUB_RUN_ID", "") + str(time.time_ns())), timeout=60) as r:
                return r.read()
        except urllib.error.HTTPError as e:
            if e.code == 404:
                return None
            if attempt == 3:
                raise
        except OSError:
            if attempt == 3:
                raise
        time.sleep(3 * (attempt + 1))


def copy(url, out):
    """Everything the live page at this address is made of. False when there is none."""
    url = url.rstrip("/") + "/"
    listed = fetch(url + "apps.json")
    if listed is None:
        return False
    site = json.loads(listed)
    names = list(site.get("page", PAGE))
    for app in site["apps"]:
        folder = "apps/%s/" % app["id"]
        names += [folder + "tool/" + f for f in app["files"]] + [folder + t["runtime"] for t in app["targets"].values() if t]
    out = out.resolve()
    for name in names:
        path = (out / name).resolve()
        if out not in path.parents:
            sys.exit("zła nazwa pliku: " + name)
        data = fetch(url + name)
        if data is None:                # better no publication than half a page
            sys.exit("na działającej stronie brakuje pliku " + name)
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    (out / "apps.json").write_bytes(listed)
    print("%s: przepisane %d plików z %s" % (out, len(names) + 1, url))
    return True


def main():
    for stream in (sys.stdout, sys.stderr):
        stream.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out", type=pathlib.Path)
    ap.add_argument("--branch", default="main")
    ap.add_argument("--copy", metavar="ADRES")
    ap.add_argument("--optional", action="store_true", help="z --copy: strony może jeszcze nie być")
    args = ap.parse_args()
    if not args.copy:
        build(args.out, args.branch)
    elif not copy(args.copy, args.out):
        if not args.optional:
            sys.exit("nie ma strony pod adresem " + args.copy)
        print("nie ma jeszcze strony pod adresem " + args.copy)


if __name__ == "__main__":
    main()
