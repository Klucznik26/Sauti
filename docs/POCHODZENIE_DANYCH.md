# Wykaz pochodzenia danych i kodu (2026-11-19)

Cel: wiedzieć, co w Sauti może wymagać zmiany lub izolacji, zanim biblioteka będzie rozpowszechniana jako freeware z zamkniętym kodem (`BIBLIOTEKA_PLAN.md`). **To nie jest ocena prawna.** Kolumna „pochodzenie wg kodu" cytuje komentarze w plikach; ich prawdziwości tu nie zweryfikowałem (nie ma metadanych, kto i skąd przepisał dane), więc traktuję je jako stan deklarowany. Rozdzielam trzy rzeczy: **dane normatywne** (tablice zdefiniowane w ISO/IEC 14496-3), **algorytmy** (kod własny wg normy vs kod odtworzony z FFmpeg) i **wzorce testowe** (FFmpeg, FAAD2, libfdk-aac używane tylko w testach i narzędziach).

## 1. Tablice danych w wydawanym kodzie

| plik | zawartość (liczb) | pochodzenie wg kodu | wyprowadzalne ze wzoru? | ryzyko | działanie |
|---|---|---|---|---|---|
| `sauti_aac_sbr_qmf_synth_window.c` | okno prototypu QMF, 640 współczynników (1289) | „Prototype coefficients **sourced from** FFmpeg n6.1 `aacsbrdata.h` (LGPL-2.1+)" | **nie** (filtr optymalizowany numerycznie, tabela w normie) | **wysokie**: zadeklarowane źródło to plik FFmpeg | wymienić na wartości z ISO/IEC 14496-3 (tabela 4.A.89); do tego czasu izolować w `sauti-tables` |
| `sauti_aac_sbr_noise_rom.c` | ROM szumu SBR, 512 par zespolonych (1542) | „standardized reference data, **cross-checked against** FFmpeg `sbrdsp_template.c`" | **nie** (ustalona tablica w normie) | średnie/wysokie | j.w. (tabela 4.A.88) |
| `sauti_aac_tables.c` | księgi Huffmana AAC: skalowanie + widmowe 1–11, 1362 słowa kodowe (1380) | „cross-checked against FFmpeg `aactab.c` (LGPL)"; plik zawiera własną uwagę o przeglądzie licencyjnym | nie (dane normatywne, ale to konkretny układ i kolejność) | średnie | wymienić/zweryfikować wobec ISO (Annex 4.A); do tego czasu izolować |
| `sauti_aac_sbr_huffman.c` | księgi Huffmana SBR (98) | „**independently reconstructed** from normative codewords and cross-checked against FFmpeg SBR VLC and FDK-AAC trees" | częściowo (kody kanoniczne z długości) | niskie/średnie | zweryfikować, że odtworzenie jest niezależne od FFmpeg; udokumentować |
| `sauti_aac_syntax.c` (część PS) | księgi Huffmana PS: IID, ICC, IPD, OPD (~190) | „Numeric codewords were **cross-checked against** FFmpeg n6.1 `aacpsdata.c` (Alex Converse, LGPL-2.1+)"; własna uwaga o przeglądzie | nie | średnie | j.w. |
| `sauti_aac_bands.c` | przesunięcia pasm skalowania wg częstotliwości (223) | „Numeric tables **validated against** FFmpeg `aactab.c`" | częściowo (małe tablice faktograficzne z normy) | niskie | zweryfikować wobec normy; małe, faktograficzne |
| `sauti_aac_ps_qmf_low.c` | prototypy filtra hybrydowego PS (43) | „Numerical reference: ISO/IEC 14496-3 PS filter prototypes; compare against FFmpeg `aacps_tablegen.h`" | nie (tabele filtrów w normie) | niskie/średnie | zweryfikować wobec normy |
| `sauti_aac_ps_decorrelate.c` | stałe all-pass i opóźnień (23) | „follow ISO/IEC 14496-3 PS; **audited against** FFmpeg tablegen" | **tak** (wzory trygonometryczne) | niskie | kod własny; udokumentować wzory |
| `sauti_aac_twinvq_tables.c` | tablice TwinVQ (AOT 7): księga LSP + predyktor MA, księgi widma (długie / krótkie), księga obwiedni Bark, księga pitch (5672 liczby) | **oprogramowanie referencyjne ISO/IEC 14496-5**, `src_tf/ntt_get_cdbk.c` (nota: licencja wolna dla produktów zgodnych z MPEG-4 Audio, nota musi być w kopiach i pochodnych; ostrzeżenie o patentach), wygenerowane `tools/gen_twinvq_tables.py`; nota w nagłówku pliku i w `licenses/ISO-MPEG4-AUDIO-REFSOFT.txt` | **nie** (dane z normy, nie wzór) | **średnie** (warunek zgodności z MPEG-4 Audio; patenty) | zgoda użytkownika 2026-11-28; do oceny prawnej przed wydaniem |
| `sauti_aac_bsac_tables.c` | parametry informacji pomocniczych, modele CDF i widma, przesunięcia kontekstu BSAC (3060 liczb) | **oprogramowanie referencyjne ISO/IEC 14496-5**, `mp4AudVm/src_tf/{sam_decode_bsac.c,sam_model.h}`; `tools/gen_bsac_tables.py`, SHA-256 obu źródeł w plikach; pełne oryginalne noty Samsung/ISO z obu plików w `.c` i `.h` | model energii szumu (512 wartości) generowany ze wzoru równomiernego Q14; pozostałe tablice z referencji | warunki not ISO jak przy TwinVQ | zachować noty; źródła i nagrania wzorca poza repozytorium; algorytmy dekodowania własne |
| `sauti_aac_imdct.c`, okna sinus/KBD, twiddle'e | liczone w czasie działania | kod własny (SBR-93) | tak | brak | — |
| `sauti_decoder_dvsm.c`, `ym`, `avr`, … | retro | niezwiązane z FFmpeg | — | poza zakresem tego wykazu | — |

