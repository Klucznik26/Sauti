# LZSS POKEY — niezależne porównanie cyfrowe i PCM

## Jak rozdzielamy pomiary

1. Sonda rejestrów sprawdza każdą z 9 wartości w każdym wierszu po
   dekompresji względem kanonicznego wejścia kompresora i wymaga EOF.
2. `probe_atari8_lzss_reference.c` podaje te same wiersze z pliku
   `expected.raw` niezależnie do układu Sauti i C012294. Zapisy AUDF,
   AUDCTL i AUDC następują przed pierwszym taktem wiersza. Co takt
   po kroku porównujemy cztery surowe wyjścia, oba zatrzaski filtrów
   i sumę głośności po bramkowaniu. Wymagamy zera różnic.
3. Po zapisach przed krokiem pobieramy poziom DAC C012294. Testowy
   `rmt_reference_pcm.h` całkuje ten sygnał do granic 64 kHz i stosuje
   niezależnie policzony FIR i filtr DC. Porównujemy każdą próbkę S16
   mono z SAP-R przy 8 kHz, bez przesunięcia ani dopasowania wzmocnienia.
   SAP-R używa całkowitych zegarów 1 773 447 Hz PAL i 1 789 773 Hz NTSC.
   Okres wiersza wynosi odpowiednio 35 568 i 29 868 taktów.
   [Granica 7 jednostek S16](ATARI8_RMT_SKCTL_PCM.md#wzorzec-pcm-i-granica-błędu)
   wynika z błędu DAC i ograniczeń wzmocnienia obu filtrów. Zmiana
   częstotliwości wyjścia zachowuje nadpróbkowanie ×8, współczynniki FIR
   oraz ograniczenie sumy modułów odpowiedzi filtru DC poniżej 2.
4. `song_pcm` w `test_maktabasauti_lzss_custom.c` porównuje z takim samym
   SAP-R wszystkie próbki adapterów, koniec strumienia, ostatnie 17 ramek
   po seek i początek po resecie. Każdy preset 8/12/16 uruchamia trzy
   adaptery, a układ 10+6 z minimum 3 jeden. Dla current i legacy,
   zwykłego końca i `-e` otrzymujemy 16 strumieni i 40 odczytów na źródło
   dla każdego sposobu inicjalizacji.

W teście z C012294 oba układy przechodzą SKCTL=0 przez 64 takty,
potem SKCTL=3, bez STIMER. Program diagnostyczny włącza ten sam start
przez linker tylko dla testu. Osobny program `default` odtwarza dane
ze zwykłym resetem produkcyjnym. Wymagamy identycznych próbek adaptera
i SAP-R w ramach każdego startu. Porównanie z niezależnym modelem
dotyczy tylko kontrolowanego startu. Wynik nie określa fazy fizycznego
Atari, analogowej amplitudy ani zmian w obrębie wiersza SAP-R.

## Odtworzenie bez plików muzycznych

Zewnętrzne źródła C012294 mają następujące SHA-256.

- `c012294.c` — `4d74730bdab1dddae9b870176051aac290df6d0528766bb5d8c26b659428dd5a`
- `c012294.h` — `03eb6b6c984eb8598fddb412b26b2a686be6d15d07caa876270c79cf97c0c32d`

Polecenia wymagają linkera z opcją `--wrap`, lokalnego C012294 w
`ref` oraz kompresora `encoder` z [przeglądu LZSS](ATARI8_LZSS_ACCEPTANCE.md).

```sh
export ASAN_OPTIONS=detect_leaks=0
ATARI8_LZSS_CUSTOM_OUT=build/lzss-accept/custom sh tests/run_atari8_lzss_custom_tests.sh
out=build/lzss-reference
sh tests/build_atari8_lzss_reference.sh "$ref" "$out"
native=build/lzss-accept/custom/native
python3 tests/check_atari8_lzss_reference.py "$out" "$native" "$encoder"
```

Przebieg po `d91fe877` obejmuje wszystkie 256 wartości AUDCTL,
skrajne dzielniki, ciszę, tryb samej głośności i różne zniekształcenia.
Oba zegary przeszły wszystkie 16 strumieni i 40 odczytów na reset.
Wyniki PCM podano w jednostkach S16.

| Zegar | Takty bez różnic | Ramki wzorca | Maksimum | RMS |
|---|---:|---:|---:|---:|
| PAL | 9 105 408 | 41 074 | 2 | 0,37209867 |
| NTSC | 7 646 208 | 34 177 | 2 | 0,38871039 |

W kontrolach negatywnych dodatkowy takt wzorca po zwolnieniu Init
spowodował błąd cyfrowy w takcie 23. Osobne podzielenie poziomu DAC
wzorca przez dwa wywołało błąd PCM w ramce 14. Obie próby używały
źródła NTSC 00 i osobnych kopii testu.

## Lokalne zrzuty rejestrów

Źródła opisano w [zestawieniu korpusu](ATARI8_LZSS_V48_CORPUS.md).
Każdy katalog zawiera `expected.raw` oraz po jednym `input.lzss`
w podkatalogach nazwanych jak `lzss8-current-normal`.
Dla każdego zrzutu wykonujemy porównanie cyfrowe i PCM raz,
a wyniki adapterów sprawdzamy osobno. Dane lokalne i model zewnętrzny
pozostają poza repozytorium.

```sh
python3 tests/probe_atari8_lzss_reference.py "$out" "$native" "$out/default" ntsc build/lzss-v48-real-audit/00
python3 tests/probe_atari8_lzss_reference.py "$out" "$native" "$out/default" pal build/lzss-v48-real-audit/0[1-5] build/lzss-two-source-weighted-audit/0[01]
```

| Zbiór / indeks | Wiersze | Takty | Ramki 8 kHz | Maksimum | RMS |
|---|---:|---:|---:|---:|---:|
| v48 / 00 NTSC | 256 | 7 646 208 | 34 177 | 1 | 0,50247362 |
| v48 / 01 PAL | 135 | 4 801 680 | 21 660 | 1 | 0,47887025 |
| v48 / 02 PAL | 145 | 5 157 360 | 23 264 | 1 | 0,44151600 |
| v48 / 03 PAL | 248 | 8 820 864 | 39 790 | 1 | 0,36032155 |
| v48 / 04 PAL | 192 | 6 829 056 | 30 805 | 1 | 0,31039973 |
| v48 / 05 PAL | 7100 | 252 532 800 | 1 139 172 | 1 | 0,34187534 |
| Dodatkowe / 00 PAL | 96 | 3 414 528 | 15 402 | 1 | 0,45395719 |
| Dodatkowe / 01 PAL | 159 | 5 655 312 | 25 511 | 1 | 0,44610782 |

W sumie 74 979 zapisów, 294 857 808 taktów bez różnic cyfrowych
i 1 329 781 ramek porównanych z niezależnym modelem PCM.
Na bazie `a3ae76db` odtworzono wszystkie 128 skompresowanych strumieni.
Przeszło po 320 prób adapterów i 53 191 240 ramek pierwszego odczytu
na każdy sposób inicjalizacji. Sprawdzono skróty ośmiu wejść względem
lokalnych manifestów. Pomiar poprzedza poprawki walidacji nagłówka
VUPlayer, których ten zbiór mono nie obejmuje.

## VUPlayer — osobna próba przez publiczne API

`probe_atari8_lzss_vu_pcm.c` tworzy 32 wiersze z literałów. Zapisuje
je w kolejności VUPlayera, a wzorzec otrzymuje bezpośrednio wartości
sprzed pakowania. Zestaw obejmuje 1 i 2 układy, PAL i NTSC oraz prędkości
od 1 do 8. Okres to czas klatki podzielony przez prędkość, zaokrąglony
do najbliższego taktu. Jest to test modelu czasu użytego w Sauti.
Dane odczytane przez `maktabasauti_decoder_read` przy 48 kHz sprawdzamy
bezpośrednio względem zewnętrznego DAC i niezależnej filtracji. Test
wymaga również EOF, skoku do ostatniej ramki i resetu. W obu programach
obowiązuje kontrolowany start Init64.

```sh
"$out/vu" --fixed-audctl
"$out/vu"
```

Na bazie `b68df5ab` kontrola ze stałym AUDCTL=0 przechodzi 32/32
prób, 17 073 312 taktów obu układów, 306 768 ramek, szczyt 1 S16,
RMS 0,51643734. **Przy zmiennym AUDCTL wszystkie 32 próby wykrywają
różnice cyfrowe i przekroczenie tolerancji PCM.** To 32 warianty jednego
wzorca przełączeń, a nie odsetek błędnych plików muzycznych. Na tej wersji sonda
zwraca kod 1. Wyniki po poprawce znajdują się poniżej.

W PAL mono przy prędkości 1 zapis AUDCTL z 0x1A na 0x27 następuje
w takcie 106 704. Pierwsza różnica dotyczy surowego wyjścia trzeciego
głosu w takcie 106 764. W ramce PCM 2894 wzorzec daje −4329, SDK −4338.
To samo zdarzenie występuje przy bezpośrednim podaniu wierszy bez
kompresji. Przełączenie rozłącza parę liczników, wybiera szybkie
taktowanie i zmienia dzielnik w jednym zapisie. Wspólny rdzeń
ponownie ładuje licznik zamiast zachować pozostały czas.

Po zmianie walidacji opcji w `6873b9eb` ponowiono oba polecenia.
Wynik kontroli pozostał taki sam. Dzienniki pierwszych rozbieżności dla
każdego wariantu zmiennego AUDCTL były identyczne bajtowo.

W osobnej lokalnej kopii rdzenia sprawdzono przyczynę. Zachowanie
odliczania przy jednoczesnym rozłączeniu i zmianie zegara, rozpatrywanie
źródła zegara osobno dla obu par, uwzględnienie impulsu poprzedniego
dzielnika i zachowanie dolnego licznika w ostatnim takcie przeniesienia
pozwoliły przejść 32 próby zmiennego AUDCTL (17 073 312 taktów, 306 768
ramek, maksimum 1, RMS 0,48833958). Był to wynik diagnostyczny. Na tym etapie
wspólny rdzeń pozostał bez zmian.

## Korekta po regresji liczników

Pierwszy wariant poprawił LZSS, ale nie przeszedł dwóch istniejących
testów. W `test_atari8_pokey_compound_join.c` zawiódł przypadek 386,
a w `test_atari8_pokey_slow_join.c` przypadek 28. Gdy oba bajty licznika
kończą odliczanie razem, dolny bajt zawija się i ma 256 taktów do
następnego zdarzenia. W takim przypadku zachowujemy wspólne przeładowanie.
Jeżeli dolny licznik nadal odlicza przy połączeniu na ostatnim takcie
górnego, zachowujemy jego stan. Oba testy ze wzorcami sprzed poprawki
przeszły. W osobnym uruchomieniu z C012294 sprawdzono 8192 przypadki
łączenia i 16 384 przypadki złożonych przełączeń. Nie zmieniano wzorców.

Po korekcie przeszły oba przebiegi przez publiczne API VUPlayer.
Każdy obejmuje 32 przypadki, 17 073 312 taktów licząc układy oddzielnie
i 306 768 ramek PCM. Skrót liczony po wszystkich wartościach S16 w
kolejności odczytu pozwala porównać ścieżki C i NASM.

| AUDCTL | Różnice cyfrowe | Szczyt S16 | RMS S16 | Skrót SDK w C i NASM |
|---|---:|---:|---:|---|
| Stały | 0 | 1 | 0,51643734 | `e66d62eb17e92b18` |
| Zmienny | 0 | 1 | 0,48833958 | `cd8d6a2bb4aa81d6` |

```sh
for nasm in 0 1; do
    out=build/lzss-ref-$nasm
    LZSS_REFERENCE_NASM=$nasm sh tests/build_atari8_lzss_reference.sh "$ref" "$out"
    "$out/vu" --fixed-audctl
    "$out/vu"
    python3 tests/check_atari8_lzss_reference.py "$out" "$native" "$encoder"
done
```

Ścieżka NASM wymaga x86-64 ELF. Podstawowa regresja bez zewnętrznych
źródeł sprawdza teraz również `vuplayer_clocks` w `test_atari8_lzss16.c`.
Wzorce pochodzą z C012294 zasilonego wierszami sprzed pakowania.
Dla każdego z 16 wariantów stereo, po każdym takcie, najpierw dla
lewego, potem dla prawego układu, cztery bity wyjść i dwa bity zatrzasków
filtrów tworzą bajt podawany do FNV-1a 64. Test nie przechodzi na
`44d147bf`, a po poprawce daje zgodność we wszystkich 16 przypadkach.

Ponowny pomiar na ośmiu lokalnych zrzutach zachował wyniki cyfrowe
i PCM z tabeli, łącznie z RMS. Dla 128 strumieni potwierdzono skróty
wejściowe i 640 przebiegów adapterów z dwoma sposobami inicjalizacji
(106 382 480 ramek pierwszego odczytu). Obie wersje testu wszystkich
wartości AUDCTL przeszły z maksimum 2 S16.
