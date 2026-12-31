# Połączenie Frantics z PS4

Opis powstał z analizy aplikacji 1.8 (numer 22247, Unity 2018.4, IL2CPP). Kod: `shared/net/unet.*`, `port/core/wire.*`, `link.*`.

## Szukanie konsoli

Zapytanie `SRCH` na UDP 987, tak jak w „Wiedza to Potęga”. Odpowiada PS4; aplikacja pokazuje te, które mają uruchomioną grę Frantics.
Konsola raz znaleziona zostaje na liście do wyjścia z niej.

## Transport: Unity LLAPI, UDP 7655

Liczby są w kolejności sieciowej, chyba że napisano inaczej.

Pakiet systemowy: `u16 0`, `u8 rodzaj`, `u16 numer`, `u16 sesja`, `u16 nadawca`, `u16 odbiorca`, dalej treść.

| Rodzaj | |
| --- | --- |
| 1 | połączenie: 19 bajtów, wersja i CRC ustawień |
| 3 | rozłączenie: 0 zwykłe, 4 brak miejsca, 9 inna wersja, 10 inne ustawienia |
| 4 | ping: 27 bajtów z czasami |

Pakiet z danymi: `u16 odbiorca`, `u16 numer`, `u16 sesja`, `u16 koniec okna potwierdzeń`, `u32 bity potwierdzeń`, wiadomości. Okno zaczyna się od 32 i przesuwa o 8.
Wiadomość: `u8 kanał`, długość (1 albo 2 bajty), treść. Kanał 0 jest pewny i w kolejności, kanał 1 niesie tylko najnowszy stan.
`0xFF` oznacza opakowanie pewnej wiadomości z jej numerem, `FE 00` kilka wiadomości razem. Po 5 s ciszy połączenie jest zerwane (błąd 6).

Są dwa zestawy ustawień: ping 500 ms (wersja 2, CRC `1e52e2b7`) i starszy ping 1500 ms (wersja 1, CRC `8b8c60b5`). Aplikacja próbuje pierwszego, a po błędzie 10 drugiego.

## Wiadomości: Unity HLAPI

`u16 LE długość`, `u16 LE typ`, treść. Większe niż 1400 bajtów idą w częściach (typ 17, po 1368 bajtów). Liczby „packed” to zapis Unity o zmiennej długości.

`typ = poziom * 100 + wiadomość + 100`. Poziomy: Cust, Auction, AuctionBC, Kings, Chair, Heavy, Hot, Psycho, Flap, Jog, Trappy, Bouncy, Walk, Prison, Secret, Ice, Chu, Lock,
Rocket, Bike, Final, Pass; `0xFE` to wiadomości wspólne:

| | Kierunek | Treść |
| --- | --- | --- |
| 0 | do PS4 | guid telefonu, `EU1AllLangs`, packed numer aplikacji |
| 1 | do PS4 | wczytane sceny |
| 2, 6 | z PS4 | gracz: guid, zwierzak, kolor, imię, zdjęcie |
| 3 | z PS4 | sceny do wczytania |
| 4, 5 | z PS4 | pauza, gra w tle |

Guid jest losowany przy pierwszym uruchomieniu i zapisany: po nim gra poznaje gracza, który wrócił.

W minigrach wiadomości 0–5 są wspólne (gotowość, pominięcie, kalibracja, wibracje…), a od 6 własne. Najważniejsza jest wiadomość ze stanem: powtarzane `u8 numer pola`, `wartość`;
nazwy i typy pól są w `wire.cpp`. Pole `UIState` mówi, który ekran pokazać:

0 pusty, 1 wstęp, 2 patrz na TV, 3 czekanie na innych, 4/5 runda wygrana/przegrana, 6/7 gra wygrana/przegrana, 8 przycisk, 9 proca, 10 przesuwanie, 11 koniec życia, 12 wybór gracza,
13 czas sabotażu, 14 za mało monet, 15 zegar, 16 wyłączony, 17 kalibracja, 18 sam ruch, 19 ponowne łączenie, 20 pominięcie; od 22 ekrany danej minigry.

Do PS4 idą między innymi: przechylenie (dwie liczby `half` i bit, najwyżej co 0,1 s, kanał 1), przycisk w dół i w górę, strzał z procy (wektor i bit wystrzału), przesunięcie, oferta w licytacji,
miejsce pułapki, zdjęcie (JPG 256×256) z imieniem i wybór zwierzaka.
