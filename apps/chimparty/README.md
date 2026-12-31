# Chimparty / Szymparty

Port telefonicznego pada do gry PlayLink na PS4. Potrzebny jest własny plik APK aplikacji `com.napnokgames.chimparty` w wersji 1.2; z niego
[strona](https://szczuru.github.io/Open-Playlink/dev/) albo skrypt w `byo-apk/` bierze grafiki, układy ekranów, animacje, teksty, dźwięki i czcionki.

- [Opis połączenia](docs/PROTOCOL.md)
- `shared/net/unet.*` – transport Unity (LLAPI) po UDP, `wire.*` – wiadomości i stan, `link.*` – przebieg połączenia
- `lobby.*` – ekrany przed grą, `client.*` – ekrany w grze i zdjęcie, `control.*` – menu gry z telefonu i lista własnych gier, `props.*` – gwiazdki, prezenty i ubrania szympansa
- `port/tests/play.cpp` – przejście przez całą aplikację z udawanym PS4
- `byo-apk/chimparty_assets.py` – pliki z APK; ekrany są czytane wprost ze scen Unity. `chimparty_schema.json` to nazwy i typy pól jej skryptów

## Sterowanie

Telefon w Chimparty trzyma się pionowo, więc na konsolach obraz jest pośrodku, a obok niego opis przycisków.

| | |
| --- | --- |
| Duży przycisk | zatwierdzenie, L albo R |
| Menu gry | krzyżak albo lewa gałka i przytrzymane zatwierdzenie |
| Strzałka wstecz | przytrzymany przycisk wstecz |
| Usunięcie gry z kolejki | wybranie jej i przytrzymane zatwierdzenie |
| Ustawienia i wyjście z gry | + / START / MENU |
| Adres PS4 | − / SELECT / VIEW przed połączeniem |

Wszystko działa też dotykiem. Prezenty i ubrania są pod ikoną szympansa u góry ekranu; zdobyte rzeczy zapisują się na konsoli.
Konsola bez kamery (Switch, Steam Deck) wysyła obrazek, który oryginał ma na taki wypadek. Dane do statystyk, które zbierał oryginał, nie są wysyłane.

Program zapisuje `log.txt` obok ustawień: przydaje się, gdy coś nie działa.

## Budowanie

```
make -C port/platform/switch        # albo vita, deck, ios
python byo-apk/chimparty_assets.py build aplikacja.apk --target switch --program port/platform/switch/chimparty.nro --out gra.zip
```
