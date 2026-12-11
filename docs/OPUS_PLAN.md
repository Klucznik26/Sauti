# Opus w MaktabaSauti: stan i plan (2026-11-26)

## Stan
**MaktabaSauti nie ma dekodera Opus.** Rejestr (`mks_legacy.c`) go nie zawiera; jedyny ślad to `sauti_decoder_opus.c` w starym odtwarzaczu, który działa wyłącznie po zbudowaniu z `SAUTI_HAVE_OPUSFILE` (libopusfile + libopus + libogg, nie dołączone do repozytorium). Plik `.opus` zrobiony libopusem jest przez CLI odrzucany („no codec recognised the data”). Opus jest dziś najważniejszym kodekiem po AAC (rozmowy, strumienie, YouTube / WebM, Discord, Signal), a licencja (BSD-3, RFC 6716 z pełnym kodem referencyjnym) pozwala na własną implementację z zachowaniem noty.

## Zakres (RFC 6716, RFC 7845 = Ogg Opus)
1. **Ogg Opus:** `OpusHead` (wersja, kanały, pre-skip, częstotliwość wejściowa, output gain Q7.8, mapping family 0 / 1 / 255 z tablicą kanałów), `OpusTags`, przycięcie początku o pre-skip, koniec z granulepos (jak Vorbis: ostatnia strona skraca), łańcuchy, przewijanie z 80 ms preroll; wyjście zawsze 48 kHz.
2. **Dekoder zakresowy** (RFC 6716 4.1), jedna wspólna warstwa dla SILK i CELT.
3. **CELT** (4.3): energia pasm (gruba / drobna, predykcja czasowa i międzypasmowa), alokacja bitów (tablice `band_allocation`, `cache_caps`, trim, skip, intensity, dual stereo), PVQ (`cwrs` odtwarzanie wektorów), rozpraszanie (spreading) i składanie widma (folding), anti-collapse, filtr tonowy (pitch pre/post filter, comb), preemfaza, MDCT 120 – 960 z oknem niskonakładkowym i krótkimi blokami (interleave).
4. **SILK** (4.2): zakresy NB / MB / WB (8 / 12 / 16 kHz), LSF (NLSF) z książkami kodowymi i stabilizacją, LTP, szum ekscytacji (pulse shell coding, LCG), stereo przez predykcję M/S, interpolacja NLSF, resampler do 48 kHz (FIR wymagany przez normę tylko co do wyniku, nie struktury).
5. **Hybryda** SILK + CELT (SWB / FB 10 / 20 ms), przełączanie trybu z redundancją (transition frames), PLC (utrata pakietu).
6. Kody pakietów 0 – 3 (jedna / dwie ramki, VBR / CBR, padding), długości ramek 2,5 – 60 ms.

## Wzorzec i kontrola
Dostępny w systemie: **FFmpeg z dekoderem libopus** (`-c:a libopus`, referencyjny libopus; kodery `libopus` do generowania plików: tryby `-application voip | audio | lowdelay`, `-frame_duration`, `-b:a`, `-vbr`), więc wszystkie ścieżki (CELT-only, SILK-only, hybryda, mono / stereo, 2,5 – 60 ms, 8 – 48 kHz) da się wygenerować i porównać dokładnie jak Vorbis z libvorbisfile. Cel: ≤ 1e-3 względnie (norma dopuszcza różnice zmiennoprzecinkowe; libopus ma wersję stałoprzecinkową i zmiennoprzecinkową, wektory testowe RFC 6716 / 8251 do porównania w 16 bitach z tolerancją).

## Dane (tablice)
Z RFC 6716 (kod referencyjny jest częścią normy; licencja BSD) potrzebne są tablice: `eband5ms`, `band_allocation`, `cache_index / cache_bits / cache_caps`, `log2_frac_table`, `trim_icdf`, `spread_icdf`, `tapset_icdf`, współczynniki predykcji energii, parametry Laplace'a, okno `window120`, tablice SILK (`silk_NLSF_CB_*`, `silk_pitch_*`, `silk_LTP_*`, `silk_shell_*`, `silk_rate_levels_*`, tablice stereo, `silk_resampler_*`). Zasada jak przy tablicach libxaac: dane, nie ciała funkcji; skrypt generujący, wpis w rejestrze danych i NOTICE (BSD-3 Xiph.Org / Skype / Broadcom).

