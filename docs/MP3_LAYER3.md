# Layer III — własny dekoder

Data: 2026-12-09. Gałąź robocza: `mp3`.

## Zakres

`sauti_mp3_decode_layer3` czyta MPEG-1, MPEG-2 i MPEG-2.5 Layer III: nagłówek, informację poboczną, współczynniki skalowania, Huffmana, requantyzację, stereo (MS i intensity), przestawienie bloków krótkich, antyaliasing, IMDCT 36/12, odwrócenie nieparzystych podpasm i syntezę polifazową. MPEG-1 ma dwie granulki, 1152 próbki na ramkę (32 / 44,1 / 48 kHz). MPEG-2 i 2.5 mają jedną granulkę, 576 próbek (22,05 / 24 / 16 kHz oraz 11,025 / 12 / 8 kHz), `scalefac_compress` na 9 bitach i preflag wynikający z tego pola. `sauti_mp3_decode_mpeg1` zostawia strumień przy pierwszej ramce LSF.

`sauti_decoder_mp3_ops` ma nazwę `mp3` i woła `sauti_mp3_open`, `sauti_mp3_read`, `sauti_mp3_seek` oraz `sauti_mp3_close`. Przewinięcie w tył odtwarza stan od pierwszej ramki (nakładanie MDCT zależy od wszystkich wcześniejszych).

Pierwsza ramka ze znacznikiem `Xing` albo `Info` i identyfikatorem `LAME`, `Lavc` albo `Lavf` jest dekodowana (zbiornik bitów i nakładanie zostają), a potem PCM jest obcinane. Pole delay w znaczniku nie zawiera opóźnienia filtra polifazowego: z przodu odpada jedna ramka znacznika, delay i 529 próbek, z tyłu padding minus 529. Tak ustawia się okno na `mp3float`. Gdy paddingu jest mniej niż 529 albo znacznika nie ma, długość zostaje pełna. Przy CRC LAME 3.100 kładzie ten znacznik dwa bajty wcześniej, na końcu side info. Szukamy magii w obu miejscach.

Gdy bit ochrony jest zgaszony, CRC-16 z ISO 11172-3 (wielomian x^16+x^15+x^2+1, start 0xFFFF) obejmuje dolne 16 bitów nagłówka i side info. Niezgodność nie kończy pliku: ta ramka wychodzi jako cisza długich bloków, a jej main data i tak wchodzi do zbiornika.

Free format (`bitrate_index` 0) nie niesie długości ramki. Dekoder uczy się jej z następnego nagłówka tej samej wersji i częstotliwości, a potem trzyma rozmiar bez bitu paddingu. Górna granica to 640 kb/s (tyle przyjmuje LAME, nie norma). Sama jedna ramka, bez kolejnego nagłówka, jest odrzucana. `ffmpeg` takiego pliku nie otwiera.

Poza tym pakietem zostają warstwa I oraz deemfaza (pole emphasis jest ignorowane). MPEG-1 Layer II ma osobny odczyt jednorazowy `sauti_mp3_decode_layer2`. Odtwarzacz i sonda nadal otwierają tylko Layer III. Nagłówki minimp3 zostają w `third_party/minimp3` i nie wchodzą do linkowania.

minimp3 nie jest źródłem i nie jest linkowany. Kod dekodera jest własny, wg ISO/IEC 11172-3 i 13818-3. Suma wiersza macierzy syntezy i suma co 32 próbki okna są w NASM (`sauti_mp3_synth.asm`); ten sam wynik daje `src/portable/sauti_mp3_synth_portable.c`. Reszta, w tym IMDCT, jest w C.

Przy czystym MS od global_gain odejmowane są 2 (to `1/sqrt(2)`), a potem jest zwykłe L=M+S, R=M-S. Przy MS razem z intensity wzmocnienie nie jest ruszane: w MPEG-1 pasma intensity idą stosunkiem sin/cos, w LSF czynnikiem `2^(e/4)` z parzystości pozycji; reszta dostaje `1/sqrt(2)` na motylku. Intensity jest liczone przed przestawieniem bloków krótkich. Blok mieszany ma antyaliasing tylko między podpasmami 0 i 1, a IMDCT długi tylko na tych dwóch, także przy 8 kHz.

