# POKEY: rozłączanie pary przy zmianie dzielnika

Odbiór v26 zakończony 2026-12-20, baza `d0dcfa4d`. Zachowano poprawki
v24, a maskowanie przeładowań i przeniesień powiązano z rzeczywistymi
impulsami selektora zamiast pominiętych zboczy nominalnego nowego dzielnika.
Pełny cel pięciu rodzin pozostaje aktywny; warianty po v26 są odizolowane.

## Odbiór v26

Kończący się selektor może pominąć nominalne zbocze nowego dzielnika.
Nie wolno zachować dla niego kredytu maskowania, który pochłonąłby następny
prawidłowy impuls. Przeładowanie maskuje też całe nakładające się okno
rzeczywistych dostarczeń. Przy rozłączeniu w trakcie niskiego borrow
konwersja wysokiego licznika korzysta z kolejki selektora.
Nie zmieniono ABI, układu stanu ani alokacji; domyślny profil SDK pozostał
bez zmian. Jest to logika zdarzeń rejestrowych, bez nowego jądra DSP.

| Bramka v26 | Wynik |
| --- | --- |
| Pięć rodzin, MPT NASM x86-64 | pełny przebieg ASan/UBSan, kod 0 |
| MPT portable | osobny pełny przebieg ASan/UBSan, kod 0 |
| Niezależne granice zegara | STIMER reference i długie powroty, kod 0 |
| Nowa stała regresja selektora | 4456 PAL/NTSC, 141245472 zegary z prefiksami, plain/IRQEN ACK, per-clock C012294 i ASan/UBSan |
| Krótki split ze zmianą dzielnika | 229824 przypadki, 1905 → 531 niezgodnych; 1374 poprawione, bez nowych przypadków i kategorii |
| Dalsze zapisy/routing/STIMER | 168480 sekwencji, 2886 → 2484 niezgodne; 402 poprawione, bez nowych przypadków i kategorii |
| Split bez zmiany dzielnika | 229824 przypadki, 447 niezgodnych; identyczne maski i pierwsze zegary jak wcześniejsza baza |
| Rzeczywiste RMT po kontrolowanym Init | 3874/3874 dostępnych okien zgodnych; jeden znany niedostępny wzorzec, zbiorczy kod 1 |
| Trzy składowe Dimos | dodatkowe 6/6 okien cyfrowych; ten sam hash sondy co główny korpus |
| Cztery rzeczywiste mono/stereo RMT | 16 wariantów po 48000 ramek; hashe PCM identyczne z v24/v14 |

Zachowano wszystkie regresje v24, oba rozbudowane testy filtrów i 4224
długie ogony z referencją. Nowe wejścia selektora pochodzą ze statycznej
listy zapisów rejestrowych; oczekiwane hashe generuje wyłącznie przypięty
C012294. Kontrola negatywna odrzuca v25 przy indeksie 64.
Migawka v26 obejmuje 230 przypiętych plików i pięć nakładek.
Dowody: `final-v26-accepted.json`, `v26-snapshot.json`,
`v26-worktree-transfer.json`, `final-v26-{family,clock,mpt-portable}.log`,
potwierdzenia `*-exit.json`, `final-v26-corpus/report.json`,
`dimos-components-v26/report.json`, `real-pcm-comparison-v26.json`,
`report-v26.json`. LSan był wyłączony; pozostałe ograniczenia profilu
początkowego i niezależnego brzmienia opisano poniżej.

## Zmiana zachowania v24

Rozłączenie szybkiej pary i wybór wolnego zegara zachowują rozdzielone
liczniki oraz już rozpoczęte wysokie przeniesienie, także gdy jednocześnie
zmienia się dzielnik 28/114. Konwersja korzysta z rzeczywiście oczekującego
impulsu selektora. Okno przeładowania wysokiego kanału maskuje stare i nowe impulsy,
które nie powinny pomniejszyć świeżo pobranego licznika. Krótsza maska nie skraca
już wcześniej zachowanego dłuższego okna.

Gdy niski kanał kończy zawinięcie, zachowane zostają oba terminy wyjścia
oraz oryginalny termin pobrania AUDF wysokiego kanału. Zachowane wysokie
zdarzenie stosuje też dotychczasową regułę anulowania IRQ na strobe STIMER;
jego przebieg nadal może się zakończyć.

