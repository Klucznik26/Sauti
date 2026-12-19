# POKEY — wysoki borrow w toku przy rozłączeniu pary

Stan: 2026-12-19, **odbiór poprawki zakończony**. Punkt odniesienia:
`8f03969e`. Nie oznacza to ukończenia całego POKEY ani celu pięciu rodzin.

## Przyczyna i zakres poprawki

Perplexity, wejście 5 / linia 74: zapis AUDCTL $50→$00 w zegarze 1399008
zastaje liczniki 256/3 i fazy 23/34. Niskie wyjście już wykonało swój
borrow; surowy niski licznik kontynuuje zawinięte odliczanie. Wysokie
zdarzenie ma jeszcze trzy zegary, a pobranie jego AUDF przypada na
przedostatni z nich. Dotychczasowy restart ładował oba timery od nowa.
Pierwsza widoczna różnica pojawiała się dopiero w zegarze 1399264.

Poprawka zachowuje zawinięty niski licznik oraz termin wysokiego zdarzenia.
Istniejące `unjoin_capture_high` pobiera wysokie AUDF na pierwotnym zegarze,
a `borrow_skip_slow` maskuje wolny impuls należący do tego przeładowania.
To osobna granica od [już pobranego AUDF](ATARI8_POKEY_SPLIT_RELOAD.md).

Warunek obejmuje fast-linked→slow-independent bez zmiany wolnego dzielnika,
wysoki licznik 2..3 i niski high+253..high+256, bez STIMER i nakładających
się zdarzeń odroczonych. Bez warunków od nazwy modułu, nowych pól stanu,
alokacji, ABI, zmiany początku SDK lub miksera. To propagacja zdarzeń
w istniejącym C; brak nowego jądra obliczeniowego do napisania w NASM.

## Dowody zakończone

Pełna niezależna macierz C012294 z poprzedniego etapu obejmuje obie pary,
oba dzielniki, osiem dystorsji, siedem niskich AUDF, trzy wysokie, trzy
rodzaje zapisów AUDF i 114 faz. Początek wyłącznie przez rejestry i zegary.
229824 konfiguracje, po 1200 zegarów po przełączeniu (275788800 łącznie):

| Wynik | Przed | Po |
| --- | ---: | ---: |
| Niezgodny prefiks | 59040 | 59040 |
| Niezgodny przypadek | 68060 | 59992 |
| Naprawione przypadki | — | 8068 |
| Nowe niezgodne przypadki / kategorie sygnałów | — | 0 / 0 |

Macierz nadal **nie przechodzi strict**; pozostaje 952 dodatkowych
przypadków bez błędu prefiksu. Wynik diagnostic nie oznacza zaliczenia
całego POKEY. Wybrane IRQST nie dowodzą każdej krawędzi linii IRQ.

96 zamrożonych profili obejmuje wszystkie kombinacje para/dzielnik/
dystorsja/rodzaj mutacji AUDF. Złote wartości pochodzą wyłącznie z C012294.
Samowystarczalny test PAL/NTSC ma 192 przebiegi i 457982 zegary z prefiksami.
Poprawiony rdzeń przechodzi; skompilowany stary rdzeń odpada na pierwszym profilu.

Osobne ponowienie wszystkich 21 uprzednio niezgodnych okien RMT naprawia
12: Perplexity wejścia 5 i 6 (oba harmonogramy), Jest Sprawa (oba),
Let Me See You Dance 2 wejście 1 (timed), NYD 2k17 Intro Hidden Part (timed),
Something I See (default), Addicted (timed), Code Name Chips Challenge
(timed), Brong (timed). Dziewięć pozostałych okien nadal jest niezgodnych.
To nie dowód braku regresji w poprzednio zgodnych plikach.

