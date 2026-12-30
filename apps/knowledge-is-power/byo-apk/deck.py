"""Puts the program for the Steam Deck (Linux), the assets and the icon into one ZIP file."""
import io
import zipfile

README = """%(title)s - Steam Deck

PL
1. Rozpakuj ten folder w trybie pulpitu, np. do katalogu domowego.
2. Kliknij plik "%(program)s" prawym przyciskiem i wybierz "Add to Steam" ("Dodaj do Steam").
   Gdyby się nie uruchamiał: Właściwości -> Uprawnienia -> zaznacz, że jest wykonywalny.
3. Wróć do trybu gry i uruchom go z biblioteki, z działu "Spoza Steam".
4. Połącz Decka i PS4 z tą samą siecią i uruchom grę na PS4.
Ustawienia i log.txt: ~/.local/share/Open-Playlink/%(folder)s/

EN
1. Unpack this folder in Desktop Mode, for example to your home folder.
2. Right-click the file "%(program)s" and choose "Add to Steam".
   If it does not start: Properties -> Permissions -> tick that it is executable.
3. Return to Gaming Mode and start it from the library, under "Non-Steam".
4. Connect the Deck and the PS4 to the same network and start the game on the PS4.
Settings and log.txt: ~/.local/share/Open-Playlink/%(folder)s/

Pliki z gry pochodzą z Twojego APK. Nie udostępniaj tego folderu.
The files of the game come from your own APK. Do not share this folder.
"""


def pack(program, picture, assets, name, settings):
    """`name` of the folder and of the program, which Steam shows; `assets` are (relative path, bytes); `settings`: folder of the saved ones."""
    if program[:4] != b"\x7fELF":
        raise ValueError("to nie jest program na Linuksa")
    from PIL import Image
    icon = io.BytesIO()
    Image.open(io.BytesIO(picture)).convert("RGBA").resize((256, 256), Image.LANCZOS).save(icon, "PNG")
    readme = README % {"title": name, "program": name, "folder": settings}
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w") as z:
        def put(path, data, mode=0o644, how=zipfile.ZIP_STORED):
            item = zipfile.ZipInfo(name + "/" + path, (2020, 1, 1, 0, 0, 0))
            item.create_system = 3                          # Unix, for the mark of an executable file
            item.external_attr = (0o100000 | mode) << 16
            z.writestr(item, data, how)
        put(name, program, 0o755, zipfile.ZIP_DEFLATED)
        put("README.txt", readme.replace("\n", "\r\n").encode("utf-8"))
        put("icon.png", icon.getvalue())
        for path, data in assets:                           # pictures and sounds are compressed already
            put("data/" + path, data)
    return out.getvalue()