## 2. Algorytmy (kod)

| moduł | stan | działanie |
|---|---|---|
| `sauti_aac_sbr_channel.c`, `sbr_qmf_*`, `ps_stereo`, `ps_mix`, `ps_phase`, `ps_map`, parsery (`sbr_payload`, `syntax`) | napisane od zera wg struktury normy (SBR-82…92), weryfikowane względem FFmpeg i FAAD2 jako wzorców | kod własny; zachować historię ustaleń w `AAC_FAMILY_ASM.md` |
| `sauti_aac_sbr_gain_limit_partition.c` (używany przez `sbr_channel`) | komentarz: „**Numerics follow FFmpeg `aacsbr.c:sbr_gain_calc()`**" | **przeglądnąć i w razie potrzeby przepisać wg normy**; sprawdzić, czy kod jest własny, czy odtworzony z FFmpeg |
| moduły „audit/preview/temporal_*/ps5_*/he_adts_ps/probe" | pozostałości toru badawczego (SBR-75…81), część nadal linkowana przez ładunek SBR | **wyłączyć z wydania** (to narzędzia badawcze, nie dekoder); linker usuwa tylko 181 sekcji, więc wymaga to refaktoryzacji zależności `sbr_payload` |
| LC: `lc_frame`, `cpe`, `lc_sections`, `scalefactors`, `spectral`, `tns`, `pns`, `dequant`, `window`, `lc_synth` | kod własny; część cech zgodna z FFmpeg co do zaokrągleń float (TNS w float32), PNS własny skorelowany wg normy | przejrzeć komentarze „match FFmpeg" pod kątem pochodzenia |
| `sauti_decoder_ffmpeg.c` | adapter do libavcodec (LGPL), opcjonalny zapasowy dekoder odtwarzacza | **nie wchodzi do wydawanej biblioteki** |

## 2a. Opus (2026-11-28)

Dekoder Opus (`src/decoders/modern/opus/`): kod **własny**, pisany wg RFC 6716/7845 i lektury libopus 1.5.2 (BSD-3-Clause; ciała funkcji nie są kopiowane). Za zgodą właściciela (AskUserQuestion 2026-11-28, „Dane z notą”) **tablice stałych** pochodzą z libopus i są generowane skryptem `tools/gen_opus_tables.py` do `sauti_opus_tables.c/.h`; licencja: `licenses/OPUS-BSD-3-Clause.txt`, nota w nagłówku wygenerowanego pliku.

