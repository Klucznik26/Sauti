# RMT, faza początkowa POKEY i pomiar PCM

## Co sprawdzamy

Punktem odniesienia dla cyfrowego POKEY jest zewnętrzny C012294
z [manifestu źródeł](../tests/atari8_pokey_reference_sources.json).
Do obu modeli trafiają te same zapisy wykonane przez Sauti, w tej samej
kolejności i przy tym samym zegarze PAL 1 773 447 Hz. Sonda przechwytuje
je w miejscu wywołania funkcji zapisu. Sprawdza po każdym zegarze cztery
wyjścia, dwa zatrzaski filtrów i sumę cyfrową każdej kości. Osobne porównanie
z ASAP obejmuje wartości rejestrów po PLAY. C012294 nie rozstrzyga, czy
oryginalny program Atari wykonał zapis dokładnie w chwili wybranej przez Sauti.

Domyślny reset modeli daje różne fazy początkowe. W pierwszej sekundzie
Flatfish przy rozłożonych zapisach pierwszy różny bit głosu przypadł na
indeks zegara 27. Na lewym wyjściu cyfrowym pierwszy różny poziom wystąpił
przy indeksie 58. Przy sprawdzaniu PCM pierwsze przekroczenie limitu to
ramka 6, lewy kanał, wartości 0 i −8. Indeksy zaczynają się od zera.

W osobnej próbie oba modele dostają SKCTL=0 na 64 zegary, potem SKCTL=3.
Nie wpisujemy wartości do liczników fazy ani STIMER. Początek PCM i pierwsze
PLAY wypadają po tej sekwencji. SDK udostępnia ją przez
`rmt.pokey_init=skctl64`. Pominięcie opcji lub `native` zachowuje
dotychczasowe brzmienie. Jest to powtarzalny stan do porównań. Nie wiemy,
jak długo oryginalny komputer wykonywał program przed odtwarzaniem.

## Ramka INIT

Dla 1562 modułów PAL sprawdzono 1979 wejść, w tym 16 z oryginalnym
programem SAP. Próba wykorzystuje tę samą listę co łączny raport PLAY.
Obserwacja trwa przez INIT i początek odtwarzania. Dwie wersje lokalnego
ASAP, z obserwacją i bez niej, muszą wygenerować identyczną pierwszą
milisekundę PCM. Do pomiaru stanu wchodzą tylko operacje sprzed PLAY.

W 1444 wejściach mono zapisano 11 rejestrów na wejście, a w 535 stereo
wykonano 22 zapisy na wejście. Łącznie 27 654 operacje. Programy
zerowały AUDCTL, wpisywały 3 do SKCTL i zerowały rejestry od AUDCTL
do AUDF1. W stereo kolejno zapisywały oba układy dla każdego rejestru.
Czasy poszczególnych operacji zmieniały się. Granica INIT zawsze wypadała
po 35 568 zegarach.

Dla każdego wejścia porównano dwie kopie stanu po takim samym resecie.
Pierwsza otrzymała wszystkie zapisy przy zaobserwowanych zegarach, druga
tylko zegary do końca ramki. Obrazy stanu w obrębie każdego modelu były
identyczne we wszystkich przypadkach. Sprawdzono zarówno Sauti, jak
i C012294 przy 48 kHz, z początkowym SKCTL=3 oraz po procedurze
`skctl64`. Bez procedury wspólnego resetu fazy obu modeli nadal mogą się
różnić. Wynik nie wyznacza stanu sprzętu po włączeniu, fazy wewnętrznych
timerów ASAP ani zachowania innych programów INIT.

W SDK opcja `rmt.init_frame=on` wykonuje po resecie samą ramkę zegarów
przed rozpoczęciem sekwencera i PCM. Dla NTSC długość wynika z 262 linii
po 114 zegarów. Dla tego zegara sprawdzono przypadki syntetyczne.
Zmiana ustawienia przed odtwarzaniem unieważnia punkty kontrolne.
W teście strumienia wykonano skok do ramki 80 017 przy 8 kHz, powrót
do początku i ponowny skok po wyłączeniu ramki INIT. Liczba odtworzonych
ramek historii zmieniła się z 17 na 80 017 zgodnie z oczekiwaniem.

