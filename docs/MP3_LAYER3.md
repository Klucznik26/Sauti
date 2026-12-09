# MPEG-1 Layer III — własny dekoder

Data: 2026-12-09. Gałąź robocza: `mp3`.

## Zakres

Dekoder czyta tylko MPEG-1 Layer III (32 / 44,1 / 48 kHz): nagłówek, informację poboczną, współczynniki skalowania, Huffmana, requantyzację, stereo (MS i intensity), przestawienie bloków krótkich, antyaliasing, IMDCT 36/12, odwrócenie nieparzystych podpasm i syntezę polifazową. Jedna ramka to 1152 próbki na kanał.

Poza tym pakietem zostają: MPEG-2 i MPEG-2.5, free format, warstwy I i II, deemfaza (pole emphasis jest ignorowane), sprawdzanie CRC (dwa bajty są omijane) oraz podpięcie pod `sauti_decoder_mp3_ops`. Odtwarzacz nadal idzie przez dotychczasowy adapter. Ten dekoder go nie zastępuje.

minimp3 nie jest źródłem, nie jest linkowany i nie jest włączany do tego pliku. Kod dekodera jest własny, wg ISO/IEC 11172-3. Suma wiersza macierzy syntezy i suma co 32 próbki okna są w NASM (`sauti_mp3_synth.asm`); ten sam wynik daje `src/portable/sauti_mp3_synth_portable.c`. Reszta, w tym IMDCT, jest w C.

Przy czystym MS od global_gain odejmowane są 2 (to `1/sqrt(2)`), a potem jest zwykłe L=M+S, R=M-S. Przy MS razem z intensity wzmocnienie nie jest ruszane: pasma intensity idą stosunkiem sin/cos, reszta dostaje `1/sqrt(2)` na motylku. Intensity jest liczone przed przestawieniem bloków krótkich.

Wzorzec liczbowy to wyłącznie CLI: `ffmpeg -c:a mp3float`. FFmpeg nie jest linkowany. Pochodzenie tablic: `docs/POCHODZENIE_DANYCH.md`. To nie jest ocena prawna.

## Odbiór

Z katalogu repozytorium, przy dostępnym `ffmpeg` z `libmp3lame`:

```sh
make test-mp3-layer3
make test-portable-equivalence
```

`test-mp3-layer3` nie wchodzi w domyślne `all` ani `test`. Koduje krótkie sygnały libmp3lame (mono, stereo niezależne, joint, 32/44,1/48 kHz) z `-write_xing 0` i porównuje float z `mp3float`. Próg 2e-4. Bufor bez ramki MPEG-1 Layer III zwraca -1. ASan/UBSan i wykrywanie wycieków są w tej regule.

Sprawdzone 2026-12-09: siedem konfiguracji, najgorsza różnica około 1,5e-6. `test-portable-equivalence`: 664060 przypadków, 0 różnic. Krótkie bloki składają trzy okna IMDCT-12 tak, że pierwsze 6 próbek to sam poprzedni ogon, a górne 6 tego ogona ten blok zastępuje.