Próbka filtra wysokiego źródła przypada przed zmianą przebiegu. Zdarzenie,
które już przeszło termin próbki, nie tworzy nowej próbki po późniejszym
włączeniu filtra. Warunki dla zachowanego terminu korzystają z właściwej
jedno- lub dwuzegarowej historii włączenia. Chwilowe zapisy bez upływu
zegara nie zastępują tej historii bieżącą wartością rejestru.

Nie zmieniono publicznego ABI, układu stanu ani alokacji. To logika
sterowania zdarzeniami rejestrowymi; nie dodano nowego jądra DSP.
Domyślny reset SDK pozostaje dotychczasowy.

## Historyczny odbiór v24

Nowe fingerprinty oblicza wyłącznie zewnętrzny C012294 przypięty w
`tests/atari8_pokey_reference_sources.json`. Po wyborze profilu testy
osiągają stany timerów przez zapisy i zegary, bez wstrzykiwania liczników.
Nowe szczegółowe próby używają SKCTL=$03 i opóźnionego modelu STIMER.

| Stała regresja v24 | Zakres PAL/NTSC | Wynik |
| --- | ---: | --- |
| Długie ogony rozłączenia | 8448 przebiegów, 336977536 zegarów z prefiksami | niezależne hashe, per-clock i ASan/UBSan zgodne |
| Split i STIMER | 216 przebiegów, 276480 zegarów | niezależne hashe, per-clock i ASan/UBSan zgodne |
| Jednoczesne przełączanie filtrów | 73728 przebiegów, 240611328 zegarów, 1024 grupy fingerprintów | niezależne hashe, per-clock i ASan/UBSan zgodne |
| Historia filtra przed/po split | 115200 przebiegów, 375955200 zegarów, 1600 grup fingerprintów | niezależne hashe, per-clock i ASan/UBSan zgodne |

Łącznie nowe stałe regresje obejmują 197592 przebiegi i 953820544 zegary
z prefiksami; wstępny Init64 jest wykonywany oddzielnie. Zachowano też
wcześniejsze 2206 prób przełączania źródła/dzielnika.

| Bramka końcowego v24 | Wynik |
| --- | --- |
| RMT, SAP, LZSS POKEY, VGM POKEY, MPT/MPD/MD1/MD2 | pełny przebieg, ASan/UBSan, MPT NASM x86-64, kod 0 |
| MPT portable | osobny pełny przebieg z ASan/UBSan, kod 0 |
| Niezależne granice zegara | STIMER reference i rozszerzone powroty, ASan/UBSan, kod 0 |
| Rzeczywiste RMT po kontrolowanym Init | 3874/3874 dostępnych okien zgodnych; jeden wzorzec niedostępny, zbiorczy kod 1 |
| Trzy składowe Dimos | dodatkowe 6/6 okien cyfrowych zgodnych |
| Cztery rzeczywiste mono/stereo RMT | 4 warianty po 48000 ramek na moduł; wszystkie hashe PCM zgodne z v14 |

LeakSanitizer był wyłączony (`ASAN_OPTIONS=detect_leaks=0`); odbiór nie
potwierdza wykrywania wycieków. Stary końcowy komunikat testu MPT zawiera
napis „public family decoder pending”; nie opisuje aktualnego zakresu
bramki, która obejmuje również publiczne adaptery i host.

## Szersze macierze i granice dowodu

| Pomiar O2 | v14 | v24 |
| --- | ---: | ---: |
| Rozłączenie i zmiana dzielnika: 229824 okna po 1200 zegarów | 42742 niezgodne | 1905 niezgodnych; 40837 poprawionych okien, 0 nowych przypadków i kategorii |
| Dalsze zapisy/routing/STIMER: 168480 sekwencji | 4122 niezgodne | 2886 niezgodnych; 1236 poprawionych, 0 nowych przypadków i kategorii |
| Długie ogony: 4224 próby PAL, 159634112 zegarów po zmianie | 1856 niezgodnych | 0 niezgodnych |
| Jednoczesne przełączanie filtrów: 36864 próby PAL | 18452 niezgodne | 0 niezgodnych |
| Filtr 0–4 zegary przed split: 23040 prób PAL | 12146 niezgodnych | 0 niezgodnych |
| Filtr wyłączony 0–4 zegary po split i włączony po 1–3: 34560 prób PAL | 18363 niezgodne | 0 niezgodnych |