Próba wymaga pełnych raportów PLAY z planu RMT oraz nowego pliku wyniku.

```bash
src=src/decoders/retro/atari8
cc -O3 -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" -DRMT_INIT_REFERENCE \
  tests/probe_rmt_init_frame.c "$RMT_POKEY_REFERENCE_DIR/c012294.c" \
  "$src"/atari8_{core,pokey}.c -lm -o build/rmt-init-frame
python3 tests/test_rmt_init_frame.py build/rmt-init-frame
python3 tests/probe_rmt_init_frame.py "$RMT_DIR" "$ASMA_DIR" "$PLAY_REPORT" \
  build/rmt-row/original-sdk.json build/rmt-init-frame "$ASAP_SOURCE" \
  build/init-frame.json --reference-dir "$RMT_POKEY_REFERENCE_DIR"
```

## Wzorzec PCM i granica błędu

`tests/rmt_reference_pcm.h` pobiera poziom DAC C012294 po zapisach,
przed krokiem zegara. Ujemny poziom wzorca przelicza na dodatnią
amplitudę pełnej skali 32 767. Nie szuka przesunięcia, wzmocnienia,
polaryzacji ani zegara na podstawie muzyki. Odtwarza specyfikację filtru
Sauti niezależnie od kodu produkcyjnego. Liczy pola prostokątów do
bezwzględnych granic 384 kHz, generuje współczynniki okna Kaisera
(β = 6,8) i funkcji sinc, wykonuje symetryczny splot 256 próbek w double
oraz odejmuje średnią wykładniczą dla 20 Hz. Wynik przy 48 kHz jest
zaokrąglany do najbliższego S16 z nasyceniem. Oba filtry startują z zerami.

Przed porównaniem utworów przyjęto limit **7 jednostek S16 na każdą
próbkę**. Dotyczy tylko tej pary modeli w opisanych warunkach.

1. Próba [65 536 rozkładów głośności](ATARI8_POKEY_DAC_WEIGHTS.md)
   daje dla `weighted_u16 * 32767 / 65535 + reference_s32` zakres
   od −1,495644 do 0,378806. Każdy stan bramek odpowiada jednej z tych
   czwórek, bo wyciszenie głosu odpowiada głośności zero. Przyjmujemy 1,496.
2. Uśrednianie pola nie powiększa błędu. Suma modułów współczynników
   FIR to 1,936052, poniżej 1,937. Dla filtru usuwającego DC suma
   modułów odpowiedzi impulsowej to 2α < 2, gdzie
   α = 48000 / (48000 + 40π). Razem daje to poniżej 5,796 jednostki.
3. Dla float bez szybkiej arytmetyki zmiennoprzecinkowej uwzględniamy
   zaokrąglenie poziomu i współczynnika, iloczyn, 16 składników w torze
   oraz cztery poziomy redukcji. Z zapasem 24 zaokrągleń oszacowanie
   `2 × 1,937 × 32767 × 24u / (1 − 24u)`, gdzie u = 2⁻²⁴, daje
   poniżej 0,182. Obliczenia double i dokładność zapisu współczynników
   mieszczą się w pozostałym zapasie. Końcowe dwie kwantyzacje S16
   wnoszą najwyżej 1. Nasycenie nie zwiększa odległości.
4. Próba syntetyczna wymusza błąd na drugim kanale. Wartość 7 przechodzi,
   8 powoduje odrzucenie. Odrzucane są też za wczesna i spóźniona ramka.
   Osobny test porównuje 1 552 400 ramek dla skoków, impulsów i sygnału
   pseudolosowego z obu implementacji.

Ten limit sprawdza model DAC i realizację zadanej filtracji. Nie wyznacza
tolerancji względem fizycznego toru analogowego Atari ani odrębnego
renderera ASAP.

## Porównanie dwóch harmonogramów z ASAP

