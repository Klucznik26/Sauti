# Odbiór LZSS POKEY w Sauti i MaktabaSauti

Stan 29.12.2026. Po poprawce POKEY w `502c8965` i przeglądzie wyników
ukończono odbiór w opisanym zakresie. Usunięto flagę `EXPERIMENTAL`
z siedmiu wpisów rejestru. Aplikacje powinny sprawdzać flagi
`maktabasauti_registry_codec_info`. Nazwy służą do wyszukiwania kodeka.
Starsze opisy w dokumentacji ogólnej poprzedzają ten odbiór.

| Identyfikator | Zakres |
|---|---|
| `lzss-pokey-experimental` | Buforowany, mono, jawny profil 8/12/16 i zegar. |
| `lzss-pokey-stream-experimental` | Strumieniowy, jawny profil, również VUPlayer z jednym lub dwoma układami. |
| `lzss-pokey-custom-experimental` | Strumieniowy, mono, jawne pola tokenu i zegar. |
| `lz8`, `lz12`, `lz16`, `lzss` | Wybór według rozszerzenia. VUPlayer sprawdzono dla `.lzss` i `.lz16`. |

### Ograniczenia

- Surowe strumienie nie mają sygnatury ani sumy kontrolnej. Przy kilku
  dopuszczalnych interpretacjach należy jawnie wskazać wersję, profil
  i zegar. Dla `-e` trzeba podać dokładną liczbę wierszy `lzss.frames`.
  Jeśli pomijamy próbne dekodowanie, warto jawnie wybrać `lzss.version`.
- Bez przewijania nie ma automatycznego pomiaru długości ani pętli,
  seek i resetu. Wczesny VUPlayer bez flag nagłówka może wymagać
  `lzss.pokeys`, `lzss.clock` oraz `lzss.fastplay`.
- Adapter custom obejmuje 114 odwracalnych układów. Przy tokenach
  12-bitowych odrzuca offset szerszy niż 8 bitów ze względu na
  nieokreślone przesunięcie w oryginalnym kompresorze.
- Wynik odnosi się do odtwarzania zrzutów rejestrów. Zrzuty nie zawierają
  zmian między wierszami. Niezależny pomiar obejmuje kontrolowany start
  POKEY i model cyfrowy, bez pomiaru wyjścia analogowego Atari.
  Próby VUPlayer w tym odbiorze są syntetyczne. Nie powtarzano
  historycznego skanu 240 plików z dokumentacji API.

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

## Zewnętrzny kompresor i dane syntetyczne

Lokalny program dmsc/lzss-sap ma SHA-256
`df9331167e186c04bc8718e6e5edeea3db1b783434580eb7c033121d56afb002`.
Dane oczekiwane powstają przed kompresją. Rejestry AUDC są już w postaci
kanonicznej, aby normalizacja w kompresorze nie zmieniała wzorca.
Każdy wiersz ma dziewięć bajtów. Warianty current i legacy obejmują
zwykłe zakończenie oraz `-e` z jawną liczbą wierszy.

Dla presetów 8/12/16 strumieniowy i buforowany dekompresor odtworzyły
bez różnic 300 strumieni (64 140 wierszy na dekompresor) i prawidłowy EOF.
Każdy z pięciu wzorców trwał kolejno 1, 2, 9, 257 i 800 wierszy.
Sonda adaptera strumieniowego przeszła 600 porównań z SAP-R
(PAL i NTSC, 8 kHz, FASTPLAY 1, wejście po jednym bajcie, seek,
próba skoku poza koniec, reset i EOF). Jednowierszowy przypadek przy
tym tempie sprawdza również strumień bez pełnej ramki PCM.
Skrypt usuwa poprzedni plik przed kompresją i wymaga potwierdzeń
obu sond. Zastąpienie każdej kolejno przez `/usr/bin/true` wykrył
jako brak wyniku.

Dla custom obie implementacje (NASM i przenośna C) przeszły ten sam
zestaw względem wzorca. Na implementację przypada 7328 porównań rejestrów
i EOF (114 układów × 16 minimów × 2 wersje × 2 zakończenia oraz
32 przypadki dodatkowe). Test adaptera objął minimum 1 we wszystkich
układach i przypadki dodatkowe, łącznie 976 konfiguracji PAL/NTSC
i 50 656 identycznych ramek PCM na implementację. Porównanie funkcji
dopasowania objęło 119 537 664 kombinacje słowa i minimum na implementację.

Powtórzenie z katalogu Sauti, gdzie `encoder` wskazuje lokalny kompresor.
W sondach zewnętrznych włączono ASan i UBSan dla C, bez LSan.
Kontrolę wycieków wykonano oddzielnie w regresji powyżej.

```sh
export ASAN_OPTIONS=detect_leaks=0
out=build/lzss-accept
ATARI8_LZSS_OUT="$out" ATARI8_LZSS_CUSTOM_OUT="$out/custom" sh tests/run_atari8_lzss_tests.sh
python3 tests/probe_atari8_lzss16.py "$encoder" "$out/lzss16" --stream-test "$out/stream"
python3 tests/probe_atari8_lzss_custom.py "$encoder" "$out/custom/native" --stream-test "$out/custom/host"
PORTABLE=1 ATARI8_LZSS_CUSTOM_OUT="$out/portable" LZSS_SAP_ENCODER="$encoder" sh tests/run_atari8_lzss_custom_tests.sh
```

## Zgodność układu kanałów po przewinięciu

