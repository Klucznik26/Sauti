# SAP: reset odtwarzacza a faza zegarów referencji

2026-12-21. Zbadano znany wynik zimnego początku: pierwsze obserwowane
IRQ C012294 przy cyklu 249, Sauti przy 252. Ślady oraz kod resetu
pokazują różne kontrakty początkowe obu instancji. Nowa macierz oddziela
ten wynik od porównań z początkiem ustalonym przez program SAP.
Kod produkcyjny, ABI i domyślny reset pozostają bez zmian.

## Dlaczego zgodne rejestry nie ustalają fazy

`atari8_pokey_reset` zeruje strukturę, zostawia SKCTL=3 i działające fazy
`phase28=0`, `phase114=0`. Komentarz określa to jako deterministyczny reset
odtwarzania, bez deklaracji fizycznego power-up.

`ad_pokey_init`/`ad_pokey_reset` C012294 zostawia SKCTL=0 i łańcuchy
w spoczynku pod Init. Dotychczasowa sonda zapisuje SKCTL=3 w cyklu 0,
aby uzgodnić ten rejestr z bazą SAP. Taki zapis zwalnia Init; referencja wyznacza
następne impulsy źródłowe za 21 i 80 cykli. Jej osobny potok IRQ dodaje
cztery cykle. To inne zmienne i punkty pomiaru niż efektywne fazy licznika
Sauti — samych wartości pól nie traktujemy jako bezpośrednio porównywalnych.

W badanym programie STIMER jest zapisywany w cyklu 24. Wspólne wolne
zegary zachowują własną fazę przez STIMER. Na granicy instrukcji 249
C012294 zgłasza IRQST/pin/IRQ CPU, a Sauti jeszcze nie; przy 252 oba są
aktywne. Dodatkowy zapis SKCTL=3 w już działającym układzie zachowuje
tę samą parę 249/252. Nie przechodzi on przez Init i nie definiuje fazy
początkowej na nowo.

Nie wyznaczono tym fizycznego stanu Atari przed uruchomieniem dowolnego
SAP. Format i same widoczne rejestry nie dostarczają tutaj całej historii
zegarów. Początek bez kwalifikowanego Init pozostaje diagnostyczny.

## Init wykonywany przez własny program SAP

Nowy własny wariant zawiera rzeczywiste instrukcje gościa:
IRQEN=0, SKCTL=0, 16 NOP, SKCTL=3, a następnie oryginalną konfigurację
timera. W tym przebiegu Init trwa od cyklu 12 do 59, a STIMER następuje
w 83. Nie wstrzykuje się liczników, faz ani stanu referencji do CPU.
Nie dodano takiego prefiksu do dekodera lub cudzych utworów.

| Własny program | Pierwsze IRQ referencji | Pierwsze IRQ Sauti | Wynik |
| --- | ---: | ---: | --- |
| Oryginalny początek bez Init, STIMER=24 | 249 | 252 | rozbieżny, zachowany |
| Dodatkowy zapis działającego SKCTL=3 | 249 | 252 | rozbieżny, zachowany |
| Własny Init 12–59, STIMER=83 | 308 | 308 | zgodne IRQST/pin/wejście CPU |

Porównanie używa oryginalnego, przypiętego C012294. Sauti wykonuje program
na swoim CPU, a referencja dostaje wyłącznie surowe zapisy POKEY i upływ
czasu. IRQ i stan C012294 nie sterują CPU Sauti. To niezależny wzorzec
POKEY, bez niezależnej realizacji całego CPU lub renderera PCM w tym teście.

## Macierz i kontrola cofnięcia STIMER

`tests/check_atari8_sap_cold_irq_reference.py` zapisuje 75 własnych SAP-D
bez PLAYER. Każdy wykonuje jeden interwał PAL, używa podstawowego chipa
i pozostawia końcową pętlę JMP. SEI zapobiega wejściu CPU do handlera;
porównywany jest również poziom wejścia IRQ CPU, niezależnie od flagi I.

| Zakres | Próby | Wynik |
| --- | ---: | --- |
| Własny Init: timery 1/2/4, zegary 28/114, AUDF 0/1/7/31 | 24 | wszystkie zgodne |
| Własny Init: obie wolne pary połączone, oba zegary, dolne AUDF 0/1/7 | 12 | wszystkie zgodne |
| Własny Init z oryginalną sekwencją konfiguracji | 1 | zgodny |
| Początki bez Init, włącznie z dodatkowym SKCTL=3 | 38 | 34 rozbieżne, 4 zgodne; tylko diagnostyka |

