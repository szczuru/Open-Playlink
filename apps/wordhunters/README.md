# Wordhunters / Łowcy słów

Port telefonicznego pada do gry PlayLink na PS4. Potrzebny jest własny plik APK aplikacji `com.thumbfood.wordhunters` w wersji 4.50.7, prosto ze sklepu; z niego
[strona](https://szczuru.github.io/Open-Playlink/dev/) albo skrypt w `byo-apk/` bierze grafiki, ekrany, teksty, słowniki, dźwięki i czcionki.

- [Opis połączenia](docs/PROTOCOL.md)
- `port/core/link.*` – szukanie PS4 i połączenie, `game.*` – ekrany i rozmowa z PS4, `menus.cpp` – od menu do paszportu, `rounds.cpp` – rundy, `solo.cpp` – gry dla jednej osoby
- `patterns.*` – układanki: litery, plansze, szyfr, taśma, pary, `kit.*` – obiekty, animacje i sterowanie
- `port/tests/play.cpp` – przejście przez całą aplikację z udawanym PS4
- `byo-apk/polish.json` – teksty, których w oryginale brakuje po polsku. Narzędzie samo dokłada je do paczki, także w napisach na kartach i pocztówkach (`postcards.py`)

Zagadki są w języku ustawionym w grze na PS4. Oryginał nie ma polskich ani rosyjskich zagadek, więc trening dla jednej osoby jest po polsku opisany, ale słowa są angielskie.

## Sterowanie

Wszystko działa dotykiem, tak jak w telefonie. Przyciskami:

| | |
| --- | --- |
| Krzyżak albo lewa gałka | wybór, a z podniesioną literą jej miejsce; w szyfrze obrót tarczy |
| Zatwierdzenie (A / ✕) | litera na pierwsze wolne miejsce i z powrotem; tam, gdzie trzeba wybrać miejsce, podniesienie i położenie; na planszy litera po literze, a ostatnia drugi raz kończy słowo |
| Y / □ / X | gotowe |
| L albo R, przytrzymane | podgląd tajnego słowa |
| Powrót (B / ○) | odłożenie litery; przytrzymany – wyjście z gry |
| − / SELECT / VIEW | adres PS4 w menu, klawiatura systemowa przy wpisywaniu imienia |

Zdjęcie do paszportu robi przednia kamera (PS Vita, iOS). Na konsoli bez kamery można położyć w folderze ustawień plik `photo.jpg` albo `photo.png`;
bez niego gra dostaje obrazek z paszportu z APK.

Program zapisuje `log.txt` obok ustawień: przydaje się, gdy coś nie działa.

## Budowanie

```
make -C port/platform/switch        # albo vita, deck, ios
python byo-apk/wordhunters_assets.py build aplikacja.apk --target switch --program port/platform/switch/wordhunters.nro --out gra.zip
```
