# VGM POKEY — niezależny odbiór czasu i diagnoza PCM

Stan: 2026-12-18. **Nie jest to zakończenie odbioru VGM ani całego celu
pięciu rodzin.** Nie zmieniono kodu dekodera, POKEY ani publicznego ABI.

Późniejszy [odbiór rzeczywistego korpusu](ATARI8_VGM_REAL_CORPUS.md)
objął pięć paczek i 30 utworów z publicznej migawki VGMRips 2024-05-18.
Poniższy raport zachowuje zakres wcześniejszych własnych strumieni.

<span style="color: #006A4E;">Ukończono: publiczne SDK VGM/VGZ ma
odtwarzalny odbiór pełnych krótkich strumieni z niezależnym rendererem
libvgm, dokładnymi długościami i kontrolą seek/reset/EOF.</span>

## Zakres dowodu

| Obszar | Wynik i ograniczenie |
| --- | --- |
| Materiał | Własne strumienie VGM 1.71, zegary 1773447 i 1789772 Hz, mono/dual, różne częstotliwości i rodzaje szumu, polecenia BB, 61/62/63/7F/66. To nie historyczne utwory ani korpus VGMRips |
| Macierz | 24 konfiguracje: 2 zegary × mono/dual × 8/44,1/48 kHz × 0/2 dodatkowe powtórzenia pętli. Każda w VGM i niezależnym gzip/VGZ |
| Czas | Pierwszy przebieg ma 3240 taktów 44100 Hz; pętla 3103. Liczbę ramek wyznacza skrypt z autorskiego scenariusza, bez parsera Sauti. Niezerowy wstęp i niecałkowite przeliczenia częstotliwości próbkowania sprawdzają zaokrąglenie długości |
| Publiczne SDK | 230344 ramki pierwszego odczytu na wariant NASM/portable, z obydwoma kontenerami. Wejście wyzerowane po open, odczyty porcjami 1/17/2048/37/511, seek na początek, środek, ogon i EOF, reset, naturalne EOF i odrzucenie seek za końcem bez zmiany pozycji |
| libvgm | Oryginalny `vgm2wav`, rdzeń POKEY MAME, S16 stereo, fade=0. Liczba powtórzeń libvgm to dodatkowe powtórzenia Sauti + 1. Wszystkie 24 długości są identyczne z niezależnym wynikiem libvgm |
| NASM/portable | ASan/UBSan/LeakSanitizer: oba przebiegi zakończone powodzeniem. Wszystkie rekordy wyników i sumy PCM są identyczne; warianty różnią się implementacją jądra kopiowania VGZ, nie rendererem POKEY |
| Kontrola negatywna | Sonda odrzuca zewnętrzną oczekiwaną długość większą o jedną ramkę. Nie dopasowuje oczekiwania do metadanych dekodera |
| Brzmienie | Zapisano surowe korelacje i RMS, bez korekty fazy, przesunięcia, polaryzacji ani dopasowania wzmocnienia. Korelacje mono: −0,1594…0,1283; dual po sprowadzeniu do mono: −0,1562…0,1043. **Zgodność próbek nie jest zaliczona** |

libvgm domyślnie miesza oba POKEY do stereo, a Sauti rozdziela je na
lewy/prawy kanał. Do diagnostyki porównuje się średnią kanałów libvgm
z mono Sauti lub średnią kanałów dual Sauti. Nie jest to wzorzec
panoramy ani dowód zgodności analogowego wyjścia. Krótkie odcinki ze
zmianami szumu i zachowanym stanem pętli nie rozstrzygają przyczyny
różnic: potrzebna jest osobna analiza zegarów, fazy, filtracji i miksera.

Dodatkowa, odtwarzalna diagnoza trzech czystych tonów przy 48 kHz
(`tests/probe_atari8_vgm_tones.py`) zawęża ten problem. Dla AUDF1
35/71/143, AUDC1=$AF, SKCTL=3 i STIMER, po jednej sekundzie odtwarzania,
oszacowania częstotliwości obu rendererów wynoszą odpowiednio około
879,685/879,687 Hz, 439,842/439,844 Hz i 219,922/219,922 Hz.
Częstotliwość mierzono między interpolowanymi przejściami przez średnią,
z pominięciem pierwszych 100 ms. Surowe korelacje całych prób wynoszą
−0,997650, −0,996914 i −0,994093: dominuje przeciwna polaryzacja.
Nie odwrócono sygnału ani nie zmieniono POKEY, aby dopasować go do MAME.
To wynik trzech trybów prostego tonu, nie pozostałych zniekształceń,
szumów, miksowania kanałów czy sprzętowego napięcia wyjściowego.

