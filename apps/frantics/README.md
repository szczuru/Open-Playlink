# Frantics

Port telefonicznego pada do gry PlayLink na PS4. Potrzebny jest własny plik APK aplikacji `com.playstation.frantics` w wersji 1.8; z niego
[strona](https://szczuru.github.io/Open-Playlink/dev/) albo skrypt w `byo-apk/` bierze grafiki, układy ekranów, animacje, teksty, dźwięki i czcionki.

- [Opis połączenia](docs/PROTOCOL.md)
- `shared/net/unet.*` – transport Unity (LLAPI) po UDP, `wire.*` – wiadomości i stany minigier, `link.*` – przebieg połączenia
- `lobby.*` – ekrany przed grą, `cust.cpp` – zdjęcie, zwierzak i imię, `client.*` – wspólne ekrany minigier, `games.cpp` – własne ekrany poszczególnych minigier
- `port/tests/play.cpp` – przejście przez całą aplikację z udawanym PS4
- `byo-apk/frantics_assets.py` – pliki z APK; ekrany są czytane wprost ze scen Unity. `frantics_schema.json` to nazwy i typy pól jej skryptów

## Sterowanie

Telefon w Frantics trzyma się pionowo i tak samo trzyma się konsolę. W menu Open PlayLink (przytrzymany + / START / MENU) można wybrać obraz poziomy; wtedy gra jest pośrodku, a obok niej opis przycisków.

| | |
| --- | --- |
| Przechylanie | przechylanie konsoli albo lewa gałka |
| Duży przycisk | zatwierdzenie, L albo R |
| Proca | prawa gałka i zatwierdzenie albo palcem po ekranie |
| Przesunięcie palcem | krzyżak albo lewa gałka |
| Potrząśnięcie | potrząśnięcie konsolą albo zatwierdzenie |
| Licytacja, wybór gracza, pułapki | krzyżak i zatwierdzenie |
| Ustawienia i wyjście z gry | + / START / MENU |
| Adres PS4 | − / SELECT / VIEW przed połączeniem |

Wszystko działa też dotykiem. Pozycję „Gotowość” ustawia się w ustawieniach albo w samouczku, tak jak w oryginale. Konsola bez kamery (Switch, Steam Deck)
wysyła czarne tło ze zwierzakiem, tak jak oryginał na telefonie bez zgody na aparat. Dane do statystyk, które zbierał oryginał, nie są wysyłane.

Program zapisuje `log.txt` obok ustawień: przydaje się, gdy coś nie działa.

## Budowanie

```
make -C port/platform/switch        # albo vita, deck, ios
python byo-apk/frantics_assets.py build aplikacja.apk --target switch --program port/platform/switch/frantics.nro --out gra.zip
```
