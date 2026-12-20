# POKEY — ponowne łączenie timerów i przeplatane filtry

Stan: 2026-12-20. Kod przyjęty to v39 (`d78a6e80`). Poprawki v41–v43
są robocze; pełny odbiór łącznego v43 pozostaje otwarty.

## Zakres sondy

`tests/probe_atari8_pokey_relink_reference.c` odtwarza legalne zapisy
rejestrów i zegary w Sauti oraz zewnętrznym C012294. Sonda obejmuje
parę 3+4, PAL i eksperymentalny profil STIMER. Prefiks zawiera jawne
Init64/STIMER4. Całe stany obu modeli są kopiowane dopiero po takim
prefiksie; stan wzorca nigdy nie zasila Sauti.

Macierz ma 2543616 profili: 46 kotwic rejestrów, cztery tryby zniekształceń
(0, 3, 5, 6), sześć wieków włączenia filtra, cztery stare i cztery nowe
maski filtrów, trzy warianty AUDF, cztery dodatkowe sekwencje filtrów,
trzy położenia STIMER i cztery trasy łączenia. Liczba profili opisuje
kombinacje wejść, nie liczbę różnych usterek ani utworów.

| Trasa | Zapisy po pierwszym rozłączeniu |
| --- | --- |
| 0 | pozostawienie rozłączonej pary |
| 1 | natychmiastowy powrót do połączonej pary |
| 2 | natychmiastowe połączenie i kolejne rozłączenie |
| 3 | połączenie po jednym zegarze, rozłączenie po dwóch |

Dodatkowe zapisy filtrów występują w kolejności podanej w sondzie;
mogą ponownie wybrać tryb rozłączony. STIMER jest pomijany albo zapisywany
bezpośrednio przed pierwszym rozłączeniem lub po nim. Każdy profil
ma 64 zegary ogona: łącznie 162791424, bez współdzielonych prefiksów.
Nie jest to sprawdzenie pełnego okresu każdego możliwego timera.

Każdy bajt pliku wynikowego opisuje jeden profil:

| Bit maski | Różnica względem C012294 |
| --- | --- |
| 1 | co najmniej jedno z czterech surowych wyjść |
| 2 | co najmniej jeden z dwóch zatrzasków filtrów |
| 4 | wybrany IRQST timera 4 |
| 8 | ważony poziom cyfrowy |
| 16 | niezgodny prefiks |

Najszybciej zmienia się trasa, następnie STIMER, dodatkowe filtry, nowa
maska, wariant AUDF, stara maska, wiek filtra, tryb zniekształceń i kotwica.
Stdout pokazuje najwyżej 160 błędnych profili; plik zawiera wszystkie.

## Wyniki i decyzja o odbiorze

| Wariant | Niezgodne profile | Status |
| --- | ---: | --- |
| v39 | 737392 | opublikowana baza, znane ograniczenie nowej macierzy |
| v41 | 543628 | poprawione terminy próbek filtrów, bez osobnego przyjęcia |
| v42 | 462114 | dokładne odwracanie natychmiastowych zapisów bitu łączenia, bez osobnego przyjęcia |
| v43 | 390792 | również przeplatane zapisy filtrów; pełny odbiór trwa |

Wszystkie prefiksy są zgodne. Kolejne warianty nie wprowadzają nowych
niezgodnych profili w tej macierzy. Sama ta miara okazała się jednak
niewystarczająca: w 16 już błędnych profilach v41 maska zmienia się z 3
na 9. Poprawny filtr ujawnia pozostającą różnicę surowej fali również
w poziomie cyfrowym. V42 pozostawia 12 takich profili, v43 usuwa wszystkie
16. Dlatego v41 i v42 nie będą publikowane jako samodzielne poprawki.
V43 nie dodaje też nowych bitów rozbieżności względem v39.

Pozostałe 390792 profile v43 zawierają STIMER. Wszystkie 847872 profile
bez STIMER są zgodne w tym krótkim oknie. Nie oznacza to ukończenia POKEY.

Osobne robocze regresje mają dłuższe ogony i niezależne fingerprinty:

- v42: 70656 profili, obie pary, PAL/NTSC, zwykłe wykonanie i IRQEN ACK,
  dwa pełne najdłuższe okresy; per-clock i ASan/UBSan przeszły,
  kontrola negatywna odrzuca v41;
- v43: 49152 profile czterech reprezentatywnych kotwic, obie pary,
  PAL/NTSC, wszystkie stare/nowe maski i przeplatane filtry;
  per-clock i ASan/UBSan przeszły, kontrola negatywna odrzuca v42.
  Sprawdzono też zachowanie zaakceptowanych zapisów AUDF, AUDC, IRQEN,
  STIMER i SKCTL oraz resetu, zmiany profilu i odrzuconych zapisów.

Te regresje nie zastępują pełnych bramek pięciu rodzin i rzeczywistych
korpusów. C012294 jest niezależnym modelem cyfrowym; jego chwile próbkowania
filtrów i analogowy tor nie mają pełnego potwierdzenia na krzemie.
Zgodność analogowego PCM pozostaje otwarta. LSan był wyłączony.

## Odtwarzanie

Zewnętrzne źródła należy dostarczyć według pinów
`tests/atari8_pokey_reference_sources.json`. C012294 nie jest dołączony
do repozytorium. Przykład z nowym katalogiem wyników:

```sh
out=$(mktemp -d)
cc -O2 -std=c11 -Wall -Wextra -Werror -I/external/reference \
  tests/probe_atari8_pokey_relink_reference.c \
  /external/reference/c012294.c \
  src/decoders/retro/atari8/atari8_pokey.c -lm -o "$out/probe"
"$out/probe" --strict "$out/strict.masks"
```

Kod 1 oznacza rozbieżności i jest oczekiwany dla v39. `--diagnostic`
zapisuje ten sam pełny wektor, lecz zwraca 0 także przy rozbieżnościach;
ten kod nie zalicza zgodności. Błędne argumenty i istniejący plik wyjściowy
dają kod 2. Sonda nie nadpisuje wcześniejszych wyników.

Publikowaną sondę sprawdzono w obu trybach: oba wektory są bajtowo
identyczne z pierwotną macierzą badawczą v39. Sprawdzono również błędne
argumenty i odmowę nadpisania pliku. Dowody lokalne:
`build/pokey-followup-recovery-audit/public-relink-proof.json`,
`signal-mask-audit.json`, `report-v42.json`, `report-v43.json`,
`v42-focused-snapshot.json`, `v43-focused-snapshot.json`
i logi `v42-link-inverse-*` oraz `v43-link-filter-*`.

Pełny cel pięciu rodzin nadal jest otwarty; stan odbioru opisuje
[ATARI8_AUDIO_STATUS.md](ATARI8_AUDIO_STATUS.md).
