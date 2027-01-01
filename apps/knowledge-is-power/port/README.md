# Port kontrolera „Wiedza to Potęga”

Nieoficjalny kontroler do gry na PS4, napisany od nowa w C++17. Buduje się na Nintendo Switch, PS Vita i New Nintendo 3DS (homebrew), iOS (sideload) i Steam Decka. Kod nie zawiera assetów gry; przygotowuje je [`byo-apk`](../byo-apk/README.md) z APK użytkownika. Bez nich aplikacja działa na prostych kształtach i czcionce systemowej.

Z tego samego kodu powstaje druga gra, „Wiedza to Potęga: Dekady”: `make EDITION=decades` na każdej platformie poza New 3DS. Co ją różni, opisuje [jej katalog](../../knowledge-is-power-decades/README.md).

## Budowanie na Switcha

Wymagane devkitPro z devkitA64 i libnx. W powłoce MSYS2 z devkitPro:

```
export DEVKITPRO=/opt/devkitpro
cd apps/knowledge-is-power/port/platform/switch
make
```

W Homebrew Menu program nazywa się „Knowledge is Power”, a wersja pochodzi z `app.json`. Zbudowany `kip.nro` nie ma ikony; wstawia ją z APK narzędzie `byo-apk` (`--nro`) albo strona.

Na karcie SD: `kip.nro` do `switch/kip/`, razem z plikami z narzędzia BYO-APK. Konsola i PS4 muszą być w tej samej sieci.

Sterowanie: dotyk albo kursor (gałki lub krzyżak, **A** = dotknięcie), **B** = wstecz, **+** = menu.

Przy pierwszym uruchomieniu aplikacja pyta o język; później zmienia go przycisk na ekranie startowym. Wybór trafia do `switch/kip/language.txt`.

## Budowanie na PS Vitę

