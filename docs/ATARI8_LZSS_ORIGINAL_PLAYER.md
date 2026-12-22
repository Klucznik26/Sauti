# LZSS POKEY — oryginalny dekompresor 6502

2026-12-22. Dodano opcjonalną kontrolę niezmienionych playerów dmsc
z `lzss-sap`, rewizja `64d3542163a52899c1f4d3a23185f3f5395b7e92`.
Kod produkcyjnego dekodera, POKEY, CPU, NASM i ABI pozostaje bez zmian.

## Zakres

Oryginalny kompresor tworzy strumienie current 8/12/16 z własnych danych
SAP-R. Niezmienione `asm/playlzs.asm`, `playlzs12.asm` i `playlzs16.asm`
są kopiowane do katalogów wynikowych i składane przez zewnętrzny MADS.
Sonda wykonuje ich rzeczywiste instrukcje na CPU Sauti, obserwując zapisy
do dziewięciu rejestrów POKEY. Wynik każdej ramki porównuje z natywnym
dekompresorem oraz kanonicznymi bajtami danych wejściowych.

To trzecia droga odtworzenia tych samych danych: kompresor pochodzi
z zewnętrznego projektu, a jego oryginalny dekompresor jest kodem 6502,
nie przeniesionym algorytmem Sauti. **CPU wykonujący ten kod pozostaje
jednak CPU Sauti**, więc nie jest to niezależny odbiór całego 6502.
Player, kompresor, MADS, źródła i binaria są przypięte skrótami.
Żaden obcy kod ani gotowy player nie trafia do biblioteki lub repozytorium.

| Własny profil danych | Ramki na wariant | Badana sytuacja |
| --- | ---: | --- |
| mixed | 512 | serie stałe i pseudolosowe przejścia |
| overlap | 1024 | okres 17 bajtów, kopie i granice okien |
| repeat | 1536 | długie serie po 384 ramki, przejścia i zawijanie historii |
| skipped | 512 | stałe pomijane rejestry i zmieniający się AUDF1 |

Wszystkie 12 kombinacji danych i profili current przechodzi:
**10752 ramki, 84504 rzeczywiste zapisy POKEY i 1685830 instrukcji CPU**.
Rejestry są zgodne bajtowo z obydwoma wzorcami, a natywny EOF następuje
przy tej samej logicznej liczbie ramek co oryginalny test końca playera.
Każda kopia źródła ASM pozostaje identyczna z przypiętym oryginałem;
nie wstrzykuje się liczników, historii lub wyniku do kodu natywnego.

## Co oznacza zwolnienie RTC

Oryginalne playery czekają na zmianę bajtu RTC pod adresem 20. Harness
zwiększa ten bajt przy wejściu do oryginalnej pętli odpytywania — łącznie
10740 razy. Nie pomija instrukcji pętli, ale **nie emuluje rzeczywistego
VBI ani pełnego okresu klatki**. Kolejność rzeczywistych zapisów jest
obserwowana, lecz porównywane są zatrzaśnięte rejestry na granicach ramek,
nie czasy lub kolejność zapisów wobec atomowego wejścia SAP-R.
Nie zaliczono fizycznego czasu POKEY, fazy początkowej ani PCM/brzmienia.

Błędna kopia natywnego dekodera zwiększa wskaźnik źródła kopii o dwa
zamiast o jeden. Jest funkcjonalnie odrzucana w **11 profilach**. Profil
8/overlap przechodzi: okres 17 nie mieści się w jego 16-bajtowym oknie,
więc ten strumień nie wymaga testowanej ścieżki dopasowań. Zapisano go
jako kontrolę, bez liczenia jako wykrycia mutacji. Wcześniejszy skrypt
niesłusznie wymagał odrzucenia wszystkich 12; jego nieudany wynik i dane
pozostają oddzielnie. Brak błędów sanitizerów w kontrolach funkcjonalnych.

## Odtworzenie

Wymagane są osobno uzyskane źródła dmsc `lzss-sap`, oryginalny kompresor
i MADS. Runner sprawdza konkretne SHA-256 źródeł C/ASM przed użyciem;
nie przyjmuje automatycznie nowej rewizji.

```sh
ASAN_OPTIONS=detect_leaks=0 python3 tests/probe_atari8_lzss_player.py \
  /katalog/lzss-sap /katalog/lzss build/nowy-pomiar-playera \
  --mads /katalog/mads
```

Opcjonalna gałąź zwykłej bramki:

```sh
LZSS_ORIGINAL_SOURCE_DIR=/katalog/lzss-sap \
LZSS_SAP_ENCODER=/katalog/lzss MADS=/katalog/mads make test-atari8-lzss
```

Bez `LZSS_ORIGINAL_SOURCE_DIR` nowe zewnętrzne porównanie jest pomijane.
Katalog wyników musi być nowy; programy, ślady komend, statusy i hashe
są zachowywane również przy błędzie. C sondy, CPU i natywnego dekodera
ma ASan/UBSan, LSan wyłączony. Zewnętrzny kompresor i MADS są istniejącymi
binariami, bez przypisywania im instrumentowania sondy.

Dowody lokalne: `build/lzss-original-6502-audit/durable-v1/verified.json`,
pełne dane `durable-v1/`, `negative-v2/verified.json` i zachowane
`negative-v1/` oraz prototypy `pilot-v1/`, `matrix-v1/`. Dokładną nową
opcjonalną gałąź shell bramki wykonano osobno (`hook-v1/terminal.json`);
nie powtarzano niezmienionej całej regresji pięciu rodzin.

Wynik nie obejmuje legacy, niestandardowych pól tokenów, ogonów exact,
podutworów, rzeczywistych plików muzycznych lub całego celu pięciu rodzin.
Ich wcześniejsze odbiory zachowują własny zakres; nie rozszerzono go
na oryginalny player na podstawie tych 12 własnych strumieni.
