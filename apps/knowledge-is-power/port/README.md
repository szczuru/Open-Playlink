# Port kontrolera „Wiedza to Potęga”

Nieoficjalny kontroler do gry na PS4, napisany od nowa w C++17. Obecnie buduje się na Nintendo Switch (homebrew). Kod nie zawiera assetów gry; przygotowuje je [`byo-apk`](../byo-apk/README.md) z APK użytkownika. Bez nich aplikacja działa na prostych kształtach i czcionce systemowej.

## Budowanie na Switcha

Wymagane devkitPro z devkitA64 i libnx. W powłoce MSYS2 z devkitPro:

```
export DEVKITPRO=/opt/devkitpro
cd apps/knowledge-is-power/port/platform/switch
make
```

W Homebrew Menu program nazywa się „Knowledge is Power”, a wersja to liczba commitów i skrót commita (można ją podać: `make APP_VERSION=…`). Zbudowany `kip.nro` nie ma ikony; wstawia ją z APK narzędzie `byo-apk` (`--nro`) albo strona.

Na karcie SD: `kip.nro` do `switch/`, a katalog `switch/kip/` z narzędzia BYO-APK obok. Konsola i PS4 muszą być w tej samej sieci.

Sterowanie: dotyk albo kursor (gałki lub krzyżak, **A** = dotknięcie), **B** = wstecz, **+** = menu.

Przy pierwszym uruchomieniu aplikacja pyta o język; później zmienia go przycisk na ekranie startowym. Wybór trafia do `switch/kip/language.txt`.

## Układ

| Katalog | Zawartość |
|---|---|
| `core/wire`, `transport` | format pakietów, potwierdzenia, ponowienia, heartbeat, zrywanie połączenia |
| `core/client`, `game` | sesja z PS4, stan gry, reguły i timery oryginału (`kip::rules` w `game.hpp`) |
| `core/redaction` | litery zjadane przez dziobaki, z generatorem losowym Unity |
| `core/discovery` | wyszukiwanie PS4 w sieci |
| `core/ui`, `assets` | ekrany i wczytywanie przygotowanych assetów |
| `platform/common` | renderer programowy, mikser, gniazda BSD, pliki |
| `platform/switch` | wejście, klawiatura systemowa, dźwięk, obraz |
| `third_party` | `stb_image`, `stb_image_write`, `stb_truetype`, `stb_vorbis` (domena publiczna / MIT) |

`core/` nie zna żadnej platformy i nie blokuje: wystarczy wołać `Client::tick(czas)` co klatkę.

## Kolejne platformy

Trzeba dostarczyć: pętlę główną, bufor RGBA dla `SoftCanvas`, `IHost` (klawiatura, wyjście), dotyk, wyjście dźwięku dla `Mixer::mix` (48 kHz stereo).

- **PS Vita (vitasdk):** ekran 960×544, assety w `ux0:data/kip/`. Gniazda BSD z newlib wymagają wcześniejszego uruchomienia `sceNet`. Cztery atlasy po rozpakowaniu zajmują ok. 40 MB. Klawiatura `sceIme` działa asynchronicznie, więc dodatkowy wątek jest zbędny.
- **iOS:** `BsdUdp` powinien działać bez zmian. Od iOS 14 potrzebny jest opis `NSLocalNetworkUsageDescription`, a rozgłaszanie UDP (wyszukiwanie PS4) wymaga uprawnienia multicast od Apple; bez niego zostaje ręczne wpisanie IP.

Backendy Vita i iOS nie są jeszcze napisane.

## Testy na komputerze

Dowolny kompilator C++17, np. clang; polecenia z katalogu `port/`:

```
c++ -std=c++17 tests/test_core.cpp core/*.cpp -o test_core
c++ -std=c++17 -O2 tests/screens.cpp core/*.cpp platform/common/soft_canvas.cpp platform/common/mixer.cpp -o screens
./test_core
./screens KATALOG_ASSETÓW/ KATALOG_WYJŚCIOWY czcionka.ttf pl
```

`test_core` przechodzi całą sesję z symulowaną konsolą, także przy 20% zgubionych pakietów. `screens` rysuje wszystkie ekrany do plików PPM (katalogi muszą istnieć, a ścieżka assetów kończyć się `/`).

## Czego nie ma

- Tryb Pass & Play (Quick Quiz), zdjęcie gracza i efekty kamery, intro.
- Ilustracje i skale w pytaniach na szacowanie (`GUQData`); jest zwykły suwak.
- Animacje przejść między ekranami. Układ i grafiki ekranów pochodzą z APK (`ui.json`, rysuje je `core/ui_original.cpp`); bez tego pliku port pokazuje prosty układ zastępczy z `core/ui.cpp`.
- Pozycje menu „Zobacz intro”, „Więcej informacji” i „Ustawienia prywatności”. Na miejscu dwóch pierwszych są wybór języka i zamknięcie aplikacji.
- Arabski (pismo od prawej do lewej); używany jest angielski.
