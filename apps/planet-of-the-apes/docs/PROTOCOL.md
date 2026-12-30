# Połączenie telefonu z „Planet of the Apes: Last Frontier"

Ustalone na podstawie aplikacji 1.1.1 (Unity, `Assembly-CSharp.dll`); sprawdzone testem z udawanym PS4, jeszcze nie z prawdziwym.

## Szukanie

Telefon pyta przez UDP 987 tak jak pozostałe gry (`SRCH * HTTP/1.1`, zob. `apps/knowledge-is-power/port/core/discovery.cpp`) i pokazuje konsole,
na których `running-app-name` to „Planet of the Apes: Last Frontier". Port wymaga tylko, żeby nazwa zawierała „Planet of the Apes", a adres wpisany
ręcznie jest używany bez sprawdzania.

## Pakiety

TCP, port 1000; gdy się nie uda, kolejne do 1010, na każdy najwyżej 10 s. Pakiet to bajt z rodzajem, długość tekstu (po 7 bitów, najmłodsze najpierw,
jak `BinaryWriter` w .NET) i tekst JSON w UTF-8.

| Nr | Nazwa | Kierunek | Treść |
| --- | --- | --- | --- |
| 0 | CONNECT_REQUEST | do PS4 | `device_id` (32 znaki, stałe), `device_model`, `platform`: „Android", `lang`: en, de, fr, it, es, ru, tr, pt, pl |
| 1 | CONNECTED | do telefonu | `{}` albo `player_id` |
| 2 | JOINED | do telefonu | `player_id`, `player_colour` („#RRGGBB"), `tiebreaker_hold_time` (ms, domyślnie 2000) |
| 3 | CLIENT_ACTION | do PS4 | zawsze `device_id`; dalej jak niżej |
| 4 | CHANGE_STATE | do telefonu | stan gry, jak niżej |
| 5 | KICK | do telefonu | koniec połączenia |
| 6 | KEEP_ALIVE | w obie strony | co 1 s; `null`, `{}` (kolor znów czarny) albo stan. Bez niego przez 30 s telefon uznaje połączenie za zerwane |

Czynności gracza:

- `{"type":"choice","choice":"Left"|"Right","node":…,"player_id":…}`
- `{"type":"key_press","key_name":…,"key_down":true|false,"player_id":…}`; nazwy: `Gamepad_DPad_Up/Down/Left/Right`, `Enter`, `BackSpace`, `Unused`,
  `Gamepad_Special_Right` (menu)

## Stan gry

Wielkość liter w nazwach nie ma znaczenia. Pola są czytane w tej kolejności:

| Pole | Skutek |
| --- | --- |
| `State` | `Loading` – czekanie; `Menu` – pad na ekranie; `Paused` – pad u gracza, który zatrzymał grę (`IsPausingPlayer`), u innych napis; `Tutorial` – pad bez postaci; `Game` |
| `ChoiceType` | `OneShot` – jeden przycisk; `Choice` – dwie odpowiedzi, a bez tekstów logo; `None` – czekanie z menu |
| `IsTiebreakerMode`, `HasTieBreaker` | dogrywka: odpowiedź trzeba przytrzymać przez `tiebreaker_hold_time`; decyduje gracz z `HasTieBreaker` (telefon drży co 0,5 s) |
| `ChoiceDirection` | co ten gracz wybrał wcześniej; bez `HasTieBreaker` ta strona nic nie robi |
| `CurrentNode` | odsyłane w `node` |
| `LeftChoiceText`, `RightChoiceText`, `LeftToneText`, `RightToneText` | teksty (tony są w oryginale ukryte) |
| `ColorValue` | kolor gracza |

Drgania: 200 ms przy nowym pytaniu, 20 ms po naciśnięciu, 25 ms co 0,5 s w dogrywce.