Późniejszy [odbiór polaryzacji STIMER](ATARI8_POKEY_STIMER_POLARITY.md)
wyjaśnia przeciwną fazę tych tonów: przypięty rdzeń MAME ustawia surowe
wyjścia po STIMER na 0, a Sauti na 1, zgodnie z opisem sprzętu Altirra.
Nie jest to dowód globalnej inwersji całego wyjścia Sauti. Osobne SAP-B
potwierdzają też różnicę sumowania zsynchronizowanych kanałów względem
ASAP. Nie należy traktować bitowej zgodności z każdym takim modelem
jako sprzętowej prawdy ani przenosić tej diagnozy na cały szum lub RMT.

## Wzorzec i odtwarzanie

Zewnętrzne źródło: [ValleyBell/libvgm, commit b27cbcd54955513c4a4d88b5f5ebd9e853acca0d](https://github.com/ValleyBell/libvgm/tree/b27cbcd54955513c4a4d88b5f5ebd9e853acca0d).
Archiwum codeload ma SHA-256
`571bdd4c3c3c75a210c4f16098f50c644160308a1cbc322776c90ae1d459857e`.
`player/vgmplayer.cpp` ma SHA-256
`f1661f89171fea9e674b90e99747236970f89a843bfad9d928e567030f9cdb54`,
takie samo jak wcześniejszy niezależny obserwator extra-header.

Źródła i binaria wzorca pozostają poza biblioteką. Przykład przygotowania
osobno pobranego źródła:

```sh
cmake -S /path/to/libvgm -B /path/to/libvgm-build \
  -DBUILD_LIBAUDIO=OFF -DBUILD_PLAYER=OFF -DUSE_SANITIZERS=OFF \
  -DCMAKE_BUILD_TYPE=Release
cmake --build /path/to/libvgm-build --target vgm2wav -j 4
VGM_LIBVGM_RENDERER=/path/to/libvgm-build/bin/vgm2wav \
  ATARI8_VGM_PCM_OUT=build/new-vgm-pcm-audit \
  sh tests/run_atari8_vgm_pcm_reference.sh
python3 tests/probe_atari8_vgm_tones.py \
  --probe build/new-vgm-pcm-audit/probe \
  --reference /path/to/libvgm-build/bin/vgm2wav \
  --out build/new-vgm-tone-audit
```

`PORTABLE=1` wybiera przenośne jądro VGZ. Katalog wyników musi być nowy.
Bez `VGM_LIBVGM_RENDERER` skrypt wykonuje wyłącznie odbiór SDK i kontenera,
bez niezależnego wzorca. Zmienna jest także opcjonalnym rozszerzeniem
pełnej bramki `tests/run_atari8_vgm_tests.sh`; każde jej uruchomienie
zachowuje własny nowy katalog odbioru. libvgm zbudowano w Release bez
sanitizerów; ASan/UBSan/LeakSanitizer obejmują sondę i kod Sauti.

`probe_maktabasauti_vgm_pcm` przyjmuje również osobno dostarczony plik,
częstotliwość, liczbę dodatkowych pętli i niezależnie oczekiwaną długość.
Zapisuje PCM S16 w kolejności bajtów hosta. Macierz i metryki tego odbioru
wykonano na little-endian x86-64. Raport wiąże sumy plików wejściowych,
PCM, WAV wzorca, obu plików wykonywalnych i skryptu.

Pełna bramka VGM NASM z ASan/UBSan/LeakSanitizer, obserwatorem nagłówków
z przypiętego źródła i nowym rendererem referencyjnym zakończyła się
powodzeniem. Wariant portable sprawdzono nową pełną macierzą PCM;
nie powtarzano dla niego wszystkich wcześniejszych testów VGM, ponieważ
kod produktu w tym etapie nie został zmieniony.

## Materiał rzeczywisty i dalsza praca

Publiczny stary katalog VGMRips wskazywał pięć paczek POKEY; katalog
`new.vgmrips.net` zwrócił cztery. Stare odnośniki ZIP zwracały HTTP 410,
a odnośniki `files/packs/` nowej strony zwracały dokument HTML zamiast
archiwum. Takich odpowiedzi nie przyjęto jako plików muzycznych. Nie
zalicza się odbioru rzeczywistego archiwum, niezależnych pełnych PCM ani
zgodności wszystkich przypadków POKEY. Nie dodano innych rodzin formatów.

Dowody lokalne: `build/vgm-pcm-independent-nasm-v2/results/report.json`,
`build/vgm-pcm-independent-portable/results/report.json`, logi i źródło
wzorca w `build/vgm-real-corpus-audit/`. SHA-256 raportu NASM:
`717c4f65d2a849ce244e2d15738e17d13a91e21480e8451a7ddefdad10d54086`.
Kanoniczna diagnoza tonów: `build/vgm-real-corpus-audit/tones-canonical/`;
pełna bramka: `build/vgm-real-corpus-audit/full-nasm.log`.
Manifest przyjętych dowodów: `build/vgm-real-corpus-audit/accepted-evidence.json`,
SHA-256 `36090b8e02d5667bdfe41e30059284420c67397dc09a540f8e82f5048325e26e`.
