# Erica

Port telefonicznego pada do gry PlayLink na PS4. Potrzebny jest własny plik APK aplikacji `com.flavourworks.ericapairing` w wersji 1.1; z niego
[strona](https://szczuru.github.io/Open-Playlink/dev/) albo skrypt w `byo-apk/` bierze grafiki, teksty i czcionki.

- [Opis połączenia](docs/PROTOCOL.md)
- `port/core/wire.*` – pakiety, `link.*` – połączenie i obrót urządzenia, `front.*` – ekrany i palec poruszany przyciskami
- `port/tests/play.cpp` – przejście przez całą aplikację z udawanym PS4
- `byo-apk/erica_assets.py` – pliki z APK

## Sterowanie

Ekran dotykowy (Switch w rękach, Vita, Steam Deck, iPhone) działa tak jak w telefonie. Bez niego palec zastępują przyciski:

| | |
| --- | --- |
| Lewa gałka | przesuwa palec, widoczny jako jasny punkt |
| A / ✕ | przytrzymane: palec dotyka ekranu |
| Prawa gałka, krzyżak | przesunięcie palcem w tę stronę |
| L z prawą gałką lub krzyżakiem | dwa palce: w prawo i w górę rozsuwa, w lewo i w dół zsuwa |
| R | drugi palec obok pierwszego |
| B / ○ | przesunięcie dwoma palcami w dół (wyjście); przed grą powrót |
| + / START / MENU | pauza |
| − / SELECT / VIEW | adres PS4, przed połączeniem |

Obracanie konsoli działa jak obracanie telefonu, jeśli konsola ma czujniki.

## Różnice wobec oryginału

- Adres PS4 można wpisać ręcznie.
- Nie ma odnośników do regulaminu i polityki prywatności.
- Punkty w tle są naśladowane; oryginał rysuje je własnym shaderem.
- Po arabsku aplikacja jest po angielsku.

Program zapisuje `log.txt` obok ustawień: przydaje się, gdy coś nie działa.

## Budowanie

```
make -C port/platform/switch        # albo vita, deck, ios
python byo-apk/erica_assets.py build aplikacja.apk --target switch --program port/platform/switch/erica.nro --out gra.zip
```
