# RMT v1: niezależna macierz instrumentów i efektów

2026-12-21. Nowe porównanie własnych poprawnych modułów z oryginalnym
playerem przypiętego ASAP. Nie zmieniono kodu dekodera, strojenia, POKEY,
ABI ani jąder NASM. Dotychczasowy szeroki test v1 był porównaniem dwóch
wersji Sauti; poniższy wynik wykorzystuje niezależne wykonanie playera.

## Zakres danych i wynik

Wszystkie przypadki są PAL, instrument speed 1, jawna linia początkowa 0
i domyślne strojenie Sauti; tempo sekwencji wynosi 1, 2 lub 4.
Generator i ziarna są zapisane w
`tests/rmt_v1_instrument_fixture.py`. Żadnego przypadku nie odrzucono
z macierzy z powodu różnicy wyniku.

| Macierz | Moduły | Wiersze na moduł | Zgodne wiersze |
| --- | ---: | ---: | ---: |
| Jeden instrument, 1–8 wpisów tabeli i 1–8 kroków obwiedni, mono/stereo | 1024 | 256 | 262144 |
| Wszystkie 4/8 kanałów aktywne, 1–8 instrumentów i osobne ścieżki | 512 | 256 | 131072 |
| Tabele 240–243 wpisy, obwiednie przy `$FC/$FD/$FE/$FF`, mono/stereo | 256 | 1024 | 262144 |
| Łącznie | **1792** | — | **655360** |

W każdej macierzy połowa modułów jest mono, połowa stereo. Porównano
pełne dziewięć rejestrów każdego chipa w każdym wierszu, bez przesunięcia,
doboru fazy, zmiany strojenia lub usuwania zdarzeń. Dane obejmują polecenia
0–7, wszystkie kody zniekształcenia, filter/portamento, cztery tryby tabeli,
AUDCTL, slide/minimum głośności, opóźnienie, vibrato i frequency shift.
Sekwencja powtarza własną linię; nie jest to korpus rzeczywistych nagrań.

Przy końcu obwiedni `$FD–$FF` indeks może przejść przez 0 i czytać
nagłówek instrumentu. Dla `$FE/$FF` również sam trójbajtowy krok przecina
granicę 256 bajtów. Nowy test wykonuje te przypadki, zamiast sprawdzać
wyłącznie strukturę pliku lub pojedynczy krok kursora.

## Player a analiza metadanych ASAP

Pierwsze 168 przypadków sprawdzono także bezpośrednio jako RMT. Przy
przypadku 168 referencja odmówiła przed generowaniem: jej analiza
audibility zwróciła zero ramek instrumentu i zero wykrytych podutworów.
Osobny pomiar potwierdził poprawny nagłówek RMT i odmowę `ASAPInfo_Load`.
Natywny odczyt tego przypadku przechodzi i pozostaje wyciszony.
Nie uznano odmowy metadanych za błąd natywnego odtwarzania ani zgodność.

Końcowy most najpierw eksportuje dwa stałe profile SAP — mono/stereo —
przez `ASAPWriter_WriteSap` z tego samego przypiętego, niezmienionego
ASAP. Dla każdego przypadku zastępuje wyłącznie segment modułu `$4000`.
Player, jego tablice i kod INIT/PLAY pozostają niezmienione. Dzięki temu
własne ciche dane są wykonywane bez ponownego odgadywania długości RMT.
Pierwsze 168 wyników surowego RMT zachowuje zgodność z tą ścieżką SAP.

Referencja kończy normalnie po żądanej liczbie ramek. Nie używa SIGPIPE,
modyfikacji CPU, dopasowanych tabel ani korekty zegara. Piny C/H są
identyczne z [pozostałymi próbami ASAP](ATARI8_MPT_DISPATCH_ADMISSIONS.md).
Zewnętrzne źródła i player nie są dołączane do Sauti.

## Czułość testu i uruchomienie

Rzeczywista izolowana mutacja pomija zawijanie indeksu w
`atari8_rmt_envelope_next`. Zostaje odrzucona we wszystkich **192**
przypadkach `$FD–$FF`; **64** kontrole `$FC` zachowują zgodność.
To błąd porównania rejestrów, bez błędu sanitizera. Nie zmienia się danych
referencji ani oczekiwanych wyników. Oryginalny kod produkcyjny pozostał
bez zmian.

```sh
ASAN_OPTIONS=detect_leaks=0 python3 tests/probe_atari8_rmt_instrument_matrix.py \
  /katalog/przypietego/asap build/nowa-macierz-instrumentow
```

Opcja `--matrix single|multi|wrap` wybiera całą konkretną macierz;
`--native` przyjmuje jawny program sondy, m.in. dla kontroli negatywnych.
Bez niej narzędzie buduje świeżą natywną sondę i przypina jej źródła.
Zawsze zapisuje wygenerowane moduły/SAP, oba ślady, stderr i kody wyjścia;
każda różnica daje kod 1. Katalog wyników musi być nowy.

Opcjonalna gałąź bramki RMT używa `RMT_ASAP_SOURCE_DIR` i już zbudowanej
sondy rejestrów. Samodzielny pełny pomiar oraz ta nowa ścieżka przechodzą.
Sprawdzono składnię skryptu; pozostałych niezmienionych testów całej bramki
RMT nie powtarzano. Natywne C ma ASan/UBSan, LSan wyłączony. Wyłącznie
zewnętrzny ASAP ma znany wyjątek `shift-base` dla konstruktora sinc.