Dla pięciu plików z `tests/rmt_v1_reported_cases.json` i 11 wejść
przy domyślnym resecie porównano 30 030 528 wspólnych ramek WAV.
Przy rozłożeniu zapisów wariant grupujący zegary dał identyczne
30 057 600 ramek jak wersja wykonująca pojedyncze zegary, aż do
granicy wybranej przez odtwarzacz. Inna liczba ramek wspólnych
wynika z odmiennych końców plików. Przy zapisie jednoczesnym nowy
odtwarzacz SDL z kodem NASM dla DAC, FIR i zegarów POKEY oraz wariant
przenośny zachowały wszystkie wcześniejsze próbki dla tych samych wejść.

| Miara względem ASAP, 13 kanałów | Jednocześnie | Rozłożone w czasie |
| --- | ---: | ---: |
| Korelacja próbek | −0,227…0,319 | −0,075…0,245 |
| Korelacja RMS 20 ms | 0,354…0,998 | 0,128…0,998 |
| Kosinus mocy STFT od 50 Hz | 0,540…0,994 | 0,820…0,993 |

W 8 kanałach wzrosła zgodność widm, w 6 korelacja próbek, a w 6
korelacja RMS. Dla całego lewego kanału Flatfish zgodność widma
wzrosła z 0,540 do 0,820 przy spadku korelacji RMS z 0,354 do 0,128.
Wyniki nie uzasadniają globalnej zmiany harmonogramu.

## Wyniki pełnych czasów PAL z C012294

Dla wszystkich 11 wejść z pięciu przypiętych plików v1 sprawdzono 625,636 s
na harmonogram. Pomiar kończy się zgodnie z czasami referencyjnymi.
Nie zmienia limitów domyślnego odtwarzacza. W obu próbach stosujemy
wspólny start SKCTL przez 64 zegary i nie przesuwamy sygnałów.

| Zapis | Ramki 48 kHz | Największy błąd S16 | Największy RMS błędu w kanale |
| --- | ---: | ---: | ---: |
| Jednoczesny | 30 030 528 | 2 | 0,534128 |
| Rozłożony w czasie | 30 030 528 | 2 | 0,534371 |

Wszystkie 22 przebiegi przeszły także kontrolę cyfrową. Dla każdego
harmonogramu sprawdzono 1 109 532 292 zegary. W odrębnym teście
publicznego API przy 8 kHz 5 005 088 ramek na harmonogram zgadza się
między wyborem automatycznym, indeksem i jawnym numerem linii.
Przeszły też reset, przewinięcia w obu kierunkach, odrzucenie pozycji
za końcem i EOF. Ten drugi test sprawdza spójność wariantów SDK.

W dodatkowym przebiegu z `--pcm --sdk` przy 48 kHz na kodzie
`cd0c6207` publiczny dekoder odtworzył wszystkie 60 061 056 ramek
S16 identycznie z Sauti wykonującym pojedyncze zegary. Dla każdej
z 22 prób odczyty po 257 ramek zakończyły się EOF. Zgodne były
także ponowne odczyty po skokach do jednej trzeciej i ostatniej
ramki oraz po resecie. Czasy podano jawnie. Tabela wyżej podaje
różnice względem niezależnej syntezy przy tych samych zapisach.
Przebieg wykonano przed dodaniem przerywania przewijania w SDL.

Powtórzenie z `--init-frame` po `skctl64` przy 48 kHz objęło te same
11 wejść w obu harmonogramach. W 22 przebiegach publiczne API zwróciło
identyczne 60 061 056 ramek jak Sauti wykonujące pojedyncze zegary.
W porównaniu z C012294 nie było różnic cyfrowych. Największy błąd PCM
wyniósł 2 jednostki S16. Największy RMS błędu w kanale wyniósł 0,546608
przy zapisach jednoczesnych i 0,544281 przy rozłożonych w czasie.

## Zegary i wersje

Porównanie dla v0, v1 oraz rdzenia v2 z metadanymi RMX1 obejmuje PAL
i NTSC, RMT4 i RMT8, oba sposoby zapisu oraz 8, 44,1, 48, 96 i 192 kHz.
Dla NTSC granice próbek wyliczamy z ułamka 3 579 545 / 2 Hz. Wzorzec
używa częstotliwości wyjściowej w filtrze DC i całkuje przy jej
ośmiokrotności. Suma modułów współczynników FIR pozostaje taka sama,
a dla wszystkich pięciu częstotliwości 2α < 2. Limit pozostaje równy 7.