Osobna próba `clone-batch.c` przeszła ASan/UBSan/LeakSanitizer:
kopiuje stan bezpośrednio po rozłączeniu i po +1/+2 zegarach, następnie
odtwarza każdą kopię porcjami do siedmiu zegarów. W 192 profilach PAL/NTSC
porównuje na granicach tych porcji surowe wyjścia, oba filtry, poziom,
wybrane IRQST i fizyczne IRQ z zachowanym przebiegiem po jednym zegarze.
To 576 odtworzeń kopii, oddzielnych od 457982 zegarów złotego przebiegu.
Nie jest to pełny seek SDK ani nowy niezależny wzorzec dźwięku.

## Publiczne SDK i podutwory

Siedem wejść Perplexity przeszło istniejącą sondę publicznego SDK przy
8 kHz: linie 0/53 w oknach 12 s; linie 61/64/67/74/138 przez pełne
zadeklarowane TIME 3770/3188/6658/4011/4011 ms. Razem 365104 ramki
pierwszego przebiegu na każdej z trzech ścieżek: default, jawna linia,
auto. Test sprawdza metadane mapy, dokładne PCM między tymi ścieżkami,
porcje 37/4096, reset, seek w obie strony i do końca, odrzucony seek
z zachowaniem pozycji i EOF jawnej długości. Późny seek dla dwóch okien
12 s obejmuje checkpoint 10 s. Naprawione wejścia 5 i 6 przeszły całe
swoje TIME, ale nie jest to dowód naturalnego końca lub niezależnego PCM.
Ta dodatkowa próba używa O2 bez sanitizerów; pełne bramki rodzin pozostają
osobnym odbiorem. Log `public-perplexity.log`, komenda kompilacji
`public-recovery-build.txt`, binarium `public-recovery`.

## Dodatkowe granice pobrania AUDF i niezależny PCM

Osobna sonda tych 96 profili przesunęła mutację AUDF na zegar przełączenia
oraz +1/+2/+3/+4, bez wstrzykiwania stanu. Wszystkie 480 przebiegów
porównujących każdy zegar z C012294 przeszły. Przypadki bez mutacji
powtarzają się między położeniami; to 480 przebiegów, nie 480 różnych
sekwencji rejestrów. Utrwalono źródło i każdy log `capture-*.log`.
To osobny test O2, bez sanitizerów; nie zastępuje szerokiej macierzy.

A/B z oryginalnym ASAP obejmuje osiem modułów zawierających naprawione
wejścia, po 5 s przy 48 kHz i domyślnym wejściu renderera — nie wszystkie
naprawione podutwory. To domyślny początek natywnego renderera, bez diagnostycznego INIT,
dopasowania fazy lub polaryzacji. Każdy harmonogram ma 14 porównanych
kanałów, bez błędów. Przy zapisach jednoczesnych zmienia się jeden kanał,
średnia delta korelacji obwiedni −0,0000188461. Przy zapisach rozłożonych
zmieniają się trzy, średnia delta −0,000422664. Żadna delta nie przekracza
0,01 w żadną stronę. Nie zaliczono ogólnej poprawy brzmienia względem ASAP;
uzasadnienie poprawki stanowi model cyfrowy przy identycznych zapisach.

Pozostałe 952 niezgodne przypadki macierzy bez błędu prefiksu zachowano
osobno w `remaining-matrix-taxonomy.json`: 894 obejmują różnicę surowego
wyjścia, 705 filtrów, wszystkie poziomu cyfrowego. Kategorie nakładają się.
418 dotyczy niskiego AUDF=0, 615 wysokiego AUDF=0; nie ustalono jeszcze
jednej przyczyny. To materiał do następnej diagnozy, nie zaliczone testy.

## Kolejna osobna granica

W domyślnym harmonogramie Giana Sisters x, AUDCTL $00→$7f w zegarze 0,
pierwsza rozbieżność występuje w zegarze 139: zatrzask filtra 1 Sauti=1,
C012294=0, przy zgodnych dotąd surowych wyjściach. Zapisano pełny początek
rejestrów i stan filtra w `frontier-giana.log`. To oddzielna diagnoza;
bieżąca poprawka nie zmienia tej granicy ani nie zalicza tego utworu.

