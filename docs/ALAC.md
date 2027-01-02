# Apple Lossless (ALAC) w MaktabaSauti

Stan: 2027-01-02. Moduł `src/decoders/modern/maktabasauti_alac.c` (kodek `alac`), napisany od zera w C, bez kodu referencyjnego Apple ani FFmpeg (algorytm z opisu formatu; FFmpeg służył wyłącznie jako czarna skrzynka do porównań i producent strumieni testowych). Rejestr: `mks_legacy.c`, tuż po modułach AAC (sonda MP4 AAC ma pewność 60 i jej `open` odrzuca ALAC, sonda ALAC ma 50, a 85, gdy w prefiksie widać `alac`).

## Zakres
* Kontener MP4 / M4A / M4B z wpisem `alac` w `stsd` (magic cookie w pudełku `alac`, także w `wave`; wpis audio v0 i v1). Plik jest INDEKSOWANY, nie wczytywany: czytane jest tylko `moov`, w pamięci zostaje lista pakietów (12 B na pakiet, do 4 mln). Wejście musi być przewijalne (`moov` bywa na końcu): wejście nieprzewijalne daje czyste `E_NOT_SEEKABLE`.
* Kanały 1 – 8 (SCE / CPE / LFE; DSE i FIL pomijane), kolejność wyjściowa jak FFmpeg (FL FR FC, dalej tablica `map_tab`), głębia 16 / 20 / 24 / 32 bit (przesunięcie bajtowe `bytes shifted`, bity młodsze), ramka 1 – 65536 próbek, pakiety verbatim (escape), niepełny ostatni pakiet.
* Algorytm: adaptacyjny Golomb-Rice z trybem serii zer, predyktor adaptacyjny znak-znak LMS (rząd 0 – 31), macierz stereo `mixBits` / `mixRes`. Pakiety są niezależne, więc seek jest dokładny i tani.
* Wyjście f32 = próbka / 2^(głębia − 1) (dla 32 bitów f32 gubi najmłodsze bity).

### Kontenery (2027-01-02)
* **CAF**: `desc`, `kuki` (samo cookie 24 B albo starszy zapis z `frma` i `alac`), `pakt` i `data` w dowolnej kolejności po `desc`, także `data` o nieznanej długości. Ramki wstępne (`priming`) są pomijane, a liczba ważnych ramek wyznacza koniec.
* **Pofragmentowane MP4**: lista pakietów z `moof` / `traf` / `trun`, wartości domyślne z `tfhd` i `trex`, przesunięcia względem `moof` albo bezwzględne. Plik urwany w opisie fragmentu gra do ostatniego pełnego fragmentu.
* **Lista edycji**: jeden fragment (i pusta edycja przed nim) wyznacza początek i koniec. Zaokrąglenie czasu do jednostek filmu nie ucina próbek. Lista z wieloma fragmentami jest pomijana: gra cała ścieżka.
* Maska kanałów jest podawana także powyżej stereo (3.0, 4.0 z tyłem środkowym, 5.0, 5.1, 6.1, 7.1 z kanałami przednimi pośrednimi).

## Weryfikacja
`make test-maktabasauti-alac` (ASan + UBSan): 18 plików z kodera FFmpeg `alac` z sygnałów syntetycznych (`tests/data/alac/`, `tests/data/make_alac_fixtures.py`: mono do 7.1, 16 i 24 bit, poziom kompresji 0 – 2, rzędy predykcji 1 i 30, cisza (serie zer), wartości skrajne, 1 ramka, 8 kHz – 192 kHz), wzorzec = dekoder FFmpeg, wszystkie próbki IDENTYCZNE; odczyty po 1 / 3 B / 4097 / 100000 ramek, seek (granice pakietów, koniec, poza koniec), reset, wejście nieprzewijalne, 1300 uszkodzonych plików (bez awarii, wycieków i nadmiernej pamięci). Poszerzona macierz (poza testem, ~40 kombinacji z różnymi długościami 1 – 8193 ramek, częstotliwościami i trzema poziomami kompresji): także zgodna.
Mutanty (15 zbadanych: mapowanie znaku, aktualizacja historii, seria zer, macierz stereo, znak współczynników, bity młodsze, mapowanie 5.1, zaokrąglenie mianownika, granica reszty, rozszerzenie znaku escape, kolejność długości niepełnej ramki, współczynnik pb, granica k, rozgrzewka): zabite.

### Dodatkowe 8 plików 20- i 32-bitowych

`python3 tests/data/make_alac_wide.py` generuje krótkie pakiety mono i stereo. Dla każdej głębi sprawdzamy surowy zapis i predykcję rzędu 0 z osobnymi młodszymi bitami (8 dla 20 bitów, 16 dla 32 bitów). Dane zawierają oba krańce zakresu, zero oraz próbki różniące się młodszymi bitami. FFmpeg tworzy kontener MP4. Skrypt wpisuje własny pakiet i zapisuje oryginalne próbki jako wzorzec int32 przed zaokrągleniem do f32.

W siedmiu przypadkach generator dodatkowo porównuje wynik dekodowania FFmpeg z wejściem w skali s32. FFmpeg 8.1.4 odrzuca surowe stereo 32-bitowe, więc dla tego przypadku jedynym wzorcem jest wejściowy PCM. Test Sauti porównuje publiczne wyjście f32 z przeskalowanym wzorcem dla wszystkich 26 plików. Nie dowodzi to zachowania najmłodszych bitów 32-bitowego PCM po konwersji do f32.

### Kontenery i prawdziwy plik iTunes (2027-01-02)

Pliki `*.caf` i `*.frag.m4a` zawierają te same pakiety co ich odpowiedniki `.m4a` (przepakowane, nie kodowane ponownie), więc mają ten sam wzorzec PCM. Lista edycji, nowe cookie CAF, tabela przed danymi, ramki wstępne i uszkodzone opisy są składane w pamięci przez test.

Plik `lossless-audio/inside.m4a` z zestawu próbek FFmpeg (zakodowany przez iTunes, 16 bitów, stereo, 524 277 ramek) daje wynik identyczny bit w bit z dekoderem FFmpeg, także po przepakowaniu do CAF. Plik nie jest dołączony do repozytorium.

23 celowe uszkodzenia nowego kodu (CAF, fragmenty, lista edycji, pozycje, maska kanałów): wszystkie wykryte przez test.

## Czego nie ma
* Tryb predykcji ≠ 0 (nigdy nieużywany przez kodery), elementy CCE / PCE i iTunSMPB (ALAC nie ma opóźnienia kodera).
* Wejście nieprzewijalne: indeks pakietów bywa na końcu pliku, więc wynik to `E_NOT_SEEKABLE`.
