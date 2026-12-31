# Połączenie Chimparty z PS4

Opis powstał z analizy aplikacji 1.2 (numer 15947, Unity 2018.4, IL2CPP). Kod: `shared/net/unet.*`, `port/core/wire.*`, `link.*`.

## Szukanie konsoli

Zapytanie `SRCH` na UDP 987, tak jak w „Wiedza to Potęga”. Gdy odpowie jedna konsola, aplikacja łączy się z nią sama, a gdy kilka, pokazuje listę.

## Transport: Unity LLAPI, UDP 7777

Pakiety wyglądają tak jak w [Frantics](../../frantics/docs/PROTOCOL.md). Ustawienia: wersja 1, CRC `7208ed7b`, ping co 500 ms, cisza kończy połączenie po 6 s.
Aplikacja łączy się pół sekundy po naciśnięciu; po zerwaniu próbuje jeszcze raz sama.

## Wiadomości: Unity HLAPI

`u16 LE długość`, `u16 LE typ`, treść; `typ = grupa * 100 + wiadomość + 100`. „packed” to zapis Unity o zmiennej długości.

Grupa `0xFE`:

| | Kierunek | Treść |
| --- | --- | --- |
| 0 | do PS4 | guid telefonu, packed numer aplikacji |
| 1 | z PS4 | gracz: guid, packed numer szympansa (0 pomarańczowy, 1 niebieski, 2 fioletowy, 3 zielony), zdjęcie, bit „od nowa”, sesja, język |

Grupa `0xFD`:

| | Kierunek | Treść |
| --- | --- | --- |
| 0 | z PS4 | wibracja: `u16` n i n liczb packed (wzór), `i32` długość (0–5: 25, 250, 500, 1000, 2000, 4000 ms, 6: 500 ms) |
| 1 | do PS4 | zdjęcie, JPG 256×256 |
| 2, 3 | do PS4 | wybór szympansa; aplikacja 1.2 ich nie używa |
| 4 | do PS4 | aplikacja w tle |
| 5 | z PS4 | stan: powtarzane `u8 numer pola`, wartość; nazwy i typy są w `wire.cpp` |
| 6, 7 | do PS4 | duży przycisk w dół i w górę: packed 0 |
| 8 | do PS4 | gra z listy dla testerów: packed gra, świat, tryb |
| 9 | do PS4 | menu: panel, przycisk, `float` 1 w dół albo 0 w górę, bit „od razu” |
| 10 | do PS4 | gra do kolejki: nazwa poziomu, packed świat (1 dżungla, 2 nawiedzony, 3 obcy, 4 piraci, 5 czarodziej) |
| 11 | do PS4 | ubranie szympansa: `u16` n i n liczb packed; wysyłane po połączeniu i po każdej zmianie |
| 12 | z PS4 | zdobyte gwiazdki: packed |

Pole `UIState` mówi, który ekran pokazać: 0 pusty, 1 wstęp, 2 patrz na TV, 3 czekanie na innych, 4/5 wygrana/przegrana, 6 duży przycisk, 7 wybór konsoli, 9 lista gier dla testerów,
10 zdjęcie, 11 menu.

`ControlStateJson` to `{PanelName, CustomGameKeys, DisabledButtonsOnActivePanel}`. Przycisk menu trzeba przytrzymać przez sekundę (strzałkę wstecz pół sekundy);
czas liczy też PS4, dlatego puszczenie wysyła 0, a dotrzymanie do końca nic.

Pozostałe pola ekranu 6: `CurrentGameMechanic` (1–7, wybiera podpowiedź i rodzaj wibracji), `ActionButtonInteractable`, `ActionButtonDoAttract`, `ShouldShowTapText`, `ActionButtonText`,
`IsInBongoTime`, `IsOwningCoconut`, `GameSpecificParam` (1 wiadro, 2 ul, 3 ananas).
