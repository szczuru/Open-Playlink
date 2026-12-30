# Knowledge is Power: Decades / Wiedza to Potęga: Dekady

Port kontrolera do gry na PS4. Najprościej użyć [strony](https://szczuru.github.io/Open-Playlink/) z własnym APK w wersji 1.4.

To drugie wydanie portu [„Wiedza to Potęga”](../knowledge-is-power), zbudowane z tego samego kodu: `make EDITION=decades` w `../knowledge-is-power/port/platform/<platforma>`, zasoby narzędziem `../knowledge-is-power/byo-apk/decades_assets.py`. Programy nazywają się `decades.nro`, `decades.vpk` (tytuł `OPLK00002`) i `decades.ipa`, a zasoby leżą w katalogu `decades`, więc obie gry mogą być zainstalowane obok siebie.

## Co jest inne niż w pierwszej części

| Element | Gdzie w kodzie |
|---|---|
| Przeszkadzajki: kłódki, pluskwa, suwaki, literopląs, dyskoteka, pół na pół, podwójne kłopoty | `port/core/client_decades.cpp`, `ui_decades.cpp` |
| Minigry: układanie słów, brakująca litera, niepasująca odpowiedź, obracany graniastosłup | jak wyżej |
| Pytania zaczynają się według zegara PS4 (`ClientToServerTimeSyncMessage`) | `Client::tickDecades` |
| Tło z pierścieni i kolory zależne od pokoju w grze | `Ui::drawRings`, `Ui::room` |
| Animacje z plików gry | `timeline.cpp`, `byo-apk/timelines.py` |

Reguły, czasy i układ ekranów pochodzą z analizy oryginału, tak jak w pierwszej części.

## Czego brakuje

- **Próby z prawdziwą PS4.** Port przechodzi testy na sztucznej konsoli, a obrazy sprawdzono tylko na komputerze.
- **Rekwizyty na zdjęciu.** Zdjęcie na Vicie i iOS dostaje kolory postaci, ale bez czapek, wąsów i makijażu.
- **Quiz dla jednej osoby**, w który oryginał pozwala grać bez PS4.
- **Język arabski**: port nie układa pisma od prawej do lewej.
- Światła dyskoteki obracają się w przybliżeniu tak jak w oryginale, a drobinki (iskry) są pominięte.