Żaden prefiks tych macierzy nie był błędny. Ogon długich prób zależy od
danych: `(258 + 2 * (max(nowe_AUDF_low, nowe_AUDF_high) + 1)) * okres + 32`.
Zakres 7312–87812 zegarów obejmuje początkowe zawinięcie i dwa najdłuższe
nowe okresy. Krótkie i długie pomiary pozostają osobnymi zakresami dowodu.

V20 odrzucono mimo przejścia pełnych bramek rodzin i zegara: dodatkowa
macierz filtrów wykryła 40 nowych niezgodnych wejść i 67 nowych kategorii.
V23 przeszedł nową regresję jednoczesnych filtrów, lecz historia włączenia
na jeden zegar przed split ujawniła 12 nowych wejść i 28 nowych kategorii.
V24 usuwa oba problemy. Kontrole negatywne odrzucają odpowiednio v14
(długi ogon, indeks 1), v19 (STIMER, indeks 0), v20 (filtry, grupa 264)
i v23 (historia, grupa 48). Pozostałe kontynuacje odrzuconych wariantów
przerwano kodem 130; nie zaliczono ich jako pełnego odbioru.

W odbiorze v24 pozostało 1905 krótkich okien i 2886 dalszych sekwencji.
V26 zmniejszył te liczby do 531 i 2484; cały zakres nadal wymaga pracy.
Nowe próby nie rozstrzygają wszystkich SKCTL, aktywnego STIMER,
SIO ani analogowego brzmienia. Bezpośredni VGM nadal odrzuca SKCTL=$23;
mapowanie tego profilu przez istniejącą maszynę SAP jest osobnym mechanizmem.
[Stan pięciu rodzin](ATARI8_AUDIO_STATUS.md) opisuje również ograniczenia
korpusów, pełnych TIME, podutworów i niezależnego PCM.

## Rzeczywiste wejścia i profil początkowy

Sonda korpusu `--settled-init` jawnie ustawia `experimental_stimer=true`
i wykonuje Init64/STIMER4. Zwykły reset SDK pozostawia ten wewnętrzny
przełącznik wyłączony. Korpus sprawdza cztery wyjścia, dwa filtry i poziom
cyfrowy, oba harmonogramy, PAL i maksymalnie 5 s przycięte do TIME.
To porównanie POKEY na natywnych zapisach, nie niezależnego trackera,
domyślnego początku SDK, analogowego PCM ani pełnych TIME.

Połączony wyciąg Dimos nadal ma `known-asap-rejection`. Wcześniejszy audyt
już wydzielił trzy obrazy na podstawie jawnych adresów oryginalnego wrappera
SAP i porównał ramkowe rejestry z oryginalnym driverem przez pełne TIME.
V24 ponownie potwierdził hashe i identyczność bajtów trzech wycinków
z oryginalnym SAP, a następnie sześć dodatkowych okien cyfrowych POKEY.
To osobny dodatek; nie zastępuje odrzuconego obrazu w głównym korpusie.

Cztery rzeczywiste próby PCM trwają sekundę na wariant przy 48 kHz.
Domyślny harmonogram, timed, przybliżony INIT i odtworzony INIT zachowują
hashe v14, lecz nadal nie potwierdzają zgodności brzmienia z ASAP.
Osobny renderer z wymuszonym opóźnionym STIMER zachował wszystkie te
same hashe. Nie daje to podstaw do zmiany domyślnego profilu SDK.
[Diagnoza INIT](ATARI8_RMT_OBSERVED_INIT.md) pozostaje aktualna.

## Odtwarzanie i pochodzenie

Pełny odbiór korzystał z izolowanej migawki bazy `4096165a`, 11 nakładek
oraz 227 przypiętych plików. Po zakończeniu sprawdzono ich identyczność
z przeniesionym worktree. Równoległe zmiany Opus pozostają poza etapem.
Źródła referencji, muzyka, PCM i duże logi pozostają poza repozytorium.

```sh
ASAN_OPTIONS=detect_leaks=0 make test-atari8-pokey-formats
ASAN_OPTIONS=detect_leaks=0 PORTABLE=1 sh tests/run_atari8_mpt_tests.sh
ASAN_OPTIONS=detect_leaks=0 RMT_POKEY_CLOCK_STIMER_REFERENCE=1 RMT_POKEY_LONG_RETURN=1 RMT_POKEY_REFERENCE_DIR=/sciezka/do/przypietego/c012294 sh tests/run_atari8_pokey_clock_tests.sh
```

Samodzielna szeroka diagnoza, z osobno dostarczonymi źródłami C012294:

