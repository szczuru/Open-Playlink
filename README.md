# Open-Playlink

Nieoficjalne porty aplikacji **PlayLink**, czyli telefonicznych kontrolerów do gier na PS4, na inne urządzenia.

**Strona do przygotowania portu: https://szczuru.github.io/Open-Playlink/**

Wskazujesz na niej własny plik APK i pobierasz gotową paczkę. APK nie jest nigdzie wysyłany, wszystko działa w przeglądarce.

*Unofficial ports of PlayLink companion apps (phone controllers for PS4 games). Use the page above with your own APK; it is processed in your browser and never uploaded.*

## Aplikacje

| Aplikacja | Switch | PS Vita | iOS | Steam Deck |
|---|---|---|---|---|
| [Knowledge is Power / Wiedza to Potęga](apps/knowledge-is-power) | działa, w testach | działa, w testach | pierwsza wersja | pierwsza wersja |
| [Knowledge is Power: Decades / Wiedza to Potęga: Dekady](apps/knowledge-is-power-decades) | pierwsza wersja | pierwsza wersja | pierwsza wersja | pierwsza wersja |
| [Hidden Agenda / Ukryty Plan](apps/hidden-agenda) | pierwsza wersja | pierwsza wersja | pierwsza wersja | pierwsza wersja |
| [Ticket to Ride / Wsiąść do Pociągu](apps/ticket-to-ride) | pierwsza wersja | pierwsza wersja | pierwsza wersja | pierwsza wersja |
| [Planet of the Apes: Last Frontier / Planeta Małp: Ostatnia granica](apps/planet-of-the-apes) | pierwsza wersja | pierwsza wersja | pierwsza wersja | pierwsza wersja |
| [Frantics](apps/frantics) | pierwsza wersja | pierwsza wersja | pierwsza wersja | pierwsza wersja |
| [That's You! / To Jesteś Ty!](apps/thats-you) | pierwsza wersja | pierwsza wersja | pierwsza wersja | pierwsza wersja |
| [Wordhunters / Łowcy słów](apps/wordhunters) | pierwsza wersja | pierwsza wersja | pierwsza wersja | pierwsza wersja |
| [Chimparty / Szymparty](apps/chimparty) | pierwsza wersja | pierwsza wersja | pierwsza wersja | pierwsza wersja |
| [Melbits World](apps/melbits-world) | pierwsza wersja | pierwsza wersja | pierwsza wersja | pierwsza wersja |
| [Erica](apps/erica) | pierwsza wersja | pierwsza wersja | pierwsza wersja | pierwsza wersja |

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

- `main`: wydane porty, na wszystkie platformy. Z niej powstaje [strona](https://szczuru.github.io/Open-Playlink/).
- `dev`: to samo i porty, które czekają na wydanie. Ma własną [stronę testową](https://szczuru.github.io/Open-Playlink/dev/).

Publikacja jednej z nich przepisuje drugą bez zmian z działającej strony.

Program na iOS wymaga Maca, a GitHubowi często ich brakuje. Dlatego jest budowany tylko po zmianie swojego kodu, a programy wydanych portów (bez plików z gier) czekają w wydaniu `ios-programs`. Gdy nowego nie uda się zbudować, strona używa ostatniego wydanego. Nową aplikację dopisz do `.github/ios_programs.py`.

Program na Steam Decka to zwykły program na Linuksa (SDL2, OpenGL 2.1). Wspólna część leży w `shared/platform/deck`. Bez Decka można go obejrzeć na każdym Linuksie, a `--picture PLIK SEKUNDY` zapisuje obraz ekranu.

## Wersje

Wersję aplikacji zapisuje pole `version` w jej `app.json`, np. `1.0`. Stamtąd biorą ją programy na wszystkie konsole i strona, więc przy nowym wydaniu wystarczy zmienić ją w tym miejscu. PS Vita przyjmuje tylko zapis `NN.NN`, więc w jej systemie 1.0 to `01.00`.

Projekt nie jest związany z Sony Interactive Entertainment ani z Days of Wonder. Nazwy należą do ich właścicieli.
