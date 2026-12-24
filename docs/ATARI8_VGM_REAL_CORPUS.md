# VGM POKEY — rzeczywisty korpus VGMRips

## Seek przy granicach pętli i nowe częstotliwości — 2026-12-21

Sonda `tests/probe_maktabasauti_vgm_pcm.c` zachowuje dotychczasowe
wywołanie oraz przyjmuje dwa opcjonalne końcowe argumenty:
`LOOP_START_FRAME LOOP_WRAP_FRAME`. Sprawdza dodatkowo okna dokładnego
seek o jedną ramkę przed, na i za każdym punktem, z ograniczeniem do
zakresu 0..EOF. Porównuje je z zapisanym pełnym pierwszym odczytem PCM.
Końcowy seek nadal trafia do EOF, aby dotychczasowa próba błędnego seek
sprawdzała niezmienioną pozycję końcową. Odtwarzanie, reset i pierwszy
pełny PCM nie zostały zmienione.

`probe_atari8_vgm_corpus.py` wylicza te punkty poza parserem Sauti:
początek to `floor((total_ticks-loop_ticks)*rate/44100)`, a pierwsze
powtórzenie to `floor(total_ticks*rate/44100)`. Dla wariantu bez dodatkowego
powtórzenia drugi punkt jest EOF. Sterownik wymaga osobnego potwierdzenia
sześciu dodatkowych prób od sondy; sam kod wyjścia 0 nie wystarcza.
Odrzuca też deklarację pętli dłuższej od całego zadeklarowanego czasu.

Własne małe utwory przeszły 48 konfiguracji z ASan/UBSan, przy wyłączonym
LSan: oba backendy NASM/portable, mono/dual, PAL/NTSC, 8/44,1/48 kHz,
bez dodatkowej pętli i z dwoma powtórzeniami. PCM obu backendów jest
identyczne. Kontrola celowo uszkadzająca próbkę tylko przy `wrap-1`
została odrzucona; stara lista czterech punktów jej nie wykrywała.
Osobny sterownik zaakceptował własną próbkę przez oba kontenery i libvgm
przy 48 kHz oraz odrzucił sondę pomijającą nowe potwierdzenie seek.

Pierwszy przebieg nowych prób zakończył się błędem samego narzędzia:
dodatkowe punkty zostawiały kursor wewnątrz utworu, a wcześniejszy test
błędnego seek zakładał EOF. Zachowano ten wynik. Wersja v2 przywraca EOF
jako ostatni cel, zachowując wszystkie nowe sprawdzenia; nie zmieniano
dekodera w celu uzyskania zaliczenia.

Uruchomiono dwa odrębne pełne przebiegi całego opisanego zbioru:
30 rzeczywistych źródeł i 42 konfiguracje pętli osobno przy 44,1 oraz
48 kHz, oba kontenery VGM/VGZ. Używają aktualnego ważonego DAC oraz
jąder NASM DAC/VGZ, kompilacji O2, nowych punktów seek i ponownego
renderowania przypiętym libvgm. Nie korzystają z WAV o częstotliwości
8 kHz jako dowodu nowej częstotliwości.

Przebieg **44,1 kHz zakończył się kodem 0**. Osobna weryfikacja ponownie
sprawdziła migawkę źródeł, binaria, wejścia, wszystkie 42 wyniki, rozmiary
i SHA-256 obu PCM oraz świeże WAV libvgm. Odbiór obejmuje 129173336 ramek
pierwszego odczytu SDK łącznie dla obu kontenerów (64586668 na kontener).
W 24 konfiguracjach z pętlą zachowano 48 osobnych potwierdzeń nowych
punktów seek, czyli 288 dodatkowych okien porównanych z pełnym PCM.
Wszystkie konfiguracje przeszły własność wejścia, porcjowanie odczytu,
seek/reset i EOF. Długości i kształt świeżych WAV libvgm są zgodne.
To kompilacja O2 NASM; sanitizerami objęto osobne małe próby opisane wyżej.