```sh
cc -O2 -std=c11 -Wall -Wextra -Werror -Isrc/decoders/retro/atari8 -I"$REFERENCE_DIR" tests/probe_atari8_pokey_compound_split_reference.c src/decoders/retro/atari8/atari8_pokey.c "$REFERENCE_DIR/c012294.c" -lm -o /tmp/sauti-compound-split
/tmp/sauti-compound-split --diagnostic
/tmp/sauti-compound-split --strict --long
```

`--diagnostic` wypisuje wszystkie niezgodności i zwraca 0 niezależnie od
ich liczby: **nie jest bramką zgodności**. `--strict` zwraca 1 przy różnicy;
błędne argumenty dają 2. Kolumny BAD opisują parę, stary dzielnik,
distortion, indeksy AUDF, mutację, fazę, maskę błędów i pierwszy niezgodny
zegar po zapisie. Maska: raw=1, filtry=2, IRQST=4, poziom=8, zły prefiks=16.

Lokalne artefakty: `build/pokey-origin-return-audit/`, szczególnie
`final-v24-accepted.json`, `report-v24.json`, `v24-snapshot.json`,
`v24-worktree-transfer.json`, `final-v24-{family,clock,mpt-portable}.log`,
odpowiadające im `*-exit.json`, `final-v24-corpus/report.json`,
`real-pcm-final-v24/report.json`, `real-pcm-comparison-v24.json`,
`dimos-components-v24/report.json`, `forced-stimer-comparison-v24.json`,
`split-filter-history-v24-asan.log` i kontrole negatywne.

## Droga do v26 i dalsze prototypy

V25 poprawił 1114 krótkich okien i 378 dalszych sekwencji względem v24,
lecz rozszerzenie tych wejść do dłuższych ogonów ujawniło opóźnienie
jednego okresu dzielnika. Kredyt maskowania dotyczył impulsu nowego źródła,
który nie przechodził przez kończące się okno selektora, i pochłaniał
następny prawidłowy impuls. Czysty ton i okresowe kasowanie IRQST ujawniły
błąd wcześniej niż bramkowany poly5 przebieg oryginalnego profilu.

V26 maskuje rzeczywiste dostarczenia oraz całe okno przeładowania.
Przeszedł 4456 długich przebiegów PAL/NTSC (141245472 zegary), plain/ACK,
z ASan/UBSan i porównaniem per-clock z C012294. Szerokie krótkie okna
mają 531 błędów, dalsze sekwencje 2484, bez nowych przypadków i kategorii
względem v24. Zachował oba nowe testy filtrów i 4224 długie ogony.
Pełny odbiór v26 zakończono; jego wyniki podano na początku dokumentu.
Dowody: `report-v25.json`, `report-v26.json`, `split-mux-*`,
`mux-long-trace-*`, `split-divider-v26.log`, `followups-v26.log`.


V27 zmniejszał liczbę krótkich rozbieżności, lecz nowy długi ogon wykazał
pominięcie okresu. V28 maskuje także dostarczenie do niskiego licznika.
V31 przenosi poprawny termin próbki wysokiego filtra na rozłączenie bez
zmiany dzielnika. V32 usuwa kredyt pominiętego nominalnego zbocza wysokiego
licznika. Te ostatnie poprawki pozostają poza odebranym v26.

V32 ma zero rozbieżności w dwóch osobnych macierzach po 229824 przypadki.
Nowe 3912 długich prób PAL/NTSC (124013560 zegarów) przeszło C012294 oraz
ASan/UBSan. Zachowano wcześniejsze testy; pełny odbiór v32 jest w toku.
Nadal pozostaje 2484 dalszych sekwencji i luka niezależnego PCM.
Wstępny V34 zmniejszył dalsze sekwencje do 1008 bez nowych przypadków
w krótkiej macierzy; 5904 długie próby oraz szeroki test zegar/STIMER są
zgodne. Pełny odbiór pozostaje otwarty. V33 odrzucono
za 240 nowych przypadków mimo mniejszej łącznej liczby rozbieżności.
Dowody prototypów: `report-v27.json`–`report-v34.json`, `v32-snapshot.json`,
`source-credit-v32/`, `pending-filter-v31/`, `wrap-v27/`,
`followup-stimer-v34/`. Wyniki dotyczą wskazanych profili cyfrowych,
nie całego celu, domyślnego początku SDK ani zgodności analogowego PCM.
