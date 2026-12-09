# Layer III — własny dekoder

Data: 2026-12-09. Gałąź robocza: `mp3`.

## Zakres

`sauti_mp3_decode_layer3` czyta MPEG-1, MPEG-2 i MPEG-2.5 Layer III: nagłówek, informację poboczną, współczynniki skalowania, Huffmana, requantyzację, stereo (MS i intensity), przestawienie bloków krótkich, antyaliasing, IMDCT 36/12, odwrócenie nieparzystych podpasm i syntezę polifazową. MPEG-1 ma dwie granulki, 1152 próbki na ramkę (32 / 44,1 / 48 kHz). MPEG-2 i 2.5 mają jedną granulkę, 576 próbek (22,05 / 24 / 16 kHz oraz 11,025 / 12 / 8 kHz), `scalefac_compress` na 9 bitach i preflag wynikający z tego pola. `sauti_mp3_decode_mpeg1` zostawia strumień przy pierwszej ramce LSF.

`sauti_decoder_mp3_ops` ma nazwę `mp3` i woła `sauti_mp3_open`, `sauti_mp3_read`, `sauti_mp3_seek` oraz `sauti_mp3_close`. Przewinięcie w tył odtwarza stan od pierwszej ramki (nakładanie MDCT zależy od wszystkich wcześniejszych).

Pierwsza ramka ze znacznikiem `Xing` albo `Info` i identyfikatorem `LAME`, `Lavc` albo `Lavf` jest dekodowana (zbiornik bitów i nakładanie zostają), a potem PCM jest obcinane. Pole delay w znaczniku nie zawiera opóźnienia filtra polifazowego: z przodu odpada jedna ramka znacznika, delay i 529 próbek, z tyłu padding minus 529. Tak ustawia się okno na `mp3float`. Gdy paddingu jest mniej niż 529 albo znacznika nie ma, długość zostaje pełna.

Poza tym pakietem zostają: free format (sonda go przyjmuje, otwarcie odmawia), warstwy I i II, deemfaza (pole emphasis jest ignorowane) i sprawdzanie CRC (dwa bajty są omijane). Nagłówki minimp3 zostają w `third_party/minimp3` i nie wchodzą do linkowania.

minimp3 nie jest źródłem i nie jest linkowany. Kod dekodera jest własny, wg ISO/IEC 11172-3 i 13818-3. Suma wiersza macierzy syntezy i suma co 32 próbki okna są w NASM (`sauti_mp3_synth.asm`); ten sam wynik daje `src/portable/sauti_mp3_synth_portable.c`. Reszta, w tym IMDCT, jest w C.

Przy czystym MS od global_gain odejmowane są 2 (to `1/sqrt(2)`), a potem jest zwykłe L=M+S, R=M-S. Przy MS razem z intensity wzmocnienie nie jest ruszane: w MPEG-1 pasma intensity idą stosunkiem sin/cos, w LSF czynnikiem `2^(e/4)` z parzystości pozycji; reszta dostaje `1/sqrt(2)` na motylku. Intensity jest liczone przed przestawieniem bloków krótkich. Blok mieszany ma antyaliasing tylko między podpasmami 0 i 1, a IMDCT długi tylko na tych dwóch, także przy 8 kHz.

Wzorzec liczbowy to wyłącznie CLI: `ffmpeg -c:a mp3float`. FFmpeg nie jest linkowany. Pochodzenie tablic: `docs/POCHODZENIE_DANYCH.md`. To nie jest ocena prawna.

## Odbiór

Z katalogu repozytorium, przy dostępnym `ffmpeg` z `libmp3lame`:

```sh
make test-mp3-layer3
make test-portable-equivalence
```

`test-mp3-layer3` nie wchodzi w domyślne `all` ani `test`. Koduje krótkie sygnały libmp3lame (mono, stereo niezależne, joint; MPEG-1 oraz MPEG-2/2.5). Siedemnaście plików ma `-write_xing 0`, cztery kolejne (`g441`, `g441js`, `g22`, `g8`) mają znacznik Info. Porównanie jest z `mp3float`, próg 2e-4. Ten sam plik jest czytany strumieniem: cały bufor, po `seek(0)`, ogon po `seek` na jedną trzecią i odmowa pozycji za końcem muszą być bit w bit z odczytem jednorazowym. Bufor bez ramki Layer III zwraca -1. Wejście `sauti_mp3_decode_mpeg1` odrzuca plik LSF. ASan/UBSan i wykrywanie wycieków są w tej regule.

Sprawdzone 2026-12-09: siedem konfiguracji MPEG-1, najgorsza różnica około 1,5e-6, oraz dziesięć konfiguracji MPEG-2/2.5 (22,05–8 kHz), najgorsza około 2,7e-6. Cztery pliki ze znacznikiem Info mają tę samą długość co `mp3float` i różnicę rzędu 1e-6. Strumień zgadza się z odczytem jednorazowym. `test-portable-equivalence`: 664060 przypadków, 0 różnic. Krótkie bloki składają trzy okna IMDCT-12 tak, że pierwsze 6 próbek to sam poprzedni ogon, a górne 6 tego ogona ten blok zastępuje.
