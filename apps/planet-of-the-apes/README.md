# Planet of the Apes: Last Frontier (Planeta Małp: Ostatnia granica)

Port telefonicznego pada do gry PlayLink na PS4. Potrzebny jest własny plik APK aplikacji `com.imaginati.potawar` w wersji 1.1.1; z niego
[strona](https://szczuru.github.io/Open-Playlink/dev/) albo skrypt w `byo-apk/` bierze grafiki, układy ekranów, teksty i czcionki.

- [Opis połączenia](docs/PROTOCOL.md)
- `port/core/link.*` – połączenie, `front.*` – ekrany i ich zachowanie, `app.cpp` – ustawienia, przyciski, pomoc
- `port/tests/play.cpp` – przejście przez całą aplikację z udawanym PS4
- `byo-apk/apes_assets.py` – pliki z APK; ekrany są czytane wprost ze sceny Unity (`shared/byo/ugui.py`, `shared/core/ugui.*`)

## Sterowanie

| | |
| --- | --- |
| Dwie odpowiedzi | L / R albo lewo / prawo, w dogrywce przytrzymane |
| Jeden przycisk | zatwierdzenie |
| Pad w menu gry | krzyżak, zatwierdzenie i powrót; L – postacie |
| Menu gry | + / START / MENU |
| Adres PS4 | − / SELECT / VIEW na ekranie tytułowym albo ostatnia pozycja listy konsol |

Wszystko działa też dotykiem. Program zapisuje `log.txt` obok ustawień: przydaje się, gdy coś nie działa.

## Budowanie

```
make -C port/platform/switch        # albo vita, deck, ios
python byo-apk/apes_assets.py build aplikacja.apk --target switch --program port/platform/switch/planet-of-the-apes.nro --out gra.zip
```
