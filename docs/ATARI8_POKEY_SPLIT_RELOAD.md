# POKEY — zachowanie pobranego AUDF i ostatniego zdarzenia przy rozłączeniu

Stan: 2026-12-19, **odbiór poprawki zakończony**. Nie oznacza to
ukończenia pełnej zgodności POKEY ani celu pięciu rodzin. Punktem odniesienia jest commit
`e6513a12`; poprzedni etap opisuje [raport RMT](ATARI8_RMT_REGISTER_INIT.md).

## Ujawniona granica

W domyślnym harmonogramie Duck Tales The Moon pierwsza różnica cyfrowa
występowała w zegarze 569088. AUDCTL $50→$00 rozłącza parę 1/2 i zmienia
jej szybki zegar na wolny, kiedy licznik wysokiego wyjścia ma jeden zegar
do zdarzenia. Oba AUDF zostały już pobrane na poprzednim zegarze.

Przed zapisem Sauti miało liczniki 254/1, ważny zapisany AUDF 207/0
oraz fazy 23/34. W tym samym zegarze player zapisywał wysokie AUDF=20.
Ponowne pobranie bieżącego AUDF i restart timerów gubiły oczekujące
zdarzenie wysokiego wyjścia. Samo odtworzenie tego zdarzenia przy
przeładowaniu nowych wartości też nie wystarcza: psuje następny okres.

Poprawiony rdzeń rozdziela **wcześniej pobrane** bajty do
niezależnych wolnych liczników i zachowuje wysokie zdarzenie przez
istniejące `unjoin_delayed_high`. Korzysta również z wcześniejszego
maskowania impulsu należącego do starego routingu. Zwykła późniejsza
krawędź timera pobiera już nowe AUDF na dotychczasowych zasadach.

Warunek obejmuje fast-linked→slow-independent bez jednoczesnej zmiany
wolnego dzielnika, high=1 i wrapped low=254..257, z ważną pobraną parą,
bez aktywnego STIMER i nakładających się odroczonych zdarzeń. Nie rozszerza
obsługi na high=2/3 lub końcowy niski borrow. To granice do dalszej pracy,
a nie wyjątki od nazw modułów.

Brak nowych pól stanu, alokacji, ABI, profilu startowego SDK lub miksera.
Jest to propagacja zdarzeń w istniejącym rdzeniu C; nie nowe jądro
obliczeniowe wymagające NASM ani konwersja działającego C na asembler.

## Szersza macierz niezależna

Oryginalny C012294 z przypiętego źródła dostaje identyczne zapisy
rejestrów i zegary. Początek jest rejestrowy, bez wstrzykiwania faz
lub liczników: istniejący Init64/STIMER z poprzedniego raportu.
Macierz obejmuje:

- obie pary i oba wolne dzielniki;
- osiem dystorsji, niskie AUDF 0/1/7/31/127/207/255 i wysokie 0/1/7;
- brak zmiany AUDF, zmianę obu AUDF i zmianę tylko wysokiego AUDF
  bez zegara między zapisami AUDF i AUDCTL;
- 114 przesunięć początku przełączenia; prefiks trwa dwa okresy pary
  oraz przesunięcie, potem porównuje się 1200 zegarów;
- cztery surowe wyjścia, oba filtry, ważony poziom cyfrowy i wybrane IRQST.

| Wynik | Przed | Po |
| --- | ---: | ---: |
| Konfiguracje | 229824 | 229824 |
| Zegary po przełączeniu | 275788800 | 275788800 |
| Niezgodny prefiks | 59040 | 59040 |
| Niezgodny przypadek łącznie | 72037 | 68060 |
| Naprawione przypadki | — | 3977 |
| Nowe niezgodne przypadki / kategorie sygnałów | — | 0 / 0 |

Pełna macierz **nadal nie przechodzi `--strict`**. Pozostałe problemy
prefiksu i 9020 dalszych niezgodności są zachowane. Diagnostyczny kod
wyjścia 0 nie oznacza odbioru całego POKEY. Wybrane IRQST mogą być już
zatrzaśnięte; nie jest to dowód każdej krawędzi linii IRQ.

## Regresja i rzeczywiste pliki

Z naprawionych profili zamrożono 96 przypadków. Obejmują każdą kombinację
para/dzielnik/dystorsja/rodzaj zmiany AUDF i wszystkie wymienione wartości
AUDF w całym zbiorze. Nie obejmują całego iloczynu tych wartości.
Złote odciski pochodzą wyłącznie z C012294. Test PAL/NTSC ma 192 przebiegi
i 468504 zegary, włącznie z prefiksami. Stary rdzeń kompiluje się i nie
przechodzi pierwszego przypadku; nowy przechodzi wszystkie. Zewnętrzny
test 96 profili przeszedł ASan/UBSan/LeakSanitizer, a odtworzone nim
złote wartości są identyczne.