| tablica (nasza nazwa) | źródło w libopus | uwagi |
|---|---|---|
| `sauti_opus_emeans`, `e_prob_model`, `eband5ms`, `band_allocation`, `logn400`, `cache_index/bits/caps`, `log2_frac`, `tf_select`, `ordery`, `trim_icdf`, `spread_icdf` | `celt/quant_bands.c`, `modes.c`, `static_modes_float.h`, `rate.c`, `celt.c`, `bands.c`, `celt.h` | dane normatywne CELT; okno i trygonometria liczone w czasie działania |
| `sauti_silk_*` (CDF/iCDF, kodowanie impulsów, książki NLSF NB/MB i WB, LTP, opóźnienia wysokości tonu, stereo, tablica cos LSF, FIR resamplera, opóźnienia resamplera) | `silk/tables_*.c`, `table_LSF_cos.c`, `pitch_est_tables.c`, `resampler_rom.c`, `resampler.c` | dane normatywne SILK; trzy 3-elementowe współczynniki up2 i stałe struktur NLSF wpisane ręcznie w `sauti_opus_silk.c` |

Weryfikacja: libopus 1.5.2 zbudowany lokalnie (`--disable-float-approx`) i `opusdec` 1.6: CELT 130–139 dB, SILK bit-dokładnie, hybryda ≥130 dB, przejścia/redundancja/DTX (generator losowych trybów) ≤1e-4. Kod libopus nie jest w repozytorium.

## 2b. MP3 Layer III (2026-12-09)

Dekoder `src/decoders/modern/mp3/sauti_mp3.c` jest **własny** (ISO/IEC 11172-3 i 13818-3, plus zwykłe pasma MPEG-2.5). `sauti_decoder_mp3_ops` (nazwa `mp3`) woła ten dekoder: odczyt strumieniowy i przewijanie. Nie linkuje minimp3. Pliki w `third_party/minimp3` zostają z notą upstream i nie są włączane do odtwarzacza. Na sprawdzonym Layer III (siedem konfiguracji MPEG-1 i dziesięć MPEG-2/2.5, libmp3lame, 2026-12-09) PCM zgadza się z `mp3float`: najgorsza różnica około 2,7e-6, próg testu 2e-4; strumień daje ten sam bufor co odczyt jednorazowy. Znacznik Xing/Info (`LAME`, `Lavc`, `Lavf`) obcina ciszę kodera: z przodu ramka znacznika plus pola delay i 529 próbek filtra, z tyłu padding minus 529. Stała 529 jest dobrana do `mp3float`, nie jest skopiowanym kodem. Cztery pliki ze znacznikiem Info mają tę samą długość co wzorzec. CRC-16 z 11172-3 jest liczone własnym kodem (dolne 16 bitów nagłówka i side info). Niezgodność zastępuje tę ramkę ciszą długich bloków; main data zostaje w zbiorniku. Trzy pliki `lame -p` mają tę samą długość co `mp3float`. Przy CRC LAME 3.100 kładzie Xing/Info dwa bajty wcześniej i dekoder czyta je stamtąd. Free format bierze długość ramki z następnego nagłówka (granica 640 kb/s, limit LAME). Trzy takie pliki są bit w bit równe zwykłemu LAME o tym samym bitrate; `mp3float` free format odrzuca, więc wzorcem jest ten zwykły plik. Sama ramka bez następnego nagłówka jest odrzucana. `sauti_mp3_decode_layer2` czyta MPEG-1 Layer II (tablice alokacji B.2a–B.2d, ten sam filtr polifazowy, bez odwracania podpasm). Odtwarzacz nadal woła tylko Layer III. Na siedemnastu plikach `mp2` / `mp2float` najgorsza różnica około 1,6e-6. Słowo CRC Layer II jest pomijane. Deemfaza, warstwa I i MPEG-2 Layer II zostają poza zakresem. minimp3 nie jest źródłem tego dekodera. Granice pasm LSF są przepisane z tej samej transkrypcji liczbowej co księgi Huffmana (`sori-mp3-core` 0.1.1); kod tej skrzynki nie wchodzi do repozytorium.