Pierwszy przebieg **48 kHz został przerwany**: uchwyt procesu zwrócił
kod 143 po zapisaniu 29 wyników, bez końcowego raportu. Przyczyny sygnału
nie ustalono. Zachowano log i wyniki, nie zaliczając całego przebiegu.
Po potwierdzeniu zakończenia uruchomiono osobną pełną próbę wszystkich
42 konfiguracji w `rate-48000-retry1`; nie skrócono utworów ani listy prób.
Nowa pełna próba zakończyła się kodem 0; osobna weryfikacja potwierdziła
42/42 konfiguracji i wszystkie wejścia, binaria, PCM, WAV oraz logi.
Przy 48 kHz oba kontenery obejmują 140596790 ramek pierwszego odczytu
SDK (70298395 na kontener), 48 potwierdzeń granic pętli i 288 dodatkowych
okien seek. Zakres kontroli jest taki sam jak opisany wyżej dla 44,1 kHz.
Wynik przerwanej pierwszej próby pozostaje zachowany jako nieukończony.

Niezależne metryki PCM są diagnostyką bez dopasowania fazy lub gain
i bez progu zaliczenia analogowego brzmienia. Odbiór 44,1 kHz nie dowodzi
zgodności analogowego PCM ani rzeczywistego extra-header: źródła tej
migawki nadal są plikami VGM 1.61.

Dowody: `build/vgm-rate-loop-audit/quick-failed.json` i pierwotna migawka;
końcowe narzędzia i małe próby w `build/vgm-rate-loop-audit/v2/`:
`snapshot.json`, `quick-verified.json`, `driver-verified.json`,
`rate-44100-snapshot.json`, `rate-48000-snapshot.json` oraz osobne logi
i wyniki nowych przebiegów. Odbiór 44,1 kHz: `rate-44100-exit.json`,
`verify-44100.py`, `rate-44100-verified.json` i kompletne pliki w
`rate-44100/`. Przerwanie 48 kHz: `rate-48000-interrupted.json`;
nowa próba: `run-rate-retry1.py`, `rate-48000-retry1-snapshot.json`, `rate-48000-retry1-exit.json`,
`verify-48000-retry1.py`, `rate-48000-retry1-verified.json` i osobny log. Materiał muzyczny pozostaje poza Git.

## Ponowne odtwarzanie na POKEY v48 — 2026-12-20

Cały opisany zbiór porównano ponownie na rdzeniach v39 i v48:
30 źródeł, 42 konfiguracje pętli, po dwa kontenery i dwie wersje rdzenia,
łącznie 168 przebiegów publicznego SDK. Wszystkie przeszły własność
wejścia, odczyt porcjami, seek, reset i EOF. Przy 8 kHz każda wersja
wykonała 23432760 ramek pierwszego odczytu obu kontenerów; nie doliczano
ponownych odczytów seek/reset.

Kompletne pliki PCM VGM/VGZ i v39/v48 są bajtowo identyczne we wszystkich
42 konfiguracjach. Sprawdzono rzeczywiste długości plików, hashe wyjść,
logów, muzyki i katalogu wejść oraz zamrożoną migawkę źródeł. Obejmuje
to również 12 konfiguracji z dodatkowym powtórzeniem natywnej pętli.

Niezależne długości libvgm wykorzystano z poprzedniego audytu: ponownie
sprawdzono SHA-256 wszystkich 42 zachowanych WAV, ich częstotliwość,
liczbę kanałów, rozmiar próbki i liczbę ramek. Nie uruchamiano ponownie
libvgm i nie przedstawia się tego jako nowego niezależnego renderowania.
Wcześniejsza różnica analogowego PCM pozostaje otwarta.

Nowe sondy zbudowano w O2 z NASM rozpakowywania VGZ, bez sanitizerów.
Pełna standardowa bramka VGM z sanitizerami jest częścią odebranego
[rdzenia v48](ATARI8_POKEY_SPLIT_TIMING.md). Ten rzeczywisty korpus nadal
obejmuje VGM 1.61 przy 8 kHz; nie rozszerza dowodu na wszystkie
częstotliwości ani rzeczywiste extra-header 1.70/1.71.