W osobnej sondzie pierwszej różnicy pięciosekundowe okna Duck Tales
The Moon, Pixel Kabum i Willy returns przeszły porównanie wszystkich
siedmiu sygnałów na chip. Pozostałe 21 dotychczas niezgodnych okien
nadal ma rozbieżności. Zakończono również szeroki test wszystkich
3874 okien: 3853 zgodne / 21 niezgodnych wobec 3850 / 24 przed poprawką.
Naprawiono trzy przypadki, bez nowych niezgodnych przypadków ani kategorii
sygnałów. Sprawdzono identyczne wejścia, parametry i liczby zapisów
rejestrów w każdym przebiegu. Korpus zachowuje
odrzucenie połączonego Dimos i wcześniejszą mapę wejść/TIME.

Pełne bramki RMT, SAP, LZSS POKEY, VGM POKEY oraz MPT/MPD/MD1/MD2
NASM/portable przeszły z ASan/UBSan/LeakSanitizerem. Pierwsze wywołanie MPT nie doszło do testów
startowych przez nieobsługiwaną spację w bezwzględnej ścieżce listy
obiektów; zachowano błąd i uruchomiono świeżą próbę ze względnymi
ścieżkami. Nie zalicza się tego nieudanego wywołania.

Oddzielna próba publicznego SDK tych trzech rzeczywistych modułów
przeszła z ASan/UBSan/LeakSanitizerem: po 20 s przy 8 kHz, razem 480000
ramek pierwszego przebiegu na każdej z trzech ścieżek (wybór default,
jawna linia i auto). Sprawdzono zgodność PCM przy porcjach 37/4096,
tagi wejścia, reset, seek do ćwiartki i końca, odrzucony seek bez utraty
pozycji oraz odczyt późnego fragmentu z checkpointem 10 s. EOF pochodzi
z jawnej długości okna, nie z dowodu naturalnego końca utworu. Wspólny
backend ogranicza niezależność porównania tych trzech ścieżek.

## Niezależny PCM z domyślnym początkiem renderera

A/B z oryginalnym ASAP objęło te trzy moduły, po 5 s przy 48 kHz,
bez kontrolowanego Init64/STIMER, dopasowania fazy lub polaryzacji.
Oba przebiegi miały po cztery kanały do porównania, bez błędów narzędzi.
Przy rozłożonych zapisach PCM przed/po jest identyczny we wszystkich
czterech kanałach. Przy zapisach jednoczesnych zmienia się jeden kanał;
średnia zmiana korelacji obwiedni to −0,00223535, bez zmian większych
od 0,01 w żadną stronę. Nie jest to dowód poprawy słyszalnego brzmienia.
Naprawę uzasadnia niezależny model cyfrowy przy tych samych wejściach,
a nie dopasowanie oceny korelacji do ASAP.

## Odtwarzanie i artefakty

- `tests/probe_atari8_pokey_split_reload_reference.c`: pełne
  `--diagnostic`/`--strict`, wybrane `--regression` i referencyjne `--golden`;
- `tests/test_atari8_pokey_split_reload.c`: samowystarczalne złote testy,
  uruchamiane przez `tests/run_atari8_pokey_clock_tests.sh`;
- `tests/atari8_pokey_reference_sources.json`: przypięte źródło C012294;
- `tests/probe_atari8_rmt_register_init_corpus.py`: pełny korpus wejść
  i oba harmonogramy, tak jak w poprzednim etapie.

Lokalne artefakty są w `build/rmt-remaining-audit/`: zamrożony stary rdzeń,
prototypy, macierze `terminal-*.log`, `terminal-comparison.json`,
`selected-production-sanitized.log`, `reload-goldens*.txt`,
`remaining-first/report.json`, `source-snapshot.json`, `public-real/report.json`, `corpus/`,
logi pełnych bramek, `retry-mpt-*.log` oraz `pcm-ab-{default,timed}.json`. Odrzucony wariant pośredni
pozostaje w artefaktach; nie jest kodem biblioteki ani wynikiem zaliczonym.
Muzyka i obcy rdzeń nie trafiają do repozytorium. Cały cel pozostaje aktywny.

Manifest zakończonego etapu: `build/rmt-remaining-audit/accepted-evidence-final.json`,
SHA-256 `400bc623d0d374c9b90cbaae96fc932eeec707341dcfafe583decf0227b61059`.
Korpus nadal zwraca 1, zachowując 21 niezgodnych okien i niedostępny Dimos.
