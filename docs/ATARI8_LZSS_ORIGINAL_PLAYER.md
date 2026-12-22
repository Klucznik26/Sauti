# LZSS POKEY — oryginalny dekompresor 6502

## Niezależny CPU ASAP — 2026-12-22

Opcja `--asap KATALOG` dodaje drugie wykonanie tego samego XEX na
przypiętym oryginalnym CPU ASAP. Runner wymaga `asap.c` o SHA-256
`08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72`
i nagłówka `5fccbfba765bb309a7d090f2d77a868398fbee2efc120b27c6399ee0aa12116f`.
Zewnętrzne źródła i oryginalne playery pozostają niezmienione; instrumentowana
jednostka i binarium powstają wyłącznie w nowym katalogu wyników.

Proces ASAP otrzymuje XEX, adresy START/pętli/DELAY/END_LOOP oraz jawne
current/legacy. **Nie otrzymuje danych oczekiwanych ani wyniku Sauti**,
nie linkuje dekompresora lub CPU Sauti. Oryginalny CPU wykonuje instrukcje
i pamięć playera. Harness zatrzaskuje zapisy `$D200–$D208`, obserwuje
granice ramek i zwiększa bajt RTC w DELAY według wcześniejszego kontraktu.
Zdarzenia sprzętowe są wyłączone; nie uruchamiamy audio ani prawdziwego VBI.
Początkowe rejestry CPU są takie jak w dotychczasowym eksperymencie Sauti.

Wszystkie 24 profile current/legacy × 8/12/16 × cztery rodzaje danych
uzgodniły **21504 ramki, 193536 bajtów rejestrów i logiczny END_LOOP**
z kanonicznym wejściem oraz natywnym dekompresorem. W każdym profilu
zgadzają się też liczby zapisów POKEY, zwolnień RTC i instrukcji CPU:

| Wersja | Ramki | Zapisy POKEY | Zwolnienia RTC | Instrukcje na każdym CPU |
| --- | ---: | ---: | ---: | ---: |
| current | 10752 | 84504 | 10740 | 1685830 |
| legacy | 10752 | 84588 | 10752 | 1671835 |

To niezależny dowód wykonania tych oryginalnych dekompresorów, nie pełna
zgodność wszystkich instrukcji CPU, fizycznego czasu zapisów ani PCM.
Natywny dekoder nadal odbiera atomowe ramki SAP-R; opóźnienia oryginalnych
zapisów 6502 nie stają się przez ten test jego harmonogramem.
ASan/UBSan obejmują obie jednostki C, bez wyłączania `shift-base` dla tego
ograniczonego harnessu ASAP; LSan wyłączono ze względu na środowisko ptrace.
Nie zmieniono produkcyjnego C, NASM ani ABI.

Kontrola negatywna celowo uszkadza zatrzaśnięty rejestr 0 tylko w kopii
helpera ASAP. Oryginalny native przechodzi i proces ASAP kończy się kodem 0,
lecz runner odrzuca jego błędne bajty już dla current/8/mixed. Nie uznano
samego poprawnego zakończenia procesu za zgodność. Nieudany pierwszy
start kontroli, z brakującym importem w izolowanym katalogu, zachowano;
dopiero negative-v2 jest funkcjonalną kontrolą wyniku.
Osobna mutacja zwiększa jedynie raportowaną liczbę instrukcji o jeden:
PCM nie powstaje, bajty rejestrów pozostają zgodne, lecz porównanie
liczników również ją odrzuca (`count-negative-v1`).

```sh
python3 tests/probe_atari8_lzss_player.py CHECKOUT ENCODER NOWY_KATALOG \
  --mads /ścieżka/mads --version both --asap /ścieżka/asap

LZSS_ORIGINAL_SOURCE_DIR=/ścieżka/lzss-sap \
LZSS_SAP_ENCODER=/ścieżka/lzss MADS=/ścieżka/mads \
LZSS_ORIGINAL_VERSION=both LZSS_ORIGINAL_ASAP_DIR=/ścieżka/asap \
  make test-atari8-lzss
```

Bez nowej opcji runner i bramka zachowują wcześniejszy tryb. Dowody lokalne:
`build/lzss-asap-cpu-audit/durable-v2/` (wcześniejszy v1 bez porównania
liczników również zachowano), `negative-v2/`, `compatibility-v1/` i `gate-v1/`.
Pełna bramka LZSS przeszła z włączonymi oboma wariantami i nową opcją
ASAP. Jej świeże 24 profile mają identyczne XEX, skompresowane wejścia,
kanoniczne wyniki i surowe rezultaty obu CPU jak samodzielny przebieg.
Domyślne wywołanie bez `--asap` zachowało wcześniejsze 12 profili current.
Nie powtarzano pełnych bramek pozostałych rodzin przy zmianie samych testów.
Pełny cel pięciu rodzin pozostaje otwarty.

## Rozszerzenie legacy — 2026-12-22