## Kolejność i szacunek pracy
1. Ogg Opus + zakres + pakiety TOC (1 – 2 dni): rozpoznanie i parsowanie bez dźwięku, testy na plikach libopus (liczba ramek, pre-skip, długość).
2. CELT-only stereo / mono (3 – 5 dni): dopiero to daje dźwięk w trybie `-application lowdelay` i przy wysokich przepływnościach.
3. SILK-only (4 – 6 dni), potem hybryda i redundancja (2 dni).
4. PLC, przewijanie, dokładność (2 dni), wektory RFC 8251.
Razem rząd 2 – 3 tygodni pracy; pierwszy użyteczny etap (CELT-only) po tygodniu. Do decyzji użytkownika, czy zaczynać od razu po domknięciu AAC.

## Stan 2026-11-28 (wykonanie)

Zrobione: koder zakresu, CELT (mono/stereo, 2,5–20 ms, wszystkie pasma, PLC wysokościowe i szumowe, post-filtr, anty-kolaps), SILK (8/12/16 kHz, 10–60 ms, mid/side, LBRR, PLC, CNG, resampler do 48 kHz), hybryda, przejścia z kolejnością jak w libopus, redundancja, DTX, moduł Ogg Opus (łańcuchy, pre-skip, końcowe przycięcie z granule, wzmocnienie z nagłówka, tagi, seek: preroll 0,5 s dla CELT i 10 s gdy są pakiety SILK, bo zimny start SILK zbiega do bitowej równości nawet po ponad 1 s).
Koder zakresu (RFC 6716 §4.1) jest w NASM: `src/decoders/modern/opus/sauti_opus_range.asm`. C w `sauti_opus_range.c` zostawia allocatory; `src/portable/sauti_opus_range_portable.c` jest dla `PORTABLE=1` / MSan.
CELT inverse MDCT (rekurencyjne FFT 2/3/4/5, okno, OLA) i de-emfaza: `sauti_opus_celt_imdct.asm` + `src/portable/sauti_opus_celt_imdct_portable.c`.
CELT comb / pitch post-filter: `sauti_opus_celt_comb.asm` + `src/portable/sauti_opus_celt_comb_portable.c`.
CELT Haar, renormalizacja, denormalizacja pasm i stereo merge: `sauti_opus_celt_bands.asm` + `src/portable/sauti_opus_celt_bands_portable.c`.
CELT spreading (exp-rotation, Hadamard): `sauti_opus_celt_spread.asm` + `src/portable/sauti_opus_celt_spread_portable.c`.
CELT PLC (LPC, autokorelacja, FIR, IIR): `sauti_opus_celt_plc.asm` + `src/portable/sauti_opus_celt_plc_portable.c`.
CELT PVQ: `sauti_opus_celt_pvq.asm` + `src/portable/sauti_opus_celt_pvq_portable.c`.
CELT energia pasm (Laplace, coarse/fine/finalise): `sauti_opus_celt_energy.asm` + `src/portable/sauti_opus_celt_energy_portable.c`.
CELT alokacja bitów, bits2pulses/pulses2bits i TF: `sauti_opus_celt_alloc.asm` + `src/portable/sauti_opus_celt_alloc_portable.c`.
CELT theta / compute_qn / bitexact cos-tan: `sauti_opus_celt_theta.asm` + `src/portable/sauti_opus_celt_theta_portable.c`.
CELT kształt pasm (`quant_band*`, `quant_partition`): `sauti_opus_celt_qband.asm` + `src/portable/sauti_opus_celt_qband_portable.c`.
CELT anti-collapse: `sauti_opus_celt_collapse.asm` + `src/portable/sauti_opus_celt_collapse_portable.c`.
CELT pitch search (downsample / 4× i 2× korelacja / PLC): `sauti_opus_celt_pitch.asm` + `src/portable/sauti_opus_celt_pitch_portable.c`.
SILK NLSF/LPC (nlsf_decode, nlsf2a, bwexpander, filtr analizy, inverse pred gain, sum_sqr_shift): `sauti_opus_silk_nlsf.asm` + `src/portable/sauti_opus_silk_nlsf_portable.c`.
SILK pulse shell (decode_pulses, shell decoder, znaki): `sauti_opus_silk_pulses.asm` + `src/portable/sauti_opus_silk_pulses_portable.c`.
SILK resampler do 48 kHz (up2 HQ IIR + 12-fazowy FIR): `sauti_opus_silk_resample.asm` + `src/portable/sauti_opus_silk_resample_portable.c`.
SILK stereo M/S (decode predyktora, mid/side → L/R): `sauti_opus_silk_stereo.asm` + `src/portable/sauti_opus_silk_stereo_portable.c`.
SILK decode_core (ekscytacja, LTP, synteza LPC): `sauti_opus_silk_core.asm` + `src/portable/sauti_opus_silk_core_portable.c`.
SILK PLC i CNG (reset, conceal, glue, comfort noise): `sauti_opus_silk_plc.asm` + `src/portable/sauti_opus_silk_plc_portable.c`.
SILK indices i parameters (gains, pitch, interpolacja NLSF, LTP VQ): `sauti_opus_silk_params.asm` + `src/portable/sauti_opus_silk_params_portable.c`.
SILK decode_frame, set_fs i dec_reset: `sauti_opus_silk_frame.asm` + `src/portable/sauti_opus_silk_frame_portable.c`.
SILK decode pakietu (kanały, stereo, resample) i reset: `sauti_opus_silk_decode.asm` + `src/portable/sauti_opus_silk_decode_portable.c`.
CELT `quant_all_bands`: `sauti_opus_celt_allbands.asm` + `src/portable/sauti_opus_celt_allbands_portable.c`.
CELT synteza (denormalizacja + pętla IMDCT + nasycenie) i prefilter fold: `sauti_opus_celt_synth.asm` + `src/portable/sauti_opus_celt_synth_portable.c`.
CELT PLC-lost (`celt_decode_lost`): `sauti_opus_celt_lost.asm` + `src/portable/sauti_opus_celt_lost_portable.c`.
CELT decode pakietu (`celt_decode`): `sauti_opus_celt_decode.asm` + `src/portable/sauti_opus_celt_decode_portable.c`.
CELT stan (`new` / `free` / `reset` / okno / conceal / tabele MDCT): `sauti_opus_celt_state.asm` + `src/portable/sauti_opus_celt_state_portable.c`.
SILK `new` / `free`: `sauti_opus_silk_decode.asm` (razem z packet decode / reset).
Opus packet parse, hybrid, fade i dekoder `new` / `free` / `reset` / `decode` / `conceal`: `sauti_opus_decoder.asm` + `src/portable/sauti_opus_decoder_portable.c`.
Ogg CRC, ident, probe, wzmocnienie z nagłówka, demux stron, OpusTags, parse_link, load, produce, fill_info, read, seek, open/close/tagi: `sauti_opus_ogg.asm` + `src/portable/sauti_opus_ogg_portable.c`. C w `maktabasauti_opus.c` zostawia tablicę callbacków MaktabaSauti (probe z innym ABI).
Test: `make test-opus` (fixtury `tests/data/opus`, fuzz rdzenia, uszkodzenia). Narzędzia lokalne (poza repo): generator losowych trybów na libopus.
Rodzina odwzorowania 1/255 (multistream, samodzielnie ograniczane pakiety RFC 6716 App B, tablica kanałów, miks do PCM, 255 = cisza) jest w `sauti_opus_ogg.asm`. Czas trwania pakietu Ogg bierze się z pierwszego strumienia (self-delimited gdy N>1); SILK do prerollu skanuje wszystkie strumienie. Dla >2 kanałów `channel_mask = 0` (kolejność Vorbis/Opus, nie WAVE). Limit pakietu 1275×255+4096.
FEC z LBRR przy dziurach w Ogg: `parse_link` wylicza `Pkt.hole` z luki granule tylko gdy `L->holes`; `produce` najpierw dekoduje LBRR następnego pakietu (`decode_fec`), potem PLC, potem sam pakiet. Fixtury: `silk_hole` (NB mono), `silk_st_hole` (WB stereo), `hybrid_mo_hole` (hybryda mono), `hybrid_st_hole` (hybryda/SILK stereo). Wzorzec PCM: libopus `opus_decode_float` FEC, potem pakiet (opusdec skraca plik).
Łańcuchy Ogg: `end_link` po wyczerpaniu linku woła `setup_link` następnego i zawsze zwraca `E_FORMAT_CHANGED` (jak Vorbis), także gdy liczba kanałów się nie zmienia. Test `check_chain`: `chain_same` (stereo CELT+SILK), `chain_diff` (mono+stereo), `chain_surr` (rodzina 1, 3 ch, potem rodzina 0 stereo).
R128: `rewind` dodaje `R128_TRACK_GAIN` (albo `R128_ALBUM_GAIN`, gdy tracku nie ma) do `gain_q8` nagłówka i woła `gain_of`. ReplayGain Vorbis / ID3 poza modułem. Fixtury `r128_track` / `r128_album` / `r128_both` / `r128_combo`.
Odczyt strumieniowy: host bez `input_flags` albo z `INPUT_SEEKABLE` wczytuje plik przy open. Host live (flagi są i nie ma SEEKABLE) ciągnie strony Ogg na żądanie; `total_frames = UNKNOWN_LENGTH`, flaga `STREAM_LIVE`, `seek`/`reset` = `E_NOT_SEEKABLE`, `E_WOULD_BLOCK` jest wznawialny. Test `check_stream` (7-bajtowe odczyty, `WOULD_BLOCK` co 5 wywołań) na `celt_mo_20`, `silk_nb_mo_20`, `surr_3`, `silk_hole`. Zużyte strony Ogg, ładunki i wiersze `Pkt` są zrzucane (`trim_live`; Ogg zostawia ostatni `has_g` jako kotwicę granule i bieżącą stronę, żeby dziury LBRR się zgadzały), więc `file`/`blob`/tablica pakietów zostają O(strona); test `check_live_trim` na `live_long` (16 s, >64 KiB) pilnuje `file_n` i `blob_n` ≤ 64 KiB oraz `pkt_n` ≤ 256 przy pełnym PCM.
Downmix: opcja hosta `opus.downmix` = `stereo`/`on`/`1`/`2` zwija rodzinę 1 (3–8 ch, kolejność Vorbis, ITU-R BS.775: środek i surround × 1/√2, LFE × 1/2) do stereo po miksie i gain; rodzina 255 to even/odd z 1/√n niesilnych pozycji mapy. Domyślnie wyłączone (`surr_*` zostają pełnokanałowe). Test `check_downmix` na surr_3/4/51/71/3_sil/255 i no-op stereo.
Stos portable: `make PORTABLE=1 OBJDIR=build_portable test-opus` (cel `test-opus-portable`) linkuje bliźniaki C z `src/portable/` zamiast NASM. Fixtury `real_st` (opusenc 96 kbit/s stereo, CELT FB) i `real_speech` (`--speech` 24 kbit/s mono, hybryda) to treść mieszana / mowa, wzorzec `opusdec --float --rate 48000`.
Wektory RFC 8251: `tests/data/opus/rfc8251/testvector01.bit`–`12.bit` (zrzut opus_demo; PCM `.dec` poza repo). Test `check_rfc8251` dekoduje wszystkie pakiety i przy `libopus.so.0` porównuje float z libopusem (tol 2e-6).
WebM/Matroska Opus: `maktabasauti_opus_webm.c` + `sauti_opus_webm.asm` + `src/portable/sauti_opus_webm_portable.c`. CodecID `A_OPUS`, CodecPrivate = OpusHead, CodecDelay = pre-skip w nanosekundach, DiscardPadding przycina koniec. SimpleBlock/Block z lacingiem Xiph/EBML/stałym. Fail-closed na ContentEncodings. Rodzina 0/1/255 jak w Ogg. Test `check_webm` (odczyt, seek z prerollem, reset, wyciek) na `celt_st_20`/`celt_mo_20`/`silk_nb_mo_20`/`silk_mb_st_20`/`hybrid_fb_st_10`/`real_st`/`surr_3`/`surr_4`/`surr_51`/`surr_71`/`surr_255`/`surr_3_sil` `.webm` vs te same `.f32`. Test `check_webm_lacing` składa w pamięci SimpleBlocki z lacingiem Xiph / EBML / stałym z pakietów `celt_mo_20.opus` (ostatni BlockGroup + DiscardPadding) i porównuje PCM z `celt_mo_20.f32`. Test `check_webm_reject`: ContentEncodings, brak `A_OPUS`, pusty CodecPrivate, urwany prefiks. Sonda 90 przy EBML+`A_OPUS`. Host z `INPUT_SEEKABLE` wczytuje plik przez `read` na open. Host bez tej flagi ciągnie klastry przyrostowo (`UNKNOWN_LENGTH`, `STREAM_LIVE`, seek/reset `E_NOT_SEEKABLE`, `E_WOULD_BLOCK`); `trim_live` zrzuca zdemuksowany EBML, zużyte ładunki i wiersze `WPkt` (`live_long.webm`, `pkt_n` ≤ 256). Tagi: SimpleTag Name+String oraz Info/Title (ffmpeg `-metadata title=` ląduje w Info, nie w TITLE SimpleTag) przez `get_tag` jak komentarze Ogg (pierwsze dopasowanie bez rozróżniania wielkości liter; brak klucza = `E_UNSUPPORTED_FEATURE`). Test `check_webm_tags` na `celt_mo_20_tags.webm`. Flaga `HAS_TAGS`.
