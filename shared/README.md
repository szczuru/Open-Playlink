# Część wspólna

Używają jej porty od „Ukrytego Planu” wzwyż. „Wiedza to Potęga” powstała wcześniej i ma własne odpowiedniki; kilka jej plików (JSON, UDP, `gpu.hpp`, biblioteki stb) jest używanych także tutaj.

| Ścieżka | Zawartość |
|---|---|
| `core/program.hpp` | czym port jest dla platformy (`Program`) i co od niej dostaje (`Machine`) |
| `core/painter.*` | obrazy, ramki i teksty zamieniane na trójkąty |
| `platform/common` | rysowanie procesorem (Switch, testy) i mikser dźwięku |
| `platform/<platforma>` | program główny i `app.mk`, który dołącza Makefile portu |
| `byo` | wspólna część narzędzi: sprawdzenie APK, składanie paczek, czcionki |

Nowy port tworzy `createProgram`, `soundFiles` i `kAbout` oraz krótkie pliki Makefile dla platform, jak w `apps/hidden-agenda/port/platform`.
