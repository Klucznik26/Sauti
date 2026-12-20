# POKEY — ponowne łączenie timerów i przeplatane filtry

Stan: 2026-12-20. [Odebrano rdzeń v48](ATARI8_POKEY_SPLIT_TIMING.md):
pełne bramki pięciu rodzin, MPT portable i niezależnego zegara przeszły.
Rzeczywiste [VGM/VGZ na v48](ATARI8_VGM_REAL_CORPUS.md) przeszły osobne
porównanie; [pełny odbiór sześciu wejść LZSS](ATARI8_LZSS_V48_CORPUS.md)
również zakończono. V41–v47 zachowano
jako etapy diagnostyczne; nie były publikowane jako samodzielne poprawki.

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
| v43 | 390792 | również przeplatane zapisy filtrów; wariant pośredni bez osobnej publikacji |
| v44 | 212928 | migawka obejmuje także świeży STIMER bez upływu zegara |
| v45 | 121152 | zachowany STIMER między zapisami odtwarzany po odwróceniu routingu |
| v46 | 576 | zatwierdzony wysoki borrow przeżywa ponowne łączenie przy aktywnym STIMER |
| v47 | 0 | zachowany znacznik próbki niskiego filtra; rozszerzona długa regresja ujawniła osobny błąd wysokiego filtra |
| v48 | 0 | zachowana również próbka wysokiego filtra; standardowe pełne bramki i rozszerzona regresja przeszły |

Wszystkie prefiksy są zgodne. Kolejne warianty nie wprowadzają nowych
niezgodnych profili w tej macierzy. Sama ta miara okazała się jednak
niewystarczająca: w 16 już błędnych profilach v41 maska zmienia się z 3
na 9. Poprawny filtr ujawnia pozostającą różnicę surowej fali również
w poziomie cyfrowym. V42 pozostawia 12 takich profili, v43 usuwa wszystkie
16. Dlatego v41 i v42 nie będą publikowane jako samodzielne poprawki.
V43 nie dodaje też nowych bitów rozbieżności względem v39.

Pozostałe 390792 profile v43 zawierają STIMER. Wszystkie 847872 profile
bez STIMER są zgodne w tym krótkim oknie. V48 jest zgodny także dla
pozostałych wariantów STIMER w tej macierzy. Nie oznacza to ukończenia POKEY.

## Reset i zdarzenia zachowane przez zmianę routingu

Krótkie ślady wykazały trzy różne problemy: odwrócenie zapisu traciło
stan świeżego STIMER; ponowne łączenie po zegarze kasowało zatwierdzony
wysoki borrow; przeliczenie liczników gubiło informację, że próbka filtra
została już pobrana lub anulowana. W ostatnim przypadku późniejsze
zdarzenie fali pobierało drugą próbkę po resecie wyjścia.

V48 zachowuje te zdarzenia i ich znaczniki. Informacja o STIMER między
bezczasowymi zapisami mieści się w wolnym bicie istniejących metadanych
migawki. Odtworzenie reprezentacji licznika nie usuwa resetu: strob jest
ponownie zastosowany do zachowanego stanu. Nie dodano pól, alokacji,
publicznego ABI ani nowego interfejsu asemblera. Rzeczywisty zegar nadal
unieważnia możliwość cofnięcia zapisu; odwracanie reprezentacji nie jest
stosowane do przejść po upływie zegara.

Początkowy długi test v47 zatrzymał się na profilu 62714, zegarze 4113,
gdy połączona para pozostawała aktywna po powrocie. Wynik pozostaje
w `v47-link-delayed-reset-per-clock-exit.json`. Zmiana v48 naprawiła
wysoki filtr; dokładnie ten sam test, bez zmiany wejść lub skrócenia
ogona, przeszedł porównanie krokowe oraz ASan/UBSan. Stary v47 nie
przechodzi nowych fingerprintów (grupa 54).

| Dodatkowa długa regresja | Profile PAL/NTSC | Zegary wraz ze współdzielonymi prefiksami |
| --- | ---: | ---: |
| STIMER przed i między natychmiastowymi powrotami, oba końcowe routingi | 98304 | 304808800 |
| Powrót po jednym zegarze, pozostanie w parze lub rozłączenie po drugim, także bez STIMER | 184320 | 590575296 |

