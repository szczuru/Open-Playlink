# Open-Playlink

**Polski** | [English](README.en.md)

Nieoficjalne porty aplikacji **PlayLink**, czyli telefonicznych kontrolerów do gier na PS4, na inne urządzenia.

**Strona do przygotowania portu: https://szczuru.github.io/Open-Playlink/**

Wskazujesz na niej własny plik APK i pobierasz gotową paczkę. APK nie jest nigdzie wysyłany, wszystko działa w przeglądarce.

## Aplikacje

| Aplikacja | Switch | PS Vita | iOS | Steam Deck | New 3DS |
|---|---|---|---|---|---|
| [Knowledge is Power / Wiedza to Potęga](apps/knowledge-is-power) | ✅ działa | ✅ działa | 🧪 | 🧪 | 🧪 |
| [Knowledge is Power: Decades / Wiedza to Potęga: Dekady](apps/knowledge-is-power-decades) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [Hidden Agenda / Ukryty Plan](apps/hidden-agenda) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [Ticket to Ride / Wsiąść do Pociągu](apps/ticket-to-ride) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [Planet of the Apes: Last Frontier / Planeta Małp: Ostatnia granica](apps/planet-of-the-apes) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [Frantics](apps/frantics) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [That's You! / To Jesteś Ty!](apps/thats-you) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [Wordhunters / Łowcy słów](apps/wordhunters) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [Chimparty / Szymparty](apps/chimparty) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [Melbits World](apps/melbits-world) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [Erica](apps/erica) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [UNO](apps/uno) | 🧪 | 🧪 | 🧪 | 🧪 | — |

✅ sprawdzone na prawdziwym sprzęcie z PS4. 🧪 gotowe do wypróbowania: przechodzi testy z udawaną PS4, ale nikt jeszcze nie potwierdził całej gry na tym urządzeniu. `—` oznacza, że portu na to urządzenie nie ma. Wersja na 3DS wymaga modelu **New** (New 3DS, New 3DS XL, New 2DS XL).

## Język, obrót obrazu i adres PS4

Przy pierwszym uruchomieniu port pyta o język. Później zmienisz go w menu Open PlayLink: **przytrzymaj +** (Switch), **START** (Vita) albo **MENU** (Steam Deck) lub dotknij małego znaku z kodem języka, który widać poza rozgrywką. Krótkie naciśnięcie przycisku nadal należy do gry. W tym samym menu są:

- **Obraz**: poziomo albo pionowo, z lewym lub prawym bokiem konsoli na górze. Frantics, Szymparty i To Jesteś Ty! od razu startują pionowo, a Melbits World, Ukryty Plan, Erica i UNO poziomo. Na telefonie tej pozycji nie ma.
- **Adres IP PS4**: przed połączeniem, gdy gra nie widzi konsoli.

Teksty, które w trakcie gry przysyła PS4, są w języku ustawionym na PS4.

„Wiedza to Potęga” i „Dekady” mają wybór języka i adres na własnym ekranie startowym i nie używają tego menu.

## Bez plików z gier

Repozytorium zawiera tylko własny kod. Grafiki, dźwięki, czcionki, teksty, układ ekranów i ikona pochodzą z APK użytkownika. Nie dodawaj tu plików APK, wypakowanych zasobów ani gotowych paczek.

## Układ

| Ścieżka | Zawartość |
|---|---|
| `apps/<aplikacja>/app.json` | opis aplikacji dla strony |
| `apps/<aplikacja>/port` | kod portu: część wspólna i platformy |
| `apps/<aplikacja>/byo-apk` | narzędzie w Pythonie, które przygotowuje zasoby z APK |
| `apps/<aplikacja>/docs` | notatki z analizy oryginału |
| [`shared`](shared) | część wspólna dla portów: platformy, rysowanie, dźwięk, narzędzia |
| `web` | strona; `build_site.py` składa ją z opisów aplikacji |

## Kolejna aplikacja

1. Utwórz `apps/<nazwa>/` z plikiem `app.json` według [istniejącego](apps/knowledge-is-power/app.json). Platforma bez portu ma wartość `null`.
2. Moduł podany w `module` musi mieć funkcję `build(apk_path, target, program, progress)`, która zwraca gotową paczkę jako `bytes`. Pliki spoza katalogu narzędzia wymienia pole `shared`.
3. Dodaj budowanie programu do `.github/workflows/site.yml`.

Aplikacja może korzystać z kodu innej: „Dekady” to drugie wydanie portu „Wiedza to Potęga” (`make EDITION=decades`), więc ich `app.json` wskazuje na jego katalogi.

## Gałęzie

- `main`: wszystkie porty, na wszystkie platformy. To, co już sprawdzono na sprzęcie, zaznacza tabela na górze. Z niej powstaje [strona](https://szczuru.github.io/Open-Playlink/).
- `dev`: zmiany, które dopiero trafią do `main`. Ma własną [stronę testową](https://szczuru.github.io/Open-Playlink/dev/).

Publikacja jednej z nich przepisuje drugą bez zmian z działającej strony.

Program na iOS wymaga Maca, a GitHubowi często ich brakuje. Dlatego jest budowany tylko po zmianie swojego kodu, a programy z `main` (bez plików z gier) czekają w wydaniu `ios-programs`. Gdy nowego nie uda się zbudować, strona używa ostatniego wydanego. Nową aplikację dopisz do `.github/ios_programs.py`.

Program na Steam Decka to zwykły program na Linuksa (SDL2, OpenGL 2.1). Wspólna część leży w `shared/platform/deck`. Bez Decka można go obejrzeć na każdym Linuksie, a `--picture PLIK SEKUNDY` zapisuje obraz ekranu.

## Wersje

Wersję aplikacji zapisuje pole `version` w jej `app.json`, np. `1.0`. Stamtąd biorą ją programy na wszystkie konsole i strona, więc przy nowym wydaniu wystarczy zmienić ją w tym miejscu. PS Vita przyjmuje tylko zapis `NN.NN`, więc w jej systemie 1.0 to `01.00`.

Projekt nie jest związany z Sony Interactive Entertainment ani z Days of Wonder. Nazwy należą do ich właścicieli.
