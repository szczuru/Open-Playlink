# Połączenie Melbits World z PS4

Opis powstał z analizy aplikacji 1.9 (Unity 2017.4, IL2CPP). Kod: `shared/net/unet.*`, `port/core/wire.*`, `link.*`.

## Szukanie konsoli

Telefon wysyła `11 7E 26` na UDP 2154, na adres rozgłoszeniowy i po kolei do każdego adresu w sieci. PS4 odpowiada `10 7E` i opisem miejsca.

Opis miejsca jest zamaskowany (XOR z powtarzanym 12-znakowym kluczem aplikacji):

| | |
| --- | --- |
| `u8` | wersja, najwyżej 1 |
| `u16` | wersja protokołu, 0; większe liczby oznaczają, że aplikacja jest za stara |
| `u8` | 1 zwykły adres, 2 własna sieć konsoli |
| tekst, tekst | nazwa i hasło tej sieci (długość jak w .NET) |
| `i32`, `u8` | adres IP i liczba bitów sieci |
| `i32` | CRC-32 z własnym wielomianem `ed785313` i początkiem `fff4f2f0`, bajty odwrócone |

Ten sam opis jest w kodzie QR na telewizorze i w pierwszej wiadomości po połączeniu (32000); telefon sprawdza, czy trafił do właściwej konsoli.

## Transport: Unity LLAPI, UDP 1984

Pakiety wyglądają tak jak w [Frantics](../../frantics/docs/PROTOCOL.md). Dwa kanały: 0 niezawodny w kolejności i z dzieleniem długich wiadomości, 1 zwykły dla sterowania.
Wiadomość sterowania jest powtarzana przez chwilę na kanale 1, bo może zginąć; numer kolejny pozwala PS4 pominąć powtórki.

## Wiadomości: Unity HLAPI

`u16 LE długość`, `u16 LE typ`, treść. „packed” to zapis Unity o zmiennej długości. Dłuższe niż 924 bajty idą w kawałkach (typ 17).

Z PS4:

| | Treść |
| --- | --- |
| 61 | gracz: packed numer, dwa kolory po 4 `float`, bit „pokaż profil”, bit „pierwszy raz” |
| 50 | menu: JSON `{mainMenu, worldSelection, album}`, bit „pierwsze Melbity” |
| 97 | krok wstępu: packed |
| 51, 100 | czekanie: bit „patrz na TV”; 100 dodaje klucz tekstu i imię |
| 62 | przekazanie prowadzenia |
| 79, 81 | wybór Melbita: bity „gotowy” i „prowadzący”, lista ubrań; 81 skład Melbita i jego numer |
| 52 | początek poziomu: JSON `[{controlIndex, widgetType}]` (jedna albo dwie przeszkody), bit „prowadzący” |
| 57 | koniec poziomu: `i32` (1 wygrana, 2 przegrana), bity „świat skończony” i „nowy Melbit” |
| 65 | wibracja: packed milisekundy |
| 68, 69, 75 | wirus do potrząsania, z oczami, do ścierania; 73 alarm, 71 i 72 koniec |
| 89 | pauza: bit „czekaj”, JSON `{pause, sound:{music, sfx}}` |
| 87 | ktoś wyszedł: packed liczba graczy, bit „zagłosowano” |
| 66 | odmowa: połączenie się kończy i nie jest ponawiane |

Do PS4:

| | Treść |
| --- | --- |
| 49 | telefon: packed 0, bit „ma żyroskop”, packed numer telefonu (CRC-32 jego guid) |
| 77 | profil: guid, imię (do 10 znaków), obrót zdjęcia, bit odbicia, JPG 256×256 |
| 76, 101, 95 | wybór w menu (packed numer, bit „kliknięte”), poziom jako JSON `{"level":n}`, wstecz |
| 80, 81, 78 | następny Melbit, zmieniony skład, wybrany Melbit |
| 53–56, 98, 99 | koło, sprężyna, ruch telefonu, naciśnięcie, obrót o skok, rzut kulą; zawsze packed numer przeszkody i packed numer kolejny |
| 60, 67 | pokaż moją przeszkodę, przyspieszenie |
| 82, 83, 86, 71 | trafienia wirusów i ich koniec |
| 58, 48, 88, 90–94, 96 | gotowość, przyjęcie prowadzenia, pauza, głosowanie, od nowa, wyjście, głośność, wstęp |

Rodzaje przeszkód: 1 suwak ze sprężyną, 2 przycisk, 3 koło, 4 i 6 obracanie, 5 kula.

Skład Melbita to numery zasobów, CRC-32 tekstu `paczka_nazwa` (tak jak `Animator.StringToHash`): listy brył i ruchów (telefon bierze trzecie), ciało, ręce, siatka twarzy,
kolory twarzy, obrazek twarzy, uszy, dźwięki i lista ubrań.