Regresje używają obu par, czterech trybów zniekształceń, masek filtrów,
zwykłego wykonania i IRQEN ACK oraz co najmniej dwóch pełnych okresów
najdłuższego timera. Pierwszą sprawdzono per-clock i z ASan/UBSan na v45,
a standardowa bramka v48 powtarza ją na łącznym wariancie. Druga przeszła
per-clock i ASan/UBSan na v48. Fingerprinty pochodzą wyłącznie z C012294;
kontrole negatywne odrzucają odpowiednio v44 i v47.

W v48 przeszły także wcześniejsze macierze dalszych zapisów (168480)
i rozłączenia szybkiej pary (229824), obie bez rozbieżności prefiksów
i ogonów. Rzeczywiste RMT po kontrolowanym Init mają 3874/3874 zgodnych
dostępnych okien, a składowe Dimos 6/6 przy identycznym hashu sondy.
Zbiorczy kod korpusu pozostaje 1 przez jeden znany niedostępny wzorzec
ASAP. Szesnaście wariantów PCM rzeczywistych RMT jest bajtowo identyczne
z opublikowanym v39. Pełna bramka pięciu rodzin z NASM i ASan/UBSan
zakończyła się kodem 0; osobne MPT portable z ASan/UBSan również przeszło.
Niezależna bramka zegara z ASan/UBSan również przeszła.
Migawka źródeł i obecność nowych długich regresji
w logu zostały ponownie zweryfikowane (`v48-family-verified.json`).

Dowody v48: `v48-snapshot.json`, `report-v48.json`,
`v48-rmt-verified.json`, `v48-followups-control-exit.json`,
`v48-fast-unjoin-control-exit.json`, `v48-link-delayed-reset-*-exit.json`,
`real-pcm-comparison-v48.json` i `final-v48-*-exit.json` w katalogu audytu.

## Rzeczywiste SAP-D na v48

Odbiór roboczego rdzenia uzupełniono o cztery pełne deklarowane okna
SAP-D, każde wykonane na v39 i v48. Publiczne SDK porównano z natywnym
push przez całe PCM; sprawdzono własność wejścia, tagi, siedem celów seek,
nieudany seek bez utraty pozycji, reset i deklarowane EOF.

| Źródło i podutwór | Wybór SDK | Hz | Ramki na wersję |
| --- | --- | ---: | ---: |
| Vaxeen Photographic / 0 | domyślny | 48000 | 7338240 |
| Microx / 3 | format | 8000 | 110640 |
| Microx / 4 | domyślny | 8000 | 256240 |
| Microx / 3 | jawny service-stack | 8000 | 110640 |

Wszystkie osiem przebiegów przeszło: 7815760 ramek na wersję, PCM v39/v48
bajtowo identyczny. Zgodne są też liczniki wywołań PLAYER, pominiętych
terminów i niedokończonych usług. Wybory `format` i jawny service-stack
Microx / 3 zachowują identyczny PCM. Użyto tych samych wejść i parametrów
co w [odbiorze routingu SAP](ATARI8_SAP_FORMAT_DEFAULT.md).

Sondę skopiowano do izolowanej migawki v48 i dodano wyłącznie zapis
zweryfikowanego PCM do nowego pliku S16LE. Drugi plik rdzenia i drugi
program odtwarzają v39; nagłówek prywatny obu wersji jest identyczny.
Kod produkcyjny pozostał bez zmian. Są to próby O2 bez sanitizerów;
pełna bramka SAP z ASan/UBSan przeszła w odebranym v48.
Nie zaliczają niezależnego analogowego PCM ani całego korpusu SAP.
TIME LOOP nadal oznacza sprawdzone okno, nie naturalny koniec utworu.

Dowody: `build/sap-v48-real-audit/source-snapshot.json`, `report.json`,
`verified-evidence.json`, osiem logów i osiem kompletnych plików PCM.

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