Dowody lokalne: `build/vgm-v48-real-audit/source-snapshot.json`,
`report.json`, `verified-evidence.json`, 168 logów i 168 kompletnych
plików S16LE. Zasoby muzyczne nie trafiają do repozytorium.

Poniżej zachowano opis i wyniki pierwotnego odbioru.

Stan: 2026-12-18. **Zakończono odbiór opisanego zbioru wejściowego,
nie całego celu pięciu rodzin ani niezależnej zgodności brzmienia.**

<span style="color: #006A4E;">Ukończono: 30 rzeczywistych VGM/VGZ,
42 konfiguracje pełnego odtwarzania i pętli przez publiczne SDK,
z niezależnym sprawdzeniem długości w libvgm.</span>

## Materiał i źródło

Publiczna kopia [VGMRips All Of Them 2024-05-18 w Internet Archive](https://archive.org/details/vgmrips-all-of-them)
pozwoliła uzyskać paczki, których stare odnośniki VGMRips zwracały 410.
Odczytano katalog ZIP przez HTTP Range i wyłącznie pięć poniższych paczek,
zamiast pobierać cały zbiór 4,23 GB. To ustalona migawka, nie deklaracja
kompletności wszystkich obecnych lub przyszłych plików VGM POKEY.

| Paczka | Utwory | POKEY |
| --- | ---: | --- |
| Tetris (Atari), Arcade | 14 | dual |
| Commando, Atari 7800 | 10 | mono |
| Xevious, Atari 5200 | 1 | mono |
| Mario Bros, Atari 5200 | 4 | mono |
| Mr. Robot and His Robot Factory, Atari 400/800 | 1 | mono |

Wszystkie pliki mają VGM 1.61; zegary nagłówka to 1789772 lub 1789790 Hz.
Każda paczka przeszła kontrolę CRC wpisu zewnętrznego archiwum i CRC
wewnętrznego ZIP. Nie sprawdzono lokalnie sumy całego archiwum 4,23 GB.
Sumy pięciu ZIP oraz skompresowanych i rozwiniętych 30 utworów są w
[katalogu wejść](../tests/vgm_pokey_corpus_sources.json). Repozytorium
zawiera wyłącznie metadane testowe; muzyka pozostaje poza nim.

Wszystkie 14 par wartości total/loop samples Tetrisa są także zgodne
z osobno pobranymi metadanymi publicznego katalogu VGMRips. Jest to
dodatkowe potwierdzenie długości, nie wzorzec próbek dźwięku.

## Faktyczny odbiór

- 30 pierwszych przebiegów oraz 12 konfiguracji z jednym dodatkowym
  natywnym powtórzeniem pętli, bez ponownego INIT/resetu na jej początku.
- Każda konfiguracja w oryginalnym VGZ i w VGM rozwiniętym niezależnym
  Python gzip: bitowo identyczny PCM przez publiczne SDK Sauti.
- Łącznie 23432760 ramek pierwszego odczytu SDK przy 8 kHz, z obydwoma
  kontenerami. Ponowne odczyty seek/reset nie są doliczane.
- Własność wejścia po open, odczyty porcjami, dokładna długość, seek na
  początek, środek, ogon i EOF, reset oraz odrzucenie seek za końcem
  bez zmiany pozycji sprawdza istniejąca sonda publicznego SDK.
- Oryginalny libvgm/MAME potwierdza wszystkie 42 długości. Jego parametr
  liczby powtórzeń to dodatkowe powtórzenia Sauti + 1; fade wynosi 0.
- NASM i portable rozpakowują wszystkie 30 rzeczywistych VGZ do bajtów
  identycznych z Python gzip, z ASan/UBSan/LeakSanitizer, kontrolami
  granic, ograniczeń długości i uciętych wejść. Każdy backend przechodzi
  również 21504 wcześniejsze przypadki jądra kopiowania.
- Osobny publiczny odbiór z sanitizerami obejmuje Tetris Credit (dual,
  2460 ramek) i Xevious z dodatkową pętlą (mono, 106936 ramek).

Pełna macierz 42 konfiguracji używała zoptymalizowanej sondy NASM bez
sanitizerów. Nie powtarzano jej całej dla portable: jego rzeczywiste VGZ
sprawdzono byte-for-byte, a renderer PCM jest wspólny. W etapie VGM nie
zmieniono kodu produktu ani ABI. Wcześniejsze pełne bramki i własne macierze 1.70/1.71
pozostają osobnymi dowodami.

## Niezależny przebieg cyfrowy po kontrolowanym początku

2026-12-20: wszystkie 30 pełnych pierwszych przebiegów sprawdzono
z niezależnym C012294, zegar po zegarze. Odtworzono 82363 zapisy,
1238210250 zegarów osi utworów i 1889056105 kroków pojedynczego układu.
Nie ma różnic czterech surowych wyjść, obu zatrzasków filtrów ani
ważonego poziomu cyfrowego. Dotyczy to także sześciu zmian AUDCTL
w czterech plikach. Liczniki IRQST są zgodne, ale ślady nie włączają
IRQEN, więc wynik nie potwierdza generacji aktywnych przerwań.

Niezależny parser Python odczytuje rzeczywiste rozpakowane bajty VGM,
zachowuje kolejność zapisów i przelicza skumulowane pauzy: zegar zapisu
to `ceil(ticks * clock_hz / 44100)`. Użyto dokładnych zegarów plików
1789772 i 1789790 Hz, bez zaokrąglania do PAL/NTSC. Wszystkie pauzy
sumują się do deklarowanego czasu. Obie wersje kontenera ponownie
sprawdzono po hashach i przez pełne `gzip.decompress(VGZ) == VGM`.
Nie wykonuje się dodatkowych powtórzeń pętli; wcześniejszy odbiór
42 konfiguracji SDK pozostaje osobnym dowodem.

Oba modele dostają jawny [prefiks Init64/AUDF7/AUDC0/STIMER4](ATARI8_POKEY_REAL_TRACES.md)
przed zegarem 0. Sauti korzysta z fizycznego STIMER w trybie eksperymentalnym;
nie zmieniono profilu domyślnego. Zapisy dokładnie na końcu 12 plików
obserwowano przez jeden dodatkowy zegar diagnostyczny. To nie wydłuża
deklarowanej długości ani nie jest dodatkową ramką PCM.

Użyto diagnostycznej kopii opublikowanej sondy C: zwiększono wyłącznie
limit czasu do 500 mln zegarów, dopuszczono jawny zegar 192 kHz–20 MHz
i ustawiono pole zegara Sauti na tę samą wartość co w C012294. Weryfikator
sprawdza dokładnie te trzy zmiany, pozostałe zamrożone źródła, program,
pełne wejścia i faktyczne pliki wynikowe. To przebieg O2 bez sanitizerów;
wcześniejsze kontrole ASan/UBSan sondy RMT/SAP i adapterów VGM mają
oddzielny zakres. Publiczna sonda i kod produktu pozostają bez zmian.

Wynik wzmacnia dowód cyfrowej ewolucji przy rzeczywistych zapisach.
Nie dowodzi oryginalnego początku układu, analogowego toru, poprawności
każdego polecenia kontenera ani wszystkich wersji VGM. Nie używa
dopasowania fazy, wzmocnienia lub polaryzacji i nie zastępuje niezależnego
porównania PCM z libvgm.

Dowody lokalne: `build/pokey-real-clock-audit/vgm-full/source-snapshot.json`,
`report.json`, `verified-evidence.json`, wszystkie znormalizowane wejścia
i logi. Sterownik i końcowy weryfikator to odpowiednio
`build/pokey-real-clock-audit/run-vgm-full.py` i `verify-vgm-full.py`.
Obce źródła i muzyka pozostają poza Git; kod wykonania zakończył się 0.

## Brzmienie: porównanie tego, co słychać — 2026-12-24

<span style="color: #006A4E;">Zgodność brzmienia z libvgm zaliczona</span>
dla wszystkich 30 utworów, 42 przebiegi przy 44,1 kHz
(`tests/probe_atari8_vgm_spectrum.py`):

| Co porównano | Wynik | Próg |
| --- | --- | --- |
| Wysokość dźwięku, siatka 1/8 półtonu | 42 z 42 bez przesunięcia | każdy przebieg |
| Widmo w czasie (do 17 kHz) | mediana 0,970, najsłabszy 0,900 | mediana 0,96, każdy 0,88 |
| Przebieg głośności co 20 ms | mediana 0,980 | mediana 0,97 |

Progi ustalono po obejrzeniu wyników, więc pilnują przyszłych zmian;
nie są miarą zgodności ze sprzętem. Próba kontrolna: ten sam utwór
podniesiony o pół tonu jest odrzucany.

Surowe próbki nadal się różnią, z trzech znanych powodów:

- **Głośność** (0,48–0,75 poziomu libvgm): Sauti odtwarza nieliniowy
  przetwornik POKEY, rdzeń MAME w libvgm sumuje kanały liniowo.
- **Najniższe częstotliwości**: Sauti usuwa składową stałą jak wyjście
  komputera, libvgm ją zostawia. Mocno widać to tylko w utworze 024.
- **Tony ultradźwiękowe** (AUDF 0, ok. 32 kHz): libvgm przenosi je do
  pasma słyszalnego, Sauti odfiltrowuje. Stąd niska zgodność przebiegu
  głośności w 027 (−0,25) i 028 (0,81).

```sh
python3 tests/probe_atari8_vgm_corpus.py manifest.json --probe PROBE \
  --reference vgm2wav --out build/wyniki --rate 44100 --workers 4
python3 tests/probe_atari8_vgm_spectrum.py build/wyniki
```

## Surowe próbki i pozostałe ograniczenia

Zachowano surowe RMS i korelacje PCM względem libvgm, bez dopasowania
fazy, polaryzacji, opóźnienia lub wzmocnienia. Korelacje wynoszą
−0,942205…0,855491; **nie zaliczono zgodności niezależnego PCM**.
libvgm domyślnie miesza oba POKEY do stereo, a Sauti rozdziela je na
kanały; diagnostyka porównuje średnie kanałów. Różnice modeli STIMER
opisuje [osobny odbiór](ATARI8_POKEY_STIMER_POLARITY.md).

Ten rzeczywisty korpus sprawdzono przy 8 kHz, nie wszystkich możliwych
częstotliwościach. Nie obejmuje realnych extra-header 1.70/1.71,
mieszanych innych układów, DAC ani bloków danych. Nie jest pomiarem
sprzętowego analogowego wyjścia. Cały cel pozostaje aktywny.

## Odtwarzanie i dowody

`tests/probe_atari8_vgm_corpus.py` wymaga osobno uzyskanych danych i
manifestu JSON z polami `file`, `sha256`, `expanded`, `expanded_sha256`.
Należy sprawdzić te sumy względem katalogu wejść w repozytorium.
Katalog wyników musi być nowy. Sondę SDK można zbudować istniejącym
`tests/run_atari8_vgm_pcm_reference.sh`; opis przygotowania przypiętego
libvgm jest w [poprzednim audycie](ATARI8_VGM_PCM_AUDIT.md).

```sh
python3 tests/probe_atari8_vgm_corpus.py /external/manifest.json \
  --probe /path/to/sdk-probe --reference /path/to/libvgm/vgm2wav \
  --out build/new-real-vgm-acceptance --rate 8000 --workers 2
```

Dowody lokalne: `build/vgm-real-corpus-audit/accepted/report.json`,
`accepted/`, `music/manifest.json`, `vgz-corpus.json`, `sanitized.json`,
`catalog-cross-check.json` i `pinned-corpus-check.json`. Pobrane paczki
i katalog Range są w `downloads/`. Starsze dowody nie zostały zastąpione.
Końcowy manifest to `build/vgm-real-corpus-audit/real-corpus-evidence-v2.json`,
SHA-256 `d8f4d184f979e17bd1c9f0bfad308b20a42fbe942293bb5c8e1b362bcff9a184`.
