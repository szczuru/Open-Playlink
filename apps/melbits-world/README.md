# Melbits World

Port telefonicznego pada do gry PlayLink na PS4. Potrzebny jest własny plik APK aplikacji `com.melbot.melbitsworldplaylinkps4` w wersji 1.9; z niego
[strona](https://szczuru.github.io/Open-Playlink/dev/) albo skrypt w `byo-apk/` bierze grafiki, układy ekranów, postacie, animacje, teksty, dźwięki i czcionki.

- [Opis połączenia](docs/PROTOCOL.md)
- `shared/net/unet.*` – transport Unity (LLAPI) po UDP, `wire.*` – wiadomości, `link.*` – szukanie konsoli i przebieg połączenia
- `lobby.*` – ekrany przed grą, `profile.*` – imię i zdjęcie, `menu.*` – światy, poziomy i album, `selector.*` – wybór i ubieranie Melbita, `control.*` – sterowanie przeszkodami,
  `virus.*` – trzy wirusy, `panels.*` – pauza, czekanie i koniec poziomu
- `figure.*`, `melbit.*` – postacie 3D ze szkieletem, liczone przez procesor
- `port/tests/play.cpp` – przejście przez całą aplikację z udawanym PS4
- `byo-apk/melbits_assets.py` – pliki z APK, `figures.py` – postacie i ich ruchy. `melbits_schema.json` to nazwy i typy pól skryptów gry

## Sterowanie

Telefon trzyma się pionowo. Na konsolach obraz jest pośrodku, a w menu Open PlayLink (przytrzymany + / START / MENU) można go obrócić i trzymać konsolę pionowo. Gdy gracz dostaje dwie przeszkody naraz, zajmują cały ekran, a konsolę trzyma się wtedy poziomo.

Oryginał nie ma polskiego. Tłumaczenie portu jest w `byo-apk/polish.json`.

| | |
| --- | --- |
| Naciśnięcie, sprężyna | A / ✕; przy dwóch przeszkodach L – lewa, R albo A / ✕ – prawa |
| Suwak, koło | gałka; przy dwóch przeszkodach lewa i prawa |
| Rzucanie kulą | szarpnięcie konsolą, przycisk albo gałka |
| Obracanie urządzenia | ruch konsolą; − / SELECT / VIEW przełącza na gałkę, krzyżak w lewo i w prawo obraca o jeden skok |
| Przyspieszenie | X / □ / Y |
| Pokazanie swojej przeszkody na TV | krzyżak w górę, a drugiej w dół |
| Zamiana stron dwóch przeszkód | B / ○ |
| Pauza i ustawienia | + / START / MENU |
| Światy, poziomy, Melbity, album | krzyżak, L i R |
| Garderoba | L i R zmieniają dział, prawa gałka obraca Melbita, X / □ / Y to taniec |
| Wirusy | potrząsanie konsolą albo gałką, przycisk zatwierdzenia, ścieranie gałką z przytrzymanym przyciskiem |
| Adres PS4 | − / SELECT / VIEW przed połączeniem |

Wszystko działa też dotykiem. Konsola bez kamery (Switch, Steam Deck) wysyła obrazek, który oryginał ma na taki wypadek.

## Różnice wobec oryginału

- Zamiast czytania kodu QR z telewizora wpisuje się adres PS4.
- Nie ma statystyk, zgód na nie ani odnośników do sklepów.
- Rozbryzgi i iskry są naśladowane; oryginał robi je systemem cząstek Unity.
- Oryginał nie ma polskich tekstów, więc po polsku aplikacja jest po angielsku.

Program zapisuje `log.txt` obok ustawień: przydaje się, gdy coś nie działa.

## Budowanie

```
make -C port/platform/switch        # albo vita, deck, ios
python byo-apk/melbits_assets.py build aplikacja.apk --target switch --program port/platform/switch/melbits-world.nro --out gra.zip
```