Po dołączeniu profili v1 z pierwszym zapisem po 40 i 41 zegarach
test obejmował 370 konfiguracji i 3 774 634 ramki. Przeszły warianty
z NASM i przenośny C z ASan oraz UBSan. Wariant z NASM przeszedł też
rozszerzoną próbę z ramką INIT i bez niej, obejmującą 740 konfiguracji
i 7 549 268 ramek. Dla każdego przypadku
wyjście publicznego dekodera S16 musi być identyczne z wynikiem Sauti
sprawdzonym zegar po zegarze względem C012294. Adapter odczytuje po 257
ramek i ponawia odczyt po skokach do jednej trzeciej oraz ostatniej
ramki i po resecie. Dla v2 używa indeksu podutworu i czasu z RMX1,
bez wymuszania zegara i długości przez opcje. PLR i TUN pozostają
poza tą próbą. Dla v0 i v1 czas oraz zegar są podane jawnie.

## Zapis wewnątrz PLAY

Wszystkie 11 podutworów z pięciu plików v1 PAL z powyższej tabeli
przeszło próbę do końca TIME. W 1 109 532 292 zegarach zgadzało się
1 014 021 zapisów, bez przesunięcia czasu i bez pominiętych operacji.

`tests/probe_rmt_dispatch.py` uruchamia dwa osobne programy z lokalnym
ASAP o sprawdzonym skrócie źródła. Jeden zapisuje wywołania obsługi
rejestrów POKEY, drugi pracuje bez tej obserwacji. Oba muszą dać to
samo PCM dla całego wybranego podutworu. Pliki tymczasowe znikają po
pomiarze. Ta kontrola wykrywa wpływ obserwacji na odtwarzanie ASAP.

Sauti pracuje z `--timed-writes` i jawnym numerem linii. Dla każdej
operacji porównujemy trójkę (zegar, adres, wartość) w kolejności zapisu,
także dla powtórzeń tych samych wartości. Początkiem jest koniec INIT
w ASAP i otwarcie odtwarzacza w Sauti. Ostatni porównywany zegar ma
numer `ceil(TIME_ms * 1773447 / 1000) - 1`. Końcówka ramki wideo
wygenerowana przez ASAP poza TIME nie wchodzi do pomiaru. Test odrzuca
urwany ślad, niezgodny FASTPLAY i brak próbek. Kontrole ujemne zmieniają
czas, adres lub wartość ostatniego zapisu, kolejność i liczbę zapisów.

Zakres pomiaru obejmuje zegar modelu CPU w ASAP podczas odtwarzania.
Pozostają osobne pytania o fazę POKEY po INIT, rzeczywistą magistralę,
inne wersje sterownika oraz sygnał analogowy. Domyślne jednoczesne
zapisy Sauti pozostają poza tym porównaniem.

Wymagany jest lokalny katalog z plikami `asap.c` i `asap.h`, ten sam
raport pełnych PLAY z SKCTL co niżej oraz nowa ścieżka wyniku.

```bash
src=src/decoders/retro/atari8
cc -O3 -std=c99 tests/trace_atari8_rmt_writes.c \
  "$src"/atari8_{rmt,rmt_voice,rmt_cycle,rmt_player,pokey,pcm}.c \
  -DSAUTI_RMT_ROW_EXTERNAL -DSAUTI_POKEY_DAC_EXTERNAL \
  build/sauti_rmt_row.o build/sauti_pokey_dac.o -lm -o build/rmt-trace
python3 tests/probe_rmt_dispatch.py "$RMT_DIR" "$PLAY_REPORT" \
  build/rmt-trace "$ASAP_SOURCE" build/rmt-dispatch.json
```

Po dodaniu harmonogramów 40 i 41 powtórzono wszystkie 11 prób
`staggered`. Skróty pełnych śladów po obu stronach są identyczne
z wcześniejszym pomiarem dla każdego wejścia.

## Oryginalne programy SAP

