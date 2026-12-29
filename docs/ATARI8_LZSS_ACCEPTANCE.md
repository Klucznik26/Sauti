# Odbiór LZSS POKEY w Sauti i MaktabaSauti

Stan 29.12.2026. Odbiór trwa. Deskryptory eksperymentalne zachowują flagę.

## Kryteria

1. Dla current i legacy sprawdzić presety 8/12/16 i 114 układów custom.
   Porównać każdy odtworzony wiersz z wejściem niezależnego kompresora.
   Osobno wskazać zakres porównania z [playerem 6502](ATARI8_LZSS_ORIGINAL_PLAYER.md)
   oraz warianty VUPlayer. Rozróżniać ogony o znanej i nieznanej długości.
2. Dla ustalonej macierzy PAL/NTSC porównać cyfrowe wyjścia POKEY bez
   różnic. Dla PCM podać niezależny model, wyrównanie i tolerancję.
   [Porównania z SAP-R](ATARI8_LZSS_V48_CORPUS.md) wymagają identycznych
   próbek i sprawdzają spójność wewnętrzną.
3. Sprawdzić publiczne dekodery buforowany, strumieniowy i custom, wybór
   profilu, długość, EOF, seek i reset względem liniowego PCM, pętle,
   wejścia bez przewijania oraz uszkodzone dane. Uruchomić ASan, UBSan
   i LSan dla C oraz porównać ścieżki przenośną i NASM.
4. Przed zmianą statusu sprawdzić ograniczenia i wyniki każdego wariantu.

## VUPlayer z podaną długością

Gdy aplikacja podawała `lzss.frames`, adapter pomijał próbne dekodowanie.
Bez jawnej wersji wybierał current nawet przy `lzss.pokeys=1|2`.
Tylko VUPlayer obsługuje ten parametr. Teraz wskazuje on wariant przed
pierwszym odczytem. Jawne current lub legacy z tym parametrem pozostają
błędem argumentu.

Test `vuplayer_files` w `tests/test_maktabasauti_lzss_stream.c` przed
poprawką zgłosił błąd końca strumienia przy 50 wierszach. Nowa ścieżka
obejmuje 16 kombinacji mono/stereo, PAL/NTSC, prędkości 1/2 i obecności
flag nagłówka. Sprawdza długość, całe PCM względem syntetycznego SAP-R
przy 8 kHz, EOF, dokładny skok i przejście przez koniec pętli.

Po poprawce wszystkie 16 kombinacji przeszło. Polecenie
`ASAN_OPTIONS=detect_leaks=1 sh tests/run_atari8_lzss_tests.sh` zakończyło się
kodem 0 (ASan, UBSan, LSan, custom z NASM, bez opcjonalnych wzorców).
