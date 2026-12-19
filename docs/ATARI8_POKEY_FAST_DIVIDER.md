# POKEY — jednoczesna zmiana dzielnika i niezależnego szybkiego zegara

Stan: 2026-12-19, **odbiór poprawki zakończony**, baza `2252c3c5`.
Nie oznacza to ukończenia całego POKEY ani celu pięciu rodzin.

## Dwie granice ujawnione przez Sadeness

W timed Sadeness AUDCTL $01→$40 w zegarze 4268253 jednocześnie zmienia
wolny dzielnik i wybiera szybki zegar niezależnego kanału 1. Poprzedni
wolny impuls jest za 101 zegarów, nowy za 4. Nowy dzielnik nie mógł
wytworzyć impulsu już rozpoczętego przed zapisem. Stara ścieżka używała
nowej odległości, kiedy poprzednia nie była bliska; skracało to pierwszy
szybki okres o zegar. Pierwsza różnica występowała w 4268369.

Pierwszy prototyp używa poprzedniej odległości niezależnie od tego, czy
jest bliska. Usuwa pierwszą różnicę, ale pozostawia późniejszą w 8749824:
AUDCTL $40→$01 w 8749821 wybiera wolny zegar, kiedy szybki borrow jest
już w toku. Po jego przeładowaniu stary impuls dzielnika nadal oczekuje
w kolejce mux. Oparcie maskowania tylko na nowej fazie wolnego zegara
nie maskuje tego starego impulsu, więc Sauti tworzy dodatkowe zdarzenie.

Poprawiony rdzeń dodatkowo uwzględnia trzy najbliższe pozycje istniejącej
kolejki mux przy kończeniu tego przeładowania. Nie tworzy nowej kolejki,
pól stanu, alokacji, ABI, profilu początku SDK ani zmiany miksera.
Jest to propagacja zdarzeń w istniejącym C; brak nowego jądra obliczeniowego
lub mechanicznej konwersji C do NASM.

Oba warianty i ślady zachowano: pierwszy nie przechodzi całego okna
Sadeness (97 różnych zegarów), drugi przechodzi wszystkie siedem sygnałów
cyfrowych w pięciosekundowym oknie timed po kontrolowanym Init64/STIMER.
To porównanie chipa na rzeczywistych natywnych zapisach, nie niezależny
player ani analogowy PCM.

## Macierze rejestrowe

Każda macierz obejmuje kanały 1/3, oba stare dzielniki, filtry wyłączone
lub oba włączone, osiem dystorsji, stare AUDF 0/7/64/192, nowe 0/7/64,
228 kolejnych faz i wiek zapisu AUDF 0/1/3/7 zegarów. Preambuły są wyłącznie
rejestrowe, bez ręcznego wyrównywania faz i bez pomijania niezgodnych
prefiksów. Po przełączeniu porównuje się 512 zegarów raw/filter/poziomu
cyfrowego z C012294. Nie jest to dowód IRQ timing ani analogowego PCM.

| Wynik | Na szybki zegar | Na wolny zegar |
| --- | ---: | ---: |
| Konfiguracje | 700416 | 700416 |
| Zegary bazowych prefiksów | 314368 | 314368 |
| Zegary po przełączeniach | 358612992 | 358612992 |
| Niezgodny prefiks przed/po | 0 / 0 | 0 / 0 |
| Niezgodny przypadek przed | 63482 | 32815 |
| Niezgodny przypadek po | 0 | 28830 |
| Naprawione przypadki | 63482 | 3985 |
| Nowe błędne przypadki / kategorie | 0 / 0 | 0 / 0 |

Zegary bazowych prefiksów nie zawierają dodatkowych zegarów wieku AUDF
w każdej sklonowanej próbie. Wariant drugi ma ten sam wynik przejścia
na szybki zegar co pierwszy: ponowienie na wdrożonym kodzie zakończyło się
logiem byte-for-byte identycznym (`forward-production.log`).
Macierz na wolny zegar nadal **nie przechodzi w całości**. Pozostałe
28830 przypadków zachowano. Nie uznano całego POKEY za zgodny.

## Regresja wzorcowa

Z naprawionych profili zamrożono 254: 128 na szybki zegar i 126 na wolny.
Wybrano do dwóch na kombinację kanał/dzielnik/filtry/dystorsja; jedna
kombinacja kierunku powrotnego nie miała naprawionego profilu. Wszystkie
cztery wieki zapisu AUDF występują w zbiorze, ale nie jest to pełny iloczyn
parametrów. Wartości oczekiwane pochodzą wyłącznie z C012294.

Samowystarczalny test PAL/NTSC ma 508 przebiegów i 811758 zegarów,
z prefiksami i wiekiem AUDF. Poprawiony rdzeń przechodzi, skompilowany
stary rdzeń odpada w pierwszym profilu. Nowe testy:

- `tests/test_atari8_pokey_fast_divider.c`;
- `tests/atari8_pokey_fast_divider_cases.h`;
- `tests/probe_atari8_pokey_fast_divider_reference.c --regression/--golden`.

Obowiązkowa bramka zegara zawiera test samowystarczalny. Referencja
zewnętrzna jest opcjonalna; przypięte źródło opisuje
`tests/atari8_pokey_reference_sources.json`. Odcisk używa raw/filter/poziomu,
a bity IRQ są maskowane zerem — nie zalicza to ich czasowania.

## PCM i publiczne SDK