Dla siedmiu wyjątków opisanych w `tests/rmt_original_drivers.json`
program referencyjny wykonuje oryginalny SAP. Sauti dostaje odpowiadający
mu fragment obrazu RMT i wiersz z INIT. Sprawdzamy skróty plików,
identyczność obrazu, mapę i czasy z wcześniej zaliczonej próby PLAY.
Wariant zapisu ustalono z pierwszego wywołania przed pełnym pomiarem.
Wszystkie obrazy mają wersję 1. Numer wersji nie identyfikuje sterownika.

| Opcja `rmt.write_timing` | Wejścia | Zegary PAL | Zapisy | Różnice |
| --- | ---: | ---: | ---: | ---: |
| `staggered` | 6 | 925 295 975 | 234 135 | 0 |
| `staggered-40` | 2 | 415 234 882 | 279 207 | 0 |
| `staggered-41` | 8 | 279 920 878 | 70 848 | 0 |

Pierwszy wariant obejmuje oba UnMEC, Koza Fighter i trzy części
Dimos Quest Ingame. Drugi odpowiada Enigma part 2 i Time to Turn.
Trzeci obejmuje osiem podutworów Crownland. W drugim wariancie
stereo oba zapisy AUDCTL następują po 173 i 177 zegarach.
Stałe przesunięcie całego standardowego harmonogramu o dwa zegary
dałoby tu błędne wyniki.

Osobny przebieg SDK przy 8 kHz dał dla 16 wejść 7 309 840 identycznych
ramek na każdej z dwóch ścieżek. Pierwsza używa zakresu pamięci, mapy
i indeksu, druga wydzielonego modułu oraz wiersza. Porównano również
EOF, skok do ramki 113 i reset. To kontrola spójności SDK.
Porównanie oryginalnego programu z Sauti obejmuje czas, adres i wartość
zapisu od końca INIT do TIME. Faza układu po INIT i analogowe brzmienie
pozostają osobnymi zagadnieniami.

Użyj programu `build/rmt-trace` z poprzedniej sekcji i raportu
`original-sdk.json` z planu RMT. Program `module-range` buduje skrypt
`tests/run_atari8_rmt_tests.sh`. Wynik porównania wymaga nowej ścieżki.

```bash
python3 tests/probe_rmt_sap_dispatch.py "$RMT_DIR" "$ASMA_DIR" \
  build/rmt-row/original-sdk.json build/rmt-trace "$ASAP_SOURCE" build/sap-dispatch.json
python3 tests/probe_rmt_sap_sdk.py "$RMT_DIR" "$ASMA_DIR" build/rmt-regression/module-range
```

## PCM z zapisów oryginalnego SAP

Program `probe_rmt_sap_pcm_sdk.py` powtarza wykonanie każdego oryginalnego
SAP w zewnętrznym ASAP i sprawdza skrót całego śladu względem raportu
`sap-dispatch.json`. Do C012294 przekazuje zapisy INIT i PLAY z tego
śladu. Zapisów do modelu odniesienia nie pobiera z Sauti. Sygnał DAC
przechodzi przez opisany wyżej niezależny filtr. Mierzymy od pierwszej
ramki po INIT do końca TIME, bez przesuwania próbek i bez korekty poziomu.

Po drugiej stronie publiczne API otwiera pełny obraz RMT z jawnym
zakresem pamięci, mapą wejść i indeksem podutworu. Obie strony zaczynają
od procedury `skctl64`. SDK stosuje `rmt.init_frame=on` i profil czasowania
odpowiedni dla danego programu. Test odczytuje porcje do 257 ramek,
wymaga EOF i sprawdza powtórne odczyty po skokach do ostatniej ramki,
jednej trzeciej oraz po resecie. Przechowuje tylko bieżący blok i trzy
krótkie fragmenty do porównań. PCM z miksera ASAP nie jest wzorcem
w tym pomiarze. Wynik dotyczy wspólnej inicjalizacji i modelu C012294.

Próba objęła 187 zapisów INIT i 584 190 zapisów PLAY z siedmiu
oryginalnych SAP. Wszystkie 43 859 040 ramek przy 48 kHz mieściły się
w limicie 7 jednostek S16 na próbkę.