Wymagany [vitasdk](https://vitasdk.org) z pakietem `libvita2d`.

```
export VITASDK=…
cd apps/knowledge-is-power/port/platform/vita
make
```

Powstaje `kip.vpk` bez zasobów i ikony. Gotowy pakiet składa strona albo:

```
python byo-apk/kip_assets.py build gra.apk --target vita --program kip.vpk --out gotowe.vpk
```

Port szuka zasobów w pakiecie (`app0:kip/`), a gdy ich tam nie ma, w `ux0:data/kip/`. Ustawienia i `log.txt` zapisuje w `ux0:data/kip/`, dlatego VitaShell prosi o rozszerzone uprawnienia.

Sterowanie: dotyk albo kursor (gałki lub krzyżak, **krzyżyk** = dotknięcie), **kółko** = wstecz, **START** = menu.

Ekrany składa układ graficzny (`GpuCanvas` + `vita_gpu.hpp`), a procesor tylko raz przygotowuje każdy nowy obrazek. Użyta jest vita2d, a nie vitaGL, bo vitaGL wymaga od gracza wyciągnięcia z konsoli `libshacccg.suprx`. Po wyborze postaci przednia kamera robi zdjęcie gracza (`PhotoBooth` + `vita_camera.hpp`) z filtrem kolorów tej postaci (`PhotoFilter`) i jej rekwizytami: czapką, wąsami, makijażem i tłem (`FaceProps`). Twarz znajduje `FaceFinder` na podstawie modelu z APK. Podgląd na Vicie jest liczony w 240×240, a samo zdjęcie jeszcze raz w 480×480. Wątek kamery ma niższy priorytet niż wątki rysujące ekran. Liczba zdjęć kamery na sekundę trafia do `log.txt`. Kamera działa tylko na tym ekranie, a zdjęcie zostaje w pamięci i trafia wyłącznie do PS4. Bez kamery (PlayStation TV) albo na życzenie gracza portretem jest postać.

Zwykłe, rozciągane i brokatowe obrazki `GpuCanvas::direct` daje układowi graficznemu prosto z atlasu, więc nowy ekran nie czeka na procesor. Obrazki i dźwięki są wczytywane na starcie (`App::preload`). Przy każdej zmianie ekranu `log.txt` dostaje czas jego pierwszego obrazu.

Co 600 klatek do `log.txt` trafia czas procesora na klatkę i liczba klatek na sekundę.

## Budowanie na iOS

Wymagany Mac z Xcode; bez niego IPA buduje GitHub Actions (artefakt `knowledge-is-power-ios`).

```
cd apps/knowledge-is-power/port/platform/ios
make                            # kip.ipa na urządzenie, bez podpisu
make SDK=iphonesimulator app    # aplikacja do symulatora
```

`kip.ipa` nie ma zasobów, ikony ani podpisu. Gotowy pakiet składa strona albo `kip_assets.py build … --target ios --program kip.ipa`, a podpisuje go program do sideloadu (np. Sideloadly, AltStore, SideStore). Działa od iOS i iPadOS 14.

- **Obraz:** `GpuCanvas` na Metalu (`ios_gpu.h`), 16:9 na środku ekranu.
- **Wyszukiwanie PS4:** rozgłaszanie UDP wymaga na iOS uprawnienia od Apple, którego nie da się uzyskać przy sideloadzie. `Discovery::sweep` pyta więc po kolei każdy adres sieci Wi-Fi (ok. 2 sekund na całą). Potrzebna jest zgoda na dostęp do sieci lokalnej.
- **Aplikacja w tle:** iOS daje jej ok. 30 sekund, w których sesja z grą trwa dalej. Potem system ją usypia i trzeba połączyć się ponownie.
- **Zdjęcie:** przednia kamera z filtrem i rekwizytami postaci, tak jak na Vicie.
- **Dane:** ustawienia i `log.txt` są w aplikacji Pliki, w katalogu programu.

## Budowanie na New Nintendo 3DS

Wymagane devkitPro z devkitARM, libctru i citro3d. W powłoce MSYS2 z devkitPro:

```
export DEVKITPRO=/opt/devkitpro DEVKITARM=/opt/devkitpro/devkitARM
cd apps/knowledge-is-power/port/platform/n3ds
make
python ../../../byo-apk/kip_assets.py build gra.apk --target n3ds --program kip.3dsx --out gotowe.zip
```

ZIP rozpakowuje się na kartę SD; gra leży w `3ds/kip/` (`kip.3dsx` i `assets.pak`), tam też trafiają ustawienia i `log.txt`. Na starszych modelach program pokazuje tylko komunikat. Dźwięk wymaga pliku `3ds/dspfirm.cdc`, bez niego gra działa po cichu.

- **Dwa ekrany:** dolny, dotykowy, ma wszystko, czego się dotyka: odpowiedzi, karty, suwak, drzwi, postacie, spust aparatu. Na górnym są pytanie, zegar, opis wybranej mocy i podgląd z kamery. Ekrany składa `core/ui_dual.cpp` z tych samych drzew oryginału; lód, farba i bomby są na dole, bo tam się je ściera i rozbija.
- **Sterowanie:** dotyk albo kursor (Circle Pad lub krzyżak, **A** = dotknięcie), **B** = wstecz, **START** = menu, **L** lub **R** = zdjęcie. Przy szacowaniu krzyżak przesuwa suwak o jeden krok.
- **Obraz:** `GpuCanvas` na PICA200 (`n3ds_gpu.cpp`, citro3d). Dolny ekran jest rysowany 60 razy na sekundę, górny 30. Suwak 3D odsuwa promienie tła w głąb.
- **Pamięć:** program może dostać tylko 64 MB, więc grafiki są zmniejszone już przy pakowaniu, dźwięki mają 24 kHz mono, a wszystkie zasoby leżą w jednym pliku, bo karta długo otwiera każdy osobny.
- **Zdjęcie:** wewnętrzna kamera, z filtrem i rekwizytami postaci, tak jak na Vicie.
- **Sieć:** system nie wybiera sam portu UDP, robi to `BsdUdp`. PS4 szukają jednocześnie rozgłaszanie i `Discovery::sweep`.
- **Klawiatura i menu HOME:** zatrzymują pętlę gry, więc połączenie podtrzymuje wtedy osobny wątek.

Bez konsoli cała gra przechodzi sama w emulatorze (Azahar): `make BUILD=build-robot TARGET=robot DEFINES=-DKIP_ROBOT` buduje program, który sam dotyka ekranu, a `tests/fake_console.cpp` udaje PS4 na komputerze. Ten program dostaje najmniej pamięci, ile może dać konsola.

## Usypianie i Wi-Fi

Dopóki trwa połączenie z grą, port nie pozwala konsoli zasnąć ani przygasić ekranu, bo uśpienie wyłącza Wi-Fi. W menu działają zwykłe ustawienia konsoli. Na Switchu Wi-Fi ma w tym czasie pierwszeństwo przed Bluetooth.

## Układ

| Katalog | Zawartość |
|---|---|
| `core/wire`, `transport` | format pakietów, potwierdzenia, ponowienia, heartbeat, zrywanie połączenia |
| `core/client`, `game` | sesja z PS4, stan gry, reguły i timery oryginału (`kip::rules` w `game.hpp`) |
| `core/redaction` | litery zjadane przez dziobaki, z generatorem losowym Unity |
| `core/discovery` | wyszukiwanie PS4 w sieci |
| `core/ui`, `assets` | ekrany i wczytywanie przygotowanych assetów; `ui_dual` rozkłada je na dwa ekrany |
| `platform/common` | `App` (sesja, ustawienia, log, kursor), renderer programowy (`SoftCanvas`) i dla układu graficznego (`GpuCanvas`), mikser, gniazda BSD, pliki |
| `platform/switch`, `vita`, `ios`, `deck`, `n3ds` | wejście, klawiatura systemowa, dźwięk, obraz, usypianie |
| `third_party` | `stb_image`, `stb_image_write`, `stb_truetype`, `stb_vorbis` (domena publiczna / MIT) |

`core/` nie zna żadnej platformy i nie blokuje: wystarczy wołać `Client::tick(czas)` co klatkę.

## Kolejne platformy

Trzeba utworzyć `App` i dostarczyć: pętlę główną, bufor RGBA albo `Gpu` (rysowanie trójkątów z teksturą), dotyk (`Pointer`), klawiaturę (`App::textWanted`), wyjście dźwięku dla `Mixer::mix` (48 kHz stereo) i blokadę usypiania. Przy małej pamięci ustaw `SoftCanvas::imageBudget`.

## Testy na komputerze

Dowolny kompilator C++17, np. clang; polecenia z katalogu `port/`:

```
c++ -std=c++17 tests/test_core.cpp core/*.cpp -o test_core
c++ -std=c++17 -O2 tests/screens.cpp core/*.cpp platform/common/{soft_canvas,gpu_canvas,mixer,photo,face,props}.cpp -o screens
./test_core
./screens KATALOG_ASSETÓW/ KATALOG_WYJŚCIOWY czcionka.ttf pl [vita | gpu | vita-gpu]
```

`test_core` przechodzi całą sesję z symulowaną konsolą, także przy 20% zgubionych pakietów. `screens` rysuje wszystkie ekrany do plików PPM (katalogi muszą istnieć, a ścieżka assetów kończyć się `/`). Z `vita-gpu` ekrany składa `GpuCanvas` na programowym układzie graficznym z `tests/soft_gpu.hpp`; wynik powinien różnić się od `vita` tylko na krawędziach. `screens_dual` (budowany tak samo) przechodzi grę na dwóch ekranach, sprawdza wielkość pól dotyku i zapisuje oba ekrany; potrzebuje zasobów z `--target n3ds`.

## Czego nie ma

- Tryb Pass & Play (Quick Quiz), cząsteczki (śnieg, serca, iskry) i kołysanie się rekwizytów na zdjęciu, intro. Zdjęcia gracza nie ma na Switchu.
- Ilustracje i skale w pytaniach na szacowanie (`GUQData`); jest zwykły suwak.
- Animacje przejść między ekranami. Układ i grafiki ekranów pochodzą z APK (`ui.json`, rysuje je `core/ui_original.cpp`); bez tego pliku port pokazuje prosty układ zastępczy z `core/ui.cpp`.
- Pozycje menu „Zobacz intro”, „Więcej informacji” i „Ustawienia prywatności”. Na miejscu dwóch pierwszych są wybór języka i zamknięcie aplikacji.
- Arabski (pismo od prawej do lewej); używany jest angielski.
