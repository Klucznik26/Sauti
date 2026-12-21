# POKEY — krótkie Init i zachowane impulsy filtrów

2026-12-22. Poprawka wspólnego rdzenia pięciu rodzin Atari 8-bit.
Pełna bramka pięciu rodzin i ponowna macierz SDK przeszły. Zakres
i nadal otwarte ograniczenia opisano poniżej.

## Mechanizm

Dotychczasowe ustawienie stałych faz przy zapisie SKCTL nie zachowywało
częściowego stanu dzielników po Init długości 1–4 cykli. Dłuższe Init
miało również osobne empiryczne klasy faz. Nowy model przeprowadza stan
dwóch fizycznych łańcuchów przez każdy cykl: Init zmienia ich wejścia,
a wcześniejsze stopnie i opóźnione impulsy nadal przechodzą do wyjścia.

Nowe jądro NASM `sauti_pokey_source_clock_step` operuje na skalarnym stanie
14-bitowym. Nie ma tablic dopasowanych do przebiegów, alokacji, offsetów
struktury ani danych pochodzących ze stanu referencji. Działa w istniejącym
obiekcie NASM DAC, z przenośnym odpowiednikiem C. Wewnętrzny nagłówek
oddziela surowe impulsy od czterech cykli propagacji do liczników.

Model aktywuje się przy jawnym wejściu w Init. Stan początkowy wynika
z dotychczasowego deterministycznego kontraktu działających zegarów;
nie zmienia to umownie faz zimnego resetu na fazy referencji. Po wejściu
oba łańcuchy pozostają aktywne, także przez kolejne krótkie Init. Chwila
następnego impulsu jest obliczana z własnego modelu, z ograniczeniem
350 cykli, zamiast zakładać, że pierwszy odstęp zawsze ma stały okres.

Zachowano również próbki filtrów od impulsów już rozpoczętych przed
Init: sam Init nie usuwa ich propagacji. Istniejący eksperymentalny profil
wolnego IRQ zachowuje osobną ścieżkę. Powtórzone zapisy SKCTL zachowują
obsługę zapisów i unieważnianie wewnętrznych snapshotów.

Zmiany struktury POKEY są prywatne. Bufor cofnięcia stanu powiększono
z 256 do 272 bajtów, z kompilacyjną kontrolą rozłączności kopii. Publicznego
ABI biblioteki nie zmieniono; wszystkie obiekty korzystające z prywatnego
nagłówka muszą być przebudowane.

## Dotychczasowy dowód

- Sam blok zegarów: **15960 przypadków**, wszystkie 1596 faz obu
  dzielników i Init długości 1–10 cykli; **50146320 obserwacji** źródeł.
  Oczekiwany impuls wynika wyłącznie z publicznego IRQST C012294,
  przy AUDF1=0 i potwierdzaniu IRQ. C i rzeczywisty obiekt NASM przeszły.
- Cały chip bez odbiornika w osobnej macierzy: **1296 prób**,
  **3570048 cykli**; usunięto wcześniejsze 288 rozbieżnych przypadków.
  Wariant rozszerzony do dziesięciu długości Init: **12960 prób**,
  **35700480 cykli**, bez różnic. C i NASM dają identyczne wyniki.
- Trwały test `test_atari8_pokey_short_init.c` obejmuje **5760 prób
  PAL/NTSC i 5961600 cykli**: cztery konfiguracje AUDCTL, częstotliwości
  obu kanałów pary 3/4, 12 chwil wejścia, Init 1–10, aktywne cztery
  kanały i oba filtry, ponowione zapisy SKCTL oraz wszystkie trzy bity
  timerów IRQST i pin IRQ. Porównuje cały prefiks, Init i 512 cykli po
  zwolnieniu. Nie wyrównuje faz ani nie usuwa niezgodnego prefiksu.
- Oczekiwane fingerprinty powstają wyłącznie z niezależnego C012294,
  po zgodności każdego cyklu. Opcjonalny build referencyjny porównuje
  bezpośrednio wszystkie cykle; zwykły nie zawiera kodu referencji.
- Osobny test obiektu NASM/C sprawdza **65536 wejść** (także nieboolowskie
  Init) i milion kolejnych kroków. Zgodność obu implementacji nie
  zastępuje niezależnego testu funkcjonalnego.

C012294 jest przypięte do `be236d421a45cc205fc1c3786fe1cb7387c7c901`;
piny C/H są w `tests/atari8_pokey_reference_sources.json`. C jest badane
z ASan/UBSan, LSan wyłączono; asembler nie jest instrumentowany.

## Co pozostaje otwarte

To nie jest wdrożenie nowego odbiornika, dowód analogowej zgodności PCM,
rozwiązanie wszystkich jednoczesnych zmian AUDCTL ani ukończenie rodzin.
Nie ustalono zgodności dowolnego zimnego startu z fizycznym układem.
[Osobny prototyp odbiornika](ATARI8_SAP_RECEIVE_HOLD.md) korzysta z nowego
zegara, ale nadal wymaga własnego odbioru pełnych SAP i regresji.

