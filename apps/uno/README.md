# UNO

Port telefonicznej aplikacji UNO PlayLink do gry na PS4. Potrzebny jest własny plik APK aplikacji `com.ubisoft.unoplaylink` w wersji 1.0.2; z niego
[strona](https://szczuru.github.io/Open-Playlink/) albo skrypt w `byo-apk/` bierze grafiki, siatki kart, animacje, teksty i dźwięki. Na PS4 trzeba wybrać
tryb „Mobile Device”.

- [Opis połączenia](docs/PROTOCOL.md)
- `port/core/nrbf.*` – zapis obiektów .NET, `link.*` – połączenie
- `space.*` – układy ekranów, kamery, siatki i animacje z gry, `kit.*` – okna, dotyk i wybór przyciskami
- `front.*` – tytuł i lista konsol, `menu.*`, `pages.*` – menu pierwszego gracza, `room.*` – pokój, `match.*`, `hand.*` – partia i karty
- `port/tests/play.cpp` – przejście przez całą aplikację z udawanym PS4
- `byo-apk/uno_assets.py`, `scene.py` – pliki z APK

## Sterowanie

Ekran dotykowy działa tak jak w telefonie. Przyciskami:

| | |
| --- | --- |
| Krzyżak lub lewa gałka | wybór karty, przycisku, koloru albo gracza |
| A / ✕ | zagranie wybranej karty, zatwierdzenie |
| B / ○ | powrót |
| X (Switch), □ (Vita), Y (Steam Deck) | podpowiedź, gdy gra na nią pozwala |
| L | „UNO!” albo sprawdzenie gracza, który go nie zawołał |
| R | dobranie karty |
| Krzyżak w górę | ręka partnera w grze dwóch na dwóch |
| + / START / MENU | pauza |
| − / SELECT / VIEW | adres PS4, przed połączeniem |

## Różnice wobec oryginału

- Adres PS4 można wpisać ręcznie.
- Strony medali i dodatków są uproszczone: szczegóły widać na telewizorze. Zakupy i tak odbywają się na PS4.
- Iskry i płomienie są zastąpione prostszą poświatą.
- Nie ma odnośników do regulaminu, a aplikacja niczego nie wysyła do producenta.
- Oryginał nie ma polskich tekstów, więc po polsku jest tylko menu Open PlayLink.

Program zapisuje `log.txt` obok ustawień: przydaje się, gdy coś nie działa.

## Budowanie

```
make -C port/platform/switch        # albo vita, deck, ios
python byo-apk/uno_assets.py build aplikacja.apk --target switch --program port/platform/switch/uno.nro --out gra.zip
```
