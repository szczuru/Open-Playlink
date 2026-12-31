# Połączenie That's You! z PS4

Opis powstał z analizy aplikacji 1.6 (Unity 2017.4, IL2CPP). Kod: `port/core/client.*`; łącze w `apps/knowledge-is-power/port/core/{discovery,transport,wire}.*`.

## Szukanie konsoli i łącze

Zapytanie `SRCH` na UDP 987, tak jak w „Wiedza to Potęga”. Gra przedstawia się w nim jako `It's Who You Know`.

Dalej to samo łącze UDP co w „Wiedza to Potęga”, ale z innymi znacznikami na początku pakietów (`client.cpp`, `kip::wire::marks`). Telefon wysyła na port 9066, a odbiera na 9060;
do obu dodaje się `UDPPortOffset` z wiadomości `AssignPlayerIDAndSlotMessage`. Próba połączenia trwa 10 s, a po 17 s ciszy połączenie jest zerwane.

Wiadomości to JSON, zdjęcia idą osobno jako JPG z numerem `TransferID` zapowiedzianym w wiadomości.

## Początek

`InterfaceVersionMessage` musi mieć wersję `2016_07_12_1645`, inaczej telefon się rozłącza. Po `SessionStateMessage` telefon wysyła `ClientRequestPlayerIDMessage` ze swoim numerem `UID`
(losowany raz i zapisany: po nim gra poznaje gracza, który wrócił), a PS4 odpowiada numerem gracza i miejscem.

## Polecenia PS4

`PartyCommand` ma pola `action` i `time`, czyli opóźnienie w sekundach:

| action | |
| --- | --- |
| 1 | nic do roboty |
| 2 | zdobyte jokery |
| 3 | odpowiedzi: `ImageGUIDs`, `roundID`, `jokersEnabled`, `questionBarText` |
| 4, 14 | przycisk „Kontynuuj”, przytrzymanie zaczynające grę |
| 5 | czekanie: `HoldingScreenType`, `HoldingScreenText` |
| 7, 8, 12 | rysowanie, tekst, zdjęcie do rysowania |
| 9 | tło: `Scenario` |
| 15 | koniec gry |
| 16–19, 24, 28 | koniec czasu: wyślij odpowiedź, jokera, tekst, rysunek, zdjęcie miny, szybki rysunek |
| 20 | pytania graczy; port odmawia (`UGCDeclinedMessage`) |
| 21, 22 | paczka poleceń |
| 23, 25, 27 | naśladowanie miny, szybkie zdjęcie, szybki rysunek |
| 29, 30 | pauza i jej koniec |
| 31 | profil gracza |

`HoldingScreenType`: 1 nic, 2 ktoś rysuje, 3 ktoś robi zdjęcie, 4 patrz na TV, 5 przygotuj się do szybkiego rysunku, 6–8 tekst.

Rodzaj rundy (`RoundType`, `roundID`): 1 szuflada, 2 czyjś portret, 4 zdjęcie, 8 rysunek na gazecie, 16 własny portret, 32 uzupełnij zdanie, 64 naśladowanie, 128 co wolisz, 256 szybki rysunek.

## Odpowiedzi telefonu

| Wiadomość | `Response` | Treść |
| --- | --- | --- |
| `AnswerIndexResponseMessage` | 1 | `AnswerIndex`, od 1 |
| `JokerConsumedResponseMessage` | 2 | `jokerConsumed` |
| `ContinuePressedResponseMessage` | 3 | |
| `UsePicPressedResponseMessage` | 4 | po wysłaniu zdjęcia do rysowania |
| `TextAnswerReponseMessage` | 5 | `Text`, długie słowa podzielone po 17 znaków |
| `UGCDeclinedMessage` | 7 | |
| `StartGameButtonPressedResponseMessage` | 9 | |
| `DeviceInfoMessage` | 10 | rodzaj urządzenia |
| `TopDrawerPhotoTakenResponseMessage` | 11 | |

Do tego `ClientPlayerProfileMessage` (imię i karta), `ClientSendChatLogMessage` (czat) i `ClientImageResourceContentTransferMessage` ze zdjęciem 480×640:
1 rysunek, 2 portret, 3 zdjęcie do rysowania, 4 naśladowanie, 5 szybkie zdjęcie. Brakujące zdjęcia telefon zamawia przez `RequestResourceMessage`.
