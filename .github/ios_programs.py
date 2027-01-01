#!/usr/bin/env python3
"""Programy na iOS, które raz zbudowane służą do zmiany kodu: Maca z GitHuba często brakuje.

    plan      wypisuje dla GitHuba programy, które trzeba zbudować
    fetch     wkłada gotowe programy na miejsce: dla obecnego kodu, a gdy ich nie ma, ostatnie wydane
    release   dokłada programy dla obecnego kodu do wydania "ios-programs"

Każdy ma w nazwie skrót kodu, z którego powstał. Są w nich tylko programy, bez plików z gier. Wymaga programu gh.
"""
import hashlib
import json
import os
import pathlib
import subprocess
import sys
import tempfile
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
RELEASE = "ios-programs"
KIP = "apps/knowledge-is-power/port"
COMMON = [KIP + "/core", KIP + "/platform/common", KIP + "/third_party"]
NOTES = """Skompilowane programy na iOS, z których strona składa gotowy plik IPA. **Same się nie przydadzą:** nie ma w nich \
grafik, dźwięków ani żadnych innych plików z gier.

Użyj strony i własnego APK: https://szczuru.github.io/Open-Playlink/

*Programs only, without any game files. Use the page above with your own APK.*"""


def own(app):
    return ["apps/%s/port/core" % app, "apps/%s/port/platform/ios" % app, "shared/core", "shared/platform/common", "shared/platform/ios",
            "shared/platform/sources.mk", "apps/%s/app.json" % app] + COMMON


# name: (folder of its Makefile, edition, what it is made of)
PROGRAMS = {
    "kip": (KIP, "", COMMON + [KIP + "/platform/ios", "apps/knowledge-is-power/app.json"]),
    "decades": (KIP, "decades", COMMON + [KIP + "/platform/ios", "apps/knowledge-is-power-decades/app.json"]),
    "hidden-agenda": ("apps/hidden-agenda/port", "", own("hidden-agenda")),
    "ticket-to-ride": ("apps/ticket-to-ride/port", "", own("ticket-to-ride")),
    "planet-of-the-apes": ("apps/planet-of-the-apes/port", "", own("planet-of-the-apes")),
    "frantics": ("apps/frantics/port", "", own("frantics") + ["shared/net"]),
    "wordhunters": ("apps/wordhunters/port", "", own("wordhunters") + ["shared/net"]),
    "chimparty": ("apps/chimparty/port", "", own("chimparty") + ["shared/net"]),
    "melbits-world": ("apps/melbits-world/port", "", own("melbits-world") + ["shared/net"]),
    "erica": ("apps/erica/port", "", own("erica")),
    "uno": ("apps/uno/port", "", own("uno")),
    "thats-you": ("apps/thats-you/port", "", own("thats-you")),
}


def run(*command, check=True):
    r = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, encoding="utf-8")
    if check and r.returncode:
        sys.exit("%s: %s" % (" ".join(command[:4]), r.stderr))
    return r.stdout if not r.returncode else None


def code(name):
    """Skrót wszystkiego, z czego powstaje program."""
    digest = hashlib.sha256()
    for path in PROGRAMS[name][2]:
        if path.endswith("app.json"):           # only the version goes into the program
            digest.update(json.loads((ROOT / path).read_text(encoding="utf-8"))["version"].encode())
            continue
        listed = run("git", "ls-tree", "-r", "HEAD", path)
        if not listed:
            sys.exit("%s: nie ma %s" % (name, path))
        digest.update(listed.encode())
    return digest.hexdigest()[:12]


def artifact(name):
    """Wynik budowania z tego albo wcześniejszego przebiegu."""
    repo = os.environ["GITHUB_REPOSITORY"]
    found = json.loads(run("gh", "api", "repos/%s/actions/artifacts?name=ios-%s-%s&per_page=100" % (repo, name, code(name))))
    for a in found["artifacts"]:
        source = a.get("workflow_run") or {}
        # Anybody can make a pull request that stores a file under this name: only our own branches count.
        ours = source.get("head_repository_id") == source.get("repository_id") and source.get("head_branch") in ("main", "dev")
        if not a["expired"] and (ours or str(source.get("id")) == os.environ.get("GITHUB_RUN_ID")):
            return a["id"]
    return None


def released():
    out = run("gh", "release", "view", RELEASE, "--json", "assets", check=False)
    return json.loads(out)["assets"] if out else []


def present():
    return [n for n in PROGRAMS if (ROOT / PROGRAMS[n][0] / "platform/ios/Makefile").exists()]


def file(name):
    return ROOT / PROGRAMS[name][0] / "platform/ios" / (name + ".ipa")


def plan():
    ready = {a["name"] for a in released()}
    build = [{"name": n, "folder": PROGRAMS[n][0] + "/platform/ios", "edition": PROGRAMS[n][1], "code": code(n)}
             for n in present() if "%s-%s.ipa" % (n, code(n)) not in ready and not artifact(n)]
    print("build=" + json.dumps(build))


def fetch():
    assets = sorted(released(), key=lambda a: a["createdAt"], reverse=True)
    for name in present():
        exact, to = "%s-%s.ipa" % (name, code(name)), file(name)
        to.unlink(missing_ok=True)
        mine = [a["name"] for a in assets if a["name"].rsplit("-", 1)[0] == name]
        made = None if exact in mine else artifact(name)
        if made:
            with tempfile.TemporaryDirectory() as folder:
                packed = pathlib.Path(folder) / "a.zip"
                with packed.open("wb") as f:
                    subprocess.run(["gh", "api", "repos/%s/actions/artifacts/%d/zip" % (os.environ["GITHUB_REPOSITORY"], made)], stdout=f, check=True)
                with zipfile.ZipFile(packed) as z:
                    to.write_bytes(z.read(name + ".ipa"))
            print("%s: zbudowany, %s" % (name, exact))
        elif mine:
            chosen = exact if exact in mine else mine[0]
            run("gh", "release", "download", RELEASE, "--pattern", chosen, "--output", str(to))
            print("%s: z wydania, %s%s" % (name, chosen, "" if chosen == exact else " (STARSZY: nowego nie udało się zbudować)"))
        else:
            print("::warning::%s: nie ma programu na iOS, na stronie będzie w planach" % name)


def release():
    ready = {a["name"] for a in released()}
    for name in present():
        exact, made = "%s-%s.ipa" % (name, code(name)), artifact(name)
        if exact in ready or not made:
            continue
        with tempfile.TemporaryDirectory() as folder:
            path = pathlib.Path(folder) / exact
            path.write_bytes(file(name).read_bytes())
            with zipfile.ZipFile(path) as z:            # programs only
                extra = [n for n in z.namelist() if not n.endswith(("/", ".strings", "Info.plist")) and n.count("/") != 2]
            if extra:
                sys.exit("%s: niespodziewane pliki: %s" % (name, extra))
            if run("gh", "release", "view", RELEASE, check=False) is None:
                run("gh", "release", "create", RELEASE, "--title", "Programy na iOS (bez plików z gier)", "--notes", NOTES,
                    "--target", os.environ["GITHUB_SHA"], "--latest=false")
            run("gh", "release", "upload", RELEASE, str(path))
            print("wydany " + exact)


if __name__ == "__main__":
    {"plan": plan, "fetch": fetch, "release": release}[sys.argv[1]]()
