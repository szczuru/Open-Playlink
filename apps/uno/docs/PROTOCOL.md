# Połączenie UNO z PS4

Ustalone z aplikacji 1.0.2. Port nie był jeszcze sprawdzony z prawdziwą grą. PS4 musi być w trybie „Mobile Device”.

## Szukanie i łączenie

Telefon wysyła tekst `playlink_uno` po UDP na port **4777**, rozgłoszeniowo. PS4 odpowiada obiektem `ConsoleSystemInfo` (`ConsoleSystemName`, `WifiName`).
Potem telefon łączy się po TCP z tym samym portem. Gdy znany jest adres, port pyta też wprost.

## Wiadomości

`u32 długość` (big-endian), a po niej obiekt .NET zapisany przez `BinaryFormatter` (NRBF):

| Pole `UNOPlayLink.MessageHead` | Znaczenie |
| --- | --- |
| `m_MsgId` | `u16`, numer z tabel niżej |
| `m_MsgIndex` | `u32`, kolejny numer wiadomości |
| `m_MsgBody` | obiekt, liczba, tekst albo nic |

Bicie serca to numer 9 (`HeartBeatMessage`), wysyłane co 2 s. Po 16 s ciszy port uznaje połączenie za zerwane.

Część próśb ma numer `CurrentSyn`; PS4 potwierdza go w wiadomości 23 (`CurrentAck`). Do tego czasu oryginał blokuje ekran. Port czeka najwyżej 12 s.

## Menu i pokój

| Numer | Kierunek | Treść |
| --- | --- | --- |
| 41 → 14, 42 | telefon → PS4 → telefon | logowanie (nazwa, awatar), własny numer, lista graczy i kto jest pierwszy |
| 0 | telefon | naciśnięcie przycisku pada, którym telefon steruje menu na telewizorze |
| 1, 4, 6, 8 | telefon | wybór karty menu, kart tematycznych, zasady, ustawienia |
| 3, 5, 7 | PS4 | stan talii, zasad partii, ustawień |
| 15, 16, 17 | PS4 | pokój: kto wszedł i kto wyszedł |
| 58 / 59 | telefon / PS4 | gotowość |
| 20 | PS4 | odliczanie do gry |
| 29 / 31 | PS4 / telefon | pytanie z PS4 i odpowiedź |
| 12, 13 | PS4 | powrót do menu (nazwa menu) albo do tytułu |
| 110–121 | PS4 | pokój w sieci |

## Partia

| Numer | Kierunek | Treść |
| --- | --- | --- |
| 67, 66 | telefon | wejście do gry, wczytane (powtarzane co sekundę do 85) |
| 85, 82 | PS4 | początek: miejsce gracza i lista graczy; rozdane karty |
| 83, 84 | PS4 | czyja kolej i kierunek; które karty można zagrać, kara do dobrania |
| 69, 72 | telefon | zagrana karta, dobranie |
| 96, 92, 88 | PS4 | ktoś zagrał, dobrana karta, kara |
| 93 → 68 → 97 | PS4, telefon, PS4 | wybór koloru |
| 95 → 74 → 127 | PS4, telefon, PS4 | siódemka: z kim zamiana rąk; 94 to nowe karty |
| 91 / 73 / 118 | PS4 / telefon / PS4 | „UNO!”, sprawdzenie, wskoczenie z kartą |
| 70 / 98 | telefon / PS4 | sprawdzenie karty +4 i jego wynik |
| 71 / 103 | telefon / PS4 | zagrać albo zatrzymać dobraną kartę |
| 123, 124, 125 / 78 | PS4 / telefon | karty tematyczne i ucieczka |
| 101, 102 / 75, 76 | PS4 / telefon | pauza i jej przyciski |
| 106, 108 / 77 | PS4 / telefon | dołączenie w trakcie |
| 104, 105, 86 | PS4 | początek i koniec rundy, koniec partii |
| 122 | PS4 | krok samouczka |

Miejsca przy stole mają numery 0–3, a kolory 0–3 w kolejności z gry; 4 oznacza kartę bez koloru.

Karta to numer `IndexOfGuid`: 0–99 to cztery kolory po 25 kart (0, dwa razy 1–9, stop, zmiana kierunku, +2), 100–103 zmiana koloru, 104–107 kolor +4,
od 108 karty tematyczne.

Wiadomości 56, którą oryginał opisuje producentowi zachowanie gracza, port nie wysyła.
