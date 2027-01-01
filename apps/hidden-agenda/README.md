# Hidden Agenda / Ukryty Plan

Port kontrolera do gry na PS4. Najprościej użyć [strony](https://szczuru.github.io/Open-Playlink/) z własnym APK w wersji 1.07.

Ekrany, animacje, teksty i dźwięki pochodzą z APK: narzędzie `byo-apk` czyta je z plików Unreal Engine 4.19 i zapisuje jako `ui.json`, a port ma mały odpowiednik UMG, który je układa i odtwarza (`port/core/widgets.cpp`). Logika ekranów (`front.cpp`) powtarza Blueprinty oryginału, a [protokół](docs/PROTOCOL.md) (`link.cpp`) jego kod C++.

## Obraz i sterowanie

Oryginał działa w pionie. Na iOS jest tak samo. Na Switchu i Vicie obraz stoi domyślnie w środku ekranu w proporcjach 3:4, a obok są podpowiedzi przycisków. Y (Switch) albo trójkąt (Vita) obraca go na cały ekran, do trzymania konsoli w pionie.

| Switch | Vita | Działanie |
|---|---|---|
| dotyk | dotyk | jak na telefonie |
| gałka | gałka | kursor, a gdy gra prosi o wskazywanie: palec na ekranie |
| A | X | wybór; na kartach: odkrycie i wybór |
| B | O | powrót; podczas wskazywania: puszczenie |
| ← → | ← → | inna karta |
| X | kwadrat | przejęcie |
| L / R | L / R | dziennik |
| + | START | pauza |
| − | SELECT | adres IP PS4, przed połączeniem |
| + przytrzymany | START przytrzymany | menu Open PlayLink: język, obrót obrazu, adres PS4 |

Na Steam Decku działa to jak na Switchu: te same litery przycisków, `+` to MENU (☰), a `−` to VIEW (⧉). Do wpisywania tekstu port ma własną klawiaturę ekranową.

## Budowanie

`make` w `port/platform/<platforma>` (`switch`, `vita`, `ios`, `deck`). Test ze sztuczną PS4: `port/tests/play.cpp`; polecenia są w `.github/workflows/site.yml`.

## Czego brakuje

- **Próby z prawdziwą PS4.**
- Przyciski prowadzące do stron internetowych i zgód oryginalnej aplikacji (prywatność, licencja) są ukryte.
- **Język arabski**: port nie układa pisma od prawej do lewej.