| plik | zawartość | pochodzenie | działanie |
|---|---|---|---|
| `sauti_mp3_tables.c` | węzły ksiąg Huffmana B.7 (układ własny: dziecko bitu 0/1, liść `0x8000\|indeks`) oraz 512 liczb całkowitych okna syntezy B.3 (`D_i = k/65536`) | pary `(długość, słowo)` i liczby okna przepisane z tablic liczbowych `sori-mp3-core` 0.1.1 (MIT OR Apache-2.0, Copyright 2026 Jeff (p14jeffwest)); **kod dekodera tej skrzynki nie wchodzi do repozytorium**; nota `licenses/SORI-MP3-TABLES-MIT.txt` | dane normatywne ISO w układzie Sauti; do oceny prawnej przed wydaniem, jak inne tablice |
| IMDCT, okna sinus, współczynniki antyaliasingu, macierz kosinusów syntezy, `pow(n, 4/3)` | liczone w czasie działania | wzory | kod własny |
| `sauti_mp3_synth.asm` | iloczyn skalarny i suma ze skokiem | kod własny; bliźniak w `src/portable/sauti_mp3_synth_portable.c` | jądra NASM |
| alokacja Layer II w `sauti_mp3.c` | liczba poziomów na podpasmo, tablice B.2a–B.2d | liczby przepisane z ETS 300 401 tablice 13 i 14 (48 kHz) oraz z tych samych tablic ISO 11172-3; układ własny (klasa wiersza). W druku B.2d wiersz podpasm 0–1 powtarza 8191 i gubi 1023; w kodzie jest ciąg z B.2c. Sprawdzone pliki 32 kHz nie użyły indeksu powyżej 7, więc ta komórka nie weszła do porównania | dane normatywne w układzie Sauti |
| requantyzacja Layer II | C, D i współczynnik skalowania | wzór: dla 3, 5 i 9 poziomów D = 1/2, poza tym D = 2/(n+1); skala `2^((3−indeks)/3)`. To nie jest wklejona lista dziesiętna z tablicy 15/16 ani B.1 | kod własny |

Wzorzec testowy: CLI `ffmpeg` (`mp3float` i `mp2float`; libmp3lame oraz natywny `mp2` tylko do generowania plików). Nie jest linkowany. Samo porównanie PCM nie przenosi licencji FFmpeg. **To nie jest ocena prawna.**

## 3. Wzorce testowe (poza wydaniem)

FFmpeg (LGPL; własny klon instrumentowany w `~/Sauti-tools`), FAAD2 (GPL, ładowany przez `dlopen` w `tools/sauti_faad_oracle.c`), libfdk-aac (licencja Fraunhofera; dekoder i enkoder `fdkaac` tylko do generowania strumieni testowych). **Żaden z nich nie może być częścią wydawanego pakietu ani linkowany do biblioteki**; używane są wyłącznie w narzędziach i skryptach testowych, które nie wchodzą do wydania. Wyniki porównań (liczby dB) nie przenoszą na Sauti żadnej licencji.

## 4. Kolejność działań (uzgodniona)

1. Teraz: ten wykaz + usunięcie współdzielonego stanu (zrobione dla AAC).
2. Ocenić **każdą tablicę osobno** (nie wszystkie liczby podlegają ochronie): dla tabel normatywnych potrzebne jest **źródło niezależne od FFmpeg**, czyli norma ISO/IEC 14496-3 (jej zakup lub dostęp po stronie właściciela projektu). Do tego czasu tablice z sekcji 1 oznaczone jako „izolować" trafiają do osobnego modułu `sauti-tables`.
3. Sprawdzić licencję każdego źródła, sposób łączenia i możliwość zastąpienia komponentu LGPL przez użytkownika (to samo wydzielenie nie wystarcza).
4. Przepisać `sbr_gain_limit_partition` i inne moduły z komentarzem „follow FFmpeg" wg normy, jeśli przegląd wykaże odtworzenie z FFmpeg.
5. Wyłączyć z wydania adapter FFmpeg i kod badawczy.
6. Przed wydaniem: przegląd prawnika (w tym patenty AAC).