Osobny prototyp filtra, wyłącznie w artefaktach build, próbuje wcześniejszego
pobrania filtra taktowanego przez szybki niski kanał pary 3/4 i wyłącza
jego zdublowane późne pobranie. Dwa pięciosekundowe przebiegi Giana
(default/timed) przechodzą wszystkie siedem sygnałów cyfrowych. Nie jest
to zaliczenie prototypu: nie przeszedł jeszcze osobnych zmian trybów,
STIMER ani regresji rodzin; nie jest kodem biblioteki. Źródło
`frontier-filter-prototype.c`, binarium `frontier-filter-probe` i logi
`frontier-filter-{default,timed}.log` są oddzielone od bieżącego odbioru.

Późniejszy pełny sweep 229824 konfiguracji tego prototypu zmniejsza
liczbę niezgodnych przypadków 59992→1541, naprawia 58451 i nie dodaje
niezgodnych przypadków ani kategorii. Niezgodne prefiksy 59040→0;
nie oznacza to pełnej zgodności, bo 1541 przebiegów nadal się różni.
Porównanie `frontier-filter-comparison.json` zachowuje ten wynik oddzielnie.
Nie włączono prototypu do bibliotek ani wyników aktualnych bramek rodzin.



## Odbiór końcowy i odtwarzanie

Zakończono ponowne porównanie wszystkich 3874 okien RMT: 3865 zgodnych,
9 niezgodnych wobec poprzednich 3853 / 21. Naprawiono 12 okien, bez nowych
niezgodnych przypadków i kategorii sygnałów. Sprawdzono identyczne źródła,
wejścia, parametry i liczby zapisów rejestrów w każdym przebiegu. Połączony
Dimos pozostaje osobno niedostępny; kod korpusu nadal wynosi 1.
Pełne bramki RMT, SAP, LZSS POKEY, VGM POKEY i MPT/MPD/MD1/MD2
przeszły ASan/UBSan/LeakSanitizer, MPT osobno NASM/portable. Niezależna
referencja wybranych profili przeszła sanitizery i odtworzyła identyczne
złote wartości.
Cyfrowy wzorzec otrzymuje zapisy natywnego playera; nie stanowi niezależnej
implementacji sekwencji RMT ani analogowego PCM, seek/reset i końców.

Nowe testy: `tests/test_atari8_pokey_pending_high.c`,
`tests/atari8_pokey_pending_high_cases.h`,
`tests/probe_atari8_pokey_pending_high_reference.c`.
Obowiązkowa regresja jest w `tests/run_atari8_pokey_clock_tests.sh`;
zewnętrzny test jest opcjonalny z przypiętym C012294. Pełne sweepy używają
`--diagnostic` lub `--strict`, wybrane profile `--regression` i `--golden`.
Proweniencja źródła: `tests/atari8_pokey_reference_sources.json`.

Lokalne artefakty: `build/rmt-pending-high-audit/`, w szczególności
`perplexity-before.log`, `perplexity-candidate.log`, `matrix-*.log`,
`matrix-comparison.json`, `remaining/report.json`, `inputs.json`,
`goldens*.txt`, `unit-*.log`, `capture-*.log`, `pcm-ab-*.json`,
`remaining-matrix-taxonomy.json`, `corpus/` i logi rodzin. Muzyka i obcy rdzeń
pozostają poza repozytorium. Cały cel nadal aktywny.

Manifest zakończonego etapu: `build/rmt-pending-high-audit/accepted-evidence.json`,
SHA-256 `7101998343cb16a99e4503d780c4e0479071bf73d122ddb29e1be8cfd381f233`.
Nie obejmuje zaliczenia osobnego prototypu filtra ani niezależnego brzmienia.
