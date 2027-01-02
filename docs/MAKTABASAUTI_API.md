# MaktabaSauti: projekt publicznego API (2026-11-19)

Nazwa: **MaktabaSauti** (swahili: „biblioteka dźwięku"). Status: **wersja rozwojowa 0.1.0-dev; ABI niestabilne i niezamrożone** (`MAKTABASAUTI_ABI_VERSION 0`; po zamrożeniu stanie się 1 i będzie numerem SONAME). Wersja 1.0 i stabilne ABI nie są ogłaszane, dopóki rdzeń nie zostanie przetestowany z rzeczywistymi kodekami (decyzja właściciela projektu). Nagłówki: `include/maktabasauti/maktabasauti.h` (API aplikacji) i `maktabasauti_codec.h` (interfejs modułu kodeka). Plan całej biblioteki, licencje i pochodzenie danych: `BIBLIOTEKA_PLAN.md`, `POCHODZENIE_DANYCH.md`.

## 1. Nazwy i układ bibliotek

| element | nazwa |
|---|---|
| rodzina | MaktabaSauti |
| wspólne API | `maktabasauti.h` (+ `maktabasauti_codec.h` dla autorów modułów) |
| moduł AAC (AAC, HE-AAC v1/v2, dalsze profile) | `maktabasauti_aac` → `libmaktabasauti_aac.so.1` / `maktabasauti_aac.dll` |
| moduł Atari DVS (DVSM) | `maktabasauti_dvs` → `libmaktabasauti_dvs.so.1` |
| moduł PCM (WAV, AIFF) | `maktabasauti_pcm` → `libmaktabasauti_pcm.so.1` |
| moduł VOC | `maktabasauti_voc` → `libmaktabasauti_voc.so.1` |
| moduł FLAC | `maktabasauti_flac` → `libmaktabasauti_flac.so.1` |
| opcjonalna wspólna biblioteka | `libmaktabasauti.so.1`: rdzeń (rejestr, wejścia, konwersje PCM, API) z wbudowanymi modułami |
| funkcje, typy, makra | `maktabasauti_*`, `maktabasauti_*_t`, `MAKTABASAUTI_*` |
| pakiety | `maktabasauti.pc`, `maktabasauti_aac.pc`, … oraz `maktabasauti-config.cmake` |

Numer w nazwie `.so.1` to **wersja ABI** (SONAME), nie wersja wydania. Moduł można zbudować **osobno** (wtedy nie linkuje się z rdzeniem, patrz §6), **statycznie** do wspólnej biblioteki albo napisać jako zewnętrzny.

## 2. Zasady ABI

1. Każda struktura publiczna zaczyna się od `uint32_t struct_size` (ustawia wywołujący: `sizeof` ze swojego nagłówka). Biblioteka czyta ze struktury wejściowej tylko `struct_size` bajtów, do wyjściowej zapisuje tylko tyle, ile się zmieści. Nowe pola tylko na końcu → stare programy działają z nowszą biblioteką.
2. Wartości wyliczeń są stałe (zmiana lub ponowne użycie = niezgodna zmiana ABI). `tests/test_maktabasauti_headers.c` przypina je statycznie razem z układem struktur wyjściowych.
3. Tylko typy o stałej szerokości; struktury wyjściowe mają rozmiar niezależny od wskaźników (tablice znaków o stałej długości zamiast `char *`).
4. Wersje: `maktabasauti_abi_version()` kontra `MAKTABASAUTI_ABI_VERSION` z nagłówka; `maktabasauti_decoder_open` odrzuca niezgodność kodem `E_ABI_MISMATCH`. `maktabasauti_version()` / `_version_string()` to wersja wydania.
5. C99, zgodne z C++ (test kompilacji `-std=c99 -pedantic` i `-std=c++17`). Poza `<stddef.h>` i `<stdint.h>` **zero zależności** od systemu operacyjnego, SDL, PipeWire, FFmpeg. Eksport symboli: `MAKTABASAUTI_API` (`dllexport`/`dllimport`/`visibility`), konwencja `MAKTABASAUTI_CALL` (`__cdecl` na Windows).

## 3. Model błędów

Jedna liczba całkowita: dodatnie = sukces z informacją (`MAKTABASAUTI_EOF`), `0` = OK, ujemne = błąd. Każdy kod ma stałą wartość i jednoznaczne znaczenie (`INVALID_ARGUMENT`, `NO_MEMORY`, `IO`, `UNSUPPORTED_FORMAT` (nikt nie rozpoznał danych) i `UNSUPPORTED_FEATURE` (rozpoznane, wariant nieobsługiwany) są rozdzielone celowo; `CORRUPT_DATA` i `TRUNCATED`; `NOT_SEEKABLE`, `OUT_OF_RANGE`, `BAD_STATE`, `ABI_MISMATCH`, `BUFFER_TOO_SMALL`, `WOULD_BLOCK`, `CANCELLED`, `NOT_IMPLEMENTED`, `INTERNAL`, `FORMAT_CHANGED`). `maktabasauti_result_name()` i `_message()` dają tekst. Szczegół błędu konkretnego uchwytu: `maktabasauti_decoder_last_error()`. **Błąd jest „lepki”**: po błędzie `read` zwraca ten sam błąd, dopóki nie nastąpi `seek`, `reset` lub `flush`; ramki wydane poprawnie przed błędem są zwracane w `*frames_read`.

## 4. Pamięć i własność

**Alokator (kontrakt, decyzja właściciela projektu).** Wszystkie alokacje przechodzą przez alokator (`NULL` = libc), także w modułach (przez `host->alloc/realloc/free`).
- `alloc(size)`: `size > 0` (biblioteka nigdy nie prosi o 0 bajtów), wynik wyrównany co najmniej do 16 bajtów albo `NULL`.
- `free(ptr)`: `ptr` pochodzi z `alloc`/`realloc` tego alokatora; biblioteka **nigdy nie woła `free(NULL)`**; `free` **nie dostaje rozmiaru**.
- `realloc` jest **opcjonalny**. Gdy go nie ma, biblioteka **nie kopiuje starego bloku „na ślepo”**: każdy blok ma ukryty 16-bajtowy nagłówek z zamówionym rozmiarem, więc zastępcze `realloc` (alloc nowego, kopia dokładnie `min(stary, nowy)`, free starego) zna rozmiar, a alokator użytkownika nie musi znać żadnych rozmiarów. Cena: 16 B narzutu na blok i wymóg wyrównania 16 B. Host dostarcza modułom `realloc` zawsze.
- Alokator jest kopiowany przy tworzeniu uchwytu (wskaźnik `user` musi żyć do jego zamknięcia); musi być bezpieczny wątkowo, jeśli używają go uchwyty w różnych wątkach. Pola poza `struct_size` krótszej struktury wywołującego są traktowane jako `NULL` (wymagane `alloc` i `free`).
- Test: `tests/test_maktabasauti_core.c` używa alokatora **bez `realloc`**, który zatruwa świeże bloki, zlicza `alloc`/`free` i wykrywa `free(NULL)`; po każdym cyklu liczba żywych bloków musi wrócić do zera (rejestr, wejście z pamięci, pełny cykl dekodera, nieudane otwarcie, wczytanie całego wejścia przez most).

**Własność wejścia (decyzja właściciela projektu, bez wyjątków).** Wejście przekazane do `maktabasauti_decoder_open()` przechodzi na własność biblioteki **wyłącznie po udanym otwarciu** (`MAKTABASAUTI_OK`): wtedy `maktabasauti_decoder_close()` wywoła `io.close` dokładnie raz. **Przy każdym błędzie** (`E_INVALID_ARGUMENT`, `E_ABI_MISMATCH`, `E_NO_MEMORY`, `E_UNSUPPORTED_FORMAT`, `E_NOT_SEEKABLE`, `E_IO`, …) wejście **zostaje własnością wywołującego**: biblioteka nie woła `close` ani nie zachowuje wskaźnika, zwalnia tylko to, co sama zajęła, a `*out == NULL`. Pozycja wejścia po błędzie jest nieokreślona (biblioteka mogła czytać). Każda ścieżka błędu w `mks_decoder.c` idzie przez `release_partial()`, która nie zna `io.close`; test sprawdza to dla każdego rodzaju błędu (licznik wywołań `close` musi pozostać 0).

- Biblioteka nie oddaje wskaźników do wewnętrznych buforów poza łańcuchami opisanymi w nagłówku. PCM zawsze trafia do bufora wywołującego.
- `maktabasauti_decoder_close(NULL)` i `maktabasauti_registry_destroy(NULL)` są bezpieczne.

## 5. Wejście strumieniowe i cykl życia dekodera

**Wejście** (`maktabasauti_io_t`): `read` (jak `read(2)`, w tym `E_WOULD_BLOCK` dla źródeł na żywo), `seek` (opcjonalny; `NULL` = nieprzewijalne), `size` (opcjonalny), `close`. Cały plik nigdy nie musi być w pamięci. Wygodne wejścia: `maktabasauti_io_from_memory`, `maktabasauti_io_from_file` (ścieżka UTF-8, Windows → UTF-16). Wejście nieprzewijalne dopuszcza tylko kodeki oznaczone `STREAMING`; kodek `NEEDS_SEEKABLE_INPUT` (np. MP4 z `moov` na końcu) daje `E_NOT_SEEKABLE`, gdy jego sonda rozpoznała prefiks. Nierozpoznane dane zostają `E_UNSUPPORTED_FORMAT`.

**Cykl życia:**

```
open ──► READY ──read──► READY ──► (koniec) EOF ──read──► EOF
            │  ▲  seek / reset / flush: z każdego stanu wraca do READY (czyści błąd)
            ▼  │
          ERROR (lepki do seek/reset/flush)
close: z każdego stanu (zamyka też wejście)
```

- `open`: wykrycie kodeka po prefiksie (do 4096 B, bez czytania całości), niezależny stan, `get_info`.
- `read(dst, ramki, format, &odczytano)`: konwersja formatu po stronie biblioteki (`U8/S16/S24/S32/F32/F64`, dither opcjonalny).
- `seek(ramka, EXACT|APPROX, &faktyczna)`, `tell`; pozycje w **ramkach PCM po przycięciu gapless** (ramka 0 = pierwsza ramka, którą zwróci `read`; decyzja właściciela projektu). Dokładne zachowanie:
  - **EXACT:** po `OK` następny `read` zaczyna dokładnie od `frame`, `*actual == frame`.
  - **APPROX:** po `OK` następny `read` zaczyna od `*actual <= frame` (nigdy dalej niż zadano; różnica co najwyżej granulacja punktów dostępu kodeka; kodek bez punktów dostępu może zwrócić `*actual == frame`); `tell()` zwraca `*actual`.
  - **Poza końcem, długość znana:** `frame == total_frames` jest dozwolone (`OK`, następny `read` daje EOF); `frame > total_frames` daje `E_OUT_OF_RANGE` i **nie zmienia stanu** (pozycji, błędu, EOF).
  - **Poza końcem, długość nieznana:** `OK` na ostatniej istniejącej pozycji (`*actual` = koniec), następny `read` daje EOF.
  - `E_INVALID_ARGUMENT` (złe flagi) i `E_NOT_SEEKABLE` nie zmieniają stanu; inny błąd w trakcie seek (np. `E_IO`, `E_CORRUPT_DATA`) zostawia dekoder w stanie błędu do następnego udanego `seek`/`reset`; udany seek czyści błąd i EOF.
- `reset`: powrót na początek z pełnym wyczyszczeniem stanu. `flush`: porzucenie historii dekodera **bez przewijania wejścia** (wznowienie po nieciągłości w strumieniu na żywo).
- `FORMAT_CHANGED`: parametry strumienia zmieniły się w środku (np. łańcuchowy Ogg); `get_info` zwraca nowe.

## 6. Moduły kodeków i rejestr

Moduł udostępnia `maktabasauti_codec_t` (probe, open, read, seek, reset, flush, tagi, last_error, close) i **nie linkuje się z rdzeniem**: dane, pamięć, opcje i log dostaje przez tablicę usług `maktabasauti_host_t` przekazaną przy otwarciu. Rdzeń trzyma **rejestr** kodeków: domyślny (niezmienny, linkowany z wersją biblioteki, bezpieczny bez synchronizacji) albo własny (`maktabasauti_registry_create/add`). Wybór kodeka: najwyższa pewność z `probe`; `params.codec` wymusza nazwę. Moduł wymaga: zero modyfikowalnego stanu globalnego (poza tablicami tylko do odczytu inicjowanymi atomowo), pamięć tylko przez hosta, bez własnych wątków, dane tylko przez reader. Dynamiczne ładowanie (`dlopen`/`LoadLibrary`) **nie jest w rdzeniu**: to opcjonalna warstwa platformowa przez wspólny symbol `maktabasauti_module_entry`. Rezerwy w strukturze kodeka (`reserved_encoder`, `reserved`) pozwalają dodać koder bez zmiany ABI.

## 7. PCM: częstotliwość, kanały, rozmieszczenie, format

`maktabasauti_stream_info_t`: `sample_rate`, `channels`, `channel_mask` (bity jak `WAVEFORMATEXTENSIBLE`; kanały w buforze w kolejności rosnących bitów; `0` = rozmieszczenie nieokreślone), `native_format` i `bits_per_sample` (odczyt w formacie natywnym nie traci dokładności), `total_frames` (lub `MAKTABASAUTI_UNKNOWN_LENGTH`), `priming_frames`/`end_padding_frames` (gapless, już odcięte), `bitrate`, flagi (`SEEKABLE`, `LIVE`, `LOSSLESS`, `VBR`, `GAPLESS_TRIMMED`), nazwy kodeka, profilu i kontenera. Układ kanałów AAC (7.1 z PCE itd.) dostaje maskę zgodną z tym, co dekoder już oddaje (kolejność FFmpeg/WAVE, SBR-99).

## 8. Sprawdzenie spójności z kodekami obecnymi i przyszłymi

| kodek (w repozytorium lub planowany) | strumieniowo? | przewijanie | długość | uwagi dla API |
|---|---|---|---|---|
| WAV, AIFF, VOC, AVR | tak (sekwencyjnie) | proste (offset) | znana | `native_format` U8/S16/S24/S32/F32; AVR/VOC bloki: `FORMAT_CHANGED` gdy zmienia się częstotliwość |
| **DVS/DVSM i AVR** (PCM, Pack-2, Pack-4; ADPCM, PACK override planowane) | tak (moduł strumieniowy od 2026-11-20) | PCM/AVR z arytmetyki; delta (Pack-2/4) przez punkty kontrolne akumulatorów | znana przy znanym rozmiarze (AVR: z nagłówka) | pamięć niezależna od długości (bufor 4 KiB + do 1024 punktów kontrolnych); DTM zostaje adapterem z całym buforem (format modułowy) |
| **FLAC** | tak | seektable / bisekcja | znana (STREAMINFO) | 24 bity w `S32`/`F32` bez straty; tagi Vorbis comment |
| MP3 | tak (synchronizacja ramek) | tabela z VBR lub szacunek | szacowana, jeśli brak nagłówka VBR | `E_TRUNCATED`/`CORRUPT_DATA` przy urwanej ramce, gapless z LAME |
| Ogg Vorbis / Opus | tak | bisekcja stron (wymaga przewijalnego wejścia) | z ostatniej strony, inaczej nieznana | łańcuchowe pliki → `FORMAT_CHANGED` |
| WavPack | tak | tak | znana | — |
| **AAC** (ADTS/LATM/LOAS/ADIF/MP4/fMP4) | ADTS, LOAS, fMP4 z `moov` na początku, ADIF: tak; MP4/fMP4 z `moov` przed danymi (faststart, init-segment): tak, jednoprzebiegowo; MP4 z `moov` na końcu: `E_NOT_SEEKABLE` | punkty kontrolne co 256 ramek HE; dokładne z `elst`/`iTunSMPB` | znana z kontenera, inaczej nieznana | profile i warianty w `codec_profile`; gapless z kontenera |
| przyszłe AAC (USAC, SSR, BSAC; LD, ELD, LC 960, Main i LTP już są) | j.w. | j.w. | j.w. | zmiana długości ramki nie wpływa na API |
| YM, SNDH (syntezowane) | tak (generowane) | przez odtworzenie od początku | nieznana lub z metadanych | opcja `sample_rate` (§ w nagłówku); `loop`; `UNKNOWN_LENGTH` |
| MIDI (syntezator) | tak | przez odtworzenie | szacowana | opcje: `sample_rate`, `midi.soundfont` (moduł) |
| kodery (AAC itd.) | — | — | — | zarezerwowane `maktabasauti_encoder_*` i miejsca w strukturze kodeka |

**Luki wykryte przy tym przeglądzie i wprowadzone do API przed zamrożeniem:** (1) zmiana parametrów w środku strumienia → `E_FORMAT_CHANGED` i odświeżone `get_info`; (2) źródła syntezowane bez własnej częstotliwości → wspólna opcja `sample_rate`; (3) źródła bez znanej długości lub z pętlą → `UNKNOWN_LENGTH` i opcja `loop`; (4) wznowienie po nieciągłości bez przewijania wejścia → `flush`; (5) wejście bez danych chwilowo → `E_WOULD_BLOCK`.

## 9. Wątki i niezależność instancji

Brak stanu globalnego. Różne uchwyty (dekodery, rejestry, wejścia) są w pełni niezależne i mogą pracować równolegle bez synchronizacji; ten sam uchwyt wymaga zewnętrznej synchronizacji. Biblioteka nie tworzy wątków. Weryfikacja: `scripts/test_aac_threads.sh` (wielowątkowo, wynik bit w bit); po przejściu na nowe API ten sam test dla każdego modułu, **w CI pod ThreadSanitizerem bez możliwości pominięcia** (patrz §11).

## 10. Plan wdrożenia etapami (bez utraty funkcjonalności)

1. **Etap 0 (zrobiony):** projekt nagłówków, test układu ABI, usunięcie stanu współdzielonego z dekoderów AAC, wewnętrzne `sauti_legacy_decoder_*` jako warstwa starego API.
2. **Etap 1 (zrobiony w tej wersji rozwojowej; patrz § 12):** rdzeń `src/maktabasauti/` (wersje, kody błędów, alokator z ukrytym nagłówkiem, wejścia pamięć/plik, czytnik buforowany, rejestr, konwersje PCM z ditherem TPDF, `decoder_open/read/seek/tell/reset/flush/close`, tagi, zarezerwowany koder) i most do starych dekoderów jako opakowania `NEEDS_FULL_BUFFER`, z wynikiem PCM bit w bit jak w starym API.
3. **Etap 2:** prawdziwe moduły strumieniowe: AAC (ADTS/LOAS najpierw), FLAC, DVS; każdy z testem wielowątkowym; wejście strumieniowe bez ładowania pliku.
4. **Etap 3:** przejście odtwarzacza (SDL) na nowe API; stare API tylko wewnętrznie, potem usunięte.
5. **Etap 4:** budowanie: CMake, biblioteki dzielone i statyczne, `pkg-config`, SONAME, pakiety; ścieżki C dla asm (Windows/ARM/BSD).

## 11. CI i wielowątkowość pod ThreadSanitizerem (wymaganie)

Test `tests/test_aac_threads.c` ma dziś zapasowy wariant z ASan, bo na tej maszynie brakuje runtime TSan. **W CI TSan jest wymagany i brak jego runtime ma wywracać zadanie, nie pomijać go.** W tym celu: (a) fixtury strumieni w `tests/data/` (syntetyczny sygnał zakodowany raz, nie dane użytkownika), żeby test w CI **nie wymagał** fdkaac ani FFmpeg i nie mógł się „SKIP-nąć”; (b) zadanie CI `tsan` na Linuksie x86-64 z `libtsan` (instalowanym w zadaniu; brak = błąd), uruchamiające `test_aac_threads` pod `-fsanitize=thread`; (c) analogiczne zadania ASan/UBSan. Zadania dla Windows, ARM i BSD są dodawane razem z etapem 4 (do czasu ścieżek C zamiast asm nie zbudują się: oznaczone jako dozwolone niepowodzenie z komentarzem, nie ukryte).

## 12. Stan etapu 1 (2026-11-19)

**Zrobione i przetestowane:** rdzeń C99 (`-std=c99 -pedantic -Werror`; most do starych dekoderów w C11), 19 kodeków z repozytorium opakowanych w rejestrze domyślnym (AAC: 8 wejść ADTS/HE/MP4/LOAS/ADIF, DVS/AVR/DTM, FLAC, WAV/AIFF/VOC, Vorbis, MIDI, YM, MP3; bez opakowań opartych o FFmpeg i inne zewnętrzne biblioteki, zgodnie z niezależnością od FFmpeg). Testy (wszystkie pod ASan i UBSan):
- `test_maktabasauti_core`: wersje, kody błędów, alokator **bez `realloc`** (zatruwanie, zliczanie, brak `free(NULL)`, powrót do zera), wejścia pamięć/plik, konwersje PCM (nasycenie, NaN, S24 pakowane, dither deterministyczny, rozłączność buforów), własność wejścia przy każdym rodzaju błędu, **syntetyczny kodek strumieniowy** (odczyt kilku ramek z 200 KB czyta tylko ułamek wejścia), `seek` EXACT/APPROX/na koniec/poza koniec/długość nieznana, lepkie błędy i ich czyszczenie, `reset`, `flush`, `E_FORMAT_CHANGED`, `E_WOULD_BLOCK` (widoczny i niewidoczny), wejście nieprzewijalne, most do starych dekoderów (WAV: PCM bit w bit jak w starym API, konwersja do S16 zgodna ze wzorem), lista kodekow wg modułów;
- `test_maktabasauti_regression`: wszystkie fixtury AAC (LC, HE v1, HE v2, M4A, LOAS, ADIF, 5.1) nowym i starym API: **PCM identyczny bit w bit**, te same parametry, te same wyniki po 12 przewinięciach i po `reset`, dla wejścia z pamięci i z pliku;
- `test_maktabasauti_threads`: 8 wątków × 7 plików × 3 formaty, własny alokator na wątek (po każdym cyklu liczba żywych bloków = 0), wspólne rejestry tylko do odczytu; w CI pod **ThreadSanitizerem (wymagane)**;
- wariant **przenośny** rdzenia (bez mostu do starych dekoderów, bez NASM): CI na Linuksie x86-64 i ARM64, macOS, Windows (MinGW) i FreeBSD.

**Ograniczenia tej wersji (świadomie opisane):**
1. Opakowania starych dekoderów (od 2026-11-20 zostały tylko Vorbis, MIDI, YM, MP3 i DTM; AAC, AVR, DVSM, WAV, AIFF, VOC i FLAC mają moduły strumieniowe) **nie są strumieniowe**: wczytują całe wejście do pamięci (flaga `NEEDS_FULL_BUFFER`), a każde otwarcie przez rejestr domyślny wczytuje plik, bo stare probe'y dostają cały plik. Strumieniowe moduły (AAC najpierw) zastępują opakowania w etapie 2; API i testy z syntetycznym kodekiem strumieniowym pokazują, że rdzeń to wspiera.
2. Stare dekodery nie podają przyczyny niepowodzenia: błąd otwarcia mapuje się na `E_UNSUPPORTED_FEATURE`, a niepowodzenie `seek`/`reset` na `E_NOT_SEEKABLE` (od 2026-11-20; stan dekodera bez zmian, np. budżet pracy MIDI); `flush` nie jest dostępny (`E_NOT_IMPLEMENTED`); tagi niedostępne.
3. Maska kanałów dla opakowanych dekoderów jest podawana tylko dla 1, 2, 6 i 8 kanałów (mono, stereo, 5.1, 7.1); w pozostałych przypadkach 0 (nie zgadujemy rozmieszczenia).
4. Opakowane dekodery oddają `float` (`native_format = F32`); konwersja do `S16/S24/S32/U8/F64` po stronie biblioteki.
5. Wczytanie całości jest ograniczone do 1 GiB (`E_NO_MEMORY` powyżej).
6. Wejście z pliku na Windows (UTF-8 → UTF-16) i budowa na pozostałych platformach są weryfikowane dopiero w CI; lokalnie przetestowano Linux x86-64.
7. Dynamiczne ładowanie modułów (`maktabasauti_module_entry`) i pakowanie (CMake, `.so.1`, `pkg-config`) to etapy 3 i 4.

## 13. Odporność rozpoznawania i wejścia (audyt sond, 2026-11-20)

Pełny raport: `docs/AUDYT_SOND.md`; fuzzing oparty na pokryciu: `docs/FUZZING.md`. Zasady, które rdzeń i moduły muszą spełniać (sprawdzane testami `make test-maktabasauti-probe-audit`, `make test-maktabasauti-hostile-io`, wielowątkowym rozpoznawaniem w `scripts/test_maktabasauti_threads.sh`):

**Sonda (`probe`)** — czysta funkcja nagłówka: przyjmuje DOWOLNE dane o dowolnej długości, w tym 0 bajtów, i nigdy nie zakłada, że dane należą do jej kodeka. Nie czyta poza `[prefix, prefix + n)` (także przy skrajnych polach długości i offsetach: rachunki w `size_t`/`uint64_t` z sprawdzeniem przed każdym odczytem), nie zapisuje do wejścia, nie alokuje, nie ma stanu, nie używa niezainicjowanych zmiennych, zwraca 0 albo 1..100 (wynik spoza zakresu rdzeń obcina). Sonda wołana na całym pliku (`NEEDS_FULL_BUFFER`) ma kosztować O(1) względem rozmiaru wejścia (czyta tylko okno nagłówka). Kod bibliotek zewnętrznych użyty w sondzie podlega tym samym zasadom (wniosek z błędu minimp3, commit `b2bdd74`).

**Wejście (`maktabasauti_io_t`)** — rdzeń nie ufa wartościom zwracanym przez callbacki użytkownika: `read` zwracający więcej niż zażądano daje `E_IO` (bez zapisu poza buforem), kod błędu spoza `E_*` (np. `INT64_MIN`) jest normalizowany do `E_IO` (wcześniej po obcięciu do `int` mógł dać `OK`), `size` jest tylko wskazówką (początkowy bufor całego wejścia ≤ 64 MiB, dalej rośnie wyłącznie o faktycznie odczytane dane, twardy limit 1 GiB), `seek` z dowolnym `offset`/`whence` nie powoduje przepełnienia ze znakiem. Wejście, które nigdy nie zgłasza końca danych, kończy się `E_NO_MEMORY` po 1 GiB przy kodekach wymagających całości (strumieniowe moduły czytają dalej, tylko ile potrzebują).

**Znane, opisane ryzyka:** (R1, rozwiązane 2026-11-20) sondy dostają prefiks 16 KiB, całość mapuje dopiero `open()` legacy kodeka; (R2) `seek` MIDI ma ograniczoną pracę (cisza pomijana, budżet dla grających głosów, `E_NOT_SEEKABLE` po przekroczeniu), docelowo punkty kontrolne; pozostałe w `docs/AUDYT_SOND.md`.

## 14. Etap 2: strumieniowy AAC, wspólny silnik i cztery kontenery (2026-11-20)

Moduł `maktabasauti_aac` ma jeden **silnik** (`maktabasauti_aac_engine.c`: dekodowanie ramek ADTS, punkty kontrolne, seek, flush, przycięcie gapless) i cztery **kontenery**, każdy jako osobny kodek
rejestru domyślnego (każdy zastępuje adapter legacy „cała pamięć”): `aac-adts` (`..._adts.c`), `aac-loas` (`..._loas.c`), `aac-adif` (`..._adif.c`), `aac-mp4` (`..._mp4.c`). Kontener dostarcza kolejne ramki
w postaci ADTS (`fetch`), umie się zresynchronizować (`resync`) i policzyć ramki (`scan`); opcjonalnie: `boundary/discard` (kolejka podramek LOAS), `prepare/seek_to/position/trim` (MP4: indeks próbek).
Algorytm dekodowania bez zmian (te same funkcje poziomu ramki; PCM bit w bit jak w starym API: `test_maktabasauti_regression`, 25 fixtur), zmienił się sposób dostarczania danych:
- czytanie po jednej ramce przez `host->peek/read`; ramka jest zużywana dopiero, gdy kompletna, więc `E_WOULD_BLOCK` w dowolnym miejscu zostawia stan nietknięty;
- pamięć: stan dekodera + ramka + PCM jednej ramki + pula punktów kontrolnych ≤ 8 MiB (stride rośnie dwukrotnie po zapełnieniu), niezależnie od długości. Wyjątek opisany: MP4 trzyma indeks próbek (16 B na próbkę, jak każdy demuxer);
- ADTS/LOAS/ADIF na wejściu nieprzewijalnym: odczyt i `flush`, długość nieznana, `seek`/`reset` = `E_NOT_SEEKABLE`; na przewijalnym: jedno przejście po nagłówkach przy otwarciu (dokładna długość; opcja
  `aac.scan=off` albo `adts.scan=off` wyłącza), `seek` dokładny z najbliższego punktu kontrolnego; bajty za ostatnią ramką (np. ID3v1) są pomijane;
  **uniDRC (USAC, opcje wyjściowe, domyślnie wyłączone):** `aac.drc=on` stosuje zestawy DRC wybrane jak w dekoderze wzorcowym (jednopasmowe, dziedzina czasu), `aac.drc_effect=1..8` żąda efektu (1 night, 2 noisy, 3 limited, 4 low level, 5 dialog, 6 general compression, 7 expand, 8 artistic), `aac.loudness_target=<LUFS>` normalizuje głośność do wartości docelowej (FDK domyślnie -24), `aac.drc_boost=` / `aac.drc_compress=` (współczynniki, domyślnie 1); szczegóły i pomiary: `docs/UNIDRC_PLAN.md`; `aac.pns_seed=fdk` zaczyna szum PNS od ziarna 0 jak FDK (domyślnie 0x1f2e3d4c jak FFmpeg; ziarno nie jest normatywne). `aac.drc_align=fdk` odtwarza oś czasu FDK (58 dB względem niego zamiast 21 dB na `usac_d1`): wzmocnienia opóźnione o 257 próbek, gdy za rdzeniem stoi SBR lub MPEG Surround, krzywa przechodzi też przez jednostki AudioPreRoll, a z sekwencji bierze się tylko pierwsze 16 węzłów (ograniczenie FDK). Domyślnie jak libxaac.
- **BSAC (AOT 22, 2026-12-06):** MP4/M4A, fMP4, Matroska, FLV, LOAS/LATM (jedna warstwa, zmienna lub stała długość AU; stała: 20–531 bajtów) i MPEG-TS z LATM korzystają z własnego dekodera SBA/non-SBA, mono/stereo, 1024/960, z PNS. Profil w metadanych: `BSAC`; dokładny seek i reset zachowują historię syntezy i szumu. Odtwarzane są wszystkie warstwy. AudioVM/FlexMux plików Scala (`.mp4\n`, OLD_DESCRIPTORS, 1–31 ES, kompletne lub ciągle fragmentowane dane ES, AL=0xc0..0xcf, numery sekwencyjne 0–15 bitów) działa bezpośrednio, strumieniowo; kontener w metadanych: `audiovm`. Inne dialekty AudioVM, flagi random access/padding i zewnętrzna ochrona błędów pozostają nieobsługiwane. Zakres weryfikacji: [AAC_COMPLETENESS_PLAN.md](AAC_COMPLETENESS_PLAN.md#bsac-w-publicznym-api-i-kontenerach-punkty-kontrolne-2026-12-06).
- **BSAC ESC (API niskiego poziomu):** `sauti_aac_bsac_esc_asc_parse` przyjmuje ASC z epConfig=1; `sauti_aac_bsac_esc_join` / `sauti_aac_bsac_esc_decode` przyjmują jawnie wydzielone instancje z długościami bitowymi. Publiczny AudioVM obsługuje osobny podzbiór epConfig=1 z jawnym polem konfiguracji i 1–6 bajtowo wyrównanymi klasami ESC. Przewijalny, niefragmentowany MP4 obsługuje także 1–6 zsynchronizowanych ścieżek ESC połączonych przez `dpnd`, z dokładną długością bitową próbek z `padb`. MP4 i fMP4 obsługują dodatnie, ciągłe segmenty edycji elst v0/v1 o szybkości 1.0, dające ten sam zakres próbek rdzenia we wszystkich klasach (sam podział na segmenty może się różnić); pełna historia dekodera jest zachowywana przed wydaniem przyciętego PCM. W edytowanym fMP4 pierwsze DTS wszystkich klas muszą przeliczać się dokładnie na ten sam numer próbki rdzenia; początek edycji nie może poprzedzać czasu prezentacji pierwszej próbki (DTS + stałe przesunięcie CTS). Publiczny wynik normalizuje pominięcie względem pierwszego AU, bez dodawania ciszy. ctts v0/v1 i pola przesunięcia CTS w trun mogą określać dodatnie lub ujemne stałe przesunięcie, identyczne po dokładnym przeliczeniu na próbki rdzenia dla wszystkich AU i klas; bez edycji PCM jest normalizowane do początku audio, a z edycją przycięcie uwzględnia to przesunięcie. Przy źródle bez seek długość wyniku jest znana z edycji, a koniec źródła przed wymaganym zakresem daje błąd ucięcia, także podczas pomijania początku. Nieprzewijalny MP4 działa dla moov przed audio i próbek ułożonych kolejno według AU/klas, bez cofania; seek/reset wymagają źródła przewijalnego. fMP4 z ESC obsługuje mvex/trex i zsynchronizowane moof/traf/trun z paddingiem we flagach próbek; wejście bez seek wymaga porządku AU/klas i zachowuje indeks tylko bieżącego fragmentu. Obsługiwane są mdhd v0/v1 i niezerowe początkowe tfdt klas; pozycje PCM liczone są od początku zdekodowanego audio, bez dodawania ciszy. Klasy ESC mogą mieć niezależne skale mdhd, także z ułamkową długością ramki w taktach: granice ramek odpowiadają floor((N × frame_samples × timescale + P) / sample_rate), gdzie stała faza P jest rozpoznawana z długości próbek; obejmuje to floor, ceil i zaokrąglanie do najbliższego taktu. Zachowywany przedział dopuszczalnych faz pozostaje ciągły między stts i fragmentami oraz po usunięciu starych rekordów indeksu na żywo. Początkowe tfdt klas mogą być osobno zaokrąglone w dół, w górę lub do najbliższego taktu (remis w górę): jedna wspólna konwencja musi dopuszczać wspólny nieujemny początek wszystkich klas. Kolejne DTS wymagają dokładnej ciągłości w danej klasie, a skale czasu muszą być dodatnie. Bardzo niskie skale mogą dawać ramki i całe fragmenty o długości zero taktów; postęp, długość PCM i seek nadal wynikają z liczby AU, a zegar musi zachować ciągłą fazę. Zmiany fazy w trakcie strumienia, pozostałe listy edycji (w tym fMP4 z początkiem poza siatką próbek rdzenia lub osobno kwantyzowanymi początkami klas), zmienne lub niecałkowite przesunięcia kompozycji ESC, pozostałe kontenery i korekcja CRC/FEC wymagają dalszej implementacji. Szczegóły i zakres testów: [AAC_COMPLETENESS_PLAN.md](AAC_COMPLETENESS_PLAN.md#jawne-klasy-esc-bsac--przygotowanie-epconfig1-2026-12-06).
- **Konfiguracja EP dla BSAC:** `sauti_aac_bsac_ep_asc_parse` odczytuje metadane ASC z epConfig=2/3, a `sauti_aac_ep_config_parse` parsuje ErrorProtectionSpecificConfig z dokładnej pozycji bitowej. Działa zapytanie o liczbę zestawów/klas i pełny odczyt do buforów wywołującego, bez alokacji wewnętrznych; odmowa nie zmienia wyjść. Jest to przygotowanie obsługi EP: zwykły dekoder nadal odrzuca epConfig=2/3, ponieważ FEC, odtworzenie chronionych ramek i integracja kontroli CRC nie są jeszcze gotowe. Parser nie wyznacza mapowania kategorii BSAC ani nie rozwija klas opcjonalnych.
- **CRC EP (API niskiego poziomu):** `sauti_aac_ep_crc_width` tłumaczy selektory długości, a `sauti_aac_ep_crc_init` / `update` liczą CRC bitowo dla długości 1–16, 24 i 32 bity; długość 0 wyłącza kontrolę. `sauti_aac_ep_crc_verify` sprawdza ładunek z dołączonym CRC, rozróżniając niezgodność sumy od błędnych argumentów lub ucięcia. Obsługiwane są niewyrównane granice i aktualizacje w częściach, bez alokacji. Kontekst przechowuje surową resztę wielomianową; na łączu bity CRC są odwrócone, co uwzględnia `verify`. CRC-5 i inwersja odpowiadają Cor.1:2002. Funkcje nie korygują błędów i nie odblokowują jeszcze odtwarzania epConfig=2/3.
- **Kody nagłówka EP:** `sauti_aac_ep_header_code` podaje długość słowa i promień korekcji dla 1–16 bitów informacji; `sauti_aac_ep_header_decode` dekoduje spakowane słowo systematyczne: potrójne powtórzenie (1–2 bity), BCH(7,4), BCH(15,7), Golay(23,12) albo BCH(31,16), również skrócone. Dla BCH/Golaya poprawia odpowiednio do 1, 2, 3 i 3 bitów. Powtórzenie poprawia jeden błąd na trójkę i podaje łączną liczbę zmienionych bitów (do dwóch dla dwóch trójek); zwracany promień 1 dotyczy każdej trójki osobno. Kontrakt spakowanego pola dwubitowego to `ab|aabb` (informacja, potem dwie kopie każdego bitu). Wynik 1 oznacza znalezienie słowa w zakresie korekcji, 0 brak takiego słowa, a −1 błędne argumenty; przy odmowie wyjścia są nietknięte. Powyżej możliwości korekcji możliwa jest błędna korekcja do innego słowa. Brak alokacji. Funkcje nie rozramowują EP ani nie obejmują SRCPC dla nagłówków powyżej 16 bitów. Odtwarzanie epConfig=2/3 pozostaje wyłączone.
- **Czytnik chronionego pola EP:** `sauti_aac_ep_header_read` odczytuje jedno pole z informacją i parzystością od dowolnej pozycji bitowej. Używa tych samych kodów i układu co `header_decode`; przy sukcesie aktualizuje kursor, informację i liczbę poprawek. Ucięcie lub błędne argumenty dają −1, brak słowa w zakresie korekcji daje 0; oba przypadki zachowują wszystkie wyjścia i kursor. Pola zerowej długości pomija wywołujący. Funkcja nie wykonuje deinterleavingu ani wyboru zestawu i interpretacji klas.
- **Interpretacja nagłówka EP:** `sauti_aac_ep_frame_header_parse` wybiera zestaw (z leniwym rozwijaniem klas opcjonalnych w kolejności Cor.1:2002), koryguje obie części nagłówka i zwraca parametry aktywnych klas: źródłowy indeks, długość informacji lub flagę `until_end`, typ `fec_type`, stawkę i rozwiązaną szerokość CRC. Dla SRCPC `rate` jest indeksem 0–24 (mianownik 8+rate), a dla RS liczbą korygowalnych bajtów 0–127. Dynamiczne selektory RS oznaczają 0, 1, 2, 4, 8, 16, 32 i 64 bajty. Obsługuje tryb zapytania o liczbę klas i odczyt do bufora wywołującego; brak alokacji. Wyniki i kursor zmieniają się tylko przy sukcesie (1); 0 oznacza uszkodzony/niepełny nagłówek, −1 niepoprawne argumenty/konfigurację/pojemność, −2 wariant nieobsługiwany. Zakres: brak przeplotu, do 65536 wariantów, wybór zestawu do 16 bitów i atrybuty klas do 1326 bitów, klasy SRCPC/RS, także ze zmianą kolejności. Atrybuty do 16 bitów używają kodów blokowych; dłuższe — zakończonego SRCPC i CRC. Domyślna ochrona to SRCPC 8/16 z CRC-4, a `header_protection=1` wybiera stawkę i CRC z konfiguracji (wszystkie 25 stawek i 19 selektorów CRC). Niejednoznaczny wynik Viterbiego lub zły CRC nagłówka daje 0 bez zmiany wyjść; `corrected_bits` liczy wtedy odległość kodowanych bitów. Rozmiary buforów lokalnych są ograniczone składnią, bez alokacji na stercie. Znane długości informacji RS muszą być podzielne przez osiem. Każdy łańcuch klas typu 2 kończy się klasą typu 1; wszystkie jego klasy muszą mieć tę samą rozwiązaną stawkę. Błędy aktywnych łańcuchów i wyrównania dają 0 bez zmiany wyników. Tablice `class_output_order` wszystkich zestawów muszą być permutacjami indeksów ich klas; niepoprawne mapowanie daje −1 bez zmiany wyników. Wyniki klas mają kolejność przetwarzania nagłówka i ładunku (`k=class_output_order[j]`), z pominięciem nieobecnych klas opcjonalnych; `source_class` zachowuje pierwotny indeks konfiguracji. Flaga `until_end` jest dozwolona tylko na końcu tej kolejności. Nie czyta ładunku ani dopełnienia, nie rozwiązuje jeszcze długości `until_end` i nie uruchamia odtwarzania epConfig=2/3. Konfiguracja kończy się zgodnie z Cor.1 bez dawnego siedmiobitowego pola SRS; zachowane pole struktury `rs_capability` zawsze wynosi zero.
- **Korekcja jednego słowa RS EP:** `sauti_aac_ep_rs_decode` poprawia w miejscu bufor zawierający dane, a po nich parzystość jednego słowa. Parametr `capability` to 1–127 korygowalnych bajtów; długość musi mieścić co najmniej jeden bajt danych i 2×capability bajtów parzystości, łącznie najwyżej 255 bajtów. W obu częściach pierwszy bajt odpowiada najniższej potędze wielomianu. Capability=0 wyłącza sprawdzanie i dopuszcza 0–255 bajtów. Wynik 1 oznacza słowo poprawne/poprawione (zapisuje liczbę zmienionych bajtów), 0 brak akceptowalnej korekcji, −1 błędne argumenty. Każda odmowa zachowuje cały bufor i licznik. Bez alokacji i stanu globalnego; bez wejścia z oznaczonymi wymazaniami. Powyżej zdolności korekcji możliwa jest błędna korekcja do innego poprawnego słowa; kontrola CRC pozostaje oddzielnym etapem. Funkcja nie dzieli klas na części: w klasie wieloczęściowej wszystkie dane poprzedzają sekcje parzystości, więc wywołujący musi najpierw zebrać odpowiednią część z jej parzystością.
- **Korekcja całej klasy RS:** `sauti_aac_ep_rs_class_layout` oblicza liczbę części i długość danych z parzystością, z kontrolą przepełnień `size_t`. Puste klasy i capability=0 nie mają parzystości ani części do korekcji. `sauti_aac_ep_rs_class_decode` zbiera każdą część z jej parzystością, koryguje i zapisuje całą klasę dopiero po powodzeniu wszystkich części. Wywołujący dostarcza odrębny bufor roboczy co najmniej długości klasy na łączu; brak alokacji wewnętrznych. Przy odmowie bufor roboczy może się zmienić, lecz klasa i licznik poprawek pozostają nietknięte. Funkcja odrzuca złą długość, za mały bufor, przepełnienia i nakładanie używanych buforów/wyjścia. Zwraca 1 przy sukcesie, 0 dla nieudanej korekcji części, −1 dla błędnych argumentów/rozmiarów. Licznik `size_t` sumuje poprawione bajty danych i parzystości we wszystkich częściach. Wejście musi być już pozbawione przeplotu, a długość danych znana; API nie odczytuje nagłówka EP, nie sprawdza CRC i nie składa ramek BSAC.
- **RS z niepełnym oktetem (prymityw EP):** `sauti_aac_ep_rs_bits_layout` podaje ścisłą liczbę bitów na łączu i wielkość workspace. `sauti_aac_ep_rs_bits_decode` przyjmuje dokładną liczbę bitów danych (wraz z ewentualnym CRC członów), odtwarza pominięte zera przed korekcją RS i sprawdza ich zerowość po niej. Wejście MSB-first może mieć dowolne wyrównanie. Wyjście to zaokrąglona w górę liczba bajtów z zerowym końcem; workspace mieści dwa pełne bloki, bez alokacji. Wynik, kursor i licznik poprawek są atomowe; przy odmowie zmienić może się tylko workspace. Zwraca 1 przy sukcesie, 0 przy ucięciu/nieudanej korekcji/niespójnym dopełnieniu, −1 dla błędnych argumentów, pojemności lub nakładania zakresów. Nie odczytuje nagłówka ani CRC klas. Framery bez przeplotu korzystają teraz ze wspólnej ścieżki tego adaptera dla grup o znanej długości; publiczny BSAC epConfig 2/3 nadal nie jest obsługiwany.

- **Ramka EP z klasami RS:** `sauti_aac_ep_rs_frame_decode` łączy korekcję nagłówka, wydzielenie bajtów od dowolnej pozycji bitowej, grupowanie klas typu 2/1, korekcję i usunięcie parzystości oraz odtworzenie pierwotnej kolejności klas konfiguracji. Przyjmuje dokładną długość ramki w bitach, będącą wielokrotnością ośmiu; początek może mieć dowolne wyrównanie. Obsługuje ostatnią klasę `until_end`, wyznaczając długość przez dokładne odwrócenie układu RS (przerwy na parzystość nie są zaokrąglane). Zakres: wyłącznie RS, bez przeplotu, jedna ramka źródłowa i nagłówek blokowy lub SRCPC. Informacja klasy musi być bajtowa. Przy zdolności korekcji 0 wszystkie szerokości CRC są obsługiwane bez dopełnienia w strumieniu. Przy dodatniej korekcji grupa o znanej długości może kończyć się niepełnym oktetem z CRC: pominięte zera są odtwarzane przed korekcją i sprawdzane po niej. Grupy z `until_end` nadal wymagają pełnych oktetów. CRC jest włączane do danych chronionych przez RS, sprawdzane po korekcji i usuwane z wyniku. Puste klasy pomijają CRC. Niepełne symbole GF są obsługiwane dla znanych długości bez przeplotu; z `until_end` przy dodatniej korekcji pozostają nieobsługiwane (−2). Planowanie i dekodowanie ładunku są współdzielone z framerem mieszanym, z zachowaniem wyniku i kontraktu dedykowanego API. Niezgodność CRC daje 0 bez zmiany wyniku. Zapytanie z oboma buforami NULL i pojemnościami 0 zwraca wymagane `data_bytes`/`scratch_bytes`, nagłówek i `payload_checked=0`; nie sprawdza poprawności ładunku RS ani CRC klas. Ochrona i CRC nagłówka są sprawdzane również w trybie zapytania. Pełne wywołanie wymaga niezerowego wskaźnika `payload` i wskazanego bufora roboczego; sukces ustawia `payload_checked=1`. Oba tryby przesuwają kursor do `end_bit`; przed pełnym dekodowaniem po zapytaniu należy przywrócić początek. `header.bits` nadal wskazuje koniec samego nagłówka. Licznik `crc_checked` wskazuje liczbę sprawdzonych niepustych klas z CRC (w zapytaniu 0). Licznik `corrected_bytes` obejmuje poprawki informacji, CRC i parzystości chronionych przez RS, a `header.corrected_bits` osobno poprawki bitów nagłówka. Przy każdej odmowie kursor, opis i docelowy ładunek pozostają nietknięte; zmienić może się bufor roboczy. Wyniki: 1 sukces, 0 ramka niepełna/błędna/niekorygowalna, −1 argumenty/pojemność/nakładanie buforów, −2 wariant nieobsługiwany. Brak alokacji wewnętrznych. Wynikiem są dane klas, bez mapowania kategorii i syntezy BSAC; publiczny dekoder nadal odrzuca epConfig=2/3.
- **Blok SRCPC:** `sauti_aac_ep_srcpc_layout` oblicza liczbę transmitowanych bitów i wymagany workspace dla stałej stawki 0–24 (8/(8+rate)), fazy punkturowania 0–7, liczby bitów informacji i opcjonalnego zakończenia. `sauti_aac_ep_srcpc_decode` wykonuje twardodecyzyjne dekodowanie Viterbiego w 16 stanach od znanego `initial_state` (m1 w najmłodszym bicie). Cztery bity końcowe zależą od stanu i są usuwane z wyniku; zakończony blok wraca do stanu 0. Informacja i wejście mogą mieć dowolne długości/wyrównania bitowe; wynik jest MSB-first z wyzerowanymi nieużywanymi bitami ostatniego bajtu. Workspace dostarcza wywołujący, bez alokacji wewnętrznych. Wynik 1 oznacza jednoznaczną najkrótszą ścieżkę, 0 remis, −1 błędne argumenty/ucięcie/pojemność/nakładanie buforów. Każda odmowa zachowuje wynik, opis i kursor; workspace może się zmienić. `distance` liczy niezgodne bity transmitowane, a nie poprawione bity informacji ani gwarantowany promień korekcji. Wynik zwraca też końcowy stan, fazę i pozycję wejścia. To pojedynczy blok: nie sprawdza CRC, nie zmienia stawek pomiędzy klasami i nie przenosi konkurujących ścieżek między wywołaniami. Jawne opróżnienie rejestrów z zerową liczbą bitów informacji jest dozwolone w funkcji, ale framer EP musi całkowicie pomijać kodowanie pustych klas.
- **Sekwencja klas SRCPC:** `sauti_aac_ep_srcpc_sequence_layout` / `decode` obsługują do 441 segmentów jednym przebiegiem Viterbiego. Segment podaje liczbę bitów informacji (z ewentualnym CRC), stawkę i zakończenie. Puste segmenty nie emitują danych ani bitów końcowych. Maski zmieniają się wyłącznie w kolumnie 0 okresu ośmiokrokowego; dla początkowej niepełnej części okresu obowiązuje `initial_rate`. Faza jest jawnie ciągła, również przez bity końcowe; zakończenie zeruje rejestry. Wynik scala bity informacji i usuwa wszystkie zakończenia. Layout zwraca całkowitą długość, rozmiar workspace oraz końcową efektywną stawkę i fazę. Dekoder zwraca `block` z metryką całej sekwencji i stanem oraz osobne `final_rate`, które może różnić się od ostatniej żądanej stawki. Zachowuje reguły 1/0/−1 oraz atomowość pojedynczego bloku; używane bufory/wyjścia nie mogą nakładać się również na tablicę segmentów. Oba interfejsy współdzielą silnik, a stary blok nadal pozwala na jawne opróżnienie pustego rejestru. Sekwencja nie sprawdza jeszcze CRC ani nie odczytuje całej ramki EP.
- **Ramka EP z klasami SRCPC:** `sauti_aac_ep_srcpc_frame_decode` odczytuje chroniony nagłówek i buduje wspólną sekwencję klas, dołączając CRC do informacji chronionej przez SRCPC. Obsługuje wszystkie stawki 0–24, CRC 0–16/24/32 bity, dowolne długości bitowe, klasy opcjonalne, zmianę kolejności i ostatnią klasę `until_end`. Jej długość wyznacza przez dokładne odwrócenie liczby transmitowanych bitów, uwzględniając CRC, zakończenie i zmianę maski na granicy okresu; rozmiary bez dokładnego rozwiązania dają 0. Puste klasy pomijają CRC i zakończenie. Po wspólnym dekodowaniu Viterbiego sprawdza CRC każdej niepustej klasy, usuwa CRC, zakończenia i stuffing, a wynik układa w pierwotnej kolejności konfiguracji, bitowo MSB-first z wyzerowanym końcem bajtu. Faza punkturowania jest ciągła, również przez zakończenia, zgodnie z kontraktem sekwencji; początkowy stan i faza wynoszą zero. Przyjmuje dokładną długość ramki w bitach, podzielną przez osiem, od dowolnego wyrównania. Tryb zapytania (oba bufory NULL, pojemności zero) sprawdza nagłówek i układ, zwraca `information_bits`, `data_bytes`, `scratch_bytes`, `coded_bits` oraz końcową maskę/fazę, lecz nie kontroluje ładunku ani CRC klas (`payload_checked=0`). Pełne wywołanie wymaga niezerowego wskaźnika `payload` także przy pustym wyniku i bufora roboczego podanego przez wywołującego; brak alokacji wewnętrznych. Zwraca 1 przy sukcesie, 0 dla uszkodzenia/remisu/CRC, −1 dla błędnych argumentów/pojemności/nakładania buforów, −2 dla nieobsługiwanego wariantu. Odmowa zachowuje kursor, opis i payload; workspace może się zmienić. `distance` jest metryką całej sekwencji, `crc_checked` liczy sprawdzone CRC klas. Zakres: wyłącznie SRCPC, jedna ramka źródłowa, bez przeplotu, mieszania RS/SRCPC, mapowania kategorii i syntezy BSAC. Publiczny dekoder nadal odrzuca epConfig=2/3.
- **Mieszana ramka EP:** `sauti_aac_ep_frame_decode` łączy klasy SRCPC i grupy RS typu 2/1 w jednej ramce bez przeplotu, z jedną ramką źródłową. Obsługuje też warianty jednorodne. Ładunek czyta w kolejności przetwarzania nagłówka; klasy SRCPC zbiera do jednej sekwencji Viterbiego, pomijając grupy RS w harmonogramie stanu i punkturowania. Zachowuje ciągłą fazę z API sekwencji, również przez zakończenia SRCPC, początkowy stan/faza zero. Każda grupa RS jest korygowana osobno. CRC klas są sprawdzane po korekcji odpowiedniego FEC, a payload otrzymuje pierwotną kolejność konfiguracji, bitowo MSB-first z wyzerowanym końcem bajtu. SRCPC obsługuje wszystkie szerokości CRC. Informacja klasy RS musi być bajtowa; przy zdolności korekcji 0 CRC może mieć dowolną szerokość, bez dopełnienia w strumieniu. Przy dodatniej zdolności korekcji grupa RS o znanej długości może kończyć się niepełnym oktetem z CRC. Pominięte zera dopełnienia są odtwarzane przed korekcją i sprawdzane po niej; nie zajmują bitów na łączu. Niepełne grupy z `until_end` przy dodatniej korekcji pozostają nieobsługiwane. Puste klasy pomijają CRC i kodowanie. Ostatnie `until_end` rozwiązuje dokładnie zarówno dla RS, w tym łańcucha, jak i SRCPC. Konwencje zapytania/pełnego wywołania, wyniki 1/0/−1/−2 i atomowość odpowiadają dedykowanym framerom. `srcpc_coded_bits`/`srcpc_distance` opisują wspólną sekwencję, `rs_groups`/`corrected_bytes` grupy RS, a `crc_checked` łącznie sprawdzone CRC klas. Workspace obejmuje kanoniczny wynik, zebrane kodowane bity SRCPC, wynik SRCPC z CRC i wspólny obszar roboczy o rozmiarze większym z potrzeb Viterbiego oraz dwóch największych grup RS. Nie ma alokacji wewnętrznych. Przy odmowie workspace może się zmienić, lecz payload, opis i kursor są nietknięte. Nadal bez przeplotu, konkatenacji ramek źródłowych, mapowania klas do BSAC i publicznego odtwarzania epConfig=2/3. Harmonogram mieszanych ramek i chronione PCM wymagają potwierdzenia zewnętrznymi wektorami.
- **Bitowy przeplot rekurencyjny EP:** `sauti_aac_ep_interleave_split` odwraca jeden stopień o zadanych długościach X/Y i niezerowej szerokości macierzy w bitach. Obsługuje niepełny ostatni wiersz, dowolne wyrównanie wejścia, puste X/Y i szerokość większą niż cały strumień. Zwraca dwa osobne bufory MSB-first z wyzerowanym końcem bajtu, bez alokacji ani workspace. `sauti_aac_ep_interleave_layout` / `decode` obsługują do 443 zadanych stopni od zewnętrznego do wewnętrznego: każdy wydziela X i rozplata pozostałe Y. Wynik scala wszystkie X i końcowe Y bitowo; brak stopni oznacza identyczność. Layout zwraca wymagany workspace równy 3×ceil(total_bits/8): staging wyniku i dwa naprzemienne bufory Y. Wywołujący podaje długości i szerokości, a biblioteka sprawdza ich spójność. Dekodowanie zwraca 1 przy sukcesie, 0 dla ucięcia, −1 dla błędnych argumentów, rozmiarów, pojemności lub nakładania buforów; layout zwraca 1/0. Przy odmowie kursor i dane wyjściowe pozostają nietknięte, a workspace może się zmienić. Bufory wejścia, używane wyjścia/workspace i metadane muszą być rozłączne zgodnie z kontraktem w nagłówku. Ten interfejs odwraca bitowe stopnie macierzy; nie obejmuje specjalnego rozmieszczenia oktetów RS, automatycznego planowania trybów 1/2, rozproszonego nagłówka ani integracji przeplotu z framerem. Publiczny dekoder nadal odrzuca epConfig=2/3.
- **Przeplot oktetów RS i mieszane stopnie:** `sauti_aac_ep_interleave_rs_split` odwraca pojedynczy stopień RS: oktet X zajmuje osiem kolejnych wierszy swojej kolumny, a szerokość odpowiada liczbie oktetów X. Pozostałe komórki zawierają Y. Puste X jest pomijane, więc Y pozostaje identyczne. `sauti_aac_ep_interleave_mixed_layout` / `decode` rozszerzają zadaną sekwencję do 443 stopni o równoległą tablicę flag `rs_columns` (0=bitowy, 1=oktetowy RS; NULL oznacza same stopnie bitowe). Stopień RS wymaga `x_bits` podzielnego przez osiem i `width=x_bits/8`, a przy pustym X szerokości 1. Pozostałe reguły kolejności stopni, pakowania wyniku, rozmiaru workspace, atomowości i kodów wyniku odpowiadają bitowym interfejsom. Flagi także nie mogą nakładać się na wyjścia/workspace/kursor; layout zapisuje rozmiar tylko przy sukcesie. Starszy dekoder bitowy korzysta ze wspólnego silnika z flagami NULL. Brak alokacji wewnętrznych. Obsługiwane są całe oktety RS; pomijane dopełnienie niebajtowych symboli RS, automatyczny odczyt nagłówka i planowanie trybów 1/2 pozostają poza tym interfejsem. Funkcje nie wykonują FEC ani CRC; testy łączą ich wynik z istniejącą korekcją całej klasy RS i kontrolą CRC.
- **Rozproszony nagłówek EP:** `sauti_aac_ep_interleaved_header_layout` / `parse` obsługują dwie warstwy nagłówka w trybach przeplotu 1/2, przy znanej dokładnej długości ramki w bitach, podzielnej przez osiem. Początek może mieć dowolne wyrównanie. Parser wydziela i koryguje wybór zestawu, następnie na jego podstawie ustala długość atrybutów, usuwa ich przeplot, koryguje FEC i sprawdza CRC długiego nagłówka. Szerokość macierzy nagłówka to długość słowa kodu blokowego albo 28 bitów przy SRCPC. Współdzieli interpretację zestawów opcjonalnych/reorderingu oraz walidację atrybutów i łańcuchów RS ze starszym parserem. Zwraca `SautiAacEpInterleavedHeader`, opcjonalną tablicę klas i pozostałe Y, wciąż z przeplotem klas oraz końcowym stuffing. `body_bits`/`body_bytes` opisują Y, `class_bits` odejmuje stuffing, `header_bits` sumuje kodowane długości obu części. `header.bits=start_bit+header_bits` jest logiczną pozycją w płaskim nagłówku, a nie fizyczną granicą w przeplatanym wejściu. Sukces przesuwa kursor do `end_bit` całej ramki. Layout zwraca wymagany workspace równy dwóm długościom ramki w bajtach. Tryb zapytania (`body=NULL`, pojemność zero) nadal wymaga tego workspace; tablica klas ma niezależny tryb zapytania NULL/0. Przy odmowie opis, kursor, klasy i body pozostają nietknięte, a workspace może się zmienić. Sprawdzane są rozłączne zakresy dostarczonej pojemności body i min(pojemność klas,63) elementów, workspace i pozostałych wejść/wyjść. Layout zwraca 1/0, parser 1/0/−1/−2 jak pozostałe interfejsy EP. Brak alokacji, dekodowania FEC/CRC klas, rozwiązywania `until_end`, planowania przeplotu klas i publicznego odtwarzania epConfig=2/3.
- **Pełna ramka EP z przeplotem trybów 1/2:** `sauti_aac_ep_interleaved_frame_layout` / `decode` łączą odczyt rozproszonego nagłówka, automatyczny plan stopni przeplotu klas oraz wspólną korekcję FEC/CRC. Zakres: tryby 1/2, jedna ramka źródłowa, klasy SRCPC i RS, także łańcuchy typu 2/1. Cały łańcuch RS tworzy jeden zakodowany blok dla przeplotu, a CRC pozostają sprawdzane osobno dla jego klas. W trybie 2 wszystkie człony łańcucha muszą mieć ten sam przełącznik przeplotu; różne przełączniki dają −2. Długości znane i ostatnie `until_end` są wyznaczane przez ten sam plan co w dekoderze bez przeplotu. W trybie 1 każda klasa SRCPC używa bitowej macierzy szerokości 28, a RS rozmieszczenia oktetowego, ze wspólną szerokością całego zakodowanego łańcucha. W trybie 2 przełącznik 0 pozostawia klasę poza częścią przeplataną, 1 używa szerokości kodowanej klasy (bity SRCPC, oktety RS), 2 szerokości 28 (tylko SRCPC), a 3 dołącza klasę do wewnętrznego Y. Sekwencje klas 0 i 3 zachowują kolejność przetwarzania nagłówka. Obowiązują zasady wyrównania grup RS z framera bez przeplotu; macierz oktetowa (tryb 1 lub przełącznik 1 trybu 2) wymaga pełnych oktetów także przy zdolności korekcji 0. Przełączniki 0/3 trybu 2 dopuszczają bitowe grupy RS bez parzystości. Puste klasy pomijają FEC, zakończenie i przeplot. Stuffing znajduje się poza przeplotem klas i jest usuwany przed wydaniem informacji. Wynik przywraca pierwotną kolejność klas, usuwa CRC/zakończenia i zeruje koniec ostatniego bajtu. Layout zwraca minimum workspace dla zapytania: trzy długości ramki w bajtach. Zapytanie (`payload=NULL`, pojemność zero) nadal wymaga tego workspace i sprawdza nagłówek oraz układ, lecz nie poprawność FEC/CRC klas. `SautiAacEpInterleavedFrame.query_scratch_bytes` opisuje to minimum, a `frame.scratch_bytes` pełną potrzebę: większą z minimum i sumy dwóch długości ramki, workspace rozplatania klas oraz workspace FEC. Workspace rozplatania trybu 1 to 3×ceil(class_bits/8); trybu 2: ceil(class_bits/8)+3×ceil(region_bits/8), gdzie region pomija klasy 0. Pełne wywołanie wymaga niezerowego wskaźnika payload także przy pustym wyniku. Kody 1/0/−1/−2 i atomowość odpowiadają framerowi bez przeplotu; workspace może się zmienić przy odmowie, pozostałe wyjścia i kursor są nietknięte. Sprawdzane są całe dostarczone zakresy pojemności payload/workspace. Sukces przesuwa kursor do końca ramki; pozycja `frame.header.bits` pozostaje logiczną pozycją płaskiego nagłówka. Brak alokacji wewnętrznych, konkatenacji ramek źródłowych, mapowania kategorii BSAC i publicznego włączenia epConfig=2/3.
- **Konkatenacja ramek źródłowych EP:** `sauti_aac_ep_concat_frame_decode` dekoduje pakiety 2–7 ramek w trybach 0/1/2, używające jednego wybranego statycznego zestawu. W każdej konfiguracji zabronione są escape długości/stawki/CRC, także w niewybranych zestawach; naruszenie daje −1. `concatenate=1` łączy informacje danej klasy z wszystkich ramek przed jednym CRC/FEC, a `concatenate=0` tworzy osobną klasę kodowania dla każdej kopii. Silnik obsługuje do 441 klas po restrukturyzacji (63 źródłowe × 7 ramek); pojedyncza ramka daje −2. Łańcuchy RS typu 2/1 są obsługiwane, gdy wszystkie aktywne człony mają concatenate=1; każdy zachowuje własny CRC, a RS koduje wspólny blok. Człon chroniony niezależnie w każdej ramce w takim łańcuchu daje −2. W trybie 2 wymagany jest również wspólny przełącznik przeplotu całego łańcucha. Stałe `SAUTI_AAC_EP_MAX_SOURCE_CLASSES`, `SAUTI_AAC_EP_MAX_CODING_CLASSES` i `SAUTI_AAC_EP_MAX_INTERLEAVE_STAGES` rozdzielają limity składni, kodowania i przeplotu. Metadane korzystają z ograniczonych VLA C99 na stosie, dobranych do aktywnej liczby klas; największa ścieżka potrzebuje większego stosu niż wariant 63-klasowy. Dane i traceback FEC pozostają w buforach wywołującego. Przeplot działa po restrukturyzacji klas: kopie niezależne mają osobne stopnie, a klasa łączona wspólny stopień. Tryb 2 dziedziczy przełącznik źródłowej klasy do każdej kopii. Obowiązują zasady wspólnych framerów: tryb 0 obsługuje pominięte zera dopełnienia grup RS o znanej długości, także dla kopii niezależnych i klas łączonych. Dodatnia korekcja z przeplotem nadal wymaga pełnych oktetów, a zdolność 0 dopuszcza dowolną szerokość CRC poza macierzami RS. `SautiAacEpConcatFrame` podaje liczbę ramek, liczbę klas po restrukturyzacji i długość informacji/bufora pojedynczej ramki. Payload zawiera kolejne ramki źródłowe, każdą wyrównaną osobno do bajtu, z klasami w pierwotnej kolejności konfiguracji i zerowymi dolnymi bitami ostatniego bajtu. `frame.data_bytes` obejmuje te osobne dopełnienia, a `frame.information_bits` tylko informację; nagłówek opisuje klasy przed restrukturyzacją. Kody 1/0/−1/−2 odpowiadają pozostałym framerom. `sauti_aac_ep_concat_frame_layout` zwraca minimum workspace dla zapytania: zero w trybie 0, trzy długości ramki w bajtach w trybach 1/2. Zapytanie trybu 0 wymaga obu buforów NULL/0, a trybów 1/2 payload=NULL/0 i dostarczonego workspace. Sprawdza nagłówek i układ, lecz nie FEC/CRC klas; `frame.scratch_bytes` zwraca pełną potrzebę pamięci. Pełne wywołanie wymaga niezerowego wskaźnika payload także przy pustym wyniku. Workspace mieści wynik w kolejności klas i obszar wspólnej korekcji FEC, a w trybach 1/2 także obszar odczytu nagłówka i rozplatania klas; brak alokacji wewnętrznych. Przy odmowie kursor, opis i payload pozostają nietknięte, workspace może się zmienić. Całe dostarczone pojemności payload/workspace muszą być rozłączne z pozostałymi wejściami i wyjściami. Nie wykonuje mapowania klas do kodeka ani syntezy PCM; epConfig=2/3 pozostaje wyłączone.


- **Konfiguracja ER TwinVQ (AOT 21):** wewnętrzny interfejs `sauti_aac_twinvq_er_asc_parse` z `sauti_aac_twinvq.h` przyjmuje wejście o dokładnej długości w bitach i kursor o dowolnym wyrównaniu. Zwraca standardową częstotliwość, mono/stereo, blok 960/1024, extensionFlag, epConfig 0–3 oraz opis EP i directMapping, gdy występują. `core_bits` wskazuje absolutny koniec epConfig, a `bits` koniec konfiguracji; tablice EP można wydobyć osobnym parserem od `core_bits`. Wyniki: 1 sukces, 0 błąd/ucięcie, −1 nieobsługiwany wariant. Kursor i wynik pozostają nietknięte przy odmowie; brak alokacji. To metadane. Osobno `sauti_aac_twinvq_set_er` dekoduje bazową ramkę AOT 21 (kolejność pól, dwie klasy, mono warstwy rozszerzające). Publiczne kontenery (MP4, LOAS/LATM, MPEG-TS, Matroska `A_AAC`, FLV) odtwarzają epConfig 0 jako jedną jednostkę dostępu (profil „ER TwinVQ”). Przeszukiwalne MP4 odtwarza też epConfig 1: dwie ścieżki `mp4a` i jedna krawędź `tref/dpnd`, w jednym pliku oraz w pliku pofragmentowanym (`mvex`/`trex`, każdy `moof` na obu ścieżkach). MP4 na żywo odtwarza epConfig 1, gdy `moov` poprzedza dane, a obie klasy każdej jednostki są dostępne przed następną jednostką. Fizyczna kolejność 0/1 albo 1/0 może zmieniać się między fragmentami; bufor ramki przywraca kolejność kodeka bez dodatkowej alokacji. Każda klasa musi mieścić się w danych jednego `mdat`; osobne `mdat` i pudełka `free` pomiędzy klasami są dopuszczalne. Klasa w innym typie pudełka albo przekraczająca jego deklarowany koniec daje `E_CORRUPT_DATA`. Odczyt jest wznawialny po `E_WOULD_BLOCK`; układ wymagający cofania wejścia jest odrzucany. epConfig 2–3, warstwy, FEC oraz epConfig 1 w pozostałych kontenerach zostają na tym parserze metadanych i dekoderze wewnętrznym.

- **FLV v1 z AAC (2026-12-06):** `aac-mp4` rozpoznaje również FLV; `aac.flv.timestamps=strict` wymaga ciągłego czasu audio (według długości ramki i częstotliwości ASC, tolerancja 1 ms). Brak opcji lub `ignore` wyciąga audio w kolejności tagów. Kontrola nie wstawia ciszy i nie synchronizuje obrazu. Format, zakres, limity i wyniki testów: [AAC_COMPLETENESS_PLAN.md](AAC_COMPLETENESS_PLAN.md#kontrola-ciągłości-czasu-flv-2026-12-06).
- **LOAS/LATM:** element po elemencie (3 B nagłówka + długość); konfiguracja ze strumienia (powtarzana musi być identyczna, zmiana = `E_UNSUPPORTED_FEATURE`); elementy przed pierwszą konfiguracją pomijane (po przewinięciu do początku
  konfiguracja jest zapominana, żeby było tak samo jak przy pierwszym odczycie); wiele podramek w elemencie obsługiwane (punkt kontrolny tylko na granicy elementu); resynchronizacja po uszkodzeniu;
- **ADIF:** bloki bez długości i bez synchronizacji: granice z parsowania elementów (okno peek 2 KiB, potem 8 KiB), nagłówek czytany ponownie po przewinięciu do początku; **brak resynchronizacji** (uszkodzony blok kończy strumień);
- **MP4/M4A (też fragmentowany):** pliku nie wczytujemy; w pamięci zostaje tylko lista jednostek dostępu `{pozycja, rozmiar}` (16 B na próbkę).
  - *Wejście przewijalne:* przegląd pudełek najwyższego poziomu (mdat pomijany), zawartość `moov` i kolejnych `moof` (≤ 128 MiB / 16 MiB) czytana pojedynczo do `sauti_aac_mp4_index_*` i zwalniana; próbka = seek + read; dokładny seek;
  - *Wejście nieprzewijalne (na żywo, np. fMP4 z sieci):* jeden przebieg po pudełkach. `moov` musi być PRZED `mdat` (init-segment albo faststart; `mdat` przed `moov` = `E_NOT_SEEKABLE`, bez cofania nie da się go odczytać).
    Kolejne `moof` są indeksowane, gdy nadchodzą, a indeks jest zapominany po zużyciu fragmentu (`sauti_aac_mp4_index_forget_units`): pamięć rośnie z rozmiarem JEDNEGO fragmentu, nie z długością strumienia (test: generator ~100 MB, szczyt < 1,5 MiB).
    Zawartość `moov`/`moof` jest czytana do rosnącego bufora (pamięć idzie za danymi, które naprawdę przyszły, nie za deklarowanym rozmiarem); deklaracja > limitu = `E_UNSUPPORTED_FEATURE`. Próbki muszą leżeć w strumieniu za bieżącą pozycją
    i w kolejności (fMP4 z `mdat` przed `moof` = `E_UNSUPPORTED_FEATURE` już przy otwarciu). Pobieranie jest WZNAWIALNE po `E_WOULD_BLOCK` (stan w kontenerze, wejście nie jest cofane);
    **otwarcie** (przejrzenie pudełek do `moov`) nie jest wznawialne (wejścia nieprzewijalnego nie da się cofnąć): źródło na żywo ma dostarczyć `ftyp`+`moov` przed `open()`. Przewijanie / `reset`: `E_NOT_SEEKABLE`.
    Długość: znana dla pliku bez fragmentów (liczba próbek z `moov`), dla fMP4 tylko z listy edycji / iTunSMPB (jeśli ją podaje), inaczej `UNKNOWN_LENGTH`;
  - przycięcie gapless (lista edycji / iTunSMPB) jak w starym adapterze; wyłącza je `MAKTABASAUTI_OPEN_NO_GAPLESS` (wcześniej MP4 tę flagę ignorował: naprawione);
  - nieobsługiwane (ALAC, inny kodek, AU > 8184 B) = czysty błąd;
- błędy (ADTS/LOAS): zła ramka lub nagłówek → `E_CORRUPT_DATA` po wydaniu poprawnych ramek, lepki do `flush` (gubi historię, resynchronizuje, HE czeka na ramkę z nagłówkiem SBR); urwana ramka → `E_TRUNCATED`;
  zmiana parametrów w środku → `E_UNSUPPORTED_FEATURE`;
- host: usługa `input_flags` (`MAKTABASAUTI_INPUT_SEEKABLE/SIZE_KNOWN`); `peek` zgłasza błąd wejścia (np. `E_WOULD_BLOCK`), gdy nie może spełnić żądania, zamiast udawać krótki plik;
- `open()` przy `E_WOULD_BLOCK` zostawia wejście u wywołującego i, gdy się przewija, cofa je na początek (ponowienie działa); wejście nieprzewijalne nie może tego zagwarantować: źródła na żywo powinny dostarczyć pierwsze KiB przed `open()`.
**Moduł DVS: strumieniowe DVSM i AVR (od 2026-11-20).** `src/decoders/retro/atari/maktabasauti_dvs.c`, czysty C, bez NASM i bez wczytywania pliku: dane idą przez bufor 4 KiB i są dekodowane ramka po ramce, więc wejście może być
nieprzewijalne, bez rozmiaru i dowolnie długie (test: generator ~100 MB Pack-2, szczyt pamięci dekodera < 64 KiB). PCM jest IDENTYCZNY bit w bit z dawnym adapterem (te same wyrażenia zmiennoprzecinkowe, ta sama tablica kroków Pack-2,
to samo nasycanie): test porównuje oba na losowych plikach wszystkich trybów (PCM 8/16 bit, Pack-2, Pack-4, mono i stereo z blokami, AVR 8/16 bit ze znakiem i bez). Nagłówek jest walidowany jak dawniej. Zachowanie przy niepełnych
danych jest strumieniowe: ramki z kompletnych jednostek są wydawane, potem `E_TRUNCATED` (lepki do `seek`/`reset`/`flush`); dawny adapter odrzucał wtedy cały plik. Przy znanym rozmiarze długość wynika z arytmetyki formatu (PCM: bajty / ramka;
Pack-2 mono: bajty − 1; Pack-4 mono: 1 + 2·(bajty − 2); stereo: ramki bloków) i puste dane są odrzucane przy otwarciu jak dawniej; bez rozmiaru długość jest nieznana. Przewijanie wymaga wejścia przewijalnego ze znanym rozmiarem: PCM i AVR
z arytmetyki pozycji, delta przez punkty kontrolne akumulatorów (pula 1024, przerzedzana przy wyczerpaniu, krok podwajany; potem odtworzenie od najbliższego punktu), dokładnie. Odczyt jest wznawialny po `E_WOULD_BLOCK` w każdym punkcie
(bajty zostają w buforze pośrednim). Test: `make test-maktabasauti-dvs-stream` (16 plików: wejścia przewijalne/nieprzewijalne, 1- i 7-bajtowe odczyty, losowe `WOULD_BLOCK`, `WOULD_BLOCK` w każdym numerze wywołania, seek losowy i na granicach
bloków, obcięcia na każdej długości ze znanym i nieznanym rozmiarem, plik 9 MB z wyczerpaniem puli punktów, wrogie nagłówki; sprawdzone mutacją). Nie dotyczy: DTM (Digital Tracker) to format modułowy (próbki + wzorce), który z natury
wymaga całego pliku: zostaje opakowanym adapterem `NEEDS_FULL_BUFFER`.

**Moduły PCM (WAV, AIFF) i VOC: strumieniowe (od 2026-11-20).** `src/decoders/modern/maktabasauti_pcm.c` (`wav-pcm`, `aiff-pcm`, `au-pcm`; G.711 mu-law / A-law w WAV, AIFF-C i AU oraz surowy (`g711-ulaw-raw` / `g711-alaw-raw`, opcje `raw.rate`, `raw.channels`), ADPCM G.726 w WAV / AU / surowy (`g726-wav`, `g726-au`, `g726-raw`, opcje `raw.bits`, `raw.order`; `docs/G711.md`): `docs/G711.md`) i `src/decoders/retro/pc/maktabasauti_voc.c` (`creative-voc-pcm`), czysty C, bez wczytywania pliku (bufor 4 KiB;
test: generator ~100 MB bez rozmiaru, szczyt pamięci dekodera < 64 KiB). Nazwy kodeków, nazwy strumienia (`pcm` / `wav|aiff|voc`) i PCM dla poprawnych plików są IDENTYCZNE bit w bit z dawnymi adapterami (te same wyrażenia:
8 bit bez znaku `(v−128)/128`, pozostałe wartość ze znakiem / 2^(bity−1), AIFF z `sowt`, VOC 8/16 bit); stary adapter jest w testach wzorcem. AIFF-C `fl32` i `fl64` (Apple, IEEE 754, starszy bajt pierwszy; `sampleSize` dokładnie 32 albo 64) przechodzą bez dzielenia, NaN i Inf dają 0, w module i w starym adapterze. Wielkie `FL32` / `FL64` są odrzucane. AIFF-C `raw ` (cztery znaki, ze spacją; Apple `k8BitOffsetBinaryFormat`) to 8-bitowy offset-binary: 128 jest ciszą, skala `(v−128)/128`, `sampleSize` musi być 8. `twos`, `in24` i `in32` zostają odrzucone. **Nagłówek** jest czytany z prefiksu okna czytnika (`peek`, 512 B), więc
`E_WOULD_BLOCK` przy otwarciu jest wznawialny; gdy nagłówek jest dłuższy (duży chunk `LIST` przed danymi), moduł przechodzi chunk po chunku (seek albo odczyt z odrzuceniem; wtedy otwarcie z wejścia nieprzewijalnego nie jest
wznawialne). Kontrole nagłówka jak dawniej (rozmiary chunków, `fmt`, `align`, liczba kanałów, częstotliwość AIFF, `COMM`/`SSND`, bloki VOC); test porównawczy „macierz nagłówków” przechodzi po wartościach granicznych (kanały, bity,
częstotliwości, rozmiary danych, AIFF-C) i wymaga, by stary adapter i moduł przyjmowały dokładnie to samo (303 przyjęte pliki), a mutacje nagłówków wymagają, by wszystko, co przyjmuje stary adapter, przyjmował też moduł.
**WAV Extensible i RF64/BW64.** W `WAVE_FORMAT_EXTENSIBLE` pole `cbSize` musi obejmować co najmniej 22 bajty i mieścić się w sekcji `fmt `. W RF64/BW64 rozmiar `data` pochodzi z osobnego pola `ds64`. Dla pozostałych sekcji z rozmiarem `0xFFFFFFFF` dekoder przeszukuje całą tabelę `ds64` dwudzielnie po stabilnym sortowaniu według identyfikatora. Limit wynosi 65 536 wpisów, zgodnie z limitem liczby sekcji skanowanych w nagłówku. Większa tabela powoduje `E_UNSUPPORTED_FEATURE`. Pamięć robocza tabeli (32 bajty na wpis, najwyżej 2 MiB) jest zwalniana przed powrotem z otwierania pliku lub strumienia. Każde wystąpienie identyfikatora zużywa kolejny pasujący wpis. Brak takiego wpisu powoduje `E_UNSUPPORTED_FORMAT`.

**Różnice wynikające ze strumieniowania:** (1) plik ucięty: ramki sprzed ucięcia są wydawane, potem `E_TRUNCATED` (lepki; stary adapter odrzucał cały plik); (2) WAV: chunki za danymi nie są sprawdzane, gdy `fmt` jest przed danymi
(wejście przewijalne szuka `fmt` za danymi; nieprzewijalne = `E_NOT_SEEKABLE` bez zużycia wejścia); AIFF analogicznie dla `COMM` za `SSND`; (3) WAV zapisany strumieniowo (rozmiar RIFF 0 / `0xFFFFFFFF`, rozmiar `data` 0 / `0xFFFFFFFF`):
długość = reszta wejścia (znana, gdy znany rozmiar wejścia; inaczej `UNKNOWN_LENGTH`), niespójny rozmiar `data` przy prawdziwym RIFF jest odrzucany jak dawniej; chunk `fact` (niezerowa liczba ramek) skraca znaną długość, a gdy długość `data` jest nieznana, sam ją ustala (zero, `fact` krótszy niż 4 bajty i `fact` dłuższy niż dane nie wydłużają; `fact` za `data` nie jest czytany); RF64 i BW64 wymagają `ds64` i biorą z niego 64-bitowe rozmiary tam, gdzie pole ma `0xFFFFFFFF` (`sampleCount` jest limitem jak `fact`, krótszy wygrywa; kontener zostaje `wav`); zwykły RIFF `0` / `0xFFFFFFFF` bez `ds64` zostaje zapisem strumieniowym; (4) **WAV IEEE float 32/64 bit** (format 3, także `WAVE_FORMAT_EXTENSIBLE`; NaN/Inf → 0)
jest dekodowany (dawny adapter odrzucał te pliki stałą kontrolą `format == 1`; jego stary kod odczytu float był nieosiągalny); (5) VOC: dwa tryby (od 2027-01-02 także A-law i µ-law w bloku 9, kodeki 6 i 7). Wejście **przewijalne** buduje przy otwarciu indeks czesci z nagłówków blokow
(do 16384, jak dawniej; więcej = `E_UNSUPPORTED_FEATURE`), zna długość i przewija dokładnie. Wejście **nieprzewijalne** dekoduje bloki po kolei, długość jest nieznana, nie ma limitu części, a błąd w bloku za już wydanymi ramkami
(powtórzenie na wejściu nieprzewijalnym / nieznany kodek / inna częstotliwość; Creative ADPCM i powtórzenia są odtwarzane od 2027-01-02) wychodzi po tych ramkach (stary adapter odrzucał cały plik); blok 8 bez bloku danych na końcu jest przyjmowany (stary adapter odrzucał plik). Błędy VOC: `E_UNSUPPORTED_FEATURE`
(powtórzenia 6/7, ADPCM, nieznane bloki, zmiana częstotliwości/kanałów), `E_CORRUPT_DATA` (niespójne długości).
Testy: `make test-maktabasauti-pcm-stream` i `make test-maktabasauti-voc-stream` (wejścia przewijalne/nieprzewijalne, 1- i 7-bajtowe odczyty, losowe `WOULD_BLOCK`, `WOULD_BLOCK` w każdym numerze wywołania i przy otwarciu,
seek dokładny, obcięcia na każdej długości (VOC: z niezależnym modelem granic bloków), nagłówki graniczne, mutacje nagłówków, wrogie nagłówki, pamięć). Oba w CI.
**AAC Scalable w MP4 i fMP4 (2026-12-25).** Moduł `aac-mp4` zwraca
`codec_profile = "Scalable"` dla obsługiwanej pojedynczej warstwy AAC
(AOT 6 bez dodatkowego rdzenia, mono lub stereo, 960 lub 1024 próbki).
Wejście bez przewijania wymaga `moov` przed danymi. Po otwarciu można
ponawiać odczyt po `MAKTABASAUTI_E_WOULD_BLOCK`. W tym trybie seek
zwraca `MAKTABASAUTI_E_NOT_SEEKABLE`. Obsługa AOT 20 i składania
warstw zależnych MP4 pozostaje otwarta.

**AAC-LD i AAC-ELD w MP4 i LOAS (od 2026-11-20).** Kodeki `aac-mp4` i `aac-loas` dekodują także jednostki dostępu AAC-LD (AOT 23) i AAC-ELD (AOT 39) bez SBR i bez narzędzi odporności (mono i stereo, 48–22,05 kHz, ramki 512 albo 480): opis strumienia ma `codec_profile` `LD` / `ELD`, a wszystkie własności silnika (wejście nieprzewijalne, `E_WOULD_BLOCK`, seek dokładny, punkty kontrolne, gapless z `elst` / iTunSMPB, `E_FORMAT_CHANGED`) działają bez zmian. Zgodność z FFmpeg: 139 dB, długość i opóźnienie identyczne. ELD z SBR i konfiguracje wielokanałowe dają `E_UNSUPPORTED_FEATURE` / `E_UNSUPPORTED_FORMAT` (jak dawniej). Szczegóły: `docs/AAC_FAMILY_ASM.md` SBR-100; test `make test-aac-er` i fixtury `tests/data/{ld,eld}_{st,mono}.m4a`.

**AAC-LC z ramkami 960 próbek w MP4 i LOAS (od 2026-11-20).** Kodeki `aac-mp4` i `aac-loas` dekodują AAC-LC z `frameLengthFlag = 1` (960 linii widma na ramkę, osiem krótkich okien po 120; DAB+, DRM i niektóre tory nadawcze), mono i stereo, wszystkie 13 częstotliwości z tablicy `sampling_frequency_index`. Opis strumienia ma `codec_profile` `LC`, długość wynika z 960 próbek na jednostkę dostępu, a pozostałe własności silnika (wejście nieprzewijalne, `E_WOULD_BLOCK`, seek dokładny, gapless, `E_FORMAT_CHANGED`) działają bez zmian. Ramka 960 NIE istnieje w ADTS (nagłówek ADTS nie niesie flagi długości ramki), więc ADTS i ADIF są dekodowane wyłącznie jako 1024. HE-AAC z ramką 960: jednostka z danymi SBR daje `E_UNSUPPORTED_FEATURE` (nie jest dekodowana jako 1024), konfiguracje wielokanałowe `E_UNSUPPORTED_FORMAT` (jak dla LD/ELD). Zgodność: FFmpeg 136–139 dB (długość i opóźnienie identyczne), FDK AAC 86–92 dB (arytmetyka stałoprzecinkowa). Szczegóły: `docs/AAC_FAMILY_ASM.md` SBR-101; test `make test-aac-lc960`, fixtury `tests/data/lc960_*.{m4a,loas}` (generator własny, `tests/data/make_lc960_fixtures.sh`).

**AAC Main (od 2026-11-21).** Kodeki `aac-adts`, `aac-mp4` i `aac-loas` dekodują AAC Main (AOT 1, w ADTS `profile = 0`) z predykcją wsteczną: mono i stereo, indeksy częstotliwości 0..11, ramki 1024. `codec_profile` = `Main`; wszystkie własności silnika (wejście nieprzewijalne, `E_WOULD_BLOCK`, seek dokładny przez punkty kontrolne, które niosą stan predyktorów, gapless, `E_FORMAT_CHANGED`) działają bez zmian. Od 2026-11-21 także Main wielokanałowy (konfiguracje 3..7), Main z 960 liniami (mono / stereo), ADTS z kontrolą błędów (CRC-16) i ADIF. Poza zakresem (`E_UNSUPPORTED_FEATURE` / `E_UNSUPPORTED_FORMAT`): 7350 Hz, SBR w jednostkach, konfiguracja 0 (PCE), CRC dla więcej niż dwóch kanałów. Zgodność: FFmpeg 138 dB na strumieniach o stałym `max_sfb` (przy zmiennym FFmpeg ma własny błąd flag predykcji), FAAD2 135 dB. Szczegóły: `docs/AAC_FAMILY_ASM.md` SBR-102; test `make test-aac-main`, fixtury `tests/data/main_*`.

**AAC LTP (od 2026-11-21).** Kodeki `aac-adts`, `aac-mp4` i `aac-loas` dekodują AAC LTP (AOT 4, w ADTS `profile = 3`) z predykcją długoterminową: mono i stereo, wszystkie 13 częstotliwości, ramki 1024. `codec_profile` = `LTP`; stan predykcji (trzy bloki czasowe na kanał) jest częścią stanu dekodera, więc seek dokładny (punkty kontrolne), wejście nieprzewijalne, `E_WOULD_BLOCK`, gapless i `E_FORMAT_CHANGED` działają bez zmian. Od 2026-11-21 także LTP wielokanałowy (3..7), ADTS z kontrolą błędów i ADIF. Poza zakresem: LTP z 960 liniami (żaden dekoder tego nie ma), SBR w jednostkach, CRC dla więcej niż dwóch kanałów. ER AAC LC / LTP (AOT 17 / 19, bez narzędzi odporności) w MP4 i LOAS: `codec_profile` `ER-LC` / `ER-LTP`, mono, stereo i wielokanałowo; ER LTP stereo nie ma niezależnego dekodera (patrz SBR-104). Zgodność: FFmpeg 134–138 dB (FDK nie dekoduje LTP, FAAD2 ma zgrubny bufor: 58–73 dB). Szczegóły: `docs/AAC_FAMILY_ASM.md` SBR-103; test `make test-aac-ltp`, fixtury `tests/data/ltp_*`; ER: `docs/AAC_FAMILY_ASM.md` SBR-104, test `make test-aac-er-syntax`.

Tagi SAP `sap.time.status` (`valid`, `invalid`, `absent`),
`sap.time.duration_ms` i `sap.time.loop` opisują deklarację TIME wybranego
utworu. Dwa ostatnie są dostępne tylko przy poprawnym TIME; zero jest
prawidłowym czasem, a LOOP to znacznik metadanych. Dla SAP R czas pozostaje
informacyjny — długość PCM wynika z danych rejestrów.

Od 2026-12-10 tagi `sap.subsong.N.time.status`,
`sap.subsong.N.time.duration_ms` i `sap.subsong.N.time.loop` udostępniają
te same pola dla dowolnego podutworu N (numeracja od zera), bez zmiany
wybranego utworu, pozycji ani stanu odtwarzania. Odczyt nie alokuje pamięci
ani nie uruchamia INIT/preflightu kolejnego utworu. N spoza SONGS, błędna
nazwa pola oraz czas/pętla przy niepoprawnym lub brakującym TIME zwracają
`E_OUT_OF_RANGE`. Status pozostaje dostępny także dla `invalid` i `absent`.
SAP R ma tylko indeks 0. Nazwy tagów nie rozróżniają wielkości liter.

Od 2026-12-17 SAP B/C/D/S/R rozpoznają również czas w sekundach
bez dwukropka, np. `TIME 0.025` i `TIME 99.9 LOOP`. Część całkowita
ma jedną lub dwie cyfry. Ułamek po kropce ma od jednej do trzech cyfr.
W zapisie z dwukropkiem sekundy nadal mieszczą się w zakresie 00–59.
Spacje i tabulatory między kluczem a wartością oraz na końcu wiersza
są pomijane. Spacje w cudzysłowach pozostają częścią tekstu.
Dla B/C/D/S wybrany TIME może wyznaczać koniec odtwarzania.
Dla SAP R czas pozostaje metadanymi, a długość wynika z liczby ramek rejestrów.

Od 2026-12-18 profil odtwarzania SAP B/C dopuszcza `SKCTL=$23`, tak jak
dotychczas D/S: zegary audio działają w istniejącym modelu bez urządzenia
SIO. Zachowuje surową wartość i licznik takich zapisów, również przez
lustra rejestru i na drugim POKEY. Nie dodaje transmisji szeregowej ani
serial IRQ. B/C nadal odrzucają nieobsługiwane bity IRQEN, a zwykła maszyna
poza profilem SAP zachowuje dotychczasowe ograniczenia SKCTL.

SAP udostępnia `sap.scheduler=format|standard|frame-restart|service-stack|auto`
(domyślnie `format`, wartości bez rozróżniania wielkości liter).
`format` wybiera `service-stack` dla D z PLAYER. Dla B sprawdza pierwsze
wywołanie PLAYER na kopii stanu i wybiera `frame-restart`, gdy wywołanie
wyczerpie budżet. Pozostałe B, C, S i D bez PLAYER używają `standard`.
Typ R odtwarza rejestry (`none`). Tryb `format` nie wymaga TIME.
`auto` wykonuje przy
otwarciu synchroniczny przebieg sprawdzający cały zadeklarowany TIME, bez
publikowania PCM. `sap.preflight_limit_ms=0..4294967295`, domyślnie 600000,
ogranicza czas utworu dopuszczony do każdego z maksymalnie dwóch przebiegów;
nie jest limitem czasu ściennego. W `auto` B/C/D/S wymagają poprawnego TIME w tym
limicie, inaczej otwarcie zwraca `E_UNSUPPORTED_FEATURE`. Poprawne TIME 0
jest dozwolone. SAP R pomija sprawdzanie schedulera i limit preflightu.
W `auto` SAP-D z PLAYER wybiera instrukcyjny `service-stack`, z jednym
pełnym preflightem i bez próby ukrywania błędu przez inny model.
W `auto` dla B wyczerpanie budżetu PLAYER uruchamia próbę `frame-restart`.
Po udanym przebiegu `standard` dodatkowa próba następuje również wtedy,
gdy co najmniej dwa wywołania PLAYER pominęły każde co najmniej dwa terminy.
Ostatniego interwału zakończonego przez TIME nie wliczamy. Jeśli dodatkowa
próba zgłosi błąd wykonania, pozostaje wcześniej sprawdzony `standard`.
Błędy INIT, JAM i I/O w pierwszym przebiegu pozostają błędami.
Tryb jest stały przy odczycie, przewijaniu, resecie i powtarzaniu.
Tag `sap.scheduler.selected` podaje `standard`, `frame-restart`,
`service-stack` lub `none`
(dla R), również przy ręcznie wybranym trybie. Domyślne otwieranie nie
wykonuje preflightu. Wszystkie wymagane alokacje, także stan tymczasowy,
korzystają z hosta; błąd pamięci daje `E_NO_MEMORY`.

`service-stack` jest eksperymentalnym modelem tylko dla SAP-D
z PLAYER. Inne typy i D bez PLAYER zwracają `E_UNSUPPORTED_FEATURE`.
Jawne ustawienie nie wymaga preflightu ani poprawnego TIME; bez TIME długość jest nieznana,
a poprawne TIME, także 0, korzysta z istniejącego deklarowanego EOF.
Tryb wykonuje instrukcje wrappera zachowującego rejestry/znaczniki przez
rzeczywisty stos 6502. Zachowuje odziedziczony I i żywy stan niedokończonej
obsługi; kolejny termin może dodać następną ramkę. Zaakceptowane IRQ jest
obsługiwane przed przechwyceniem kontekstu. Zasoby pozostają własnością
strumienia; ten sam model obowiązuje przy seek, reset i `loop=on`
(powtórzenie całego utworu, nie wykrywanie natywnej pętli).
Jawne `service-stack` pomija preflight, a `auto` wybiera ten sam model
dla D z PLAYER dopiero po pełnym sprawdzeniu TIME. Pozostałe typy zachowują
dotychczasowe reguły. Prywatny cache wyboru zachowuje również flagę modelu.
Nie zmienia to struktur ani numeru publicznego ABI MaktabaSauti.

Model stosu jest zgodny z obserwowanym ABI usługi ASAP, lecz pozostawia
natywne czasowanie instrukcji, refresh, IRQ i renderer POKEY Sauti.
Nie jest deklaracją zgodności PCM ani pełnego planera zdarzeń ASAP.
Pełne TIME sprawdza granicę wyjścia zadeklarowaną przez metadane,
nie naturalny koniec. [Odbiór domyślnego format](ATARI8_SAP_FORMAT_DEFAULT.md)
opisuje zakres i ograniczenia zmiany polityki SDK. Prywatne natywne API
z jawnym argumentem bool zachowują poprzednie zachowanie.

Tagi RMT `rmt.subsong.selected` i `rmt.subsong.start_line` podają wybrany
numer utworu i faktyczny wiersz startowy. Samo `rmt.start_line` ustala tylko
wiersz; bez jawnego powiązania numer utworu zwraca `E_OUT_OF_RANGE`.
Uwzględniane są jawne mapy i domyślny wybór v2 oraz pomijanie cichego wstępu.
Wyliczanie subsongów RMT dopuszcza teraz sekwencje dłuższe niż 256 wierszy:
indeksy startowe pozostają w zakresie 0–255, lecz odtwarzanie i śledzenie
osiągalnych pozycji mogą wyjść poza ten zakres. Działają count/start_line,
wybór subsongu i powiązane seek/reset dla takich modułów. Sam układ danych
nadal nie określa w pełni granic sekwencji; współdzielone dane mogą czynić
wnioskowanie o wejściach niejednoznacznym.

LZSS POKEY i VGM POKEY udostępniają także `lzss.seek_limit_seconds` oraz
`vgm.seek_limit_seconds` (0–4294967295). Zachowują domyślne 600 sekund,
wartość 0 pozwala na reset. Limit dotyczy absolutnego celu seeku, pozostaje
po resecie i nie ogranicza zwykłego odtwarzania; odrzucony cel zwraca
`E_OUT_OF_RANGE` bez blokowania dalszego PCM. LZSS stosuje tę opcję przez
swój backend SAP, bez przekazywania opcji schedulera ani subsongów SAP.

SAP rozróżnia brak pamięci (`E_NO_MEMORY`) od awarii wykonywanego programu
(`E_CORRUPT_DATA`). Nieudana alokacja opcjonalnej migawki nie zmienia kodu
późniejszego błędu programu. Nieudana alokacja wymaganej kopii przy seeku
zachowuje stan strumienia; host stosuje do `E_NO_MEMORY` standardową obsługę
błędu do czasu udanego seeku lub resetu.

Dla SAP z `loop=on` seek działa na całej osi powtórzeń: pozycja docelowa
jest przeliczana na miejsce wewnątrz wybranego utworu, a `actual` i `tell`
zachowują pozycję absolutną. Każde powtórzenie restartuje cały wybrany utwór
ze świeżym stanem maszyny i PCM. Limit seeku nadal dotyczy celu absolutnego,
a reset wraca do zera tej osi. RMT przy `loop=on` kontynuuje stan playera
i POKEY przez kolejne pętle; dokładny seek odtwarza tę samą ciągłą ewolucję.

Reset RMT odbudowuje stan początkowy również po błędzie przed pierwszą
ramką PCM: zerowa pozycja nie oznacza, że player nie wykonał jeszcze ticków.
Zachowywane są ustawienia strojenia, FASTPLAY i czasowania zapisów. Reset SAP
odtwarza także pamięć programu, w tym kod zmieniony przez sam odtwarzacz.

SAP i RMT udostępniają opcje `sap.seek_limit_seconds` oraz
`rmt.seek_limit_seconds`: całkowitą maksymalną pozycję seeku w sekundach
(0–4294967295), przeliczaną według wybranej częstotliwości PCM. Wartość 0
pozwala wyłącznie na reset. Limit dotyczy pozycji docelowej od początku,
także przy dostępnej migawce; nie ogranicza zwykłego odtwarzania i nie
zmienia długości utworu. SAP zachowuje domyślne 600 sekund, RMT domyślnie
pozostaje bez dodatkowego limitu. Można więc jawnie podnieść limit SAP dla
długich utworów lub ograniczyć seek RMT. Przekroczenie limitu zwraca
`E_OUT_OF_RANGE` bez blokowania dalszego odczytu przez hosta. Bez powtarzania wyjście poza
znaną długość ma pierwszeństwo i zwraca ten sam kod. Odrzucony cel zachowuje
pozycję, EOF i dalszy PCM; reset nadal działa.

**RMT Atari 8-bit (eksperymentalny).** Kodek `atari-rmt-experimental` obsługuje moduły RMT4/RMT8 v0 i v1, z pełnym buforem wejściowym i dokładnym przewijaniem przez odtwarzanie. Domyślnie używa PAL, 48000 Hz i jednego cyklu sekwencera. Obsługuje prędkości instrumentów 1–8; dla 5–8 zgodność z historycznymi playerami zależy od ich harmonogramu wywołań. Opcje: `sample_rate` lub `rmt.sample_rate` (8000–192000 Hz; wspólna opcja ma pierwszeństwo), `rmt.clock=pal|ntsc`, `rmt.start_line=0..255`, `rmt.loops=0..1000000|infinite`. `rmt.loops` ma pierwszeństwo przed wspólnym `loop=on|off`; `on` oznacza odtwarzanie bez limitu. Opcjonalne nazwy są dostępne jako tagi `title` i `instrument.N` (numeracja od zera). Formaty v0 i v1 nie określają kodowania nazw: domyślnie wymagany jest UTF-8; `rmt.text_encoding=latin1|atascii` pozwala wybrać interpretację. ATASCII obsługuje litery i glify graficzne; kody sterujące zwracają `E_UNSUPPORTED_FEATURE`. Limit cyklu nie obejmuje wybrzmiewania i nie gwarantuje powtórzenia PCM. Strojenie i część efektów są nadal przybliżone lub nieobsługiwane; szczegóły i testy: `src/decoders/retro/atari8/README.md`.

**LZSS POKEY według rozszerzenia.** Kodeki `lz8`, `lz12` i `lz16` otwierają
pliki `.lz8`, `.lz12` i `.lz16` bez opcji. Sam strumień nie ma sygnatury; tak
nazywają swoje dane przykłady w odtwarzaczach dołączonych do kompresora
`lzss-sap` (opcje `-8`, `-2`, `-6`). Domyślny jest PAL i zapis raz na klatkę.
Wersja `current` lub `legacy` (`-x`) jest rozpoznawana przez próbne
zdekodowanie, bo prawdziwy plik czytany w złej wersji zawodzi już na początku.
Bardzo krótki strumień może pasować do obu; wtedy obowiązuje `current`,
a wybór daje `lzss.version`. Na przewijalnym wejściu `total_frames` podaje
dokładną długość (koszt: jedno przejście przez plik bez renderowania).
Plik zrobiony z `-e` nie zapisuje swojego końca i nadal wymaga `lzss.frames`.
Pozostałe opcje działają jak w kodekach poniżej; domyślny limit to 1000000
ramek rejestrów i 3600 sekund przewijania.

**LZSS z programu VUPlayer, także stereo (2026-12-25).** Kodek `lzss` otwiera
pliki `.lzss`; to samo rozpoznaje `lz16`. Od `lzss-sap -6` różni je tylko
początek: trzy bajty nagłówka (18 bitów pominiętych rejestrów, prędkość 1–8,
NTSC, stereo), a po nich wartość początkowa każdego rejestru. Dane jednego
układu POKEY mają 9 rejestrów, dwóch 18; przy dwóch wyjście jest stereo.
Zegar i prędkość pochodzą z nagłówka: ekran dzieli się na tyle równych części,
ile wynosi prędkość. `lzss.clock` i `lzss.fastplay` mają pierwszeństwo.

Wczesne pliki VUPlayera nie zapisują tych flag. Drugi układ poznaje się wtedy
po bitach pominięć 9–17, a gdy i one są zerami, po próbnym zdekodowaniu;
zegarem jest PAL, a prędkością 1. Wybór ręczny: `lzss.version=vuplayer`
(także w `lzss-pokey-stream-experimental`) i `lzss.pokeys=1|2`. Buforowany
kodek `lzss-pokey-experimental` tego wariantu nie zna.

Sprawdzone na 240 publicznych plikach: 239 daje się odczytać, a jeden jest
ucięty. 12 plików ma obok siebie nieskompresowany zapis `.sapr`; po
uwzględnieniu uproszczeń niesłyszalnych rejestrów, które robi kompresor,
wszystkie zgadzają się bajt w bajt. Dźwięku nie porównano z oryginalnym
odtwarzaczem. Pliki nie są w repozytorium; test na własnej kopii:
`LZSS_VUPLAYER_DIR=katalog make test-atari8-lzss`.

**LZSS POKEY (eksperymentalny).** Wymaga jawnego `params.codec="lzss-pokey-experimental"` oraz opcji `lzss.profile=lzss8|lzss12|lzss16` i `lzss.clock=pal|ntsc` (małe litery). Jest w domyślnym rejestrze, ale sonda zawsze zwraca zero: rozszerzenie pliku nie uruchamia automatycznego wykrywania. Obsługiwane są aktualne profile mono `lzss-sap -8`, `-2` i `-6`; starszy wariant `-x` wybiera się przez `lzss.version=legacy`, a domyślną wersję przez `lzss.version=current`. Strumienie z zakończeniem `-e` wymagają jawnej, dokładnej liczby ramek rejestrów `lzss.frames`. Opcje: `sample_rate` lub `lzss.sample_rate` (8000–192000 Hz, wspólna ma pierwszeństwo), `lzss.fastplay=1..32767` (liczba linii na ramkę rejestrów; domyślnie PAL 312, NTSC 262), `lzss.frame_limit=1..1000000` (domyślnie 30000 ramek rejestrów), `lzss.frames=1..frame_limit` (dokładna liczba ramek rejestrów, opcjonalna) i `loop=on|off` (domyślnie `off`). Przekroczenie limitu wejścia 8 MiB lub liczby ramek daje `E_UNSUPPORTED_FEATURE`; uszkodzone tokeny dają `E_CORRUPT_DATA`. Brak parametrów obowiązkowych i nieprawidłowe wartości opcji dają `E_INVALID_ARGUMENT`, nieobsługiwany profil — `E_UNSUPPORTED_FEATURE`.

Jeżeli podano `lzss.frames`, koniec musi przypaść po zużyciu wszystkich bajtów i zakończeniu wszystkich kopii; błędna liczba może jednak być nieodróżnialna od innego poprawnego strumienia bez sumy kontrolnej. Otwarcie LZSS nadal wymaga pełnego skompresowanego wejścia i jednego przebiegu walidacji/wyliczenia długości. Od 2026-12-10 nie tworzy obrazu rozpakowanych rejestrów: adapter zachowuje własną kopię skompresowanych bajtów, historię LZSS i wspólny renderer SAP-R, a ramki rozpakowuje na żądanie podczas odtwarzania. Pamięć adaptera wynosi O(rozmiar wejścia), bez bufora 9×liczba ramek i bez jego kopii. Nie jest to jeszcze przyrostowy odczyt skompresowanego wejścia z sieci; flaga `NEEDS_FULL_BUFFER` pozostaje. Seek do przodu kontynuuje bieżący stan, do tyłu odtwarza od początku; nowa ścieżka nie ma punktów kontrolnych starego mostu SAP-R. Reset i powtarzanie odtwarzają stan LZSS, POKEY i integratora bez nowych alokacji. Długość wynika z rozpakowanych danych; przy `loop=on` jest nieznana. Seek zachowuje limit pracy SAP, domyślnie 600 sekund PCM od początku. Format nie ma metadanych ani sumy kontrolnej; poprawne rozpakowanie nie potwierdza profilu, zegara ani kompletności wszystkich uciętych plików. Test adaptera i hosta: `make test-atari8-lzss`; domyślny rejestr: `make test-maktabasauti-lzss`.

**Niestandardowe LZSS POKEY (eksperymentalny, 2026-12-17).**
Jawny `params.codec="lzss-pokey-custom-experimental"` wybiera nowy adapter
strumieniowy w domyślnym rejestrze. Wymaga `lzss.offset_bits=0..12`,
`lzss.length_bits=2..16`, `lzss.min_match=1..16` oraz `lzss.clock=pal|ntsc`.
Suma szerokości musi wynosić najwyżej 16; szerokość tokenu jest zaokrąglana
w górę do 8, 12 lub 16 bitów. W gałęzi 12-bitowej offset musi mieć najwyżej
8 bitów: większa wartość prowadzi do niezdefiniowanego przesunięcia w
oryginalnym kompresorze. To 114 odwracalnych układów, każdy z 16 wartościami
minimum. Opcjonalne `lzss.profile` przyjmuje wyłącznie `custom`.
Format pozostaje mono; brak sygnatury oznacza brak automatycznego wykrywania.
Nie zmieniono zachowania istniejących kodeków presetowych.

Pozostałe opcje odpowiadają `lzss-pokey-stream-experimental`:
`lzss.version=current|legacy`, `sample_rate`/`lzss.sample_rate`,
`lzss.fastplay`, `lzss.frame_limit`, `lzss.frames`,
`lzss.seek_limit_seconds` i `loop`. Limity wejścia to 8 MiB i najwyżej
milion ramek rejestrów; domyślnie 30000. Bez `lzss.frames` długość jest
nieznana, a niejednoznaczne zakończenie `-e` z trwającymi kopiami jest
odrzucane. Dokładna liczba ramek wymaga zgodności końca danych i kopii.
Przekroczenie budżetu nie jest EOF. Otwarcie nie waliduje całego wejścia.

Okno historii ma `2^offset_bits` bajtów na rejestr, najwyżej 4096; dopasowanie
może mieć do 65551 bajtów. Adapter wykonuje jedną alokację: stan sterujący
plus `9*okno` dla wejścia nieprzewijalnego lub `18*okno` dla przewijalnego.
Na sprawdzonym x86-64 prefiks ma 2240 bajtów, więc maksima wynoszą
39104/75968 bajtów. Bufory ogólnego czytnika SDK są dodatkowe. Adapter ma
21-bajtowy bufor odczytu, bez kopii pełnego wejścia i rozpakowanego utworu.
Drugi bank historii zapewnia rollback seek; nieudane przywrócenie fizycznej
pozycji czytnika blokuje odtwarzanie błędem I/O. `WOULD_BLOCK` podczas read
pozwala wznowić odczyt. Zgodnie z istniejącym kontraktem SDK błąd seek,
w tym `WOULD_BLOCK`, wymaga udanego seek/reset przed kolejnym read.
Seek/reset/loop wymagają przewijalnego wejścia. Testy:
`make test-atari8-lzss` i `make test-maktabasauti-lzss-custom`;
`LZSS_SAP_ENCODER=/path/to/lzss` dołącza porównania z oryginalnym producentem.

**VGM POKEY (eksperymentalny).** `vgm-pokey-experimental` jest w domyślnym rejestrze i automatycznie rozpoznaje nagłówek `Vgm ` z zegarem POKEY oraz jego opakowanie gzip (`.vgz`). Sam nagłówek gzip daje tylko niski priorytet kandydata; zawartość jest sprawdzana przy otwarciu, a gzip bez VGM POKEY zwraca `E_UNSUPPORTED_FORMAT`. Obsługuje VGM 1.61/1.70/1.71 z jednym lub dwoma POKEY: polecenia `0xBB`, pauzy `0x61/62/63/70..7f` i koniec `0x66`. Dekoder obsługuje też NOP `0x00` i pomija zarezerwowane polecenia o znanej długości. Nieużywane bloki danych `0x67 0x66` są pomijane po sprawdzeniu znacznika i granic 31-bitowej długości; bit 31 oznacza wybór chipa, nie rozmiar. Payload pozostaje nieinterpretowany, nie jest alokowany ani wykonywany. Pozostałe chipy, DAC i polecenia korzystające z banków danych są poza zakresem. Pole korekty głośności `0x7C` jest obsługiwane: skala `2^(m/32)` dla `m=-63..192`, z wymaganym specjalnym mapowaniem `-63` na `-64` (minimum 0,25; maksimum 64). Korekta działa po integracji i filtrze DC, przed zaokrągleniem i obcięciem do S16; nie zmienia stanu POKEY, czasowania ani długości. Domyślnie odtwarzanie jest jednokrotne. `vgm.loops=0..1000000` wybiera liczbę dodatkowych przebiegów natywnej pętli (intro tylko raz); długość zawiera powtórzenia. Punkt pętli musi być granicą polecenia, a odcinek musi zawierać czas oczekiwania. Stan POKEY i miksera jest zachowywany. Brak pętli przy żądanym powtarzaniu daje `E_UNSUPPORTED_FEATURE`. `loop=on` lub `vgm.loops=infinite` odtwarza poprawną pętlę bez końca i zgłasza nieznaną długość; jawne `vgm.loops` ma pierwszeństwo przed `loop`. Tagi GD3 v1.00 są dostępne jako `title`, `album`, `system`, `artist`/`author`, `date`, `comment` oraz `vgm.gd3.creator`; pola w obu językach są dostępne pod `vgm.gd3.title.en|original`, `vgm.gd3.game.en|original`, `vgm.gd3.system.en|original` i `vgm.gd3.artist.en|original`, a pozostałe pod `vgm.gd3.date|creator|notes`. Ogólne nazwy używają pola angielskiego, a gdy jest puste — oryginalnego. Uszkodzone GD3 zwraca `E_CORRUPT_DATA` przy odczycie tagu, nie blokując odtwarzania; nieobsługiwana wersja GD3 zwraca `E_UNSUPPORTED_FEATURE`. Zegar jest pobierany z pliku (192000–20000000 Hz); nie trzeba podawać `vgm.clock`. Obsługiwane opcje: `sample_rate` lub `vgm.sample_rate`, 8000–192000 Hz, domyślnie 48000; wspólna opcja ma pierwszeństwo. Wynik to mono S16 dla jednego POKEY lub przeplatane stereo S16 dla dwóch. Działają dokładny seek i reset przez ponowne odtwarzanie. Otwarcie buforuje własną kopię wejścia i waliduje wszystkie polecenia. VGZ jest rozpakowywany przed parsowaniem; zachowuje GD3, mono/stereo, pętle i seek/reset VGM. Własny DEFLATE/gzip nie wymaga zlib: obsługuje bloki stored/fixed/dynamic, opcjonalne pola nagłówka i połączone człony, sprawdza FHCRC, CRC32 i ISIZE. Odrzuca bajty poza członami gzip; ucięte gzip daje `E_TRUNCATED`, błędna suma lub struktura `E_CORRUPT_DATA`. Otwarcie wykonuje dwa przebiegi z oknem 32 KiB i zachowuje pełny rozpakowany obraz; nie jest to strumieniowy odczyt wejścia. Limity: osobno 8 MiB wejścia skompresowanego i sumy rozpakowanych członów, 8 MiB zwykłego VGM, 2 mln poleceń i godzina pauz dla wejścia oraz skończonych powtórzeń; dla nieskończonego odtwarzania stosowane są do pierwszego przebiegu, a seek domyślnie sięga 600 sekund PCM od początku. Limity i nieobsługiwane funkcje dają `E_UNSUPPORTED_FEATURE`, nieprawidłowe dane `E_CORRUPT_DATA`, błędne opcje `E_INVALID_ARGUMENT`. Testy: `make test-atari8-vgm`, `make test-maktabasauti-vgm`; wspólna bramka pięciu rodzin: `make test-atari8-pokey-formats`.

Od 2026-12-17 `get_tag` dla VGM i VGZ udostępnia liczby dziesiętne
niezależnie od GD3 i wybranego trybu powtarzania. Jednostką czasu jest
1/44100 s, niezależnie od częstotliwości wyjściowego PCM.

| Tag | Znaczenie |
| --- | --- |
| `vgm.total_ticks` | Czas pierwszego przebiegu wyliczony z poleceń, razem ze wstępem |
| `vgm.loop.start_ticks` | Czas od początku do punktu pętli |
| `vgm.loop.length_ticks` | Czas jednego przebiegu od punktu pętli do końca |
| `vgm.loop.base` | Loop Base jako liczba ze znakiem od −128 do 127 |
| `vgm.loop.modifier` | Loop Modifier w szesnastych częściach, z domyślnym 16 dla bajtu 0 |

Bez punktu pętli pola `vgm.loop.*` zwracają `E_OUT_OF_RANGE`.
Pola Base i Modifier opisują zalecenia pliku. Jawne `vgm.loops` nadal
określa dokładną liczbę dodatkowych powtórzeń. Odczyt tagu nie zmienia
pozycji odtwarzania i nie wymaga dodatkowej alokacji adaptera.

Dwa POKEY w VGM oznacza bit 30 zegara w nagłówku; bit 7 pierwszego
parametru `0xBB` wybiera drugi układ. Domyślnie oba układy używają tego samego zegara.
Dodatkowy nagłówek VGM 1.70/1.71 może ustawić osobny zegar drugiego
POKEY i głośność obu układów. Sauti kieruje pierwszy układ na lewy kanał PCM, drugi
na prawy — to polityka odtwarzania Atari w Sauti, nie panorama zadeklarowana
przez format VGM. Drugi POKEY bez flagi nagłówka jest nieobsługiwany,
a adresy rejestrów poza 0..15 są błędne. Bit 31 zegara pozostaje nieobsługiwany. Pętle zachowują
stan obu układów; seek/reset odtwarzają oba kanały i ustawienia pętli.
Zapis wyłącznie do drugiego POKEY daje stereo z ciszą na lewym kanale.

**CMC Chaos Music Composer.** Kodeki `cmc`, `cm3`, `cms`, `cmr` i `dmc`
otwierają plik bez opcji: odmianę wybiera rozszerzenie, a dla `.cmc` stereo
wykrywane jest z danych. Bez nazwy pliku moduł z tytułem edytora rozpoznaje
`atari-cmc-experimental`, a odmianę CM3, CMR lub DMC podaje się wtedy opcją
`cmc.variant`. Domyślnie: PAL, 48000 Hz, jedno przejście utworu, dokładne
`total_frames`. Opcje: `cmc.variant=auto|cmc|cm3|cms|cmr|dmc`, `cmc.subsong`,
`cmc.loops=0..1000`, `loop=on|off`, `cmc.clock=pal|ntsc`,
`cmc.fastplay=20..1000` (linie między wywołaniami), `sample_rate`
i `cmc.seek_limit_seconds` (3600, w `atari-cmc-experimental` 600). Tagi:
`cmc.songs`, `cmc.subsong`, `cmc.calls`, `cmc.loop.calls`, `cmc.variant`.
Format i zakres sprawdzenia: [ATARI8_CMC_FORMAT.md](ATARI8_CMC_FORMAT.md).

**MPT/MPD Atari Music ProTracker bez opcji.** Kodeki `mpt` i `mpd` z domyślnego
rejestru otwierają zwykły plik bez żadnych parametrów: adresy i wysokości
dźwięków oryginalnego drivera MPT 2.4, PAL, nieliniowy mikser POKEY i koniec
utworu na ścieżce 0. Dane modułu nie mówią, czy to MPT, czy MPD (podwójna
prędkość PLAY), dlatego decyduje rozszerzenie pliku; bez niego wybierany jest
`mpt`. Pliki `.md1` i `.md2` otwierają kodeki `md1` i `md2`, opisane niżej.

Utwór zapętlony kończy się po jednym przejściu, czyli gdy ścieżka 0 wraca na
już słyszaną pozycję, a `total_frames` podaje tę długość. `mpt.loops=1..1000`
wybiera liczbę przejść, `loop=on` gra bez końca (długość nieznana; obu opcji
nie można łączyć). Tag `mpt.loop.calls` podaje długość pętli w wywołaniach
PLAY, a 0 oznacza utwór bez pętli. Opcje z tabeli poniżej działają także tutaj;
inne są tylko wartości domyślne: `mpt.end=track0`, `mpt.call_limit=200000`
i `mpt.seek_limit_seconds=3600`. Wskaźnik do instrumentu spoza pliku oznacza
brak instrumentu, a błędem jest dopiero nuta, która go używa.

**MD1/MD2, czyli MPT z próbkami.** Kodeki `md1` i `md2` rozpoznają plik po
rozszerzeniu i nagłówku, a z opcji potrzebują tylko `mpt.samples`: ścieżki
do banku próbek (UTF-8), który na dyskietce Atari jest osobnym plikiem
`.d15` lub `.d8`. Biblioteka nie szuka go sama; bez tej opcji otwarcie zwraca
`E_UNSUPPORTED_FEATURE` i wpis w logu. Rodzaj banku wynika z rozszerzenia,
a przy innej nazwie podaje go `mpt.sample_format=d8|d15`. MD2 używa wyłącznie D8.

Odtwarzanie zaczyna się pełnymi klatkami, tak jak w oryginalnym driverze,
na PAL i z nieliniowym mikserem. Działają `sample_rate`, `mpt.clock`,
`mpt.subsong`, `mpt.start_position`, `mpt.end`, `mpt.loops`, `loop=on`
i `mpt.seek_limit_seconds`, z tym samym znaczeniem i wartościami domyślnymi
co w `mpt`, oraz tagi `mpt.songs`, `mpt.subsong`, `mpt.start_position`
i `mpt.loop.calls`. `total_frames` podaje dokładną długość. Biblioteka nie
zawiera kodu drivera: tablice wysokości i głośności są liczone, a pozostałe
bajty jego pamięci są zerami. Różnicę mógłby dać tylko moduł, który czyta
próbki z pamięci samego drivera.

**MPT/MPD z jawnym profilem (eksperymentalny).** Kodek
`mpt-experimental` jest dostępny w domyślnym rejestrze. Wymaga jawnego
`params.codec="mpt-experimental"` i opcji `mpt.profile=mpt24`,
`mpt.variant=mpt|mpd`, `mpt.clock=pal|ntsc`; nie rozpoznaje automatycznie
wariantu ani profilu drivera z modułu. Odtwarza natywnie oryginalny profil
MPT 2.4, bez wykonywania lub dołączania playera 6502. Przechowuje własną
kopię modułu i danych profilu. Wynik to mono S16, domyślnie 48000 Hz,
z blokadą DC, liniowym miksem i odświeżaniem pamięci maszyny bez obrazu.
`sample_rate` lub `mpt.sample_rate` wybiera 8000–192000 Hz; wspólna opcja
ma pierwszeństwo. Działają reset i dokładny seek przez odtwarzanie.

| Opcja MPT | Znaczenie |
| --- | --- |
| `mpt.subsong=0..127` | Indeks podutworu od zera w mapie pozycji wykrytych w module MPT/MPD. Wyklucza równoczesne podanie `mpt.start_position`. |
| `mpt.start_position=0..127` | Jawna pozycja wejścia; domyślnie 0. Nie jest numerem automatycznie wykrytego podutworu. |
| `mpt.end=strict|track0` | Domyślnie strict. Track0 wybiera skończoną politykę końca ścieżki 0, bez twierdzenia, że oryginalny driver wykonuje tam STOP. |
| `mpt.call_limit=1..1000000` | Domyślnie 30000 wywołań PLAY. Przekroczenie daje `E_UNSUPPORTED_FEATURE`, nie EOF. |
| `mpt.fastplay=0..65535` | Liczba linii po 114 cykli; 0 używa 312 dla MPT, 156 dla MPD, także przy NTSC. Zbyt długie PLAY pomija zajęte terminy. |
| `mpt.seek_limit_seconds=0..4294967295` | Domyślnie 600 sekund. Przekroczenie daje `E_OUT_OF_RANGE` bez zmiany odtwarzania; zero pozostawia reset i seek do zera. |
| `mpt.bass_low`, `mpt.bass_high` | Para tablic o tej samej długości 1–256 bajtów, jako tekst hex bez separatorów (2 znaki na bajt). Kopiowane przy otwarciu. |
| `mpt.play_address` | Adres PLAY oryginalnego układu kodu, domyślnie 1283 (`$0503`). INIT wynika jako PLAY + `$6ca` modulo 65536. |
| `mpt.bass_low_address`, `mpt.bass_high_address` | Adresy tablic dla czasowania indeksowanych odczytów, domyślnie 2502/2565 (`$09c6/$0a05`). |

Od 2026-12-18 otwarcie MPT/MPD próbuje wyznaczyć dokładne `total_frames`
dla rzeczywistego STOP lub jawnej polityki `mpt.end=track0`, w budżecie
`mpt.call_limit`. Analiza uwzględnia wybraną pozycję/podutwór, INIT i jego
fazę próbkowania, zegar, sample rate, FASTPLAY, pominięte terminy PLAY,
RANDOM, adresy kodu/tablic oraz czas powrotu ze STOP. Nie renderuje utworu
PCM i nie przewija aktywnego strumienia; używa stałej pamięci roboczej.
Seek dokładnie do wyznaczonego końca działa, poza nim daje `E_OUT_OF_RANGE`.

Cykl sterowania, brak rozstrzygnięcia w budżecie lub błąd dalszej analizy
pozostawiają `MAKTABASAUTI_UNKNOWN_LENGTH`. Nie odrzucają poprawnego open
ani nie zamieniają późniejszego LIMIT/błędu odtwarzania na EOF. Powtarzanie
stanu order/tempo nie jest dowodem pętli PCM. Nie wyznacza się na tej
podstawie długości MD1/MD2 ani nie dodaje obsługi `loop=on`.

Od 2026-12-17 `get_tag` dla MPT/MPD zwraca `mpt.songs` (liczbę
wykrytych wejść), `mpt.start_position` (pozycję początkową ścieżki)
i `mpt.subsong` (indeks tego wejścia). Pozycja podana ręcznie może leżeć
wewnątrz podutworu. Wtedy odczyt indeksu zwraca `E_OUT_OF_RANGE`.
Taki sam błąd daje wybór nieistniejącego indeksu w zakresie 0–127.
Domyślną pozycją przy braku obu opcji pozostaje 0.

Wyszukiwanie analizuje kolejność wzorców i skoki ścieżki 0. Pomija
samodzielne zatrzymania i cykle złożone wyłącznie ze skoków.
Dla układów przekraczających 128 pozycji, zerowego tempa lub liczby
wierszy i brakujących pozycji pozostałych kanałów wykrywanie może
zwrócić `E_UNSUPPORTED_FEATURE`. Ręczny wybór pozycji korzysta
z dotychczasowych reguł. Wykrycie wejścia nie wyznacza czasu ani
końca odtwarzania i nie potwierdza dostępności wszystkich instrumentów.

Wszystkie opcje liczbowe powyżej używają zapisu dziesiętnego. Profil `mpt24`
zakłada niezmodyfikowany układ kodu; relokacja wymaga odpowiadających adresów.
Tablice basu muszą odpowiadać rzeczywistemu driverowi. `mpt-experimental` ich
nie zgaduje ani nie dołącza (kodeki `mpt` i `mpd` mają wysokości MPT 2.4). Pominięcie pary jest dozwolone dla utworów, które jej nie
używają; pierwsze faktyczne użycie niedostępnego indeksu daje
`E_UNSUPPORTED_FEATURE`, zachowując wydany poprawny prefiks PCM. Błąd pozostaje
do resetu lub udanego seeku. `last_error` opisuje błąd; EOF nie jest błędem.

Opcjonalny konstruktor `maktabasauti_mpt_codec_init()` z nagłówka
`maktabasauti/maktabasauti_mpt.h` tworzy deskryptor do prywatnego rejestru
aplikacji z jawnym zasobem instrumentów spoza modułu. Nadal obowiązują
powyższe opcje `mpt.profile`, `mpt.variant`, `mpt.clock` i tablice basu.
`maktabasauti_mpt_resources_t` ma `struct_size`, `instrument_data`,
`instrument_size` i fizyczny `instrument_address`. Biblioteka nie
konstruuje ani nie zgaduje brakującej RAM; aplikacja dostarcza jej
niemodyfikowalne bajty. Niezerowy wskaźnik zachowuje swój adres i ścieżkę
czasową nawet wtedy, gdy zawartość instrumentu jest zerowa.

Zakres zasobu musi mieścić się w 64 KiB, omijać $0000–$01FF i
$D000–$D7FF oraz nie nakładać się na moduł, układ playera
[PLAY−3, PLAY−3+$920) ani podane tablice basu. Każdy zewnętrzny instrument
wymaga co najmniej 48 bajtów od swojego adresu. Wskaźniki patternów i
ścieżek pozostają sprawdzane według poprzednich reguł. Ten profil nie
obsługuje zawijającego się układu playera lub tablic basu ani automatycznej
relokacji zewnętrznych zasobów. Błędny opis zasobu daje `E_INVALID_ARGUMENT`,
niedostępny wskaźnik/kolizja z modułem `E_CORRUPT_DATA`, a kolizja z
playerem/tablicami `E_UNSUPPORTED_FEATURE`.

Deskryptor, struktura zasobów i bajty muszą żyć dla przyszłych otwarć.
Każde udane otwarcie kopiuje moduł, bas i zasób; aktywny dekoder nie
odczytuje ich ponownie podczas reset/seek. Kopia okna jest alokowana
wyłącznie przy otwarciu tego profilu, w dokładnie podanym rozmiarze.
Domyślny deskryptor pozostaje ścisły i nie alokuje zewnętrznej pamięci;
nowy profil wykonuje trzy alokacje zamiast dwóch. Nie zmieniono układów
istniejących publicznych struktur ani numeru ABI: dodano osobną strukturę i symbol.

Długość jest na razie `UNKNOWN_LENGTH`. Obsługiwany jest STOP drivera oraz
jawny koniec track0, bez automatycznego wykrywania podutworów/pętli/długości.
`loop=off` jest dozwolone; `loop=on` zwraca `E_UNSUPPORTED_FEATURE`.
Seek poza rzeczywistym końcem nie zmienia stanu. Brak wideo DMA, WSYNC i IRQ
w natywnym harmonogramie; nie jest to dowód zgodności analogowej POKEY.

MD1/D8/D15 i MD2/D8 mają osobne eksperymentalne deskryptory
`md1-experimental` i `md2-experimental`, tworzone przez
`maktabasauti_md1_codec_init()` / `maktabasauti_md2_codec_init()` z jawnie
dostarczonym bankiem i profilem rezydenta. Nie otwiera ich powyższy
adapter MPT/MPD. Nagłówki `maktabasauti_md1.h` i `maktabasauti_md2.h`
opisują własność zasobów. Integracja INIT/PLAY/IRQ, rzeczywiste pełne
utwory i podutwory nadal wymagają dalszego odbioru; nie są ukończone.
Od 2026-12-17 oba adaptery przyjmują również `mpt.subsong=0..127`.
Korzystają z tej samej mapy kolejności co MPT/MPD. Opcja wyklucza
`mpt.start_position`, a indeks spoza wykrytej mapy daje `E_OUT_OF_RANGE`.
Wybór dotyczy otwieranego strumienia i obowiązuje także po seek i resecie.
Bank próbek i zasoby rezydenta pozostają wymagane. Deskryptory MD1/MD2
udostępniają także `mpt.songs`, `mpt.subsong` i `mpt.start_position`.
Wartości są zapamiętane przy otwarciu, bez pożyczonych wskaźników.
Po ręcznym wejściu wewnątrz utworu tag indeksu zwraca `E_OUT_OF_RANGE`.
Jeżeli wykrywanie mapy jest nieobsługiwane, tagi liczby i indeksu zwracają
`E_UNSUPPORTED_FEATURE`, a surowa pozycja pozostaje dostępna. Brak mapy
nie blokuje wcześniej obsługiwanego otwarcia przez surową pozycję.
Brak banku daje `NEEDS_SAMPLES` w wewnętrznym API.
Legacy MD1/MD2 zachowuje teraz V odziedziczone z INIT 0, zależne od adresu
modułu, tak jak istniejący framed. Nie zmieniono kontraktu zimnego wejścia
prywatnego `exec_open`. [Odbiór rzeczywistych modułów](ATARI8_MPT_SAMPLE_CORPUS.md)
obejmuje 217 wejść i jawnie oddziela prefiksy LIMIT, skończone track0,
dwie nieudane konwersje oraz nadal otwartą zgodność niezależnego brzmienia.
[Macierz wariantów i zakres dalszej pracy](MPT_COMPLETENESS_PLAN.md).
Zakres rozwoju pozostaje zamknięty do RMT, SAP, LZSS POKEY, VGM POKEY i MPT.

Opcja `rmt.pokey_init` przyjmuje `native` (domyślny reset Sauti) lub
`skctl64` (SKCTL=0 przez 64 zegary, potem SKCTL=3). Niezależnie od
wyboru resetu `rmt.init_frame=on` uruchamia zegary POKEY przez jedną
ramkę wideo przed pierwszym PLAY. Domyślne `off` pomija tę ramkę.
W PAL upływa 35 568 zegarów, w NTSC 29 868. FASTPLAY i szybkość
instrumentów nie zmieniają długości ramki. Opcja zmienia fazę układu
bez dodawania ciszy do PCM, zmiany TIME ani numeracji próbek.
Reset i przewinięcie od początku odtwarzają ten sam stan.
[Zakres pomiarów INIT](ATARI8_RMT_SKCTL_PCM.md#ramka-init).

Opcja `rmt.write_timing` określa harmonogram zapisu rejestrów POKEY.
Domyślnie `simultaneous` zapisuje je jednocześnie. Wariant `staggered`
rozmieszcza zapisy według wersji modułu. Dla v1 pierwszy zapis następuje
po 38 zegarach. Jeśli znasz program odtwarzający osadzony w oryginalnym
SAP, możesz jawnie wybrać jeden z dodatkowych harmonogramów v1.

| Wartość | Moduły | Pierwszy zapis | Przykłady |
| --- | --- | ---: | --- |
| `staggered-40` | RMT4 i RMT8 v1 | 40 zegarów | Enigma part 2, Time to Turn |
| `staggered-41` | RMT4 v1 | 41 zegarów | Crownland |
| `staggered-sk` | RMT8 v1 | 38 zegarów | Why Do You Dance With Me? |

Liczby określają czas od początku każdego wywołania. Harmonogram obejmuje
również kolejne zapisy. W stereo odstępy mogą być inne niż w mono.
Wariant `staggered-sk` po 18 zwykłych zapisach aktualizuje SKCTL obu
układów w taktach 181 i 185. Wymaga odstępu PLAY dłuższego niż 185
taktów. Dla sterownika z komendami dwutonowymi podaj także
`rmt.command7=audctl`. Sam wybór harmonogramu nie zmienia interpretacji
komend ani tablic strojenia.
Przewijanie i reset zachowują wybór. Niezgodny wariant modułu powoduje
odmowę otwarcia. Dekoder nie wybiera profilu na podstawie nazwy pliku.
[Zakres weryfikacji](ATARI8_RMT_SKCTL_PCM.md#oryginalne-programy-sap).

Opcja `rmt.subsong=N` wybiera podutwór (numeracja od zera); z `rmt.start_line` można ją łączyć tylko w wieloutworowym v2, aby ręcznie powiązać numer utworu z wierszem. Numer podutworu albo wiersza poza dostępnym zakresem zwraca `E_OUT_OF_RANGE`. Tagi `rmt.subsong.count` i `rmt.subsong.N.start_line` podają liczbę wejść i ich wiersze. W RMT v0, v1 i v2 bez metadanych wejścia są wyznaczane strukturalnie przez przejście kolejnych wierszy i skoków do już odwiedzonych miejsc, a nie z jawnej listy utworów: np. nieużywany wiersz może zostać uznany za osobne wejście. Przy nieprawidłowych sekwencjach wykrywanie zwraca błąd. Obsługiwany wariant v2 z jednym utworem w metadanych udostępnia utwór o numerze i wierszu 0. Gdy `SONGS` jest większe od 1, otwarcie bez jawnej mapy przyjmuje kolejność wejść strukturalnych v1 tylko wtedy, gdy jest ich dokładnie tyle, ile deklaruje `SONGS`; `DEFSONG` i `TIME` indeksują tę listę. Inna liczba pozostaje nieobsługiwana. To nie jest pole RMX1. Podczas długiego przewijania dekoder zapisuje pośrednie punkty kontrolne, które przyspieszają późniejsze skoki bez zmiany dokładności.

Opcja `rmt.subsong.lines=0,2,5` pozwala podać kompletną listę wierszy początkowych w kolejności numerów utworów. Wtedy `rmt.subsong=N` i tagi korzystają z tej listy zamiast wykrywania; domyślnie wybierany jest pierwszy wpis, a w v2 z metadanymi — `DEFSONG`. Lista zawiera 1–256 liczb z zakresu 0–255, bez spacji; wszystkie wiersze muszą mieścić się w sekwencji. W v2 z metadanymi liczba wpisów musi odpowiadać `SONGS`, a właściwy `TIME` jest przypisywany wybranemu numerowi. Nie można jednocześnie używać `rmt.start_line`. Lista jest dostarczana przez aplikację i nie dowodzi, że każdy wpis jest samodzielnym utworem lub poprawnie się odtworzy.

Tag `rmt.subsong.discovery` zwraca `complete`, `recovered`, `partial` lub `unsupported`, a `rmt.subsong.known_count` liczbę kolejnych początkowych indeksów wyliczonych automatycznie lub przekazanych w pełnej mapie. Pojedyncze jawne skojarzenie `rmt.start_line` z `rmt.subsong` nie zwiększa tego licznika. Przy `partial` jest to tylko wykryty prefiks, a nie liczba wszystkich utworów; `rmt.subsong.count` nadal zgłasza błąd, gdy pełne wyliczenie jest niemożliwe. `complete` dla jawnej mapy oznacza kompletność mapy przekazanej przez aplikację, bez gwarancji odtworzenia całych utworów. `recovered` oznacza mapę z pełnego przejścia sekwencji zapisaną przy otwarciu. `unsupported` oznacza, że tej listy nie ma: przy wielu utworach v2 liczba wejść różni się od `SONGS`, albo podano sam wiersz bez mapy.

Opcja `rmt.duration_ms=0..4294967295` pozwala aplikacji jawnie podać długość wybranego utworu w milisekundach, także dla surowego RMT bez metadanych. Długość PCM to `floor(duration_ms × sample_rate / 1000)` ramek; zero oznacza natychmiastowy EOF. Opcja zastępuje długość z metadanych i automatyczną analizę cyklu. Można jej użyć z `loop=off`, ale nie z `loop=on`, `rmt.loops` ani `rmt.loop_basis=control`; te połączenia zwracają `E_INVALID_ARGUMENT`. Podany czas nie dowodzi poprawności danych przed końcem.

Przy wykrywaniu wejść pierwszy adres ścieżki lub instrumentu za początkiem sekwencji ogranicza obszar analizy. Jeśli dane współdzielą bajty z sekwencją, ta heurystyka może pominąć późniejsze wejścia; `rmt.start_line` pozwala wskazać wiersz bez korzystania z wykrytej listy.

Obsługiwany jest również przewidziany w projekcie formatu v2 wariant bez dodatkowych segmentów oraz wariant z polami `NAME`, `AUTHOR`, `DATE`, opcjonalnym `SONGS 1`, `DEFSONG 0`, `NTSC`, `STEREO`, `FASTPLAY` i jednym `TIME` w metadanych RMX1. `FASTPLAY` podaje odstęp wywołań w liniach obrazu (1–32767, po 114 cykli); bardzo krótkie odstępy są modelowane idealnie, bez symulacji czasu wykonania oryginalnego playera. Pola tekstowe obsługują litery i glify graficzne ATASCII, bez zachowania odwrócenia obrazu; znaki sterujące zwracają `E_UNSUPPORTED_FEATURE` przy odczycie zawierającego je tagu. `NTSC` wybiera zegar NTSC, chyba że użytkownik poda `rmt.clock`; `STEREO` musi zgadzać się z nagłówkiem. Pola opisowe są dostępne jako tagi `title`, `artist`/`author` i `date`. Wszystkie rekordy RMX, także powtórzone i nieznane, można przeglądać w kolejności przez `rmt.metadata.N.key` i `rmt.metadata.N.value` (N od zera; wartości zachowują cudzysłowy). Przy domyślnym początku i bez jawnej opcji pętli `TIME` określa długość strumienia; Opcje `rmt.loops`, `loop=on` i `rmt.loop_basis=control` mają pierwszeństwo; `loop=off` zachowuje prawidłowy `TIME`, a znacznik `LOOP` jest informacyjny. Nieznane rozszerzenia są pomijane, natomiast znane nieobsługiwane pola wpływające na odtwarzanie oraz segmenty PLR/TUN pozostają nieobsługiwane; kod z pliku nie jest uruchamiany. Wiele utworów v2 bez jawnej mapy działa tylko przy zgodnej liczbie wejść strukturalnych i `SONGS`.

Niepoprawna wartość `TIME` nie blokuje odtwarzania: pozostaje dostępna w surowych metadanych, a długość jest ustalana z cyklu sekwencji, jeśli to możliwe.
Kolejne rekordy `TIME` pozostają dostępne jako metadane i nie zmieniają długości pierwszego utworu.
Niepoprawne lub powtórzone pola `NAME`, `AUTHOR` i `DATE` również nie blokują odtwarzania; zwykły tag zwraca pierwszą poprawnie zapisaną wartość, a wszystkie rekordy pozostają dostępne jako surowe metadane.

Jeżeli metadane v2 deklarują więcej niż jeden utwór, można wskazać dokładny wiersz przez `rmt.start_line` i odtworzyć moduł bez segmentów PLR/TUN oraz innych nieobsługiwanych pól wpływających na odtwarzanie. Projekt formatu nie zapisuje wierszy utworów. Otwarcie bez mapy używa kolejności wejść strukturalnych tylko przy zgodnej liczbie `SONGS`; `rmt.subsong.lines=legacy` oraz niezgodna liczba nadal wymagają jawnej mapy albo wiersza. Sam `rmt.subsong` bez tej listy pozostaje nieobsługiwany. Bez numeru utworu długość jest wyznaczana z cyklu. Podanie obu opcji `rmt.start_line` i `rmt.subsong` wiąże wiersz z numerem utworu i stosuje odpowiadający mu rekord `TIME`, jeśli jest poprawny; `rmt.loops`, `loop=on` oraz `rmt.loop_basis=control` mają pierwszeństwo przed `TIME`, a `loop=off` go zachowuje.

Metadane v2 udostępniają `rmt.declared_song_count` (gdy istnieje `SONGS`), `rmt.default_song` (domyślnie 0) oraz `rmt.song.N.time` dla kolejnych rekordów `TIME`, numerowanych od zera. Wartość czasu jest zwracana jako tekst z metadanych i sama nie wskazuje wiersza sekwencji.

Opcja `rmt.command7=audctl` wybiera nowszą interpretację komendy obwiedni 7: wartości `$00..$fb` ustawiają AUDCTL głosu, `$ff` włącza wyjście tylko z głośnością, a `$fe` i `$fd` włączają oraz wyłączają efekt two-tone. `$fc` pozostawia stan bez zmian. Model two-tone i czas zapisu rejestru są przybliżone. Domyślna wartość `classic` zachowuje wcześniejszą interpretację. Plik RMT v1 nie określa wariantu playera, dlatego należy wybrać go zgodnie z pochodzeniem utworu; inne różnice playerów i strojenie mogą nadal wpływać na wynik.

Opcja `rmt.linked_voice=hold` wybiera wariant playera, w którym połączony bas wstrzymuje stan instrumentu zajętego głosu do chwili zwolnienia kanału. Domyślne `continue` zachowuje zachowanie klasyczne. Niezależnie `rmt.linked_dac=mute` wycisza zajęty kanał także w trybie samej głośności; domyślne `preserve` pozostawia go słyszalnym. `rmt.linked_filter=linked` daje połączonemu basowi pierwszeństwo przy konflikcie z filtrem; domyślne `filter` wybiera filtr. Dobór opcji i ewentualnego strojenia zależy od playera użytego przez twórcę; te ustawienia nie rozpoznają go automatycznie.

Opcjonalne tablice strojenia RMT przekazuje się jako szesnastkowy tekst bez separatorów: `rmt.tuning.pure`, `rmt.tuning.bass_c` i `rmt.tuning.bass_e` zawierają po 61 bajtów AUDF (122 znaki) dla nut 0–60; `rmt.tuning.bass16` zawiera 61 dwubajtowych AUDF16 little-endian (244 znaki; `3412` oznacza `0x1234`). Każda tablica jest niezależna, a brakujące zachowują przybliżenie domyślne. `rmt.tuning.dispatch` przyjmuje osiem bajtów (16 znaków) dla zniekształceń 0, 2, 4, 6, 8, A, C, E: starsza półbajtowa cyfra wybiera tablicę (0 = pure, 1 = bass C, 2 = bass E, 3 = bass 16-bit z wariantem C przy konflikcie), a młodsza — starszy półbajt rejestru AUDC. Dane tabel nie są dołączone do biblioteki; inne modyfikacje sterowników nadal mogą wpływać na brzmienie.

Mapowanie dopuszcza także rodzaj 4 — bass 16-bit z zapasową tablicą pure. Opcje `rmt.tuning.dist0`, `dist2`, `dist4`, `dist6`, `dist8`, `dista`, `distc`, `diste` (każda z pełnym prefiksem `rmt.tuning.`) zawierają po 61 bajtów AUDF dla danego zniekształcenia i zastępują odpowiednią wspólną tablicę 8-bitową. `rmt.tuning.silent8` to osiem bajtów dzielników dla wyciszonych nut poza zakresem, a `rmt.tuning.silent16` — bajt maski i osiem dwubajtowych dzielników little-endian (razem 34 znaki hex). Bit maski zachowuje połączenie kanałów dla odpowiadającego zniekształcenia. To opcjonalne dane użytkownika, nie automatyczne odczytanie sterownika.

**FLAC w MaktabaSauti**. Moduł `maktabasauti_flac` zgłasza identyfikator `flac`.
Odtwarzacz i moduł strumieniowy używają wspólnego rdzenia w `src/decoders/modern/flac/`.
Predykcję, CRC i rekonstrukcję stereo wykonuje NASM na x86-64 albo kod C w trybie `PORTABLE=1`.
Kanały 1–8 trafiają do API jako F32 w kolejności FLAC. Konwersja do F32 może zaokrąglić
próbki o ponad 24 bitach precyzji. Odtwarzacz SDL przyjmuje mono i stereo.

Dekoder przechowuje skompresowane dane i jedną ramkę z 64-bitowymi próbkami roboczymi.
Przy `E_WOULD_BLOCK` podczas odczytu zachowuje niepełną ramkę do kolejnego wywołania.
Przy dużych metadanych otwarcie może zużyć część wejścia przed zwróceniem błędu.
Brak długości w STREAMINFO daje `UNKNOWN_LENGTH`. Przewijanie i reset wymagają
znanej długości i przewijalnego wejścia. Przewijanie odtwarza ramki od początku.
Testy opisuje [plan FLAC](FLAC_COMPLETENESS_PLAN.md).

Kontrola mutacjami (2026-11-20): WAV/AIFF 93 poprawne mutanty, 67 zabitych, 26 przeżyło i wszystkie 26 są równoważne (obrona w głąb: ta sama odmowa zachodzi drugą drogą, np. dane poza plikiem odrzuca `seek`; strażnik pętli `off <= riff_end` pokrywa się z `break`; sondy i nagłówki
krótsze niż 12/26 B chroni dodatkowo wyzerowany bufor prefiksu; `2147483647.0f == 2147483648.0f` w `float`; oszczędność odczytu zamiast wyniku); VOC 96 mutantów, 83 zabite, 13 równoważnych (redundantne kontrole `last_channels`, kanały w bloku 8 i `fmt_set`, brak kontroli `ended` po
nieprzesuniętym bajcie końca, `pend` odtwarzany z ponownego odczytu, `st_clear` powtórzony przy ponownym pozycjonowaniu). Szukanie ocalałych mutantów ujawniło luki w testach (nagłówek `fmt` rozszerzony, rozmiary `COMM`/`SSND`, liczby graniczne, odczyt po końcu, seek po błędzie lepkim, błąd `seek` przy
otwarciu), które uzupełniono; jedna zmiana w kodzie: strażnik `off <= riff_end` w pętli chunków WAV. MSan (`test-msan-replay`) sprawdza nowe moduły dopiero w CI (lokalnie brak `clang`).

Testy: `make test-maktabasauti-aac-stream` (ADTS, LOAS, ADIF, MP4; wejścia nieprzewijalne, odczyty po 1 bajcie, `WOULD_BLOCK` w każdym punkcie, urwane i uszkodzone strumienie, pamięć ograniczona, `seek` dokładny także po
wyczerpaniu puli punktów kontrolnych), audyt sond/open i testy wielowątkowe obejmują wszystkie cztery. **ID3v2 przed ADTS (od 2026-11-20):** znaczniki na początku (także ze stopką i kilka z rzędu) są pomijane przy otwarciu i po przewinięciu do początku; sonda patrzy za znacznik, gdy mieści się w prefiksie, a przy znaczniku dłuższym od 16 KiB zwraca 55 (tuż nad MP3 z tym samym znacznikiem; gdy za znacznikiem nie ma ADTS, `open()` zawodzi i rdzeń przechodzi do kolejnego kandydata); wejście nieprzewijalne obsługuje znaczniki mieszczące się w oknie czytnika (dłuższe: czysty błąd bez zużycia danych). Test: `test_id3v2` w `test_maktabasauti_aac_stream.c` (mały, ze stopką, dwa, duży 40 KiB, z ID3v1 na końcu; odczyt, seek, reset). **Zmiana parametrów w środku strumienia (ADTS i LOAS, od 2026-11-20):** inna częstotliwość, układ kanałów albo CRC → po wydaniu wszystkich ramek sprzed zmiany `read` zwraca `E_FORMAT_CHANGED` (0 ramek, nielepki; zaległy blok HE-AAC v2 jest wydany z ciszą jako wyprzedzeniem), rdzeń odświeża opis przez `get_info` kodeka, a dekoder startuje ze świeżym stanem na ramce z nowymi parametrami. Po zmianie długość jest nieznana, a `seek`/`reset` wyłączone (`E_NOT_SEEKABLE`, opis strumienia bez `SEEKABLE`; rdzeń sprawdza flagę przed ruszeniem wejścia). LOAS: zmiana konfiguracji LATM jest przyjmowana (nowa konfiguracja), nowy układ nieobsługiwany = `E_UNSUPPORTED_FEATURE`. Test: `test_format_change` (13 par: kanały, częstotliwość, LC↔HE, HE v2↔LC, 5.1; wejście przewijalne i nieprzewijalne; PCM obu części bit w bit jak odczytane osobno). **MP4 z wejścia nieprzewijalnego (od 2026-11-20):** patrz opis MP4 wyżej; testy: pełny zestaw wejść (1-bajtowe odczyty, `WOULD_BLOCK` co drugie wywołanie i losowo) dla `*_fast.m4a` (faststart) i `lc_frag.m4a` (fMP4), obcięcia w ~11 punktach każdego pudełka (wynik = prefiks PCM), wrogie nagłówki `moof` (1 GiB, 10 MiB urwane po 100 B, rozmiar < nagłówka, rozmiar 2^64-1), `mdat` przed `moof`, generator ~100 MB (szczyt pamięci), `OPEN_NO_GAPLESS`. Nie zrobione: moduły strumieniowe dla pozostałych formatów (FLAC, DVS, WAV...).