Liczba kanałów zgłoszona przez adapter strumieniowy przy otwarciu obowiązuje
również po powrocie na początek. Jeśli źródło VUPlayer po przewinięciu
zwróci nagłówek o innym układzie, odrzucamy niespójny odczyt jako
`MAKTABASAUTI_E_CORRUPT_DATA` przed wydaniem próbek w nowym układzie.
Test `vuplayer_rewind_layout` obejmuje oba kierunki zmiany mono/stereo,
nieudany seek bez zmiany zwróconej pozycji, pierwszy odczyt po resecie
oraz wznowienie po przywróceniu źródła i ponownym resecie.
Samodzielna regresja przeszła z ASan, UBSan i LSan po zmianie.

## Publiczne API i wybór po nazwie

Po `d91fe877` przeszły trzy programy z pełnym rejestrem MaktabaSauti,
zbudowane na czystym drzewie z dodanym testem `public_extension`.
Wykonano je z kontrolą ASan, UBSan i LSan. Te same ścieżki wyboru
po nazwie sprawdzono w rejestrze ograniczonym do czterech rozszerzeń.
Test podaje nazwę i częstotliwość, bez nazwy kodeka lub profilu.
Sprawdza wybrany dekoder, kanały, częstotliwość, długość, wszystkie
próbki, EOF, dokładny seek po EOF do połowy i reset. Próby obejmują
`.lz8`, `.lz12` i `.lz16` current/legacy oraz `.lzss` VUPlayer
z nagłówkiem dla mono/stereo, PAL/NTSC i prędkości 1/2.
Sondy jawnego wyboru adaptera buforowanego, strumieniowego i custom
przeszły w tym samym rejestrze. Zewnętrzny kompresor po zmianie
przeszedł ponownie 300 prób rejestrów i 600 prób PCM presetów.

```sh
ASAN_OPTIONS=detect_leaks=1 make test-maktabasauti-lzss test-maktabasauti-lzss-stream test-maktabasauti-lzss-custom
```

## VUPlayer bez przewijania i jawnego zegara

W jawnym adapterze strumieniowym sprawdzenie zegara następowało przed
wyborem VUPlayera przez `lzss.pokeys`. Przy `lzss.profile=lzss16`
i liczbie układów 1 lub 2, bez podania wersji i zegara, otwarcie
zwracało błąd argumentu. Teraz najpierw ustalamy wersję. VUPlayer
korzysta z flag zegara w nagłówku, domyślnie z PAL. Jawne current
i legacy nadal wymagają zegara i odrzucają opcję liczby układów.
W teście przed poprawką nie udało się otworzyć pierwszej próby.
Po poprawce 16 prób przez wejście bez przewijania sprawdza cały PCM
względem SAP-R, nieznaną długość, EOF i odmowę resetu.
Program strumieniowy z domyślnym rejestrem przeszedł ASan, UBSan i LSan.

## Cyfrowy POKEY i PCM po poprawce

[Porównanie z C012294](ATARI8_LZSS_REFERENCE.md) obejmuje zrzuty,
syntetyczny przebieg po wszystkich wartościach AUDCTL i osobne próby
VUPlayer. Na bazie `44d147bf` ze zmiennym AUDCTL wszystkie 32 próby
VUPlayer zgłaszały różnice. Poprawiona konwersja liczników przy
przełączeniu zegara i zmianie połączeń par usunęła te różnice.
Stan wejściowy przy połączeniu uwzględnia zawinięcie dolnego bajtu
przy jednoczesnym zakończeniu obu odliczeń.

Powtórka oryginalnego playera na CPU Sauti i niezależnym CPU ASAP
potwierdziła zgodność 24 profili, 21 504 wierszy i 193 536 bajtów.
Dla wszystkich prób sprawdzono również skróty zrzutów ASAP względem
kanonicznego wejścia. Ponowiono porównanie presetów i 114 układów
custom z kompresorem w obu ścieżkach custom. Wyniki jak wyżej.

## Regresja współdzielonego rdzenia

Testowano izolowane źródła z `44d147bf` z poprawionym plikiem
`atari8_pokey.c` (SHA-256
`420d3f8c2d69af56cab80af460e2da2b928d9685832c04665d4b88a6b2e83ab9`).
Zestaw `ASAN_OPTIONS=detect_leaks=1 make -j6 -k --output-sync=target test-atari8-pokey-formats`
objął DAC, LZSS, SAP, VGM, CMC, MPT, MD1/MD2, MPD i RMT. Test MPD
potwierdził skrót 20 100 818 ramek. W RMT po przejściu testów zegara
przekroczono limit miejsca na dane tymczasowe podczas próby early END.
Pierwsze wywołanie make zakończyło się błędem. Na tych samych źródłach
i binariach przeniesiono TMPDIR do katalogu roboczego i wznowiono
`tests/run_atari8_rmt_tests.sh` (inicjalizacja z linii 1–34 i od 246
do końca). Przeszło 238 przypadków early END i cała pozostała część
RMT. Wszystkie cele sprawdzono bez zmiany wcześniejszych wzorców.

## Kontrola rejestru po zmianie statusu

Na czystej kopii `502c8965` z nowymi deskryptorami i testem rejestru
przeszły samodzielny zestaw LZSS i wszystkie trzy programy testowe
domyślnego rejestru z ASan, UBSan i LSan. Dla każdej z siedmiu nazw
test sprawdza dokładnie jeden wpis, dostępność dekodowania, brak
flagi eksperymentalnej i aktualny opis. Nazwy wyszukiwania pozostały
niezmienione.