Dowody lokalne: `build/sap-short-init-clock-audit/kernel-v1/`,
`kernel-nasm-v1/`, `native-v2/`, `native-phase-matrix/`, `durable-v1/`
i `durable-v2/`. Nieudane wcześniejsze warianty zachowano. Pierwsza
kopiowana bramka użyła dowiązania katalogu testów: kompilator odnalazł
stary nagłówek przez rzeczywistą ścieżkę, co wykrył ASan. Kolejna bramka
ma rzeczywiste kopie testów i zgodny prywatny nagłówek; poprzedniego
wyniku nie zaliczono.

Kontrole negatywne: rzeczywisty rdzeń `2fb933bf` z własnym zgodnym
nagłówkiem jest odrzucany już przy golden 0 (Init jednego cyklu).
Mutacja rzeczywistego NASM, zmieniająca dekoder wiersza 64 kHz z 2 na 3,
jest odrzucana przy stanie 2/Init=0. Obie kontrole kończą się kodem 1
z powodu różnicy funkcjonalnej, bez błędu sanitizera.

Osobna kopia poprawki samych zegarów (`native-v2`) przeszła całą
dotychczasową bramkę granic zegarów POKEY, z końcowym kodem 0.
Dowód: `clock-candidate-v2-gate-terminal.json` i
`clock-candidate-v2-verified.json`. To wcześniejsza kopia kandydata;
końcowe testy nowego kodu produkcyjnego i SDK mają odrębne wyniki.

Dodatkowa kontrola przeładowania obejmuje **456 przebiegów publicznych
zapisów**, oba niskie kanały par, oba dzielniki i 114 chwil STIMER.
Po przejściu fast→slow i wejściu w Init impuls źródła rozpoczęty przed
zmianą musi zachować maskę przeładowania. Kandydat zgadza się z C012
we wszystkich **1156644 cyklach**, przez Init oraz 2400 cykli po zwolnieniu.
Stary `2fb933bf` ma **30 niezgodnych przebiegów**, dokładnie przy zachowanej
masce. To obserwacja wyjść i IRQ, bez wstrzykiwania prywatnego stanu.
Dowód: `init-reload-mask-control/report.json`.

Pierwsza pełna bramka produkcyjnego kandydata zakończyła się kodem 2:
jednostkowy test RMT wymagał dawnych prywatnych faz `9/36`, następnie
węższe próby ujawniły oczekiwanie starego licznika impulsu oraz
natychmiastowego usunięcia maski przy Init. Wyniki zachowano w
`production-v1/`–`production-v3/`. W kopii `production-v4/` te asercje
zastąpiono zachowaniem obserwowalnym: zatrzymaniem po ustaleniu Init,
impulsem dokładnie w piątym cyklu, zgodnością kroków zbiorczych/pojedynczych
oraz brakiem fałszywego zliczenia impulsu nakładającego się na reload.
Cały jednostkowy test POKEY i końcowa bramka pięciu rodzin w tej kopii
przeszły. Kod dekodera nie został zmieniony między tymi próbami.

## Końcowy odbiór etapu — 2026-12-22

Pełne `ASAN_OPTIONS=detect_leaks=0 make -j5 test-atari8-pokey-formats`
zakończyło się kodem **0**. Zweryfikowano wszystkie **2089** przypiętych
plików funkcjonalnych: źródła, nagłówki, testy i Makefile. Podczas testu
nie zmienił się żaden plik; po przeniesieniu wyłącznie poprawionego testu
POKEY do głównego drzewa wszystkie przypięcia ponownie są zgodne.
Dowód: `production-v4/terminal.json`, `sources.json`, `verified.json`.

Nowo zbudowane próby SDK przeszły **1792 × 500 ms oraz 48 × 11 s** przy
8 kHz, z trzema natywnymi ścieżkami wyboru wejścia. Pełne PCM NASM/C
jest identyczne: **11392000 ramek na ścieżkę backendu/wyboru**, 34000000
bajtów eksportowanego baseline na backend. Żaden plik PCM tego korpusu
nie zmienił się względem `5088b5af`. Zweryfikowano wejścia, binaria,
stdout/stderr, całe eksporty i pełny zestaw zadań, dopiero po rzeczywistym
zakończeniu sterownika kodem 0. Dowód: `sdk-v1-terminals.json`,
`sdk-v1-verified.json`, `sdk-v1-build/` i `sdk-v1-results/`.

Zachowano **81 niezależnych różnic obecności sygnału z ASAP**. Brak zmian
w natywnym PCM nie oznacza rozwiązania tych różnic ani analogowej
zgodności. Prototyp odbiornika, jednoczesne split/fast/divider, zimny
start i pełny cel wszystkich rodzin pozostają odrębnymi pracami.
