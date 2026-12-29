# RMT v1: instrumenty przez publiczny SDK

2026-12-21. Rozszerzenie [macierzy instrumentów](ATARI8_RMT_INSTRUMENT_MATRIX.md)
o odczyt PCM i cykl życia publicznego dekodera. Zmieniono wyłącznie narzędzia
testowe i dokumentację. Kod dekodera, POKEY, NASM i ABI pozostaje bez zmian.

Opis dotyczy odbioru `5088b5af`. Pełne ponowienie na poprawce wspólnego
POKEY, z nowymi binariami i osobnymi wynikami, opisuje
[odbiór połączeń liczników](ATARI8_POKEY_SLOW_JOIN.md).

## Zakres odbioru

Wejściem jest dokładnie 1792 modułów wcześniej porównanych z oryginalnym
playerem ASAP: 1024 single, 512 multi i 256 wrap. Połowa każdej macierzy
jest mono, połowa stereo. Każdy moduł przechodzi 500 ms przy 8 kHz.
Dodatkowo po 16 modułów z każdej macierzy przechodzi 11000 ms: single
0–14 i 168, multi 0–15, wrap 0–15. Cichy single 168 pozostaje w odbiorze.
Nie wymaga się, aby każdy poprawny instrument generował sygnał.

Łącznie jest to **1840 prób i 11392000 ramek PCM na pełną ścieżkę
backendu/wyboru wejścia**. Eksportowany baseline zajmuje **34000000 bajtów
S16 na backend**. To liczba ramek z uwzględnieniem dłuższych powtórzeń,
a nie liczba różnych utworów ani całego renderowania wykonywanego przez seek.

Każdą próbę wykonują dwa rzeczywiste programy: z zewnętrznym jądrem
NASM DAC (`SAUTI_POKEY_DAC_EXTERNAL`) oraz z przenośnym jądrem C.
Wszystkie bajty wyeksportowanego PCM obu programów są porównywane.
Wewnątrz każdego programu dotychczasowa sonda sprawdza:

- jawny wybór linii 0, domyślne odzyskiwanie i jawne odzyskiwanie `auto`;
- zgodność PCM przy odczytach po 37 i 4096 ramek;
- reset, wczesny i późny seek oraz wycofanie nieudanego seek;
- pozycję i EOF przy jawnie zadanej długości.

Reset, seek i rollback są sprawdzane na dekoderze z domyślnym
odzyskiwaniem; pozostałe dwa wybory są wzorcami pełnego PCM.

Wybór kodeka jest jawny: `atari-rmt-experimental`. Każdy własny moduł ma
jedno wejście w mapie. To nie jest odbiór automatycznego rozpoznawania kodeka,
wielu podutworów ani naturalnego końca utworu. Profile pozostają PAL,
instrument speed 1 i domyślne strojenie; tempo sekwencji wynosi 1, 2 lub 4.

## Odtworzenie

Z katalogu głównego repozytorium, z nowymi katalogami wynikowymi:

```sh
ASAN_OPTIONS=detect_leaks=0 python3 tests/probe_atari8_rmt_instrument_matrix.py \
  /katalog/przypietego/asap build/nowa-macierz-instrumentow
python3 tests/build_atari8_rmt_instrument_sdk.py build/nowy-sdk-build
ASAN_OPTIONS=detect_leaks=0 python3 tests/probe_atari8_rmt_instrument_sdk.py \
  build/nowa-macierz-instrumentow \
  build/nowy-sdk-build/sdk-nasm build/nowy-sdk-build/sdk-portable \
  build/nowy-sdk-wyniki
```

Builder wymaga x86-64/NASM i buduje C z ASan/UBSan; asembler nie jest
instrumentowany. Sam udany build nie oznacza przejścia testów. Runner
wymaga kompletnej poprawnej macierzy 1792 modułów, sprawdza ich SHA-256,
sprawdza obecność dwóch różnych programów i przypina ich skróty. Zapisuje
komendy, statusy, stdout, stderr i pełne pliki PCM. Pierwszy błąd daje kod 1;
nie są pomijane przypadki ani nadpisywany istniejący katalog wyników.

Opcja `--pcm-output DIR` sondy `probe_atari8_rmt_recovered_host.c` musi
poprzedzać jej pozostałe opcje. Eksport `entry-N.s16` używa wyłącznego
utworzenia pliku, także dla zerowej długości. W użytych buildach x86-64
próbki są little-endian. Dotychczasowe wywołanie bez eksportu zachowuje
stdout. Osobne kontrole sprawdziły brak nadpisania pliku i eksport 0 bajtów.

