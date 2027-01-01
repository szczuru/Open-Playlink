# Ticket to Ride / Wsiąść do Pociągu

Port kontrolera do gry na PS4. Potrzebne są dwa pliki z tej samej instalacji:

- APK w wersji 2.7.2,
- `main.6472.com.daysofwonder.tt.androidPlayLink.obb`, w którym są grafiki i dźwięki.

Zamiast nich wystarczy jeden plik XAPK, który ma w sobie oba.

Najprościej podać je na [stronie](https://szczuru.github.io/Open-Playlink/). Bez strony:

    python byo-apk/ticket_to_ride_assets.py --help

Telefon w tej grze sam liczy całą partię: PS4 rozsyła tylko ruchy. Dlatego port ma własny silnik zasad dla 18 map (`port/core/engine.cpp`). Dane map narzędzie czyta z biblioteki w APK. Silnik i kodowanie ruchów porównano z biblioteką oryginału na 73 zapisanych partiach. [Protokół](docs/PROTOCOL.md) obsługuje `link.cpp`, a ekrany rysuje `front.cpp`.

## Sterowanie

| Switch | Vita | Działanie |
|---|---|---|
| dotyk | dotyk | jak na telefonie; mapę powiększają dwa palce |
| gałka | gałka | kursor |
| krzyżak | krzyżak | kursor na sąsiedni przycisk lub kartę |
| A | X | wybór; przytrzymane przeciąga karty lub mapę |
| B | O | powrót |
| L / R | L / R | pomniejszenie i powiększenie mapy |
| X | kwadrat | własne bilety |
| Y | trójkąt | mapa podczas ruchu innych graczy i powrót |
| − | SELECT | adres IP PS4, podczas szukania gry |

Na Steam Decku działa to jak na Switchu: te same litery przycisków, `+` to MENU (☰), a `−` to VIEW (⧉). Do wpisywania tekstu port ma własną klawiaturę ekranową.

Trasę można zająć na dwa sposoby: dotknąć jej i wybrać zestaw kart albo przeciągnąć na nią karty z ręki.

## Budowanie

`make` w `port/platform/<platforma>` (`switch`, `vita`, `ios`, `deck`). Test ze sztuczną PS4: `port/tests/play.cpp`; polecenia są w `.github/workflows/site.yml`. Z zasobami z APK ten sam test rozgrywa całe partie na wszystkich mapach.

## Czego brakuje

- **Próby z prawdziwą PS4.**
- Zdjęcie gracza zamiast portretu.
- Mapa Mini USA: oryginał ma ją tylko do samouczka.

Różnice wobec oryginału: polskie teksty są własne, bo aplikacja nie miała tego języka, a systemowy Arial zastępuje wolna czcionka Liberation Sans. Układ ekranów odtworzono z plików oryginału, ale okna wyboru kart, akcji i technologii są uproszczone.
