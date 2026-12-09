# MIX1, YMT1 i YMT2 — próbkowe podformaty ST-Sound

<span style="color: #006A4E;">wykonane 2026-12-09</span> (zamknięte decyzją właściciela; granice niżej pozostają) — dekoder działa przez publiczne API (surowy plik i LHA LH0/LH5), jest zgodny **bit w bit** z oryginalnym `Ym2Wav` ST-Sound na dwóch prawdziwych plikach (tryb zgodności), przeszedł testy z mutantami, fuzzing i ASan/UBSan. Brak prawdziwego pliku YMT2 (tylko fixtury syntetyczne).

## Zakres

| Format | Sygnatura | Co to jest | Dekoder |
|---|---|---|---|
| MIX1 | `MIX1LeOnArD!` | blok(i) 8-bitowych próbek odtwarzane po kolei, każdy z własną częstotliwością i liczbą powtórzeń | `sauti_decoder_ymt.c` |
| YMT1 | `YMT1LeOnArD!` | tracker próbek: do 16 głosów, ramki co `player_rate`, nuta = numer próbki („digidrum”), głośność, częstotliwość | to samo |
| YMT2 | `YMT2LeOnArD!` | jak YMT1, tablica próbek ma długość powtórzenia i przesunięcie częstotliwości (bity 28–31 flag) | to samo |

Wyjście: 44100 Hz, mono, float. Pliki w archiwum LHA (poziom 0, LH0/LH5) otwiera ten sam, już istniejący natywny czytnik: rozszerzono tylko sprawdzanie sygnatury po rozpakowaniu. Biblioteka zgłasza kodek `ym` z profilem `MIX1`/`YMT1`/`YMT2` i tagami `title`/`artist`/`comment` (te same reguły kodowania co YM5/YM6).

## Źródła (nie kopiowano kodu)

Układ nagłówków i algorytmy odtwarzania opisano na podstawie opisów formatu i odczytu zachowania odniesienia: ST-Sound (Arnaud Carré; licencja MIT w repozytorium, nagłówki źródeł dodatkowo w stylu BSD) oraz struktury z OpenCP `ymtype.cpp` (GPL-2.0-or-later: użyto wyłącznie faktów o układzie pól, nie kodu). Implementacja w `src/decoders/retro/atari/sauti_decoder_ymt.c` jest autorska, w C (bez NASM: pętle to odczyt próbki i interpolacja).

## Układ (wszystko big-endian)

**MIX1:** `0` id, `4` `LeOnArD!`, `12` atrybuty (bit 0 = próbki ze znakiem), `16` rozmiar próbek, `20` liczba bloków; od `24` tabela po 12 B (`start` w buforze próbek, `długość`, `powtórzenia` u16, `częstotliwość` u16); potem trzy napisy zakończone zerem (tytuł, autor, komentarz) i dane próbek. Bez bitu 0 bajty są offset-binarne (XOR 0x80).

**YMT:** `12` liczba głosów u16, `14` `player_rate` u16, `16` liczba ramek u32, `20` pętla u32 (ignorowana także przez ST-Sound), `24` liczba próbek u16, `26` flagi u32; trzy napisy; tablica próbek (YMT1: rozmiar u16 + dane; YMT2: rozmiar u16, długość powtórzenia u16, słowo ignorowane u16 + dane); zdarzenia: `ramki × głosy` rekordów po 4 B (`nuta`, `głośność`, `częstotliwość` wysoki i niski bajt). Flaga bit 0 = układ przeplatany bajtami (`bajt = (głos*4 + pole) * liczba_ramek + ramka`). YMT2: `przesunięcie = flagi >> 28`.

## Zachowanie odtwarzania