A/B z oryginalnym ASAP objęło po 5 s Sadeness przy 48 kHz, osobno dla
zapisów jednoczesnych i rozłożonych. Obie wersje Sauti miały domyślny
początek natywnego renderera, bez kontrolowanego Init64/STIMER,
dopasowania fazy lub polaryzacji. Każdy przebieg porównuje jeden kanał,
bez błędów; PCM przed/po jest identyczny w obu harmonogramach.
Nie zaliczono ogólnej poprawy brzmienia względem ASAP. Raporty
`pcm-ab-{default,timed}.json` zachowują metryki niezależnego wzorca.

Dodatkowa próba publicznego SDK przeszła pełne deklarowane TIME Sadeness
139267 ms / 1114136 ramek przy 8 kHz, mono, w O2 bez sanitizerów.
To 1114136 ramek pierwszego przebiegu na każdej z trzech ścieżek
(default/jawna linia/auto), zgodne porcje 37/4096, tagi, reset, seek
w obie strony i do końca, odrzucony seek bez utraty pozycji, późny
odczyt z checkpointami i EOF jawnej długości. Wspólny backend nie jest
niezależnym PCM ani dowodem naturalnego końca. `public-sadeness.json`
wiąże hashe wejścia i sondy oraz kod wyjścia 0.

Ponieważ Sadeness ujawniło błąd w harmonogramie timed, a publiczne SDK
ma domyślne `rmt.write_timing=simultaneous`, dodano osobną sondę
`tests/probe_atari8_rmt_staggered_host.c`. Używa bez zmian istniejących
kontroli `probe_atari8_rmt_recovered_host.c`, dodając `staggered` do każdej
z trzech porównywanych ścieżek. Wypisuje jawny baner harmonogramu.
Nie zmienia biblioteki ani poprzedniej sondy. Pełne TIME Sadeness w tej
konfiguracji przeszło: dodatkowe 1114136 ramek na każdej z trzech ścieżek,
PCM/chunki/reset/seek/checkpointy/odrzucony seek/EOF jawnej długości.
To osobny przebieg O2 bez sanitizerów, przy niezmienionym rdzeniu. Wynik
`public-staggered-sadeness.json` wiąże sondę, oba jej pliki źródłowe i wejście;
log zawiera baner `staggered` i kod wyjścia 0. Nie zalicza to niezależnego
PCM lub naturalnego końca utworu.

## Kolejna osobna granica

Quite a sad song: AUDCTL $28→$00 na chipie 1 w zegarze 8180640 ma
liczniki 2/1797 i fazy 27/34. Niskie zdarzenie już trwa, ale ścieżka
jego zachowania wyklucza najbliższy wolny impuls (distance=1).
Osobny prototyp zachowujący to zdarzenie i maskujący impuls wysokiego
bajtu przechodzi pięciosekundowe okno cyfrowe w default. Nie jest kodem
biblioteki. Późniejszy skan 46080000 zegarów daje 51072 osiągalne
przełączenia i 61286400 zegarów po nich: 43732 naprawione, zero błędnych
przypadków i nowych kategorii. Prefiksy są zgodne. Wybór granicy obserwuje
natywny predykat przy setupie wyłącznie przez rejestry i zegary, bez
wstrzykiwania stanu; zestaw wejść przed/po jest identyczny. To nie cały
iloczyn przełączeń AUDCTL; STIMER i regresji rodzin tego prototypu
jeszcze nie sprawdzono. Źródło `frontier-low-pending-prototype.c`, sonda
`frontier-low-pending-probe`, ślad `frontier-quite-sad.log` i wynik
`frontier-low-pending-quite-sad.log` są oddzielone od bieżącego odbioru.
Szeroki wynik zachowują `frontier-matrix-*.log` i
`frontier-matrix-comparison.json`.

## Odbiór końcowy

Zakończono pełne 3874 okna RMT: 3871 zgodnych / 3 niezgodne wobec
poprzednich 3870 / 4. Naprawiono Sadeness w harmonogramie timed; nie ma
nowych niezgodnych przypadków ani kategorii sygnałów. Sprawdzono identyczne
źródła, wejścia, parametry i liczby zapisów rejestrów w każdej próbie.
Połączony Dimos pozostaje osobno niedostępny, kod korpusu nadal 1.
Pełne bramki RMT, SAP, LZSS POKEY, VGM POKEY i MPT/MPD/MD1/MD2 przeszły
ASan/UBSan/LeakSanitizer, MPT osobno NASM/portable.

Pozostałe trzy okna (wejście 0) to Quite a sad song (default), Yo Falcons
(timed) i Im sure (timed). Nie uznano ich za zgodne.
Referencja wybranych profili, wzorcowy test PAL/NTSC i ponowne generowanie
złotych wartości przeszły ASan/UBSan/LeakSanitizer; wartości są identyczne.
Nie zaliczono niezależnego PCM całego TIME.

Artefakty są w `build/pokey-fast-divider-audit/`: zamrożony stary rdzeń,
prototypy, `matrix*.log`, `forward-comparison.json`, `reverse*.log`,
`reverse-comparison.json`, `first-late.log`, `state-late.log`,
`sadeness-candidate-2.log`, `goldens*.txt`, `unit-*.log`, `corpus/`
i logi rodzin. Muzyka i obcy rdzeń pozostają poza repozytorium.
Cały cel pozostaje aktywny: pozostałe granice POKEY, rzeczywiste okna
RMT, niezależne brzmienie i ograniczenia pozostałych rodzin.

Manifest zakończonego etapu: `build/pokey-fast-divider-audit/accepted-evidence.json`,
SHA-256 `5f9dbbe34605875095a4dc43ba854bdd441e88d2de2772ca6ec7a9995ce7bb04`.
Nie zalicza eksploracyjnego prototypu niskiego borrow ani niezależnego brzmienia.