Dowody lokalne: `build/rmt-v1-wide-instrument-audit/`, `final/`, `negative/`,
`integration/`, `metadata-diagnostic.json` i `verified.json`. Pierwotne
surowe odmowy oraz wcześniejsze pomiary zachowano osobno. Generator
końcowy odtwarza bajtowo wszystkie 1792 wcześniej sprawdzone moduły.

Wynik dotyczy logicznych rejestrów jednego profilu przy granicach ramek.
Nie dowodzi chwil zapisów wewnątrz ramki, niezależnej zgodności PCM,
NTSC, innych instrument speed, zmodyfikowanych playerów, podutworów,
naturalnych końców ani payloadów PLR/TUN v2. Pełny cel pozostaje otwarty.

## Modulacja NASM x86-64 (2026-12-26)

Powtórzenie z natywną sondą zawierającą `atari8_rmt_modulate` w NASM
potwierdziło zgodność z oryginalnym odtwarzaczem ASAP we wszystkich
1792 przypadkach (655 360 wierszy). C w sondzie Sauti zbudowano z ASan
i UBSan. Kod NASM nie jest instrumentowany. Osobny test porównuje
każdy krok z przenośnym C i chroni stronę za końcem danych instrumentu.

Aby odtworzyć wynik na Linuksie x86-64, zbuduj sondę i podaj katalog
źródeł ASAP oraz nowy katalog raportu.

```sh
make test-rmt-row build/sauti_rmt_row.o
src=src/decoders/retro/atari8
cc -std=c99 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
  -no-pie -DSAUTI_RMT_ROW_EXTERNAL tests/dump_atari8_rmt_registers.c \
  "$src/atari8_rmt.c" "$src/atari8_rmt_voice.c" "$src/atari8_rmt_cycle.c" \
  "$src/atari8_rmt_player.c" "$src/atari8_rmt_stream.c" "$src/atari8_core.c" \
  "$src/atari8_pokey.c" "$src/atari8_pcm.c" build/sauti_rmt_row.o -lm \
  -o build/rmt-registers-nasm
ASAN_OPTIONS=detect_leaks=0 python3 tests/probe_atari8_rmt_instrument_matrix.py \
  "$RMT_ASAP_SOURCE_DIR" build/rmt-instruments-nasm --native build/rmt-registers-nasm
```

## Wszystkie wartości bajtu sterującego v1 (2026-12-29)

```sh
ASAN_OPTIONS=detect_leaks=0 python3 tests/probe_atari8_rmt_instrument_matrix.py \
  "$ASAP_DIR" build/rmt-accept-controls --matrix controls
```

Ten oddzielny przebieg obejmuje iloczyn 256 bajtów sterujących,
czterech trybów tabeli i dwóch układów kanałów. Domyślne `--matrix all`
zachowuje poprzednie trzy zestawy dla zgodności z sondą SDK.
Generator `control_fixtures` gra jeden instrument na wszystkich głosach.
Używa dwuelementowej tabeli +1, −1 oraz stałego bajtu sterującego w 16
krokach obwiedni. Zmienia parametr, uwzględniając m.in. 0, granicę nut
60/61, $7F, $80, $81 i $FC–$FF. Wzorzec stanowi wykonanie standardowego
playera v1 przez przypięty ASAP, jak w pierwszej macierzy.

Dekodowanie pola wykonuje `atari8_rmt_envelope_next` w `atari8_rmt.c`.
Bity 4–6 wybierają polecenie w `atari8_rmt_voice_tick` w
`atari8_rmt_voice.c`. Każdy wiersz tabeli obejmuje osiem zniekształceń,
obie wartości bitu filtru i portamento, cztery tryby tabeli i mono/stereo.

| Polecenie | Semantyka standardowego v1 | Przypadki zgodne z ASAP | Wiersze rejestrów |
|---|---|---:|---:|
| 0 | Dodanie parametru do nuty w bieżącym kroku | 256/256 | 16 384 |
| 1 | Bezpośrednie ustawienie dzielnika częstotliwości | 256/256 | 16 384 |
| 2 | Dodanie parametru do dzielnika w bieżącym kroku | 256/256 | 16 384 |
| 3 | Trwała zmiana nuty o parametr | 256/256 | 16 384 |
| 4 | Kumulowane przesunięcie częstotliwości | 256/256 | 16 384 |
| 5 | Cel, szybkość i krok portamento | 256/256 | 16 384 |
| 6 | Kumulowane przesunięcie filtru | 256/256 | 16 384 |
| 7 | Zastąpienie nuty lub DAC dla $80 | 256/256 | 16 384 |

Bity 6–7 pola `table_control` sterują kumulacją i wyborem przesunięcia
nuty lub częstotliwości w `atari8_rmt_modulate` i `atari8_rmt_voice_tick`.
O wyniku decydują wartości rejestrów po uwzględnieniu konfliktów głosów
w `atari8_rmt_player.c`. Ustawienie bitu filtru nie gwarantuje aktywnego
filtru na każdym kanale. Podobnie sam bit portamento nie ustawia celu.

Na każdy moduł przypadają 64 wiersze po 9 rejestrów na kość. Wynik to
131 072 zgodne wiersze i 1 769 472 porównane wartości. Ponowienie
wcześniejszych trzech macierzy dało 655 360 zgodnych wierszy. Sprawdzono
SHA-256 wszystkich 1792 obrazów po rozszerzeniu generatora. Oba pomiary
wykorzystały C z ASan i UBSan, bez LSan. Zakres obejmuje PAL i engine 1.
Nie obejmuje wszystkich 256 wartości parametru, zmodyfikowanych playerów,
SKCTL, próbek PCM ani czasów zapisu w obrębie PLAY.
