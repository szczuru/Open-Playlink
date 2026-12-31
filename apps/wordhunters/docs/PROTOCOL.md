# Połączenie Wordhunters z PS4

Opis powstał z analizy aplikacji 4.50.7 (Unity 2018.2, IL2CPP). Kod: `port/core/link.*`, `game.*`, `rounds.cpp`; biblioteka sieciowa Unity w `shared/net`.

## Szukanie konsoli

UDP, z portu 11129 do wszystkich na port 27777, przez 4 s co 0,2 s. Pakiet: `u16 BE długość`, tekst. Pytanie to `72b9b207-7983-4ef2-91d6-c6d52c36807b-request`,
odpowiedź `fdd15692-b7e9-4186-9c4c-c4037c33b340-reply<nazwa>::/<wersja>`; wersja musi być równa 1019. Jedna gra: aplikacja łączy się od razu, kilka: pokazuje listę.
Na iOS port pyta kolejno wszystkie adresy sieci, bo system nie pozwala zwykłym aplikacjom pytać wszystkich naraz.

## Transport

Unity LLAPI (opis w [Frantics](../../frantics/docs/PROTOCOL.md)), UDP 4444, ustawienia z `link.hpp`. Wiadomości HLAPI:

| Typ | |
| --- | --- |
| 200 | tekst: `u16 numer`, `u16 część` (ostatnia 9999), do 1300 bajtów |
| 201 | ping, gdy nic innego nie poszło; cisza przez 6 s kończy połączenie |
| 202 | koniec gry |
| 203 | potwierdzenie części |
| 204 | identyfikator telefonu, zaraz po połączeniu; PS4 odpowiada typem 203 |

## Teksty

JSON. Zmiana ekranu: `{"_msgtype_":"state","state":"AnagramSolverState_Device"}`. Dane: `{"_msgtype_":"listener","listener":"AnagramSolverState_Device",…}`; przychodzą
przed zmianą ekranu, więc każdy ekran je zapamiętuje. Telefon odpowiada tak samo do słuchacza `…_PS4`. Biblioteka gry odróżnia liczby całkowite od rzeczywistych po kropce,
dlatego czas zawsze ją ma (`0.0`). Pole `tsync` poprawia zegar.

| Ekran | z PS4 | do PS4 |
| --- | --- | --- |
| HandshakeSignIn | `secret`, `secretprogress` | `uid` (PlayerStatusListener) |
| ReviewPassport | | `size`, `name`, `photo` (JPG w base64), `photoParams` (PlayerStatusListener) |
| ReadyUp | `playerCount`, `oktogo` | `ready` (PlayerStatusListener) |
| ShowSecretWord | `secret`, `duration` | `finished` |
| ChooseDestination, ChooseHijacked | `a`, `b`, `time` | `choice`: `a` albo `b` |
| ChooseSabotageCard | `cards` (bity 1, 2, 4), `time`, `confirm` | `choice` (InFlightState) |
| AwardedSabotageCard | `cards`, `time` | |
| AddLettersToSecretWord | `letters`, `secret`, `current`, `duration`, `num` | `secret` (PlayerStatusListener) |
| AnagramSolver, Disemvoweled | `letters`, `vowels`, `time`, `round` | `solution`, `time`, `round` |
| WordBuilder, ExtendIt, WordSushi2 | `letters`, `spaces`, `time` | `solution`, `time` |
| Pairs | `subwords` (ze spacjami), `time` | `solution`, `time` |
| AlphabettyForgetty, OnceRemoved | `letters`, `time` | `score` albo `finished`, `word` |
| FindTheCombination2 | `letters`, `solution`, `colour`, `time`, `end` | `solution` |
| FindTheLetters | `grid`, `word`, `width`, `height`, `delay`, `time`, `typed` (punkty) | `word`, `typed`; `score` |
| WordFinder | `grid`, `width`, `height`, `time` | `word`; `score` |
| WordBlast | to samo i `tiles`, `ver` | `word`, `grid`, `ver`; `score` |
| WordSearch | `letters`, `width`, `height`, `time`, `colour`, `feedback`, `word`, `x`, `y`, `dx`, `dy`, `score` | `word`, `x`, `y`, `dx`, `dy` |
| LetterStack2 | `letters`, `word`, `time`, `lives`, `next`, `end` | `word`, `space`; `timeout` |
| RealOrFake | `seq`, `word`, `time`, `end` | `seq`, `answer`: kod litery `r`, `f` albo spacji |
| SkipInstructions | `end` | `skip` (PlayerStatusListener) |
| LeaveGame | | `forgetme` (PlayerStatusListener) |

`GameManager_Device` dostaje `language` zagadek: 0 angielski, 1 amerykański, 2 francuski, 3 niemiecki, 4 włoski, 5 hiszpański, 6 polski, 7 rosyjski, 8 hiszpański (Ameryka Łacińska).

## Ekrany

Liczby w kodzie (`kit.of(26)`) to numery obiektów sceny, które nadaje narzędzie z `byo-apk`, zawsze takie same dla tej wersji APK.