- **MIX1:** blok gra `powtórzenia` razy (**0 = raz**, bez górnego limitu; limit 32 w ST-Sound dotyczy tylko szacowania czasu), potem następny; po ostatnim koniec (bez pętli). Pozycja w Q32; po zmianie bloku zachowywana jest tylko część ułamkowa. Ostatnia próbka bloku nie ma sąsiada do interpolacji.
- **YMT:** w każdej ramce głos z częstotliwością 0 milknie; inaczej ustawia głośność (`& 63`) i bit pętli (`& 0x40`), a nuta ≠ `0xFF` zaczyna próbkę od początku. Tablica głośności: `(s − 128) · (256 / głosy) · głośność / 64`. Pętla: gdy pozycja dojdzie do końca próbki, z bitem pętli cofa się o długość powtórzenia, bez — głos milknie. Czas ramki: `44100 / player_rate` próbek (ułamek zachowany; tryb zgodności obcina do liczby całkowitej).
- **Interpolacja:** domyślnie liniowa między sąsiednimi próbkami (jak w trybie jakości ST-Sound, `_LINEAR_OVRS`; tablica głośności YMT stosowana przed interpolacją). `sauti_decoder_ymt_set_interpolation(d, 0)` włącza zwykłe przytrzymanie próbki.
- **Tryb zgodności z ST-Sound:** `sauti_decoder_ymt_set_stsound_compat(d, 1)` odtwarza obcięte kroki stałoprzecinkowe (12 bitów w MIX1, 16 w YMT) i całkowitą liczbę próbek na ramkę. Domyślny tryb używa dokładnych kroków: ST-Sound odtwarza MIX1 7825 Hz o **ok. 0,1 % za nisko** (krok 726 zamiast 726,7), więc po dłuższym bloku różni się położeniem próbek o dziesiątki próbek.

## Weryfikacja

| Sprawdzenie | Wynik |
|---|---|
| `make test-ymt`, `test-ymt-sanitize` (ASan/UBSan/LeakSanitizer) | PASS: dokładne wyrocznie (krok 1, 1/2, 1/4, ułamek z przeniesieniem liczony niezależną symulacją po próbkach), przeplot, pętle, miksowanie, przesunięcie YMT2, interpolacja i tryb zgodności z własną symulacją stałoprzecinkową, seek = odczyt od początku, 30 000 zmutowanych plików |
| `make test-ymt-mutants` | 45/45 mutantów zabitych (pominięte 5 mutantów równoważnych, opisanych w skrypcie) |
| `make test-maktabasauti-ymt` | PASS: surowy plik, LH5 i LH0, profil, tagi, seek, uszkodzony CRC, ucięty plik |
| `make fuzz-ymt FUZZ_SECONDS=120` | 693 038 przebiegów bez błędów; **fuzzer znalazł realny błąd** (przepełnienie 32-bitowe w interpolacji YMT przy pełnej różnicy sąsiednich próbek), naprawiony 64-bitowym iloczynem, jest test regresji i mutant |
| porównanie z `Ym2Wav` na **Union Tcb 2.ym** (MIX1, 15 bloków, 1 430 063 próbki) | tryb zgodności: **wszystkie próbki identyczne** (ST-Sound dopisuje 465 próbek ciszy do pełnego fragmentu zapisu); w trybie domyślnym korelacja spada przez opisaną wyżej różnicę kroku |
| porównanie z `Ym2Wav` na **YMKNUCK.YM** (YMT1, 3 głosy, 48 289 500 próbek ≈ 18 min) | tryb zgodności: identyczne 99,9997 % próbek; jedyna różnica to końcowe 732 próbki, których ST-Sound nie zapisał (ostatni fragment zapisu niepełny) |

## Granice (uczciwie)

- Brak prawdziwego pliku **YMT2** (nie ma go w zbiorze próbek ST-Sound): różnice YMT2 (tablica próbek, przesunięcie częstotliwości) sprawdzone tylko fixturami według opisu.
- Pole `music_loop` jest czytane, ale — jak w ST-Sound — nie używane: dekoder kończy utwór po ostatniej ramce, bez pętli.
- Nuta spoza tablicy jest ignorowana (ST-Sound czyta wtedy poza tablicą).
- Przy pełnej różnicy sąsiednich próbek ST-Sound liczy interpolację w 32 bitach (przepełnia), a tu jest 64-bitowo; oba wyniki zgadzają się wszędzie poza tym przypadkiem.
- Limity pliku: do 16 głosów, 1000 klatek/s, 1024 próbek, 64 M zdarzeń, 1 M bloków MIX1; długość wyniku do 2^30 próbek (≈ 6,7 h): ogranicza też pracę przy otwieraniu pliku. Seek w YMT odtwarza stan od początku (koszt proporcjonalny do pozycji).
- To odtwarzanie próbek cyfrowych, a nie układu YM2149; nie ma tu syntezy PSG (opis w `YM_SUPPORT_STATUS.md`).
