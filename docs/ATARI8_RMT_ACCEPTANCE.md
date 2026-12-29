# RMT w Sauti i MaktabaSauti — przegląd kryteriów 29.12.2026

Punktem odniesienia jest [bramka ukończenia](RMT_COMPLETENESS_PLAN.md#bramka-ukończenia).
Wyniki poniżej rozdzielają standardowy player, zmodyfikowane sterowniki
i testy zgodności API. Liczb z nakładających się zbiorów nie należy dodawać.
Ścieżki źródłowe w tabelach są względne wobec
[`src/decoders/retro/atari8`](../src/decoders/retro/atari8).

## Decyzja po przeglądzie

Po spełnieniu kryteriów 1–4 i przeglądzie ograniczeń usunięto flagę
`EXPERIMENTAL` z deskryptora RMT. Test domyślnego rejestru sprawdza
możliwość dekodowania, brak tej flagi oraz opis kodeka. Dla zgodności
z aplikacjami zachowano identyfikatory `atari-rmt-experimental` i
`rmt-experimental`. Decyzja dotyczy zakresu poniżej. Bloki PLR i TUN
pozostają nieobsługiwane podczas odtwarzania.

## Format i wybór utworu

| Zakres | Implementacja | Źródło semantyki i sprawdzenie | Wynik i granica |
|---|---|---|---|
| v0 RMT4 i RMT8 | `atari8_rmt.c`, inicjalizacja i dwie generacje rejestrów w `atari8_rmt_player.c` | [Historyczny player i eksporty](ATARI8_RMT_HISTORICAL_V0.md#wszystkie-linie-startowe-v0), `probe_rmt_v0_pcm.py --all-lines` | 10 modułów, 29 linii, 657 360 zgodnych zapisów do granicy cyklu Sauti. Brak autorskiego TIME dla części materiału. |
| v1 RMT4 i RMT8 | `atari8_rmt_parse`, `atari8_rmt_subsongs_recover`, `atari8_rmt_player_register_tick` | [Opis RMT](https://github.com/raster-atari-org/RASTER-Music-Tracker/blob/1.36/doc/rmt_format.md), [pełne porównania PLAY](ATARI8_RMT_PLAY_ACCEPTANCE.md) z ASAP | 1562 moduły, 1979 wejść, 13 599 355 zgodnych PLAY. Cztery odmowy konwersji, dwie kolizje INIT i jedna różnica map rozliczone z oryginalnymi SAP. |
| Pętle, ciche wejścia i END | `atari8_rmt.c`, `atari8_rmt_cycle.c`, `atari8_rmt_stream.c` | [Oryginalny player i przypadek END](ATARI8_RMT_EARLY_END_DISCOVERY.md), `test_atari8_rmt_cycle.c`, `test_maktabasauti_rmt_host.c` | Po END nie uwzględniamy nieosiągalnych nut. Raport czasu, cykl sterowania i jawny limit są osobnymi mechanizmami. |
| Segmenty i kolejność | `maktabasauti_rmt.c`, `sauti_decoder_rmt.c` | [Mapy i skoki](ATARI8_RMT_PLAY_ACCEPTANCE.md), `probe_rmt_profile_seek.py` | 1977 wejść domyślnych, 16 dodatkowych prób z mapą. Dimos Quest Ingame wymaga mapy dla dwóch dalszych segmentów, Crownland dla kolejności SAP. |
| v2 bez rozszerzeń, RMX1, RUNAD, SONGS, DEFSONG, TIME, STEREO, NTSC, FASTPLAY | `atari8_rmt_v2_inspect`, `atari8_rmt_parse`, `atari8_rmt_subsongs_recover` | [Projekt formatu i próby v2](ATARI8_RMT_V2_SONG_MAP.md), `run_atari8_rmt_v2_tests.sh`, `run_rmt_v2_pcm.sh` | Własne pliki, odpowiednik v1 w ASAP. Przy sprzecznej liczbie wejść trzeba podać mapę. Kod wyświetlający pozostaje niewykonywany. |

## Efekty i zegary

| Zakres | Implementacja | Źródło semantyki i sprawdzenie | Wynik i granica |
|---|---|---|---|
| Nuty, głośność, pauzy, tempo, skoki i zakończenia ścieżek | `atari8_rmt.c`, `sauti_rmt_row.asm` | Opis RMT, `test_rmt_row_asm.c`, `test_atari8_rmt_patterns.py`, [ASAP PLAY](ATARI8_RMT_PLAY_ACCEPTANCE.md) | C i NASM dały te same rejestry do TIME. Zgodność z programem dotyczy danych osiąganych przy odtwarzaniu. |
| Polecenia 0–7, osiem zniekształceń, filtr, portamento, tryb nuty i częstotliwości, kumulacja | `atari8_rmt_envelope_next`, `atari8_rmt_voice_tick`, `atari8_rmt_modulate` | [Semantyka każdego polecenia i porównania ASAP](ATARI8_RMT_INSTRUMENT_MATRIX.md#wszystkie-wartości-bajtu-sterującego-v1-2026-12-29) | 2048 kombinacji, 131 072 zgodne wiersze. 16 parametrów na bajt sterujący. |
| Tablice i obwiednie, zawijanie, slide, minimum, opóźnienie, vibrato i przesunięcie częstotliwości | `atari8_rmt_voice.c`, `atari8_rmt.c`, `sauti_rmt_row.asm` | [Macierz pojedyncza, wielogłosowa i zawijanie](ATARI8_RMT_INSTRUMENT_MATRIX.md), `probe_atari8_rmt_instrument_matrix.py` | 1792 moduły, 655 360 zgodnych wierszy. Ustawienie delay 0 wyłącza modulację. |
| Bas, pary 16-bitowe, priorytet filtru, AUDCTL i strojenie | `tune8`, `tune16`, `tick`, ustawienia mapy | [Zmodyfikowane sterowniki](ATARI8_RMT_SKCTL_PCM.md#zmierzone-sterowniki-stereo-i-zapisy-skctl-2026-12-26), `probe_rmt_measured_pcm.py` | Dziewięć par z jawnymi tabelami, 2 957 978 zgodnych zapisów. Korekty dzielników dotyczą standardowego playera. Sam moduł nie identyfikuje niestandardowego strojenia. |
| PAL i NTSC, zapisy jednoczesne, rozłożone, warianty 40, 41 oraz SKCTL | `write_schedule`, `atari8_rmt_player_set_write_timing`, `atari8_rmt_player_set_fastplay` | [Czasy CPU](ATARI8_RMT_WRITE_DEADLINES.md), [oryginalne programy](ATARI8_RMT_SKCTL_PCM.md#oryginalne-programy-sap), `test_atari8_rmt_write_cycles.py` | Dokładne zegary dla podzielnych prędkości PAL 1–4, 6, 8 i NTSC 1–2. Przy ułamkowym okresie silnik rozkłada resztę między wywołania. Stały FASTPLAY nie potwierdza takiego rozkładu. |

## POKEY, PCM i API

| Próba | Wzorzec i implementacja | Wynik |
|---|---|---|
| Rzeczywiste ślady stereo | `probe_rmt_measured_pcm.py`, oryginalny SAP w ASAP, `atari8_pokey.c` i zewnętrzny C012294 | [9 sterowników](ATARI8_RMT_SKCTL_PCM.md#cyfrowe-wyjścia-stereo-przed-dac-2026-12-29), 4 231 174 986 taktów obu kości, 0 różnic cyfrowych. Osiem całych TIME, 300 s bez TIME. |
| Granice SKCTL | `probe_rmt_skctl_stores.py`, ten sam pomiar przed DAC | 192 przypadki, 81 720 576 taktów obu kości bez różnic. Zmiana zapisów o takt wykryta. |
| Sterowanie bajtem obwiedni | `probe_rmt_controls_pcm.py`, rejestry ASAP przy jednoczesnych zapisach PAL, C012294, `atari8_pcm.c` | [2048 przypadków](ATARI8_RMT_INSTRUMENT_SDK.md), 6 989 822 976 zgodnych taktów, 126 124 032 ramki 48 kHz, maksymalny błąd 2 S16. |
| Profile sterowników v1 | `probe_rmt_sap_pcm_sdk.py`, ślady CPU z oryginalnych programów | [16 wejść siedmiu SAP](ATARI8_RMT_SKCTL_PCM.md#pcm-z-zapisów-oryginalnego-sap), 43 859 040 ramek, maksymalny błąd 2 S16. |
| Wersje i częstotliwości | `test_rmt_reference_versions.py --sdk`, C012294 i publiczny odczyt względem kroków pojedynczego zegara | 740 konfiguracji v0/v1/v2, PAL/NTSC, 8/44,1/48/96/192 kHz, 7 549 268 ramek. |
| Wybór, odczyt, reset, EOF, nieudany seek | `probe_atari8_rmt_instrument_sdk.py --controls`, `maktabasauti_rmt.c` | 2112 prób z ASan, UBSan i LSan. Identyczne 41 472 000 bajtów S16 w C i NASM przy 8 kHz. |
| Przewijanie profili i punkty kontrolne | `probe_rmt_profile_seek.py`, `sauti_decoder_rmt.c`, `atari8_rmt_stream.c` | [22 308 skoków](ATARI8_RMT_PLAY_ACCEPTANCE.md), dodatkowo 1726 trafień po 10 s i 251 krótszych lub równych okien na liście domyślnej. Pełne PCM każdego utworu nie było tu porównywane. |
| Domyślna rejestracja | `test_maktabasauti_rmt_host.c` z `MKS_TEST_RMT_DEFAULT`, `maktabasauti_default_registry()` | Test z ASan, UBSan i LSan przeszedł. Osobne próby jawnej rejestracji pozwalają sprawdzić sam kodek. |

Przy [porównaniu PCM z C012294](ATARI8_RMT_SKCTL_PCM.md#wzorzec-pcm-i-granica-błędu)
pozycja zero wynika z wybranego resetu i INIT. Nie przesuwamy sygnałów
po pomiarze. Próg 7 jednostek S16 na próbkę wynika z pomiaru DAC,
wzmocnienia błędu przez filtry i zaokrągleń. Podajemy maksimum i RMS
na kanał. Ponowne odczyty Sauti wymagają dokładnej zgodności.
Testy nie ustalają fazy fizycznego Atari przy uruchomieniu ani uniwersalnej
charakterystyki analogowej. Dla modułu bez danych o sterowniku porównanie
z ASAP dotyczy wskazanego playera referencyjnego.

## Granice odtwarzania i odmowy

- `atari8_rmt_parse` obsługuje wersje 0, 1 i opisany podzbiór 2.
  W RMX1 akceptuje komplet opisowych pól typu B zgodny z przykładem
  w projekcie formatu. Nie wykonuje obcego kodu. Pozostałe typy,
  niepełne adresy, MUSIC i COVOX wymagają osobnego modelu odtwarzania.
  PLR i TUN pozostają dostępne do inspekcji. Opis 1.36 nie określa
  reprezentacji relokacji PLR ani tablic TUN. Pominięcie tych segmentów
  podczas odtwarzania mogłoby zmienić dźwięk.
- Ścisły skaner odmawia zgadywania wielu wejść z samego SONGS.
  Odzyskiwanie strukturalne jest dostępne w SDK. Jeśli liczba wejść
  się nie zgadza, można dostarczyć `rmt.subsong.lines` lub wskazać
  linię jawnie. RMX1 nie zapisuje kolejności linii. Nie ma niezależnego
  wzorca dla wszystkich możliwych układów sekwencji v2.
- Player i analiza cyklu wymagają prędkości silnika 1–8.
  Raport długości wzorowany na ASAP jest ograniczony do 1–4.
  Aktywna modulacja obsługuje vibrato 0–3. Bez opóźnienia efekt
  jest wyłączony. Osiem poleceń wyczerpuje trzy bity kodu.
- `staggered-41` dotyczy v1 mono, `staggered-sk` v1 stereo,
  a `staggered-40` v1. Wbudowany harmonogram v0 ma własne przesunięcia.
  Przy FASTPLAY krótszym lub równym ostatniemu zapisowi profilu
  dekoder odmawia nadpisania oczekującej grupy rejestrów.
- Limity zasobów i nieobsługiwane kodowanie tekstu mają odrębne przyczyny.
  Błąd konwersji tagu nie oznacza odmowy odtwarzania muzyki.
  Kontrole ograniczeń pamięci obejmują 16 plików do 8 MiB
  w `test_atari8_rmt_v2_resources.c`.

## Dodatkowe kontrole z ASAP po zmianie RMX1

Wykorzystano świeży zrzut rejestrów z przenośnego C i lokalne
`asapscan` oraz `asapconv`. Polecenia odpowiadają grupom w
[`run_atari8_rmt_tests.sh`](../tests/run_atari8_rmt_tests.sh)
od pętli `probe_atari8_rmt_bass16.py` do `probe_atari8_rmt_track_wrap.py`
oraz od `probe_atari8_rmt_extended_pause.py` do drugiej próby
`probe_atari8_rmt_stereo_multispeed.py`. Poniższe wyniki dotyczą migawek
rejestrów na granicach klatek.

| Przypadek | Wynik |
|---|---|
| Bas 16-bitowy, każde polecenie 0–7 z parametrem 17 | 61/61 nut na polecenie po 32 klatki, 15 616 zgodnych wierszy wszystkich rejestrów |
| Długie sekwencje, linie 0 i 255 | 10 śladów, 11 000 zgodnych wierszy |
| Skoki w kanałach i skoki niewyrównane | 1130 i 1500 zgodnych wierszy |
| Zawijanie indeksu ścieżki z przekroczeniem bajtu i bez niego | 798 zgodnych wierszy mono i stereo |
| Puste kanały i powrót do aktywności | 76 przypadków, 20 520 zgodnych wierszy |
| Zmiana prędkości mono i stereo, także z ponownym wyzwoleniem | 288 przypadków, 19 200 zgodnych wierszy |
| Prędkości 5–8 | 20 przypadków, 2000 zgodnych wierszy. Dla v2 użyto jawnego FASTPLAY, dla v1 sprawdzono tu PAL 6 i 8. |

Kontrole te nie ustalają zachowania nieudokumentowanych programów
zewnętrznych. Dla takich sterowników źródłem dodatkowych danych pozostaje
[jawna mapa strojenia](rmt-maps/README.md).

## Regresja i pełne okna SDK

Na rewizji `0f55c16e` sprawdzono zmianę parsera RMX1 oraz kontrolne
obrazy bez pól typu B. [Wyniki v2](ATARI8_RMT_V2_SONG_MAP.md#pola-typu-b-w-rmx1-2026-12-29)
obejmują 144 konfiguracje SDK i powtórzenie 240 okien porównań z C012294
z tagami i bez nich. Ponowienie `probe_rmt_v0_pcm.py --all-lines`
dało dokładnie te same 29 rekordów wyników co wcześniejsza wersja C.

`ASAN_OPTIONS=detect_leaks=1 sh tests/run_atari8_rmt_tests.sh` zakończył
się kodem 0. Użyto odizolowanego drzewa z poprzedniego commitu i zmian
RMT włączonych do `0f55c16e`. Porównanie plików kodu i testów z commitem
potwierdziło ich identyczność. Samodzielna regresja nie włącza wszystkich
opcjonalnych prób z programami zewnętrznymi. Osobne uruchomienia z ASAP
potwierdziły 26 112 wierszy w 238 przypadkach wczesnego END, 3840 wierszy
w 24 przypadkach pustego wskaźnika ścieżki oraz 9472 wiersze dla 80 par
kanałów. Kontrole te wykonano z ASan i UBSan bez LSan.

### Powtórzenie testów czasu

W katalogu Sauti ustaw `RMT_DIR`, `ASMA_DIR`, `FULL` i `ORIGINAL`
jak w [próbie PLAY](ATARI8_RMT_PLAY_ACCEPTANCE.md). Wskaż programy
`recovery-host` i `module-range` z regresji lub zoptymalizowane kompilacje
z tych samych źródeł. Przebieg całego korpusu używał C z `-O3` bez
sanitizerów. Raport wynikowy musi mieć nową nazwę.

```bash
python3 tests/probe_rmt_play_sdk.py "$RMT_DIR" "$FULL" "$ORIGINAL" \
  "$HOST" build/rmt-play-sdk.json --jobs 18
python3 tests/probe_rmt_sap_sdk.py "$RMT_DIR" "$ASMA_DIR" "$RANGE_HOST"
```

Pierwszy test porównuje domyślne odkrywanie, jawne auto i bezpośrednią
linię startową. Wymaga liczby ramek TIME × 8 dla czasu w ms i 8 kHz.
Sprawdza także reset, seek, odrzucenie skoku za koniec i EOF. Drugi
porównuje wybór po adresach z odtwarzaniem wydzielonego segmentu
właściwego dla oryginalnego programu. Oba testy oceniają zgodność ścieżek
odczytu Sauti przy zadanym czasie.

Opcja `--historical` przyjmuje wyłącznie raport o znanej sumie SHA-256
z 17 grudnia. W osobnej próbie zgodne były nazwy, skróty modułów, linie,
czasy, liczby kanałów, ramek i pełne komunikaty sukcesu dla 1532 modułów
i 1936 wejść. Pozostałe 23 moduły i 27 wejść wymagały nowego odczytu
24 721 536 ramek. Raport oddziela pomiary historyczne od bieżących.
Siedem oryginalnych sterowników jest zawsze sprawdzanych osobno.

### Pełne powtórzenie bez wyników archiwalnych

Na bieżącym kodzie uruchomiono również oba polecenia bez opcji
`--historical`. Sprawdzono skróty wszystkich wejść i programów,
liczby ramek oraz dopasowanie do zestawienia PLAY. Warianty C
zoptymalizowano z `-O3`. Osobne testy pod sanitizerami opisano wyżej.

| Źródło czasów | Moduły | Wejścia | Ramki na ścieżkę SDK przy 8 kHz |
|---|---:|---:|---:|
| Konwersja i INIT ASAP | 1555 | 1963 | 1 586 625 344 |
| Oryginalny program SAP | 7 | 16 | 7 309 840 |
| Razem | 1562 | 1979 | 1 593 935 184 |

Wszystkie porównywane odczyty były identyczne. Czas przyjęto ze wzorca.
Cały ten zbiór sprawdza działanie API, a pomiary względem niezależnego
modelu cyfrowego i PCM dotyczą odrębnych macierzy powyżej.