Wzorzec liczbowy to CLI `ffmpeg -c:a mp3float`. Free format `mp3float` odrzuca, więc ten przypadek jest porównywany ze zwykłym plikiem LAME o tym samym bitrate. FFmpeg nie jest linkowany. Pochodzenie tablic: `docs/POCHODZENIE_DANYCH.md`. To nie jest ocena prawna.

`sauti_mp3_decode_layer2` czyta MPEG-1 Layer II (32 / 44,1 / 48 kHz, 1152 próbek na ramkę): alokację z tablic B.2a–B.2d, scfsi, współczynniki skalowania i próbki podpasm, potem ten sam filtr polifazowy co Layer III, bez odwracania nieparzystych podpasm i bez zbiornika bitów. Bitrate w nagłówku tablicy jest na kanał. Joint stereo jest w składni (granica `(mode_extension+1)*4`). Słowo CRC, jeśli jest, jest pomijane i nie jest sprawdzane. Free format, MPEG-2 Layer II i warstwa I są odrzucane. Plik Layer II nie przechodzi przez `sauti_mp3_decode_layer3`.

## Odbiór

Z katalogu repozytorium, przy dostępnym `ffmpeg` z `libmp3lame` i przy `/usr/bin/lame`:

```sh
make test-mp3-layer3
make test-mp2-layer2
make test-portable-equivalence
```

`test-mp3-layer3` nie wchodzi w domyślne `all` ani `test`. Koduje krótkie sygnały libmp3lame (mono, stereo niezależne, joint; MPEG-1 oraz MPEG-2/2.5). Siedemnaście plików ma `-write_xing 0`, cztery kolejne (`g441`, `g441js`, `g22`, `g8`) mają znacznik Info. Trzy pliki z `lame -p` (`c441`, `c441s`, `c22`) mają CRC na każdej ramce. Trzy pary `--freeformat` (`f441`, `f441s`, `f22`) są porównywane ze zwykłym plikiem LAME o tym samym bitrate, bo `mp3float` free format odrzuca. Porównanie ze wzorcem jest z progiem 2e-4. Ten sam plik jest czytany strumieniem: cały bufor, po `seek(0)`, ogon po `seek` na jedną trzecią i odmowa pozycji za końcem muszą być bit w bit z odczytem jednorazowym. Bufor bez ramki Layer III zwraca -1. Wejście `sauti_mp3_decode_mpeg1` odrzuca plik LSF. Odwrócenie jednego bitu słowa CRC ramki ze środka pliku zostawia długość i zmienia PCM. ASan/UBSan i wykrywanie wycieków są w tej regule.

Sprawdzone 2026-12-09: siedem konfiguracji MPEG-1, najgorsza różnica około 1,5e-6, oraz dziesięć konfiguracji MPEG-2/2.5 (22,05–8 kHz), najgorsza około 2,7e-6. Cztery pliki ze znacznikiem Info i trzy z `lame -p` mają tę samą długość co `mp3float` i różnicę rzędu 1e-6. Bit CRC ramki ze środka zmienia PCM (różnica rzędu 0,5) i nie zmienia długości. Trzy pliki free format są bit w bit równe zwykłemu LAME o tym samym bitrate (po obcięciu ciszy), a ten zwykły plik mieści się w progu wobec `mp3float`. Sam nagłówek free format w buforze 2000 B jest odrzucany. Strumień zgadza się z odczytem jednorazowym. `test-portable-equivalence`: 664060 przypadków, 0 różnic. Krótkie bloki składają trzy okna IMDCT-12 tak, że pierwsze 6 próbek to sam poprzedni ogon, a górne 6 tego ogona ten blok zastępuje.

`test-mp2-layer2` nie wchodzi w domyślne `all` ani `test`. Koduje krótkie sygnały natywnym `ffmpeg` `mp2` i porównuje z `mp2float`, próg 2e-4. Siedemnaście plików MPEG-1 (mono i stereo niezależne, 32 / 44,1 / 48 kHz, w tym bitrate 32 i 48 kb/s na kanał) mieści się w progu; najgorsza różnica około 1,6e-6. Te pliki nie mają bitu ochrony i nie są joint stereo. Nagłówek Layer III jest odrzucany. Plik 22,05 kHz jest odrzucany. `sauti_mp3_decode_layer3` na pliku Layer II zwraca -1.