| Profil | Wejścia | Ramki | Największy błąd S16 | Największy RMS błędu w kanale |
| --- | ---: | ---: | ---: | ---: |
| `staggered` | 6 | 25 044 000 | 2 | 0,485324 |
| `staggered-40` | 2 | 11 238 720 | 2 | 0,486850 |
| `staggered-41` | 8 | 7 576 320 | 1 | 0,495939 |

Kontrole syntetyczne zmieniają AUDC na ostatnim kanale, podają błędny
adres, ucinają zapis lub pomijają PLAY. Odrzucane są też nieprawidłowe
liczby ramek i wyniki spoza tolerancji. Testy mono i stereo przeszły
w wersji z NASM i w C z ASan, UBSan i LeakSanitizerem.

```bash
make build/sauti_rmt_row.o build/sauti_pokey_dac.o
src=src/decoders/retro/atari8
cc -O3 -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" -Iinclude -Isrc/maktabasauti \
  -DSAUTI_POKEY_DAC_EXTERNAL -DSAUTI_RMT_ROW_EXTERNAL tests/probe_rmt_sap_pcm_sdk.c \
  "$RMT_POKEY_REFERENCE_DIR/c012294.c" \
  src/maktabasauti/mks_{alloc,pcm,reader,io,core,nolegacy,registry,decoder}.c \
  "$src"/{maktabasauti_rmt,atari8_core,atari8_pokey,atari8_pcm,atari8_rmt,atari8_rmt_cycle,atari8_rmt_voice,atari8_rmt_player,atari8_rmt_stream}.c \
  build/sauti_rmt_row.o build/sauti_pokey_dac.o -lm -o build/sap-pcm-sdk
python3 tests/probe_rmt_sap_pcm_sdk.py "$RMT_DIR" "$ASMA_DIR" build/sap-dispatch.json \
  build/sap-pcm-sdk "$ASAP_SOURCE" "$RMT_POKEY_REFERENCE_DIR" build/sap-sdk-pcm.json
```

## Adapter odtwarzacza z mapą

Do kompilacji sondy powyżej dodaj `-DRMT_COMPARE_PLAYER`,
`src/sauti_decoder.c`, `"$src/sauti_decoder_rmt.c"` i `build/sauti_rmt_pcm.o`
(po `make build/sauti_rmt_pcm.o`). Użyj osobnej nazwy sondy i raportu,
a do wywołania Pythona dodaj `--player`. Skrypt tworzy listę z granic
modułów, kolejności wejść i czasów SAP. Sonda otwiera pełny obraz, ustawia
mapę na pierwszym wpisie, przełącza profil i dopiero wtedy wybiera podutwór.
SDK otwiera osobny strumień z listą linii dla danego zakresu.

Aby sprawdzić pliki dostarczane z Sauti, do wywołania
`tests/probe_rmt_sap_pcm_sdk.py` dodaj `--player --map-dir docs/rmt-maps`.
W tym trybie adapter wczytuje tekst mapy z dysku i stosuje zapisany
profil bez dodatkowego przełączania. Skrypt sprawdza treść map względem
oczekiwanych zakresów, linii startowych, czasów i profili.

W sondzie `tests/probe_rmt_v0_pcm.py` użyj tej samej kompilacji adaptera
i dodaj `--all-lines --map-dir docs/rmt-maps`. Dla sześciu pozycji Delta
i pięciu First sonda przekazuje plik mapy oraz dokładną liczbę ramek
bez zaokrąglania do milisekund. Pozostałe 18 wejść, w tym końcowe skoki,
służy do kontroli ścieżki SDK bez pliku mapy.

We wszystkich 16 przypadkach adapter zwrócił dla każdej próbki dokładnie
S16 z SDK podzielone przez 32768. Sprawdzono także EOF oraz ponowny odczyt
od ostatniej ramki, jednej trzeciej długości i początku. Wszystkie rekordy
raportu, w tym skróty zdarzeń i błędy względem C012294, zgadzają się
z wcześniejszą próbą SDK. Porównanie kończy się przed kolejką urządzenia SDL.
Parser pliku .rmtmap przechodzi osobny test w `make test-rmt-player`.