Kontrola negatywna uruchamia oba rzeczywiste backendy, po czym zmienia
ostatni bajt jednego wyeksportowanego PCM. Oba programy kończą kodem 0,
z identycznym stdout i pustym stderr; runner odrzuca tę pojedynczą różnicę
w 8000-bajtowym wyniku. Nie zmieniano oczekiwanych danych referencji.

## Niezależne PCM pozostaje otwarte

2026-12-22: [dalsza diagnoza single/232](ATARI8_ASAP_REFERENCE_CONTRACT.md)
pokazuje utratę znaku delty ASAP przy przejściu od zerowej głośności
do niezerowej. Świeże ścieżki RMT i wykonywalnego SAP dają krótki sygnał,
a surowy stan i mikser ASAP różnią się już w pierwszym włączeniu głosu.
Liczba 81 pozostaje historycznym wynikiem porównania, nie listą 81
udowodnionych błędów Sauti. Nie zmieniono ani nie zaliczono tym PCM SDK.

Osobny pomiar wykonał wszystkie 1792 moduły przez niezmieniony przypięty
ASAP, korzystając z tych samych wrapperów SAP co macierz logiczna.
Każdy wynik ma 4000 ramek przy 8 kHz. W **81 przypadkach** natywny SDK
i ASAP różnią się obecnością niezerowego sygnału przynajmniej jednego
kanału. To porównanie obecności sygnału, nie miara zgodności przebiegu.
Bajtowej zgodności NASM/C nie uznano za niezależną zgodność analogowego PCM.

Dla 59 rozbieżnych przypadków single odtworzono rzeczywiste zapisy INIT
oryginalnego playera. Przy 48 kHz, w pierwszych 500 ms, ich liczba spada
z 59 do 47 po odtworzeniu INIT i do 34 po uwzględnieniu również czasów
zapisów PLAY. Ostatni krok usuwa 14 różnic i wprowadza jedną. Ślady oraz
niezmienione PCM wersji ASAP z obserwatorem i bez niego są zachowane.
Nie dobrano fazy, przesunięcia ani wzmocnienia do otrzymania zgodności.

Dalsze odtworzenie rzeczywistych zapisów w niezależnym C012294 ujawniło
osobną różnicę wspólnego rdzenia POKEY: po połączeniu wolnych liczników
zdarzenie wysokiego kanału, rozpoczęte przed zmianą AUDCTL, może otrzymać
ponownie trzycyklowe opóźnienie przeniesienia. Minimalny przykład wymaga
trzech zapisów. Kandydat poprawki jest badany w izolowanej kopii; poniższy
odbiór SDK go nie zawiera i nie zamyka tej różnicy.

Dowody lokalne: `build/rmt-v1-sdk-lifecycle-audit/`, w szczególności `final/`,
`verified.json`, `terminal.json`, `final-source-snapshot.json`,
`build-verified.json`, `repro-verified.json`, `compatibility.json`,
`negative-pcm/verified.json`, `asap-pcm/`, `startup-single-v2/`,
`replay-diagnostic/` i `minimal-join/`. Skróty źródeł oraz binariów są
sprawdzane oddzielnie od wyników testu. Nie zaliczono całej rodziny RMT,
innych playerów, NTSC, payloadów v2 ani pełnego celu pięciu rodzin.

## Bajt sterujący obwiedni v1 — 29.12.2026

