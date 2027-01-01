# BYO-APK: assety z własnego APK

Dla gry „Wiedza to Potęga: Dekady” wszystkie polecenia są takie same, ale z `decades_assets.py` zamiast `kip_assets.py`.

Port nie zawiera żadnych grafik, dźwięków, czcionek ani tekstów gry. To narzędzie przygotowuje je z Twojego egzemplarza aplikacji. Działa lokalnie i nie korzysta z sieci.

## Użycie

Wymagany Python 3.9+.

```
pip install -r requirements.txt
python kip_assets.py verify  gra.apk
python kip_assets.py extract gra.apk --out KATALOG --target switch --nro kip.nro
```

Gotową paczkę w jednym pliku (ZIP na Switcha, New 3DS i Steam Decka, VPK na Vitę, IPA na iOS) składa `build`:

```
python kip_assets.py build gra.apk --target vita --program kip.vpk --out gotowe.vpk
```

`--nro` jest opcjonalne i dotyczy Switcha: obok zasobów zapisuje podany program z ikoną z APK.

| `--target` | Wynik w `KATALOG` | Gdzie skopiować |
|---|---|---|
| `switch` (domyślnie) | `switch/kip/` | główny katalog karty SD |
| `vita` | `data/kip/` | `ux0:` |
| `ios` | `kip/` | katalog Documents aplikacji |
| `n3ds` | `3ds/kip/` | tylko do podglądu; konsola czyta jeden plik `assets.pak`, który składa `build` |

Na New 3DS `n3ds.py` zmniejsza atlasy czterokrotnie, a resztę grafik do rozmiaru, w jakim widać je na ekranach 400×240 i 320×240, i wstawia do programu ikonę oraz nazwy z APK.

`--out` może od razu wskazywać kartę SD.

## Co sprawdza

1. Pakiet `com.playstation.knowledge`.
2. Podpis APK v2: sygnatura RSA i skrót całego pliku. Zmiana jednego bajtu powoduje odrzucenie.
3. Certyfikat wydawcy (zapisany skrót SHA-256).
4. SHA-256 pliku. Znane jest wydanie 1.5 (10508); inne, poprawnie podpisane, wymaga `--allow-unknown-version`.

Podpis dowodzi, że plik jest **oryginalny i niezmieniony**. Nie dowodzi, skąd go masz: za legalne pochodzenie odpowiada użytkownik.

## Co powstaje

186 plików, ok. 17 MB: atlasy, układ ekranów (`ui.json`), awatary, drzwi, lód, farba, logo, 2 czcionki, teksty w 22 językach, ciekawostki i efekty dźwiękowe. `manifest.json` zawiera skrót każdego pliku. Dźwięk jest przepakowywany z FSB5 do Ogg bez ponownej kompresji.

Narzędzie odmawia zapisu do `port/` i `byo-apk/` oraz do niepustego katalogu, którego samo nie utworzyło. Wygenerowanych plików nie publikuj.

## Test

```
python test_tool.py gra.apk KATALOG_ROBOCZY
python test_package.py
```
