# Odbiór VGM/VGZ POKEY • 2026-12-30

Zakres obejmuje podzbiór VGM 1.61, 1.70 i 1.71 opisany w
`src/decoders/retro/atari8/atari8_vgm.h`, z jednym lub dwoma POKEY.
SDK przyjmuje również VGZ. Inne układy i ogólne strumienie DAC
pozostają poza zakresem. Identyfikator `vgm-pokey-experimental` pozostaje
dla zgodności. O statusie decydują flagi rejestru.

## Pełne przebiegi

* 30 nagrań 1.61 z listy `tests/vgm_pokey_corpus_sources.json`, dodatkowo
  12 przebiegów z powtórzeniem pętli. SDK przy 44,1 kHz przeszło
  42 konfiguracje w obu kontenerach. Łącznie 129 173 336 ramek licząc
  każdą konfigurację raz. Identyczne PCM VGM i VGZ, zgodność długości
  z libvgm, seek wokół pętli, odrzucony seek, reset i EOF.
* Analiza widma według `tests/probe_atari8_vgm_spectrum.py` przeszła
  dla 42 konfiguracji. Mediana podobieństwa 0,9699, minimum 0,8997,
  mediana stosunku poziomów 0,9796. Porównanie z libvgm uwzględnia
  różnice fazy, poziomu i miksowania. Sauti rozdziela dwa układy na
  lewy i prawy kanał. Nie wymagamy identycznych próbek z libvgm.
* Niezależny odczyt poleceń i porównanie cyfrowe z C012294 dla 30
  pierwszych przebiegów dało zero rozbieżności przy 82 363 zapisach,
  1 238 210 250 zegarach i 1 889 056 105 krokach układów. Warunki
  inicjalizacji i ograniczenia IRQ opisuje ATARI8_VGM_REAL_CORPUS.md.
* Rozszerzone nagłówki 1.70 i 1.71 sprawdzono syntetycznie z libvgm
  dla 144 konfiguracji przy 8, 44,1 i 48 kHz. Po 1 382 064 ramek
  na wariant implementacji. Skróty PCM zgodne między C i NASM.

## Powtórzenie testów

Użyj lokalnego manifestu opisanego w ATARI8_VGM_REAL_CORPUS.md.
Skrypt sprawdza skróty wejść i eksportuje ślady do nowego katalogu.
Samo odtworzenie śladów w C012294 było osobnym pomiarem lokalnym.
Poniższe polecenia nie powtarzają porównania zegar po zegarze.
Testy regresji wykonano z ASan i UBSan, bez LeakSanitizer.

```sh
python3 tests/check_atari8_vgm_digital.py "$MANIFEST" "$TRACE_OUT"
python3 tests/probe_atari8_vgm_corpus.py "$MANIFEST" --probe "$PROBE" --reference "$VGM_LIBVGM_RENDERER" --out "$OUT" --rate 44100 --workers 2
python3 tests/probe_atari8_vgm_spectrum.py "$OUT"
export ASAN_OPTIONS=detect_leaks=0
make test-atari8-vgm
make -f tests/atari8_whole.mk test-atari8-release test-maktabasauti-vgm
for mode in 0 1; do
  PORTABLE=$mode VGM_LIBVGM_RENDERER="$VGM_LIBVGM_RENDERER" ATARI8_VGM_EXTRA_PLAYBACK_OUT="$OUT-extra-$mode" sh tests/run_atari8_vgm_extra_playback.sh
done
```