Punktem wyjścia jest [macierz 2048 kombinacji](ATARI8_RMT_INSTRUMENT_MATRIX.md#wszystkie-wartości-bajtu-sterującego-v1-2026-12-29).
Każdy z poniższych pomiarów obejmuje mono i stereo. W pierwszym
porównujemy obie implementacje DAC przy zwykłym starcie SDK. W drugim
korzystamy z odrębnego modelu POKEY i wyrównujemy stan początkowy
rejestrami. Nie porównujemy próbek pomiędzy tymi dwoma konfiguracjami.

### Kontrola SDK przy 8 kHz

Sonda sprawdza sumy SHA-256 wygenerowanych modułów, ich tryb tabeli,
bajt sterujący i układ kanałów względem kompletnego raportu ASAP.
W każdym przebiegu porównuje wybór domyślny, jawne `auto` oraz linię
0. Sprawdza porcjowanie, reset, seek, odczyt po odrzuconym skoku
za koniec oraz EOF przy narzuconym czasie. Eksport S16 musi być
identyczny bajtowo w kompilacjach z NASM DAC i z przenośnym DAC.
Dłuższe przypadki mają ustawione bity filtru i portamento oraz kod
zniekształcenia $0E. Obejmują osiem poleceń, cztery tryby tabeli
i obie liczby kanałów.

```bash
python3 tests/build_atari8_rmt_instrument_sdk.py build/rmt-accept-sdk
ASAN_OPTIONS=detect_leaks=1 python3 tests/probe_atari8_rmt_instrument_sdk.py \
  build/rmt-accept-controls build/rmt-accept-sdk/sdk-nasm \
  build/rmt-accept-sdk/sdk-portable build/rmt-sdk-control-results --controls --jobs 16
```

### C012294 i publiczny dekoder przy 48 kHz

Wariant `--play-rows` pobiera wartości wszystkich dziewięciu rejestrów
na układ z pliku `reference.rows` oryginalnego playera ASAP.
Sonda sprawdza liczbę, kolejność i wartości zapisów Sauti. Odrzuca
także dodatkowe zapisy pomiędzy wywołaniami. Model C012294 otrzymuje
bajty ze śladu ASAP. Dla każdej kości po każdym takcie sprawdzamy
cztery wyjścia, dwa zatrzaski filtrów i sumę cyfrową. Oddzielny test
PCM stosuje [niezależny filtr i ustaloną granicę 7 S16](ATARI8_RMT_SKCTL_PCM.md#wzorzec-pcm-i-granica-błędu).
SDK musi odtworzyć wynik Sauti liczony zegar po zegarze bez żadnej
różnicy, także po resecie i przewinięciu.

Próba używa PAL 1 773 447 Hz, SKCTL=0 przez 64 takty, SKCTL=3
i jednej klatki INIT. Wszystkie rejestry danego PLAY trafiają do modelu
jednocześnie co 35 568 taktów, od taktu 0. To jawny harmonogram
`simultaneous` dla tego testu. Migawki nie określają fizycznych czasów
zapisów procesora. Okno 1283 ms obejmuje 64 wywołania PLAY. Czas wynika
z długości śladu i nie określa naturalnego końca utworu.

```bash
src=src/decoders/retro/atari8
cc -O3 -std=c11 -DRMT_REFERENCE_SDK -Iinclude -Isrc/maktabasauti \
  -I"$RMT_POKEY_REFERENCE_DIR" "$src/maktabasauti_rmt.c" \
  src/maktabasauti/mks_{alloc,pcm,reader,io,core,nolegacy,registry,decoder}.c \
  tests/probe_atari8_rmt_pokey_reference.c "$RMT_POKEY_REFERENCE_DIR/c012294.c" \
  "$src"/atari8_{rmt,rmt_voice,rmt_cycle,rmt_player,rmt_stream,pokey,pcm}.c \
  -lm -o build/rmt-accept-sdk/rmt-pokey-reference
python3 tests/probe_rmt_controls_pcm.py build/rmt-accept-controls \
  build/rmt-accept-sdk/rmt-pokey-reference build/rmt-control-reference.json --jobs 14
python3 tests/test_rmt_reference_versions.py build/rmt-accept-sdk/rmt-pokey-reference --sdk
```

W przebiegu C012294 nie było różnic cyfrowych na 6 989 822 976
taktach liczonych łącznie dla obu układów. Zgodne były wszystkie
1 769 472 zapisy i wszystkie 126 124 032 ramki SDK względem Sauti.
Dla mono i stereo sonda odrzuciła skrócenie śladu o bajt, dopisanie
bajtu oraz zmianę jednego bitu pierwszego zapisu. Ponowna regresja
bez `--play-rows` przeszła w 740 konfiguracjach v0/v1/v2 dla PAL
i NTSC, łącznie 7 549 268 ramek.

| Polecenie | Przypadki | Maksymalny błąd S16 wobec C012294 | Największy RMS kanału |
|---|---:|---:|---:|
| 0 | 256 | 2 | 0,599699 |
| 1 | 256 | 2 | 0,669187 |
| 2 | 256 | 2 | 0,696510 |
| 3 | 256 | 2 | 0,439656 |
| 4 | 256 | 2 | 0,701967 |
| 5 | 256 | 2 | 0,713804 |
| 6 | 256 | 2 | 0,713804 |
| 7 | 256 | 2 | 0,515605 |

### Wynik publicznego SDK przy 8 kHz

Z ASan, UBSan i LSan przeszło 2048 prób po 500 ms oraz 64 próby
po 11 s. Na pełną ścieżkę wyboru wejścia i wersję DAC przypadło
13 824 000 ramek PCM. Eksportowane dane obu wersji były identyczne
na wszystkich 41 472 000 bajtach S16. Po zakończeniu odczytano ponownie
każdy plik i sprawdzono jego SHA-256. Wszystkie 2112 przebiegów miało
niezerowy sygnał. Sanitizery instrumentują kod C. Osobny pomiar 48 kHz
z C012294 wykonano w kompilacji zoptymalizowanej bez sanitizerów.
