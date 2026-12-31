# Połączenie Eriki z PS4

Ustalone z aplikacji 1.1. Port nie był jeszcze sprawdzony z prawdziwą grą.

## Szukanie i łączenie

Konsole znajduje zwykłe zapytanie PS4 na UDP 987 (jak w innych portach). Potem telefon łączy się po TCP z portem **12100**.
Jedna próba trwa do 5 s, wszystkie razem do 30 s. Liczby są little-endian, a każdy pakiet zaczyna się tak: `s32 długość całości, s32 numer`.

| Kierunek | Numer | Treść |
| --- | --- | --- |
| telefon | 0 | `u16 0, u16 1` – wersja |
| PS4 | 0 | `s32 wynik, u16, u16` – 0 i 2 oznaczają połączenie |
| telefon | 1 | rozłączenie |
| PS4 | 1, 0x80000000 | dane gracza, błąd; bez znaczenia dla pada |

Po połączeniu telefon wysyła w pakiecie 2054 swój opis: `s32 długość, JSON, 0`. Cisza PS4 dłuższa niż 15 s kończy połączenie.

## Od PS4: co pokazać

Treść zaczyna się w 12. bajcie. Liczba `fixed` to `s16` części całkowitej i `u16` ułamka (dzielone przez 65535).

| Numer | Treść |
| --- | --- |
| 0x801 | przesunięcia: `s32 ile`, każde `s32 id, fixed x, y, dx, dy`, tekst zakończony zerem |
| 0x802 | przeciąganie: `s32 rodzaj` (2 – dwa palce), `s32 ile`, każde `s32 id, s32, fixed x, y`, dwie składowe kierunku |
| 0x803 | `s32` – można ścierać |
| 0x800 | wszystkie powyższe po kolei, `s32` liczba wyborów, `s32` podpowiedź (1 stuknij, 2 przesuń, 3 wyjdź), tekst z nazwą sieci |

## Od telefonu: co robi gracz

Raz na klatkę, o ile jest co wysłać, idzie pakiet 0x800 złożony z mniejszych, o takiej samej budowie:

| Numer | Treść |
| --- | --- |
| 512 | dotyk: `s32 faza` (0 początek, 1 ruch, 2 koniec), `s32 palec, s32 x, s32 y` |
| 1024 | obrót: `s32 0`, azymut, pochylenie i przechylenie w radianach razy 10 000 000 |
| 1025 | pauza: `s32 0` |
| 1026 | nic się nie dzieje; po 5 s ciszy |

Punkt ekranu jest liczony względem środka obrazu 1920 × 1080. Na ekranie pionowym wysokość, a na poziomym szerokość jest mnożona przez 16/9,
więc współrzędne mogą wyjść poza ten obraz.