Łącznie **403018** kwalifikowanych granic instrukcji zgadza się w IRQST,
pinie IRQ i wejściu CPU. Cztery zgodne zimne próby nie stanowią odbioru
całego zimnego początku; ich `qualified_pass` w raporcie pozostaje `null`,
a `cold_phase_accepted=false`.

Kontrola z dawnym `atari8_sapb.c`, który wybierał legacy w zwykłym API,
kończy nową macierz kodem 1. Przypadek z Init i STIMER=83 obserwuje
pierwsze IRQ przy 308 w referencji oraz 283 natywnie. Rozchodzą się
IRQST, pin i wejście CPU. Pozostałe 36 kwalifikowanych prób nie rozróżnia
tej zmiany; nie przedstawiamy ich jako osobnych kontroli negatywnych.

Pasywne odczyty pól startowych w dodatkowej kopii sondy dały identyczne
wyniki JSON wszystkich 75 programów jak niezmieniona sonda. Zarejestrowano
fazę natywną 0/0 w cyklu 0 oraz referencyjne `slow_next_64=21`,
`slow_next_15=80`. Nie porównywano ani nie dopasowywano tu PCM.

## Odtworzenie i granice wyniku

Sondę `tests/probe_atari8_sap_irq_reference.c` należy zbudować z C012294
zgodnie z [dotychczasową instrukcją](ATARI8_SAP_IRQ_CHRONOLOGY.md).
Obowiązuje przypięcie `tests/atari8_pokey_reference_sources.json`.
Nowy sprawdzian wymaga sondy wypisującej sam wynik JSON, bez dodatkowego
śladu stderr:

```sh
ASAN_OPTIONS=detect_leaks=0 python3 tests/check_atari8_sap_cold_irq_reference.py \
  /katalog/sap-irq-reference build/nowy-pomiar-resetu
```

Katalog musi być nowy. Wszystkie programy, stdout, stderr i kody wyjścia
zostają zachowane również przy błędzie. Raport przypina sprawdzian,
binarną sondę, programy i logi. Kod 0 oznacza zgodność 37 przypadków
z własnym Init i kompletność zimnej diagnostyki; nie oznacza zgodności
38 zimnych początków. Niewłaściwe wejścia lub nieaktywne obserwacje nie
są akceptowane jako zgodność.

Sprawdzian jest również dołączony do opcjonalnej gałęzi bramki SAP,
uruchamianej przy ustawionym `RMT_POKEY_REFERENCE_DIR`. Każdy przebieg
otrzymuje nowy katalog `irq-cold-*/results`, więc zachowuje wcześniejsze
raporty i nie korzysta ze starych wyników. Składnię skryptu i tę samą
ścieżkę wywołania z nowym katalogiem sprawdzono oddzielnie.

Bieżąca sonda i C012294 zostały wykonane z ASan/UBSan, bez LSan.
Nie zmieniono bibliotek, jąder NASM ani istniejących wywołań sondy.
Pełnych niezmienionych bramek audio nie powtarzano dla nowego sprawdzianu.

Artefakty lokalne: `build/sap-cold-irq-phase-audit/`, `final-v2/`,
`negative-v2/`, `verified.json`, surowe ślady startowe oraz zamrożone
źródła. Pierwsze uruchomienie sprawdzianu dostało sondę ze śladem stderr
zamiast wymaganej sondy JSON; zachowano jego odrzucenie w `permanent/`.
Końcowe przebiegi korzystają z niezmienionej sondy JSON. Wstępne `final/`
i `negative/` mają te same wyniki; v2 dodaje przypięcia sprawdzianu i logów.

Wynik wyjaśnia badaną różnicę kontraktów resetu i potwierdza objęte próbami
zegary po rzeczywistym Init gościa. Nie zamyka dowolnego fizycznego
power-up, krótkiego Init, stereo, NTSC, całej obsługi CPU, zgodności
analogowego PCM ani pełnego celu pięciu rodzin.

Późniejsze [rozszerzenie Init na NTSC i stereo](ATARI8_SAP_INIT_LAYOUT_IRQ.md)
potwierdza 209 własnych prób, w tym IRQ wyłącznie drugiego POKEY i wybrane
krótkie sekwencje Init. Nie zmienia powyższych wyników zimnego startu ani
nie rozszerza ich na niezależne PCM lub cały CPU.
