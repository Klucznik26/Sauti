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
