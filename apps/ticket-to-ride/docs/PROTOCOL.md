# Protokół Ticket to Ride (PlayLink)

Ustalony na podstawie aplikacji na Androida 2.7.2. Z prawdziwą PS4 jeszcze niesprawdzony. Kod: `port/core/link.cpp`.

## Znajdowanie gry

1. Telefon rozsyła na port UDP 987 tekst `SRCH * HTTP/1.1\ndevice-discovery-protocol-version:00020020\n`. Każda odpowiedź `HTTP/1.1 …` daje adres PS4.
2. Pod ten adres, na port 12100, wysyła zwykłe zapytanie DNS (PTR) o `_t2rdaysofwonder._tcp.local`.
3. Odpowiedź ma rekordy PTR (nazwa gry; TTL 0 oznacza, że zniknęła), SRV (port TCP), TXT i A. W TXT są `platform=generic`, `gameStatus` i `expectedPlayers` (identyfikatory graczy, na których gra czeka).

Do gry, która czeka na tego gracza, do ostatnio używanej albo do jedynej telefon dołącza sam po 3 s.

## Połączenie TCP

Ramka: typ (u32), długość (u32), treść. Liczby są big-endian, a treść to Protocol Buffers.

| Typ | Znaczenie |
|---|---|
| 1 | wiadomość |
| 2 | podtrzymanie, po 3 s bez wysyłania |
| 3 | przedstawienie się, pierwsza ramka obu stron: 2 nazwa, 3 numer, 4 kontekst |
| 4 | część długiej wiadomości: numer (u32), pełna długość (u32), do 100 000 B |

Po 20 s ciszy połączenie uznaje się za zerwane. Telefon przez 30 s próbuje wrócić.

## Od telefonu

`LocalQuery`: 1 powitanie, 2 ruch, 3 wiadomości spoza gry.

- **Powitanie**: 1 nazwa, 2 uuid, 3 kolor (żółty, zielony, czerwony, niebieski, fioletowy), 4 wersja = 1, 5 wersje 19 map (`1` mapa, `2` wersja).
- **Ruch**: 1 `T2RMulticast`, 2 numer ruchu.
- **Spoza gry**: 1 uuid, 2 pary klucz i wartość: `PlayerName`, `PlayerColorIndex`, `FirstToPlay`, `MapName` (np. `usMap`), `SeatIndex` z `SeatName` (typ bota albo `empty`), `StartGame`, `WithdrawGame`.

## Od PS4

`LocalResponse`, obsługiwane w tej kolejności:

| Pole | Treść |
|---|---|
| 1 | powitanie: 1 błąd, 2 stan gry, 3 ustawienia, 4 kolor, 5 wznowienie, 6 wersja |
| 8 | nowe ustawienia |
| 2 | początek gry |
| 7 | klucze i wartości: `ConsoleEntitlements` (posiadane dodatki, rozdzielone średnikami), `ShowEndOfGame` i inne |
| 3 | miejsca: 1 gracz {1 uuid, 2 nazwa, 3 połączony, 4 bot, 5 miejsce, 6 gospodarz, 7 kolor}, 3 liczba miejsc |
| 5 | ruch dowolnego gracza |
| 6 | usunięcie z gry |
| 9 | cały stan gry |

Pierwszy telefon jest gospodarzem: wybiera mapę i boty oraz zaczyna grę.

**Ustawienia**: 1 ziarno losowania, 2 mapa, 3 liczba graczy, 4 kto zaczyna (od 0), 5 gracze {1 kolor, 3 bot}.

**Stan gry**: 1 ustawienia, 2 ruchy, 6 pierwsze bilety graczy {1 gracz, 2 wybór, 3 prośba}, 7 koniec.

## Ruchy

`T2RMulticast`: 1 numer, 2 gracz **od 0**, 3 suma kontrolna, 4 zdarzenie. W zdarzeniu gracz i miejsce odkrytej karty są liczone **od 1**.

| Pole zdarzenia | |
|---|---|
| 1, 2 | typ, gracz |
| 3, 4 | trasa, miasto |
| 5 | karty |
| 6 | miejsce odkrytej karty |
| 8 | bilety |
| 9, 10 | spółka; `1`, gdy akcja jest dla nieobecnego gracza (wysyłane tylko wtedy) |
| 11, 12 | liczba krótkich i długich biletów |
| 13 | technologia, numer w kolejności menu |
| 14 | element torów |

| Typ | Ruch |
|---|---|
| 1 / 2 | trasa / dworzec |
| 3 / 7 | prośba o bilety / **oddane** bilety |
| 4 / 5 | karta odkryta / zakryta |
| 14 | dopłata w tunelu, pusta lista kart to rezygnacja |
| 15 / 17 | **zatrzymane** pierwsze bilety / prośba o pierwsze bilety (Niemcy) |
| 16 | akcja (Pensylwania) |
| 18 / 19 | technologia / oddanie jednorazowych (Wielka Brytania) |
| 20 / 21 | element torów / rezygnacja (Francja) |

Telefon wykonuje swój ruch dopiero, gdy ten wróci z PS4. Losowanie to `minstd` (mnożnik 48271) z ziarnem z ustawień, więc wszystkie urządzenia mają tę samą talię. Z tego powodu ruchy, także wybory pierwszych biletów, trzeba wykonywać w kolejności PS4.