## Powtórzenie

Do skryptów przekazujemy raport wszystkich PLAY z opcjami `--stepper`
i `--skctl` oraz katalog wygenerowany przez `probe_rmt_player_pcm.py`.
Katalog modułów z pierwszej próby używa końcówki `.rmt`, a manifest
PCM używa `.sap.rmt`. Sprawdzana jest tożsamość zawartości przez SHA-256.
Pliki muzyki i programy odniesienia pozostają poza repozytorium.

```bash
make build/sauti_rmt_row.o build/sauti_pokey_dac.o
src=src/decoders/retro/atari8
common=("$src"/atari8_{rmt,rmt_voice,rmt_cycle,rmt_player,rmt_stream,pokey,pcm}.c)
cc -O3 -std=c99 -DSAUTI_RMT_ROW_EXTERNAL tests/render_atari8_rmt_pcm.c \
  "${common[@]}" "$src/atari8_core.c" build/sauti_rmt_row.o -lm -o build/rmt-render
python3 tests/probe_rmt_timed_pcm.py "$RMT_DIR" build/rmt-render "$PCM_DIR" build/rmt-timing.json
cc -O3 -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" -DSAUTI_RMT_ROW_EXTERNAL \
  -DRMT_REFERENCE_SDK -Iinclude -Isrc/maktabasauti "$src/maktabasauti_rmt.c" \
  src/maktabasauti/mks_{alloc,pcm,reader,io,core,nolegacy,registry,decoder}.c \
  -DSAUTI_POKEY_DAC_EXTERNAL tests/probe_atari8_rmt_pokey_reference.c \
  "$RMT_POKEY_REFERENCE_DIR/c012294.c" "${common[@]}" build/sauti_rmt_row.o \
  build/sauti_pokey_dac.o -lm -o build/rmt-compare
python3 tests/test_rmt_reference_versions.py build/rmt-compare --sdk
python3 tests/probe_rmt_digital_duration.py "$RMT_DIR" "$PLAY_REPORT" \
  build/rmt-compare build/rmt-compare.json --pcm --sdk
```

Dla drugiej próby dodaj `--init-frame` do ostatniego polecenia
i wybierz nową nazwę pliku wynikowego.

## Zmierzone sterowniki stereo i zapisy SKCTL (2026-12-26)

Dla dziewięciu par z [manifestu](../tests/rmt_measured_drivers.json)
sprawdzamy adres, wartość i takt każdego zapisu PLAY podczas rzeczywistego
odczytu SDK. Sonda przechwytuje `atari8_core_write` i liczy takty
przekazane do `atari8_pcm_feed_u16_run`. Porównanie zaczyna się po pełnej
klatce INIT. Sprawdza liczbę taktów, wyczerpanie obu strumieni zapisów
i EOF. Dodatkowo odczytuje PCM mapy odtwarzacza, sprawdza każdą próbkę
względem SDK i ponawia odczyt po przewinięciu. Obserwacja zapisów jest
włączona tylko podczas pierwszego, sekwencyjnego odczytu SDK.

Oryginalny SAP wykonuje zewnętrzny ASAP. Wersje ze śledzeniem i bez niego
muszą oddać identyczne PCM. Przechwycone zapisy z INIT i PLAY sterują
niezależnym modelem C012294. Filtr i metryki pozostają takie jak w próbie
oryginalnych sterowników opisanej wyżej. Maksymalny dopuszczalny błąd to
7 jednostek S16. Nie przesuwamy przebiegów, aby poprawić wynik.

W ośmiu SAP sprawdzono cały zadeklarowany TIME. W Why Do You Dance With Me?
brakuje TIME, więc użyto okna 300 s. White Lamp wymaga `staggered-40`,
Why Do You Dance With Me? wymaga `staggered-sk`, a pozostałe siedem
używa `staggered`. Wybór wynika z pierwszego wywołania oryginalnego
sterownika. W żadnym z dziewięciu przypadków nie dobierano przesunięcia
na podstawie PCM. Czasy zapisów dotyczą modelu procesora ASAP.