Opcja `--version current|legacy|both` wybiera badane kodowanie.
Domyślne `current` zachowuje dotychczasowe wywołanie i układ katalogów.
Starsze oryginalne playery są odczytywane przez `git show` z lokalnej
historii tego samego checkoutu, bez zmiany jego plików lub gałęzi:
rewizja `d126f685ca1c804c8af08c73a48a5cd478fed5f1`, bezpośrednio przed
zmianą formatu `3e5fdb2edd9e1df4d3b6e2d59eb5b8c12a0e48a3`.
Sonda wymaga pełnej dostępności tej rewizji, gdy wybrano legacy;
brak historii lub inny hash pliku jest odmową, a nie zaliczeniem.

Przypięte SHA-256 oryginałów:

| Player legacy | SHA-256 |
| --- | --- |
| `playlzs.asm` | `12c4660057af9b9c02b1ceb506eb659a696778820a18562dd08663e0cba547c6` |
| `playlzs12.asm` | `abc574a10b0ea3dfbef0dd95d38a99ab3e1f3faef49887f2f0a711ec1ea1f121` |
| `playlzs16.asm` | `485017a37f7f7d07f9122286c77eb24a8f1855d565aed67a71daaf6abca5eefa` |

Kompresor dostaje jawne `-x`; profil nie jest zgadywany ze strumienia.
Oryginalny player legacy na pierwszym `SAP_LOOP` ma zapisane jedynie
wartości pomijanych rejestrów i zerową resztę. Pierwszą rzeczywistą ramkę
rozpakowuje dopiero po wejściu do tej pętli. Opcjonalny argument helpera
`--legacy` pomija więc dokładnie tę pierwszą obserwację, zamiast usuwać
lub dopasowywać bajty danych. W current obserwacja pierwszego wejścia
pozostaje wymagana: wszystkie początkowe literały są już zapisane.
Stare dziewięcioargumentowe wywołanie helpera zachowuje tryb current.

Te same cztery rodzaje własnych danych z tabeli niżej przechodzą dla
wszystkich 8/12/16 legacy: **12 profili, 10752 ramki, 84588 zapisów
POKEY, 10752 zwolnienia RTC i 1671835 instrukcji CPU**.
Jednoczesny przebieg `both` potwierdza także wcześniejsze 12 current:
10752 ramki, 84504 zapisy, 10740 zwolnień RTC i 1685830 instrukcji.
Źródła ASM, pliki XEX, skompresowane wejścia, kanoniczne dane i stdout
wszystkich 12 current są bajtowo identyczne z wcześniejszym odbiorem.

Rzeczywista mutacja natywnego kopiowania przesuwa wskaźnik historii legacy
o dwa bajty zamiast jednego, pozostawiając current bez zmian.
Nowe testy odrzucają ją funkcjonalnie w **11 profilach legacy**, przy
12 zaliczonych current. Legacy 8/overlap pozostaje dodatnią kontrolą:
okres danych 17 jest większy niż 16-bajtowe okno, więc nie wykonuje takiej
kopii. Nie nazywamy tego profilu kontrolą negatywną. Brak błędów sanitizerów.

Próby wykonano z ASan/UBSan i wyłączonym LSan. Nie zmieniono źródeł
dekodera, CPU, POKEY ani jąder NASM. Nadal sprawdzamy rejestry i logiczne
EOF, nie fizyczny czas zapisów, niezależny CPU lub analogowe PCM.
RTC zwalnia harness; nie zastępuje to rzeczywistego przerwania VBI.

```sh
python3 tests/probe_atari8_lzss_player.py CHECKOUT ENCODER NOWY_KATALOG \
  --mads /ścieżka/mads --version both

LZSS_ORIGINAL_SOURCE_DIR=/ścieżka/lzss-sap \
LZSS_SAP_ENCODER=/ścieżka/lzss MADS=/ścieżka/mads \
LZSS_ORIGINAL_VERSION=both make test-atari8-lzss
```

Zmienna `LZSS_ORIGINAL_VERSION` domyślnie wynosi `current`, zachowując
dotychczasową opcjonalną bramkę. `both` dodaje legacy bez pomijania current.
Dowody lokalne: `build/lzss-legacy-6502-audit/durable-v1/`,
`negative-v1/` i `gate-v1/`. Pierwszy pilot i osobna macierz poprzedzały
trwałe narzędzie; nie zastępują jego odbioru.

Pełna bramka LZSS z `LZSS_ORIGINAL_VERSION=both` przeszła (kod 0,
146 s), z ASan/UBSan i wyłączonym LSan. Świeże 24 profile wykonane
przez gałąź skryptu mają te same programy, strumienie, oczekiwane bajty
i wyniki co samodzielny odbiór. Zachowano wszystkie przypięcia źródeł
oraz rzeczywiste kody procesów. Kontrole opcji odrzucają brak jawnego
legacy dla jego danych, powtórzoną/obcą opcję helpera oraz błędną wersję
runnera przed utworzeniem katalogu wynikowego. Pełnej niezmienionej
bramki pięciu rodzin nie powtarzano dla rozszerzenia samych testów.

## Wcześniejszy odbiór current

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
