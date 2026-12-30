#!/usr/bin/env python3
"""Test narzędzia na własnym APK: python test_tool.py gra.apk KATALOG_ROBOCZY [decades]

W katalogu roboczym powstają kopie testowe i komplet assetów; można go potem usunąć.
"""
import hashlib
import json
import os
import subprocess
import sys

TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), (sys.argv[3:] or ["kip"])[0] + "_assets.py")
PROGRAM = os.path.basename(TOOL).split("_")[0]


def run(*args):
    env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1", PYTHONIOENCODING="utf-8")
    return subprocess.run([sys.executable, TOOL, *args], capture_output=True, text=True, encoding="utf-8", env=env)


def main():
    apk, work = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    os.makedirs(work, exist_ok=True)
    results = []

    def check(name, ok):
        results.append(ok)
        print("%-52s %s" % (name, "OK" if ok else "BŁĄD"))

    check("oryginalny APK przyjęty", run("verify", apk).returncode == 0)

    broken = os.path.join(work, "zmieniony.apk")
    data = bytearray(open(apk, "rb").read())
    data[len(data) // 2] ^= 1
    open(broken, "wb").write(data)
    check("APK ze zmienionym bajtem odrzucony", run("verify", broken).returncode != 0)
    open(broken, "wb").write(data[: len(data) // 3])
    check("ucięty APK odrzucony", run("verify", broken).returncode != 0)
    os.remove(broken)

    port = os.path.join(os.path.dirname(TOOL), "..", "port", "x")
    check("zapis do katalogu portu odrzucony", run("extract", apk, "--out", port).returncode != 0 and not os.path.exists(port))

    out = os.path.join(work, "karta")
    r = run("extract", apk, "--out", out, "--target", "switch")
    check("wypakowanie", r.returncode == 0)
    if r.returncode:
        print(r.stderr)
    else:
        root = os.path.join(out, "switch", PROGRAM)
        manifest = json.load(open(os.path.join(root, "manifest.json"), encoding="utf-8"))
        good = all(hashlib.sha256(open(os.path.join(root, f["path"]), "rb").read()).hexdigest() == f["sha256"] for f in manifest["files"])
        check("%d plików zgodnych z manifestem" % len(manifest["files"]), good and len(manifest["files"]) > 100)
        other = os.path.join(work, "cudzy", "switch", PROGRAM)
        os.makedirs(other, exist_ok=True)
        open(os.path.join(other, "zdjecie.txt"), "w").write("x")
        r = run("extract", apk, "--out", os.path.join(work, "cudzy"))
        check("cudzy niepusty katalog nietknięty", r.returncode != 0 and os.listdir(other) == ["zdjecie.txt"])
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