W Why Do You Dance With Me? oba układy dostają SKCTL=$03 po każdym
wywołaniu. Dlatego dodatkowa macierz używa własnych instrumentów
z komendą 7 i parametrem $FE, po którym występuje $FD, $FC albo $FF.
W każdym przypadku podmieniamy wyłącznie segment muzyczny i FASTPLAY
w tymczasowym SAP. Każdy z ośmiu kanałów sprawdzamy przy głośności
0 i 15 oraz prędkości silnika 1–4. Każda próba trwa 120 ms.

Aby odtworzyć porównanie na Linuksie z linkerem GNU, przygotuj
[mapy ze zmierzonym strojeniem](rmt-maps/README.md#pomiar-lokalnej-pary-sap-i-rmt)
według pól `video_rows`, `fastplay` i `flags` w manifeście. Nie zmieniaj
treści wejściowych map. Sonda identyfikuje je po SHA-256 i sama dodaje
harmonogram oraz czas testu. `RMT_DIR` zawiera moduły nazwane według
ścieżek ASMA z separatorem `__` i rozszerzeniem `.rmt`.

```sh
make probe-rmt-measured RMT_POKEY_REFERENCE_DIR="$RMT_POKEY_REFERENCE_DIR"
python3 tests/probe_rmt_measured_pcm.py "$RMT_DIR" "$ASMA_DIR" "$MAP_DIR" \
  build/probe_rmt_measured "$ASAP_DIR" "$RMT_POKEY_REFERENCE_DIR" \
  build/measured-pcm.json --export-dir build/measured-maps
python3 tests/probe_rmt_skctl_stores.py build/rmt-regression/stereo.rmt \
  "$ASMA_DIR/Composers/Eisenhammer_Zdenek/Why_Do_You_Dance_With_Me-132.sap" \
  "$SK_MAP" build/probe_rmt_measured "$ASAP_DIR" "$RMT_POKEY_REFERENCE_DIR" \
  build/measured-skctl.json
```

`SK_MAP` wskazuje pierwotną mapę pomiarową dla tego SAP.
Opcjonalny nowy katalog `--export-dir` otrzymuje gotowe mapy odtwarzacza
po udanej weryfikacji. Dla SAP bez TIME eksport pozostawia czas 0,
aby nie narzucać długości okna pomiarowego. Muzyka, sterowniki i tablice
strojenia pozostają u użytkownika.

### Cyfrowe wyjścia stereo przed DAC (2026-12-29)

Powyższe dwa polecenia sprawdzają teraz również cyfrowy stan obu POKEY
w każdym takcie od końca INIT do ostatniej ramki PCM. Sonda przechwytuje
wejście do `atari8_pcm_pokey_dac`. Dla każdego odcinka o stałym stanie
lewej kości uwzględnia wszystkie krótsze odcinki prawej. Przed krokiem
C012294 porównuje osobno cztery bity głosów, dwa zatrzaski filtrów
i sześciobitową sumę głośności. Wymaga dokładnej zgodności nawet przy
wyciszeniu. Licznik `digital_chip_clocks` sumuje takty obu kości.

| Próba | Takty obu kości | Różnice cyfrowe | Zapisy PLAY | Ramki PCM | Maks. błąd S16 | Maks. RMS kanału |
|---|---:|---:|---:|---:|---:|---:|
| 9 par SAP/RMT | 4 231 174 986 | 0 | 2 957 978 | 57 260 352 | 2 | 0,510708 |
| 192 próby SKCTL | 81 720 576 | 0 | 57 600 | 1 105 920 | 1 | 0,354290 |

Obie serie przeszły także kontrolę odczytu po przewinięciu i odrzuciły
przesunięcie pojedynczego zapisu o takt. Osobne krótkie kontrole mono
i stereo z `test_rmt_sap_pcm_sdk.py` przeszły z ASan, UBSan i wykrywaniem
wycieków. Pełne serie wykonano w kompilacji zoptymalizowanej. Wyniki
dotyczą wymienionych map, synchronizacji SKCTL i klatki INIT. Pozostaje
ograniczenie okna 300 s dla SAP bez TIME. Status RMT pozostaje EXPERIMENTAL.
