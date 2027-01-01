# That's You! (To Jesteś Ty!)

Port telefonicznego pada do gry PlayLink na PS4. Potrzebny jest własny plik APK aplikacji `com.playstation.iwyk` w wersji 1.6; z niego
[strona](https://szczuru.github.io/Open-Playlink/dev/) albo skrypt w `byo-apk/` bierze grafiki, układy ekranów, animacje, teksty, dźwięki, czcionki i mapy efektów aparatu.

- [Opis połączenia](docs/PROTOCOL.md)
- `port/core/client.*` – przebieg gry: polecenia PS4 i odpowiedzi gracza. Łącze jest wspólne z „Wiedza to Potęga”
- `gui.*` – układ ekranów i animacje oryginału (NGUI), `stage.cpp` – przejścia, dźwięki, zdjęcia, dotyk i przyciski, `view.cpp` – ekrany
- `canvas.*` – rysowanie, `flick.hpp` – wysyłanie przesunięciem w górę, `photos.*` – aparat i jego efekty
- `port/tests/play.cpp` – przejście przez całą aplikację z udawanym PS4
- `byo-apk/thats_you_assets.py` – pliki z APK, `scene.py` – ekrany prosto ze sceny Unity. `thats_you_schema.json` to nazwy i typy pól jej skryptów

## Sterowanie

Telefon trzyma się pionowo i tak samo trzyma się konsolę. W menu Open PlayLink (przytrzymany + / START / MENU) można wybrać obraz poziomy; wtedy gra jest pośrodku, a obok niej opis przycisków.

| | |
| --- | --- |
| Wybór i zatwierdzenie | krzyżak albo lewa gałka, A / × |
| Wysłanie karty, zdjęcia, rysunku, tekstu | przesunięcie palcem w górę albo X / □ |
| Cofnięcie w rysowaniu | L |
| Narzędzie (pędzel, spray, gumka) | R |
| Powiększenie rysunku | prawa gałka albo dwa palce |
| Opcje | + / START / MENU |
| Adres PS4 | − / SELECT / VIEW przed połączeniem |

Rysować najwygodniej palcem; gałką też się da: lewa prowadzi pędzel, a A albo × rysuje. Bez aparatu (Switch, Steam Deck) zdjęcia pochodzą z folderu `photos` obok ustawień, a gdy jest pusty, wysyłana jest sylwetka z aplikacji.

## Czego nie ma

Tryb „Przekaż dalej”, tworzenie własnych pytań, wybór i kadrowanie zdjęć z galerii, udostępnianie, wiadomości głosowe oraz strony prawne. Joker i karty są płaskie, w oryginale
były trójwymiarowe. Dane do statystyk, które zbierał oryginał, nie są wysyłane.

Program zapisuje `log.txt` obok ustawień: przydaje się, gdy coś nie działa.

## Budowanie

```
make -C port/platform/switch        # albo vita, deck, ios
python byo-apk/thats_you_assets.py build aplikacja.apk --target switch --program port/platform/switch/thats-you.nro --out gra.zip
```
