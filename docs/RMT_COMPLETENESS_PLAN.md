# RMT w Sauti: pozostała praca i kryteria ukończenia

## Bieżący cel długoterminowy (2026-12-26)

Doprowadzić istniejący dekoder RMT w Sauti i MaktabaSauti do pełnej obsługi
formatu. Cel pozostaje otwarty do spełnienia wszystkich warunków z sekcji
[Bramka ukończenia](#bramka-ukończenia) dla RMT. Do tego czasu priorytetem
jest RMT. Pozostałe rodziny Atari opisane poniżej stanowią kontekst.

Kod piszemy samodzielnie z myślą o dystrybucji freeware. Możemy analizować
rozwiązania ASAP i porównywać wyniki, bez kopiowania kodu. Tam, gdzie to
możliwe, stosujemy NASM x86-64 z przenośnym odpowiednikiem w C i testami
zgodności. Po każdym etapie aktualizujemy wyniki i listę otwartych problemów.

## Dokładne zapisy PLAY i PCM dziewięciu sterowników RMT8 (2026-12-26)

Nowy profil `rmt.write_timing=staggered-sk` dla stereo v1 wykonuje
po zapisach AUDF, AUDC i AUDCTL dwa zapisy SKCTL w taktach 181 i 185.
Ustawienie `profile=staggered-sk` w mapie udostępnia profil w cyklu F8.
Pozostałe profile działają jak wcześniej.

[Procedura i zakres](ATARI8_RMT_SKCTL_PCM.md#zmierzone-sterowniki-stereo-i-zapisy-skctl-2026-12-26)
obejmują odczyt publicznego SDK i adaptera, trzy pozycje ponownego
odczytu oraz porównanie z zewnętrznym C012294 sterowanym zapisami SAP.
Przenośne C i wersja z NASM dały identyczne rekordy wyników.

- Dziewięć par z manifestu, 2 957 978 zgodnych zapisów PLAY, 57 260 352
  ramki przy 48 kHz. Maksymalna różnica 2 S16 przy progu 7. Sprawdzono
  osiem pełnych TIME i 300 sekund utworu bez TIME. Eksport dziewięciu
  lokalnych map zachował tablice i ustawił odpowiednie harmonogramy.
- Zmiany SKCTL w 192 własnych przypadkach, 57 600 zgodnych zapisów,
  1 105 920 ramek i maksymalna różnica 1 S16. Wszystkie 201 przesunięć
  zapisu o jeden takt wykryto przed porównaniem próbek.
- Przeszły testy odtwarzacza, w tym odrzucenie niewłaściwego wariantu,
  zbyt krótkiego okresu PLAY i porównanie stanu w każdym takcie
  przełączenia SKCTL. Próby rdzenia i map wykonano też z ASan i UBSan.

Wynik dotyczy wskazanych sterowników PAL, linii 0 i jawnych opcji.
Nie rozstrzyga niezależnego PCM pozostałych modułów, sprzętowego
czasowania zapisu ani odczytu binarnych PLR i TUN.

## Strojenie sterowników w mapach odtwarzacza (2026-12-26)

Odtwarzacz SDL przekazuje opcjonalne [ustawienia mapy](rmt-maps/README.md#strojenie-sterownika)
do dekodera MaktabaSauti. Rozpoznaje 51 kluczy dotyczących tablic, masek,
FASTPLAY i konwencji sterownika. Nie przekazuje dowolnych opcji hosta.
Odmawia wczytania nieznanego klucza, duplikatu lub niepoprawnej wartości
i zachowuje dotychczasowe odtwarzanie. Odtwarzacz przechowuje własną
kopię ustawień dla kolejnych podutworów i profili F8.

### Dziewięć lokalnych par RMT8 i SAP

[Manifest](../tests/rmt_measured_drivers.json) zawiera skróty SHA-256
obu wejść i wygenerowanej mapy oraz parametry sondy. Dla każdej pary
porównano 18 rejestrów na granicach klatek PAL. Łącznie 59 525 wierszy.
Przed włączeniem zmierzonych tablic różniło się 185 565 wartości w sześciu
utworach. Po włączeniu tablic różnic było zero. W obu próbach obowiązywał
ten sam FASTPLAY i te same flagi danego sterownika. W trzech utworach
również standardowe tablice dały zgodność.

Dla Why Do You Dance With Me? bez opcji `--command7-audctl` oraz
`--hold-linked-voice` po pomiarze tabel pozostało 1840 różnic w 5800
wierszach. Eksport odmówił zapisu. Z obiema opcjami zgodne było 15 000
wierszy. SAP nie zawiera TIME, więc to ograniczony przedział porównania.

Wszystkie dziewięć map przeszło porównanie odtwarzacza z publicznym SDK
przy 48 kHz przez cały cykl Sauti, do EOF i po trzech przewinięciach.
Łącznie 51 064 454 ramki. Dla Strange Garden pominięcie tablic po stronie
SDK spowodowało błąd porównania. Próba PCM sprawdza przeniesienie ustawień
do odtwarzacza. Nie potwierdza zgodności próbek z niezależnym syntezatorem
ani taktów zapisów wewnątrz PLAY. Eksport obejmuje linię 0, bez odgadywania
kolejnych podutworów. Dane sterownika użytkownik dostarcza jawnie.
Odtwarzanie binarnych PLR i TUN pozostaje otwarte.

### Regresja

- Przeszły `make test-rmt-player` i próby map z ASan, UBSan i LSan
  w wersjach C oraz C z NASM. Sprawdzono także odrzucanie niepoprawnych
  i nadmiarowych ustawień, odczyt po zmianie profilu i powrót do mapy
  bez własnych tablic.
- `make test-rmt-window-x11` objął rzeczywiste upuszczenie pliku na okno
  SDL w wirtualnej sesji KWin dla v0, v1 oraz v2.
- Regresja modulacji z poprzedniego etapu przeszła w dwóch częściach.
  Po zakończeniu `tests/run_atari8_pokey_clock_tests.sh` powłoka odczytała
  fragment zmienionego w trakcie pracy skryptu nadrzędnego i przerwała
  wykonanie. Ponowiono `tests/run_atari8_rmt_tests.sh` ze stałej kopii
  z pominięciem wyłącznie zakończonych testów zegarów. Oba zestawy
  zakończyły się powodzeniem. Próby z zewnętrznymi danymi opisano osobno.

## Tablice instrumentów i modulacja głosu w NASM (2026-12-26)

Wersja x86-64 SysV wykonuje krok tablicy, opóźnienie efektów, zmianę
częstotliwości i vibrato w `sauti_rmt_row.asm`. Przenośne C w
`atari8_rmt_voice.c` oblicza kształt vibrato z fazy. NASM odczytuje
trzy przebiegi o okresach 4, 6 i 10 kroków. Obie wersje pracują na
kopii głosu. Przy błędnej fazie po zmianie tablicy i częstotliwości
`atari8_rmt_voice_tick` zachowuje stan wejściowy i poprzedni wynik.

- `make test-rmt-row` porównał wynik i cały stan po 1 376 256 krokach
  modulacji, w tym 650 169 odrzuconych. Sprawdzono adresację v0 i v1,
  ucięte dane przy chronionej stronie, wszystkie bajty sterujące, pętle
  i wszystkie kombinacje poziomu i fazy vibrato.
- Porównanie całych przebiegów C i NASM opisane w sekcji o obwiedni
  dało 13 599 355 zgodnych wywołań PLAY dla 1979 wejść z 1562 modułów.
- [Niezależna macierz instrumentów](ATARI8_RMT_INSTRUMENT_MATRIX.md#modulacja-nasm-x86-64-2026-12-26)
  potwierdziła zgodność z oryginalnym odtwarzaczem ASAP we wszystkich
  655 360 wierszach z 1792 modułów syntetycznych v1.
- Ponowne porównania PCM z C012294 dały identyczne rekordy jak przed
  zmianą dla 29 wejść v0, 16 podutworów v1 i 240 przedziałów v2.
  W v2 wzorcem pozostaje równoważny segment v1. Wyniki nie rozstrzygają
  obsługi PLR i TUN ani innych odmian sterowników.
- Przeszły testy odtwarzacza SDL oraz testy parsera, głosu, cykli,
  odtwarzania, strumienia i adaptera MaktabaSauti z ASan i UBSan po
  stronie C. Test głosu sprawdzono również w wersji przenośnej.
  W tych uruchomieniach kontrola wycieków była wyłączona.

## Profil POKEY w mapach podutworów (2026-12-26)

Opcjonalny pierwszy wiersz `profile=` w pliku `.rmtmap` ustawia profil
przy wczytaniu mapy. Bez nagłówka odtwarzacz zachowuje bieżący profil
lub używa domyślnego przy pierwszym otwarciu. F8 nadal zmienia profil.
Dziewięć [map](rmt-maps/README.md) zawiera zweryfikowane ustawienia.
Użytkownik wskazuje mapę samodzielnie. Sam plik RMT nie identyfikuje
jednoznacznie harmonogramu zapisów oryginalnego odtwarzacza.

- Siedem map v1 przeszło porównanie z oryginalnymi SAP do końca
  zadeklarowanego czasu dla 16 podutworów (43 859 040 ramek PCM).
- Dwie mapy v0 obejmują 11 pozycji wzorców Delta i First (34 540 993
  ramki). Są to jawne punkty startowe, bez założenia, że każdy jest
  osobnym utworem. Łącznie z 18 przypadkami kontrolnymi wyniki dla
  29 wejść są identyczne z poprzednim raportem (55 488 925 ramek).
- W obu zestawach map największa różnica względem modelu C012294
  wyniosła 2 jednostki S16 przy progu 7. [Procedura porównania](ATARI8_RMT_SKCTL_PCM.md#adapter-odtwarzacza-z-mapą).
- Przeszły `make test-rmt-player` i `make test-rmt-window-x11`, w tym
  odrzucenie błędnego profilu i ponowna próba otwarcia v2. Test map
  z obciętymi danymi i granicą 256 wpisów przeszedł z ASan, UBSan
  i kontrolą wycieków w obu kompilacjach (C oraz C z NASM).

## Odczyt obwiedni instrumentów w NASM (2026-12-26)

Wersja x86-64 SysV dekoduje krok obwiedni i aktualizuje kursor w
`sauti_rmt_row.asm`. Wersja przenośna pozostaje w `atari8_rmt.c`.
Kod rozdziela głośności, zniekształcenie, komendę, parametr, filtr
i portamento. Uwzględnia adresację v0 oraz zawijanie licznika w bajcie.
Błąd pozostawia kursor i wynik bez zmian.

- `make test-rmt-row` porównał 955 051 wywołań C i NASM, w tym 306 281
  poprawnych kroków. Wykorzystano chronione strony pamięci za wejściem
  i wynikiem, wszystkie kombinacje głośności i sterowania, ucięcia oraz
  końce obwiedni od 252 do 255. Test przeszedł też z ASan i UBSan po
  stronie C. Sanitizery nie instrumentują instrukcji NASM.
- Dwa warianty programu zrzucającego rejestry uzgodniły 13 599 355 wierszy
  PLAY dla 1979 wejść z 1562 modułów, w tym 16 wejść siedmiu oryginalnych
  SAP. Weryfikacja obejmuje SKCTL. Raport skrócony o jeden PLAY został
  odrzucony. Pomiar sprawdza C względem NASM na zapisanych wcześniej
  zakresach czasu, bez ponownego ustalania map lub czasu przez ASAP.
- Dla historycznych modułów v0 wszystkie 29 pozycji (55 488 925 ramek)
  dało identyczne rekordy porównania z C012294 jak w wersji C.
  Zgodne były również wszystkie 240 rekordów v2 (1 386 240 ramek).
  Przeszły testy odtwarzacza SDL i publicznego SDK v2.

Do dwóch programów zbudowanych według instrukcji przy `make test-rmt-row`
poniżej przekaż katalog modułów i archiwum SAP oraz oba raporty używane
przez `tests/summarize_rmt_play.py`. Test sprawdza skróty danych, granice
modułów, liczbę wywołań wynikającą z czasu i długość każdego zrzutu.

```sh
python3 tests/compare_rmt_row_corpus.py "$RMT_DIR" build/rmt-row/c build/rmt-row/asm \
  --play-reports build/rmt-row/all-skctl.json build/rmt-row/original-sdk.json \
  --asma "$ASMA_DIR" --jobs 6
```

## FASTPLAY w RMT v2 (2026-12-26)

[Porównanie zegarów i PCM](ATARI8_RMT_V2_SONG_MAP.md#fastplay-i-prędkość-silnika)
obejmuje teraz 240 pełnych przedziałów TIME. W 192 nowych przypadkach
silników 1–4 użyto jawnych okresów 112, 131, 104 i 78 linii. Łącznie
53 784 zapisy PLAY zgodziły się co do taktu, adresu i wartości. Maksymalny
błąd na 1 386 240 ramkach wyniósł 1 S16. Model zewnętrzny wykrył wszystkie
192 przesunięcia okresu o linię. Cztery odrzucenia surowych wzorców przez
analizator ASAP opisano osobno. Weryfikacja FASTPLAY używa sterownika
w tymczasowym SAP i nie potwierdza niezależnego odczytu RMX1.

## Porównanie PCM i taktów PLAY dla v2 (2026-12-26)

[Macierz 48 przedziałów TIME](ATARI8_RMT_V2_SONG_MAP.md#zegary-zapisów-i-niezależne-pcm-dla-map-v2-2026-12-26)
obejmuje zwykłą i współdzieloną pętlę w obu zegarach i układach kanałów.
Zgodne 4 752 zapisy PLAY, 277 248 ramek PCM, maksymalny błąd 1 S16.
Wszystkie 48 podmian linii wykryto. Wyniki C i NASM są identyczne.
SDK i adapter czytają RMX1, a zewnętrzny C012294 otrzymuje zapisy ASAP
z równoważnego segmentu v1. Nadal brakuje niezależnego odtwarzacza
czytającego v2 bezpośrednio i weryfikacji na rzeczywistych eksportach.

## Jawna mapa v2 w odtwarzaczu (2026-12-26)

Adapter przekazuje SDK całą mapę linii v2, zachowując indeksy RMX1 TIME.
`make test-rmt-player` obejmuje test SDL oraz `tests/test_rmt_player_v2_map.c`.
Dla mapy 4,0,2 porównano 12 pełnych strumieni z własnymi wzorcami v1
(69 312 ramek przy 48 kHz, PAL/NTSC, mono/stereo), także od 1/3 długości.
Sprawdzono błędny zakres, linię i liczbę wpisów, nadpisanie czasu oraz
zmianę profilu. Test mapy przeszedł z ASan, UBSan i LSan w C i z NASM.

Gdy trzy deklaracje RMX1 prowadzą do dwóch niezależnych pętli, SDL zachowuje
obraz modułu i czeka na jawną mapę. Test adaptera z ASan, UBSan i LSan
w obu kompilacjach obejmuje teraz także otwarcie bez wcześniejszego
dekodera, odrzucenie dwóch wpisów i wybór trzeciego z poprawnej mapy.
`make test-rmt-window-x11` przeszedł dla v0, v1 oraz v2 stereo NTSC.
W v2 sprawdzono wskazówkę w tytule, błędną mapę, ponowienie przez Xdnd,
PgDn, F8, odtwarzanie i ponowne otwarcie. Test SDL z wyjściem dummy
sprawdza też ponowienie po podmianie pliku na dysku dla mono i stereo,
PAL i NTSC. Dane v2 są syntetyczne. Obsługa rozszerzeń PLR/TUN pozostaje otwarta.

## Mapy v0 i v1 oraz wszystkie linie historycznych modułów v0 (2026-12-26)

Pełny zakres muzyki w mapie zachowuje segment nazw. Testy okna X11
przeszły dla v1 mono i v0 stereo z nazwami. [Pomiar v0](ATARI8_RMT_HISTORICAL_V0.md#wszystkie-linie-startowe-v0)
objął 29 pozycji w 10 modułach PAL. C i NASM dały te same wyniki.
Wszystkie 657 360 zapisów POKEY zgadzało się z historycznym odtwarzaczem.
Maksymalna różnica PCM wyniosła 2 jednostki S16 na 55 488 925 ramkach.
Nadal trzeba ustalić autorskie granice podutworów i zweryfikować pozostałe
warianty odtwarzacza. Mapa wymaga jawnego wyboru.

## Historyczne RMT v0 do końca cyklu Sauti (2026-12-26)

[Porównanie z historycznym playerem](ATARI8_RMT_HISTORICAL_V0.md#zwalnianie-kanału-filtru-i-pcm-do-końca-cyklu-2026-12-26)
ujawniło 305 różnic AUDF po zwolnieniu kanałów przez filtry. W trybie
rozłożonych zapisów v0 zachowujemy teraz wartości przygotowane do wysyłki.
Dla 10 modułów PAL od linii 0 otrzymano 149 760 zgodnych zapisów PLAY
i 13 554 545 ramek PCM w granicach tolerancji (maksimum 2 z 7 jednostek
S16 względem C012294). Przeszły publiczny SDK, adapter, EOF i seek.
Wyniki NASM i C były identyczne. Odbiór dotyczy wstępu i jednego obiegu
przy profilu staggered z SKCTL i INIT. Pozostają inne wejścia, sterowniki
i niezależne ustalenie końców bez TIME.

## Próba okna SDL na wirtualnym pulpicie (2026-12-26)

`make test-rmt-window-x11` uruchamia aplikację na osobnym pulpicie KWin
z XWayland, prywatną sesją D-Bus i urządzeniem SDL dummy. Wymaga
`kwin_wayland`, XWayland, `dbus-run-session`, `pkg-config` i nagłówków X11.
Klient X11 wysyła zdarzenia klawiatury do okien aplikacji i przekazuje
adres pliku ze spacją przez Xdnd jako `text/uri-list`. Odczytuje tytuły
okien i sprawdza dziennik odtwarzacza. Nie korzysta z prywatnego stanu SDL.

W widoku oscyloskopu Ctrl+O otwiera przeglądarkę. Próba objęła moduł
syntetyczny RMT4, mapę z czasami 65 i 99 s, PgDn, F8, anulowanie wyboru,
odrzucenie uszkodzonej mapy, PgUp, odtwarzanie i zatrzymanie. Przed poprawką
ponowne zatwierdzenie tego samego pliku nie usuwało mapy. Po poprawce
ponowne otwarcie przywróciło profil domyślny i czas 5,13 s. Test przeszedł
z NASM i z przenośnym C dla RMT. Pozostałe moduły okna zachowują NASM.
Próba nie obejmuje natywnego protokołu Wayland ani fizycznego wyjścia audio.

Wariant z dekoderem RMT w C można powtórzyć w osobnym katalogu obiektów.

```bash
make OBJDIR=build/rmt-row/window-c \
  RMT_PLAYER_FLAGS= 'RMT_PLAYER_SRC=$(filter %.c,$(MKS_RMT_SRC)) src/decoders/retro/atari8/sauti_decoder_rmt.c src/portable/sauti_rmt_pcm_portable.c' \
  test-rmt-window-x11
```

## Jawne mapy v1 w odtwarzaczu i pełne PCM (2026-12-26)

Odtwarzacz SDL przyjmuje [mapę podutworów](rmt-maps/README.md)
po przeciągnięciu pliku na główne okno. Adapter kopiuje wpisy i przekazuje
do MaktabaSauti zakres adresów, linię i opcjonalny czas każdego wyboru.
Podczas zmiany profilu zachowuje mapę. Przy zmianie wpisu zachowuje profil
i wymaga stałej liczby kanałów. Próbę otwarcia wykonuje przed wymianą
strumienia. Test SDL sprawdza poprawne i uszkodzone pliki map oraz zmianę
wpisów z różnymi czasami. Wypełnianie kolejki RMT oddaje sterowanie po bloku,
gdy od początku wywołania upłynęło 16 ms. Zapobiega to ciągłemu dekodowaniu
w jednym wywołaniu, gdy urządzenie opróżnia kolejkę szybciej od dekodera.

[Porównanie pełnego PCM](ATARI8_RMT_SKCTL_PCM.md#adapter-odtwarzacza-z-mapą)
objęło 16 podutworów z siedmiu obrazów v1, łącznie 43 859 040 ramek.
Wynik adaptera był identyczny z SDK również po przewinięciu. Maksymalny
błąd względem C012294 wyniósł 2 jednostki S16 przy limicie 7. Próba wymaga
jawnych danych oryginalnego programu. Dobór profilu i czasu na podstawie
samego RMT oraz pozostałe warianty formatu pozostają otwarte.

## Profile POKEY w odtwarzaczu SDL (2026-12-26)

F8 przełącza profil bieżącego podutworu i uruchamia go od początku,
zachowując stan odtwarzania, pauzy lub zatrzymania. Pasek tytułu pokazuje
profil. Skrót przypisany przez użytkownika ma pierwszeństwo. PgUp/PgDn
zachowują profil, a otwarcie innego pliku przywraca `default`.

Profil `default` zachowuje dotychczasowe ustawienia SDK. Pozostałe łączą
`rmt.pokey_init=skctl64` i `rmt.init_frame=on` z trybem `rmt.write_timing`
o nazwie profilu. Po `staggered` dla v1 dostępny jest `staggered-40`,
a dla v1 mono także `staggered-41`. Jeśli SDK odrzuci konfigurację,
dotychczasowy strumień pozostaje aktywny.

`make test-rmt-player` przeszedł dla NASM i PORTABLE=1. Próba
`probe_rmt_player_subsongs --profiles plik.rmt linia0 [linia1 ...]`
dla pięciu plików z `tests/rmt_v1_reported_cases.json` objęła 11 podutworów
i 42 kombinacje. Pierwsze 24 576 ramek każdej kombinacji zgadzało się
dokładnie ze strumieniem skonfigurowanym bezpośrednio na wskazanej linii
(1 032 192 ramki na kompilację). Tę próbę przeszedł też wariant przenośny
z ASan, UBSan i kontrolą wycieków. Porównanie sprawdza konfigurację
adaptera. Wierność pełnego PCM względem niezależnego wzorca i dobór
ustawień dla plików pozbawionych danych oryginalnego programu pozostają otwarte.

## Publiczne PCM z niezależnym sterowaniem POKEY (2026-12-26)

W [próbie z siedmioma oryginalnymi SAP](ATARI8_RMT_SKCTL_PCM.md#pcm-z-zapisów-oryginalnego-sap)
C012294 dostał zapisy INIT i PLAY z wykonania oryginalnych programów.
MaktabaSauti odtwarzała osobno obrazy RMT z jawną mapą i zakresem.
Sprawdzono wszystkie 16 podutworów do TIME przy 48 kHz. W 43 859 040
ramkach odchylenie wyniosło najwyżej 2 jednostki S16 przy limicie 7.
Przeszły kontrole EOF, przewijania i resetu. Wspólny start `skctl64`,
ramka INIT oraz jawny wybór profilu określają zakres wyniku.
Nadal otwarte są m.in. porównania z rzeczywistym sprzętem oraz
odtwarzanie segmentów PLR i TUN.

## Stan POKEY po INIT (2026-12-26)

Dla 1562 modułów PAL z połączonego raportu PLAY zbadano 1979 wejść
i 27 654 zapisy INIT. W każdym przypadku program kończył inicjalizację
po 35 568 zegarach. Po wykonaniu wszystkich zapisów stan był identyczny
jak po samym upływie jednej ramki wideo. Porównanie wykonano osobno
w Sauti i w C012294, przy obu ustawieniach resetu. [Metoda i polecenia](ATARI8_RMT_SKCTL_PCM.md#ramka-init).

`rmt.init_frame=on` uruchamia zegary POKEY przez jedną ramkę po resecie,
bez przesuwania początku PCM i wywołań sekwencera. Opcja jest domyślnie
wyłączona. Przeszły testy API, resetu, skoku przez punkt kontrolny,
unieważniania pamięci podręcznej oraz 16 kontroli śladu INIT. Macierz
z C012294 i SDK obejmuje teraz 740 konfiguracji i 7 549 268 ramek.
Przeszły obie wersje, NASM i C z ASan oraz UBSan. Pełna próba PCM
11 wejść z dodatkową ramką przeszła przy 48 kHz w obu harmonogramach.
SDK zachowało 60 061 056 ramek z wykonania zegar po zegarze. Największy
błąd względem modelu C012294 wyniósł 2 jednostki S16.

## Warianty czasowania oryginalnych sterowników SAP (2026-12-26)

W siedmiu [oryginalnych SAP](ATARI8_RMT_SKCTL_PCM.md#oryginalne-programy-sap)
wszystkie 16 wejść zgadza się z Sauti przez cały czas TIME. Porównano
584 190 zapisów w 1 620 451 735 zegarach PAL. Każdy zapis miał zgodny
czas, adres, wartość i kolejność. Dla Enigma part 2 i Time to Turn
dodano `rmt.write_timing=staggered-40`, a dla Crownland
`rmt.write_timing=staggered-41`. Ustawienia są jawne i dotyczą v1.
Pozostałe cztery programy używają `staggered`. Domyślne ustawienie SDK
i SDL pozostaje bez zmian. Nie znamy ogólnej metody wyboru sterownika
z samego obrazu RMT bez informacji o programie SAP.

Przy 8 kHz wybór mapy i zakresu przez publiczne API odpowiada odtwarzaniu
wydzielonego obrazu z wybranej linii przez 7 309 840 ramek na ścieżkę.
Kontrole syntetyczne nowych opcji w C i z NASM przeszły ASan, UBSan
i LeakSanitizer. Zestaw 35 przypadków obejmuje 936 zapisów oraz osobne
próby odrzucenia niezgodnych profili. Porównanie z modelem C012294
i SDK obejmuje teraz 370 konfiguracji i 3 774 634 ramki PAL i NTSC.
Pozostaje ustalenie fazy po INIT i zgodności pozostałych sterowników.

## Czasy zapisów wewnątrz PLAY (2026-12-26)

W [porównaniu z ASAP](ATARI8_RMT_SKCTL_PCM.md#zapis-wewnątrz-play)
zgodziły się czas, adres, wartość i kolejność wszystkich 1 014 021
zapisów w 11 pełnych podutworach z pięciu modułów PAL v1. Użyto
`rmt.write_timing=staggered` i początku po INIT. Zgodność z zegarem
ASAP dotyczy tej macierzy. Osobną próbę z oryginalnymi SAP opisano powyżej.

## Przerywanie przewijania w SDL (2026-12-26)

Podczas odtwarzania historii RMT wątek SDL sprawdza przed pierwszą
ramką i co 1024 ramki, czy użytkownik wybrał nowy cel, zatrzymał
odtwarzanie, zmienił podutwór lub zamknął odtwarzacz. Przerwanie
porzuca roboczą kopię stanu. Gotowe punkty kontrolne mogą pozostać
w pamięci. Zwykłe wywołania seek w MaktabaSauti działają synchronicznie
jak wcześniej. ABI publicznego dekodera nie zmienia się.

Test strumienia przerywa skoki w przód i wstecz po 2048 ramkach.
Porównuje pozycję, licznik ostatniego przewinięcia i kolejne próbki
z równoległym strumieniem. Powtarza porównanie po udanym skoku.
Wszystkie osiem kombinacji RMT4/RMT8, PAL/NTSC i obu harmonogramów
przeszło w C i z NASM przy włączonych ASan, UBSan i LeakSanitizerze.
Test SDL obejmuje również dokładne przejście do końca przy 36 ms
(1728 ramek przy 48 kHz), serię 32 skoków i powrót do odtwarzania
po zatrzymaniu. W teście RMT8 NTSC żądanie skoku do 539. sekundy
przerwano przez zmianę celu, stop, zmianę podutworu i zamknięcie.
Każdą operację sprawdzono z limitem pięciu sekund na urządzeniu SDL dummy.

## Cyfrowy POKEY i filtr PCM po inicjalizacji SKCTL (2026-12-26)

[Metoda i wyniki pomiarów](ATARI8_RMT_SKCTL_PCM.md) obejmują 11 wejść
z pięciu modułów PAL. W obu harmonogramach zapisu po wspólnym SKCTL=0
przez 64 zegary i SKCTL=3 uzyskano zgodność z C012294 przez wszystkie
2 219 064 584 zegary, przy 2 028 042 zapisach. Pełny przebieg cyfrowy
sprawdza cztery głosy, dwa zatrzaski i poziom każdego układu.
W SDK ten stan wybiera się przez `rmt.pokey_init=skctl64`. Domyślny
reset pozostaje bez zmian. Bez wspólnego początku występują różnice.

Wzorzec PCM z niezależnym przetwornikiem i osobną realizacją filtru
przeszedł 280 syntetycznych prób v0/v1/v2 PAL i NTSC przy pięciu
częstotliwościach od 8 do 192 kHz. W obu wersjach (NASM i C)
publiczne API odtworzyło zgodnie ze sprawdzonym strumieniem 2 934 016
ramek, w tym ponowne odczyty po przewijaniu i resecie. Przenośny
wariant przeszedł ASan i UBSan. Dla 11 pełnych podutworów PAL przy
48 kHz porównano 60 061 056 ramek z C012294 w obu harmonogramach
łącznie. Największa różnica wyniosła 2 jednostki S16 przy limicie 7.
To wynik dla wspólnej inicjalizacji i tych samych zapisów POKEY.
Odtwarzacz SDL używa jąder NASM POKEY i FIR na x86-64.
Wersje NASM i C zachowały 30 057 600 ramek dotychczasowego PCM.
W trybie rozłożonych zapisów grupowanie zegarów dało identyczne
30 057 600 ramek jak pojedyncze kroki. Testy API, przewijania
i pamięci podręcznej przeszły. Nadal otwarte są m.in. rozbieżności
z ASAP, faktyczna faza startowa, warianty PLR/TUN i pełna bramka regresji.

## Oryginalne wejścia SAP i moduły w jednym segmencie (2026-12-26)

Próba z `--stepper` i `--skctl` porównała bez różnic 13 552 464 stany
po PLAY dla 1965 wejść z 1556 modułów. **Ścisła konwersja zwróciła kod 1**.
Pozostały cztery odrzucenia, dwa konflikty INIT i jedna różnica liczby
wejść. Zestawienie obu prób zachowuje 1555 modułów ze zgodnymi mapami
(1963 wejścia, 13 547 344 wywołania). Dla pozostałych siedmiu używa
wyłącznie wyników z oryginalnym SAP, w tym dla Koza Fighter.
Łącznie daje to **1562 moduły, 1979 wejść i 13 599 355 zgodnych stanów**.
Liczba wejść obejmuje dwie dodatkowe części Dimos Quest Ingame, do których
potrzebne są adresy z INIT.

Dla siedmiu wyjątków z próby konwersji porównaliśmy Sauti bezpośrednio
z oryginalnymi odtwarzaczami SAP. `tests/rmt_original_drivers.json`
zawiera skróty SHA-256 i pary (adres modułu, linia) odczytane z INIT
w kolejności podutworów SAP. Próba wymaga identycznego segmentu muzyki
bez nakładających się zapisów, pełnej listy czasów i zgodności zbioru
odzyskanych linii dla każdego wydzielonego modułu. Wszystkie 52 011
stanów AUDF, AUDC, AUDCTL i SKCTL po PLAY zgodziły się dla 16 wejść.
Wynik dotyczy stanów po wywołaniu, bez pomiaru czasu poszczególnych
zapisów wewnątrz PLAY.

- Oryginalny Koza Fighter ma jedno wejście, zgodne z mapą Sauti.
  Dla obu UnMEC pominięto problem nakładania się wygenerowanego INIT
  dzięki użyciu oryginalnego programu. Enigma part 2 i Time to Turn
  również przeszły z oryginalnym programem.
- Crownland ma osiem wejść. Kolejność z INIT zachowuje opcja
  `rmt.subsong.lines=0,29,56,68,77,66,54,50`.
- Dimos Quest Ingame zawiera trzy osobne moduły v1. SDK przyjmuje
  `rmt.module_range=9C00-AA65`, `AA66-AB96` lub `AB97-ACB4` z linią 0.
  Wybór wymaga jawnych adresów. Sam obraz muzyki nie zawiera programu
  INIT, a odtwarzacz SDL nie odtwarza automatycznie tej listy.

Test publicznego API porównał wszystkie 16 wejść przy 8 kHz do czasów
TIME z SAP. Wybór zakresu i indeksu w jawnej mapie dał identyczne
7 309 840 ramek PCM jak otwarcie wydzielonych plików z jawną linią.
Sprawdzono także EOF, przewinięcie do ramki 113 i reset. To wewnętrzna
zgodność SDK. Wierność PCM względem niezależnej syntezy pozostaje otwarta.
Adapter RMT4 na x86-64 wybiera próbki mono w NASM SSE2. Test przy granicy
strony pamięci obejmuje bloki 0–128 ramek i wszystkie wartości S16.
Wersja przenośna kopiuje pierwszy kanał w C. Dla RMT8 kopiowany jest
cały blok stereo. Testy SDL RMT4 i RMT8 przeszły. Testy zakresu w C
i NASM oraz test adaptera przeszły z ASan, UBSan i LeakSanitizerem.
Po odrzuconym otwarciu wejście zamyka wywołujący. Uzupełniono tę
obsługę w teście błędnych zakresów po wykryciu wycieku 15 uchwytów.

Do programu zrzutu rejestrów i próbnika PLAY zbudowanych jak niżej
należy dodać przełącznik `--skctl` w teście z `--stepper`. Skrypt
dla oryginalnych SAP włącza go sam. Program `module-range` buduje
`tests/run_atari8_rmt_tests.sh`. Zbiór ASMA i narzędzia wzorcowe
pozostają poza repozytorium. Plik wynikowy musi być nowy.

```sh
python3 tests/probe_rmt_original_drivers.py "$RMT_DIR" "$ASMA_DIR" \
  build/rmt-regression/registers build/list_rmt_player_subsongs \
  build/rmt-row/reference-steps build/rmt-row/original-sdk.json \
  --range-probe build/rmt-regression/module-range
python3 tests/summarize_rmt_play.py build/rmt-row/all-skctl.json build/rmt-row/original-sdk.json
```

## Odtwarzacz Linuksa i NASM na x86-64 (2026-12-26)

Przeglądarka plików rozpoznaje rozszerzenie `.rmt`. Odtwarzacz SDL korzysta
z istniejącego dekodera MaktabaSauti dla RMT4 i RMT8. SDK wybiera domyślny
podutwór i ustala czas trwania. Przy nieznanej długości adapter zwraca
zero ramek w metadanych. Przewijanie działa w osobnym wątku. Jeśli SDK rozpoznało kilka
podutworów, pasek tytułu pokazuje numer bieżącego podutworu i liczbę
znanych pozycji. Klawisze Page Up i Page Down wybierają poprzedni lub
następny podutwór z zawijaniem, o ile nie przypisano im innych akcji.
Przy częściowym rozpoznaniu widoczny jest tylko znany zakres. Zmiana
zachowuje stan odtwarzania, pauzy lub zatrzymania, zeruje pozycję i
aktualizuje czas trwania. Nowy strumień powstaje przed zamknięciem
poprzedniego, więc nieudany wybór nie kasuje kolejki audio.

Test SDL sprawdza oba tryby RMT na dwuczęściowych modułach o różnych
długościach podutworów. Porównuje cały PCM drugiego podutworu z odczytem
od jawnie wskazanego wiersza. Osobny test na pięciu zewnętrznych plikach
z sumami SHA-256 w `tests/rmt_v1_reported_cases.json` sprawdza po 24 576
ramek przy 48 kHz na każdą z 11 pozycji. Pliki muzyczne dostarcza się
lokalnie. Polecenie przyjmuje katalog tych pięciu plików.

```sh
make test-rmt-player-corpus RMT_REPORTED_DIR="$RMT_DIR"
```

Wersja x86-64 (SysV) czyta wiersze ścieżek w `sauti_rmt_row.asm`.
Obsługuje nuty, głośność, pauzy, tempo, skoki i zawijanie na granicy
256 bajtów. Wersja SDL przelicza próbki S16 na float w `sauti_rmt_pcm.asm`
z użyciem SSE2. Wersja przenośna zachowuje implementacje w C. Kod NASM
powstał w Sauti. Program ASAP służy wyłącznie do zewnętrznych porównań.

```sh
make test-rmt-row
make test-rmt-player
make PORTABLE=1 OBJDIR=build_portable test-rmt-player
make test-maktabasauti-rmt
```

Test wierszy sprawdza 262 674 przypadki, w tym odczyt na końcu dostępnej
strony pamięci. Test SDL używa wirtualnego urządzenia audio i sprawdza
wszystkie 65 536 wartości S16 oraz odtwarzanie RMT4 i RMT8.

Porównanie C i NASM na lokalnym zbiorze 1562 modułów objęło pierwsze
1000 taktów rejestrów logicznych od automatycznie wybranego początku.
Wszystkie przebiegi były zgodne. Osobne porównanie PCM objęło po 500 ms
przy 8 kHz dla 11 podutworów z pięciu modułów. Próbki były identyczne.
Oba pomiary sprawdzają zgodność implementacji w Sauti. Wierność syntezy
względem sprzętu wymaga odrębnego sprawdzenia.

Aby powtórzyć porównanie rejestrów, zbuduj dwa warianty programu
`tests/dump_atari8_rmt_registers.c` z plikami C wymienionymi w zmiennej
`common` skryptu `tests/run_atari8_rmt_tests.sh`. W wariancie NASM dodaj
`-DSAUTI_RMT_ROW_EXTERNAL` i obiekt z `sauti_rmt_row.asm` w formacie ELF64.

```sh
python3 tests/compare_rmt_row_corpus.py "$RMT_DIR" build/rmt-row/c build/rmt-row/asm --ticks 1000
```

## Pełne czasy referencyjne na 1562 modułach (2026-12-26)

Wariant NASM z odzyskiwaniem map i niezależnym sprawdzeniem wejść INIT
porównał 1965 wejść z 1556 modułów przez pełne czasy podane przez ASAP.
Wszystkie 9 893 959 porównanych wierszy rejestrów logicznych były zgodne.
W 1555 modułach zgadzały się również liczba i mapa wejść. **Ścisły test
zakończył się kodem 1**. Ograniczenia dotyczą siedmiu modułów.

- Koza Fighter ma w Sauti jedno wejście. Drugie wejście ASAP wskazuje
  obszar nazw. Jego 4000 wierszy sprawdzono z jawną linią 7 i wliczono
  w powyższy pomiar odtwarzania. Automatyczna mapa Sauti pozostaje [0].
- W UnMEC Outro i UnMEC Main wygenerowany kod INIT nakłada się na dane
  modułu. Osobny przebieg bez opcji `--asap-entry-map` porównał obie
  pozycje od linii 0 przez 14 726 wierszy bez różnic. Weryfikacja mapy
  INIT pozostaje otwarta. Raport oznacza taki przypadek statusem
  `reference-mapping-unsupported`.
- ASAP odrzucił Enigma part 2, Time to Turn, Dimos Quest Ingame oraz
  Crownland. Dla tych plików brakuje porównania pełnych czasów w tej próbie.

Wynik dotyczy rejestrów. Do potwierdzenia wierności PCM wymagany jest
osobny wzorzec. Polecenie dla narzędzi opisanych wyżej i lokalnego
katalogu z programami asapscan oraz asapconv wygląda następująco.

```sh
python3 tests/probe_atari8_rmt_all_subsongs.py "$RMT_DIR" "$ASAP_DIR/asapscan" \
  build/rmt-row/asm build/list_rmt_player_subsongs --full-duration \
  --include-single --strict-discovery --recover-discovery --asap-entry-map \
  --report-json build/rmt-row/all-songs.json
```

## Czas odtwarzacza, PCM i wywołania PLAY (2026-12-26)

Odtwarzacz SDL włącza nową opcję SDK `rmt.reported_limit=on`.
Domyślnie SDK zachowuje limit sekwencji. Dla odzyskanej mapy PAL v1
przy standardowym zegarze i bez jawnego ustawienia pętli można skrócić
pojedynczy przebieg do dodatniego raportowanego czasu bez flagi LOOP.
Jawny czas odtwarzania ma pierwszeństwo. W Flatfish daje to 157,237 s
zamiast wielogodzinnej sekwencji. To umowny koniec według raportu.
Przed skróceniem Sauti sprawdza jeszcze 100 klatek PAL po tej granicy,
po każdym PLAY, na obu układach POKEY. Niezerowa głośność dowolnego
głosu, błąd lub przekroczenie limitu 120 000 wywołań analizy zachowuje
pełny cykl. To kontrola ograniczonego okna. W Flatfish pierwsza ponowna
aktywność po granicy wypada na wywołaniu 48 000 liczonym od zera,
około 83 s po pozycji 31 360.

`tests/probe_atari8_rmt_lengths.c --reported` po zbudowaniu z tymi samymi
źródłami co program zrzutu rejestrów sprawdza wszystkie odzyskane wejścia
podanych modułów PAL v1. Dla 1562 modułów oba warianty, NASM i C, zwróciły
identyczne zestawienia 1977 wejść. Limit skrócił 656 przebiegów, zachował
43 mimo krótszego raportu i pozostawił 1278 pozostałych bez zmian.
Test SDK z ASan i UBSan obejmuje podtrzymywaną nutę, aktywność tylko
drugiego układu, oba harmonogramy zapisów, odczyt do EOF, dokładny seek
i pierwszeństwo jawnych ustawień czasu, pętli oraz zegara.

Na pięciu plikach z manifestu porównano PCM 11 wejść z osobnym asapconv
przy 48 kHz do krótszego z dwóch końców. Odczyt odtwarzacza do EOF
i ponowny seek do ostatniego bloku przeszły. Na 30 030 528 wspólnych
ramkach bez przesunięcia czasu korelacja próbek 13 kanałów wyniosła
od −0,227 do 0,319. Kosinus mocy STFT powyżej 50 Hz wyniósł od 0,540
do 0,994. Największa różnica długości to 26 978 ramek dla Perplexity,
indeks 1. Wierność PCM pozostaje otwarta.

Wariant przenośny z kontrolą głośności zwrócił dla wszystkich 11 wejść
identyczne pliki S16LE jak wcześniejszy NASM z limitem czasu. Oba
odczyty obejmują 30 057 600 ramek do końca wybranego przez odtwarzacz.

Dodatkowa diagnostyka Flatfish obejmuje pierwsze 80 s obu kanałów.
Poniższe wyniki dotyczą lewego kanału przy 48 kHz i niezmienionym
punkcie startu PCM. Użyto funkcji `metrics` z `probe_rmt_player_pcm.py`
i diagnostycznego renderera `render_atari8_rmt_pcm.c`.

| Wariant | Korelacja próbek | Korelacja RMS 20 ms | Kosinus mocy STFT |
| --- | ---: | ---: | ---: |
| Domyślny | 0,0291 | 0,4662 | 0,5658 |
| Zapis rozłożony w czasie | 0,3319 | 0,1196 | 0,8970 |
| Jak wyżej z diagnostycznym zegarem 1 773 490 Hz | 0,3992 | 0,1195 | 0,8971 |
| Zapis rozłożony i odtworzenie 22 zapisów INIT, 35 568 zegarów | −0,1473 | 0,1066 | 0,5220 |

Lepszej zgodności widma po zmianie harmonogramu towarzyszy niższa
korelacja RMS. Zostawiono domyślne ustawienia zegara i zapisów SDK.

Porównanie asapscan sprawdza ostatni stan klatki wideo. Nowa opcja
`--stepper` skryptu `probe_atari8_rmt_all_subsongs.py` używa FASTPLAY
i porównuje każdy PLAY. W 11 wejściach zgodne były wszystkie 79 293
wiersze. Pełny przebieg z opcją `--stepper build/rmt-row/reference-steps`
dodaną do powyższego polecenia porównał 13 552 464 wywołania PLAY
w 1965 wejściach z 1556 modułów. Dla 312, 156, 104 i 78 linii na PLAY
sprawdzono odpowiednio 1618, 174, 50 i 123 wejścia. Najdłuższe miało
60 144 wywołania. Wszystkie porównane wartości AUDF, AUDC i AUDCTL były
zgodne. Ścisły test zwrócił kod 1 z powodu tych samych siedmiu wyjątków
co test klatek wideo. Oba UnMEC porównane osobno bez mapy INIT przeszły
14 726 wywołań. Zewnętrzny program testowy buduje się osobno od biblioteki.

```sh
make build/probe_rmt_player_subsongs
python3 tests/probe_rmt_player_pcm.py "$RMT_DIR" build/probe_rmt_player_subsongs "$ASAP_DIR/asapconv" build/rmt-row/new-pcm
cc -std=gnu99 -O2 -Dcpu_trace=0 '-Dtrace_cpu()=((void)0)' -I"$ASAP_DIR" tests/probe_rmt_reference_steps.c "$ASAP_DIR/asap-asapscan.c" -lm -o build/rmt-row/reference-steps
```

Skorygowano też przybliżony INIT w rendererze diagnostycznym. Zapisy
na pełne adresy POKEY są teraz sprawdzane na niezerowym stanie.
Próba 78 przypadków przeszła. Na trzech stereo i jednym mono z raportu
[obserwowanego INIT](ATARI8_RMT_OBSERVED_INIT.md) ponowny pomiar po
poprawce nadal daje taki sam PCM dla przybliżonego i obserwowanego INIT.

## Wcześniejszy plan Atari

Cel: pełna obsługa pięciu rodzin audio Atari 8-bit w Sauti — RMT, SAP,
LZSS POKEY, VGM POKEY i MPT — wraz z weryfikacją oraz commitem i pushem
po każdym większym etapie. Rodziny rozwijamy równolegle; gotowość jednej
nie oznacza ukończenia pozostałych. Dekoder RMT jest obecnie eksperymentalny. Szczegółowe wyniki
historyczne i polecenia odtworzenia pomiarów znajdują się w
[README Atari 8-bit](../src/decoders/retro/atari8/README.md).

Aktualne zestawienie dowodów i ograniczeń zawiera
[stan pięciu rodzin](ATARI8_AUDIO_STATUS.md).

2026-12-23: ponownie sprawdzono pięć przypadków enumeracji z raportu
1562 modułów na aktualnym kodzie. Domyślna ścieżka SDK używa już
`atari8_rmt_subsongs_recover`; historyczny skaner zachowuje inną politykę.
Nie zastąpiono go bezwarunkowo odzyskiwaniem ani nie zmieniono odtwarzania.

| Moduł | Aktualna odzyskana mapa linii |
| --- | --- |
| At Arion Line Title | 0 |
| Pang Ingame 4 | 0 |
| Perplexity | 0, 53, 61, 64, 67, 74, 138 |
| Flatfish | 0 |
| Firstie | 0 |

Wszystkie 11 wejść uzgodniło po 300 logicznych wierszy rejestrów z ASAP:
3300 wierszy, bez różnic liczby wejść i bez błędów odtwarzania. To nie
odbiór analogowego PCM ani pełnego czasu utworów. Nowy test
`tests/test_atari8_rmt_reported_cases.py KORPUS LIST_SUBSONGS` sprawdza
te konkretne mapy i SHA-256 z `tests/rmt_v1_reported_cases.json`; muzyka
pozostaje poza repozytorium. LIST_SUBSONGS buduje się z
`tests/list_atari8_rmt_subsongs.c` i `atari8_rmt.c`. Opcja
`--legacy-control` odtwarza błąd regresji na historycznym skanerze.
Dowody: `build/rmt-v1-reported-cases/`. Szersza próba zachowała znane
rozbieżności Koza Fighter ([0] wobec ASAP [0,7]) i odrzucenie wyciętego
Dimos Quest Ingame przez ASAP; jej kod 1 nie został zaliczony jako sukces.

Opcja `--sdk-host HOST` nowej regresji sprawdza dodatkowo mapę domyślnego
otwarcia przez publiczny SDK. HOST to program z
`tests/probe_atari8_rmt_recovered_host.c`. Dla każdego oczekiwanego wejścia
porównuje on pełne 500 ms PCM domyślnego wyboru, jawnego `auto` i ręcznej
linii, różne porcje odczytu, reset, seek, odrzucenie seek za końcem
bez zmiany dalszego PCM oraz EOF wynikające z jawnego limitu czasu.
Nie utożsamia tego limitu z naturalnym końcem utworu ani z niezależnym
odbiorem PCM; porównywane ścieżki korzystają z tego samego POKEY.
Przebieg SDK z ASan/UBSan przeszedł: 11 wejść po 4000 ramek,
44000 ramek na każdą z trzech pełnych ścieżek, bez doliczania powtórzeń
seek/reset. Dowody i terminalny kod 0: `build/rmt-v1-reported-cases/sdk/`.

2026-12-21: poprawiono historyczne polecenie v0 `7/$80`, które błędnie
wybierało DAC. Nowe niezależne wzorce wszystkich parametrów polecenia 7,
szersza macierz efektów, regresja v1 i pełna bramka RMT przeszły.
[Zakres i ograniczenia odbioru](ATARI8_RMT_HISTORICAL_V0.md) zachowują
otwarte niezależne PCM, profile zmodyfikowanych playerów i payloady v2.

2026-12-21: [niezależna macierz instrumentów v1](ATARI8_RMT_INSTRUMENT_MATRIX.md)
uzgadnia 1792 własne moduły i 655360 logicznych wierszy z oryginalnym
playerem ASAP: wiele instrumentów, wszystkie kanały oraz granice indeksów
obwiedni `$FC–$FF`. To osobny dowód PAL/instrument speed 1, bez zamykania
pełnego czasowania, PCM i pozostałych profili.

2026-12-21: [macierz SDK instrumentów v1](ATARI8_RMT_INSTRUMENT_SDK.md)
sprawdza wszystkie 1792 moduły przez 500 ms i 48 przez 11 s w trzech
natywnych wyborach wejścia. Pełne PCM NASM/C, porcjowanie, reset, seek,
rollback i jawny EOF przeszły. Nie zamyka to niezależnego PCM: osobna
referencja ujawniła 81 różnic obecności sygnału i dalszą pracę nad INIT
oraz przełączaniem wolnych liczników POKEY. Naturalne końce i podutwory
pozostają oddzielnymi wymaganiami.

2026-12-21: [wspólna poprawka wolnych połączeń POKEY](ATARI8_POKEY_SLOW_JOIN.md)
usunęła ponowne opóźnianie rozpoczętego impulsu. Niezależne 32768 prób
cyfrowych, pełna regresja pięciu rodzin i nowe pełne 1840 prób SDK przeszły.
Domyślny PCM tego korpusu nie zmienił się względem `5088b5af`; otwarte
niezależne PCM i naturalne końce zachowują swój status. Osobna
[praca nad odbiornikiem SAP](ATARI8_SAP_RECEIVE_HOLD.md) pozostaje prototypem,
z otwartą interakcją krótkiego Init i pełnym odbiorem przed wdrożeniem.
Osobno pozostaje dokładne złożone przejście rozłączenie + szybki zegar:
kontrola 2048 konfiguracji ujawnia różnice obu wersji rdzenia z C012.

## Wspólna praca nad pięcioma rodzinami POKEY

Zakres rozszerzony na polecenie użytkownika z 2026-12-08 obejmuje
**RMT, SAP, LZSS POKEY, VGM POKEY oraz MPT**. MPT obejmuje
MPT/MPD/MD1/MD2 i banki D8/D15; banki nie są szóstą rodziną.

Każda zmiana wspólnego POKEY,
PCM, resetu lub zegarów wymaga kontroli natywnego playera RMT,
SAP B/C/D/S wykonywanego przez emulowany procesor, strumienia SAP R,
rozpakowanych ramek LZSS POKEY odtwarzanych przez SAP R oraz harmonogramu
poleceń VGM w jednostkach 1/44100 sekundy oraz rozpoczętej ścieżki MPT.
Bramka MPT sprawdza układ danych, banki, sterowanie, instrumenty,
odsłuch PCM pojedynczej próbki MD1 i prywatne rdzenie MD2. Prywatny
odtwarzacz MPT/MPD łączy już INIT/PLAY/PCM, reset, seek i jawny koniec;
udostępnia go eksperymentalny publiczny adapter z jawnym profilem MPT 2.4.
MD2 udostępnia też eksperymentalny adapter z jawnymi zasobami profilu/D8,
a MD1 analogiczny adapter z jawnym wyborem D8/D15 i rygorystycznym profilem
własnej pamięci, oba we własnym rejestrze aplikacji. Pełny dispatcher,
pozostałe RAM/I/O MD1 i szerszy korpus pozostają do wykonania.
Zgodność jednego formatu nie stanowi dowodu zgodności drugiego. Osobno
pozostają sekwencer/instrumenty RMT oraz programy, przerwania i planowanie
SAP, dekompresja i interpretacja wariantów LZSS oraz kontener/polecenia VGM.
Wspólne polecenie regresji: `make -j5 test-atari8-pokey-formats`; dotychczasowe
`make test-atari8-rmt-sap` jest aliasem tej bramki pięciu rodzin.
Osobno: `make test-atari8-sap`, `make test-atari8-lzss`, `make test-atari8-vgm`
i `make test-atari8-mpt`. Zakres MPT opisuje [plan rodziny MPT](MPT_COMPLETENESS_PLAN.md).
Wyniki cyfrowe i PCM nadal raportujemy oddzielnie.
Nowa samodzielna regresja SAP przeszła na poprawkach filtrów POKEY pod
ASan/UBSan z wykrywaniem wycieków: B/C/D/S/R, jawny rejestr adaptera/hosta
i 200 współbieżnych sesji w 10 wątkach. To kontrola działania i niezależności
instancji, bez deklaracji zgodności PCM rzeczywistych nagrań ani testu TSAN.

LZSS POKEY obsługuje jawnie wybrane aktualne profile `lzss-sap -8`, `-2` i
`-6`: dziewięć rejestrów mono, początkowe literały i tokeny 8/12/16-bitowe. Implementacja
strumieniowa ma limit liczby ramek i sprawdza poprawność odwołań do historii.
Rejestry i PCM po rozpakowaniu są porównywane z SAP R. Publiczny dekoder
`lzss-pokey-experimental` wymaga jawnego wyboru kodeka, profilu i zegara;
korzysta ze wspólnego renderera SAP R. Od 2026-12-10 rozpakowuje ramki
podczas odtwarzania, bez pełnego obrazu rejestrów. Wariant
`lzss-pokey-experimental` nadal buforuje i waliduje całe
skompresowane wejście przy otwarciu. Nowy `lzss-pokey-stream-experimental`
czyta je przyrostowo przez stałe okno 21 B, obsługuje nieznaną długość,
źródła nieprzewijalne oraz `WOULD_BLOCK` podczas odczytu. Seek/reset i pętla
są dostępne dla źródeł przewijalnych; bez `lzss.frames` długość pozostaje
nieznana, a błędy dalszych danych są zgłaszane podczas odtwarzania.
Starszy wariant `-x` jest dostępny przez jawne `lzss.version=legacy`.
Plik nie określa zegara ani profilu; nie wolno odgadywać tych parametrów
z samego poprawnego rozpakowania. Testy PCM jawnie wybierają PAL/NTSC
i częstotliwość ramek w otaczającym nagłówku SAP R.

VGM obsługuje kontener 1.61/1.70/1.71, także opakowany gzip jako VGZ, z jednym lub dwoma
POKEY, z zegarem głównym i opcjonalnym zegarem drugiego POKEY
z nagłówka rozszerzonego 1.70/1.71. Drugi układ daje prawy kanał PCM,
pierwszy lewy; przy pojedynczym układzie wynik pozostaje mono. Obsługiwane są zapisy `0xBB`, pauzy
`0x61/62/63/70..7f` oraz koniec `0x66`. Zarezerwowane zakresy poleceń
są pomijane zgodnie ze zdefiniowaną długością argumentów dla tych wersji. Publiczny dekoder
`vgm-pokey-experimental` ma automatyczne rozpoznawanie nagłówka. Zegar nie
jest zaokrąglany do PAL/NTSC; dodatkowe jawne API zegara w integratorze PCM
zachowuje ograniczenia i wyniki wcześniejszego API PAL/NTSC. Inne
rodziny chipów, DAC i bloki danych pozostają poza zakresem. Dodatkowy
nagłówek obsługuje zegar drugiego POKEY i osobne głośności obu układów.
Modyfikator głośności nagłówka jest obsługiwany. Działają
pętle skończone `vgm.loops=N` i nieskończone `vgm.loops=infinite` lub `loop=on`,
reset i dokładny seek przez odtwarzanie; nie deklarujemy pełnego VGM ani
zgodności sprzętowej na podstawie testów własnego wspólnego modelu POKEY.

## Standardowy RMT

- **Odtwarzanie i efekty:** zweryfikować pełny zakres formatu v1: RMT4 i RMT8,
  tabele instrumentów, nuty, efekty, tempo, skoki i współdzielenie kanałów.
  Usunąć lub uzasadnić pozostałe przybliżenia strojenia i nieobsługiwane
  kombinacje, w szczególności połączony bas. Porównanie pojedynczych próbek
  rejestrów na początku utworu nie dowodzi poprawności całego odtwarzania.
- **Subsongi i długość:** rozwiązać znane rozbieżności automatycznego wykrywania
  wejść w modułach ze współdzielonymi danymi. Zweryfikować końce, pętle,
  raportowaną długość i jawny wybór pozycji, również przy niejednoznacznych
  lub uszkodzonych danych.
- **POKEY i PCM:** wyjaśnić różnice czasowania impulsów, filtrów, fazy
  początkowej i odtwarzania PCM. Oddzielić błąd emulacji cyfrowej od różnic
  filtru analogowego, częstotliwości próbkowania oraz fazy rendererów.
- **API i integracja:** potwierdzić zachowanie dekodera z domyślną rejestracją,
  błędami, alokacją, pozycją, zakończeniem, resetem i dokładnym seekiem dla
  mono/stereo, PAL/NTSC i obsługiwanych częstotliwości próbkowania.
- **Pełna walidacja:** uruchomić aktualny korpus rzeczywistych modułów i
  przypadki syntetyczne przez pełne utwory oraz wszystkie ustalone subsongi;
  zapisać przypadki nieporównywalne i ich przyczyny. Nie traktować błędu
  programu referencyjnego jako zgodności ani niezgodności Sauti.

## Zmodyfikowane playery i inne warianty

- Osobno zinwentaryzować warianty playerów, niestandardowe tabele i opcje
  strojenia. Zweryfikować je na parach moduł–oryginalny player, a nie tylko
  na standardowym playerze ASAP. Gdy plik RMT nie zawiera danych drivera,
  ustalić jawny sposób ich dostarczenia; nie da się wiarygodnie odtworzyć
  brakujących danych przez zgadywanie.
- Rozszerzyć dowody dla obsługiwanego formatu v0 o historyczne pliki i
  playery. [Pierwszy autentyczny korpus v0](ATARI8_RMT_HISTORICAL_V0.md)
  obejmuje już dziesięć modułów mono/stereo i oryginalny player zgodny
  bajtowo z eksportami SAP. Poprawka startu, tabel instrumentu i kolejności
  PLAY uzgadnia wszystkie 150000 wierszy bez przesunięcia. Pełna regresja
  RMT oraz nowe wzorce oryginalnego playera przeszły z ASan/UBSan.
  Pozostaje niezależny odbiór analogowego PCM, dokładnego czasowania
  zapisów i szerszych wejść/końców v0; zgodność rejestrów nie zamyka tych
  punktów. Uzupełnić obsługę roboczego v2, w tym znanych
  segmentów wpływających na odtwarzanie. Nie deklarować
  interpretacji nieustalonego formatu binarnego jako ukończonej; dla
  niedookreślonych elementów zapisać źródło semantyki lub ograniczenie.

## RMT v2: granica opublikowanej specyfikacji — 2026-12-21

2026-12-23: `atari8_rmt_song_time` podaje długość utworu od wybranej linii.
Jeden takt prędkości to jedna klatka o 312 liniach PAL. Engine 2, 3 i 4
nie dzieli tej klatki; skraca wynik tylko przez szybszą obwiednię.
Wzorzec trzech nut daje 40 ms przy engine 1 i 20 ms przy engine 2, z
pętlą, tak jak zewnętrzny ASAP. Na 1557 plikach korpusu milisekundy i
flaga pętli zgadzają się z ASAP. Koza Fighter zostaje przy linii 0 i
22462 ms; drugiego wejścia z obszaru nazw nie dodano. Bajt długości 0
nadal oznacza 256 wierszy. Adapter podaje ten raport jako
`rmt.subsong.N.time_ms` i `rmt.subsong.N.time_loop`. Zapisane TIME w
`rmt.song.N.time` zostaje tekstem metadanych. Otwarcie bez TIME nie
zmienia limitu cykli. To nie jest naturalny koniec ani niezależne PCM.
PLR/TUN pozostaje otwarte.

2026-12-23: bajt długości ścieżki 0 oznacza 256 wierszy i taki obieg nie jest
pomijany jako cichy. Własny wzorzec powtarza `$3d` o głośności zero w
linii 0, nutę 0 w linii 2 i nutę 7 w linii 4. Przy `SONGS 3` lista to
0, 2 i 4. Drugi wiersz zostaje na tej samej linii. Ta sama sekwencja z
długością 1 daje tylko 2 i 4; `SONGS 3` jest wtedy odrzuceniem, a
`SONGS 2` przyjmuje 2 i 4. PCM od linii 0 przez 200 ms zgadza się z
jawną mapą `0,2,4` i z v1 od linii 0, a różni się od startu w linii 2.
Drugi utwór przez 101 ms zgadza się z v1 od linii 2. Na tej długości
`atari8_rmt_default_line` jest 0 także dla v1. `SONGS 4` pozostaje
odrzuceniem. Biblioteka bez zmian. PLR/TUN i niezależne PCM pozostają
otwarte.

2026-12-23: dwa obiegi samego `$3d` o głośności zero nie są wejściami i nie
zasłaniają późniejszych utworów. Własny wzorzec powtarza taką głośność
w liniach 0 i 2. Linia 4 gra nutę 0, linia 6 gra nutę 7. Przy `SONGS 2`
lista to 4 i 6. Wiersz od linii 0 zostaje na głośności zero. PCM od linii
4 przez 200 ms zgadza się z jawną mapą `4,6` i z v1 od linii 4, a różni
się od startu w linii 0. Drugi utwór przez 101 ms zgadza się z v1 od
linii 6. Na v1 `atari8_rmt_default_line` jest 4; na RMX1 zostaje 0, a
otwarcie używa odzyskania. `SONGS 3` pozostaje odrzuceniem. Biblioteka
bez zmian. PLR/TUN i niezależne PCM pozostają otwarte.

2026-12-23: nuta i głośność na różnych kanałach nie tworzą wejścia. Własny
wzorzec w linii 0 gra nutę o głośności zero i głośność na drugim kanale,
a linia 1 wraca do niej. Linie 2 i 3 kładą te same zdarzenia na jeden
kanał. Linia 5 gra nutę 15. Przy `SONGS 2` lista to 2 i 5. Pierwszy
wiersz linii 0 ma nutę bez głośności i głośność na innym kanale. Od
linii 2 pierwszy wiersz jest nutą bez głośności, drugi jest samą
głośnością tego kanału. PCM od linii 2 przez 200 ms zgadza się z jawną
mapą `2,5` i z v1 od linii 2, a różni się od startu w linii 0. Drugi
utwór przez 101 ms zgadza się z v1 od linii 5. Na v1
`atari8_rmt_default_line` jest 2; na RMX1 zostaje 0, a otwarcie używa
odzyskania. `SONGS 3` pozostaje odrzuceniem. Biblioteka bez zmian.
PLR/TUN i niezależne PCM pozostają otwarte.

2026-12-23: cicha linia, która wchodzi w już brzmiącą pętlę, zostaje
wejściem. Własny wzorzec gra pętlę w linii 0. Linia 2 jest pusta, a linia
3 skacze do linii 0. Przy `SONGS 2` lista to 0 i 2. Pierwszy wiersz od
linii 2 nie ma nuty, drugi ma nutę linii 0. PCM od linii 0 przez 200 ms
zgadza się z jawną mapą `0,2` i z v1 od linii 0, a różni się od startu
w linii 2. Drugi utwór przez 101 ms zgadza się z v1 od linii 2.
`SONGS 3` pozostaje odrzuceniem. Biblioteka bez zmian. To nie jest
samodzielna pusta pętla. PLR/TUN i niezależne PCM pozostają otwarte.

2026-12-23: pusta pętla na początku nie jest wejściem, gdy dalej są
brzmiące utwory. Własny wzorzec ma dwie puste linie i skok z linii 2 do
linii 0, potem utwory w liniach 3 i 5. Przy `SONGS 2` lista to 3 i 5.
Trzy wiersze od linii 0 nie mają nuty. PCM od linii 3 przez 200 ms
zgadza się z jawną mapą `3,5` i z v1 od linii 3, a różni się od startu
w linii 0. Drugi utwór przez 101 ms zgadza się z v1 od linii 5. Na v1
`atari8_rmt_default_line` jest 3; na RMX1 zostaje 0, a otwarcie używa
odzyskania. `SONGS 3` pozostaje odrzuceniem. Biblioteka bez zmian.
PLR/TUN i niezależne PCM pozostają otwarte.

2026-12-23: dwa wstępy mogą wejść w jedną pętlę. Własny wzorzec gra linię
0, potem linię 1, a linia 2 wraca do linii 1. Linia 3 jest drugim
wstępem i też skacze do linii 1. Przy `SONGS 2` lista to 0 i 3. Drugi
wiersz obu utworów ma nutę linii 1. PCM pierwszego wstępu przez 200 ms
zgadza się z jawną mapą `0,3` i z v1 od linii 0, a różni się od startu
w linii 3. Drugi utwór przez 101 ms zgadza się z v1 od linii 3.
`SONGS 3` pozostaje odrzuceniem. Biblioteka bez zmian. PLR/TUN i
niezależne PCM pozostają otwarte.

2026-12-23: wejście może być samą linią skoku. Własny wzorzec skacze
z linii 0 do linii 3, a drugi utwór powtarza linię 1. Przy `SONGS 2` lista
to 0 i 1. Pierwszy wiersz od linii 0 jest już na linii 3. PCM przez
200 ms zgadza się z jawną mapą `0,1`, z v1 od linii 0 i z v1 od linii 3,
a różni się od startu w linii 1. `SONGS 3` pozostaje odrzuceniem.
Biblioteka bez zmian. Numer nie jest przesuwany na pierwszą linię,
która niesie track. PLR/TUN i niezależne PCM pozostają otwarte.

2026-12-23: ostatnia linia bez skoku jest wejściem, a odczyt za segmentem
jest błędem. Własny wzorzec powtarza linię 0 przez skok w linii 1. Linia 2
kończy moduł. Przy `SONGS 2` lista to 0 i 2. PCM linii 2 przez 50 ms
zgadza się z jawną mapą `0,2` i z v1. Żądanie 200 ms zwraca błąd po
prefiksie dłuższym niż te 50 ms i krótszym niż całe żądanie; stan
sekwencera po błędzie zostaje. Pętla linii 0 przez 200 ms jest kompletna.
`SONGS 3` pozostaje odrzuceniem. Biblioteka bez zmian. PLR/TUN i
niezależne PCM pozostają otwarte.

2026-12-23: łańcuch dłuższy niż jedna linia używa tej samej reguły.
Własny wzorzec ma wstęp w linii 0, skok do pętli linii 1 i drugi utwór
od linii 3. Przy `SONGS 2` lista to 0 i 3; linia pętli nie jest wejściem.
PCM wstępu przez 200 ms zgadza się z jawną mapą `0,3` i z v1 od linii 0,
a różni się od startu w linii 1. Drugi utwór przez 101 ms zgadza się
z v1 od linii 3. `SONGS 3` pozostaje odrzuceniem. Biblioteka bez zmian.
PLR/TUN i niezależne PCM pozostają otwarte.

2026-12-23: wiele utworów v2 bez jawnej mapy używa kolejności wejść
strukturalnych v1 tylko wtedy, gdy jest ich dokładnie tyle, ile deklaruje
`SONGS`. `DEFSONG` i `TIME` indeksują tę listę. Ścisłe
`atari8_rmt_subsongs` nadal zwraca brak mapy. Inna liczba, `legacy`,
PLR/TUN i niezależne PCM pozostają otwarte. Ponowny odczyt
`dev` `d5cef176` (2026-10-29) nadal nie zapisuje wierszy utworów.
Propozycja `TUN` jest otwarta i nie ma ustalonego układu binarnego;
nic jej jeszcze nie czyta ani nie zapisuje. Nie wprowadzono własnego układu.

2026-12-23: [strumień nie przechowuje ignorowanych rozszerzeń v2](ATARI8_RMT_V2_SONG_MAP.md).
Cały plik jest sprawdzany przed alokacją; kopiowane są moduł, RMX1 i RUNAD.
Własna macierz 16 profili do 8 MiB obejmuje FASTPLAY 112 i DEFSONG 2,
pełne PCM oraz seek/reset/EOF. Zbadane, przypięte ścieżki eksportu/odczytu
upstream 1.36 nadal używają V1; nazwa ExportV2 nie definiuje payloadów PLR/TUN.
Ich obsługa i automatyczna mapa pozostają otwarte.

2026-12-22: [pełne okna jawnych map v2](ATARI8_RMT_V2_SONG_MAP.md)
mają osobny odbiór publicznego SDK: 72 konfiguracje mono/stereo,
PAL/NTSC, trzy częstotliwości PCM i dwie różne kolejności trzech utworów.
Pełne PCM, DEFSONG/TIME, porcjowanie, seek/reset/rollback i stabilne EOF
przechodzą na C i NASM. Oryginalny player ASAP na równoważnym v1
uzgadnia 3072 logiczne wiersze. To nie odbiór analogowego PCM,
automatycznego mapowania metadanych ani PLR/TUN.

2026-12-22: zgodnie z nowym priorytetem użytkownika następne etapy
koncentrują się na v2, przy zachowaniu zakresu pięciu rodzin. Ponownie
pobrano aktualny `1.36/doc/rmt_format.md`; blob nadal wynosi
`a1016ed65b1963a9ef82291cea64c1b1abab3da3`. Opis PLR/TUN nie został
uzupełniony o format obiektów/relokacji ani strojenia. Nie nadajemy tym
segmentom własnego, niezgodnego układu.

Pierwsza poprawka v2 egzekwuje zastrzeżenie typu `RMT` dla pierwszego
segmentu modułu. Dodatkowe `RMT0`–`RMT9` są teraz błędem formatu,
zamiast zostać pominięte jako nieznane rozszerzenie. Inspekcja, iterator
segmentów i parser odrzucają je bez zmiany wyników lub kursora; zwykły
nieznany segment `ABC1` nadal jest pomijany. Test z faktycznym poprzednim
parserem wykrywa dawną akceptację, bez błędu sanitizera.

Stan funkcjonalny v2 należy rozróżniać następująco:

| Obszar | Aktualny zakres |
| --- | --- |
| Moduł bez rozszerzeń | Odtwarzanie podstawowego formatu zgodnie z kompatybilnością v1; testy parsera i SDK obejmują wersję 2. |
| RMX1, RUNAD i metadane | Inspekcja i obsługiwany podzbiór metadanych; procedura wyświetlania nie jest wykonywana. |
| Wiele utworów | Działa jawne `rmt.subsong.lines`, wybór/default z `DEFSONG` i przypisany `TIME`. Bez mapy używana jest kolejność wejść strukturalnych, gdy ich liczba równa się `SONGS`; inna liczba pozostaje nieobsługiwana. Dalsza linia tego samego łańcucha, także linia pętli, nie jest dodatkowym wejściem. Ostatnia linia bez skoku jest wejściem; następny odczyt poza załadowanym segmentem jest błędem i nie zmienia stanu sekwencera. `TIME` może skończyć się wcześniej. Wejściem może być sama linia skoku; odtwarzanie idzie do celu, a numer zostaje przy tej linii. Drugi wstęp może wskoczyć w pętlę już objętą przez pierwszy utwór; linia pętli nie dostaje wtedy własnego numeru. Pusta pętla na początku nie jest wejściem, gdy później są brzmiące utwory. `atari8_rmt_default_line` na RMX1 zostaje przy linii 0; otwarcie bez mapy używa odzyskanego brzmiącego wejścia. Cicha linia, która skacze w już brzmiącą pętlę, zostaje wejściem. Nuta i głośność na różnych kanałach nie tworzą wejścia. Te same zdarzenia na jednym kanale, także w dwóch liniach, zostają wejściem. Dwa obiegi samego `$3d` o głośności zero nie są wejściami i nie zasłaniają późniejszych utworów. Bajt długości 0 oznacza 256 wierszy; obieg o głośności zero zostaje wtedy wejściem, a ta sama sekwencja o długości 1 go pomija. |
| PLR/TUN | Rozpoznawanie segmentów; odtwarzanie odrzucane do czasu ustalenia ich binarnej semantyki. |
| Pełny odbiór v2 | Nadal otwarty: szersze mapy/końce i niezależne PCM, w tym przyszłe zdefiniowane rozszerzenia. |

Regresję tej wąskiej zmiany sprawdzają kompletne programy parsera,
adaptera i publicznego hosta RMT z ASan/UBSan, LSan wyłączonym.
Nie zmieniono POKEY, NASM, ABI ani zachowania poprawnych nieznanych
rozszerzeń. Nie powtarzano pełnej kosztownej bramki pięciu rodzin.
Dowody lokalne: `build/rmt-v2-priority-audit/`, aktualny dokument
referencyjny, źródło poprzedniego parsera, komendy, logi i manifest odbioru.
Odizolowany prototyp złożonego AUDCTL pozostaje osobną, niewłączoną pracą.

Ponownie sprawdzono [oficjalny opis formatu na domyślnej gałęzi 1.36](https://github.com/raster-atari-org/RASTER-Music-Tracker/blob/1.36/doc/rmt_format.md)
i jego [przypiętą rewizję](https://github.com/raster-atari-org/RASTER-Music-Tracker/blob/78f89a9cdbbc021417ecbe2ba11312612ec02c8a/doc/rmt_format.md).
Oba odczyty mają Git blob `a1016ed65b1963a9ef82291cea64c1b1abab3da3`.
Dokument przedstawia v2 jako projekt z 2026-01-06: określa kontener,
metadane RMX1, RUNAD oraz ogólny nagłówek dodatkowych segmentów.
PLR opisuje jako relokowalny player, a TUN jako strojenie; nie określa
pełnej reprezentacji danych strojenia, rekordów relokacji ani sposobu
wyboru wejść wewnątrz obiektu PLR.

Sauti udostępnia inspekcję tych segmentów i odrzuca ich odtwarzanie jako
`UNSUPPORTED`, zamiast pomijać dane wpływające na brzmienie. Pozostaje
to rzeczywiste ograniczenie. Do zamknięcia tego punktu potrzebny jest
opis binarny lub zgodny eksporter/player z przykładami i sprawdzalnym
zachowaniem. Same nazwy segmentów nie uzasadniają wymyślenia własnego
układu. Rozwój pozostałych wersji RMT i czterech innych rodzin trwa.

## Bramka ukończenia

1. Macierz formatów, efektów i trybów ma wskazywać implementację, źródło
   semantyki, test i wynik dla każdego elementu w zakresie celu; brak
   nieuzasadnionych ścieżek `UNSUPPORTED` dla obsługiwanego wejścia.
2. Testy porównawcze rejestrów przechodzą bez różnic dla całych dostępnych
   utworów i wszystkich porównywalnych subsongów. Zestaw raportuje osobno
   odrzucone referencje, błędy dekodera i różnice danych.
3. Cyfrowy przebieg POKEY przechodzi porównanie bez różnic na ustalonej,
   powtarzalnej macierzy rzeczywistych śladów zapisów i testów granicznych.
   Porównania PCM mają zapisany wzorzec, wyrównanie, metrykę oraz liczbową
   tolerancję uzasadnioną różnicami modeli i pomiarami; sama wysoka korelacja
   obwiedni nie wystarcza. Przypadki bez wiarygodnego wzorca pozostają jawne.
4. Testy publicznego API obejmują cały powyższy zakres, w tym seek odtwarzany
   ponownie z identycznym wynikiem Sauti, oraz przechodzą wymagane sanitizery.
5. Flaga `EXPERIMENTAL` zostaje usunięta dopiero po przejściu tych bramek i
   przeglądzie udokumentowanych ograniczeń. Każdy większy etap otrzymuje
   zweryfikowany commit i push.

## Aktualny punkt kontrolny

- Na kodzie `aa90e55` ponowne porównanie 1533 modułów wyodrębnionych z
  lokalnego ASMA dało 22 995 000 zgodnych wierszy rejestrów: po 15 000 na
  moduł ze standardowym playerem ASAP. Jeden dodatkowy wyodrębniony moduł
  ASAP odrzucił i nie został porównany. Test nie sprawdzał oryginalnych
  zmodyfikowanych playerów ani zgodności PCM. W pierwszych 1000 wierszach
  184 moduły używały 15 kHz, a 59 zmieniało wolny dzielnik; migawki nie
  wykrywają krótszych zmian między wierszami.
- Na aktualnym kodzie trzy lokalne pliki RMT zgodne są z ASAP przez pierwsze
  15 000 wierszy każdy. Pięciosekundowe porównanie PCM tych plików przy
  eksperymentalnych opóźnionych zapisach dało korelację 100-ms obwiedni
  0,9930–0,9999 oraz korelację próbek od −0,0284 do 0,5518 w pięciu kanałach
  wyjściowych. To pomiar, nie dowód, który renderer odpowiada sprzętowi.
- Dekoder jest nadal eksperymentalny. Wyniki określonej próbki nie są
  podstawą do wiarygodnej oceny procentu ukończenia ani terminu.

- W dodatkowej próbce 12 modułów znaleziono utwór, którego pięciosekundowy
  miks miał korelację obwiedni −0,581 wobec ASAP, mimo zgodnych 250 wierszy
  rejestrów i zgodnego początku utworu. Obwiednie izolowanych kanałów miały
  korelacje 0,998–1,000, a wzajemna korelacja kanałów 1 i 3 wynosiła −0,333
  w Sauti i +0,327 w ASAP. Testowa, przybliżona inicjalizacja zmieniła te
  wartości odpowiednio na +0,335 i +0,327 oraz korelację obwiedni miksu na
  +0,986. Jest to diagnoza fazy startowej, nie uzasadnienie zmiany domyślnej
  inicjalizacji ani dowód zgodności ze sprzętem. W lokalnym ASAP zewnętrzne
  wyciszenie zatrzymuje liczniki, dlatego diagnostyka izolacji odrzuca
  sprzężone tryby wykryte w migawkach rejestrów; krótsze zmiany między
  migawkami pozostają poza zakresem tej kontroli.

- Nowa diagnostyka porównuje cyfrowy stan POKEY-a takt po takcie dla
  rzeczywistych zapisów wytwarzanych przez natywny player RMT. Trzy lokalne
  moduły mono i jeden stereo zgodziły się z niezależnym modelem przez pięć
  sekund po ręcznym wyrównaniu faz dzielników. Bez tego wyrównania występują
  rozbieżności; test nie rozstrzyga fizycznego stanu początkowego ani PCM.

- W 59 lokalnych modułach zmieniających wolny dzielnik znaleziono trzy z
  różnicą cyfrowego przebiegu kanałów po jednoczesnej zmianie dzielnika i
  włączeniu szybkiego zegara. Poprawka usuwa te różnice w pięciosekundowym
  porównaniu z wyrównanymi fazami; jeden utwór zachowuje osobną różnicę
  filtra. Przy domyślnym starcie zmieniła próbki PCM jednego z 59 utworów,
  ale pomiar sam nie rozstrzyga zgodności sprzętowej ani pełnego PCM.

- 2026-12-07: usunięto zależność dokładniejszego próbkowania drugiego filtra
  od niezależnego szybkiego zegara kanału 1. Nowy test wobec lokalnego modelu
  c012294 obejmuje 1536 konfiguracji i 4608000 taktów po rozgrzewce: liczba
  różnic spadła z 31364 do zera. Samodzielna regresja bez referencji sprawdza
  niezależność połączeń w 144 konfiguracjach. W pięciosekundowym porównaniu
  czterech lokalnych modułów z ręcznym wyrównaniem faz nie pogorszył się
  żaden porównywany zatrzask. Moduł mono ma teraz zero różnic cyfrowych
  (wcześniej 942 takty drugiego filtra); w stereo zniknęło 3339 różnic drugiego
  filtra na drugim chipie. Osobne różnice pierwszego filtra w stereo pozostają.
  To zgodność przebiegu cyfrowego dla tych samych zapisów, nie potwierdzenie
  całego PCM ani stanu początkowego sprzętu.
  Pełna samodzielna regresja RMT oraz nowy i wybrane istniejące testy modelu
  referencyjnego przeszły pod ASan/UBSan z wykrywaniem wycieków. Przy tej
  kontroli naprawiono brak zamknięcia wejścia w teście hosta po spodziewanym
  nieudanym otwarciu; reguły własności i alokacje produkcyjne są bez zmian.

- 2026-12-07, kolejny krok po `fd39268`: dokładniejsze próbkowanie obejmuje
  również pierwszy filtr z niezależnym szybkim źródłem. Zmiana zegara źródła
  zachowuje oczekującą próbkę filtra, a ścieżka dwóch szybkich timerów zachowuje
  ją także podczas eksperymentalnego opóźnionego STIMER. Nowy test 1536
  konfiguracji zmniejszył liczbę różnic z 529066 do zera na 4608000 taktach;
  osobny przegląd 14592 przypadków faz resetu dał zero różnic na 7296000
  taktach. Dodano dwa krótkie syntetyczne ślady wzorcowe do zwykłego testu
  jednostkowego bez zależności od zewnętrznego modelu. Nie oznacza to jeszcze
  potwierdzenia zgodności PCM ani fizycznej fazy początkowej POKEY.
  Porównanie przed/po na 59 lokalnych modułach wybranych ze względu na zmiany
  wolnego dzielnika wykazało poprawę siedmiu utworów i brak pogorszeń. Wszystkie
  59 mają teraz zero różnic czterech wyjść i dwóch filtrów na każdym aktywnym
  chipie w pierwszych pięciu sekundach, przy ręcznym wyrównaniu faz i rozłożonych
  zapisach (wcześniej 52). Porównywano ten sam ślad zapisów natywnego playera;
  dłuższe fragmenty, inne moduły, domyślny reset i PCM wymagają osobnej walidacji.
  Pełna samodzielna regresja RMT, nowe testy pierwszego filtra, wcześniejszy
  test drugiego oraz wybrane istniejące testy filtrów i timerów przeszły pod
  ASan/UBSan z wykrywaniem wycieków. Kontrole C99, składni skryptu i białych
  znaków również przechodzą.

- 2026-12-07: diagnostyka A/B PCM zapisuje teraz osobno korelację próbek,
  korelację obwiedni, RMS i udział zmienionych próbek w raporcie JSON, wraz
  z błędami i pominięciami. Harmonogram rozłożonych zapisów można wybrać
  jednocześnie dla obu rendererów. Siedem testów obejmuje m.in. odwrócenie
  sygnału przy identycznej obwiedni i brak wyniku korelacji dla ciszy.
  Porównanie fd39268 z poprawką pierwszego filtra, na pierwszych pięciu
  sekundach 59 modułów i 76 kanałów, przy domyślnym starcie zmieniło PCM
  11 kanałów w obu harmonogramach. W jednoczesnym zapisie żadna korelacja
  obwiedni z ASAP nie zmieniła się o więcej niż 0,01; przy rozłożonych zapisach
  dwa kanały miały spadki o 0,010017 i 0,017116. To otwarte rozbieżności PCM;
  cyfrowa zgodność z c012294 po wyrównaniu faz nie rozstrzyga zgodności PCM
  z ASAP przy natywnym resecie. Przyczyny wymagają rozdzielenia, nie dobrania
  arbitralnej fazy początkowej. W tym kroku zmieniono narzędzia pomiarowe,
  bez dalszych zmian kodu dekodera; 15 testów diagnostyki PCM przechodzi.

- 2026-12-07: dodano wspólną diagnostykę natywnego RMT i wykonywanego SAP
  z tego samego utworu. Najpierw wymaga identycznego PCM ASAP z wejściowego
  RMT i przekonwertowanego SAP; dopiero potem porównuje obie ścieżki Sauti.
  Cztery lokalne utwory mono/stereo przeszły tę kontrolę na pięciosekundowych
  fragmentach, dla obu harmonogramów RMT. Trudny moduł mono 06321 ma nadal
  ujemną korelację obwiedni z ASAP w obu ścieżkach: -0,650272 dla domyślnego
  RMT i -0,562372 dla SAP. Problem PCM nie ogranicza się więc w tej próbce
  do natywnego odtwarzacza RMT; przyczyny nadal trzeba rozdzielić. Nie zmieniono
  resetu ani kodu produkcyjnego. Pięć nowych testów diagnostyki włączono do
  bramki SAP; player z konwersji, muzyka i PCM pozostają wyłącznie lokalne.
  Pełna regresja SAP przeszła pod ASan/UBSan z wykrywaniem wycieków; łącznie
  20 testów sparowanej diagnostyki, A/B i metryk PCM również przechodzi.

- 2026-12-07: kontrola przechwytywania i odtwarzania zapisów rejestrów pozwala
  porównywać RMT i SAP przy wspólnym stanie po INIT. Naprawiono odczyt poza
  tablicą w diagnostyce SAP: format śladu v2 pokazuje dwa małe generatory
  oraz rzeczywisty wspólny stan poly9/17. Dodano przechwytywanie zapisów
  natywnego RMT bez zmian kodu produkcyjnego i trzy testy syntetyczne:
  logiczne zapisy obu harmonogramów RMT, migawki mono/stereo SAP oraz
  identyczność PCM z programu SAP i odtworzonego śladu przy tym samym INIT.
  Testy włączono do bramki SAP z ASan/UBSan i wykrywaniem wycieków.
  Lokalny moduł mono 06321 daje identyczny PCM po odtworzeniu 2250 zapisów
  SAP w pięciu sekundach. Natywny RMT zapisuje te same wartości w tej samej
  kolejności, ale różnice cykli nie są stałym przesunięciem. Po podstawieniu
  jego harmonogramu przy wspólnym INIT zmienia się 7,3704% próbek, a korelacja
  obwiedni z ASAP pozostaje około -0,7113. Nie uzasadnia to strojenia resetu
  ani globalnego przesunięcia zapisów. Kontrola dotyczy eksperymentalnego
  frame-restart i odtwarzania mono SAP-B z zapisami D200–D208; nie stanowi
  walidacji domyślnego startu, stereo ani wszystkich programów SAP.
  Pełna bramka SAP oraz trzy nowe testy przeszły pod ASan/UBSan z wykrywaniem
  wycieków; kontrola negatywna potwierdza zmianę PCM po pominięciu zapisów.
  Przechodzą też 24 istniejące testy diagnostyki PCM RMT oraz kontrole składni
  Pythona, skryptu powłoki i białych znaków.

- 2026-12-07: do wspólnego rozwoju RMT i SAP dołączono LZSS POKEY.
  Pierwszy rdzeń dekodowania obsługuje jawnie wybrany aktualny profil
  `lzss-sap -6`, bez kopiowania ani linkowania zewnętrznego odtwarzacza.
  Rozpakowywanie jest strumieniowe, bez alokacji, z limitem ramek i kontrolą
  odwołań do historii. Testy obejmują literały, stałe rejestry, nakładające
  się kopie, długość i odległość 256, zawinięcie historii, niepełne dane
  oraz 4096 wygenerowanych strumieni. Dwadzieścia porównań z niezależnym
  kompresorem daje identyczne rejestry i koniec strumienia. Testy połączenia
  z SAP R dają identyczny PCM oryginalnych i rozpakowanych ramek, dla
  PAL/NTSC, FASTPLAY i obu mikserów. Nie oznacza to zgodności sprzętowej.
  Dodano bramkę `make test-atari8-pokey-formats`, obejmującą wszystkie trzy
  formaty. Publiczne otwieranie plików LZSS, pozostałe profile oraz seek
  nadal pozostają do implementacji; parametrów zegara i kompresji nie
  można odczytać z tego surowego formatu.
  Pełna bramka RMT + SAP + LZSS POKEY przeszła z ASan/UBSan i wykrywaniem
  wycieków, razem z opcjonalnymi 20 porównaniami kompresora referencyjnego.
  Przechodzą też kompilacja C99 z ostrzeżeniami traktowanymi jako błędy,
  kontrola składni Pythona i powłoki oraz kontrola białych znaków.

- 2026-12-07: dodano publiczny adapter `lzss-pokey-experimental` i wpis
  w domyślnym rejestrze MaktabaSauti. Otwarcie jest wyłącznie jawne:
  `params.codec`, `lzss.profile=lzss16` oraz `lzss.clock=pal|ntsc`.
  Sonda ma zawsze wynik zero, również z rozszerzeniem `.lz16`. Adapter
  waliduje i rozpakowuje pełne wejście (do 8 MiB, domyślnie 30000 ramek
  rejestrów, maksymalnie 1000000), po czym przekazuje własną kopię obrazu
  do istniejącego SAP R. Nie dodano drugiej implementacji POKEY, miksera,
  generowania PCM, seeku ani resetu. Zegar i FASTPLAY są jawne; opcje
  schedulera i podutworów SAP nie są przekazywane. Testy adaptera obejmują
  identyczny PCM z nieskompresowanym SAP R, własność danych, seek po EOF,
  nieudany seek bez zmiany pozycji, reset, powtarzanie, błędne opcje,
  uszkodzone dane, limit ramek i sprzątanie przy błędach alokacji. Otwarcie
  wymuszone i brak automatycznego wykrywania sprawdzono również przez pełny
  domyślny rejestr (`make test-maktabasauti-lzss`). Nadal brakuje pozostałych
  profili i bieżącego rozpakowywania przy odczycie PCM.
  Pełna bramka RMT + SAP + LZSS POKEY, w tym testy powtarzania i 20
  porównań z niezależnym kompresorem, oraz test domyślnego rejestru przeszły
  pod ASan/UBSan z wykrywaniem wycieków. Kontrole C99, składni skryptu
  i białych znaków również przechodzą.

- 2026-12-07: czwartą rodziną jest VGM POKEY. Dodano parser, harmonogram
  poleceń, odtwarzanie przez wspólny POKEY/PCM oraz publiczny dekoder
  `vgm-pokey-experimental` z automatycznym rozpoznawaniem i własnością danych.
  Pierwszy zakres to nieskompresowany VGM 1.61/1.70/1.71, pojedynczy chip,
  zapisy `0xBB`, standardowe pauzy i koniec `0x66`. Obsługiwane są reset,
  dokładny seek oraz częstotliwości wyjściowe 8000–192000 Hz. Zegar nagłówka
  pozostaje jawny; osobne API inicjalizacji PCM nie zmienia wcześniejszych
  ograniczeń PAL/NTSC. Pauzy mają wspólny licznik 44100 Hz i są przenoszone
  na skumulowane granice zegara POKEY, bez dryfu od zaokrąglania każdej pauzy.
  Testy obejmują 16 kombinacji zegara i częstotliwości PCM, zgodność próbek
  z bezpośrednim wykonaniem znanych zapisów, długie i krótkie pauzy, EOF,
  seek/reset, 4096 wygenerowanych strumieni, limity i błędy alokacji. Otwarcie
  automatyczne przeszło przez pełny domyślny rejestr MaktabaSauti. Pozostają
  VGZ, wiele chipów, pętle, DAC/bloki danych, dodatkowy nagłówek, korekta
  głośności, metadane oraz walidacja rzeczywistych nagrań względem niezależnego
  odtwarzacza. Nie deklarujemy kompletnej obsługi VGM ani zgodności sprzętowej.
  Pełna bramka RMT + SAP + LZSS + VGM oraz test domyślnego rejestru VGM
  przeszły pod ASan/UBSan z wykrywaniem wycieków. Przechodzą też C99
  z ostrzeżeniami jako błędami, składnia skryptu i kontrola białych znaków.

- 2026-12-07, po wypchnięciu `704a469`: VGM obsługuje skończone pętle przez
  `vgm.loops=N` (N dodatkowych przebiegów, domyślnie zero). Intro wykonuje
  się raz; skok zachowuje timery, szum, filtry, integrację PCM i licznik czasu.
  Parser sprawdza granicę polecenia w punkcie pętli i niezerową deklarowaną
  długość. Pętli bez czasu nie można włączyć; limity godziny i dwóch milionów
  wykonanych poleceń obejmują całość po powtórzeniach. Seek/reset zachowują N.
  Szesnaście porównań z ręcznie rozwiniętym VGM daje identyczne PCM i EOF;
  trzy dalsze kontrole obejmują 1000 powtórzeń jednotaktowej pętli przy
  8/44,1/192 kHz, w tym przebiegi krótsze od próbki PCM. Testy obejmują też
  seek do późniejszego przebiegu, błędne metadane, opcje i limity. Pełne testy
  VGM oraz domyślnego rejestru przeszły pod ASan/UBSan z wykrywaniem wycieków.
  Kod wspólnego POKEY/PCM oraz RMT/SAP/LZSS nie zmienił się w tym kroku.

- 2026-12-07: na polecenie użytkownika zamknięto aktywny zakres na pięciu
  rodzinach: RMT, SAP, LZSS POKEY, VGM POKEY i MPT. Dodano pierwszy etap MPT:
  niezależne widoki układu MPT/MPD/MD1/MD2, historyczny zapis ze ścieżkami
  dopełnionymi do wspólnej długości, banki D8/D15 i jawne łączenie par.
  Brak banku MD1/MD2 ma własny wynik błędu; nie jest zamieniany na ciszę.
  Pokrycie obejmuje wszystkie zdefiniowane warianty, oba znaczniki nagłówka,
  pełną tablicę 16 próbek, granice i mutacje. Lokalnie zweryfikowano dwa MPT
  (w tym nadmiar 6 bajtów w historycznym zapisie) oraz pary MD1+D15 i MD2+D8.
  Publiczny odtwarzacz MPT, sekwencer, instrumenty i PCM pozostają do dodania;
  test MPT w bramce pięciu rodzin sprawdza na razie tylko warstwę danych.
  Pełna bramka przeszła pod ASan/UBSan z wykrywaniem wycieków; osobne testy
  lokalnych przykładów pod sanitizerami również przechodzą. Macierz i plan:
  [MPT_COMPLETENESS_PLAN.md](MPT_COMPLETENESS_PLAN.md).

- 2026-12-07: dodano warstwę sterowania MPT 2.4: ładowanie pozycji, nuty,
  wybór instrumentu, odstępy, tłumienie, tempo, przerwanie patternu, stop
  i skoki. Zachowano kolejność kanałów i liczniki ośmiobitowe. Odczyt
  patternu dopuszcza współdzielone końcówki, ale nie wychodzi poza obraz
  modułu. Ścieżki mają oddzielne długości logiczne i fizyczne dopełnienie.
  Limity wywołań, cykli skoków bez czasu i łańcucha poleceń chronią przed
  zawieszeniem, a błędy są transakcyjne. Opcjonalny oracle uruchamia lokalnie
  złożony oryginalny player w maszynie 6502 używanej przez SAP: 47 przypadków
  syntetycznych, 46091 wywołań i 5126 wierszy dało zgodny stan. Sprawdzono
  też po 10000 wywołań dwóch MPT i jednego MD1 oraz 3456 wywołań MD2.
  W MD2 następne ładowanie przekracza logiczną ścieżkę; znaczenie naturalnego
  końca pozostaje otwarte. Sampler był wyłączony; to dowód sterowania,
  nie instrumentów, cykli CPU, rejestrów POKEY, PCM ani próbek MD1/MD2.
  Sekwencer i oracle są w bramce MPT, która pozostaje częścią wspólnej
  bramki pięciu rodzin. Wspólne POKEY/PCM oraz RMT/SAP/LZSS/VGM są bez zmian.

- 2026-12-07: dodano jawną politykę skończonego końca MPT po ostatniej
  pozycji ścieżki 0, z odczekaniem tempa ostatniego wiersza, zachowaniem
  kanałów i bez dodatkowego wywołania. Tryb ścisły pozostaje domyślny;
  błędne skoki i zbyt krótkie kanały nie stają się EOF. Obsłużono koniec
  przy 128 pozycjach mimo zawinięcia indeksu bajtowego. Badany MD2 daje
  EOF po 3456 zgodnych wywołaniach w wybranej polityce, nie jako domniemany
  stop oryginalnego kodu. Kontrola inicjalizacji ujawniła też błędny opis
  256 bajtów nagłówka jako nazw instrumentów: są to cztery banki strojenia.
  Poprawiono API i dokumentację oraz dodano odczyt zgodny z oryginalnym
  CZEST. 54 przypadki dały 51274 zgodne wywołania sterowania i 55296
  zgodnych odczytów strojenia. Bramka MPT i lokalne przykłady przeszły
  ASan/UBSan z wykrywaniem wycieków. Instrumenty, sampler i PCM pozostają
  do wykonania; inne rodziny i wspólny model dźwięku nie zmieniły się.

- 2026-12-07, po wypchnięciu `dcd08be`: dodano wykonywanie obwiedni MPT 2.4:
  16 kroków, tłumienie bajtowe, restart na nucie, zachowanie kursora i cache
  wygaszania po zmianie instrumentu bez nuty, podtrzymanie i późniejsze
  wygaszanie. Polecenia częstotliwości 1..7 są przekazywane jako deskryptory,
  jeszcze bez wykonania. Rozszerzony oracle porównuje stan obwiedni i parametry
  pobrane przez oryginalny AKJMPZ. 452 przypadki dają zgodność 121805 wywołań
  i 487220 kroków kanałowych; cztery lokalne moduły dają kolejne 133824 kroki
  z samplerem wyłączonym. Testy MPT i porównania przeszły ASan/UBSan z kontrolą
  wycieków. Pełne częstotliwości/modulacja, sampler, PCM i publiczny adapter
  MPT pozostają do dodania; inne rodziny i wspólny model dźwięku są bez zmian.

- 2026-12-07, po wypchnięciu `cb2d6ef`: dodano obliczanie częstotliwości
  instrumentów MPT 2.4: osiem trybów modulacji, siedem działań, transpozycję,
  opóźnienie, sprzężenie filtrów, parowanie basu i końcowe AUDF/AUDC/AUDCTL.
  RANDOM oraz tablice konkretnego drivera są jawnymi danymi wejściowymi.
  602 przypadki dają 275405 zgodnych wywołań i 1101620 kroków kanałowych
  względem oryginalnego playera. Cztery lokalne moduły dają kolejne 133824
  kroki przy wyłączonym samplerze. Bramka MPT i porównania przechodzą
  ASan/UBSan z wykrywaniem wycieków. Pozostają harmonogram zapisów, sampler,
  PCM i publiczny adapter; wspólny POKEY/PCM i pozostałe rodziny są bez zmian.

- 2026-12-07: zgodnie z priorytetem ASM osiem trybów modulacji i siedem
  działań częstotliwości MPT wykonuje teraz NASM x86-64; C pozostaje wzorcem
  testowym i wariantem PORTABLE. 983040 porównań daje zgodne wyniki.
  Połączony silnik MPT/MPD zatwierdza sekwencer, instrumenty i zapisy razem,
  umożliwiając ponowienie całego kroku po uzupełnieniu brakujących wejść.
  1382359 uporządkowanych zapisów pasuje do oryginalnego kodu; jawny stop
  ma osobną kolejność zerowania. Natywna/przenośna regresja i porównania
  oryginalnego kodu przechodzą ASan/UBSan z kontrolą wycieków. MD1/MD2 nie
  przechodzą przez ten silnik bez implementacji samplera. Dokładne czasy
  magistrali i PCM pozostają do dodania; inne rodziny i wspólny rdzeń są
  bez zmian. Zakres nadal obejmuje pięć rodzin.

- 2026-12-07: do NASM przeniesiono też inicjalizację parametrów nuty MPT,
  transpozycję z opóźnieniem i obliczanie częstotliwości kanału zależnego
  od filtra. Kontrola granic w C poprzedza wejście do jądra. Łączna liczba
  porównań ASM z C wzrosła do 3473408; dodano testy przy chronionych stronach
  pamięci i tablice tylko do odczytu. Natywna/przenośna bramka przechodzi
  ASan/UBSan z kontrolą wycieków. 602 przypadki oryginalnego kodu nadal
  daje 275405 zgodnych wywołań i 1382359 zapisów silnika MPT/MPD; cztery
  lokalne moduły też przechodzą przy wyłączonym samplerze. Zakres nadal
  obejmuje pięć rodzin; wspólny rdzeń jest bez zmian. Czasowanie magistrali,
  sampler i PCM MPT pozostają do dodania.

- 2026-12-07: wykonanie obwiedni MPT przeniesiono do NASM x86-64: kroki,
  tłumienie, restart nuty, deskryptory działań, AUDCTL, podtrzymanie/fade,
  brak instrumentu i stop. Jądro samo sprawdza długość nagłówka i używany
  parametr przed zmianą stanu lub wyniku. Dodano 1704448 porównań z C
  i 13328 przypadków na chronionych stronach pamięci; łącznie arytmetyka
  częstotliwości i obwiednie mają 5177856 porównań z C. Natywna/przenośna
  bramka przechodzi ASan/UBSan z kontrolą wycieków. 602 przypadki i cztery
  lokalne moduły nadal pasują do oryginalnego kodu z samplerem wyłączonym.
  Pozostałe cztery rodziny i wspólny rdzeń są bez zmian; pozostają dokładne
  czasy magistrali, sampler i PCM MPT.

- 2026-12-07: parser wiersza patternu MPT przeniesiono do NASM x86-64.
  Jądro wykonuje polecenia z kontrolą granic, limitem 256 bajtów i lokalnym
  zatwierdzaniem kanału, wspólnych liczników oraz flag. Dodano 1049600
  porównań z C i 6168 przypadków na chronionych stronach pamięci; łącznie
  jądra mają 6227456 porównań z C. Bramka natywna i PORTABLE=1 przechodzą
  ASan/UBSan z kontrolą wycieków. 602 przypadki zachowują 275405 zgodnych
  wywołań i 1382359 zapisów MPT/MPD; cztery lokalne moduły również pasują
  do oryginału przy wyłączonym samplerze. Ładowanie ścieżek i harmonogram
  pozostają w C. Wspólny rdzeń oraz pozostałe rodziny są bez zmian;
  czasowanie magistrali, sampler i PCM MPT nadal wymagają pracy.

- 2026-12-07: rozwiązywanie pozycji i skoków pojedynczej ścieżki MPT wykonuje
  teraz NASM x86-64. Jądro rozróżnia długość logiczną i fizyczną, naprawę
  historycznego zapisu, jawny stop, nieobsługiwane numery i cykle bez czasu.
  Błąd nie zmienia kanału ani wyniku; stop przekazuje znacznik do opakowania.
  Dodano 979976 porównań z C i 61680 przypadków chronionych stron pamięci;
  jądra mają łącznie 7207432 porównania z C. Bramka natywna i PORTABLE=1
  przechodzą ASan/UBSan z kontrolą wycieków. 602 przypadki zachowują zgodność
  275405 wywołań i 1382359 zapisów MPT/MPD; cztery lokalne moduły również
  pasują do oryginału przy wyłączonym samplerze. Koordynacja kanałów i zegar
  pozostają w C. Wspólny rdzeń i pozostałe rodziny są bez zmian; pozostają
  czasowanie magistrali, sampler i PCM MPT.

- 2026-12-07: dodano nową funkcjonalność samplera MD1, bez dalszego
  przenoszenia istniejącego kodu do ASM. Komponent czyta próbki D8/D15,
  wybiera slot z surowej nuty, obsługuje ręczne wyzwolenie/wymianę/anulowanie
  jednego głosu i wystawia kolejne zapisy DAC z poprawną kolejnością
  półbajtów oraz końcem bez dopisanego zerowania. Brak banku nadal jest
  błędem. 393216 zapisów sprawdza własny test; nowy oracle oryginalnego
  samplera daje 1024 zgodne wyzwolenia i 442368 zapisów, a barymag.d15
  dodatkowe 64 wyzwolenia i 65536 zapisów. Bramka natywna, PORTABLE=1
  i te porównania przechodzą ASan/UBSan z kontrolą wycieków. Automatyczna
  integracja poleceń, własność kanału, harmonogram D8/D15, MD2 i PCM
  pozostają do dodania; połączony engine nadal odrzuca MD1/MD2. Inne rodziny,
  istniejące jądra ASM i wspólny rdzeń są bez zmian.

- 2026-12-07: dodano kontroler MD1 łączący sekwencer, instrumenty i strumień
  próbek. Instrument 31 wyzwala próbkę i usuwa rzeczywisty wskaźnik
  instrumentu; wybór bez nuty przywraca wskaźnik, zwykła nuta z dostępnym
  instrumentem anuluje próbkę na własnym kanale. Koniec/pusty slot zachowuje
  własność i pomijanie AUDC. Błędy cofają cały krok także z częściowo
  odczytaną próbką; jawny stop i skończony EOF mają odrębne zachowanie.
  Bramka natywna i PORTABLE=1 przechodzą ASan/UBSan z kontrolą wycieków.
  Nowy oracle pełnego PLAY daje 68 zgodnych wywołań syntetycznych oraz
  1000 dla barymag.md1+d15, z 9336 zapisami muzycznymi i 82432 zapisami DAC
  w rzeczywistym zestawie. Sampler jest włączony, ale opróżniany między
  callbackami: zegar, przerwania w środku próbki i PCM nadal wymagają pracy.
  Sonda relokuje bank tylko w RAM gościa. MD2 pozostaje osobnym etapem;
  inne rodziny, istniejące jądra ASM i wspólny rdzeń są bez zmian.

- 2026-12-07, po wypchnięciu `8de63ec`: dodano zegar nieprzerwanej pętli
  samplera MD1. Wystawia cykle zapisów DAC dla D8/D15, fazę pierwszego
  WSYNC i czas powrotu po końcu próbki. Test własny obejmuje 1400832
  znaczniki; oracle porównuje 1024 serie i 442368 zapisów dla wszystkich
  114 faz wejścia w obu trybach. barymag.d15 daje kolejne 65536 zgodnych
  cykli. Bramka natywna i PORTABLE=1 przechodzą ASan/UBSan z kontrolą
  wycieków. Zakres nie obejmuje przerwań muzyki, DMA/refresh ani PCM:
  wznowienie pętli po callbacku i wspólna oś muzyki/dźwięku wymagają pracy.
  Istniejące jądra ASM, inne rodziny i wspólny rdzeń są bez zmian.

- 2026-12-07: dodano natywne PCM pojedynczej próbki MD1 z banku D8/D15.
  Zegar pętli steruje wspólnym POKEY/integratorem na końcach cykli zapisu;
  są PAL/dokładny NTSC, 8..192 kHz, opcjonalny filtr DC i dokładny replay/
  seek/reset. Odsłuch nie dopisuje zerowania ani dopełnienia końca ciszą.
  96 przypadków oracle daje 344572 identyczne ramki i końcowy stan dźwięku;
  barymag.d15 dodaje 4740 ramek rzeczywistej próbki. Bramki natywna
  i PORTABLE=1 przechodzą ASan/UBSan z kontrolą wycieków. To PCM próbki,
  nie całego utworu: przerwania muzyki w samplerze, miks instrumentów i
  publiczny adapter nadal wymagają pracy. Oracle używa tego samego modelu
  POKEY/PCM, więc nie dowodzi niezależnie analogowego brzmienia sprzętu.
  Istniejące jądra ASM, inne rodziny i wspólny rdzeń pozostały bez zmian.

- 2026-12-07: zegar MD1 obsługuje punkty J7 po pełnym bajcie i wznowienie
  po muzyce, z zachowaniem pozycji, obsługą ponownego wyzwolenia/anulowania
  oraz nową fazą WSYNC. 912 przypadków obejmuje 467400 zapisów ogonów.
  Oracle pełnego PLAY w toku próbki daje 68 syntetycznych wywołań oraz
  1000 dla barymag.md1+d15 (663 punkty J7, 5902 zgodne cykle DAC).
  Bramka natywna i PORTABLE=1 przechodzą ASan/UBSan z kontrolą wycieków;
  wcześniejsze ciągłe zegary i 96 kontroli PCM również przechodzą.
  To interwencje tylko na granicy bajtu, z czasem PLAY podanym z zewnątrz,
  bez kosztu rzeczywistego ISR. Dowolne fazy IRQ, natywny czas callbacków
  i PCM całego utworu pozostają do wykonania. Istniejące jądra ASM, inne
  rodziny oraz wspólny rdzeń są bez zmian.

- 2026-12-07: MD1 obsługuje drugi punkt wznowienia: po górnym STA, przed
  dolnym LDA. Zegar zachowuje stary kanał/X i indeks Y dla zapisu w toku,
  również po zmianie lub anulowaniu próbki; przy Y=255 odtwarza pominięcie
  strony albo przedwczesny koniec nowej próbki. Pusty slot wymaga jawnego
  odczytu zerowej strony RAM, bez zgadywania. 5700 testów obejmuje 1989300
  zapisów. Oracle sprawdza 356 syntetycznych wywołań i cztery przebiegi
  barymag po 1000 wywołań, w tym 986 wznowień po górnym STA i 17044 zgodne
  cykle DAC w przebiegach z interwencjami. Natywna/przenośna bramka przechodzi
  ASan/UBSan z kontrolą wycieków; wcześniejsze zegary/PCM próbki też pasują.
  Inne miejsca IRQ, natywny czas PLAY/ISR i PCM całego utworu pozostają do
  wykonania. Istniejące jądra ASM, inne rodziny i wspólny rdzeń są bez zmian.

- 2026-12-07: trzeci punkt wznowienia MD1, po dolnym LDA, zachowuje już
  odczytany bajt w A także po wyzwoleniu innej próbki lub pustego slotu.
  Wspólny test obu punktów półbajtu obejmuje 11400 przypadków i 3978600
  zapisów; oracle wznawia oryginalny player w dokładnym punkcie po LDA.
  Dowolne fazy IRQ, natywny czas PLAY/ISR i PCM utworu nadal wymagają pracy.

- 2026-12-07: czwarty punkt MD1, po dolnym ORA, zachowuje gotowy bajt DAC
  i pozostałe cykle do WSYNC dla D8/D15. Wspólny test trzech miejsc
  półbajtu obejmuje 17100 przypadków i 5967900 zapisów; sonda oryginalnego
  playera wraca dokładnie do K15H2Z. Inne rodziny i wspólny rdzeń bez zmian;
  dowolne fazy IRQ, koszt PLAY/ISR i PCM utworu nadal wymagają pracy.

- 2026-12-07: MD1 dodaje punkty po pierwszym WSYNC D8 / NOP D15 i po drugim
  WSYNC przed DAC. Ten ostatni zachowuje opóźniony zapis poza fazą scanline;
  następny górny półbajt jest osobno wyrównywany przez J7. Wspólny test
  pięciu punktów obejmuje 28500 przypadków / 9946500 zapisów. Zakres nadal
  obejmuje pięć rodzin; wspólny rdzeń i istniejące jądra ASM bez zmian.

- 2026-12-07: MD1 dodaje punkt po dolnym STA przed INY/aktualizacją strony,
  również po ostatnim bajcie. Zmiana próbki przy Y=255 wpływa na nowy
  wskaźnik; wznowienie zatwierdza zegar i strumień bez dodatkowego DAC.
  4560 przypadków / 1400832 dalsze zapisy obejmuje D8/D15 i wszystkie fazy.
  Wspólny rdzeń, istniejące jądra ASM i zakres pięciu rodzin bez zmian.

- 2026-12-07: osobny krok w obu publicznych dekoderach: SAP udostępnia
  istniejący limit seeku przez `sap.seek_limit_seconds`, dzięki czemu
  można go podnieść ponad domyślne 600 s. RMT dodaje wewnętrzny limit
  pozycji docelowej i opcję `rmt.seek_limit_seconds`, zachowując domyślne
  przewijanie bez dodatkowego ograniczenia. Zero pozwala na reset;
  zwykłe odtwarzanie i długość pozostają niezależne. Odrzucenie celu
  następuje przed odtwarzaniem lub użyciem cache i zachowuje stan oraz
  diagnostykę ostatniego udanego seeku. Testy obejmują granicę limitu,
  reset, mono/stereo, dalszy identyczny PCM i błędne wartości opcji.

  Pełne samodzielne bramki SAP i RMT przechodzą z ASan/UBSan i kontrolą
  wycieków. SAP obejmuje B/C/D/S/R, adapter/host i 200 sesji w 10 wątkach.
  RMT obejmuje parser, głosy, player, strumień, adapter/host oraz 120 cykli
  kontrolnych z 122880 dalszymi wierszami rejestrów. Nowy test wewnętrzny
  potwierdza pierwszeństwo znanego EOF i zakaz omijania limitu przez cache.
  To walidacja API i niezmienności własnego PCM, nie nowy dowód zgodności
  rzeczywistych nagrań ani fizycznego POKEY.

- 2026-12-07: poprawiono integrację limitu seeku SAP/RMT z publicznym hostem.
  Sam adapter zachowywał strumień po LIMIT, lecz mapowanie na
  E_UNSUPPORTED_FEATURE powodowało ustawienie trwałego błędu przez hosta.
  Adaptery pamiętają teraz limit celu i odrzucają jego przekroczenie kodem
  E_OUT_OF_RANGE przed replay, bez nadpisywania błędu terminalnego. Limit
  wewnętrzny nadal zwraca LIMIT, a rzeczywiste błędy dekodowania zachowują
  dotychczasowe mapowanie. Domyślne limity i długości nie zmieniły się.
  Nowe testy przez publiczne API hosta wykazały błąd przed poprawką w obu
  dekoderach i przechodzą po niej: sześć kombinacji SAP B/R i RMT4/8,
  mono/stereo, dalszy identyczny PCM, zachowanie tell/actual, EOF i reset,
  seek EXACT i APPROX. Testy adapterów i pełnej integracji hosta przeszły
  ASan/UBSan z kontrolą wycieków. Nie zmieniano syntezy ani wspólnego rdzenia.

- 2026-12-07: naprawiono reset RMT po błędzie przed pierwszą ramką PCM.
  FASTPLAY=1 przy 8 kHz może wykonać pierwszy poprawny tick i dojść do
  nieobsługiwanego instrumentu w drugim ticku, nadal z licznikiem PCM=0.
  Seek(0) wybierał wtedy bieżący, częściowo wykonany player jako gotowy stan
  początkowy. Teraz zero zawsze otwiera świeży player i ponownie stosuje
  skonfigurowane FASTPLAY, strojenie i czasowanie zapisów. Cache nadal
  przyspiesza cele dodatnie, a błędne seeki pozostają transakcyjne.
  Nowy moduł własny odtwarza błąd przed poprawką. Test resetu i późniejszego
  ustawienia FASTPLAY=312 porównuje pełne próbki PCM ze świeżą instancją
  w ośmiu kombinacjach mono/stereo, PAL/NTSC i czasowania zapisów.
  Publiczny host sprawdza też powtarzanie wczesnego błędu i resetu w RMT4/8.
  SAP otrzymał równoległy test hosta: program zmienia własne wejście na RTS,
  po czym wykonuje JAM. Trzy resety muszą odtwarzać pierwotny kod i ten sam
  błąd bez PCM. Test obejmuje mono/stereo i oba tryby schedulera. Produkcyjny
  SAP już odbudowywał maszynę prawidłowo; nie wymagał zmiany syntezy/playera.

  Walidacja: cały test strumienia RMT oraz testy publicznego adaptera/hosta
  SAP i hosta RMT przechodzą z ASan/UBSan i wykrywaniem wycieków. Przypadek
  RMT przed poprawką kończył się błędem porównania PCM po resecie; po niej
  wszystkie osiem wariantów zgadza się ze świeżą instancją. Testy hosta
  potwierdzają niezmieniony bufor/pozycję przy błędzie bez wydanych ramek,
  nieudany seek bez zmiany actual i skuteczny reset powtarzany trzykrotnie.

- 2026-12-07: SAP z loop=on obsługuje seek po całej osi powtórzeń. Adapter
  wcześniej raportował nieznaną długość i odtwarzał kolejne restartowane
  cykle, ale odrzucał cel poza pierwszym utworem. Cel jest teraz mapowany
  modulo jego skończona, niezerowa długość; actual/tell pozostają absolutne.
  Limit seeku sprawdza się wobec celu absolutnego, więc mapowanie nie omija
  budżetu. Bez powtarzania zachowano skończony EOF i jego kontrolę zakresu.
  Test publicznego hosta odtwarzał błąd przed poprawką; własne bardzo krótkie
  programy/rejestry sprawdzają 1 i 8 ramek na cykl, granice pętli, powroty,
  częściowe odczyty, EXACT/APPROX, limit i reset, mono/stereo.
  RMT otrzymał równoległą kontrolę: końcowy odczyt jednej ramki bez naruszania
  dalszej części bufora oraz seek wokół granic pętli i dalej. PCM porównuje
  się z ciągłym odtwarzaniem, zachowując ewoluujący POKEY przez pętle.
  Wspólny rdzeń syntezy i inne rodziny pozostają bez zmian.

  Walidacja publicznego adaptera/hosta SAP i hosta RMT przechodzi ASan/UBSan
  z wykrywaniem wycieków. Nowy test obejmuje wszystkie B/C/D/S/R w mono
  i stereo (10 kombinacji): R ma cykl jednej ramki PCM, pozostałe osiem.
  Cele obejmują początek, dokładną granicę, wnętrze późniejszego cyklu
  i granicę limitu; odrzucony cel ponad limitem zachowuje dalszy PCM.
  Dwa przypadki RMT4/8 potwierdzają ciągłą ewolucję na kilku pętlach,
  identyczną końcową ramkę względem ciągłego PCM i nietknięty bufor za nią.
  Nie jest to nowy pomiar zgodności analogowego sprzętu.

- 2026-12-07: SAP rozróżnia wewnętrzny NO_MEMORY dla wymaganych alokacji
  od RUNTIME programu. Poprzedni adapter zbierał wspólną flagę błędu
  alokatora, więc odrzucona opcjonalna migawka i późniejszy JAM w tym samym
  odczycie były błędnie raportowane jako brak pamięci. Nowy test programu
  z JAM na wywołaniu 500 odtwarzał błąd (126 poprawnych ramek, kod NO_MEMORY).
  Migawka na granicy 10 s może teraz zawieść bez zmiany klasyfikacji JAM;
  wymagane alokacje stanu, źródła, bufora PCM i kopii seeku nadal zwracają
  NO_MEMORY. Limit rozmiaru bufora pozostaje odrębnym błędem wykonania.
  Testy seeku SAP wymuszają awarię alokacji nowego stanu i obu alokacji
  klonowania wraz z nieodczytanym PCM; porównują dalsze próbki ze zdrową
  instancją. Dodatkowo wymuszany jest brak bufora PCM, powtarzanie błędu
  i odzyskanie przez reset. Publiczny host zachowuje dotychczasową semantykę
  trwałych błędów pamięci; transakcyjność samego strumienia nie omija jej.
  RMT otrzymał testy błędów wszystkich wymaganych alokacji przy otwarciu
  mono/stereo oraz porównanie PCM i seeku po utracie opcjonalnej migawki.
  Nie zmieniano wspólnego POKEY/PCM ani istniejących jąder ASM.

  Walidacja: pełne samodzielne bramki SAP B/C/D/S/R i LZSS POKEY przechodzą
  z ASan/UBSan i kontrolą wycieków. Przechodzą też test adaptera RMT z
  awariami wymaganych alokacji i cały test strumienia RMT z porównaniem
  PCM po utracie migawki. Reproduktor SAP przed poprawką zwracał błędnie
  E_NO_MEMORY, po niej zachowuje E_CORRUPT_DATA dla JAM i poprawny prefiks.
  Wymuszone rzeczywiste OOM nadal zwracają E_NO_MEMORY bez wycieków.

- 2026-12-07, po wypchnięciu 8aa398d: dodano odczyt informacji o faktycznie
  wybranym utworze. SAP udostępnia sap.time.status, sap.time.duration_ms
  i sap.time.loop. Status rozróżnia valid/invalid/absent; poprawny czas zero
  pozostaje dostępny, a błędny lub brakujący nie zwraca wymyślonej wartości.
  To deklaracja wybranego TIME, niezależna od loop=on; SAP R nadal wyznacza
  koniec z payloadu. Testy obejmują 18 kontekstów mono/stereo, wiele TIME,
  DEFSONG, jawny wybór, ochronę bufora i stabilność po odczycie/resecie oraz
  nadpisaniu źródła przez wywołującego.
  RMT udostępnia rmt.subsong.selected i rmt.subsong.start_line. Przy samym
  ręcznym wierszu numer jest nieznany i daje OUT_OF_RANGE; dostępny pozostaje
  faktyczny start. Testy obejmują 10 wariantów v1, a dodatkowo domyślne v2,
  powiązany numer/wiersz v2 i pominięty cichy wstęp. Walidowany jest również
  odczyt przez publiczny host. Synteza i sterowanie odtwarzaniem są bez zmian.

  Test adaptera RMT oraz testy adaptera/hosta SAP i hosta RMT przechodzą
  z ASan/UBSan i wykrywaniem wycieków. Zbyt małe bufory nie są nadpisywane,
  a niedostępne wartości nie zmieniają needed ani bufora. Jest to rozszerzenie
  informacji API, bez nowej deklaracji kompletności dekoderów czy zgodności
  sprzętowej PCM.

- 2026-12-07: rozpoczęto sampler MD2 od toru melodycznego K6. Odczyt
  zmiennej wysokości zachowuje ułamek i wybór półbajtu, surowy wynik końca
  strony oraz dalsze czytanie zamrożonego adresu. Brakujące dane RAM są
  jawne, a pusty slot nie jest zastępowany ciszą. 589824 przypadki fazowe
  i nowy oracle oryginalnego K6 sprawdzają adres/wyjście/przyrost. To nadal
  prywatny komponent z jawnym przyrostem i mapą DAC: perkusja, kontroler,
  zegar oraz PCM MD2 pozostają do wykonania. Zakres pięciu rodzin bez zmian.

  MD2: natywna i PORTABLE=1 bramka przechodzą ASan/UBSan z kontrolą wycieków.
  Dwa własne banki dają 7037976 zgodnych wywołań oryginalnego K6, a bank
  pary spirit1.md2+d8 kolejne 7503570. Są to ręczne wyzwolenia z limitem
  8192 wywołań na przypadek, bez sekwencji i czasowania całego utworu.

- 2026-12-07, po wypchnięciu 0f9640d: wspólny etap pięciu rodzin.
  Publiczne adaptery RMT/SAP/VGM zerują liczbę wydanych ramek również przy
  błędnym stanie/buforze/pojemności; LZSS dziedziczy poprawkę z SAP. Wspólny
  test kontraktu sprawdza te przypadki i odczyt zerowej pojemności przed
  porównaniem prawidłowego PCM. LZSS i VGM otrzymały własne konfigurowalne
  limity seeku, z domyślnymi 600 s, reset-only przy zerze, kontrolą liczb
  i zachowaniem dalszego PCM po odrzuceniu celu. Natywny VGM zachowuje
  ustawienie przez reset i nie zmienia długości/normalnego odtwarzania.
  MPT/MD2 otrzymał osobny rdzeń par perkusji: wyłącza dolny zapis końcowego
  bajtu, zachowuje licznik i niski adres po pustym slocie oraz kontynuuje
  kursor bez zapisu, zgodnie z oryginałem. Melodia i perkusja nadal czekają
  na wspólny kontroler i zegar. Makefile rozdziela bramki rodzin i pozwala
  uruchomić wszystkie przez make -j5; oddzielne katalogi budowania eliminują
  współdzielenie wynikowych plików. Nie zmieniano wspólnego POKEY/PCM.

  Cała bramka make -j5 test-atari8-pokey-formats przeszła: RMT, SAP,
  LZSS POKEY, VGM POKEY i MPT z ASan/UBSan oraz kontrolą wycieków.
  MPT otrzymał też udaną bramkę PORTABLE=1. Oracle perkusji MD2 zgadza się
  dla 27612 syntetycznych zapisów i 38900 na banku spirit1.d8. Testuje
  ręczne wyzwolenia/pary bez zegara i odtwarzania sekwencji całego utworu.

- 2026-12-07: pięć rodzin zachowuje wspólną bramkę. Kontrakt adapterów
  RMT/SAP/LZSS/VGM sprawdza teraz także błędne flagi seeku, NULL state/actual
  i zachowanie wyjściowego actual. Publiczne hosty LZSS i VGM sprawdzają
  odrzucony cel przy reset-only, niezmienione tell/actual, dalszy odczyt
  i powrót do identycznego PCM po resecie. Uzupełnia to wcześniejsze testy
  bezpośrednich adapterów oraz analogiczne kontrole hosta RMT/SAP.
  MPT/MD2 otrzymał wspólny krok pary melodii i perkusji: do czterech
  uporządkowanych zapisów, dwa niezależne kroki K6 i atomowe zatwierdzenie.
  Test wymusza brak RAM dopiero przy drugim K6 i sprawdza wycofanie obu
  głosów oraz całego wyjścia. Oracle porównuje oryginalne NB/ND/K2..K5
  z aktywnymi obiema ścieżkami, bez neutralizowania melodii. Kontroler
  utworu, rzeczywiste czasy/przerwania i PCM MD2 pozostają do wykonania.
  Wspólny POKEY/PCM oraz istniejące jądra ASM są bez zmian.

  Równoległa bramka wszystkich pięciu rodzin przeszła ASan/UBSan z kontrolą
  wycieków; MPT przeszło również PORTABLE=1. Nowy oracle par MD2 potwierdza
  214928 uporządkowanych zapisów dla dwóch własnych banków i 311792 dla
  spirit1.md2+d8. Przebiegi obejmują ręczne wyzwolenia, a nie odtwarzanie
  sekwencji ani czasowanie całego utworu.

- 2026-12-07: kontroler nut/głośności MD2 łączy sekwencer z obiema próbkami,
  z transakcyjnym wycofaniem przy braku tablic. Oracle oryginalnego PLAY
  potwierdza dwa syntetyczne przebiegi oraz pierwsze 1000 wywołań spirit1.md2
  (82 nuty melodii, 49 perkusji, 83 aktualizacje DAC). To sterowanie bez
  czasowania samplera i instrumentów kanałów 0/1; pełny INIT, zegar i PCM
  pozostają do dodania. Ponowna równoległa bramka RMT/SAP/LZSS/VGM/MPT
  przechodzi ASan/UBSan z kontrolą wycieków; MPT również PORTABLE=1.

- 2026-12-07, po wypchnięciu `69779cc`: kolejny etap wspólnej bramki.
  MD2 łączy już nuty i oba samplery z instrumentami POKEY 0/1. Zachowuje
  sprzężenia filtrów, parowany bas i kolejność zapisów, w tym D207=18 przy
  każdej nucie perkusji. Błąd danych instrumentów cofa cały krok. Oracle
  PLAY porównuje teraz także zwykłe zapisy POKEY: 8049 zgodnych zapisów
  w pierwszych 1000 wywołaniach spirit1.md2 oraz sześć własnych przebiegów
  filtrów/basu/RANDOM i samych próbek. To nadal sterowanie bez zegara
  samplera i PCM całego MD2. Usunięto zdublowaną regułę test-atari8-rmt;
  wspólna bramka nadal obejmuje wszystkie pięć rodzin, w tym SAP i RMT.

  Walidacja: cała równoległa bramka pięciu rodzin przeszła ASan/UBSan
  z wykrywaniem wycieków. MPT przeszło również PORTABLE=1 i rzeczywiste
  porównanie PLAY; make -n potwierdza pojedynczą regułę RMT bez ostrzeżeń.

- 2026-12-07: MD2 otrzymał jawne wejście INIC8 i bezczynne pary przed
  pierwszą nutą, z zachowaniem fazy, końca, DAC i kursora perkusji przy
  ponownym wejściu. Oracle potwierdza po 144 warianty i 432 pary na dwóch
  własnych bankach oraz spirit1.d8. To inicjalizacja samplera bez zegara,
  nie pełny start modułu ani PCM. W tym kroku SAP/RMT i wspólny POKEY
  nie były zmieniane; ich ostatnia pełna bramka pozostaje opisana powyżej.

- 2026-12-07: funkcjonalny etap SAP w ramach pięciu rodzin. Publiczny dekoder
  udostępnia istniejący dobór trybu przez sap.scheduler=auto, z synchronicznym
  przebiegiem całego TIME i limitem sap.preflight_limit_ms (domyślnie 600000).
  Tryb alternatywny jest próbowany tylko po budżecie playera B/D PLAYER;
  INIT, JAM i I/O pozostają błędami. Wybrany tryb jest stały przez seek,
  reset i powtarzanie. SAP R pomija selekcję. Tag sap.scheduler.selected
  pokazuje faktyczny tryb, również dla otwarcia ręcznego. Dodano odmiany API
  z alokatorem, aby tymczasowy emulator preflightu też korzystał z hosta.
  Nie zmieniano CPU, POKEY, PCM ani natywnego sterowania RMT. Testy obejmują
  PCM wobec ręcznego trybu, późne zawieszenie playera, zerowy/brakujący/błędny
  TIME, limit, wszystkie wymagane alokacje i publiczny host. Pełny korpus
  historyczny i fizyczna wierność dźwięku pozostają odrębnymi dowodami.

  Walidacja publicznego auto: bramka SAP B/C/D/S/R przeszła ASan/UBSan
  z wykrywaniem wycieków; końcowy test hosta obejmuje też nadpisanie źródła
  przed powtarzaniem. Rzeczywiste Microx.sap (utwór 3) wybrało frame-restart,
  a Fruity_Pete_Ingame_4.sap (utwór 0) standard. Otwarcia wykonały preflight
  całego zadeklarowanego TIME, a następnie odczyt i reset z identycznym
  początkiem PCM. Nie porównywano całego PCM tych nagrań ze sprzętem.

  Wspólna bramka make -j5 test-atari8-pokey-formats także przeszła:
  RMT, SAP, LZSS POKEY, VGM POKEY i MPT z ASan/UBSan i wykrywaniem wycieków.
  Końcowy test hosta po rozszerzeniu kontroli własności źródła i narzędzia
  real-file wykonano dodatkowo osobno; przechodzi bez błędów sanitizerów.

- 2026-12-07: usunięto rozbieżność między odtwarzaniem RMT a wyliczaniem
  subsongów dla sekwencji dłuższych niż 256 wierszy. Reproduktor RMT4/RMT8
  przed zmianą zwracał BAD_FORMAT już przy wyliczaniu dwóch utworów.
  Skaner ogranicza teraz tylko kandydatów INIT do indeksów 0..255; zachowuje
  pełną granicę danych podczas śledzenia osiągalnej sekwencji i skoków.
  Lista może zawierać wszystkie 256 niezależnych wejść, także gdy każde
  skacze do własnej pętli poza oknem indeksów startowych. Nie dodano
  wymyślonych indeksów 256+, nie zmieniono odtwarzania ani ścisłego API
  inspekcji sequence_line. Heurystyczne granice współdzielonych danych
  pozostają ograniczeniem.

  Testy parsera obejmują dwa wejścia (0,255), 256 niezależnych wejść,
  warianty mono/stereo oraz końcowy czterobajtowy skok stereo. Adapter i
  publiczny host sprawdzają wybór subsongu, count/start_line, PCM, seek/reset;
  adapter porównuje wynik z jawnym start_line=255. Opcjonalny oracle używa
  oryginalnego playera w SAP, ponieważ skaner metadanych ASAP odrzuca te
  układy. Zastępuje tylko segment własnym modułem i ustawia A w sprawdzonym
  jednoutworowym wrapperze INIT. Kod playera nie jest zmieniany ani kopiowany
  do repozytorium. To dowód przebiegu playera, nie zgodności jego skanera
  metadanych ani fizycznego PCM.

  Oracle oryginalnego playera przeszedł: 10 przebiegów po 1100 wierszy,
  łącznie 11000 zgodnych wierszy wszystkich rejestrów. Obejmuje wejścia
  0/255, układy dwóch i 256 subsongów oraz krótki końcowy skok stereo.
  Test parsera z reproduktorem, test adaptera i test publicznego hosta
  również przeszły pod ASan/UBSan. Nie jest to nowy pomiar PCM sprzętu.

  Pełna równoległa bramka pięciu rodzin przeszła ASan/UBSan z wykrywaniem
  wycieków: RMT, SAP, LZSS POKEY, VGM POKEY i MPT. Nowy oracle wykonano
  dodatkowo osobno na aktualnym dumperze z sanitizerami. Sprawdzono składnię
  skryptu bramki, kompilację Python i git diff --check.

- 2026-12-07, po wypchnięciu `064868c`: VGM POKEY otrzymało obsługę dwóch
  układów ze wspólnym zegarem. Flaga nagłówka wybiera dual POKEY, a bit 7
  adresu BB drugi układ. Sauti stosuje routing pierwszy/lewy, drugi/prawy;
  specyfikacja określa wybór układu, ale nie narzuca tej panoramy. Publiczny
  kodek wystawia stereo i poprawną liczbę ramek, sprawdza pojemność bufora
  dla dwóch próbek na ramkę i zachowuje własność źródła. Pętle, seek/reset
  zachowują oba tory. Nie zmieniano wspólnego POKEY/PCM, RMT/SAP ani ASM.
  Test natywny porównuje każdy kanał ze swoim niezależnym przebiegiem mono
  na czterech zegarach i czterech częstotliwościach PCM; obejmuje też pętle,
  reset, granice rejestrów i wszystkie trzy obsługiwane wersje VGM. Adapter
  i publiczny host sprawdzają stereo, odczyt wyłącznie drugiego układu,
  przeplot, seek/reset/EOF, własność wejścia i wymagane awarie alokacji.
  To spójność modelu Sauti, nie porównanie z fizycznym stereo ani VGMPlay.

  Walidacja: cała równoległa bramka pięciu rodzin przeszła ASan/UBSan
  z wykrywaniem wycieków, w tym nowe testy VGM stereo oraz istniejące
  regresje mono, RMT, SAP, LZSS POKEY i MPT. git diff --check bez błędów.

## Rozszerzenie celu: 2026-12-08

Użytkownik rozszerzył cel o cztery pozostałe rodziny rozwijane dotąd wraz
z RMT. Prace implementacyjne i weryfikacja obejmują równolegle wszystkie
pięć rodzin; wcześniejsze wyniki jednej z nich nie dowodzą ukończenia
pozostałych. Największy brak funkcjonalny według aktualnego planu MPT to
odtwarzanie PCM całych utworów i publiczny adapter. SAP, LZSS i VGM również
wymagają zamknięcia wymienionych wyżej ograniczeń oraz osobnych porównań z
referencją. Wspólna bramka regresyjna: `make -j5 test-atari8-pokey-formats`.

Na aktualnym `d6924a0` osobny test RMT przeszedł pod ASan/UBSan, a cztery
pozostałe bramki SAP/LZSS/VGM/MPT przeszły równolegle pod ASan/UBSan.
Pierwsze uruchomienie czterech bramek z LeakSanitizerem zakończyło się
błędem środowiska `LeakSanitizer does not work under ptrace`; ponowienie
ustawiło `ASAN_OPTIONS=detect_leaks=0`, więc nie jest testem wycieków.
Opcjonalne porównania RMT ze źródłem c012294 przeszły dla 18 576 przypadków
jednoczesnej zmiany dzielnika i szybkiego zegara oraz 9288 z filtrem.

LZSS rozszerzono o jawne profile `lzss8` i `lzss12`, bez rozpoznawania z
samego strumienia. Testy publicznego adaptera porównują PCM, seek, reset i
pętle z SAP R dla wszystkich trzech profili, PAL/NTSC i dwóch FASTPLAY.
Osobny kompresor referencyjny potwierdza 60 syntetycznych strumieni i każdy
zdekodowany rejestr; nie jest to dowód zgodności z fizycznym POKEY.

- 2026-12-08: VGM POKEY obsługuje nieskończone powtarzanie natywnej
  pętli przez `loop=on` albo `vgm.loops=infinite`. Intro wykonuje się raz,
  stan POKEY i PCM przechodzi przez granice pętli, długość jest nieznana,
  a seek/reset zachowują tryb. Brak lub zerowy czas pętli nadal powoduje
  błąd; jawne `vgm.loops` ma pierwszeństwo przed wspólną opcją. Testy
  porównują PCM ze skończonym rozwinięciem oraz sprawdzają publiczny host.
  Walidacja: cała równoległa bramka pięciu rodzin przeszła ASan/UBSan
  z `detect_leaks=0` (LeakSanitizer jest niedostępny w tym środowisku).
  Osobna bramka MPT z lokalnym oryginalnym playerem przeszła dla istniejących
  komponentów MPT, MD1 i MD2; nie potwierdza jeszcze PCM całego utworu.

LZSS: wariant `-x` wymaga jawnego `lzss.version=legacy` i działa z profilami
8/12/16. Jego inicjalne wartości pochodzą tylko ze stałych rejestrów; pozostałe
strumienie zaczynają się tokenem, bez niejawnej próbki. Oracle kompresora
porównuje wszystkie rejestry i koniec strumienia; adapter porównuje PCM, seek,
reset i pętlę z SAP R dla obu wersji, wszystkich trzech profili, PAL/NTSC i
dwóch częstotliwości ramek. Nie jest to dowód analogowej zgodności ze sprzętem.

RMT: narzędzia porównania dopuszczają teraz 120000 migawek rejestrów zamiast
15000, a opcja `--min-duration` wybiera moduły według pierwszego TIME z ASAP.
Na lokalnym korpusie 1533 modułów wybrano 36 z pierwszym utworem dłuższym
niż 300 sekund. Wszystkie przeszły po 44874 migawek wobec ASAP: 1615464
zgodnych wierszy. Przy najdłuższym TIME 543,593 s porównanie obejmuje cały
deklarowany czas pierwszego utworu i dalszy przebieg. Jest to porównanie
migawek standardowego playera, nie każdego zapisu rejestru, wszystkich
subsongów, oryginalnych zmodyfikowanych playerów ani PCM sprzętowego.

Tagi `rmt.subsong.known_count` i `rmt.subsong.discovery` pozwalają przedstawić
wybieralny prefiks, gdy pełna enumeracja kończy się błędem. Dla lokalnego
`01971.rmt` prefiks obejmuje sześć indeksów (linie 0, 53, 61, 64, 67, 71);
indeks 5 ma odtwarzalny początek, po którym sekwencja opuszcza dane modułu.
Nie jest to kompletna lista siedmiu utworów ASAP ani dowód ich wybrzmiewania.
Jawna mapa użytkownika nadal jest sposobem wskazania późniejszych wejść.

Opcjonalny `probe_atari8_rmt_all_subsongs.py --full-duration` dobiera długość
każdego porównania z osobnego TIME ASAP, przeliczając go na częstotliwość
obrazów PAL/NTSC. Na 123 modułach o zgodnej liczbie utworów wszystkie 522
subsongi przeszły przez pełny zadeklarowany czas: 1319793 zgodne migawki.
Trzy moduły mają nierozstrzygnięte wyliczenie wpisów, a dwa różnią się liczbą
wpisów wobec ASAP; nie wchodzą do tego wyniku. Nie porównano kodu ich
oryginalnych playerów ani PCM sprzętowego. Jeden z przetestowanych subsongów
kończy się po 4000 migawkach; próba dalszej gry poza TIME zwraca błąd danych.
Jawne `rmt.duration_ms` pozwala aplikacji podać znany czas surowego modułu i
uzyskać EOF, bez deklarowania, że nieznaną granicę da się wywnioskować z pliku.

Dla lokalnego modułu ASMA `01416.rmt`, wiersza 7 i czasu ASAP 80223 ms
adapter odtworzył cały określony czas i zgłosił EOF: 641784 ramek przy
8000 Hz, 3537834 przy 44100 Hz oraz 3850704 przy 48000 Hz. To kontrola
granicy i ilości PCM Sauti, nie porównanie jego próbek z ASAP. Opcjonalny
test można powtórzyć przez `RMT_DURATION_FILE=/ścieżka/01416.rmt
RMT_DURATION_LINE=7 RMT_DURATION_MS=80223 RMT_DURATION_RATE=8000
make test-atari8-rmt`; plik utworu nie jest częścią repozytorium.

LZSS: podanie `lzss.frames` umożliwia końcowe kopie kompresji `-e`
bez zgadywania czasu. Liczba musi być dodatnia i nie przekraczać limitu;
walidacja sprawdza zużycie bajtów i zakończenie kopii. Macierz 300 strumieni
z kompresora obejmuje wersję obecną i `-x`, profile 8/12/16 oraz zakończenia
normalne i `-e`. Adapter porównuje także PCM i seek z SAP R oraz odrzuca
błędne liczby ramek dla sześciu własnych przypadków. Brak sumy kontrolnej
nadal oznacza, że nie każde obcięcie lub błędna długość jest wykrywalna.

VGM POKEY udostępnia pola GD3 v1.00, z bezstratną konwersją UTF-16LE do
UTF-8 i możliwością odczytu wersji angielskiej lub oryginalnej. Błędne
metadane są zgłaszane przy próbie odczytu tagu, bez przerywania odtwarzania.
Testy obejmują parę surogatów, wybór języka, granice bufora i uszkodzone
nagłówki oraz publiczny interfejs. Format tagu: [opis GD3 v1.00](https://www.smspower.org/forums/1573-PublicizingVGM).

### SAP: czasy wszystkich podutworów bez ponownego otwierania (2026-12-10)

Publiczne tagi sap.subsong.N.time.status/duration_ms/loop czytają TIME
z zachowanych metadanych backendu. Nie wybierają innego utworu i nie
wykonują INIT, preflightu ani seeku. Wewnętrzny interfejs song_time zwraca
kopię pojedynczego rekordu; błędny indeks pozostawia wynik nietknięty.
Nie dodano buforów, alokacji, nowych zasad długości ani pętli odtwarzania.
RMT i pozostałe rodziny zachowują dotychczasowe działanie.

Test adaptera sprawdza wszystkie cztery wpisy TIME (zero, błędny, LOOP,
brak) niezależnie od wybranego/defaultowego utworu, w mono i stereo.
SAP R sprawdza własny indeks 0. Źródło zostaje nadpisane przed zapytaniami;
sprawdzane są brak alokacji, zapytanie o rozmiar, bufor za krótki i dokładny,
niezmienione wyjścia przy odmowie oraz odczyt/reset pomiędzy zapytaniami.
Publiczny host sprawdza nowe nazwy przy ręcznym i automatycznym schedulerze.
Nie dowodzi to poprawności czasu deklarowanego przez autora pliku.

Walidacja: `make test-atari8-sap` — PASS pod ASan/UBSan z kontrolą
wycieków. Przechodzą SAP B/C/D/S/R, adapter/publiczny host, auto scheduler,
200 współbieżnych sesji i regresje porównań zapisów/PCM zawarte w bramce.
`git diff --check` bez błędów. Wspólny CPU/POKEY/PCM nie był zmieniany.

### MD2: pierwszy element modelu czasu samplera (2026-12-10)

Dodano czas wykonania K6 z adresami kodu i mapy DAC podanymi przez aplikację,
bez zgadywania relokacji. Oracle oryginalnego playera potwierdził 7037976
wywołań i 6144 osobne przypadki relokacji oraz przekroczeń stron. K6 nadal
nie określa czasu zapisu D205: VCOUNT, reszta pętli, interwencje PLAY i PCM
całego MD2 pozostają do połączenia. Zakres, warunki modelu i odtwarzalne
polecenie krótkiej macierzy opisuje MPT_COMPLETENESS_PLAN.md.

Walidacja etapu 2026-12-10: `make -j5 test-atari8-pokey-formats` — PASS
pod ASan/UBSan z wykrywaniem wycieków dla RMT, SAP, LZSS POKEY, VGM POKEY
i MPT. Osobna bramka z `MPT_MD2_REFERENCE_DIR` potwierdziła cykle K6,
a krótszy oracle sprawdził wszystkie fazy relokacji. Macierz natywna K6
i `git diff --check` także przechodzą. Nie jest to dowód PCM całego MD2.

### MD2: czasowane zapisy nieprzerwanej pary (2026-12-10)

Nowy krok samplera łączy K6 z K2..K5 i oczekiwaniem na VCOUNT PAL/NTSC.
Zwraca bezwzględne czasy uporządkowanych zapisów i wejścia następnej pary
lub końca RTS, zachowując wyłączenie dolnego zapisu na końcu perkusji.
Oracle oryginalnego kodu potwierdził 133120 kolejnych par / 429856 zapisów
oraz 16384 dodatkowe relokowane pary na granicach stron i fazach VCOUNT.
Nadal brakuje przerwań/PLAY wewnątrz pary, pełnego INIT i PCM całego utworu.
Szczegóły kontraktu i odtwarzalne polecenia: MPT_COMPLETENESS_PLAN.md.

Walidacja czasowanej pary: natywna i `PORTABLE=1` bramka
`make test-atari8-mpt` — PASS pod ASan/UBSan z wykrywaniem wycieków.
Osobny oracle oryginalnego kodu także przeszedł pod sanitizerami.
`sh -n tests/run_atari8_mpt_tests.sh` i `git diff --check` bez błędów.
Wspólny CPU/POKEY/PCM i pozostałe cztery rodziny nie były zmieniane;
ich ostatnia pełna wspólna bramka jest opisana przy poprzednim etapie.

### MD2: wznowienie po pierwszym zapisie melodii (2026-12-10)

Czasowaną parę można teraz rozdzielić po pierwszym STA D205 i wznowić
po PLAY. Pierwsza połowa nie zwiększa jeszcze kursora perkusji; druga
korzysta z aktualnego instrumentu, nuty i DAC. Nowy oracle oryginalnego
playera potwierdził 96 interwencji / 336 czasowanych zapisów dla PAL/NTSC,
a macierz natywna 384 warianty i transakcyjne ponawianie. Stary pełny krok
pozostaje atomowy dzięki użyciu obu połówek na stanie roboczym. Szczegóły
kontraktu i ograniczeń w MPT_COMPLETENESS_PLAN.md; inne fazy interwencji,
pełny harmonogram IRQ i PCM całego MD2 nadal są otwarte.

Walidacja wznowienia: natywna i PORTABLE=1 bramka MPT przeszły ASan/UBSan
z wykrywaniem wycieków. Końcowy test połówek dodatkowo sprawdza błędny adres
K2/K6, zmianę zegara i odczyt RAM brakujący dopiero w drugiej połowie;
poprzedni pełny krok nadal cofa wtedy całą parę. Ponowiono oracle pełnych
par: 133120 par i 16384 przypadki relokacji pozostają zgodne po przełączeniu
pełnego kroku na begin/resume.

Oracle PLAY powtórzono na relokowanej wersji pod $05C2: ponownie 96
interwencji / 336 zapisów. Łącznie dwa położenia kodu potwierdziły 192
interwencje i 672 czasowane zapisy. To nadal określona granica z zachowaniem
rejestrów przez wywołującego, nie pełne IRQ ani PCM utworu. Składnia skryptu
i git diff --check bez błędów; wspólny CPU/POKEY/PCM i pozostałe rodziny
nie były zmieniane.

### LZSS POKEY: rejestry rozpakowywane na żądanie (2026-12-10)

Usunięto materializację całego SAP R i przekazywanie jego kopii do adaptera
SAP. LZSS zachowuje jedynie skompresowane wejście i kopialny stan dekodera
oraz renderer SAP R. Jeden wstępny przebieg nadal sprawdza poprawność
całości i dokładną długość, aby zachować dotychczasowe wczesne odmowy.
Podczas odczytu ramki rejestrów są pobierane dopiero na granicach odstępów
FASTPLAY. Zmiana obejmuje trzy profile i wersję legacy oraz jawne długości
-e; nie dodano zgadywania wersji/profilu ani obsługi wejścia sieciowego.

Renderer SAP R otrzymał wewnętrzny tryb zewnętrznych ramek: NEEDS_FRAME
zatrzymuje się na granicy bez zmiany bufora wyjściowego, a queue_frame
atomowo stosuje 9/18 bajtów i uruchamia kolejny odstęp. Zwykła ścieżka
SAP R ma ten sam krok POKEY i integrator. Macierz 24 kombinacji mono/stereo,
PAL/NTSC, szybkości i odstępów daje identyczne PCM oraz sprawdza błędy
kolejkowania. Zewnętrzny dostawca realizuje własny replay; zwykły seek
renderera bez źródła jest jawnie nieobsługiwany.

Adapter LZSS nadal ma dokładny seek, reset, pętle i limit celu 600 sekund
z możliwością konfiguracji. Replay używa prywatnej kopii stanu i publikuje
ją dopiero po powodzeniu. Nie korzysta z punktów kontrolnych dawnego mostu
SAP: odległe skoki wstecz ponownie renderują od początku. Wszystkie
wymagane alokacje to stan i własne skompresowane dane, bez realloc i bez
alokacji podczas odczytu, resetu, seeku lub powtarzania.

Test 100000 ramek ze stałymi rejestrami ma 842 skompresowane bajty,
dwie wymagane alokacje i największe żądanie 3936 bajtów na tej maszynie;
wcześniej sam obraz rejestrów miałby 900000 bajtów plus kopię. Test nadpisuje
źródło po otwarciu i sprawdza PCM po resecie, seek oraz brak nowych alokacji.
Istniejąca macierz 24 odtworzeń porównuje adapter z SAP R (trzy profile,
legacy/current, PAL/NTSC i FASTPLAY), a dalsze testy obejmują końce -e,
publiczny host, pętle, odrzucenia opcji i każdą wymaganą awarię alokacji.
To spójność cyfrowego modelu Sauti, nie nowy pomiar dźwięku fizycznego Atari.

Walidacja rozpakowywania na żądanie: `make -j5 test-atari8-pokey-formats`
— PASS pod ASan/UBSan z wykrywaniem wycieków dla RMT, SAP B/C/D/S/R,
LZSS POKEY, VGM POKEY i MPT. Wcześniejsza osobna bramka LZSS/SAP również
przeszła, łącznie z macierzą zewnętrznych ramek SAP R i pomiarem alokacji
100000 ramek. git diff --check bez błędów. Cyfrowy POKEY i integrator PCM
nie były modyfikowane; kontrola obejmuje zmianę sposobu dostarczania ramek.

### MPT/MD2: wspólny renderer czasowanych zapisów (2026-12-10)

Nowy prywatny atari8_mpt_pcm przyjmuje krótkie listy zdarzeń i renderuje je
przez istniejący POKEY/integrator, zachowując fazę i DC pomiędzy połowami
samplera oraz PLAY. Natywna bramka MD2 potwierdza 311024 próbki w 32
konfiguracjach. Oracle oryginalnego kodu potwierdza PCM pełnych par przy
8 i 44,1 kHz oraz interwencje PLAY przy 8 i 192 kHz. W tych interwencjach
czasy zapisów PLAY są jeszcze dostarczane z obserwacji CPU, nie obliczane
przez natywny silnik. Szczegóły i polecenia w MPT_COMPLETENESS_PLAN.md.

Bramki MPT natywna i PORTABLE=1 oraz dodatkowe oracles przeszły ASan/UBSan
z wykrywaniem wycieków. Wspólne algorytmy CPU/POKEY/PCM i pozostałe rodziny
nie były zmieniane. To pierwszy weryfikowany tor PCM z natywnych zdarzeń
MD2, nadal bez pełnego dekodera utworu, zegara IRQ i publicznego adaptera.

### VGM POKEY: opakowanie VGZ (2026-12-10)

Publiczny adapter rozpakowuje gzip własnym ograniczonym dekoderem według
[RFC 1951](https://www.rfc-editor.org/rfc/rfc1951) i
[RFC 1952](https://www.rfc-editor.org/rfc/rfc1952), bez zależności od zlib.
Obsługuje trzy typy bloków, puste/jednoelementowe dopuszczalne alfabety,
opcjonalne pola nagłówka i połączone człony. FHCRC, CRC32 i ISIZE każdego
członu są weryfikowane; historia dopasowań nie przechodzi między członami.
Limit 8 MiB dotyczy osobno skompresowanego wejścia i sumy rozpakowanych
członów. Bajty poza członami są odrzucane. To pełny bufor wejścia i obrazu
VGM, nie odczyt sieciowy ani nowa rodzina chipów. Prywatne API VGM nadal
przyjmuje wyłącznie rozpakowany obraz.

Nowe jądro NASM kopiuje nakładające się dopasowania w oknie 32 KiB;
ma odpowiednik przenośny. Test porównuje 21504 kombinacje dystansu,
długości i zawijania z kopią skalarną i wartownikami. Generatory Python
gzip/zlib oraz ręczne przypadki RFC dostarczają 122 poprawne i 13 błędnych
wektorów, w tym przekroczenie limitu sumą członów. Są to niezależne
wzorce dekompresji, nie niezależny model dźwięku POKEY. Adapter porównuje
PCM VGZ z tym samym rozpakowanym VGM: mono/stereo, GD3, skończone
oraz nieskończone pętle, dokładny seek/reset, własność danych i awarie
alokacji. Nie rozszerzono obsługi poleceń ani innych chipów VGM.

Walidacja VGZ: `make test-atari8-vgm` oraz `PORTABLE=1 make test-atari8-vgm`
— PASS. `make test-maktabasauti-vgm` i ponowne wektory Python z binarnym
hostem domyślnego rejestru — PASS, w tym jawny EOF po skończonych pętlach.
`make -j5 test-atari8-pokey-formats` — PASS dla wszystkich pięciu rodzin
pod ASan/UBSan z wykrywaniem wycieków. Składnia skryptów i git diff --check
bez błędów. Wspólne CPU, POKEY i integrator PCM nie były modyfikowane.

### SAP i MD1: sprzętowe oczekiwanie WSYNC (2026-12-10)

Zastąpiono oczekiwanie do granicy linii oknami RDY, w tym dla dwóch
zapisów RMW. Do bramki SAP dołączono test całej maszyny: 458 przypadków
STA/RMW i odświeżania PAL/NTSC. Opcjonalny oracle AcidSAP sprawdza
niezmienioną sekcję pomiarową zewnętrznego programu w 228 fazach PAL/NTSC
z sześcioma odczytami RANDOM zgodnymi z oczekiwaniami autora.

Przeniesiono poprawkę do zegara MD1: nowa faza DAC oraz zachowanie
oczekującego RDY w punktach wznowienia po WSYNC. Wszystkie wcześniejsze
punkty interwencji i PCM pojedynczych próbek są ponownie porównywane
z oryginalnym playerem. Szczegóły, ograniczenia i polecenia w
[MPT_COMPLETENESS_PLAN.md](MPT_COMPLETENESS_PLAN.md#korekta-wsyncrdy-w-md1-i-maszynie-sap-2026-12-10).

Dwie rozbieżności liczby subsongów RMT (03151/03527) pozostają otwarte:
dodatkowe kandydaty leżą w końcowych danych bez jednoznacznej długości
sekwencji. Nie usunięto ich tylko na podstawie innej liczby zgłaszanej przez
ASAP. Wspólna poprawka WSYNC nie zmienia natywnego sekwencera RMT.

Walidacja WSYNC: pełna bramka pięciu rodzin z AcidSAP — PASS pod
ASan/UBSan i wykrywaniem wycieków. Po dostosowaniu MD1 przeszły dodatkowo
bramki MPT natywna i PORTABLE=1 z bazowym oraz relokowanym playerem
referencyjnym ($05EB). Składnia i git diff --check bez błędów. RMT, SAP R,
LZSS oraz VGM/VGZ nie zmieniają własnych sekwencerów ani dekoderów danych.

### SAP/MD2: wczesny VCOUNT i jednocyklowy koniec ramki (2026-12-10)

Usunięto przybliżenie VCOUNT przez zwykłe dzielenie czasu na linie.
Maszyna i sampler MD2 współdzielą fazę odczytu magistrali: przejście h=111,
jednocyklowe 156 PAL / 131 NTSC i reset h=112. Test własny sprawdza
130872 odczyty przez wszystkie lustra i dwa pełne przebiegi obu zegarów;
niezależny AcidSAP sprawdza sześć wyników w 228 fazach PAL/NTSC. Na starym
kodzie ten sam oracle odtwarza błąd d2=02 zamiast 03.

MD2 otrzymał rozszerzone przypadki przy granicach ramki, zachowując
transakcyjność i ograniczenia istniejących API. Szczegóły wzorca, wyników
i odtworzenia w planie MPT. Natywny sekwencer RMT, dane SAP R, dekodery
LZSS oraz VGM/VGZ i wspólny algorytm POKEY/PCM nie są zmieniane.

Walidacja: pełna bramka pięciu rodzin z AcidSAP WSYNC/VCOUNT i oryginalnym
MD2 — PASS (ASan/UBSan/wycieki). Dodatkowo po 40960 relokowanych przypadków
par MD2 na wariancie natywnym i PORTABLE=1, z porównaniem odpowiednio
272413 i 272405 próbek PCM; test PLAY pomiędzy połówkami potwierdza 16704
próbki przy 192 kHz. Są to dowody fragmentów toru, nie pełnego utworu MD2.

### MPT/MPD: silnik instrumentów połączony z PCM (2026-12-10)

Nowy prywatny most zatwierdza krok silnika i kolejkę czasowanych zapisów
razem. Względne czasy zapisów są natywne, ale pierwszy czas i RANDOM
pozostają jawne. Oracle dostarcza je z oryginalnego CPU i porównuje PCM
oraz końcowy stan POKEY/integratora. Test 24 konfiguracji sprawdza też
STOP, EOF, krótkie odczyty, brak danych, przepełnienia i ponawianie.
Pełna predykcja PLAY/INIT/IRQ oraz publiczny adapter nadal wymagają pracy;
nie jest to deklaracja kompletnego odtwarzania MPT. Szczegóły w planie MPT.
Wspólne CPU/POKEY/PCM i pozostałe cztery rodziny pozostają bez zmian.

Walidacja mostu MPT/MPD: bramki natywna i PORTABLE=1 przeszły ASan/UBSan
z wykrywaniem wycieków. Oracle potwierdza 715972 próbki w szerokiej macierzy
oraz 935677 próbek z przerwami 312/156 linii. Macierz przerw przeszła też
na przenośnym silniku z playerem pod $05EB. Składnia i git diff --check
bez błędów; pozostają jawne dane czasu pierwszego zapisu, RANDOM i INIT.

### SAP: niezależny oracle pętli czasowania CPU (2026-12-10)

Sonda AcidSAP otrzymała tryb `cpu` oraz opcjonalne wejście bramki
ACIDSAP_CPU_TIMING_FILE. Wykonuje niezmienioną część pomiarową
zewnętrznego cpu_timing.sap, od $200D do wejścia _testPassed; wszystkie
16 oryginalnych asercji jest wykonywanych przez CPU. Wejście _testFailed
lub _testFailed2 jest błędem. Pomija jedynie ekran/OS i kod wyświetlania
wyniku. Limit dwóch milionów cykli na przypadek uniemożliwia uznanie
zawieszenia za sukces. PAL i NTSC oraz 114 faz wejścia każdego zegara dają
228 przypadków / 3648 oryginalnych asercji.

Zakres obejmuje DEX/BNE, NOP, odczyty LDA, zapisy STA abs,X, RMW INC,
tryby zero page/absolute/indexed/indirect i przekroczenia stron. Czas jest
sprawdzany odczytem VCOUNT po pętli 210 instrukcji z rzeczywistym WSYNC
i odświeżaniem ANTIC. W aktualnej implementacji cały zestaw przechodzi.
Negatywna kontrola z wyłączonym refresh w kopii maszyny poza repozytorium
odtwarza błąd testu NOP: X=06 zamiast oczekiwanego 07.

Ta kontrola nie potwierdziła potrzeby zmiany modelu refresh. HALT przy DMA
nie jest tym samym co RDY przy WSYNC; nie zmieniono algorytmu magistrali
na podstawie samego komentarza o przybliżeniu. Wynik dowodzi zgodności
tych pętli i odczytów, nie każdego cyklu zapisu, pełnego DMA ekranu,
przerwań ani PCM. Count-only w sondzie nie jest testem audio.

Odtworzenie (oryginalny plik pozostaje poza repozytorium):

```sh
ACIDSAP_CPU_TIMING_FILE=/path/to/AcidSAP/standalone/cpu_timing.sap make test-atari8-sap
```

Weryfikowany plik ma SHA-256
`8a7b72d8d4225f8d2e520ebc0460797b9cdb772ce8d054f31189a6061fef534b`.
Sonda wymaga układu $200D, _testPassed=$430D, _testFailed=$4322 oraz
_testFailed2=$4349. Inne wydanie wymaga sprawdzenia adresów i aktualizacji
sondy. Źródło testu: Avery Lee,
[Acid800/AcidSAP](https://virtualdub.org/altirra.html#acid800).
Kontekst HALT i DMA: rozdziały 2.1 i 4.14
[Altirra Hardware Reference Manual](https://www.atari800xl.eu/docs/reference/altirra-hardware-reference-manual.pdf).

Walidacja rozszerzonej sondy: oryginalny CPU timing 228/228 — PASS pod
ASan/UBSan; kontrola negatywna bez refresh wykrywa błąd. Ponownie WSYNC
i VCOUNT po 228/228 — PASS. Zwykła bramka SAP przeszła ASan/UBSan i
wykrywanie wycieków, w tym B/C/D/S/R, seek/reset/powtórzenia, host oraz
200 współbieżnych sesji. Składnia skryptu i git diff --check bez błędów.
Zmiana produkcyjna ogranicza się do doprecyzowania komentarza; CPU,
POKEY/PCM i pozostałe rodziny nie zmieniają zachowania.

### MPT/MPD: dźwiękowy INIT bez kopiowania stanu CPU (2026-12-10)

Dodano natywny plan i kolejkę dźwiękowej części INIT 0/1/2: dziewięć
czasowanych zerowań oraz pełny czas wywołania, z przeniesieniami adresów
i skokami przez strony. Oracle silnika MPT/MPD zaczyna teraz od czystego
stanu i wykonuje INIT 0/2 natywnie zamiast seedować PCM wynikiem CPU.
Oddzielny oracle potwierdza 6912 relokowanych przypadków i 36 konfiguracji
PCM z początkowym tonem. Test arytmetyki obejmuje 196608 przypadków.
Szczegóły i granice w planie MPT: to część dźwiękowa, bez komend sampli
3..7, pełnej predykcji PLAY/RANDOM/IRQ ani publicznego dekodera.

Walidacja: MPT natywne i PORTABLE=1 przeszły ASan/UBSan/wycieki.
Nowy INIT przeszedł na bazowym oraz relokowanym playerze ($05EB).
Szerszy oracle potwierdza 715895 próbek od czystego stanu, a interwały
MPT/MPD kolejne 935675 w obu wariantach. Składnia i git diff --check
bez błędów. Stan celu nadal aktywny; pełnego dekodera tej rodziny brak.

### RMT: powiązanie nuty i głośności przy wykrywaniu ciszy (2026-12-10)

Analiza zamkniętej cichej pętli łączyła wcześniej dowolną nutę z dowolnym
niezerowym zdarzeniem głośności, także z innego kanału. Nuta o zerowej
głośności w kanale A i sama zmiana głośności w kanale B mogły więc utrzymać
cichy kandydat w liście podutworów i jako domyślny początek. Teraz maski
nut i głośności są rozdzielone według kanału. Przenoszą się między patternami:
nuta i późniejsza głośność w tym samym kanale nadal zachowują kandydata.
Nie wymaga się, by oba zdarzenia były w tym samym wierszu/patternie.

Test natywny obejmuje wszystkie 80 par kanałów RMT4/RMT8 w pętli dwóch
patternów, także dodatnie przypadki kontynuacji. Przed poprawką odtwarza
błąd liczby podutworów, a po poprawce przechodzi. Osobny oracle oryginalnego
standardowego playera potwierdza 68 pominiętych cichych wejść i 12
zachowanych kontynuacji: 9472 zgodne migawki rejestrów (64 na przebieg).
Cyfrową ciszę sprawdza się przez młodsze bity wszystkich AUDC:
pominięta pętla jest cicha, a wybrana późniejsza pozycja odtwarza nuty.
To dowód cyfrowy dla tych pętli, nie pomiar sprzętowego PCM.

Skaner metadanych ASAP sam zgłasza dodatkowy utwór dla części tych modułów.
Nie służy więc jako dowód słyszalności. Oracle używa jawnego INIT
oryginalnego drivera w SAP: podmienia wyłącznie własny moduł i pozycję
wejściową w sprawdzonym wrapperze, a następnie porównuje rzeczywiste
rejestry. Kod drivera pochodzi z lokalnego ASAP i pozostaje poza repozytorium.
Jawne `rmt.start_line=0` nadal pozwala odtwarzać pominiętą cichą pozycję.

Test hosta dla mono/stereo obejmuje count/start_line, automatyczny wybór
późniejszego słyszalnego wejścia, identyczny PCM z jawną pozycją 3,
reset i dokładny seek oraz zerowy PCM przy jawnej pozycji 0. Zmiana dotyczy
wyłącznie wnioskowania o wejściach, bez nowych reguł syntezy lub zegarów.

Porównanie pełnych list wejść przed/po na 1534 lokalnych modułach ASMA
nie wykazało zmian. Cztery pełne enumeracje nadal odmawiają: 00270, 01971,
03579 i 04759; ostatni był też wcześniej odrzucony przez ASAP i wyłączony
z porównywalnego korpusu 1533 modułów. To kontrola list, nie nowe porównanie
pełnych utworów. Rozbieżności końcowych danych 03151/03527 pozostają
nierozstrzygnięte — ta poprawka ich nie usuwa i nie ucina danych modułu.

Opcjonalny oracle można odtworzyć bez pozostałych kosztownych sond:

```sh
RMT_DISCOVERY_ASAPSCAN=/path/to/asapscan make test-atari8-rmt
```

RMT_ASAPSCAN również włącza ten test jako część szerszej kontroli.
Niejednoznaczne/niepoprawne układy i pętle 256-wierszowe pozostają
konserwatywnie wybieralne według istniejących zasad; nie deklarujemy
kompletnego wykrywania wszystkich historycznych podutworów.

Walidacja poprawki kanałów: pełna bramka RMT z
RMT_DISCOVERY_ASAPSCAN przeszła ASan/UBSan i wykrywanie wycieków.
Obejmuje nową macierz, oryginalny player, publiczny host, PCM, seek/reset,
pętle i EOF oraz dotychczasowe przypadki v0/v1 i diagnostyczne strojenia.
Osobna kontrola list korpusu 1534 modułów nie wykazała różnic względem
poprzedniego kodu. Składnia skryptów i git diff --check bez błędów.
Wspólne CPU, POKEY, integrator PCM oraz pozostałe cztery rodziny nie zmienione.

### MPT/MPD: natywny czas sterowania PLAY (2026-12-10)

Dodano prywatny zegar czasu od wejścia PLAY do R5 albo do stopu INIC2.
Korzysta z istniejącego sekwencera/NASM, przewiduje ścieżki parsera i
inicjalizacji nut, przeniesienia odczytów i skoki między stronami. Zachowuje
KANSMP dla pierwszej dłuższej gałęzi nuty, także w trybie bez sampli.
Nie wymaga obserwacji CPU do podania tego czasu części sterującej.
Pozostaje do policzenia część cyklicznego przetwarzania instrumentów;
czas pierwszego POKEY nadal jest jawny w moście PCM. To nie jest pełny
harmonogram PLAY ani obsługa IRQ MD1/MD2.

Oracle porównuje dotarcie oryginalnego programu do granic sterowania.
Dodatkowe 1024 przypadki we wszystkich 256 fazach ORG dają 13312
wywołań i 3518763 zgodne cykle. Testy API obejmują wycofanie zmian,
stop i skończony EOF. Szczegóły, ograniczenia i odtworzenie w planie MPT.
Wspólne CPU/POKEY/PCM i pozostałe cztery rodziny pozostają bez zmian.

Walidacja: MPT natywne i PORTABLE=1 — PASS pod ASan/UBSan/wycieki.
Szeroki oracle obejmuje 140284 wywołania zegara; przenośny, krótszy
przebieg z playerem pod $05EB potwierdza 9820 wywołań / 1600648 cykli.
Sonda wszystkich faz ORG przechodzi w obu wariantach, a 12 konfiguracji
PCM z interwałami zachowuje 935675 zgodnych próbek. Składnia i git diff
--check bez błędów. Nadal nie jest to pełna predykcja pierwszego zapisu.

### Numerowany track ze wskaźnikiem $0000 (2026-12-10)

Przegląd niejednoznacznych końców sekwencji ujawnił błąd odtwarzania,
odrębny od heurystyki liczby podutworów. Numer tracka z zerowym adresem
był traktowany jak brak danych. Oryginalny `GetSongLine` odczytuje tablicę
wskaźników dla każdego numeru poniżej $FE, ustawia indeks zero i licznik
pauzy jeden: adres $0000 zostaje więc odczytany natychmiast. $FF zachowuje
poprzedni wskaźnik i ustawia licznik zero, czekając na jego zawinięcie.
Zamiana grającego tracka na numer o wskaźniku zero mogła w Sauti zachować
starą nutę i głośność zamiast odczytać wyciszoną nutę/instrument spod zera.

`song_load_pattern` rozróżnia teraz te ścieżki. Numerowany zerowy wskaźnik
korzysta z tego samego znanego początkowego RAM co istniejący przypadek
pierwszego pustego kanału, ale bez opóźnienia i bez flagi starego kursora.
Przy typowym ładowaniu powyżej $00CB są to zera do początku workspace;
przy niskich adresach 0/1 pozostają dotychczasowe jawne widoki danych.
Odczyt jawnego zerowego tracka poza znanym zakresem zwraca błąd, nie
wymyśla dalszej ciszy. Nie dodano modelu dowolnego RAM hosta ani zmian
workspace. Publiczna inspekcja `atari8_rmt_track` nadal pokazuje zerowy
wskaźnik jako brak obiektu w pliku; tylko widok odtwarzania rozwiązuje RAM.

Nowy test `test_atari8_rmt_null_tracks.py` obejmuje wszystkie kanały RMT4
i RMT8, wejście od zera oraz zastąpienie grającego tracka. 24 przypadki
przechodzą 3072 identyczne migawki rejestrów z oryginalnym playerem.
Pozostawiony drugi grający kanał sprawdza, że wyciszenie nie obejmuje
całego układu. Długi zerowy track potwierdza odmowę przed nieznanym RAM.
Test parsera dodatkowo sprawdza natychmiastowy odczyt przy ładowaniu pod
adresem 1, z nutą 0, instrumentem 20 i głośnością 8 pochodzącymi z bajtów
$00 i `R`, bez flagi starego kursora.

Opcja `--host` sprawdza te 24 wejścia także przez publiczny adapter:
PCM, dokładny seek wstecz oraz odtworzenie początku. Własne pliki hosta
mają wolniejsze tempo, aby przejście do zerowego tracka mieściło się
wewnątrz badanego nagrania. Porównanie PCM/seek oznacza powtarzalność
Sauti; niezależny oryginał porównuje rejestry, nie sprzętowe PCM.

Dwa rzeczywiste pliki ASMA, `03151.rmt` (wejście 26) i `03527.rmt`
(wejście 38), po poprawce zgadzają się z oryginalnym playerem po 200
migawek każdy. Ich rozbieżności liczby podutworów nadal pozostają otwarte:
odtwarzalny prefiks końcowych danych nie dowodzi kompletnego utworu.
Nie zmieniono granic sekwencji ani reguł enumeracji na podstawie samego
wyniku ASAP. Odmowy 00270/01971/03579/04759 również nie są zamykane przez
tę poprawkę. Badane 00270 ma dalszy nagłówek RMT w pierwszym segmencie,
a 03579 dodatkowe dane tracków/sekwencji za początkową pętlą — nie są to
podstawy do automatycznego ucinania całego regionu.

Odtworzenie:

```sh
ASAN_OPTIONS=detect_leaks=1 RMT_DISCOVERY_ASAPSCAN=/path/to/asapscan make test-atari8-rmt
python3 tests/test_atari8_rmt_null_tracks.py build/rmt-regression/registers --asapscan /path/to/asapscan --host build/rmt-regression/host
```

Zmiana dotyczy sterowania odczytem RMT. Jądra obliczeniowe, wspólne
CPU/POKEY/PCM i pozostałe cztery rodziny pozostają bez zmian.

Walidacja: pełna bramka RMT z oracle zerowych tracków i dotychczasowym
oracle 80 par kanałów przechodzi ASan/UBSan z wykrywaniem wycieków.
Osobny końcowy test 24 wejść publicznego PCM/seek oraz test parsera pod
niskim adresem również przechodzą pod sanitizerami. Porównanie starych
i nowych pełnych list dla 1534 lokalnych modułów ASMA nie wykazuje żadnej
zmiany; cztery dotychczasowe odmowy pozostają jawne. Składnia skryptów
i `git diff --check` bez błędów.

### SAP: oryginalne testy timerów i dostarczania IRQ (2026-12-10)

Do opcjonalnej bramki SAP dodano `probe_atari8_pokey_irq_acid.c`, korzystający
z osobno zbudowanych programów Avery'ego Lee z Acid800/AcidSAP. Nie dodano
ich kodu ani binariów. Sonda omija inicjalizację ekranu/OS, wykonuje
niezmienioną część pomiarową i oryginalne asercje, zatrzymując się przed
bibliotecznym raportowaniem wyniku. Sprawdza rozpoznany układ instrukcji;
nie obsługuje dowolnie przebudowanych adresów tych programów.

- `pokey_timerirq.sap`: flagi IRQ timerów 1 i 2, ich kasowanie przez IRQEN
  i brak przedwczesnych IRQ przy długim okresie. 228 faz PAL/NTSC, po trzy
  oryginalne asercje. Timer 4 nie jest objęty tym programem.
- `pokey_timergranularity.sap`: timer 1 przy zegarze 1,79 MHz i okresie
  50 cykli. Oryginał dopuszcza 39..48 wykonań handlera w oknie VCOUNT;
  Sauti daje 44 w każdej z 228 faz, łącznie 10032 wykonania. Sonda zachowuje
  oryginalny handler i CLD/JMP(VIMIRQ); ustawia tylko wektor, który normalnie
  instaluje pominięty `_testInit`. Liczba wejść do handlera musi zgadzać się
  z końcowym X. Wszystkie 228 przebiegów przechodzą oryginalne warunki.

Próba kontrolna z tymczasową kopią maszyny, w której `sync_irq` przestaje
podawać linię procesorowi, poprawnie kończy się błędem oryginalnej asercji:
X=0 i zero wejść do handlera. Produkcyjny CPU, POKEY i renderer nie są
modyfikowane. To dowód działania testu dostarczania IRQ, nie tylko odczytów
IRQST. Do drzewa nie dodano zmodyfikowanej maszyny.

Odtworzenie:

```sh
ACIDSAP_TIMER_IRQ_FILE=/path/to/pokey_timerirq.sap ACIDSAP_TIMER_GRANULARITY_FILE=/path/to/pokey_timergranularity.sap make test-atari8-sap
```

Ważne ograniczenie potwierdzone osobną próbą: dokładne IRQST po STIMER
nadal nie przechodzi pierwszej asercji oryginalnego `pokey_timertiming.xex`
z Acid800. Przy AUDF1=16, AUDCTL=$40 autor oczekuje nieaktywnej flagi
23 cykle po STIMER; domyślny model daje już aktywną (A=0 zamiast 1).
Sonda udostępnia reproducer tej rozbieżności, pomijając wyłącznie wstęp
screen/OS i zatrzymując się po pierwszej asercji:

```sh
build/sap-regression/timer-irq-acid /path/to/Acid800/standalone/pokey_timertiming.xex firstirqst
```

Na obecnym domyślnym modelu polecenie **ma zwrócić błąd** już dla PAL,
fazy zero (wejście do raportowania błędu przy cyklu 329). Nie jest wywoływane
jako zaliczona bramka. Nie uruchamia całego testu timertiming ani jego
późniejszych prób serial/two-tone. Zaliczone testy timerirq/granularity nie
usuwają tej rozbieżności, nie dowodzą precyzyjnego opóźnienia IRQ po
CLI/SEI/PLP i nie stanowią porównania PCM ze sprzętem. Kolejnym etapem
pozostaje dokładne STIMER/IRQST i jego wpływ na wspólne POKEY oraz SAP D/S.

Walidacja etapu: pełna bramka SAP z dwoma nowymi oracle oraz wcześniejszymi
WSYNC/VCOUNT/CPU — PASS pod ASan/UBSan i wykrywaniem wycieków. Przechodzą
również 200 równoległych sesji odtwarzania/seek w 10 wątkach i testy
publicznego adaptera. Próba bez dostarczania IRQ i dokładny diagnostyczny
`firstirqst` kończą się oczekiwanymi błędami opisanymi wyżej. Składnia
skryptu i `git diff --check` bez błędów. Ten etap zmienia wyłącznie testy
i dokumentację; nie dodaje obsługi nowych rodzin ani nie zamyka celu.

### SAP/POKEY: anulowanie szybkiego IRQ na przeładowaniu STIMER (2026-12-10)

W istniejącym modelu `experimental_stimer` przeładowanie licznika w T+4
musi wygrać ze zgłoszeniem IRQST na tym samym cyklu. Zdarzenie fali może
być już zatwierdzone i nadal zmienić zatrzask; nie wolno anulować go razem
z IRQ. Poprawiono priorytet szybkiego IRQ w tym modelu bez zmiany zegarów
ani obliczania fali. Oryginalny Acid800 AUDF1=8 potwierdza granicę:
ponowny STIMER przy +12 cyklach anuluje IRQ, przy +13 już go zachowuje.

Sonda `fastirqst` wykonuje teraz wszystkie 28 oryginalnych asercji części
przed serial/two-tone w `pokey_timertiming.xex`, od $201D do $2C28.
Śledzi po kolei dotarcie do każdej oryginalnej etykiety zaliczenia; żadna
asercja ani instrukcja pomiarowa nie jest podmieniana. Włącza istniejący
opóźniony STIMER. 228 faz PAL/NTSC daje 6384 zgodne asercje: pierwsze i
kolejne okresy 8/16-bit, pobranie nowych AUDF przy przeładowaniu oraz
ponowny STIMER. Stary rdzeń z tą samą sondą zawodzi na asercji 25
(PAL, faza 0, A=0 zamiast 1, ostatnie JSR $2AF5), potwierdzając czułość
na poprawiony błąd. Domyślna sonda `firstirqst` nadal sprawdza profil legacy.

```sh
ACIDSAP_FAST_IRQST_FILE=/path/to/Acid800/standalone/pokey_timertiming.xex make -j5 test-atari8-pokey-formats
build/sap-regression/timer-irq-acid /path/to/Acid800/standalone/pokey_timertiming.xex fastirqst
```

Nowy test jednostkowy sprawdza 36 konfiguracji: PAL/NTSC, timery IRQ
1/2/4 i sześć faz ponownego resetu. Zdarzenie fali na granicy T+4 zostaje
zachowane mimo anulowanego IRQ, a IRQEN nadal kasuje wcześniejsze zgłoszenie.
Niezależny rdzeń C012294 potwierdza brak różnic fali w 14592 przypadkach
powtórzonego STIMER oraz 3840/1920 przypadkach oczekującego zdarzenia i
zmiany trybu, także dla par połączonych. To porównanie cyfrowej fali,
nie sprzętowego analogowego PCM ani pełnej obsługi zmian trybów IRQ.

Profil opóźnionego STIMER nadal wymaga jawnego włączenia (wewnętrzny
`ATARI8_TIMING_STIMER`). Ten etap nie przełącza domyślnego legacy:
jego dokładny `firstirqst` nadal zawodzi. Do ukończenia pozostają
weryfikacja wolnych źródeł i interakcji IRQ przy zmianach trybów, serial/
two-tone, próbkowanie IRQ przez CPU oraz promowanie zweryfikowanego
czasowania do zwykłego odtwarzania i kontrola PCM całych utworów.

Walidacja: pełna równoległa bramka pięciu rodzin z `ACIDSAP_FAST_IRQST_FILE`
oraz oryginalnymi timerirq/granularity — PASS pod ASan/UBSan i wykrywaniem
wycieków. Przechodzą testy PCM, seek/reset i EOF poszczególnych adapterów,
36 nowych przypadków oraz 6384 asercje Acid800. Trzy wyżej wymienione
porównania fali C012294 również przechodzą pod sanitizerami. Próba starego
rdzenia i jawny test legacy zawodzą w opisanych miejscach. Składnia skryptu
i `git diff --check` bez błędów; nie zmieniono domyślnych flag czasowania.

### SAP/6502: próbkowanie IRQ i dokładne testy wolnych timerów (2026-12-10)

Weryfikacja inicjalizacji timerów ujawniła niezależny błąd CPU: wcześniej
IRQ było sprawdzane dopiero na granicy instrukcji, z bieżącym I i linią,
co pozwalało rozpocząć obsługę o instrukcję za wcześnie. Rdzeń przechowuje
teraz próbki niezamaskowanego IRQ z cykli magistrali i zatrzaskuje żądanie
przed ostatnim cyklem instrukcji. Uwzględnia stare I w CLI/SEI/PLP,
wcześniej przywrócone I w RTI i wcześniejszy punkt próbkowania skoku
wykonanego w obrębie strony. Próbka może zostać obsłużona, mimo że linia
opadnie później. Oparcie semantyki: pierwotna implementacja NMOS MAME,
[opisy instrukcji](https://github.com/mamedev/mame/blob/master/src/devices/cpu/m6502/om6502.lst)
i [generator próbkowania](https://github.com/mamedev/mame/blob/master/src/devices/cpu/m6502/m6502make.py),
weryfikowane przez autorów z Visual6502; nie dodano ich kodu do Sauti.

Zmiana próbkowania obowiązuje w zwykłym rdzeniu CPU, bez nowej flagi.
Dotychczasowe nietaktowane podanie żądania między wywołaniami `step`
zachowuje semantykę żądania na granicy, jeśli I jest wyzerowane; krawędzie
czasowe należy podawać z callbacków magistrali. Zasada jest jawna w API.
NMI nadal ma dotychczasowe dostarczanie na granicy instrukcji, bez
przechwytywania wektora przez NMI w trakcie BRK/IRQ. Nie deklarujemy
kompletnej zgodności pinowej 6502 ani dowolnego zachowania podczas HALT.

Nowy test CPU obejmuje 1044 wstrzyknięcia IRQ na cyklach 243 kodów
instrukcji (poza BRK/JAM), osobne przypadki obu zmian I przez PLP/RTI,
CLI/SEI, późną krawędź, zanikającą próbkę, skok w obrębie strony i reset.
Do zwykłej bramki SAP włączono także istniejący pełny test kodów CPU.
Nie zmieniono liczby cykli ani wyników operacji arytmetycznych instrukcji.

Sonda `slowinit` wykonuje oryginalny `pokey_inittiming.sap`: inicjalizację
runway, cztery pomiary obsługi IRQ na naprzemiennych NOP/BIT i cztery
asercje IRQST po wyjściu z init, dla zegarów 15/64 kHz. Włącza istniejące
opóźnione STIMER i slow IRQ, ustawia oryginalny CLD/JMP(VIMIRQ) i pomija
wyłącznie wywołania konfigurujące ekran/OS. Oryginalny handler, wartości
oczekiwane i obie dopuszczane przez autora odmiany czasu pozostają.
228 faz PAL/NTSC daje 1824 zgodne asercje oraz 912 wywołań handlera.
Stary CPU z tą samą sondą zawodzi na asercji 2 (PAL/faza 0, A=$1E,
oczekiwane $1F, ostatnie JSR $2089); nie zmieniano okresu timera, by
ukryć rozbieżność procesora.

```sh
ACIDSAP_SLOW_INIT_FILE=/path/to/pokey_inittiming.sap make test-atari8-sap
build/sap-regression/timer-irq-acid /path/to/pokey_inittiming.sap slowinit
```

Te wyniki nie przełączają domyślnego modelu POKEY: STIMER/slow IRQ nadal
są jawnie włączane. Przed promocją pozostają interakcje zmiany trybów,
serial/two-tone, pozostałe przypadki CPU/NMI i PCM pełnych utworów.
Rodziny RMT, LZSS i VGM nie zmieniają parserów ani własnych harmonogramów.

Walidacja: pełna równoległa bramka pięciu rodzin z oryginalnymi CPU timing,
timerirq/granularity, fastirqst i slowinit — PASS pod ASan/UBSan i kontrolą
wycieków. Przechodzą 200 równoległych sesji SAP, testy publicznych adapterów,
PCM, seek/reset i EOF. Końcowy test IRQ z dodatkowymi przypadkami PLP/RTI
i resetu również przechodzi osobno. Dodatkowa bramka MPT z oryginalnymi
playerami MD1/MD2 potwierdza istniejące punkty przerwania i czasowanie
samplerów, w tym 136832 zgodne ramki PCM MD2. Stary CPU nadal zawodzi na
opisanej drugiej asercji. Składnia skryptu i `git diff --check` bez błędów.

### SAP/wspólny CPU: przejęcie wektora BRK/IRQ przez NMI (2026-12-10)

Domknięto część wcześniejszego ograniczenia CPU: NMI zatrzaśnięte podczas
wejścia BRK/IRQ może teraz wybrać FFFA/FFFB zamiast FFFE/FFFF. Punkt wyboru
jest po zapisie młodszego PC i przed zapisem statusu. Semantykę oparto na
[sekwencji NMOS MAME](https://github.com/mamedev/mame/blob/master/src/devices/cpu/m6502/om6502.lst)
zweryfikowanej z Visual6502. Nie skopiowano kodu referencyjnego. Pozostaje
siedem cykli magistrali, oryginalny adres powrotu i bit B odpowiedni do
BRK albo IRQ. Oba bajty wektora pochodzą z tego samego źródła.

Nowy obowiązkowy `test_atari8_cpu_nmi.c` obejmuje 112 wstrzyknięć NMI
na każdym z siedmiu cykli BRK/IRQ, impulsy i utrzymaną linię, kombinacje
D/C. Sprawdza pełny ślad adresów i zapisów, stos/status, powrót RTI,
jednokrotne zużycie wczesnego żądania i zachowanie późnego, priorytet
NMI nad IRQ, nowe zbocze po obniżeniu linii i reset. Stary CPU zawodzi
na asercji wyboru wektora; nowy test przechodzi pod ASan/UBSan.

To poprawka jawnego API wspólnego CPU, a nie dodanie ANTIC NMI do SAP:
maszyna SAP nadal nie dostarcza VBI/DLI. Późne zbocza zachowują dotychczasowe
dostarczanie na granicy instrukcji. Dokładne próbkowanie NMI na pinach,
opóźnienia późnych zboczy i interakcje HALT pozostają otwarte. Nie zmieniono
POKEY, PCM, parserów ani harmonogramów poszczególnych rodzin.

Walidacja: pełna równoległa bramka pięciu rodzin z oryginalnymi AcidSAP
CPU timing, timerirq/granularity, fastirqst i slowinit — PASS pod
ASan/UBSan i kontrolą wycieków. Przeszło także 24 porównania RMT
z oryginalnym playerem (3072 migawki rejestrów) i 24 wejścia publicznego
adaptera PCM/seek. `git diff --check` i składnia skryptu bez błędów.

### SAP: oryginalny test momentu obsługi szybkiego IRQ (2026-12-10)

Opcjonalna sonda `fastdispatch` wykonuje część timerową oryginalnego
`pokey_irqtiming.sap` AcidSAP: dwa ciągi INX z przesunięciem jednego cyklu,
oryginalny CLD/JMP(VIMIRQ), oba handlery, powroty i dwie asercje autora.
Wymaga po kolei obu etykiet zaliczenia i handlerów oraz dokładnie dwóch
wejść IRQ. Dodatkowo mierzy pierwszy cykl acknowledge względem zakończenia
oryginalnego zapisu STIMER: +19 w pierwszej ścieżce i +18 lub +20 w drugiej,
zgodnie z dopuszczoną przez autora zmiennością pomiędzy modelami Atari.
Nie podmienia instrukcji pomiaru ani oczekiwanych wartości.

Sonda zaczyna pod `$20FA`, po poprzedzających testach serial-complete IRQEN,
których nie wykonuje (serial IRQ nadal nieobsługiwane). Odtwarza wymagany
stan SKCTL=3 i wektor na oryginalny stub biblioteki, pomijając ekran/OS.
Jawnie włącza `experimental_stimer`; nie zmienia domyślnego POKEY ani
istniejącego próbkowania IRQ przez CPU. Weryfikuje obsługę zgłoszenia,
uzupełniając wcześniejsze pomiary samego IRQST.

```sh
ACIDSAP_FAST_DISPATCH_FILE=/path/to/pokey_irqtiming.sap make test-atari8-sap
build/sap-regression/timer-irq-acid /path/to/pokey_irqtiming.sap fastdispatch
```

228 faz PAL/NTSC daje 456 oryginalnych asercji i 456 wejść do handlera.
To test cyfrowego wykonania programu, nie pomiar sprzętowego PCM ani
pełna zgodność wszystkich źródeł IRQ. Promocja opóźnionego STIMER,
serial/two-tone, interakcje trybów i PCM całych utworów nadal otwarte.

Próba kontrolna z wyłączonym opóźnionym STIMER zawodzi na pomiarze
pierwszego cyklu acknowledge, potwierdzając czułość sondy na profil legacy.

Walidacja: pełna bramka SAP z fastdispatch, fastirqst i slowinit — PASS
pod ASan/UBSan i kontrolą wycieków, w tym 200 równoległych sesji oraz
publiczny adapter PCM/seek/reset/repeat. Składnia skryptu i
`git diff --check` bez błędów. Ten etap zmienia tylko testy i dokumentację.

### Wspólny POKEY: atomowa odmowa SKCTL na granicy zmiany trybu (2026-12-11)

Kontrola interakcji trybów ujawniła naruszenie kontraktu prywatnego API:
odrzucony zapis SKCTL kasował `same_clock_join` przed walidacją wartości.
Stan ten przechowuje wcześniejsze liczniki po przejściu wolnych niezależnych
timerów na szybką połączoną parę i jest potrzebny przy zmianie AUDCTL w tym
samym cyklu. Zapis zakończony `false` zmieniał zatem stan sterowania,
mimo pozostawienia samych rejestrów audio bez zmian. Kasowanie przeniesiono
za walidację, bez zmian zachowania akceptowanych zapisów i zegarów.

Test obejmuje 3704 odmowy IRQEN/SKCTL: obie pary timerów, oba wolne dzielniki,
PAL/NTSC i wszystkie niedozwolone wartości obu rejestrów. Stan graniczny
powstaje przez zwykłe zapisy i taktowanie, bez wstrzykiwania prywatnych flag.
Po odmowie porównuje cały stan z kopią bez zapisu, wykonuje odwrotne
przełączenie AUDCTL i porównuje kolejne 128 cykli. Stary rdzeń zawodzi
na porównaniu stanu tuż po odmowie; poprawiony przechodzi pod ASan/UBSan.

To poprawka atomowości prywatnego rdzenia, nie dodanie serial IRQ/two-tone
ani dowód dokładnego sprzętowego czasowania zmiany trybu. Nie promuje
eksperymentalnych flag STIMER/slow IRQ. Nadal obowiązują wcześniej opisane
ograniczenia pełnych utworów, sprzętowego PCM i MD1/MD2.

Walidacja: pełna równoległa bramka pięciu rodzin z oryginalnymi AcidSAP
fastirqst/slowinit/fastdispatch — PASS pod ASan/UBSan i kontrolą wycieków.
Dodatkowo 24 przypadki RMT dały 3072 zgodne migawki z oryginalnym playerem
oraz 24 wejścia publicznego PCM/seek. `git diff --check` dla plików etapu
bez błędów. Równoległe zmiany Opus pozostawiono poza tym etapem.


### MD1: odświeżany sampler, dalsza regresja pięciu rodzin (2026-12-11)

Prywatny zegar nieprzerwanego samplera MD1 oraz odsłuch pojedynczej próbki
obsługują opcjonalne odświeżanie ANTIC. Wykonanie oryginału ujawniło
powtarzające się przesunięcie górnych zapisów D15 przez interakcję
refresh/WSYNC. Zakres, wyniki i nadal otwarte odświeżane wznowienia PLAY
mają jedno źródło w
[planie MPT](MPT_COMPLETENESS_PLAN.md#md1-ciągły-sampler-z-odświeżaniem-antic-2026-12-11).
SAP i RMT przeszły swoje pełne bramki, podobnie LZSS POKEY i VGM POKEY;
SAP sprawdzono również oryginalnymi testami fastirqst/slowinit/fastdispatch.
Nie zmieniono wspólnego CPU/POKEY/PCM ani statusu ukończenia tych rodzin.


### MD1: refresh przez INIT/sampler/PLAY (2026-12-11)

Prywatny bridge MD1 obejmuje już odświeżane wznowienia wszystkich siedmiu
checkpointów, z własnym RANDOM i zachowaniem oczekującego WSYNC.
Dokładny zakres i wyniki mają jedno źródło w
[planie MPT](MPT_COMPLETENESS_PLAN.md#md1-odświeżane-wznowienia-initsamplerplay-2026-12-11).
To usuwa wcześniejszą granicę refresh, lecz nadal nie oznacza automatycznych
przerwań, publicznych MD1/MD2 ani odbioru pełnych utworów. SAP, RMT,
LZSS POKEY i VGM POKEY pozostają osobnymi częściami aktywnego celu.


### RMT/SAP/POKEY: zachowanie fazy połączonej pary przy zmianie zegara (2026-12-11)

<span style="color: navy;">w toku (zaawansowany etap) 2026-12-11 — poprawione wybrane przejścia clock-only i rozpoczęte borrow; wybrane przejścia zweryfikowane, błąd filtru naprawiony; szersze ograniczenia poniżej.</span>

Zapis AUDCTL zmieniający sam bit szybkiego zegara przy zachowanym łączeniu
pary trafiał do ścieżki ponownego załadowania liczników. Nowe AUDF nie są
przy takim zapisie podstawą do restartu. Dla pary bez zdarzeń w locie
zachowywany jest surowy stan obu liczników, z uwzględnieniem czterech/siedmiu
cykli propagacji w szybkiej reprezentacji. W kontrolowanym przypadku
AUDF=31/1 stary rdzeń generował niewłaściwą krawędź już po 877 cyklach;
właściwe dalsze krawędzie po przełączeniu potwierdza niezależny C012294.

Dla rozpoczętego niskiego borrow fast→slow model zachowuje zawinięty bajt,
cykle, które już odliczył, oraz termin zdarzenia fali. Terminalny wysoki
carry pobiera oba AUDF na przedostatnim cyklu. Impuls wolnego źródła,
który był już w potoku podczas przeładowania, nie może pomniejszyć nowo
pobranej wartości. STIMER anuluje przyszły, jeszcze nierozpoczęty wysoki
borrow; rozpoczęte zdarzenie fali pozostaje. Gdy jego IRQ wypada dokładnie
na cyklu przeładowania STIMER, reset wygrywa z IRQ niezależnie od fali.
Nie przełączono domyślnych flag opóźnionego STIMER/slow IRQ.

Zakres nowej ścieżki jest jawny: pojedynczy bit zegara, niezmienione
łączenie pary, poza Init i aktywnym resetem, bez `experimental_slow_irq`
i innych niejednoznacznych zdarzeń. Konwersja spokojnej pary wymaga
modelowanej odległości od wolnego impulsu >4 cykli; zachowanie rozpoczętego
niskiego borrow wymaga >7 cykli. Inne fazy, sam wysoki borrow, zmiany kilku bitów naraz,
łączenie/rozdzielanie i szybkie powroty w trakcie potoku zachowują wcześniejsze
ścieżki i ograniczenia — ta poprawka nie zamyka całego AUDCTL.

| Kontrola | Wynik / zakres |
| --- | --- |
| Obowiązkowe złote przebiegi | 16 śladów obu par, kierunków i dzielników w PAL/NTSC; wszystkie cykle między ośmioma ustalonymi krawędziami oraz cyfrowy poziom wyjścia. Bez wstrzykiwania prywatnej fazy. |
| Obowiązkowe borrow/STIMER/IRQ | 56 śladów PAL/NTSC, obu par i dzielników; 12 cykli fali/IRQ dla braku resetu i zapisów STIMER przy +0/+2/+3/+4/+6/+8. Oczekiwania pochodzą z osobnego C012294. |
| C012294: clock-only | 1932 przypadki / 128 987 904 porównania stanów wyjść; oba kierunki, pary, dzielniki i osiem zniekształceń. |
| C012294: późniejsze AUDF | 1932 przypadki / 229 707 456 porównań stanów wyjść; zmiana obu bajtów nie zastępuje zachowanego odliczania. |
| C012294: rozpoczęty borrow + AUDF | 5258 przypadków / 1 061 630 416 porównań stanów wyjść, późne zapisy wokół pobrania AUDF. |
| C012294: rozpoczęty borrow + STIMER | 5258 przypadków / 1 061 630 416 porównań stanów wyjść, rozdzielenie fali, resetu i IRQ. |
| IRQ w obu ostatnich macierzach | Maskowane IRQST jest sprawdzane przez pierwszych siedem cykli po przełączeniu, przed pierwszym wolnym impulsem. To nie jest odbiór późniejszych wolnych IRQ. |
| Kontrole ujemne | Pierwotny rdzeń zawodzi na nowym złotym przebiegu fali i różnicowym oracle. Mutacja usuwająca priorytet STIMER dla odroczonego IRQ zawodzi na złotym IRQ. Błędy kompilacji/sanitizera nie liczą się jako wykrycie. |

Macierze różnicowe zaczynają od kontrolowanego Init/STIMER, jawnie włączają
`experimental_stimer` i pozostawiają `experimental_slow_irq` wyłączone.
Porównują oprogramowanie z niezależnym modelem cyfrowym, nie analogowe PCM
sprzętu.
Użyty zewnętrzny `c012294.c` ma SHA-256
`4d74730bdab1dddae9b870176051aac290df6d0528766bb5d8c26b659428dd5a`
(nagłówek `03eb6b6c984eb8598fddb412b26b2a686be6d15d07caa876270c79cf97c0c32d`).
Nie dodano kodu referencyjnego do projektu. Liczniki „waveform clocks”
są porównaniami dwóch zatrzasków na cykl, nie liczbą wyrenderowanych próbek PCM.

**Nadal otwarte:** szeroka diagnostyka RMT od resetu bez STIMER, z ręcznym
wyrównaniem faz wolnych źródeł, daje 767 210 rozbieżnych stanów na
1 560 000 porównań, wobec wcześniejszych 767 126. Ten niezaliczony pomiar
obejmuje także nadal niepoprawne przejścia i stan startowy; nie traktujemy
go jako PASS ani dowodu poprawy całego RMT/POKEY. Pozostają pozostałe fazy
AUDCTL, promocja dokładnego STIMER/slow IRQ, serial/two-tone oraz PCM
pełnych utworów i podutworów według wcześniejszych bramek ukończenia.

Pierwszy długi przebieg `/tmp/sauti-linked-clock-rmt.log` zakończył się
błędem uruchomienia skryptu po jego edycji w trakcie działania (fragment
polecenia odczytany ze zmienionej pozycji). Nie jest pełnym PASS. Końcowy
przebieg korzysta z niezmiennej kopii w
`build/linked-clock-final.s2l7q1le/rmt.sh`; `inputs.json` zapisuje hashe
oryginalnego skryptu, testów i źródeł POKEY.


**Stan przy zapisie commitu roboczego (2026-12-11):** nowe cztery macierze
C012294 oraz złote testy POKEY przeszły. Pełne bramki SAP (także oryginalne
AcidSAP fastirqst/slowinit/fastdispatch), LZSS POKEY, VGM POKEY oraz MPT
w wariantach NASM i portable przeszły pod ASan/UBSan z kontrolą wycieków.
Bramka MPT obejmowała oryginalne referencje MD1/MD2. Niezmienny długi
przebieg RMT pozostaje uruchomiony; ostatni potwierdzony punkt to prywatny
player PCM, nie końcowy komunikat całego skryptu. Nie deklarujemy pełnego
PASS RMT ani ukończenia tego etapu.

Dodatkowe porównanie przed/po dla 59 rzeczywistych modułów RMT, po
1 773 447 cykli (około sekundy PAL), zachowało wszystkie wektory różnic.
57 prefiksów ma zero rozbieżności; 01907.rmt zachowuje 182 970 różnic
wyjścia voice0, a 02427.rmt trzy różnice filter0. To porównanie zegara
POKEY z C012294 przy zapisach wygenerowanych przez natywny RMT, z ręcznym
wyrównaniem faz 3/30. Nie weryfikuje niezależnie sterowania RMT, pełnych
utworów, podutworów ani analogowego PCM.

**Historyczne znalezisko w commicie roboczym `ea19232f` (naprawa poniżej):**
rozpoczęty terminalny carry w nowej ścieżce fast→slow nie taktował
prawidłowo zatrzasku filtru 2.
Dodatkowy eksperyment różnicowy rozszerzający `linked_clock_pending_test`
o porównanie `filter_latch[1]` z `highpass_latch[1]` wykrył rozbieżność
przy parze 3+4, dzielniku 28, AUDC=0xaf, AUDF=1/0, `pre=122`, bez
późniejszego zapisu AUDF, na piątym cyklu po przełączeniu (`lo=3`, `hi=6`).
Filtr 2 był stale włączony, a jego źródło miało AUDF=7/AUDC=0xaf;
przed przełączeniem porównanie przechodziło. Fala i siedmiocyklowy prefiks
IRQ nie wykrywają tego błędu. Eksperyment wykonano osobnym prywatnym probe;
ówczesne macierze w repozytorium nie obejmowały tego dodatkowego porównania
zatrzasku. Ustalony wtedy następny krok: zachować termin próbkowania filtru dla carry,
sprawdzić wyłączanie/ponowne włączanie wokół zdarzenia i STIMER oraz dodać
trwały test regresji. Do tego czasu commit jest punktem zachowania pracy,
a nie odbiorem poprawności całej nowej ścieżki.


### RMT/SAP/POKEY: filtr przy zachowanym terminalnym carry (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — naprawiony termin próbkowania filtru 2 dla zachowanego carry w opisanej ścieżce clock-only.</span>

Zachowany carry pary 3+4 uruchamia teraz próbkowanie filtru 2 w chwili
wejścia surowego wysokiego borrow do potoku. Jeśli borrow rozpoczął się
przed zapisem AUDCTL (cztery cykle do wyjścia), zachowuje należne
próbkowanie. Zatrzask odbiera stan źródła przed wysoką krawędzią fali.
Wyłączenie filtru przez pełny cykl anuluje oczekującą próbkę, również
przy ponownym włączeniu przed jej dawnym terminem. Nie dodano pól stanu,
nie zmieniono ABI ani domyślnych flag eksperymentalnego czasowania.

| Kontrola | Wynik / zakres |
| --- | --- |
| Obowiązkowe złote ślady | 112 przypadków PAL/NTSC, czterech faz terminalnego carry i obu dzielników; 12 cykli trzech wyjść, zatrzasku, IRQ4 i poziomu cyfrowego. Oczekiwania wygenerowane osobno przez C012294, bez wstrzykiwania faz prywatnych. |
| Nowa macierz `--linked-clock-pending-filter-test` | 660 128 przypadków, 21 124 096 cykli po przełączeniu; oba dzielniki, osiem zniekształceń, AUDF=1/31 i wysoki bajt 0/1 w preambule, kwalifikacja terminalnego carry, stale włączony filtr oraz włączenie/wyłączenie/wyłączenie na jeden cykl i ponowne włączenie przy +0…+8. STIMER: brak lub +0/+2/+3/+4/+6/+8. |
| Co porównuje nowa macierz | Trzy surowe wyjścia, zatrzask filtru 2 i wynik cyfrowego sumatora przez 32 cykle; IRQ4 tylko w pierwszych siedmiu. Każda preambuła porównana przed skopiowaniem pełnych stanów do wariantów zapisów. |
| Kontrole ujemne | Nowy test obowiązkowy zawodzi na rdzeniu z `ea19232f`, po usunięciu anulowania próbki oraz po usunięciu obsługi już rozpoczętego wysokiego borrow. Każdy wariant kompiluje się i zawodzi na asercji złotego śladu. |
| Istniejące macierze filtru | 30 ścisłych macierzy routingu/filtru uruchomionych osobno — PASS; pełna bramka RMT dodatkowo obejmuje wcześniejsze macierze clock-only, AUDF, borrow/STIMER i pozostałe ścisłe testy. |
| Pięć rodzin | RMT, SAP, LZSS POKEY, VGM POKEY, MPT/MPD/MD1/MD2: bramki PASS pod ASan/UBSan i kontrolą wycieków. MPT w wariantach NASM oraz portable z lokalnymi oryginalnymi referencjami MD1/MD2. SAP także oryginalne Acid800 fastirqst i AcidSAP slowinit/fastdispatch. |
| Rzeczywiste RMT przed/po | 59 tych samych prefiksów po 1 773 447 cykli; wszystkie wektory różnic niezmienione, 57 zerowych. Dwa wcześniejsze rozjazdy opisane wyżej pozostają. Wynik nie stanowi odbioru pełnych utworów. |

Niezmienny skrypt końcowej bramki znajduje się lokalnie w
`build/filter-carry-final.0y_iivqn/rmt.sh`, a `inputs.json` zawiera SHA-256
źródeł i testów; po zakończeniu potwierdzono brak zmian tych wejść.
Logi: `/tmp/sauti-filter-carry-final-{rmt,sap,lzss,vgm,mpt-nasm,mpt-portable}.log`.
Wyniki 59 modułów z SHA-256 każdego wejścia:
`/tmp/sauti-filter-carry-corpus.json`. Artefakty te są lokalne, nie są
wymaganymi plikami projektu. Nowa macierz i złote ślady są w repozytorium;
C012294 pozostaje opcjonalną referencją zewnętrzną o tożsamości podanej wyżej.
Wcześniejszy przebieg `linked-clock-final.s2l7q1le` również zakończył się
pełnym PASS RMT, po zapisie commitu roboczego; nie obejmował jeszcze tej naprawy.

Zakres ukończenia dotyczy tej poprawki. Macierz używa kontrolowanego
Init/STIMER i eksperymentalnego opóźnionego STIMER, bez slow IRQ. Nie
weryfikuje analogowego PCM ani późniejszych wolnych IRQ. Szeroka diagnostyka
RMT bez STIMER nadal daje 767 210/1 560 000 rozbieżności, identycznie jak
przed naprawą filtru. Wcześniejsze ograniczenia AUDCTL, serial/two-tone,
pełnych utworów/podutworów i publicznych MD1/MD2 pozostają otwarte; cały
cel pięciu rodzin jest nadal aktywny.


### RMT/SAP/POKEY: faza zero po impulsie dzielnika (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — konwersja fazy zero zweryfikowana; pełna bramka RMT z C012294 i pozostałe cztery rodziny przeszły.</span>

`slow_edge_distance()` zwraca zero na właśnie zakończonym impulsie.
Konwersja clock-only błędnie traktowała to jako impuls nadchodzący natychmiast
i restartowała liczniki. W tej ścieżce zero oznacza teraz pełny okres 28/114
cykli: pętla najpierw zwiększa fazę, potem sprawdza następny impuls.
Nie zmieniono mechanicznie innych użytkowników helpera.

Konkretny rozjazd diagnostyki bez STIMER: `pair=0`, `voice=0`, `slow=0`,
`seed=1`, AUDCTL na cyklu 137, `counter=2/5`, `phase28=0`, AUDF=19/0.
Pierwsza różnica fali przesuwa się z cyklu 139 do 293, po następnym,
nadal niepoprawnym przełączeniu przy fazie 25. To wydzielenie przyczyny,
nie zaliczenie całej diagnostyki.

Złote ślady filtru rozszerzono ze 112 do 168 przypadków PAL/NTSC; dodatkowe
preambuły kończą się naturalnie w fazie zero. Obowiązkowy test i wydzielony
oracle zawodzą na poprzednim rdzeniu, po poprawnej kompilacji.
Macierze nie pomijają już fazy zero wskutek operacji modulo:

| Macierz C012294 | Przypadki | Porównania stanów / cykle |
| --- | ---: | ---: |
| Clock-only, oba kierunki/pary/dzielniki | 2000 | 131 425 408 stanów wyjść |
| Clock-only i późniejsze AUDF | 2000 | 233 996 320 stanów wyjść |
| Pending borrow i AUDF | 5378 | 1 075 999 504 stanów wyjść |
| Pending borrow i STIMER | 5378 | 1 075 999 504 stanów wyjść |
| Pending carry i filtr | 675 808 | 21 625 856 cykli |

Pełna bramka RMT z C012294, playerem, PCM, seek/reset, hostem i porównaniami
playera z lokalnym ASAP `466f966` — PASS pod ASan/UBSan i kontrolą wycieków.
Także SAP z AcidSAP, LZSS POKEY, VGM POKEY oraz MPT NASM/portable z oryginalnymi
referencjami MD1/MD2 — PASS. Logi: `/tmp/sauti-clock-zero-final-*.log`.
Niezmienny skrypt `build/clock-zero-final.bj03t_4h/rmt.sh` i jego `inputs.json`
rejestrują wejścia; po zakończeniu sprawdzono brak zmian hashy.
59 prefiksów RMT przed/po zachowuje wszystkie wektory różnic: 57 zerowych,
dwa wcześniejsze rozjazdy (`/tmp/sauti-clock-zero-corpus.json`).

**Nadal otwarte:** szeroka diagnostyka linked-clock bez STIMER daje
773 372/1 560 000 rozbieżności zamiast wcześniejszych 767 210; łączny wynik
się pogorszył. Nie jest to PASS ani dowód poprawy całego RMT/POKEY.
Prawidłowa faza pierwszego przełączenia zmienia dalszy błędny przebieg.
Przejścia slow→fast z impulsem w locie nadal wymagają osobnej obsługi borrow;
proste odjęcie cyklu zawodzi dla AUDF=0/0, `pre=148`, fazy 27 i `lo=hi=1`.
Tego niesprawdzonego rozszerzenia nie włączono do produktu.


### RMT/SAP/POKEY: końcowa integracja granic zegara (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — dwie poprawki i trwałe testy w produkcie; końcowe bramki pięciu rodzin przeszły.</span>

Dwa rzeczywiste moduły ujawniły dodatkowe usterki:

| Przypadek | Przyczyna i poprawka |
| --- | --- |
| `01907.rmt`, AUDF0=30 i AUDCTL 0x41→0x01 na cyklu 853 632 | Szybki licznik ma już `counter=1`, ważne pobranie AUDF=0. Ścieżka fast→slow traciła tę wartość na rzecz nowego AUDF. Teraz zachowuje pobranie przed wyczyszczeniem ważności i wykorzystuje je na ostatnim cyklu. Pierwszy dawny rozjazd występował na cyklu 853 715. |
| `02427.rmt`, AUDCTL 0x00→0x05 na cyklu 960 336 | Filtr jest włączany podczas zmiany dzielnika, gdy impuls starego źródła jest już w kolejce. Przewidywanie próbki sprawdza teraz `mux_pipeline` przy aktywnej kolejce; poza nią nadal sprawdza fazę dzielnika. Dawny rozjazd zatrzasku występował na cyklu 960 339. |

Zachowano ABI/układ stanu i domyślne flagi czasowania. Nowy runner
`tests/run_atari8_pokey_clock_tests.sh` jest częścią bramki RMT i może działać
osobno. Bez zewnętrznej referencji uruchamia 208 złotych śladów; opcjonalny
`RMT_POKEY_REFERENCE_DIR` dodaje dwie macierze. Kod/model referencyjny pozostaje
zewnętrzny; jego SHA-256 podano w poprzednim etapie.

| Weryfikacja | Zakres i wynik |
| --- | --- |
| Obowiązkowe złote ślady | 80 przebiegów pobranego AUDF i 128 filtru: PAL/NTSC, oba szybkie kanały/filtry i dzielniki; fala, zatrzask i poziom cyfrowy — PASS. |
| Nowy oracle AUDF | 8904 przypadki / 50 279 440 cykli, osiem zniekształceń, pięć poprzednich i siedem nowych AUDF, oba ustawienia STIMER przy samym przejściu — PASS. Preambuła zawsze używa opóźnionego STIMER. |
| Dodatkowe granice AUDF | 219 072 przypadki / 3 214 457 040 cykli: odliczania 1…4 i kolejne AUDF przy +0…+4 oraz bez późniejszego zapisu — PASS na identycznym prototypie; ta duża macierz pozostała lokalnym eksperymentem. |
| Nowy oracle filtru | 44 320 przypadków / 70 912 000 cykli: oba filtry, kierunki zmiany dzielnika, osiem zniekształceń, pięć AUDF; brak STIMER lub +0/+1/+2/+3/+4/+6/+8 — PASS. |
| Kontrole ujemne | Poprzedni rdzeń zawodzi na obu nowych oracle. Osobne usunięcie każdej naprawy powoduje błąd odpowiedniego złotego śladu; kompilacja przechodzi. |
| Pozostałe filtry | 30 istniejących ścisłych macierzy routingu/filtru — PASS na identycznym prototypie. |
| Sanitizery nowych granic | Obowiązkowe ślady i dwie nowe macierze — PASS pod ASan/UBSan z kontrolą wycieków na źródłach produktu. |
| Końcowe bramki rodzin | RMT z porównaniami playera ASAP, SAP z oryginalnymi Acid800/AcidSAP fastirqst/slowinit/fastdispatch, LZSS POKEY, VGM POKEY oraz MPT NASM i portable z oryginalnymi referencjami MD1/MD2 — PASS pod ASan/UBSan i kontrolą wycieków. |
| 59 rzeczywistych prefiksów RMT | Przed naprawą 57 zerowych wektorów, po obu naprawach 59; zmieniają się tylko dwa powyższe moduły. Każdy prefiks ma 1 773 447 cykli PAL. ASan/UBSan i kontrola wycieków — PASS. |

Wynik korpusu z SHA-256 każdego wejścia: `/tmp/sauti-mux-filter-corpus.json`.
To porównanie POKEY przy natywnych zapisach, z ręcznym wyrównaniem faz 3/30,
nie niezależny odbiór sterowania RMT ani analogowego PCM, pełnych utworów
lub podutworów. Końcowy rdzeń jest identyczną kopią sprawdzonego prototypu.
Manifest: `/tmp/sauti-clock-boundaries-final-inputs.json`; nowe logi:
`/tmp/sauti-clock-boundaries-final-{focused,rmt,sap,lzss,vgm,mpt-nasm,mpt-portable}.log`.
Pełna duża macierz historyczna przeszła na etapie fazy zero; dla dwóch ostatnich
poprawek wykonano osobno ukierunkowane kontrole i bramki pięciu rodzin.
Nie deklarujemy ponownego wykonania całej dużej macierzy na końcowym rdzeniu.
Po zakończeniu potwierdzono niezmienione hashe końcowych źródeł, testów i runnerów.
Równoległe zmiany Opus pozostały poza tym etapem.

Szeroka diagnostyka linked-clock nadal daje 773 372/1 560 000 różnic.
Pozostają wcześniejsze ograniczenia AUDCTL, dokładnego STIMER/slow IRQ,
serial/two-tone, całych utworów i publicznych MD1/MD2. Cały cel jest aktywny.
Przegląd ASAP i konkretne zastosowania do dalszej integracji MD1/MD2 opisano
w [planie MPT](MPT_COMPLETENESS_PLAN.md#przegląd-asap-dla-dalszej-integracji-md1md2-2026-12-11).


### MD1: automatyczny profil callbacków przy ciągłym samplerze (2026-12-11)

Własny pełny wykonawca instrukcji samplera umożliwia prywatny profil
okresowego PLAY/PCM bez ręcznego wyboru checkpointów. Zakres, oryginalny
wzorzec i ograniczenia mają jedno źródło w
[planie MPT](MPT_COMPLETENESS_PLAN.md#md1-wykonanie-całej-pętli-i-automatyczny-profil-playpcm-2026-12-11).
Wspólny CPU/POKEY/PCM oraz źródła SAP/RMT/LZSS/VGM nie zostały zmienione;
wcześniejsze otwarte kwestie czasowania RMT/POKEY pozostają aktualne.


### Wykorzystanie ASAP przy ładowaniu rodziny MPT (2026-12-11)

Prywatne komponenty kanonizacji i planowania mapy modułów/banków zastąpiły
ręczne przygotowanie wejść w próbie MD1. Zakres weryfikacji i ograniczenia
opisuje [plan MPT](MPT_COMPLETENESS_PLAN.md#mptmd1md2-kanoniczne-obrazy-i-planowanie-pamięci-2026-12-11).
Nie zmieniono SAP/RMT ani wspólnego CPU/POKEY/PCM; ich otwarte kwestie
pozostają aktualne.


### MD1: prywatny strumień z reset/seek (2026-12-11)

Integracja właściciela modułu, banku i tablic z wykonawcą samplera ma już
prywatny strumień, deterministyczny reset i liniowy seek. Zakres dowodów
oraz jawne ograniczenia profilu i pamięci gościa zapisano w
[planie MPT](MPT_COMPLETENESS_PLAN.md#md1-własność-strumienia-reset-i-seek-2026-12-11).
Nie zmieniono SAP/RMT ani wspólnego CPU/POKEY/PCM; pozostają ich wcześniejsze
otwarte kwestie i dowody z niezmienionych źródeł.


### RMT/SAP/POKEY: impuls slow-fast w połączonej parze (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — zachowanie nieterminalnego impulsu przy przejściu slow→fast; nie jest to ukończenie wszystkich przełączeń AUDCTL.</span>

`convert_linked_clock` zachowuje teraz zmniejszenie licznika przez impuls
wolnego dzielnika, który fizycznie już zadziałał, ale nie dotarł jeszcze do
opóźnionej krawędzi modelu. Przy odległości 1…4 i niskim liczniku większym
od 1, połączone liczniki przechodzą z `lo/hi` do `lo+3/hi+6`, zamiast
restartować parę od bieżącego AUDF. Obie pary i oba dzielniki korzystają
z tej samej reguły. Pozostałe warunki ochronne pipeline, STIMER, mux,
serial i eksperymentalnego slow IRQ pozostają. Przejście fast→slow zachowuje
wcześniejszą ścieżkę. To zmiana sterowania stanem w C; nie przepisano
istniejącego kodu na asembler.

`lo==1` oznacza rzeczywisty borrow niskiego bajtu, z osobną propagacją
i przeładowaniem. Nie jest objęte tym przeliczeniem. Prototyp rozszerzający
regułę na ten przypadek zawodził m.in. dla AUDF=0/1 po dalszym obrocie
niskiego bajtu oraz dla terminalnej pary z późniejszym STIMER; nie włączono
go do produktu. Brakującej obsługi nie zastąpiono korektą dobraną do jednego
krótkiego przebiegu.

| Kontrola | Wynik / zakres |
| --- | --- |
| Obowiązkowe golden traces | 96 przebiegów PAL/NTSC, obie pary/dzielniki i wszystkie cztery odległości impulsu; osiem kolejnych zmian pary, z oryginalnymi długimi odliczaniami i następnymi wspólnymi reloadami. Bez zmiany, AUDF po jednym cyklu i STIMER po dwóch. Wektory pochodzą z osobnego C012294, bez wstrzykiwania wewnętrznych liczników. |
| Niezależna macierz | 4368 preambuł, 200 928 przypadków i 308 625 408 cykli po przełączeniu; osiem zniekształceń, AUDF=0/1/7/31/255, wysoki bajt 0/1, zapis obu AUDF do 0/1/7/255 lub STIMER przy +0…+4. Każdy wariant trwa 1536 cykli, obejmując pierwsze długie odliczanie i dalsze reloady. Filtr 2 jest sprawdzany dla pary 3/4; terminalne borrow i wadliwa preambuła filtru 1 są wyłączone jawnie. |
| Poprzednie mechanizmy | Dotychczasowe bramki pobranego AUDF i mux/filtru — PASS. Oddzielne macierze zachowania połączonego zegara: 2000 przypadków / 131 425 408 cykli oraz pending-filter: 675 808 przypadków / 21 625 856 cykli — PASS w zoptymalizowanym porównaniu. Nie powtarzano wszystkich dawnych wielomiliardowych macierzy. |
| Diagnostyka pojedynczych przełączeń | 7296 operacyjnych preambuł od Init/STIMER i 512 cykli po jednym zapisie. Przed zmianą 528 błędnych przypadków, po 176; 352 naprawione, zero nowych błędnych przypadków w tym zbiorze. To diagnostyka, nie PASS całego zegara. |
| Rzeczywiste RMT | Te same 59 prefiksów po 1 773 447 cykli PAL, ręczne wyrównanie dzielników 3/30, natywne zapisy RMT i osobny C012294: przed i po 59 zerowych wektorów różnic wyjść i zatrzasków. Nie jest to odbiór całych utworów, niezależnej warstwy sterowania RMT ani analogowego PCM. |
| Regresje pięciu rodzin | Pełne samowystarczalne bramki RMT, SAP, LZSS POKEY, VGM POKEY oraz MPT NASM i portable — PASS pod ASan/UBSan/LSan; obejmują istniejące próby PCM, reset/seek, końców i wariantów. Nowy oracle 200 928 przypadków również przeszedł na końcowych źródłach z sanitizerami. Nie oznacza to pełnej zgodności wszystkich rodzin. |
| Osobny AcidSAP/Acid800 | Osiem oryginalnych prób — WSYNC, VCOUNT, CPU timing, timer IRQ, granularity, fast IRQST, slow init i fast dispatch — PASS pod ASan/UBSan/LSan. Każda obejmuje 228 faz PAL/NTSC; XEX fast IRQST pochodzi z katalogu Acid800, pozostałe z AcidSAP. |
| Kontrola ujemna | Kompilująca się wersja nowego golden testu ze starym rdzeniem zawodzi; nowy test nie przechodzi wyłącznie dlatego, że dawny kod niczego nie emituje. |

<span style="color: red;">błąd 2026-12-11 — szeroka diagnostyka linked-clock
od resetu bez STIMER nadal nie jest poprawna: 799 698/1 560 000 różnic,
wobec wcześniejszych 773 372. Wynik zbiorczy pogorszył się i nie jest PASS.</span>
Poprawienie fazy pojedynczego impulsu zmienia dalszy przebieg, lecz nie
dowodzi poprawności całej sekwencji. Ten pomiar pozostaje jawny obok
węższych pozytywnych dowodów. Terminalne borrow, inne zmiany routingu,
serial/two-tone i wcześniejsze ograniczenia pełnych nagrań nadal wymagają pracy.

<span style="color: #006A4E;">wykonane 2026-12-11 — wcześniejszy błąd
preambuły filtru 1 z połączonym źródłem naprawiono w następnym etapie.</span>
[Zakres naprawy](#rmtsappokey-zegar-filtru-niezależny-od-połączenia-źródła-2026-12-11).
Historyczna próba odtworzenia: Init 64, AUDCTL=`14`, AUDF pary 1/2=`1/0`, pozostałe AUDF=`7`,
AUDC kanału 1=`0F`, pozostałych=`AF`, wyjście z Init i dokładny STIMER.
Pierwsza różnica zatrzasku występowała na 444. cyklu (`1/0`). Opcja
`--joined-filter1-diagnostic` zachowuje obserwacyjną próbę, a nowa
`--joined-filter1-test` jest ścisłą regresją. W powyższym historycznym etapie
przypadek był poza zieloną macierzą; następny etap obejmuje już oba filtry.

Nowy test `tests/test_atari8_pokey_linked_pulse.c` jest obowiązkową częścią
`tests/run_atari8_pokey_clock_tests.sh`, już wywoływanej przez bramkę RMT.
`RMT_POKEY_REFERENCE_DIR` dodaje osobne źródła C012294 i macierz
`tests/probe_atari8_pokey_linked_pulse_reference.c`. Źródeł referencji ani
muzyki nie dołączono do produktu.

Logi: `/tmp/sauti-linked-pulse-final-*.log`, końcowy oracle
`/tmp/sauti-linked-pulse-reference-final.log`, AcidSAP
`/tmp/sauti-linked-pulse-acid-final.log`, prefiksy
`/tmp/sauti-linked-pulse-corpus.log` i `.json`, diagnostyki
`/tmp/sauti-linked-pulse-diagnostic.json`, `/tmp/sauti-linked-pulse-wide-final.log`
i `/tmp/sauti-linked-pulse-filter1-final.log`. Manifest wejść:
`/tmp/sauti-linked-pulse-inputs.json`. Równoległy Opus pozostaje poza etapem.


### RMT/SAP/POKEY: zegar filtru niezależny od połączenia źródła (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — filtry z niezależnym zegarem kanałów 3/4 zachowują próbkowanie przy połączonym źródle 1/2, zmianie połączenia i STIMER; nieterminalne wolne impulsy zachowane w obu kierunkach łączenia obu par. Pełne AUDCTL nadal otwarte.</span>

`independent_filter_timing` bada teraz połączenie **zegara** filtru, czyli
pary 3/4. Połączenie źródła 1/2 nie wyłącza próbkowania ani nie kasuje
historii zegara. Także STIMER nie unieważnia tej historii zależnie od
szybkiego/wolnego trybu źródła. Dotychczasowy wybór próbki sprzed resetu
na krawędzi STIMER oraz wykluczenie końcowego reloadu pozostają. Połączony
zegar 3/4, eksperymentalny slow IRQ i two-tone zachowują osobne ścieżki;
nie zadeklarowano ich pełnej poprawności.

Test zmiany źródła ujawnił ponadto brak impulsu w `relink_slow_timers`.
Gdy nieterminalny wolny impuls już fizycznie zadziałał, a do modelowanej
krawędzi pozostało 1…4 cykle, przed połączeniem zmniejszył też niezależny
wysoki bajt. Po połączeniu trzeba uwzględnić to jako dodatkowe odliczenie 256
jednostek; po rozdzieleniu ten stary impuls nie może ponownie zmniejszyć
wysokiego licznika. Reguła dotyczy obu par. Jest ograniczona do stabilnego
zegara i pipeline, bez jednoczesnej zmiany dzielnika, Init, STIMER, two-tone
lub zachowanych zdarzeń borrow/reload. Terminalne przypadki nie są objęte
tą korektą. To zmiany sterowania stanem w C; nie przepisywano istniejącego
C na NASM.

| Kontrola | Wynik / zakres |
| --- | --- |
| Obowiązkowe golden profiles | 352 konfiguracje PAL/NTSC, 32 121 600 porównanych cykli. Niezależne odciski C012294 obejmują na każdym cyklu cztery surowe wyjścia, oba zatrzaski i ważony poziom cyfrowy: stałe połączone źródło, zmianę jego połączenia, STIMER z szybkim zegarem filtru oraz długie ogony łączenia/rozdzielania obu par. Ogony mają horyzont wyznaczony ze stałych wejścia, nie z przewidywanego stanu natywnego. |
| Steady source | 2560 konfiguracji, 37 252 096 cykli; oba dzielniki, szybkie/wolne źródło i zegar kanału 3, osiem zniekształceń, niski AUDF 0/1/7/31/255, wysoki 0/1, zegary 0/1/7/31. Okno obejmuje dwa okresy źródła i zapas. |
| Zmiana źródła | 103 296 przypadków po 256 cykli: łączenie i rozdzielanie, 114 kolejnych faz preambuły, oba dzielniki i tryby zegara filtru, osiem zniekształceń. Wyjściowy stan wyklucza terminalne/liczone już borrow; porównywane są cztery wyjścia i oba zatrzaski. To ograniczone okno propagacji, nie pełne utwory. |
| Pełne ogony relink | Osobne 706 przypadków obu par i kierunków, 87 779 840 cykli: pełne początkowe odliczanie oraz dwa późniejsze przeładowania wysokiego bajtu. Czysty ton ujawnia każdą krawędź timera. |
| STIMER, filtr, AUDF | 831 744 przypadki, 106 463 232 cykle; 114 faz, wyłączenie pojedynczego lub obu filtrów i ponowne włączenie po 1/2/4/7 cyklach, zapisy AUDF zegarów oraz STIMER. AUDF źródła 0/1 i wysoki bajt 0/1; STIMER jest pozytywnie sprawdzany dla źródła 1/1. Minimalny przypadek 0/0 ma osobną nadal niepoprawną diagnostykę poniżej. |
| Rozszerzenie poprzedniej bramki | Dawniej wyłączony filtr 1 w macierzy slow→fast jest teraz objęty: 5824 preambuły, 267 904 przypadki i 411 500 544 cykle — PASS. Dokładna dawna preambuła błędu przechodzi 1114 cykli ścisłego porównania. |
| Regresje i sanitizery | Pełne samowystarczalne bramki RMT, SAP, LZSS POKEY, VGM POKEY oraz MPT NASM i portable — PASS pod ASan/UBSan/LSan. Nowe golden profiles i wszystkie cztery dodatkowe macierze również przeszły z sanitizerami. Nie powtarzano wszystkich dawnych wielomiliardowych macierzy. |
| Rzeczywiste RMT i Acid | Te same 59 prefiksów po 1 773 447 cykli PAL, ręczne wyrównanie 3/30: przed i po 59 zerowych wektorów surowych wyjść i zatrzasków względem C012294. Osobno osiem oryginalnych prób AcidSAP/Acid800 po 228 faz PAL/NTSC — PASS z sanitizerami. Prefiksy nie są dowodem poprawności całych utworów ani analogowego PCM. |
| Kontrole ujemne | Kompilujące się wersje ze starym rdzeniem, kasowaniem historii przy połączeniu źródła, dawnym guardem STIMER oraz osobno utratą impulsu przy łączeniu/rozdzielaniu zawodzą w odpowiednich grupach golden testu. |

Dodatkowo na końcowym rdzeniu przeszły dotychczasowe pending-filter
(675 808 przypadków / 21 625 856 cykli) i fast-source STIMER-phase
(14 592 przypadki / 7 296 000 cykli). Osobne zoptymalizowane powtórzenie
macierzy zdarzeń dla niepołączonego źródła także daje 831 744 zgodne
przypadki; nie jest liczone jako dodatkowy przebieg ASan.

<span style="color: red;">błąd 2026-12-11 — pełne sekwencje zmian AUDCTL
nadal nie są poprawne.</span> Szeroka diagnostyka łączenia od resetu bez
STIMER poprawiła się z 308 430 do 210 804/1 560 000 różnic, lecz nadal nie
jest PASS. Osobna diagnostyka przełączania zegara połączonej pary pozostaje
na 799 698/1 560 000. To nie jest poprawność całego POKEY ani odbiór
analogowego PCM, pełnych nagrań, pętli i podutworów.

<span style="color: #006A4E;">wykonane 2026-12-11 — wcześniejszy błąd
minimalnego okresu połączonej pary przy STIMER naprawiono w następnym etapie.</span>
[Zakres naprawy](#rmtsappokey-minimalny-okres-i-powtarzany-stimer-2026-12-11).
Próba: Init 64, AUDCTL=`16`, wszystkie AUDF=`0`, AUDC źródła=`0F`, zegarów
=`AF`, wyjście z Init i STIMER, preambuła 1085, drugi STIMER. Pierwsza różnica
surowych wyjść była przy +7 zarówno przed, jak i po tamtym etapie.
Opcja `--minimum-stimer-diagnostic` zachowuje obserwacyjną próbę; aktualnie
`--minimum-stimer-test` jest ścisłą, pozytywnie przechodzącą regresją.

Testy: `tests/test_atari8_pokey_joined_source.c` (obowiązkowe) oraz
`tests/probe_atari8_pokey_joined_source_reference.c` (osobno dostarczony
C012294). Oba są w bramce `tests/run_atari8_pokey_clock_tests.sh`, już
wywoływanej z bramki RMT. Binariów referencji ani muzyki nie dołączono
do produkcji. Logi: `/tmp/sauti-joined-source-final-*.log`,
`/tmp/sauti-joined-source-corpus.{log,json}`, `/tmp/sauti-joined-source-acid-final.log`,
`/tmp/sauti-joined-source-wide-{before,after}.log`,
`/tmp/sauti-joined-source-clock-wide.log` oraz
`/tmp/sauti-joined-source-minimum-{before,after}.log`.
Manifest wejść: `/tmp/sauti-joined-source-inputs.json`.


### RMT/SAP/POKEY: minimalny okres i powtarzany STIMER (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — minimalne okresy połączonych wolnych timerów oraz powtórzenia STIMER zweryfikowane dla przebiegu, filtrów i wybranego wysokiego IRQ; pełne AUDCTL i wszystkie ścieżki IRQ nadal otwarte.</span>

Zakres dotyczy istniejącego precyzyjnego profilu `experimental_stimer`;
wybór domyślnego profilu nie ulega zmianie. Wcześniejszy niski borrow może
jeszcze dotrzeć do wyjścia po zapisie STIMER. Nie oznacza to jednak, że
wysoki licznik może rozpocząć wtedy nowy borrow: po rozpoczęciu resetu
jest już zatrzymany. Nowy guard zachowuje zmianę niskiego wyjścia, lecz
nie tworzy fałszywego wysokiego impulsu ani próbki filtru. Pierwszy cykl
świeżego resetu ma osobną kwalifikację, bo może przenieść borrow rozpoczęty
jeszcze przed zapisem.

Powtórzony STIMER może przedłużyć reset, ale nie może odtworzyć tej
pierwszej kwalifikacji. `stimer_fresh` rozróżnia nowy reset od kontynuacji;
zapisy na tym samym cyklu są łączone, a pochłonięty zapis przy +1 nie
tworzy nowego strobowania. `stimer_irq_reset` zachowuje wcześniejsze
momenty anulowania IRQ przy write+4, nawet po zastąpieniu ostatniego
terminu resetu przez następny zapis. To istotne zarówno dla szybkiej
ścieżki IRQ, jak i opóźnionego wysokiego wyjścia połączonej wolnej pary.
Zakończony borrow nadal może zmienić dźwięk mimo anulowania IRQ; maskowanie
całego okresu resetu usuwałoby również prawidłowe przerwania.

Stan jest lokalny dla POKEY, podlega resetowi i istniejącym kopiom stanu.
Nie zmieniono publicznego ABI dekoderów ani nie przepisano C na NASM;
to sterowanie propagacją istniejących zdarzeń, nie nowe jądro obliczeniowe.

| Kontrola | Wynik / zakres |
| --- | --- |
| Obowiązkowe golden profiles | 1024 konfiguracje PAL/NTSC: obie pary i dzielniki, AUDF 0/0 oraz 1/1, osiem operacyjnych faz wokół borrow i osiem wariantów STIMER. Każdy z 128 cykli zawiera cztery surowe wyjścia, oba zatrzaski, wybrany wysoki bit IRQST i ważony poziom cyfrowy. Oczekiwane odciski pochodzą z osobnego C012294, bez wstrzykiwania natywnych liczników. |
| Wolna para | 291 840 przypadków, 37 355 520 cykli; 114 kolejnych faz preambuły, osiem zniekształceń, niski AUDF 0/1/7/31/255 i wysoki 0/1. STIMER pojedynczy, ponowny na tym samym cyklu lub przy +1/+2/+3/+4/+7/+8; cztery wyjścia i wysoki IRQST porównywane na każdym cyklu. |
| Szybka para | Taka sama macierz 291 840 przypadków / 37 355 520 cykli — sprawdza zachowanie wcześniejszych momentów anulowania IRQ także przy szybkich zegarach. |
| AUDF wokół przeładowania | 583 680 przypadków / 74 711 040 cykli; czysty ton, zapis niskiego, wysokiego lub obu AUDF przy +0…+4, z tymi samymi powtórzeniami STIMER. |
| Filtry | Dodatkowe 291 840 przypadków / 37 355 520 cykli dla wolnych par, z porównaniem zatrzasków. Oba filtry przy połączonym źródle 1/2 oraz filtr 2 przy połączonym zegarze 3/4. |
| Dawniej wyłączone minimum | Macierz zdarzeń połączonego źródła obejmuje już wszystkie pary AUDF 0/1 przy STIMER: 875 520 przypadków / 112 066 560 cykli, zamiast wcześniejszego ograniczenia resetu do 1/1. Dawna konkretna próba przy +7 przechodzi 128 cykli ścisłego porównania. |
| Integracja i sanitizery | Pełne bramki RMT, SAP, LZSS POKEY, VGM POKEY i MPT NASM/portable — PASS pod ASan/UBSan/LSan; nowe macierze również przeszły z sanitizerami. Osiem oryginalnych prób AcidSAP/Acid800 po 228 faz PAL/NTSC — PASS. |
| Rzeczywiste RMT | Te same 59 prefiksów po 1 773 447 cykli PAL, ręczne wyrównanie 3/30: przed i po 59 zerowych wektorów różnic wyjść i zatrzasków względem C012294. Nie jest to odbiór całych nagrań ani analogowego PCM. |
| Kontrole ujemne | Kompilujące się wersje ze starym rdzeniem, przywróceniem nowego wysokiego borrow podczas resetu, utratą kwalifikacji świeżego strobowania, utratą wcześniejszego terminu IRQ lub maskowaniem wszystkich IRQ podczas resetu zawodzą w nowym golden teście. |

Dotychczasowe pending-filter (675 808 przypadków / 21 625 856 cykli) i repeated-STIMER (14 592 przypadki) również przeszły w osobnych zoptymalizowanych porównaniach. Nie powtarzano wszystkich dawnych wielomiliardowych macierzy.

Macierze mają jawne 128-cyklowe okna po STIMER; nie są pełnymi utworami
ani dowodem poprawności wszystkich kombinacji zmian routingu/zegara w
trakcie resetu. Wysoki bit IRQST jest sprawdzany oddzielnie; nie deklarujemy
kompletnej latencji IRQEN na pinach, wszystkich źródeł IRQ ani analogowego PCM.

<span style="color: red;">błąd 2026-12-11 — szerokie łączenie par
nadal nie przechodzi.</span> Wynik od resetu bez STIMER pozostaje
na 210 804/1 560 000 różnic. Historyczna diagnostyka przełączania zegara
w tym etapie dawała 799 698/1 560 000;
[naprawę clock-only opisuje następny etap](#rmtsappokey-propagacja-terminalnego-borrow-przy-zmianie-zegara-2026-12-11).
Nie jest to ukończenie wspólnego POKEY, całych nagrań, pętli i podutworów
ani celu pięciu rodzin.

Nowy obowiązkowy `tests/test_atari8_pokey_linked_stimer.c` i opcjonalny
`tests/probe_atari8_pokey_linked_stimer_reference.c` są częścią bramki
`tests/run_atari8_pokey_clock_tests.sh`, wywoływanej przez RMT.
`tests/probe_atari8_pokey_joined_source_reference.c --minimum-stimer-test`
zachowuje ścisłą próbę wcześniejszego błędu. C012294 i oryginalna muzyka
są dostarczane osobno; nie dołączono ich do produktu.

Logi: `/tmp/sauti-linked-stimer-final-*.log`,
`/tmp/sauti-linked-stimer-corpus.{log,json}`, `/tmp/sauti-linked-stimer-acid-final.log`,
`/tmp/sauti-linked-stimer-wide-{join,clock}.log`,
`/tmp/sauti-linked-stimer-pending-filter.log` oraz
`/tmp/sauti-linked-stimer-repeated.log`. Manifest wejść:
`/tmp/sauti-linked-stimer-inputs.json`. Równoległy Opus pozostaje poza etapem.


### RMT/SAP/POKEY: propagacja terminalnego borrow przy zmianie zegara (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — pojedyncze zmiany zegara połączonej pary zachowują terminalne borrow i pobrane AUDF; szeroka diagnostyka clock-only od resetu daje zero różnic. Pełne AUDCTL i złożone zmiany w locie nadal otwarte.</span>

`convert_linked_clock` rozdziela teraz fizyczny licznik od impulsów, które
już trafiły do pipeline. Przy slow→fast z niskim licznikiem 1 surowy bajt
jest już po obrocie; odliczanie trwa niezależnie od zachowanej krawędzi
niskiego wyjścia, a terminalny wysoki carry dociera trzy cykle później.
Gdy niska krawędź już minęła, zachowany wysoki borrow kończy się raz,
z pobraniem obu AUDF na swoim pierwotnym przedostatnim cyklu. Nie zaczyna
się drugi pełny okres od bieżącego AUDF.

Przy fast→slow model obsługuje także ostatnie trzy cykle wysokiego borrow
po niskiej krawędzi. Wartości pobrane na przedostatnim cyklu są zachowane;
nie czyta się ponownie AUDF na ostatnim cyklu. Oczekujący wolny impuls
jest maskowany podczas reloadu. Zwykła konwersja liczników uwzględnia już
zaczęty impuls również przy odległości 1…4. Zachowane krawędzie niskiego
borrow korzystają z wcześniejszych momentów anulowania IRQ przez STIMER.
Pozostają warunki ochronne odrębnych pipeline, routingu, serial i
`experimental_slow_irq`. Zmiany dotyczą stanu C, bez mechanicznego
przepisywania istniejących jąder na NASM.

| Kontrola | Wynik / zakres |
| --- | --- |
| Obowiązkowe golden profiles | 512 konfiguracji PAL/NTSC, obie pary i kierunki, oba dzielniki, AUDF niskiego/wysokiego 0/1 i osiem operacyjnych faz. Odcisk obejmuje na każdym z 2048 cykli cztery surowe wyjścia, oba zatrzaski, wybrane bity IRQST i ważony poziom cyfrowy. Oczekiwane wartości pochodzą z osobnego C012294; faza preambuły i okno wynikają ze stałych wejścia, nie natywnych liczników. |
| Pojedyncze przełączenia slow→fast | 36 480 przypadków / 56 033 280 cykli po przełączeniu; 114 kolejnych faz po dwukrotnym okresie źródła, osiem zniekształceń, niski AUDF 0/1/7/31/255 i wysoki 0/1. Porównywane cztery wyjścia, oba zatrzaski oraz IRQ 1/2 dla pierwszej pary lub IRQ4 dla drugiej. |
| Pojedyncze przełączenia fast→slow | Analogiczne 36 480 przypadków / 56 033 280 cykli. Okno 1536 cykli sprawdza propagację; nie obejmuje każdego pełnego wolnego okresu wysokiego bajtu. |
| AUDF i wyłączenie filtru | Slow→fast: 72 960 przypadków / 149 422 080 cykli, czysty ton, zapis niskiego lub wysokiego AUDF do 31/1 przy +0…+4 albo wyłączenie filtru przy zachowaniu nowego zegara. Okno 2048 cykli; inne rejestry/routing i STIMER po przełączeniu mają osobny zakres poniżej. Osobna zoptymalizowana próba fast→slow z tymi samymi zapisami także przeszła; nie jest dodatkowym przebiegiem sanitizerów. |
| Dawna diagnostyka pojedynczych zmian | 7296 operacyjnych preambuł i 512 cykli po jednym zapisie: 176 błędnych przypadków przed zmianą, zero po niej. To zakres pojedynczych zmian; nie zastępuje testu utworów. |
| Szeroka sekwencja clock-only | Diagnostyka od resetu bez STIMER, wyrównanie dzielników 3/30, losowe zapisy AUDF i przełączenie co 137 cykli: 0/1 560 000 różnic wyjścia wobec 799 698 przed zmianą. Pozostaje testem cyfrowym, bez analogowego PCM ani dowodu pełnego AUDCTL. |
| Pobrane AUDF | Osobne 1392 przypadki / 2 138 112 cykli: oba rejestry zmieniają się po pobraniu wartości, przed zmianą fast→slow na ostatnim cyklu wysokiego borrow. Cztery wyjścia, oba zatrzaski i wybrane IRQ pozostają zgodne. Sam golden test bez takich zapisów nie dowodzi zachowania pobranej wartości. |
| Poprzednie macierze | Pending-borrow z AUDF i ze STIMER: po 5378 przypadków / 1 075 999 504 cykli; pending-filter: 675 808 / 21 625 856; preservation: 2000 / 131 425 408 — PASS w oddzielnych zoptymalizowanych porównaniach. Nie powtarzano wszystkich dawnych wielomiliardowych macierzy. |
| Sanitizery i integracja | Nowe golden profiles i trzy macierze przełączeń oraz próba pobranych AUDF — PASS pod ASan/UBSan/LSan. Pełne bramki RMT, SAP, LZSS POKEY, VGM POKEY oraz MPT NASM/portable przeszły. |
| Rzeczywiste RMT i Acid | Te same 59 prefiksów po 1 773 447 cykli PAL, ręczne wyrównanie 3/30: przed i po 59 zerowych wektorów różnic wyjść i zatrzasków względem C012294. Osobno osiem oryginalnych prób AcidSAP/Acid800 po 228 faz PAL/NTSC — PASS z sanitizerami. Nie jest to dowód poprawności całych utworów ani analogowego PCM. |
| Kontrole ujemne | Kompilujące się wersje ze starym rdzeniem, odrzuceniem niskiego borrow 1 oraz pominięciem zachowanego wysokiego carry zawodzą w nowym golden teście. Zamianę pobranego AUDF na bieżący wykrywa osobna próba pobranych rejestrów; sam golden bez zmiany AUDF jej nie wykrywa. |

<span style="color: red;">błąd 2026-12-11 — szybki powrót zegara podczas
trwającej propagacji nadal może dawać błędny surowy przebieg.</span>
Odtworzenie nowym oracle: Init 64, AUDCTL=`16`, AUDF pary 1/2=`0/0`,
pozostałe AUDF=`7`, AUDC=`AF`, wyjście z Init i STIMER, preambuła 1058.
Przejście na `56`, powrót do `16` przed czwartym cyklem; pierwsza różnica
kanału 2 występuje przy +6. Opcja `--return-diagnostic` zachowuje ten
przypadek jako diagnostykę, bez zaliczania go do pozytywnej macierzy.

<span style="color: red;">błąd 2026-12-11 — STIMER przecinający trwającą
próbkę filtru 2 po slow→fast nadal wymaga osobnej obsługi.</span>
Odtworzenie: Init 64, AUDCTL=`0A`, AUDF pary 3/4=`0/0`, pozostałe=`7`,
AUDC=`AF`, wyjście z Init i STIMER, preambuła 1117, przejście na `2A`,
STIMER przed pierwszym cyklem. Opcja `--stimer-diagnostic` ujawnia różnicę
zatrzasku przy +5. Nie zalicza się tego przypadku do zielonej macierzy przełączania.
Zwykły STIMER bez zmiany zegara nadal ma poprzednią pozytywną bramkę.

<span style="color: red;">błąd 2026-12-11 — osobna szeroka diagnostyka
łączenia par od resetu nadal daje 210 804/1 560 000 różnic.</span>
Zmiana zamyka wskazane pojedyncze clock-only przypadki i ich szeroką
sekwencję, nie cały routing AUDCTL, serial/two-tone, wszystkie IRQ ani
pełne nagrania/pętle/podutwory pięciu rodzin.

Nowe `tests/test_atari8_pokey_linked_terminal.c` i opcjonalne
`tests/probe_atari8_pokey_linked_terminal_reference.c` oraz osobna próba
`tests/probe_atari8_pokey_linked_capture_reference.c` wchodzą do bramki
`tests/run_atari8_pokey_clock_tests.sh`, już uruchamianej przez RMT.
Dawna szeroka diagnostyka ma dodatkowy tryb ścisły
`tests/probe_atari8_pokey_poly_reference.c --rmt-reset-linked-clock-test`,
wybrany w opcjonalnej bramce referencyjnej RMT zamiast dawnej diagnostyki.
Przeszedł osobno pod sanitizerami; ze starym rdzeniem zwraca FAIL i 799 698
różnic. Nie ukrywa różnic za obserwacyjnym kodem wyjścia. Zewnętrzne źródła C012294
i muzyka pozostają poza produktem.
Logi: `/tmp/sauti-terminal-final-*.log`, `/tmp/sauti-terminal-corpus.{log,json}`,
`/tmp/sauti-terminal-acid-final.log`, `/tmp/sauti-terminal-wide-{clock,join}.log`,
`/tmp/sauti-terminal-capture-final.log`, `/tmp/sauti-terminal-coupled-{return,stimer}.log`,
`/tmp/sauti-terminal-pending*.log` i `/tmp/sauti-terminal-preservation.log`.
Pełna bramka focused/RMT przeszła przed dodaniem osobno sprawdzonej
komendy próby pobranych AUDF oraz wyborem osobno sprawdzonego strict zamiast
diagnostic; po ich dopięciu sprawdzono składnię runnerów, bez powtarzania
długich niezmienionych macierzy. Końcowy kod produkcyjny jest identyczny
ze sprawdzonym prototypem po usunięciu komentarzy i białych znaków.
Manifest wejść: `/tmp/sauti-terminal-inputs.json`; początkowa migawka:
`/tmp/sauti-terminal-initial-inputs.json`. Równoległe zmiany Opus
pozostają poza tym etapem.


### RMT/SAP/POKEY: macierz szybkiego powrotu zegara (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — powtarzalna diagnostyka obu kierunków powrotu zegara, osobne pomiary przebiegu/filtrów/IRQ i tryb ścisły. Naprawa tych przełączeń nadal otwarta; rdzeń produkcyjny nie zmienił się w tym etapie.</span>

`tests/probe_atari8_pokey_clock_return_reference.c` obejmuje po 328 320
przypadków slow→fast→slow i fast→slow→fast. Każdy ma 512 cykli po pierwszym
przełączeniu, także po wykryciu różnicy, łącznie 336 199 680 porównanych
cykli. Preambuła używa tylko zapisów rejestrów: Init 64, konfiguracja
połączonej pary/filtrów, wyjście z Init i STIMER, rozgrzanie przez dwa
wolne okresy źródła z dodatkowym zapasem. Nie wstrzykuje liczników ani
innych stanów wewnętrznych z referencji do Sauti.

Zakres: obie pary i dzielniki, osiem zniekształceń, niski AUDF
0/1/7/31/255, wysoki 0/1, 114 kolejnych faz preambuły oraz powrót po
0…8 cyklach. **Zero oznacza dwa zapisy AUDCTL bez wykonania cyklu między
nimi**, nie powrót na następnej krawędzi. Para pozostaje połączona, dzielnik
wolny się nie zmienia, a między przełączeniami nie zapisuje się AUDF ani
STIMER. To osobny zakres od błędnej kombinacji STIMER/filtru 2 opisanej
wyżej. Wszystkie cztery surowe wyjścia i oba zatrzaski są sprawdzane na
każdym cyklu. IRQST porównuje bity 1/2 dla pierwszej pary albo IRQ4 dla
drugiej; nie jest to dowód wszystkich źródeł IRQ ani latencji IRQEN na pinie.

| Kierunek | Przypadki z różnicą surowego przebiegu | Z różnicą zatrzasku | Z różnicą wybranego IRQST |
| --- | --- | --- | --- |
| slow→fast→slow | 1670 | 1043 | 2768 |
| fast→slow→fast | 9841 | 3349 | 8296 |
| slow→fast→slow, tylko zerowy odstęp | 430 | 289 | 640 |
| fast→slow→fast, tylko zerowy odstęp | 3690 | 1185 | 3320 |

Powyższe liczby opisują historyczny stan `31cfc232`; naprawę podzbioru
zerowego odstępu opisuje [następny etap](#rmtsappokey-odwrotne-zapisy-zegara-bez-cyklu-2026-12-11).
Każdy z dwóch pierwszych wierszy dotyczy 328 320 prób; podzbiór zerowego
odstępu ma po 36 480. Kolumny są niezależne, mogą dotyczyć tych samych
przypadków i nie wolno sumować ich jako liczby błędnych wejść. Liczba
opisuje przypadki z co najmniej jedną różnicą, nie liczbę błędnych cykli.
Długie wolne okresy wysokiego bajtu nie zawsze mieszczą się w oknie 512
cykli; wynik nie jest akceptacją pełnych utworów ani analogowego PCM.

<span style="color: red;">błąd 2026-12-11 — szybki powrót zegara nadal
narusza przebieg, próbki filtrów i wybrane momenty IRQST przy odstępie
co najmniej jednego cyklu. Historyczne błędy zerowego odstępu z powyższej
macierzy naprawiono w następnym etapie.</span> Dwie różne
sytuacje wymagają zachowania: niski impuls może jeszcze oczekiwać na wyjście,
a wysoki carry może już czekać na swój własny reload/pobranie AUDF. Po
powrocie trzeba zachować obie zależności oraz wiedzę, czy minął cykl od
poprzedniego zapisu. Nie wystarcza zresetowanie timerów lub jedno wspólne
przesunięcie licznika.

Prototyp poza drzewem produkcyjnym rozpoznający dodatkowe stany carry
zmniejszył liczby slow→fast→slow do 464/423/464, a podzbioru zerowego
odstępu do 176/151/176; odwrotny kierunek pozostał bez poprawy. To wynik
pełnej tej samej macierzy w zoptymalizowanym porównaniu, nie zatwierdzona
implementacja. Pierwsze błędy nadal występują dla AUDF=1/0 przy zerowym
odstępie, a poprawienie wyjścia nie dowodzi właściwego IRQ. Prototyp nie
został włączony do produktu ani użyty jako wzorzec testu. Dalsza praca
powinna rozdzielić powrót bez cyklu od powrotu z rozpoczętym borrow/reload,
z porównaniem próbek AUDF i IRQST obok waveform. To kierunek diagnozy,
nie deklaracja ukończonego rozwiązania.

`--diagnostic` raportuje różnice i zwraca zero po poprawnie wykonanej
obserwacji; **nie oznacza PASS**. `--strict` wykonuje identyczny zakres i
zwraca 1, jeśli występuje choć jedna różnica. Oba tryby raportują pierwszą
różnicę każdej kategorii i kierunku wraz z kompletnym profilem wejścia.
Preambuła niezgodna przed przełączeniem, nieobsługiwany zapis albo błędne
argumenty kończą próbę kodem 2. Pełny przebieg diagnostyczny przeszedł pod
ASan/UBSan/LSan bez błędów narzędziowych i daje identyczne raporty jak
zoptymalizowana kompilacja; to potwierdza wykonanie pomiaru, nie poprawność
błędnych przełączeń. Tryb strict zwrócił oczekiwany kod 1 i te same liczby. Ta znana, nieprzechodząca macierz jest
uruchamiana osobno, nie dopisana jako zielona pozycja standardowej bramki.
Przykład kompilacji z osobno dostarczonym C012294, z katalogu projektu:

```sh
cc -std=c11 -pedantic -Wall -Wextra -Werror -O2 \
  -I"$RMT_POKEY_REFERENCE_DIR" \
  tests/probe_atari8_pokey_clock_return_reference.c \
  "$RMT_POKEY_REFERENCE_DIR/c012294.c" \
  src/decoders/retro/atari8/atari8_pokey.c -lm -o /tmp/sauti-clock-return
/tmp/sauti-clock-return --diagnostic
/tmp/sauti-clock-return --strict
```

Nie zmieniono źródeł dekoderów, wspólnego POKEY/CPU/PCM ani dotychczasowych
runnerów. Nie powtarzano bramek pięciu rodzin dla samej nowej diagnostyki;
wyniki `2f7b3781` pozostają dowodami niezmienionego produktu. C012294 nie
jest dołączony do projektu. Logi: `/tmp/sauti-clock-return-baseline.log`,
`/tmp/sauti-clock-return-strict.log`, `/tmp/sauti-clock-return-asan.log`
oraz osobny odrzucony prototyp `/tmp/sauti-clock-return-prototype-audit.log`.
Manifest: `/tmp/sauti-clock-return-inputs.json`. Równoległy Opus pozostaje
poza etapem. Cel pięciu rodzin jest nadal aktywny.


### RMT/SAP/POKEY: odwrotne zapisy zegara bez cyklu (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — dokładny powrót zegara połączonej pary bez wykonania cyklu lub innego skutecznego zapisu zachowuje stan timerów. Przejścia z upływem czasu i pozostałe błędy AUDCTL nadal otwarte.</span>

Osobna próba samego C012294 porównała zmianę zegara i natychmiastowy
powrót z brakiem obu zapisów. W 72 960 przypadkach (oba kierunki/pary,
dzielniki, osiem zniekształceń i fazy dotychczasowej macierzy) nie wystąpiła
różnica surowego przebiegu, filtrów ani wybranych IRQST. Na tej własności
opiera się poprawka: bez wykonania zegara dokładny zapis odwrotny
przywraca wcześniejszą reprezentację stanu, zamiast przeliczać drugi raz
liczniki, które zawierają już opóźnione impulsy, pobrane AUDF i terminy reloadu.
Nie zastosowano tej reguły do powrotów po upływie cykli.

`atari8_pokey_write` zapisuje stan przed zmianą wyłącznie bitu szybkiego
zegara jednej już połączonej pary. Po dokładnym zapisie odwrotnym odbudowuje
ten stan, o ile nie wykonano cyklu ani innego zaakceptowanego zapisu
do tego samego układu POKEY. Zegar zerowej długości i odczyty nie zmieniają kwalifikacji; zapis
odrzucony jako nieobsługiwany także jej nie narusza. Każdy skuteczny
inny zapis tego układu (także powtórzenie wartości), pierwszy cykl i reset kończą
kwalifikację. Zmiana flag profilu `experimental_stimer/experimental_slow_irq`
uniemożliwia odtworzenie starego profilu. Wyłączone są Init, trwający
precyzyjny STIMER, eksperymentalny slow IRQ i serial/two-tone. To jawny
zakres, nie obietnica dowolnego grupowania wszystkich zapisów AUDCTL.

Przechowywany prefiks jest własną, skończoną kopią stanu POKEY; nie wymaga
alokacji ani wskaźnika do innego obiektu, więc kopie strumienia/checkpointy
pozostają niezależne. Bufor ma 256 bajtów, a kompilacja sprawdza, że prefiks
mieści się w nim i nie nakłada się na źródło kopiowania. W bieżącym ABI
x86-64 prefiks ma 241 bajtów, a wewnętrzny `Atari8Pokey` rośnie z 244 do
504 bajtów. Nie zmieniono położenia dawnych pól ani publicznego ABI dekoderów;
to koszt pamięci wewnętrznego stanu, który trzeba uwzględniać w kopiach.
Nie przepisano C na NASM; kopiowanie i kwalifikacja zapisów pozostają w C.

| Kontrola | Wynik / zakres |
| --- | --- |
| Obowiązkowe golden profiles | 512 konfiguracji PAL/NTSC, obie pary/kierunki i dzielniki, AUDF 0/1 i osiem operacyjnych faz. Oczekiwane odciski z osobnego C012294 obejmują na każdym z 2048 cykli cztery wyjścia, oba zatrzaski, wybrane IRQST i ważony poziom cyfrowy. Każda zmiana zegara jest odwracana bez upływu cyklu. |
| Unieważnianie i własność | Oddzielne próby AUDF, AUDC, IRQEN i STIMER zachowują skuteczny zapis między przełączeniami. Nieobsługiwane zapisy zachowują cały stan, step(0) jest bez efektu, step(1) unieważnia kwalifikację, reset i zmiana profilu nie odtwarzają starego stanu. Niezależne kopie dają identyczne dalsze poziomy. |
| Ścisły zerowy odstęp | `--zero-delay` nowego oracle wykonuje po 36 480 przypadków obu kierunków, po 512 cykli, z porównaniem czterech wyjść, obu zatrzasków i wybranych IRQST. Oba kierunki mają zero różnic. Tryb jest w opcjonalnej bramce referencyjnej POKEY. |
| VGM: komendy bez oczekiwania | 1152 konfiguracje, 1 258 584 ramek; mono i oba układy dual, obie pary/kierunki, zegary 1773447/1789772 Hz, 44,1/48 kHz, AUDF 0/1 i 24 fazy wejścia. Dwa BB/AUDCTL bez wait dają PCM identyczne jak strumień bez tych zapisów, również po seek do środka, resecie i przy EOF. Test ze starym rdzeniem kompiluje się i zawodzi na porównaniu PCM. |
| Integracja i sanitizery | Pełne bramki RMT, SAP, LZSS POKEY, VGM POKEY i MPT NASM/portable — PASS pod ASan/UBSan/LSan. Nowe golden profiles i strict zero-delay także przeszły. Po dodaniu faz komend VGM ponownie przeszła sama bramka VGM; produkt i pozostałe testy nie zmieniły się podczas pomiarów. Pełne 656 640 powrotów zmierzono również z sanitizerami. |
| Rzeczywiste RMT i Acid | Te same 59 prefiksów po 1 773 447 cykli PAL, ręczne wyrównanie 3/30: przed i po 59 zerowych wektorów różnic wyjść i zatrzasków względem C012294. Osobno osiem oryginalnych prób AcidSAP/Acid800 po 228 faz PAL/NTSC — PASS z sanitizerami. To nie jest odbiór całych nagrań ani analogowego PCM. |
| Kontrole ujemne | Kompilujące się wersje ze starym rdzeniem, zachowaniem kwalifikacji po cyklu, zachowaniem jej po skutecznym zapisie albo ignorowaniem zmiany profilu zawodzą odpowiednio w golden lub kontrolach efektów. |

Pełna macierz powrotów 0…8 ma nadal 328 320 przypadków na kierunek;
poprawka dotyczy jej zerowego podzbioru, a nie zmiany zakresu macierzy.

| Kierunek | Przypadki z różnicą raw | Filtr | Wybrane IRQST |
| --- | --- | --- | --- |
| slow→fast→slow, pełne 0…8 | 1240 | 754 | 2128 |
| fast→slow→fast, pełne 0…8 | 6151 | 2164 | 4976 |
| Każdy kierunek, odstęp 0 | 0 | 0 | 0 |

Spadek pełnych liczb jest dokładnie równy usuniętym błędom zerowego
odstępu; liczby błędnych przypadków dla odstępu 1…8 pozostają bez zmian. Kolumny są
niezależne, opisują przypadki z co najmniej jedną różnicą i nie sumują się
na liczbę błędnych wejść. Okno 512 cykli nie obejmuje wszystkich pełnych
wolnych okresów wysokiego bajtu. Nie jest to dowód pełnych utworów,
analogowego PCM, wszystkich IRQ ani gotowości pięciu rodzin.

<span style="color: red;">błąd 2026-12-11 — szybki powrót z upływem co
najmniej jednego cyklu nadal wymaga naprawy propagacji borrow/reload,
próbek filtrów i wybranych IRQST.</span> Pozostają także znany konflikt
STIMER/filtru 2 po zmianie zegara i szeroka diagnostyka łączenia par
210 804/1 560 000. Szeroki test pojedynczych zmian zegara nadal daje
0/1 560 000 i nie jest dowodem poprawności pozostałych kombinacji.

Nowa próba rzeczywistych komend VGM jest w `tests/test_atari8_vgm.c`
i standardowej bramce VGM. `tests/test_atari8_pokey_clock_undo.c` jest
obowiązkową częścią bramki
`tests/run_atari8_pokey_clock_tests.sh`, już wywoływanej przez RMT.
`tests/probe_atari8_pokey_clock_return_reference.c --zero-delay` jest
trybem ścisłym zielonego podzbioru. `--diagnostic` nadal raportuje całość,
a `--strict` dla pełnego 0…8 nadal kończy się błędem zgodności, nie PASS.
C012294 i muzyka są dostarczane osobno; nie dołączono ich do produktu.
Logi: `/tmp/sauti-clock-undo-final-*.log`,
`/tmp/sauti-clock-undo-corpus.{log,json}`, `/tmp/sauti-clock-undo-acid-final.log`,
`/tmp/sauti-clock-undo-full-asan.log`, `/tmp/sauti-clock-undo-final-vgm-input.log`,
`/tmp/sauti-clock-return-reference-identity.log`,
`/tmp/sauti-clock-undo-wide-{clock,join}.log` i `/tmp/sauti-clock-undo-pending-filter.log`.
Manifest: `/tmp/sauti-clock-undo-inputs.json`; początkowa migawka przed
rozszerzeniem samego testu VGM: `/tmp/sauti-clock-undo-initial-inputs.json`.
Równoległy Opus pozostaje poza etapem.


### RMT/SAP/POKEY: powrót zegara po upływie cykli (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — zachowanie oczekujących borrow/reload podczas powrotu zegara już połączonej pary; dawna macierz powrotów 0…8 ma zero różnic. Pełny cel pięciu rodzin pozostaje w toku.</span>

Poprawka dotyczy konwersji reprezentacji licznika w `convert_linked_clock`.
Uwzględnia przeładowanie, które już zamaskowało wolny impuls, oczekujące
wyjście niskiego licznika, terminalne wysokie borrow i wartości AUDF pobrane
w przedostatnim cyklu. Powrót do wolnego zegara przenosi istniejący termin
zdarzenia zamiast go zgubić lub rozpocząć ponownie. Zachowuje także wcześniejsze
próbkowanie filtru 2, gdy terminalne wyjście ma nastąpić za cztery cykle.
Odróżnia natywne wolne carry od carry zachowanego przez wcześniejszy zapis;
ich terminy waveform/reload mają różny wzajemny odstęp. Osobne borrow i
zmiany routingu nadal podlegają własnej obsłudze. Nie dodano pól, alokacji,
nowego profilu ani mechanicznej konwersji C na NASM; rozmiar stanu nie rośnie
ponownie względem poprzedniego etapu.

| Kontrola | Wynik / zakres |
| --- | --- |
| Obowiązkowe golden profiles | 4096 konfiguracji PAL/NTSC, obie pary/kierunki i dzielniki, AUDF 0/1, osiem faz, odstęp 1…8. Odciski z osobnego C012294 obejmują cztery wyjścia, oba zatrzaski, wybrane IRQST i ważony poziom cyfrowy na każdym z 512 cykli. Wejścia i długości wynikają z rejestrów, bez wstrzykiwania liczników. |
| Dawna pełna macierz 0…8 | Po 328 320 przypadków na kierunek, 336 199 680 cykli łącznie; raw=0, filtr=0, wybrane IRQST=0 w obu kierunkach. Nie zmniejszono dawnego zakresu. |
| Rozszerzone odstępy | Ścisły `--extended`: 0…8, 16, 27, 28, 29, 113, 114, 115 i 228; po 620 160 przypadków na kierunek, 635 043 840 cykli łącznie, zero wszystkich trzech kategorii. To wybrane granice dzielników, nie wszystkie możliwe sekwencje zapisów. |
| Długie wysokie liczniki | 96 konfiguracji, 349 131 840 cykli; AUDF low 0/255, high 7/255, obie pary/kierunki/dzielniki i odstęp 1/4/8, pure-tone. Wejściowo wyznaczone okna obejmują początkowy ogon i co najmniej dwa kolejne przeładowania wysokiego licznika. Cztery wyjścia, oba zatrzaski i wybrane IRQST — zero różnic. |
| Zachowanie wcześniejszych przebiegów | Dwa testy preservation po 2000 przypadków, 131 425 408 i 233 996 320 cykli waveform, drugi ze zmianami AUDF — PASS. Szeroki test pojedynczej zmiany zegara nadal 0/1 560 000. |
| Rzeczywiste RMT | Te same 59 prefiksów po 1 773 447 cykli PAL, ręczne wyrównanie 3/30: 59 zerowych wektorów różnic przed i po. Porównanie dotyczy cyfrowego POKEY przy zapisach natywnego playera, nie niezależności całego sterowania RMT ani analogowego PCM. |
| Oryginalny Acid | Osiem prób AcidSAP/Acid800 po 228 faz PAL/NTSC — PASS pod ASan/UBSan/LSan; WSYNC, VCOUNT, CPU, timer IRQ, granularity, fast IRQST, slow Init i fast dispatch. |
| Kontrole ujemne | Stary rdzeń i cztery kompilujące się mutacje pomijające maskowany impuls, zachowanie wysokiego borrow, zakres opóźnionego low albo próbkę filtru zawodzą w nowym golden teście. |
| Integracja | Pełne bramki RMT, SAP, LZSS POKEY, VGM POKEY i MPT NASM/portable — PASS pod ASan/UBSan/LSan. Skupiona bramka referencyjna POKEY także PASS, w tym pełne strict 0…8, rozszerzone 17 odstępów i długie wysokie liczniki. Wejścia produktu/testów/wzorca pozostały niezmienione podczas pomiarów. |

Powyższe wyniki zastępują jako bieżący stan historyczne liczby błędów
powrotów 0…8 z dwóch wcześniejszych etapów. Nie są dowodem dowolnych
przeplatanych zapisów AUDF/STIMER/routingu, całych podutworów ani analogowego
PCM. Domyślne profile dekoderów i ich API pozostają bez zmian.

<span style="color: red;">błąd 2026-12-11 — osobna diagnostyka STIMER
po zmianie zegara nadal różni filtr 2 po +5 cyklach (pre=1117, AUDF=0/0).
Szeroka diagnostyka łączenia par nadal daje 210 804/1 560 000 różniących
się cykli waveform.</span> Oba wyniki ponownie zmierzono na obecnym kodzie;
nie są zaliczane przez diagnostyczny kod wyjścia zero. Pozostają także
serial/two-tone, odbiór całych nagrań/podutworów i pełna publiczna integracja
MD1/MD2. ASAP pozostaje wzorcem formatów/playerów; jego uproszczone granice
POKEY nie zastępują osobnych porównań z C012294.

Nowy obowiązkowy `tests/test_atari8_pokey_clock_return.c` jest w bramce
`tests/run_atari8_pokey_clock_tests.sh`. Opcjonalny oracle z
`RMT_POKEY_REFERENCE_DIR` wykonuje teraz pełny ścisły `--strict`, zamiast
samego `--zero-delay`. `RMT_POKEY_LONG_RETURN=1` dodaje `--extended` oraz
`tests/probe_atari8_pokey_clock_return_tail_reference.c`. Źródeł C012294
ani muzyki nie dołączono do produktu.

Dowody: `/tmp/sauti-running-return-final-*.log`,
`/tmp/sauti-running-return-corpus.{log,json}`, `/tmp/sauti-running-return-acid.log`,
`/tmp/sauti-running-return-preservation.log`,
`/tmp/sauti-running-return-wide-{clock,join}.log`,
`/tmp/sauti-running-return-pending-filter.log` oraz
`/tmp/sauti-running-return-negative-*.log`.
Początkowy manifest niezmienionych wejść produktu/testów/wzorca:
`/tmp/sauti-running-return-inputs.json`. Równoległy Opus pozostaje poza etapem.


### RMT/SAP/POKEY: STIMER po zmianie zegara a filtr 2 (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — zawężona poprawka filtru wdrożona i końcowe bramki v2 przeszły; osobne błędy IRQ pozostają otwarte.</span>

Zachowane wysokie zdarzenie po slow→fast mogło po STIMER uruchamiać
spóźnioną, drugą próbkę filtru 2. Jego waveform pozostaje ważny, ale
reset blokuje nowy borrow zegara filtru. Warunek w obsłudze
`unjoin_delayed_high` nie tworzy teraz takiej próbki podczas trwającego
STIMER, o ile po strobowaniu nie zaszła zmiana routingu pary. Zdarzenie
zachowane przy łączeniu/rozdzielaniu pary podczas resetu nadal tworzy
swoją próbkę; wcześniejsza zatwierdzona próbka zachowuje własny termin.
Nie zmieniono struktury stanu, API ani profili domyślnych.
Znany przypadek pre=1117, AUDF=0/0 nie różni już filtru po +5;
całe jego okno 128 cykli jest zgodne z C012294.

Nowa niezależna macierz `probe_atari8_pokey_clock_stimer_reference`
zapisuje STIMER po zmianie wyłącznie bitu zegara już połączonej pary.
Obejmuje obie pary/kierunki/dzielniki, osiem zniekształceń, low AUDF
0/1/7/31/255, high 0/1, 114 faz i odstępy 0…8. Każdy z 656 640
przypadków wykonuje 512 cykli, niezależnie od pierwszej różnicy.
Porównanie przed/po: raw 0→0, filtr 144→0, wybrane IRQST 224→224.
Porównano także wektor kategorii każdego przypadku: zero nowych błędów
kategorii, 144 całkowicie naprawione przypadki. Wyniki optymalizowane;
nie są jeszcze zaliczeniem trwającej bramki z sanitizerami.

<span style="color: red;">błąd 2026-12-11 — 224 przypadki IRQST po
fast→slow i późnym STIMER pozostają otwarte. Pierwszy: para 1/2,
dzielnik 28, mode=0, AUDF=0/0, pre=1079, odstęp 6, cykl +10.</span>
Szeroka diagnostyka łączenia par i inne ograniczenia poprzedniego etapu
pozostają otwarte; ta zmiana nie dowodzi pełnej obsługi AUDCTL/STIMER.

`--strict` wymaga zgodności wszystkich trzech kategorii i nadal zawodzi.
`--diagnostic` raportuje wszystkie. Jawny `--waveform-filter-test`
sprawdza tylko raw i oba zatrzaski, drukując IRQ jako diagnostykę;
nie należy jego PASS interpretować jako poprawnych IRQ.
`RMT_POKEY_CLOCK_STIMER_REFERENCE=1` w opcjonalnej zewnętrznej bramce
POKEY uruchamia właśnie ten jawnie ograniczony test.

Obowiązkowy `test_atari8_pokey_clock_stimer.c` obejmuje 2304 konfiguracje
PAL/NTSC dla slow→fast, obu par/dzielników, AUDF 0/1, ośmiu faz i STIMER
po 0…8 cyklach. Niezależne odciski C012294 sprawdzają każdy z 512 cykli:
cztery wyjścia, oba zatrzaski, wybrane IRQST i ważony poziom cyfrowy.
Test przechodzi; kompilująca się wersja ze starym rdzeniem zawodzi.
Szeroki oracle nadal mierzy także przeciwny kierunek i otwarte IRQ.

Dowody: `/tmp/sauti-clock-stimer-{before,after}.{log,flags}`,
`/tmp/sauti-clock-stimer-comparison.json`, `/tmp/sauti-clock-stimer-negative.log`.
Manifest: `/tmp/sauti-clock-stimer-inputs.json`. Końcowe logi bramek:
`/tmp/sauti-clock-stimer-final-*.log` (obecnie w toku).
Źródeł C012294 ani muzyki nie dołączono do produktu. Równoległy Opus
pozostaje poza etapem; nie dodano nowej rodziny formatów.


Badanie kolejnego kroku: osobny prototyp poza źródłami produktu anuluje
IRQ na końcowym takcie STIMER także wtedy, gdy timer zdążył przejść na
wolny zegar. Optymalizowana pełna macierz powyżej ma na nim zero różnic
raw/filtr/IRQ; osobne powtórzenie bez przełączenia zegara także ma zero.
Przeszły istniejące próby pending mode, repeated STIMER, independent slow
filter, pending linked borrow i slow-divider/STIMER. Nowe 1152 odciski
PAL/NTSC dla AUDF=0/0, pre=1076…1083 i odstępów 0…8 wykrywają błąd
produkcyjnych IRQ i przechodzą na prototypie. Wcześniejsza próba odcisków
przy fazach wokół końca wolnego okresu nie wykrywała tego błędu i nie jest
dowodem jego naprawy. Prototyp wymaga jeszcze końcowej integracji i pełnych
bramek; stan czerwonej pozycji produkcyjnych IRQ powyżej pozostaje aktualny.
Dowody badania: `/tmp/sauti-clock-stimer-irq-{prototype,existing,wide,no-switch}.log`,
`/tmp/sauti-clock-stimer-irq-target-unit-before.log`.
Manifest: `/tmp/sauti-clock-stimer-irq-prototype-inputs.json`;
ścisłe porównanie wszystkich 656 640 przypadków oraz 1152 nowych odcisków przeszło także pod ASan/UBSan/LSan. Osobna optymalizowana macierz 656 640 przypadków z niezależnymi timerami, bez zmiany zegara, również ma zero różnic raw/filtr/wybrane IRQ. Końcowy manifest prototypu: `/tmp/sauti-clock-stimer-irq-prototype-final-inputs.json`. Osiem oryginalnych prób AcidSAP/Acid800 po 228 faz PAL/NTSC także przeszło na prototypie pod ASan/UBSan/LSan (`/tmp/sauti-clock-stimer-irq-acid.log`). Wciąż nie jest to wdrożona poprawka produktu ani pełna regresja pięciu rodzin na prototypie.


Korekta zakresu przed zatwierdzeniem: pełna bramka RMT zatrzymała pierwszą
wersję na `test_deferred_filter_mode_changes`, linia 762. Ta wersja była
zbyt szeroka: blokowała także próbkę zdarzenia zachowanego przez łączenie
pary podczas STIMER. Istniejącego testu nie zmieniono ani nie wyłączono.
Warunek produkcyjny wykorzystuje teraz istniejące `stimer_pair_mode_change[1]`,
aby zachować tę odrębną ścieżkę. Pełny test jednostkowy POKEY i nowe 2304
odciski przechodzą na zawężonej wersji; ponowna regresja pięciu rodzin i
macierz referencyjna są uruchomione. Żaden wcześniejszy PASS pięciu rodzin
nie jest traktowany jako walidacja tej nowej wersji. Logi i manifest v1
pozostają historyczne. Nowy manifest: `/tmp/sauti-clock-stimer-v2-inputs.json`,
logi: `/tmp/sauti-clock-stimer-v2-*.log`.

Badany prototyp IRQ i jego dotychczasowe dowody dotyczą pierwszej wersji
warunku filtru. Przed integracją trzeba przenieść wyłącznie poprawkę IRQ
na aktualny kod, zachować korektę routingu i powtórzyć jej właściwe testy.


Na zawężonej wersji v2 przeszły także niezależne próby pending mode
3840/1920 oraz joined pending reload 196 752/221 120 przypadków.
Log: `/tmp/sauti-clock-stimer-v2-routing.log`.
Prototyp IRQ przeniesiono na v2 bez usuwania korekty routingu; 1152 nowych
odcisków i pełny jednostkowy test POKEY przechodzą. Ścisła macierz pod
sanitizerami jest ponownie uruchomiona, nie zaliczamy jej z wyprzedzeniem.
Prototyp nadal pozostaje poza produkcją. Manifest:
`/tmp/sauti-clock-stimer-v2-irq-inputs.json`; logi:
`/tmp/sauti-clock-stimer-v2-irq-{unit,core,reference}.log`.


Końcowa weryfikacja v2: pełne RMT, SAP, LZSS POKEY, VGM POKEY oraz MPT
NASM/portable przeszły pod ASan/UBSan/LSan na niezmienionych wejściach.
Macierz STIMER 656 640 przypadków / 336 199 680 cykli także przeszła
jawny waveform/filter gate pod sanitizerami: oba kierunki raw=0 i filtr=0;
wybrane IRQ nadal 0/224, a nie zaliczone jako poprawne. Ponownie przeszło
osiem oryginalnych prób AcidSAP/Acid800 po 228 faz PAL/NTSC.
Nowe 2304 golden profiles oraz istniejący test, który odrzucił v1,
są w pełnym RMT. Logi v1 i wcześniej opisane oczekiwanie na v2 są historią,
nie bieżącym wynikiem. Nie ponawiano na v2 59 rzeczywistych prefiksów;
wcześniejszy wynik tej próby dotyczy v1. Nie rozszerzamy go na całe utwory.

Przeniesiony na v2, nadal prywatny prototyp IRQ zakończył ścisłą macierz
656 640 przypadków pod ASan/UBSan/LSan z zerem wszystkich trzech kategorii
(`/tmp/sauti-clock-stimer-v2-irq-reference.log`). Nie jest to jeszcze
walidacja pięciu rodzin z poprawką IRQ. Następny etap musi wdrożyć wyłącznie
jej różnicę i przeprowadzić właściwe bramki, zachowując korektę filtru v2.
Końcowy manifest tego etapu z dokumentacją:
`/tmp/sauti-clock-stimer-v2-final-inputs.json`.


### RMT/SAP/POKEY: anulowanie IRQ STIMER po przejściu na wolny zegar (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — poprawka IRQ wdrożona, pełna macierz STIMER oraz końcowe bramki pięciu rodzin przeszły.</span>

Końcowy takt resetu STIMER anuluje IRQ niezależnie od aktualnego źródła
zegara timera. Dawny warunek wymagał nadal szybkiego zegara, więc po
fast→slow zdarzenie waveform zachowane na granicy resetu mogło błędnie
ustawić nowe IRQ. Usunięto wyłącznie to wymaganie. Odrębny profil
`experimental_slow_irq` pozostaje w swojej wcześniejszej gałęzi;
nie zmieniono wyboru profili, publicznego ABI, stanu ani waveform.
Korekta filtru i routingu z `696a2880` pozostaje zachowana.

Nowy obowiązkowy `test_atari8_pokey_clock_stimer_irq.c` ma 1152
konfiguracje PAL/NTSC: obie pary/kierunki i dzielniki, AUDF=0/0,
preambuły 1076…1083 i STIMER po 0…8 cyklach. Odciski z osobnego C012294
obejmują na każdym z 512 cykli cztery wyjścia, oba zatrzaski, wybrane
IRQST i ważony poziom cyfrowy, bez wstrzykiwania natywnych liczników.
Wersja ze starym rdzeniem kompiluje się i wykrywalnie zawodzi; nowa
przechodzi. To celowe fazy wykrywające dawny błąd, nie zastąpienie szerokiej
macierzy; wcześniejsze odciski wokół końca wolnego okresu go nie wykrywały.

Opcja `RMT_POKEY_CLOCK_STIMER_REFERENCE=1` uruchamia teraz `--strict`,
zamiast jawnie ograniczonego `--waveform-filter-test`. Całe 656 640
przypadków musi mieć zero różnic raw, obu filtrów i wybranych IRQST.
Tryby diagnostyczne pozostają dostępne do badania przyszłych błędów;
nie osłabiono oczekiwań i nie usunięto z macierzy dawnych 224 przypadków.
Na dokładnie zgodnym z produkcją prototypie macierz przeszła już pod
ASan/UBSan/LSan; po integracji jest powtarzana razem z bramkami rodzin.
Nie traktujemy wcześniejszego prototypu jako pełnego odbioru produktu.

Brak nowego jądra obliczeniowego: to korekta warunku sterowania w C,
bez mechanicznego przepisywania działającego C na NASM. Cel pięciu rodzin
pozostaje aktywny: szeroka diagnostyka łączenia par, całe nagrania i
podutwory, serial/two-tone, analogowy PCM oraz pełne publiczne MD1/MD2
nadal wymagają dalszej pracy. Żadna nowa rodzina nie została dodana.

Manifest wejść: `/tmp/sauti-clock-stimer-irq-final-inputs.json`.
Logi: `/tmp/sauti-clock-stimer-irq-final-{rmt,sap,lzss,vgm,mpt-nasm,mpt-portable,reference}.log`.
Kontrola ujemna: `/tmp/sauti-clock-stimer-irq-final-negative.log`.
Wyniki trwających bramek nie są zaliczone przed zakończeniem.
Równoległy Opus pozostaje poza zmianą.


Końcowy wynik tego etapu: pełne RMT, SAP, LZSS POKEY, VGM POKEY oraz
MPT NASM/portable przeszły pod ASan/UBSan/LSan na niezmienionych wejściach.
Ścisła macierz STIMER 656 640 przypadków / 336 199 680 cykli ma w obu
kierunkach raw=0, filtr=0 i wybrane IRQST=0; wszystkie dawne 224 przypadki
IRQ pozostają w sprawdzanym zakresie i są zgodne. Nowe 1152 odciski są
obowiązkową częścią RMT. Osiem oryginalnych prób AcidSAP/Acid800 po 228
faz PAL/NTSC także przeszło z sanitizerami. Wcześniejsze wzmianki o bramkach
w toku i o produkcyjnych 224 błędach IRQ są historyczne, zastąpione tym
wynikiem. Nie rozszerzamy go na dowolne przeplatane sekwencje zapisów.

Szeroki test pojedynczych zmian zegara nadal ma 0/1 560 000 różnic
waveform. Szeroka diagnostyka łączenia par nadal ma 210 804/1 560 000;
nie została naprawiona ani zaliczona przez kod wyjścia diagnostyki.
Oba wyniki ponownie zmierzono na produkcyjnej poprawce IRQ. Nie ponawiano
w tym etapie 59 prefiksów RMT ani nie przeprowadzono odbioru całych nagrań
lub analogowego PCM. Pozostałe ograniczenia celu pięciu rodzin pozostają
aktualne. Nie zmieniono równoległego Opus.

Dodatkowe logi: `/tmp/sauti-clock-stimer-irq-final-acid.log`,
`/tmp/sauti-clock-stimer-irq-final-wide-{clock,join}.log`.
Końcowy snapshot z dokumentacją:
`/tmp/sauti-clock-stimer-irq-final-validated-inputs.json`.

### SAP/RMT/POKEY: zachowanie końcowego borrow przy rozłączeniu wolnej pary (2026-12-12)

<span style="color: #006A4E;">wykonane 2026-12-12 — poprawka, niezależne pomiary i bramki pięciu rodzin zweryfikowane.</span>

Z szerokiej diagnostyki powtarzanych zapisów AUDCTL wyodrębniono
przykład redukujący się do jednego rozłączenia pary. Rejestrowy INIT,
STIMER i odczekanie fazy wystarczają do odtworzenia; nie trzeba wstrzykiwać
liczników. Na ostatnim takcie propagacji niski borrow przeszedł już etap
przeładowania pary. Rozłączenie musi zachować jego zaplanowane zawinięcie
8-bitowego licznika, zamiast zastąpić je niezależnym reloadem z AUDF.
Wcześniejsze takty nadal mogą dostać reload pary — rozszerzenie korekty
na całe okno 1–4 taktów powodowało nowe rozbieżności i zostało odrzucone.

Korekta jest w `relink_slow_timers`, korzysta z istniejącego stanu
`unjoin_wrap_low`, zachowuje dotychczasowe warunki stabilnej fazy i nie
zmienia reprezentacji ani publicznego ABI. To warunek sterowania w C;
nie dodano jądra obliczeniowego ani mechanicznej konwersji do asemblera.

Nowa obowiązkowa regresja `test_atari8_pokey_slow_unjoin.c` używa
odcisków osobnego C012294: 13 profili powtórzonych w PAL/NTSC,
16 096 taktów po rozłączeniu, cztery surowe wyjścia, oba zatrzaski
filtrów i ważony poziom cyfrowy. Stary rdzeń kompiluje się i wykrywalnie
zawodzi w tej regresji. Opcjonalny
`probe_atari8_pokey_slow_unjoin_reference.c --regression` porównuje te
sygnały na każdym takcie, w tym zgodny prefiks. Obie kontrole przeszły
z ASan/UBSan/LSan; przebieg IRQ nie jest zaliczany przez te odciski.

Szeroka nowa macierz jest **diagnostyką**, nie zieloną bramką:

| Pomiar | Przed → po, stan 2026-12-12 |
| --- | --- |
| Zgodne prefiksy, potem rozłączenie | 21 888 przypadków i 89 038 560 taktów po zapisie; obie pary, dzielniki 28/114, osiem trybów, AUDF low 0/1/7/31/255, high 0/1, po 114 faz. |
| Przypadki z różnicą raw | 212 → 199. |
| Przypadki z różnicą filtru | 159 → 127. |
| Przypadki z różnicą wybranych IRQST | 304 → 304; nadal otwarte. |
| Takty z różnicą raw | 82 736 → 69 356. |
| Takty z różnicą filtru | 58 044 → 48 484. |
| Takty z różnicą IRQST | 11 040 → 11 040. |
| Kontrola każdego porównanego taktu | Zero nowych różnic raw, filtrów i wybranych IRQST; usunięto odpowiednio 13 380 i 9560 rozbieżnych taktów waveform/filtrów. |
| Niezgodny prefiks przed samym rozłączeniem | Nadal 128 konfiguracji drugiej pary; różnice zatrzasków filtrów. Nie są włączane do liczby post-switch i nie są zaliczane. |

`--diagnostic` wypisuje każdą niezgodną konfigurację, pierwsze takty
trzech rodzajów rozjazdu i osobne błędy prefiksu. `--strict` tej samej
macierzy ma kończyć się niepowodzeniem, dopóki którakolwiek różnica
pozostaje. Nie usuwa się sąsiednich faz, aby zaliczyć zakres poprawki.
`--golden` wypisuje odciski wyłącznie z niezależnego wzorca.

W runnerze `tests/run_atari8_pokey_clock_tests.sh` nowy test jest
obowiązkowy; ustawienie `RMT_POKEY_REFERENCE_DIR` dodaje porównanie
bezpośrednie, a `RMT_POKEY_SLOW_UNJOIN_DIAGNOSTIC=1` także szeroką
diagnostykę. C012294 pozostaje lokalnym narzędziem testowym poza produktem.
Ta macierz i starsze 210 804/1 560 000 rozjazdów przy powtarzanych zmianach
AUDCTL są różnymi eksperymentami; wyniku jednego nie podstawia się za drugi.
Ponowiony pomiar starszego eksperymentu na bieżącym rdzeniu daje
182 540/1 560 000 rozjazdów waveform; zastępuje historyczny wynik
210 804 z poprzedniego etapu, ale pozostaje diagnostyką, nie odbiorem.
Jego ścisły wariant zmian samego zegara nadal ma 0/1 560 000.
Logi: `build/slow-unjoin-audit/legacy-wide-{join,clock}.log`.

Materiały: `build/slow-unjoin-audit/per-clock-comparison.json`,
`/tmp/sauti-slow-unjoin-{regression,wide-before,wide-after,negative}.log`.
Pomiar optymalizowany i pomiar po poprawce pod sanitizerami dają te same
liczby. Logi końcowych bramek są uzupełniane po zakończeniu procesów.
Pełna obsługa IRQ, filtry drugiej pary, dowolne sekwencje zapisów,
analogowy PCM, całe nagrania oraz publiczne MD1/MD2 nadal pozostają
poza odbiorem. Cel pięciu rodzin jest nadal aktywny; równoległy Opus
pozostaje poza zmianą.

Końcowy wynik 2026-12-12: RMT, SAP, LZSS POKEY i VGM POKEY przeszły
pełne samowystarczalne bramki; MPT/MPD/MD1/MD2 przeszło oddzielnie
w NASM i portable. Wszystko pod ASan/UBSan/LSan. Uruchomienie zbiorcze
miało kod 2 wyłącznie przez limit zapisu kompilatora MPT w `/tmp`;
powtórzona bramka MPT z `TMPDIR` w `build/slow-unjoin-audit/tmp`
zakończyła się kodem 0 w obu wariantach. Wcześniejszy błąd LSan pod
sandboxowym ptrace także był środowiskowy; odbiory wykonano poza nim.
Nie zaliczono nieukończonych uruchomień jako PASS.

Skupiona bramka `run_atari8_pokey_clock_tests.sh` z lokalnym C012294
zakończyła się kodem 0. Obejmuje także dotychczasowe impulsy, STIMER,
terminalną propagację, uchwycone AUDF oraz ścisły powrót zegara w obu
kierunkach. Opcji rozszerzonego długiego powrotu ani osobnej szerokiej
macierzy clock→STIMER nie włączano w tym etapie. Nowe `--strict` szerokiej
macierzy rozłączeń zweryfikowano osobno: wymagany kod 1, nie pozorny sukces.
Wszystkie 369 zamrożonych wejść źródeł, testów i wzorca pozostało
niezmienionych podczas końcowych kontroli. Manifest i logi:
`build/slow-unjoin-audit/inputs.json`, `focused-reference.log`,
`mpt-{nasm,portable}.log`; zbiorczy log pozostałych rodzin:
`/tmp/sauti-slow-unjoin-family-verified.log` (także skopiowany do katalogu
materiałów). Jest to odbiór tej korekty, nie pełne ukończenie pięciu rodzin.


### SAP/RMT/POKEY: propagacja wysokiego licznika i IRQ po rozłączeniu wolnej pary (2026-12-12)

Korekta `relink_slow_timers` dotyczy rozłączenia pary podczas już
rozpoczętego borrow niskiego licznika. Rozłączenie gubi jego dalsze
przeniesienie do wysokiego licznika. Wysoki licznik nie może ponownie
policzyć starego impulsu źródła. Na ostatnim takcie propagacji trzeba
natomiast zachować już wykonane zmniejszenie wysokiego licznika albo
jego terminalne zdarzenie z czterotaktowym opóźnieniem IRQ/wyjścia.
Wykorzystano istniejące `borrow_skip_slow` i `unjoin_delayed_high`, bez
nowych pól, alokacji, ABI ani mechanicznej konwersji C do asemblera.
To wspólny rdzeń pięciu rozwijanych rodzin, w tym SAP i RMT.

Obowiązkowy `test_atari8_pokey_slow_unjoin.c` zachowuje dotychczasowe
13 profili i dodaje po trzy sąsiednie fazy dla dzielników 28 i 114.
Odciski wyliczono ponownie wyłącznie z lokalnego C012294: obejmują
cztery wyjścia, oba zatrzaski filtrów, ważony poziom cyfrowy oraz
IRQST bitów 0/1 po każdym takcie. Łącznie 19 profili × PAL/NTSC,
38 przypadków, 23 092 takty po rozłączeniu. Opcjonalny wzorzec
`--regression` wymaga teraz także zgodności wybranych IRQ, zamiast
jedynie raportować je diagnostycznie. Kontrola negatywna ze źródłem
rdzenia z `1ebb78c9` kompiluje się i odrzuca pierwszy nowy przypadek.

Szerokie `--strict` porównuje obie pary, osiem dystorsji, oba wolne
zegary, pięć niskich AUDF i dwa wysokie AUDF. W 21 888 przypadkach,
które osiągają zgodny prefiks, oraz 89 038 560 taktach po rozłączeniu
uzyskano 0 rozbieżności raw/filter/wybranego IRQ. Poprzednio było
199/127/304 przypadków z rozbieżnościami. Nadal 128 konfiguracji
odpada wcześniej z powodu rozbieżności prefiksu filtrów drugiej pary;
`--strict` prawidłowo kończy się kodem 1. Nie usunięto ich z macierzy
ani nie zaliczono całej macierzy jako PASS.

Materiały lokalne: `build/slow-unjoin-irq-audit/strict.log`,
`goldens.txt`, `before.c` oraz binarny test `negative`.
Zakres nie obejmuje dowolnych kolejnych zapisów STIMER/AUDF/IRQEN,
pełnej zgodności analogowego PCM ani ukończenia publicznych MD1/MD2.
Pozostałe ograniczenia pięciu rodzin nadal obowiązują. Historycznych
diagnostyk wielokrotnych zmian AUDCTL ani szerokiego clock→STIMER nie
uruchamiano ponownie w tym etapie. Cel nie jest ukończony. Równoległe
zmiany Opus pozostają poza tym etapem.


Odbiór zakończony: samowystarczalne bramki RMT, SAP, LZSS POKEY,
VGM POKEY oraz MPT/MPD/MD1/MD2 (oddzielnie NASM i portable) zakończyły
się kodem 0 pod ASan/UBSan/LSan. Skupiona bramka POKEY z lokalnym
C012294 również zakończyła się kodem 0, w tym dotychczasowe impulsy,
filtry, STIMER, terminalna propagacja, uchwycone AUDF i ścisły powrót
zegara. Nie włączano opcji długiego powrotu ani szerokiego clock→STIMER.
Pierwsze próby RMT/skupionej bramki pod sandboxowym ptrace odrzucił
LSan; pełne powtórki wykonano poza ptrace, z włączonym wykrywaniem
wycieków. Nie zaliczono tych nieudanych prób jako PASS.

Logi: `build/slow-unjoin-irq-audit/{rmt-verified,sap,lzss,vgm,mpt-nasm,mpt-portable,focused-verified}.log`.
Wszystkie 356 zamrożonych wejść Atari i lokalnego wzorca pozostało
niezmienionych podczas końcowych kontroli (`inputs.json`). Negatywna
kontrola ma kod 1 (`negative.log`), podobnie jak celowo nieprzechodząca
szeroka macierz z 128 błędami prefiksu (`strict.log`). Są to dwa różne
wyniki: pierwszy potwierdza wykrywanie usuniętego błędu, drugi dokumentuje
nadal niepełną zgodność poza odebranym zakresem.


### SAP/RMT/POKEY: filtry wolnej pary 3–4 i pełne prefiksy rozłączeń (2026-12-12)

W poprzednim etapie pozostawało 128 konfiguracji z błędem prefiksu.
Pierwszy rozjazd dla AUDF3=AUDF4=0 to filtr 1 na takcie 248 po
ustabilizowanym Init/STIMER: C012294 już próbkuje kanał 1, Sauti dopiero
na takcie 251. Samo wyjście kanału 3 zmienia się zgodnie w obu modelach
na takcie 249. Niski licznik wolnej pary 3–4 nadal zegaruje filtr 1
bezpośrednio; powiązanie liczników nie uzasadnia późniejszej próbki.

`direct_filter_timing` rozróżnia teraz oba zegary filtrów. Dla niskiego
wolnego licznika dopuszcza próbkę sprzed wyjścia również w parze.
Zmiana samego parowania wolnych liczników zachowuje historię tego
zegara. Szybka para i wysoki zegar zachowują oddzielne drogi propagacji.
Po usunięciu błędów prefiksu ujawniło się 80 rozbieżnych przebiegów po
rozłączeniu. Zatwierdzony wysoki borrow musi próbkować filtr 2 jeden
takt przed swoim wyjściem; użyto istniejących `slow_filter_capture`
i `filter_unjoin_early`, aby zachować tę próbkę i nie powtórzyć jej
po zdarzeniu wyjściowym. Brak nowych pól stanu, ABI i alokacji.

Obowiązkowa regresja zachowuje 19 wcześniejszych profili, dodaje 42
dla drugiej pary (wszystkie dystorsje, oba dzielniki, sąsiednie fazy,
także wysoki AUDF i niski AUDF=255). Odciski z C012294 obejmują teraz
cały działający prefiks, nie tylko końcowy stan po rozłączeniu.
Łącznie: 61 profili × PAL/NTSC, 122 przebiegi, 409 184 takty prefiksu
oraz 128 532 po rozłączeniu. Cztery wyjścia, oba zatrzaski i ważony
poziom cyfrowy są haszowane w obu częściach; wybrane IRQST po rozłączeniu.
Negatywna kontrola z rdzeniem `828e3b88` odrzuca pierwszy przypadek
drugiej pary (indeks 19). Stary jednostkowy `test_linked_filter` miał
oczekiwanie późnej próbki; zastąpiono je rejestrowym Init/STIMER oraz
sprawdzoną niezależnie granicą 79/80 taktów, bez osłabiania asercji.
Opcjonalne filtry w macierzy linked-STIMER włączają teraz oba filtry
także dla pary 3–4, zamiast sprawdzać tam tylko filtr 2.

Pełna dotychczasowa szeroka macierz `--strict` kończy się kodem 0:
36 480 przypadków, 173 564 544 takty po rozłączeniu, 0 rozbieżności
raw/filter/wybranego IRQ i 0 błędów prefiksu. Nie wykluczono wcześniej
niezgodnych konfiguracji. Wzrost względem 21 888 przypadków wynika z tego,
że wszystkie prefiksy pozwalają już dotrzeć do właściwego pomiaru.
Jest to odbiór tej macierzy, a nie dowolnych sekwencji zapisów czy
pełnego modelu analogowego.

Zgodnie ze wskazówką użytkownika przejrzano również lokalne ASAP:
`/home/marek/Sauti-tools/atari8/asap`, rewizja
`466f96690aefeb09e51706b793f62a16f87644f0`. `pokey.fu` opisuje oddzielne
zegary kanałów 3/4, filtrację przy ich zdarzeniach i przeładowanie niskiej
połówki przy wysokim zdarzeniu. Przy AUDCTL nadal zawiera `TODO: TickCycles`;
ten model nie zastępuje niezależnego pomiaru propagacji takt po takcie.
Nie importowano jego kodu do produktu. Wykonano porównanie RMT ze
sterownikiem 6502 ASAP w opakowaniu SAP: 72 układy stereo filtr/bas,
1728 zgodnych wierszy rejestrów. Sam analizator wejść RMT w lokalnym ASAP
odrzuca część syntetycznych prędkości 3/4; pierwsza próba tym torem
nie jest zaliczana jako PASS. Powtórka używa istniejącego
`--reference-sap`, sterownika wygenerowanego przez ASAP i jawnego
FASTPLAY dla każdej prędkości. Ten wynik potwierdza rejestry sterownika,
nie bitową zgodność PCM.

Materiały: `build/slow-filter-audit/{strict-final,negative,legacy-filter,asap-stereo-sap}.log`,
`goldens.txt`, `inputs.json`. Zewnętrzny wzorzec nie jest dołączany do
produktu. `ATARI8_POKEY_CLOCK_OUT` pozwala uruchomić skupioną bramkę
w osobnym katalogu, bez nadpisywania wyników równoległej bramki RMT.
Pozostałe ograniczenia pięciu rodzin, w tym publiczne MD1/MD2, pełne
nagrania i analogowy PCM, nadal obowiązują. Nie dodano nowej rodziny
ani nie naruszono równoległego Opus.


Dodatkowa diagnostyka SAP/ASAP: ten sam syntetyczny stereo SAP-B
wyrenderowano przez Sauti (`--experimental-stimer`, domyślne mieszanie
nieliniowe) i ASAP w 48 kHz przez 2 s. Oba wyniki mają dokładnie
96 000 ramek stereo; Sauti wykonało 100 wywołań playera, bez pominiętych
terminów ani powrotów legacy VBI. RMS Sauti/ASAP: L 9018,37/9526,18
(−0,476 dB), R 9018,37/9529,09 (−0,478 dB). Korelacje obwiedni 100 ms
wynoszą odpowiednio 0,744409 i 0,742210; brak próbek na krańcach skali.
To pojedynczy, symetryczny sygnał testowy, bez dowodu separacji kanałów,
bitowej zgodności ani wierności całych nagrań. Wynik i skróty PCM:
`build/slow-filter-audit/sap-asap-pcm.log`; polecenia renderowania i
liczniki wykonania: `sap-asap-{native,reference}.log`.


Końcowy odbiór etapu: samowystarczalne bramki RMT, SAP, LZSS POKEY,
VGM POKEY oraz MPT/MPD/MD1/MD2 (NASM i portable) zakończyły się kodem 0
pod ASan/UBSan/LSan. Pełna skupiona bramka z lokalnym C012294 także ma
kod 0, w tym rozszerzony linked-STIMER z oboma filtrami i dotychczasowe
ścisłe powroty zegara w obu kierunkach. Opcji długiego powrotu ani
szerokiego clock→STIMER nie włączano. Szerokie rozłączenia potwierdzono
oddzielnie w zoptymalizowanym `--strict`, bez osłabiania jego kryteriów.
Pierwszy RMT (`rmt.log`) miał kod 1 przez dawne oczekiwanie jednostkowe;
pełna powtórka po niezależnej kalibracji (`rmt-verified.log`) ma kod 0.
Nie zaliczono pierwszej próby jako PASS.

Logi: `build/slow-filter-audit/{rmt-verified,sap,lzss,vgm,mpt-nasm,mpt-portable,focused}.log`.
Po końcowym odbiorze wszystkie 361 zamrożonych wejść Atari oraz wzorców
C012294/ASAP pozostało niezmienionych (`inputs.json`). To odbiór korekty
filtrów, nie zakończenie celu pełnej obsługi pięciu rodzin.

## 2026-12-15 — pełne czasy RMT wobec ASAP, także utwory pojedyncze

Rozszerzono `probe_atari8_rmt_all_subsongs.py` o `--include-single`,
`--report-json` i postęp. Raport zapisuje SHA-256 modułów, narzędzi i skryptów,
linie startowe, żądane długości oraz wynik każdego porównania. Brak faktycznych
porównań jest teraz błędem; dawniej korpus zawierający wyłącznie pojedyncze
utwory mógł zakończyć się sukcesem przy zerowej liczbie sprawdzonych wpisów.
Samodzielny test bramki obejmuje różnicę dopiero w ostatniej migawce,
brak TIME, pusty zakres oraz odrzucenie przez jeden lub oba odtwarzacze.
Konwersja ASAP jest sprawdzana również wtedy, gdy enumeracja Sauti zawodzi.

| Zakres lokalnego pomiaru | Wynik |
|---|---|
| Wejście | 1534 moduły RMT odzyskane przez zewnętrzny `asapconv` z lokalnego ASMA; bez dodawania muzyki lub playerów do repozytorium. |
| Pełne zadeklarowane czasy TIME | 1528 modułów, 1927 utworów/podutworów, **9 708 684 zgodne migawki rejestrów**, zero błędów odtwarzania i różnic rejestrów; w tym 1405 utworów pojedynczych i 522 wpisy z 123 modułów wieloutworowych. |
| Enumeracja Sauti | Trzy nierozstrzygnięte moduły: `At_Arion_Line_Title`, `Perplexity`, `Pang_Ingame_4`. |
| Różna liczba wpisów | `Flatfish` i `Firstie`: Sauti 2, ASAP 1. |
| Odrzucony wzorzec | Wyodrębniony `Dimos_Quest_Ingame` odrzucają oba narzędzia; nie zaliczono go jako zgodnego ani jako porównywalnego błędu odtwarzania Sauti. |

Wzorzec: lokalny ASAP, źródła w rewizji
`466f96690aefeb09e51706b793f62a16f87644f0`, standardowy player RMT.
Szeroki pomiar obejmował dotychczasową kolejność sprawdzania referencji.
Po rozdzieleniu klasyfikacji ponownie sprawdzono sześć nierozstrzygniętych
modułów oraz cały pojedynczy utwór kontrolny (8920 zgodnych migawek).
`--strict-discovery` prawidłowo zwróciło błąd z powodu sześciu braków;
nie jest to pełne zaliczenie korpusu. Zmiana klasyfikacji nie zmieniła dekodera
ani sposobu porównywania rejestrów.

Lokalne raporty: `build/asap-full-song-audit/report.json`, `extraction.json`,
`classification.json`, manifest `inputs.json` i zachowany skrypt szerokiego
pomiaru `probe-measurement.py`. Długości przeliczono z TIME na pełne obrazy
PAL/NTSC, z zaokrągleniem w górę. Są to migawki dziewięciu rejestrów na chip
na granicach obrazu, także przy szybszych wywołaniach playera. Nie obejmują
wszystkich zapisów pomiędzy migawkami, oryginalnych zmodyfikowanych playerów,
PCM ani sprzętowego końca utworu. ASAP pozostaje zewnętrznym wzorcem
rozwojowym. Kod produkcyjny pięciu rodzin nie został w tym etapie zmieniony.

Opcjonalna bramka pełnych czasów (wymaga lokalnych narzędzi i korpusu):

```sh
RMT_ASAPSCAN=/sciezka/asap/asapscan \
RMT_REFERENCE_CORPUS=/sciezka/korpus-rmt \
RMT_REFERENCE_FULL_DURATION=1 make test-atari8-rmt
```

Włącza również utwory pojedyncze, ścisłą kontrolę wykrywania wpisów i raport
`build/rmt-regression/asap-subsongs.json`. Zestaw ze znanymi sześcioma brakami
ma zakończyć się błędem, zachowując wyniki poprawnych porównań.

Samodzielna regresja RMT na tym etapie przeszła w całości z ASan/UBSan
oraz wykrywaniem wycieków (`rmt-regression.log`): POKEY, PCM, parser,
sekwencer, strumień, transakcyjny seek, adapter i testy diagnostyczne.
Po końcowym rozdzieleniu klasyfikacji ponownie przeszedł test samej bramki;
sprawdzono składnię skryptu uruchomieniowego. Nie powtarzano bramek pozostałych
czterech rodzin, ponieważ ich kod i wspólny rdzeń nie uległy zmianie.

## 2026-12-15 — przyrostowy odczyt skompresowanego LZSS POKEY

W domyślnym rejestrze dostępny jest jawnie wybierany kodek
`lzss-pokey-stream-experimental`. Obsługuje te same profile `lzss8/12/16`
i wersje `current/legacy`, co wariant z pełną walidacją przy otwarciu.
Dekoder strumieniowy używa wyłącznie `host.read`; nie wywołuje `map`,
nie kopiuje całego wejścia i nie tworzy rozwiniętego obrazu rejestrów.
Wspólne ABI, algorytm tokenów `atari8_lzss16.c` i renderer SAP R nie zmieniły się.

Nowa warstwa `atari8_lzss_pull` utrzymuje okno **21 bajtów**: ramka potrzebuje
najwyżej dziewięciu dwubajtowych tokenów i dwóch bajtów flag, a jeden rzeczywisty
bajt wyprzedzenia odróżnia granicę porcji danych od EOF. Bufor nie jest
uzupełniany fikcyjnym bajtem. Pozostaje historia 9×256 B oraz stały stan
rendererów. W pomiarze x86-64 adapter zajmował jeden blok **4536 B**, bez
kolejnych alokacji podczas read/seek/reset. Osobno SDK utrzymuje swój stały
bufor czytnika 16 KiB i prefiks sondowania do 16 KiB przy otwarciu.

Samo otwarcie adaptera pobiera najwyżej 31 B (nagłówek i okno). Zwykłe
`maktabasauti_decoder_open` nadal pobiera prefiks sondowania SDK; ten istniejący
warunek rozruchu dotyczy również nowego kodeka. `WOULD_BLOCK` podczas read
zachowuje odebrane bajty, historię i poprawnie wydane PCM; klient uwzględnia
również niezerowy `frames_read` zwrócony z tym statusem. Otwarcie nie jest
wznawialnym uchwytem: po błędzie obowiązuje ogólny kontrakt SDK, w tym
nieokreślona pozycja wejścia i brak jego przejęcia.

Opcje profilu/zegara pozostają obowiązkowe. Działają `lzss.fastplay`,
`sample_rate` / `lzss.sample_rate`, `lzss.frame_limit` (domyślnie 30000,
nie więcej niż 1000000), `lzss.frames`, `lzss.seek_limit_seconds` (600)
i `loop=on|off`. Limit wejścia wynosi 8 MiB; pojedynczy bajt próby rozróżnia
EOF od przekroczenia limitu. Bez `lzss.frames` metadane zwracają
`UNKNOWN_LENGTH`. Dokładna zadeklarowana liczba ramek jest weryfikowana
podczas odczytu i umożliwia obsługę ogonów `-e`; nie zastępuje walidacji danych.
Błąd formatu/I/O/limitu może wystąpić po poprawnym prefiksie PCM i pozostaje
błędem, nie sztucznym EOF.

Seek/reset i powtarzanie wymagają przewijalnego wejścia. Seek odtwarza dane
prywatnie, a przy błędzie cofa czytnik do zapamiętanej pozycji i zachowuje
stary stan audio. Jeśli cofnięcie samego czytnika zawiedzie, zgłaszany jest
lepki `E_IO`, aby nie odtwarzać z niezgodnej pozycji. Po błędzie seek innym niż
`OUT_OF_RANGE/INVALID_ARGUMENT/NOT_SEEKABLE` wspólne SDK wymaga ponownego
udanego seek/reset przed wznowieniem read; test obejmuje retry po
`E_WOULD_BLOCK`. Pętla odtwarza identyczny początek; seek przez wielokrotne
okrążenia wykorzystuje resztę z długości poznanej przy pierwszym EOF.

| Odbiór | Wynik |
|---|---|
| Profile i PCM | 36 konfiguracji: 3 profile × 2 wersje × PAL/NTSC × 8/48/192 kHz; identyczne PCM z SAP R, EOF, seek/reset, nieudany seek, pętla i seek w pętli; osobno dokładna długość i zbyt krótka/długa deklaracja. |
| Rzeczywisty odczyt przyrostowy | 41472 B skompresowanego wejścia / 4096 ramek rejestrów / 2106 ramek PCM; otwarcie adaptera po 31 B, 8289 chwilowych przerw, bez mapowania i dalszych alokacji. |
| Źródła i błędy I/O | Odczyty po jednym bajcie, nieznana długość, źródło nieprzewijalne, odmowa alokacji, zachowanie prefiksu po błędzie; rollback po I/O i WOULD_BLOCK oraz jawne zatrzymanie po błędzie odtworzenia pozycji. |
| Pełne SDK / domyślny rejestr | Przewijalne i nieprzewijalne źródło >16 KiB; otwarcie przed końcem źródła, PCM/tell podczas kolejnych WOULD_BLOCK, EOF/close, seek przez okno czytnika i retry po zablokowanym seek. |
| Format wobec kompresora | 300 zewnętrznych porównań z `lzss-sap`: 6 profili/wariantów, pięć długości i pięć wzorców, z `-e` i bez; 64140 ramek rejestrów, identyczne dla pełnego bufora i pull po jednym bajcie z chwilowymi przerwami. |
| Granice i błędne dane | 24576 krótkich wejść różnicowych z limitem 16 ramek i porcjami 1–21 B; zgodne wyniki z dotychczasowym dekoderem. Także limity bajtów, nadmiarowy wynik callbacka, kopiowanie snapshotu i sticky EOF/error. |
| Próba negatywna | Wariant odczytujący tylko 20 B został odrzucony na poprawnej ramce z dziewięcioma kopiami; wersja odbierana z rzeczywistym bajtem wyprzedzenia przechodzi ten przypadek. |

Cała samodzielna bramka LZSS, dotychczasowy buforowany adapter i nowy test
w głównym domyślnym rejestrze przeszły z ASan/UBSan i wykrywaniem wycieków.
Nie powtarzano bramek pozostałych rodzin: ich wykonawcy i wspólne POKEY/PCM
pozostały bez zmian. Porównanie PCM z SAP R potwierdza transport i czasowanie
tego samego renderera, nie analogową zgodność fizycznego układu.

Zewnętrzny kompresor: `https://github.com/dmsc/lzss-sap`, rewizja
`64d3542163a52899c1f4d3a23185f3f5395b7e92`; pozostaje narzędziem testowym poza
produktem. Lokalne dowody: `build/lzss-stream-audit/accepted.log`,
`main-accepted.log`, `negative-window.log`, manifest 142 niezmienionych wejść
w `inputs.json` i wersje narzędzi w `tools.json`.

```sh
LZSS_SAP_ENCODER=/katalog/lzss-sap/bin/lzss make test-atari8-lzss
make test-maktabasauti-lzss-stream
```

Wybór przez API: `params.codec="lzss-pokey-stream-experimental"`,
`lzss.profile=lzss16`, `lzss.clock=pal` (analogicznie pozostałe profile/zegary).
Wariant `lzss-pokey-experimental` nadal zapewnia pełną wstępną walidację,
własną kopię wejścia i dokładną długość wyliczoną przy otwarciu.

## 2026-12-15 — zarezerwowane polecenia VGM POKEY

Parser i odtwarzacz pomijają teraz 74 kody z zakresów zarezerwowanych przez
[specyfikację VGM 1.71](https://raw.githubusercontent.com/vgmrips/vgmplay-legacy/8262c68570d65bf2f41aee11b833552c388d149a/VGMPlay/vgmspec171.txt):
`32..3E` (1 bajt argumentu), `40..4E` (2), `C9..CF` i `D7..DF` (3),
`E2..FF` (4). Dla przyjmowanych wersji 1.61/1.70/1.71 rozmiary te są
jednoznaczne; starszy wariant rozmiaru `40..4E` nie dotyczy przyjmowanych plików.

Argumenty są nieinterpretowane, również gdy zawierają `66`, `BB`, `61` lub
`FF`. Pominięcie nie wystawia zapisu rejestru ani pauzy. Najpierw sprawdzana
jest pełna długość argumentu; ucięty argument daje `BAD_FORMAT`. Punkt pętli
musi nadal wskazywać początek polecenia, a nie argument. Polecenia te liczą
się do limitu parsowania i rozwiniętej pętli skończonej. Pozostałe polecenia
niezdefiniowane oraz znane operacje nieobsługiwanych chipów nadal mają
wynik `UNSUPPORTED`.

| Odbiór | Wynik |
|---|---|
| Wszystkie kody / wersje | 222 przypadki (74 × 3 wersje), 633 ucięcia argumentów; bajty sterujące w argumentach, prawidłowy punkt pętli, odrzucenie punktów wewnątrz argumentów i limitu poleceń pętli. |
| Neutralność odtwarzania | 144 konfiguracje / 76620 ramek PCM: trzy wersje, mono/dual, dwa zegary, 8/44,1/48/192 kHz, brak powtórzeń, skończona i nieskończona pętla. Identyczne PCM, pełny stan POKEY, ticki i cykle wobec ręcznej wersji bez zarezerwowanych poleceń; także seek/reset. |
| Publiczny adapter | Każdy z 74 kodów: własny obraz wejścia, PCM, skończone powtórzenia, EOF, seek i reset. Testy przeszły także w głównym domyślnym rejestrze. |
| VGZ | Sześć dodatkowych przypadków mono/dual: gzip na poziomach 0/6 oraz połączone człony gzip rozdzielone wewnątrz dwubajtowego argumentu. Łącznie 138 dodatnich wektorów gzip i 13 ujemnych w dotychczasowej bramce. |
| Kontrola negatywna | Wariant pomijający argument o jeden bajt za krótko został odrzucony przez nową próbę zgodności. |

Cała bramka VGM/VGZ przeszła z NASM i portable, z ASan/UBSan i wykrywaniem
wycieków. Przeszedł też `make test-maktabasauti-vgm` z tymi sanitizerami.
Do testów dodano tablicę zakresów z dokumentu, niezależną od klasyfikatora
w kodzie; testy PCM porównują plik z dodatkowymi poleceniami z plikiem
zawierającym tylko dotychczasowe operacje. Jest to dowód zgodności transportu
poleceń i zachowania wspólnego renderera, nie pomiar sprzętowego POKEY.
Wspólne POKEY/PCM i pozostałe cztery rodziny nie zmieniły się; ich bramek
nie powtarzano. Testy nie rozszerzają zakresu na inne wersje lub chipy VGM.

Dowody lokalne: `build/vgm-reserved-audit/accepted-{0,1}.log`,
`main-accepted.log`, `negative-length.log`; manifest 144 niezmienionych wejść
w `inputs.json`, przypięty dokument i SHA-256 w `reference.json`.
Zmiana dotyczy wewnętrznego dekodera VGM; wspólne ABI pozostaje bez zmian.

```sh
ATARI8_VGM_OUT=build/vgm-odbior-0 PORTABLE=0 make test-atari8-vgm
ATARI8_VGM_OUT=build/vgm-odbior-1 PORTABLE=1 make test-atari8-vgm
make test-maktabasauti-vgm
```

## SAP-B/C: głośnik GTIA według zachowania ASAP — 2026-12-15

<span style="color: #006A4E;">wykonane — włączenie istniejącego toru GTIA
w SAP-B/C, 2026-12-15</span>. Pełna zgodność pięciu rodzin pozostaje w toku.

Przegląd lokalnego ASAP (`466f96690aefeb09e51706b793f62a16f87644f0`,
[`PokeHardware` w asap.fu](https://github.com/pfusik/asap/blob/466f96690aefeb09e51706b793f62a16f87644f0/asap.fu))
wykazał, że jego głośnik CONSOL działa niezależnie od typu wykonywalnego
SAP. Sauti aktualizował zatrzask w B/C, ale mieszał go tylko w ciągłym
profilu D/S. Teraz istniejący tor i liczniki zapisów/zboczy obejmują również
B/C. Bit 3 jest aktywny w stanie niskim, a lustra `$D01F + 32*n` zachowują
się tak samo. Nowy poziom zaczyna działać po cyklu magistrali zapisu.

Nie zmieniono wzmocnienia: liniowo jest to 8 z 60 jednostek, a w torze
nieliniowym 8738 z 65535, dodane po krzywej POKEY i ograniczone do pełnej
skali. Jest to nadal przybliżony model, bez kalibracji analogowej. Zmiana
nie wprowadza COVOX ani nowej rodziny formatów, nie zmienia ABI i nie
zawiera kodu ASAP. Zwykła maszyna bez profilu SAP zachowuje poprzednie
zachowanie; D/S korzystają z tego samego dotychczasowego toru.

| Odbiór | Faktyczny zakres |
|---|---|
| Magistrala i miks | 96 konfiguracji, 172800 zegarów: profile zwykły/SAP host/ciągły/oba, PAL/NTSC, mono/stereo, miks liniowy/nieliniowy i POKEY o sumie 0/30/60. Niezależnie całkowany poziom, cykl zapisu na starym poziomie, lustra, pozostałe bity i nasycenie. |
| Strumień SAP | 64 konfiguracje B/C × mono/stereo × PAL/NTSC × przełączanie bitu 3/kontrola ciszy × 8/44,1/48/192 kHz. Pełne 80 ms, dokładny EOF, DEFSONG 1, pięć pozycji seek i reset porównane z liniowym odtworzeniem. |
| Publiczny adapter | 16 konfiguracji przy 48 kHz: dźwięk/cisza, oba kanały, własność obrazu wejściowego, EOF i pięć dokładnych pozycji seek. |
| Niezależny ASAP | Te same 16 syntetycznych SAP, każdy po 3840 ramek przy 48 kHz w obu rendererach. Dodatnie pliki mają dźwięk wyłącznie z GTIA, kontrole pozostają ciche, stereo jest identyczne w obu kanałach. To test aktywności i routingu, **nie bitowa zgodność PCM, amplitudy lub fazy z ASAP**. |
| Kontrola negatywna | Nowy test odrzucił poprzednią implementację maszyny, która nie mieszała GTIA w B/C. |

Przeszła pełna bramka SAP z ASan/UBSan/LeakSanitizer: CPU/IRQ/NMI,
maszyna, B/C/D/S/R, 200 równoległych sesji w 10 wątkach, adapter,
replay zapisów i porównanie RMT–SAP PCM. Rozszerzony test miksu także
przeszedł z tymi sanitizerami. Przeszedł również test adaptera w głównym
domyślnym rejestrze z ASan/UBSan/LeakSanitizer (`main-accepted.log`).
Wspólne jądro POKEY, integrator PCM i zegary
pozostały bez zmian; pozostałych pełnych bramek rodzin nie powtarzano.

Dowody lokalne: `build/sap-gtia-audit/accepted.log`,
`focused-accepted.log`, `reference/report.json`, `negative.log`;
manifest wejść i przypiętego ASAP w `inputs.json` i `tools.json`.
Opcjonalne porównanie z ASAP można odtworzyć bez dołączania jego kodu:

```sh
SAP_ASAPCONV=/sciezka/do/asapconv sh tests/run_atari8_sap_tests.sh
```

## RMT: niezależne mapy wejść ASAP i pełny korpus — 2026-12-15

<span style="color: #006A4E;">wykonane — rozszerzenie bramki referencyjnej
oraz klasyfikacja rozbieżności, 2026-12-15</span>. Dekoder i pełna obsługa
pięciu rodzin pozostają w toku; ten etap nie zmienia kodu odtwarzania.

Dotychczasowa bramka pomijała porównanie odtwarzania, jeśli Sauti nie
potrafił wyliczyć wszystkich wejść albo zwracał inną liczbę niż ASAP.
Opcja `--asap-entry-map` odczytuje teraz mapę startów z dwóch sprawdzonych
postaci INIT emitowanych przez ASAP: bezpośredniego `LDA #start` oraz
indeksowania tablicy pozycji. Sprawdza wersję i niezmienność obrazu RMT,
adresy INIT/PLAYER, instrukcje wrappera, długość mapy oraz brak nakładania
segmentów na obraz i INIT. Nieznana postać jest błędem wzorca. Nie wykonuje
kodu w narzędziu analizującym mapę i nie stanowi mechanizmu zastępczego w
dekoderze. ASAP pozostaje zewnętrznym narzędziem testowym.

Pełnoczasowa bramka `RMT_REFERENCE_FULL_DURATION=1` włącza ten tryb.
Błędy wykrywania są zachowywane w raporcie i nadal powodują niepowodzenie
`--strict-discovery`, mimo niezależnego sprawdzenia odtwarzania. Kontrolowana
jest również różna kolejność startów przy takiej samej liczbie podutworów.

| Odbiór | Wynik i ograniczenie |
|---|---|
| Cały dostępny korpus | 1534 pliki wejściowe; ASAP przyjął 1533. Porównano wszystkie 1938 jego podutworów przez pełne TIME: **9739879 identycznych zestawów rejestrów**, bez błędów odtwarzania i bez różnic map przy zgodnych licznikach. |
| Wcześniej pomijane przypadki | Pięć modułów, 11 podutworów i 31195 zestawów rejestrów więcej niż w poprzednim pomiarze. `Perplexity`: wejścia 0/53/61/64/67/74/138, wszystkie zgodne przez TIME. Pozostałe: `At_Arion_Line_Title`, `Flatfish`, `Firstie`, `Pang_Ingame_4`, wejście 0. |
| Wykrywanie pozostaje otwarte | Pełna enumeracja nadal zawodzi dla `At_Arion_Line_Title`, `Perplexity` i `Pang_Ingame_4`. `Flatfish` i `Firstie`: Sauti podaje dwa wejścia, ASAP jedno. `Dimos_Quest_Ingame` odrzucają oba narzędzia. Bramka strict kończy się kodem 1, zgodnie z oczekiwaniem. |
| Oryginalny player a metadane | W ASAP `ParseRmtSong` może zakończyć analizę metadanych przy zerowym wskaźniku tracka. To nie jest równoważne z zachowaniem odtwarzacza. 12 własnych syntetycznych przypadków mono/stereo: Sauti zachowuje drugie wejście z zerowym trackiem na początku, oryginalny player później aktywuje instrument, a metadane ASAP podają tylko jeden podutwór. Wszystkie 768 dodatkowych zestawów rejestrów są identyczne; razem z dotychczasową próbą zerowych tracków 3840. |
| Rzeczywisty kontrprzykład | `Firstie`, wejście 38: 300 identycznych zestawów rejestrów w Sauti i oryginalnym playerze uruchomionym z jawnym startem; w 108 zestawach niezerowe bity głośności AUDC. Samego licznika ASAP nie można użyć do usunięcia tego wejścia. Dla `Flatfish`, wejście 26, zgodne 300 zestawów ma zerową głośność; nie dowodzi to ciszy całego wejścia. |
| Kontrole bramki | 58 przypadków poprawnych i błędnych wrapperów, obrazów, obcięć i nakładania segmentów. Osobne kontrole błędu ostatniej ramki, nieznanej mapy, innej kolejności, różnych liczników i błędu enumeracji potwierdzają, że szersze porównanie nie zamienia tych problemów w zaliczenie strict. |

Źródło zachowania: ASAP `466f96690aefeb09e51706b793f62a16f87644f0`,
[`ParseRmtSong` / `ParseRmt` w asapinfo.fu](https://github.com/pfusik/asap/blob/466f96690aefeb09e51706b793f62a16f87644f0/asapinfo.fu).
Dowód dotyczy logicznych rejestrów standardowego playera w granicach TIME;
nie dowodzi identycznego PCM, sprzętowego czasowania zapisów, seek ani
zachowania po TIME. Nowe próby natywne przeszły z ASan/UBSan/LeakSanitizer,
a 35 plików źródłowych/nagłówków zależności narzędzia RMT zachowało hashe
z poprzedniego pomiaru. Pełnych bramek pozostałych rodzin nie powtarzano:
kod odtwarzania, wspólne POKEY/PCM oraz ABI pozostają bez zmian.

Dowody lokalne: `build/rmt-discovery-audit/corpus-report.json`, `corpus.log`,
`full-report.json` (problemowe pliki i kontrola), `extra-entries.json`,
`native-unit.log`, `null-tracks.log`, `gate-tests.log`, `native-inputs.json`
i `tools.json`. Stan wykrywania należy poprawiać na podstawie zachowania
oryginalnego playera i własnych testów, a nie samej zgodności z metadanymi
ASAP. W szczególności nie zatwierdzono usuwania dodatkowego wejścia Firstie.

```sh
python3 tests/probe_atari8_rmt_all_subsongs.py CORPUS ASAPSCAN NATIVE_DUMP NATIVE_LIST \
  --include-single --full-duration --asap-entry-map --strict-discovery \
  --report-json raport.json
```

## MD1: pełny stan flag jako podstawa obrazu stosu — 2026-12-15

<span style="color: #006A4E;">wykonane — pełny binarny P samplera MD1,
2026-12-15</span>. Wykonawca zachowuje teraz I/V/U poza używanymi N/Z/C;
wcześniejsze aktualizacje flag usuwały te bity. Jest to niezbędne do
odtworzenia bajtów zapisywanych przez PHP w wrapperze PLAY. Zimny profil
D8/D15 ma P=$24/$25; niepoprawny stan binarny jest odrzucany atomowo.

Na każdym torze NASM/portable przeszły 122880 wektorów pełnego P względem
oryginalnych instrukcji ASAP, ponad 9,1 mln instrukcji ciągłego samplera,
306 konfiguracji callbacków z 2386438 identycznymi ramkami PCM oraz
regresja prywatnego strumienia, reset/seek, STOP/TRACK0 i limitów.
`barymag.md1`/D15 zgadza się przez kontrolowane 1000 PLAY / 962762 ramki
PCM; test nie obejmuje naturalnego końca całego utworu. Oba tory przeszły
z ASan/UBSan/LeakSanitizer. Kontrola kasująca I/V w LSR została odrzucona.

Pełny zakres, profil i dowody: [plan rodziny MPT](MPT_COMPLETENESS_PLAN.md#md1-pełny-binarny-rejestr-p-przed-własnym-obrazem-stosu--2026-12-15).
Własny stos, rezydentna pamięć i publiczny adapter MD1 nadal wymagają pracy.
Wspólne POKEY/PCM, CPU, jądra ASM i ABI nie zmieniły się w tym etapie.

## MD1: własny stos samplera i PLAY — 2026-12-15

<span style="color: #006A4E;">wykonane — własna strona stosu MD1 i jej
integracja ze strumieniem, 2026-12-15</span>. Model przechowuje 256 bajtów
oraz SP, obejmuje INIT, K1/J7/J5 i zachowane ślady wrappera/PLAY.
Odczyty gościa mogą korzystać z własnego stosu; reset i seek odtwarzają
jego stan. Wymagany prywatny `wrapper_address` jest walidowany. Aktualizacja
samplera, audio, PLAY, strony zerowej i stosu zatwierdza się wspólnie.

Na każdym torze NASM/portable porównano całe strony i SP po ponad 21 mln
granic instrukcji/callbacków w trzech grupach, 233472 wymuszone odczyty
samplera z własnego stosu i 1024 konfiguracje wszystkich akcji/trybów PLAY.
Dwa adresy wrappera i dodatkowe relokacje playera sprawdzają fizyczne bajty
powrotów. PCM/reset/seek/EOF nadal przechodzą; regresja MD2 obejmuje też
jego publiczny adapter. Odbiór z ASan/UBSan/LeakSanitizer, z wykrytą kontrolą
błędnego PHP. Wzorzec to oryginalny program ASAP na CPU Sauti; pomiary nie
stanowią dowodu analogowej zgodności ze sprzętem.

[Zakres i dowody rodziny MPT](MPT_COMPLETENESS_PLAN.md#md1-własna-strona-stosu-wrapper-i-odczyty-gościa--2026-12-15).
Pamięć rezydentna i publiczny adapter MD1 nadal są otwarte. Wspólne
CPU/POKEY/PCM i ABI pozostają bez zmian.

## MD1: pamięć rezydentna drivera — 2026-12-15

<span style="color: #006A4E;">wykonane — jawny własny obraz rezydentny
MD1, 2026-12-15</span>. Wspólna projekcja MPT 2.4 obsługuje MD1/MD2,
a osobne reguły MD1 obejmują cztery instrumenty, właściciela próbki,
patche D8/D15 i pola zmieniane przez sampler. Odczyty gościa korzystają
z własnej kopii obrazu oraz bajtów jawnego wrappera. Reset/seek odtwarzają własne zasoby, a aktualizacje
pamięci, PLAY i PCM zatwierdzają się wspólnie. Nie zmieniono publicznego ABI.

Na każdym torze NASM/portable sprawdzono 2336 bajtów po INIT/PLAY w trzech
grupach oraz 2130432 wymuszone odczyty samplera ze wszystkich adresów.
1024 konfiguracje akcji/trybów i dodatkowe relokacje porównują cały obraz
z oryginalnym CPU. Przeszły PCM, własność zwalnianych zasobów, reset/seek,
EOF/limity, sanitizery oraz regresja MD2 i głównej biblioteki MPT/MPD.
W badanych prefiksach nie wystąpiły naturalne odczyty z rezydencji; ścieżkę
wejściową sprawdzają osobne wymuszone wektory. Wykryto też negatywną kontrolę
pomijającą operand aktualizowany przez PLAY także w MD1.

[Zakres i dowody](MPT_COMPLETENESS_PLAN.md#md1-własny-obraz-rezydentny-i-wspólna-projekcja-md1md2--2026-12-15).
Pozostałe RAM/I/O, publiczny MD1, pełny dispatcher i szerszy korpus wciąż
wymagają pracy; to nie zamyka celu pięciu rodzin.


## MD1: publiczny profil D8/D15 — 2026-12-15

<span style="color: #006A4E;">wykonane — publiczny adapter MD1 z jawnymi
zasobami, 2026-12-15</span>. `md1-experimental` udostępnia prywatny
odtwarzacz przez istniejący rejestr/SDK, z własnymi kopiami zasobów,
jawnym wyborem D8/D15, reset/seek i rozróżnieniem EOF od limitu PLAY.
Nie zmieniono istniejącego ABI ani wspólnych CPU/POKEY/PCM.

Na każdym backendzie NASM/portable publiczny tor porównano z oryginalnym
playerem MPT 2.4 z ASAP: 46 konfiguracji (357083 ramki) oraz 32 konfiguracje
z seedem RAM (321804 ramki), ponowny reset i ostatnia ramka po seek.
Rzeczywisty barymag.md1/D15 przeszedł prefiks 1000 PLAY/962762 ramki;
to nie pełne nagranie. Dodatkowo przeszły 24 konfiguracje adaptera,
alokacje/błędne opcje, główna biblioteka MPT/MPD, nagłówki C99/C++17,
relokacje NASM $0564/$0570 i sanitizery. Celowo błędny wybór D8 zamiast
D15 jest wykrywany przez PCM. Publiczne konfiguracje z seedem nie sięgają
naturalnie poza bank — nie deklarujemy pokrycia każdego odczytu RAM.

[Zakres i odtworzenie pomiarów](MPT_COMPLETENESS_PLAN.md#md1-publiczny-adapter-z-jawnymi-zasobami-d8d15--2026-12-15).
Następne kroki MD1 to pozostały RAM/I/O i pełny dispatcher oparty o ASAP.
RMT nadal wymaga naprawy trzech błędów natywnego odkrywania podutworów;
pełny test odkrywania pozostaje czerwony. SAP/COVOX i kalibracja miksera,
pozostałe ograniczenia VGM/LZSS oraz dowody szerszego korpusu pozostają
oddzielnymi zadaniami celu pięciu rodzin.


## RMT: jawne odzyskiwanie map podutworów — 2026-12-15

<span style="color: #006A4E;">wykonane — opt-in `rmt.subsong.lines=auto`
i weryfikacja map z ASAP, 2026-12-15</span>. Domyślna rygorystyczna
inspekcja i wybór poprawnego prefiksu pozostają bez zmian. Nie oznacza to
ukończenia wykrywania wszystkich podutworów ani celu pięciu rodzin.

### Przyczyna i zakres zmiany

Trzy błędy pełnego skanowania dotyczyły nieosiągalnych kandydatów w dalszych
bajtach segmentu. W At Arion Line Title po głównej sekwencji znajdują się
m.in. bajty kolejnego nagłówka RMT; Perplexity ma również późniejsze dobre
wejścia za błędnymi kandydatami; stereo Pang Ingame 4 zawiera dalsze dane
i zerowy ogon. Samo pomijanie błędnych wierszy dodawało Pang wejście 87.
Oryginalny player z ASAP dał dla niego 300 zgodnych snapshotów bez niezerowej
głośności; ten krótki pomiar sam nie wystarczał do uznania całego ogona
za cichy.

`atari8_rmt_subsongs_recover()` najpierw sprawdza ścieżkę kandydata w osobnej
mapie bitowej. Dopiero poprawna ścieżka zatwierdza wspólne visited/covered.
Błędny niezależny kandydat nie zasłania późniejszych wejść, także przy
nieosiowych nakładających się bajtach. Błędna pierwsza ścieżka nadal zwraca
błąd, bez publikacji częściowego wyniku. Granica heurystyki pozostaje taka
jak w starszym skanerze; jawne skoki są śledzone także poza nią.

Odzyskiwanie pomija również skończone ciche ogony. NULL w tablicy ścieżek
jest dowodem ciszy tylko przy znanym zimnym RAM poniżej $CB: moduł musi
zaczynać się od $00CB lub wyżej, a najwyżej 101 dwubajtowych zdarzeń musi
zmieścić się przed workspace. Skanowanie nadal idzie do kolejnych patternów;
późniejszy rzeczywisty dźwięk zachowuje cały kandydat. Dla 102 wierszy,
niskiego adresu ładowania i innych niepewnych przypadków pozostaje kandydat,
a nie zgadywana cisza. Istniejąca analiza noty i niezerowej głośności wymaga
ich w tym samym kanale. Moduł całkowicie cichy zachowuje pierwsze wejście.
To heurystyka numeracji; nie jest dowodem poprawnego wykonania wszystkich
patternów/instrumentów ani naturalnego końca utworu.

Publiczny adapter przyjmuje `rmt.subsong.lines=auto` niezależnie od wielkości
liter i zapisuje odzyskaną mapę podczas open, używając istniejącej tablicy
maksymalnie 256 wejść. `rmt.subsong=N`, count/known_count i start_line
odwołują się następnie do tej samej mapy, także po reset/seek. Tag
`rmt.subsong.discovery` zwraca **recovered**, odróżniając tę politykę od
jawnej listy. Auto nie łączy się z `rmt.start_line`; jawne listy linii oraz
starsze API strict/prefix pozostają dostępne. Wiele deklarowanych utworów
v2 nadal wymaga jawnego mapowania. Nie zmieniono ABI rejestru ani jąder
PCM/POKEY. Nowa kontrola struktury nie jest jądrem obliczeniowym do
mechanicznego przepisywania na asembler; nie dodano alokacji podczas read.

### Dowody i ograniczenia

Wzorzec: lokalny ASAP `466f96690aefeb09e51706b793f62a16f87644f0`,
`asapinfo.fu`/`asap.fu`, konwersja oryginalnym playerem i sprawdzane wrappery
INIT. Nowy tryb pozostaje niezależną implementacją w Sauti; nie używa map
ASAP jako danych sterujących produkcyjnym skanerem.

| Moduł | Rygorystyczny skan | Odzyskana mapa | Mapa ASAP |
| --- | --- | --- | --- |
| At Arion Line Title | błąd | 0 | 0 |
| Perplexity | błąd | 0,53,61,64,67,74,138 | 0,53,61,64,67,74,138 |
| Pang Ingame 4 | błąd | 0 | 0 |
| Flatfish | 0,26 | 0 | 0 |
| Firstie | 0,38 | 0,38 | 0 |
| Dimos Quest Ingame | błąd | 0 — tylko wynik heurystyki | odrzucony; brak dowodu zgodności odtwarzania |

Świeży przegląd 1534 plików: ASAP przyjął 1533, a 1532 mapy odzyskane były
identyczne ze sprawdzonymi wrapperami INIT. Pozostaje Firstie; jego dodatkowe
wejście 38 ma wcześniejszy dowód 300 zgodnych snapshotów oryginalnego playera,
w tym 108 z niezerową głośnością. Nie usunięto go dla zgodności z metadanymi.
Przegląd porównał także **pierwszy** snapshot każdego z 1938 wejść ASAP:
zero błędów odtwarzania i zero różnic map przy zgodnych liczbach wejść.
To kontrola map/INIT, nie ponowny pełny odbiór PCM całego korpusu.

Osobny podzbiór siedmiu problematycznych/porównawczych modułów przeszedł
pełne TIME ASAP dla sześciu przyjętych plików: 12 wejść, 40115 zgodnych
snapshotów rejestrów i zero błędów odtwarzania. Obie rygorystyczne bramki
kończą się **exit 1**, ponieważ raportują różnicę Firstie oraz odrzucony
Dimos Quest Ingame. Domyślna inspekcja nadal raportuje trzy stare błędy;
nowa funkcja rozwiązuje je w jawnie wybranym trybie odzyskiwania.

Nowa kontrola publicznego SDK porównała dziewięć wejść trzech naprawianych
plików z jawnym start_line: 36000 dokładnych ramek PCM przy 8 kHz, porcje
37 ramek, reset, seek, nieudany seek bez utraty pozycji i EOF po jawnych
500 ms. **To zadany limit czasu, nie naturalny koniec utworu**. Wzorzec
PCM tej kontroli współdzieli silnik audio Sauti; niezależnym dowodem pracy
oryginalnego playera jest osobne porównanie rejestrów z ASAP.

Unit obejmuje niezależne wejście za nakładającym się błędnym kandydatem,
atomowy błąd pierwszej ścieżki, mono/stereo, granicę 101/102 wierszy,
NULL poprzedzający dźwięk, publiczną mapę/tagi i reset/seek. Kopia kodu
celowo uznająca pierwszy NULL za ciszę całego podutworu została odrzucona
przez kontrolę późniejszego dźwięku (exit 1). Źródło produktu niezmienione.

Odtworzenie: `make test-atari8-rmt`. Opcjonalny skaner przyjmuje
`list-subsongs MODULE --recover`, a `probe_atari8_rmt_all_subsongs.py`
przyjmuje `--recover-discovery`; JSON jawnie zapisuje tę politykę.
Pełna bramka buduje też `build/rmt-regression/recovery-host`:
`recovery-host MODULE 0 53 61 64 67 74 138` sprawdza np. niezależnie
podaną mapę Perplexity. Nie zastępuje testu długości ani korpusu.

Materiały: `build/rmt-discovery-fix/corpus.{json,log}`, `full.{json,log}`,
`public-perplexity-accepted.log`, `public-arion.log`, `public-pang.log`,
`negative-null.log`, `Pang-extra-87.json`, `inputs.json` (163 wejścia)
i `tools.json`. Pełna regresja ASan/UBSan/LeakSanitizer przeszła bez błędów
(exit 0), łącznie z nowym adapterem i budową kontroli SDK; wynik zapisuje
`final-accepted.log`. Wcześniejszy przebieg `accepted.log` został
przerwany przez zmianę skryptu w trakcie pracy i nie jest pełnym PASS.


## SAP: COVOX D600 i tor PCM ze znakiem — 2026-12-15

<span style="color: #006A4E;">wykonane — COVOX dla SAP B/C/D/S,
2026-12-15</span>. Tag COVOX D600 włącza stereo, cztery zatrzaski z
zimnym środkiem 128 i odbicia całej strony D600. DAC 0/3 sumują się w lewo,
1/2 w prawo. Błędne/zdublowane tagi są odrzucane; inne adresy nie są
zgadywane. Odczyty zachowują backing image, odrębny od zatrzasków DAC.
Profile bez deklaracji i SAP-R zachowują dotychczasowe zachowanie.

Nowy integrator ze znakiem przyjmuje dodatnie/ujemne poziomy COVOX przed
filtrem DC i końcowym obcięciem S16. Nie obcina wcześniejszego szczytu
POKEY/GTIA, który ujemny COVOX może skompensować. Względny gain wynika z
modelu ASAP, a krzywa POKEY pozostaje własna; nie jest to kalibracja
analogowego sprzętu. Stare unsigned feedy PCM i ABI rejestru nie zmieniły
zachowania. Nowy stan maszyny kosztuje 32 B na badanej platformie, bez
nowych alokacji podczas read; rozmiar stanu PCM nie wzrósł.

Przeszły: niezależny model całkowania signed PCM (24 konfiguracje), bus/mix
(32), prywatne strumienie (128) i publiczny adapter (64). Sprawdzono cold
midpoint, wszystkie DAC/odbicia, kanały, stan po zniszczeniu wejścia,
reset/seek/nieudany seek i EOF według TIME. Wykrywane są mutanty zamieniające
routing i wprowadzające przedwczesne obcięcie sumy.

Zewnętrzny ASAP i Sauti odtworzyły 64 własne programy B/C/D/S. Zgadzały się
stereo bez tagu STEREO, cisza przy 128, aktywność, routing i identyczność
przebiegów par DAC w obrębie każdego renderera. **Nie deklarujemy równości
PCM między rendererami, zgodności fazy wszystkich zapisów ani zmierzonego
gainu.** Pozostają realny korpus COVOX, dokładniejsze czasowanie SAP/NTSC,
DMA i kalibracja analogowa. To kolejny etap SAP, nie ukończenie celu.

[Model, liczby i odtworzenie testów](../src/decoders/retro/atari8/README.md#sap-covox-d600-2026-12-15).
Wspólna bramka `make -j5 test-atari8-pokey-formats` z ASan, UBSan i
LeakSanitizer oraz SAP_ASAPCONV przeszła w całości (exit 0): RMT, SAP,
LZSS POKEY, VGM POKEY i rodzina MPT/MPD/MD1/MD2. Wynik zapisuje osobno
`build/sap-covox-audit/five-family.log`; nie zastępuje to pełnych dowodów
sprzętowych lub zgodności wszystkich rzeczywistych nagrań.


## SAP/COVOX: czasy zapisów instrukcji a ASAP — 2026-12-16

<span style="color: #006A4E;">wykonane — niezależna weryfikacja zapisów
COVOX na poziomie instrukcji, 2026-12-16</span>. Nie zmieniono kodu
produkcyjnego ani zakresu rodzin. Cały cel pozostaje otwarty.

Oryginalny CPU z zewnętrznego ASAP porównano z natywnym CPU/urządzeniem:
719712 przypadków, 51 postaci instrukcji, wszystkie 256 adresów strony D600,
przekroczenia stron, zawijanie wskaźnika ZP, dane graniczne i wejściowy carry.
Osobna macierz obejmuje wszystkie 114 faz wejścia dla czterech wybranych
adresów/DAC. Czas, adres i wartość każdego końcowego zapisu są zgodne;
porównano również końcowe PC/A/X/Y/SP i brak zmiany backing RAM.

ASAP emituje tylko końcowy zapis COVOX przy RMW, choć pośredni zapis POKEY
ma osobno zaimplementowany. Sauti zachowuje dwa zapisy NMOS: stary bajt na
cyklu final−1 i nowy na final. Macierz obejmuje 592704 takie przypadki:
1312416 zapisów natywnych wobec 719712 ASAP. Dodatkowo sprawdza aktualizację
obu sum DAC i oczekującego pola PCM w rzeczywistym slocie magistrali.
Wykryto mutanty pomijające pośredni zapis bez zmiany czasu oraz zmieniające
zatrzask przed zamiast po ticku. Nie dopasowano dekodera do uproszczenia
zewnętrznego wzorca.

To profil jednej instrukcji, **bez refreshu, przerwań, decimal ALU i pięciu
niestabilnych instrukcji store-high**. POKEY jest cichy, a urządzenie we
wzorcu jest obserwatorem zapisów; nie uruchamia renderera ani dispatchera
ASAP. Nie jest to dowód zgodności globalnej fazy SAP lub analogowego PCM.
W lokalnym ASMA znaleziono 6337 plików SAP i zero deklaracji COVOX, więc
nadal brakuje dowodu z rzeczywistych nagrań COVOX. To nie blokuje dalszych
prac nad pozostałymi warstwami ani rodzinami.

Pełna bramka SAP z nowym opcjonalnym wzorcem przeszła (exit 0) pod
ASan/UBSan/LeakSanitizer, w tym obiekt z oryginalnym CPU ASAP. Kod upstream
nie został dołączony do produktu. Odtworzenie:
`SAP_ASAP_SOURCE_DIR=/path/to/asap make test-atari8-sap`.
[Dokładny zakres macierzy i materiały](../src/decoders/retro/atari8/README.md#covox-instruction-local-write-timing-versus-asap-2026-12-16).

## VGM: rozszerzony nagłówek POKEY (2026-12-16)

<span style="color: #006A4E;">Zaimplementowano</span> zegar drugiego
POKEY i osobne głośności z nagłówka rozszerzonego VGM 1.70/1.71. To etap
rodziny VGM/VGZ w ramach obecnego celu pięciu rodzin. Ostatnie etapy SAP
(COVOX oraz niezależny wzorzec slotów zapisów CPU ASAP) i RMT (odzyskiwanie
map podutworów przez jawne `rmt.subsong.lines=auto`) opisano wyżej; ich
ograniczenia pozostają aktualne.

Parser rozgranicza nagłówek główny i rozszerzony, sprawdza względne offsety,
rozmiary i pełne listy. Obsługuje pierwszy pasujący wpis, ignoruje metadane
nieobecnych układów i odróżnia głośność absolutną od względnej Q8 z
zaokrągleniem. Dwa różne zegary/głośności otrzymują niezależne kursory
poleceń, POKEY i integratory PCM; końcowe ramki są przeplatane stereo.
Identyczne ustawienia zachowują poprzedni tor. Prywatny stan x86-64 rośnie
z 1264 do 1544 bajtów (+280), bez alokacji podczas odtwarzania i bez zmian
publicznego ABI. Nowy kod dotyczy parsowania/sterowania; wspólne jądra
obliczeniowe POKEY/PCM i assemblera nie zostały przepisane.

Testy obejmują 131072 kombinacje pełnego słowa głośności mono/dual,
maksymalne listy po 255 wpisów, przesunięcie nagłówka, puste listy,
duplikaty, flagi, błędne wskaźniki i brak publikacji częściowego wyniku.
Metadane ważnych obrazów są porównywane z oryginalnymi funkcjami zewnętrznego
libvgm; ASAP nie obsługuje VGM. Macierz PCM porównuje dual z dwiema osobnymi
projekcjami mono: 300 konfiguracji, 1210050 ramek, zegary graniczne
192000/20000000 Hz i PAL/NTSC, cztery częstotliwości wyjściowe, mute,
zaokrąglenie, przesterowanie, krótkie waity, pętle skończone i prefiks
nieskończonej pętli, seek/reset i EOF skończonych utworów. To dokładna
zgodność torów Sauti, **nie niezależny wzorzec analogowego PCM**.
Osobno adapter sprawdza własność danych, porcjowanie i odtwarzanie po seek;
VGZ obejmuje rozszerzone nagłówki podzielone między członkami gzip.

Mutanty obcinające względną głośność oraz używające pierwszego zegara do
czasowania drugiej ścieżki zostały wykryte. Wersja 1.72, inne układy,
DAC/data blocks i niezdefiniowane polecenia nadal pozostają poza przyjętym
podzbiorem. Nie jest to ukończenie VGM ani całego celu.
[Szczegóły, źródła i odtworzenie testów](../src/decoders/retro/atari8/README.md#vgm-pokey-extra-header-clock-and-volume-2026-12-16).

Odbiór: pełna bramka VGM/VGZ i dodatkowy przebieg mono (36 konfiguracji,
65088 ramek) — PASS, exit 0, ASan/UBSan/LeakSanitizer. Kanoniczny plik
libvgm potwierdzono również przez Git blob; wygenerowany obserwator jest
identyczny bajtowo z użytym w pełnej bramce. Pozostałe rodziny i wspólne
jądra obliczeniowe nie zostały zmienione, więc nie powtarzano ich ostatniej
pełnej bramki wyłącznie z powodu zmian lokalnych VGM.

## Domyślna mapa RMT z kontrolowanym odzyskiwaniem (2026-12-16)

<span style="color: #006A4E;">Zaimplementowano i zweryfikowano</span>
wykorzystanie wcześniejszego odzyskiwania sekwencji przy zwykłym otwieraniu
RMT przez publiczny adapter. At Arion Line Title, Perplexity i Pang Ingame 4
nie wymagają już znajomości opcji `auto`, aby uzyskać pełną sprawdzoną mapę.

Domyślnie udane odzyskanie zapisuje mapę raz podczas open; wybór indeksu i
tagi korzystają z tej samej kopii. Jeśli pierwsza ścieżka nie pozwala na
pełne rozpoznanie, zachowane jest poprzednie odtwarzanie poprawnego początku,
a błąd dalszych danych pozostaje błędem read. Jawne `auto` nadal wymaga
powodzenia rozpoznania. Nowe `rmt.subsong.lines=legacy` przywraca poprzednią
numerację i częściową inferencję. Ręczne mapy i `rmt.start_line` zachowują
swoje znaczenie. Nie odgaduje się przypisania wielu utworów metadanych v2.

Zmiana domyślnej numeracji jest zamierzona dla układów, w których stare
rozpoznanie zatrzymywało się na błędnym niezależnym kandydacie lub przyjmowało
udowodnioną ciszę jako osobny utwór. Zapisane indeksy wymagające poprzedniego
układu można odtwarzać w `legacy` albo z jawną mapą. Publiczne ABI, liczba
alokacji i kod playera, CPU, POKEY oraz PCM nie uległy zmianie; nowy kod
sterujący nie wymagał nowego jądra asemblerowego.

Świeże konwersje oryginalnym ASAP zestawiono z tagami **publicznego SDK**:
1532 moduły i 1937 wejść mają identyczne mapy. Dwa wyjątki pozostają jawne:
Firstie ma [0,38] wobec ASAP [0], a Dimos Quest Ingame jest odrzucany przez
ASAP. Wyjątki są przypisane do konkretnych SHA256 i map; inne różnice
powodują niepowodzenie audytu. Cały korpus to 1534 moduły i 1940 wejść SDK.

Wszystkie wejścia przeszły porównanie 128 ramek PCM przy 8 kHz: domyślny
wybór i jawne auto kontra ręczna pozycja, porcjowanie, reset, seek, błędny
seek i EOF jawnego limitu 16 ms. Siedem wybranych modułów (14 wejść) przeszło
tę samą kontrolę dla 4000 ramek z limitem 500 ms. To zgodność wyboru i
odtwarzania Sauti, **bez deklaracji zgodności PCM ASAP ani naturalnego końca
całych utworów**. Dwa wyjątki mają w tym odbiorze tylko dowód spójności SDK.

Regresje adaptera i hosta przeszły ASan/UBSan/LeakSanitizer. Negatywne
kontrole wykrywają wyłączenie domyślnego odzyskiwania oraz odrzucanie open
zamiast zachowania poprawnego początku. Testy dotychczasowej częściowej
inferencji nadal działają przez jawny `legacy`. Pełna bramka sprzętowego
POKEY/SAP nie była powtarzana dla zmiany ograniczonej do polityki adaptera.
[Zakres i odtworzenie](../src/decoders/retro/atari8/README.md#default-checked-rmt-subsong-discovery-2026-12-16).

Pozostałe prace nad SAP, cyfrowym/analogowym PCM, historycznymi wariantami
RMT, naturalnymi końcami oraz pełnym zakresem MPT/MD1/MD2 nadal obowiązują;
ten etap nie oznacza ukończenia celu pięciu rodzin.

## SAP-D: rzeczywisty stos wywołań i granica zgodności z ASAP (2026-12-16)

<span style="color: #006A4E;">Zaimplementowano i zweryfikowano ABI</span>
jawnego modelu diagnostycznego zachowywania rejestrów SAP-D. Emulowany 6502
wykonuje kod PHP/PHA/TXA/PHA/TYA/PHA/JSR oraz PLA/TAY/PLA/TAX/PLA/RTI, ze
stosem gościa i odziedziczonym I. Domyślne tryby, publiczny SDK i wybór auto
nie zostały zastąpione. Model wymaga jawnego `ATARI8_TIMING_SERVICE_STACK`
w prywatnym API albo `--frame-restart --stack-service` w diagnostyce.

Oryginalny CPU i injector ASAP wykonały 65536 pełnych wywołań: wszystkie
64 kombinacje flag, 256 wartości SP i cztery procedury zmieniające stan.
Zgadzały się rejestry przy wejściu/powrocie, cała strona stosu oraz cykle CPU.
To profil bez refreshu, IRQ i DMA, bez deklaracji zgodności globalnego
planowania lub PCM. Osobne testy modelu SAP obejmują 24 konfiguracje i
79360 ramek PCM, ponowne otwarcie, TIME EOF, IRQ, stan I, stosy niezakończonych
wywołań, ślady instrukcji, normalną magistralę POKEY oraz błędy JAM/trybu.
Mutanty wymuszające I i podmieniające dane POKEY kodem hosta zostały wykryte.

Pilot dziewięciu rzeczywistych podutworów po 3 s wyklucza zmianę domyślnego
trybu. Das Omen w nowym modelu ma dwie nieme sekundy wobec aktywnego ASAP
oraz dotychczasowych trybów Sauti. Inne przypadki również dają mieszane
wyniki; korelacja trzech wartości RMS nie jest dowodem jakości ani zgodności
próbek. Nie zastosowano korekcji gain/polarity/lag w celu ukrycia różnic.

W śladzie 150 wywołań Das Omen ASAP dziedziczy I=1 aż 148 razy, a wariant
Sauti tylko sześć razy; w 141 wejściach wariant Sauti pozostaje przy D200.
To różnica stanu przerwanego **przed** wykonaniem zgodnego wrappera.
Przesunięcie startu do cyklu 9 i istniejące modele STIMER/slow IRQ nie
rozwiązały tej rozbieżności w pilocie. Następna praca dotyczy fazy IRQ,
postępu procedury obsługi i planowania zdarzeń. Nie należy usuwać niezależnych
testów sprzętowych ani dopasowywać całego POKEY do uproszczeń ASAP.

Nowe pola mieszczą się w istniejącym wyrównaniu prywatnego stanu x86-64;
maszyna pozostaje 75960 B, a stan SAP 79896 B. Brak nowych alokacji,
zmian publicznego ABI i przepisywania działającego C na NASM. Sekwencję
zachowania rejestrów wykonują rzeczywiste instrukcje emulowanego 6502.
[Szczegóły, źródło ASAP i odtworzenie](../src/decoders/retro/atari8/README.md#sap-d-instruction-backed-service-diagnostic-2026-12-16).

Odbiór implementacji/regresji: wszystkie pięć bramek rodzin przeszło
ASan/UBSan/LeakSanitizer. SAP/LZSS/VGM zakończyły pierwszy przebieg;
przerwane RMT/MPT powtórzono w całości, exit 0. Zgodność całego odtwarzania
SAP-D nadal jest niepotwierdzona; negatywny pilot pozostaje wiążącym
powodem odrzucenia zmiany domyślnego trybu.

## SAP-D: priorytet już przyjętego IRQ przed PLAYER (2026-12-16)

<span style="color: #006A4E;">Naprawiono i zweryfikowano</span>
zapętlenie eksperymentalnego wrappera SAP-D w Das Omen. Przyczyną było
wstrzyknięcie wywołania hosta między natywnymi krokami RTI i już przyjętego
IRQ. W ASAP `CheckIrq` wykonuje się jeszcze w obsłudze RTI, zanim interpreter
odda sterowanie planowaniu kolejnego PLAYER.

Wariant stosowy kończy teraz dokładnie jedno przyjęte wejście IRQ przez
zwykłą maszynę, a dopiero później zapisuje kontekst wywołania PLAYER.
Nie wymusza I, nie czyści źródła i nie zmienia modelu CPU, refreshu, POKEY,
PCM ani siatki FASTPLAY. Obsługuje również przyjęty impuls po opadnięciu
źródła oraz IRQ przyjęte przed SEI. Brak wyjątków według nazwy pliku.
Zmiana dotyczy istniejącego jawnego modelu `--stack-service`; domyślne
tryby i publiczny wybór SDK pozostają dotychczasowe.

Oryginalny ASAP i pełna natywna ścieżka przyjęcia wywołania przeszły
32768 nowych przypadków RTI/IRQ/PLAYER: zgodne rejestry przy wejściu/powrocie,
cała strona stosu i cykle CPU, przy wyłączonym refreshu/DMA. Zachowano 65536
wcześniejszych przypadków wrappera bez IRQ. Osobna natywna macierz obejmuje
4096 wariantów RTI/SEI, poziomu/impulsu, wszystkich SP, zachowania źródła,
potwierdzenia przez program i pełnego powrotu. Usunięcie poprawki jest
wykrywane także przez niezależny obserwator ASAP.

Pełna bramka SAP przeszła ASan/UBSan/LeakSanitizer, exit 0. Niezmienione
wspólne CPU/maszyna/POKEY/PCM i pozostałe rodziny zachowują poprzedni pełny
odbiór; nie powtarzano ich bramek dla lokalnej zmiany przyjęcia wywołania.

Pilot dziewięciu podutworów po 15 s daje dokładne długości PCM i zgodne
liczby niemych binów RMS. Das Omen przeszedł całe TIME 4:11,6: 12076800
ramek, 12545 wywołań, zero pominiętych terminów i porzuconych wywołań,
252 niezerowe biny RMS w obu rendererach. Globalne RMS r=0,974640;
ostatnich dziesięć binów ma jednak r=0,543437. To nie jest zgodność próbek,
naturalnego końca ani pełny odbiór wariantu jako domyślnego. Pozostałe
różnice fazy/PCM nadal wymagają pracy. Cel pięciu rodzin pozostaje otwarty.
[Szczegóły i odtworzenie](../src/decoders/retro/atari8/README.md#sap-d-accepted-irq-before-service-injection-2026-12-16).


## SAP-D: buforowany wariant stosowy i seek (2026-12-16)

<span style="color: #006A4E;">Dodano prywatny jawny wybór wariantu
stosowego do właściciela strumienia SAP-D.</span> Nowe
`atari8_sapb_stream_open_model` i `_open_model_alloc` przekazują
`ATARI8_TIMING_SERVICE_STACK` do istniejącego dekodera także podczas
świeżego odtworzenia przy seek. Zwykłe `open`/`open_alloc` nadal oznaczają
flagi 0. Nie zmieniono automatycznego wyboru ani publicznego SDK.
W tej warstwie dopuszczona jest tylko flaga SERVICE_STACK lub zero;
eksperymentalne STIMER/SLOW_IRQ i nieznane bity są odrzucane. Wariant
stosowy nadal wymaga frame_restart i SAP-D z PLAYER.

Strumień korzysta z istniejącego właściciela źródła, kolejki PCM,
transakcyjnego seek i maksymalnie 32 kopii stanu co 10 sekund. Kopie
zachowują rzeczywisty stos, kontekst procesora, zatrzask przyjętego IRQ,
planer wywołań, fazę integratora i nieodebrane próbki. Istniejące
przepięcie wskaźnika magistrali CPU oraz kontekstu odbiornika PCM
pozostaje obowiązkowe po klonowaniu. Nie dodano innego cache ani nowego
modelu CPU/POKEY. Reset diagnostycznego strumienia to istniejące seek(0).

Test syntetyczny odtwarza 10,04 s programu ze zmiennymi zapisami DAC:
PAL/NTSC, 8/48 kHz, mono/stereo — cztery konfiguracje i 1 124 480 ramek
PCM zgodnych z bezpośrednim odtwarzaniem tego samego wariantu. Sprawdza
własność źródła, odtworzenie z kopii stanu przy 10 s (jedna próbka replay),
świeży reset/seek, dokładny EOF z TIME, powtarzalność końca, odczyty
1/37/257 i zachowanie pozycji po odmowie alokacji podczas seek.
Kontrole wejścia odrzucają nieobsługiwane flagi, brak frame_restart
i SAP-B. Wszystko pozostaje w istniejącym teście usługi SAP.

Osobny opcjonalny `probe_atari8_sap_service_stream.c` porównuje
11-sekundowy prefiks rzeczywistego SAP-D z bezpośrednim wariantem
stosowym: 88 000 ramek przy 8 kHz, reset i seek z kopii stanu oraz ze
świeżego początku. Nie importuje stanu do strumienia i zwalnia wejście
po otwarciu. To porównanie interfejsów Sauti, **nie nowy wzorzec
bitowej zgodności z rendererem ASAP**. Prefiks nie dowodzi naturalnego
końca ani jakości całego utworu. Wcześniejsze ograniczenia fazy i końca
Das Omen nadal obowiązują; nie promujemy wariantu do domyślnego.

Odbiór rzeczywistego Das Omen: 88 000 identycznych ramek PCM i 549
wywołań PLAYER, bez pominiętych terminów ani porzuconych wywołań,
łącznie z odtworzeniem po seek. Kontrola negatywna wymuszająca flagi 0
podczas tworzenia stanu wykrywa różnicę PCM; uruchomiono ją z ASan/UBSan
bez LSan. Pełna bramka SAP przeszła ASan/UBSan/LSan, w tym 200
równoległych sesji, publiczny adapter oraz niezależne dotychczasowe
wzorce ASAP: 65 536 wrapperów i 32 768 granic RTI/IRQ/PLAYER.
Nie powtarzano bramek pozostałych rodzin dla lokalnej zmiany właściciela
SAP; wspólne CPU, maszyna, POKEY i PCM pozostały bez zmian.

Odtworzenie: `sh tests/run_atari8_sap_tests.sh`; opcjonalnie
`SAP_SERVICE_STREAM_FILE=/katalog/Das_Omen_Intro.sap` włącza rzeczywisty
prefiks, a `SAP_ASAP_SOURCE_DIR=/katalog/asap` niezależne dotychczasowe
wzorce instrukcji COVOX/wrappera. Logi i hashe:
`build/sap-buffered-service-audit/sap-accepted.log`, `negative-model.log`,
`inputs.json`, `tools.json`. Lokalny build i zewnętrzna muzyka nie są
zasobami dołączanymi do biblioteki. Cel pięciu rodzin pozostaje otwarty.


## SAP-D: rzeczywiste podutwory w buforowanym wariancie (2026-12-16)

<span style="color: #006A4E;">Rozszerzono wzorzec prywatnego strumienia
SAP-D o jawny podutwór i częstotliwość PCM.</span> Nie zmieniono kodu
produkcyjnego ani domyślnego wyboru modelu. Poprzedni wzorzec zakładał
zerową liczbę wywołań, które nie wróciły przed następnym terminem;
było to prawdziwe dla Das Omen, lecz nie dla Microx song 3. Wariant
stosowy zachowuje ramki takich wywołań zgodnie ze swoim dotychczasowym
kontraktem. Test porównuje je teraz zamiast wykluczać plik: wynik musi
mieć pełny PCM, właściwy podutwór i deterministyczny seek. Liczby
pominiętych terminów oraz niedokończonych wywołań są jawnie raportowane.
Nie należy interpretować ich jako dowodu poprawnego czasowania względem
ASAP ani usuwać tylko po to, żeby otrzymać zerowe liczniki.

Nowy runner `probe_atari8_sap_service_corpus.py` przyjmuje zewnętrzny
manifest CSV z `file,song`, katalog korpusu, skompilowany wzorzec i katalog
wyników. Wymaga jawnych indeksów podutworów 0..255, sprawdza czy ścieżka
jest wewnątrz korpusu, zapisuje hashe źródeł i log osobno dla każdego
przypadku. Domyślne stawki PCM to 8000 i 48000. Weryfikuje pełną długość
11-sekundowego prefiksu i zgodność identyfikatora oraz częstotliwości.
Błąd lub brak końcowego raportu jest błędem odbioru, nie pominięciem pliku.

W każdej konfiguracji porównujemy całe PCM bezpośredniego wariantu
stosowego i buforowanego strumienia. Po zwolnieniu wejścia sprawdzane
są seek do 10 s +1 próbka (z kopii stanu), dokładnie 10 s, początku,
próbki 1 oraz końca prefiksu. Strumień nie pożycza źródła i zachowuje
wybrany podutwór przy świeżym odtworzeniu. Prefiks jest limitem wzorca,
a nie TIME ani naturalnym EOF. Porównanie korzysta z dwóch interfejsów
natywnego Sauti, nie z niezależnego renderera audio. Wcześniejsze wyniki
ASAP pozostają osobnym dowodem o ograniczonym zakresie.

Odbiór zakończony: **18 konfiguracji, 5 544 000 identycznych ramek
PCM**, oba przebiegi z ASan/UBSan/LSan i kodem 0. Żaden przypadek nie
pominął terminu. Liczba wywołań niedokończonych przed następnym terminem
jest taka sama przy obu częstotliwościach: Das Omen 0, Lemmings 59,
Microx 3/4 odpowiednio 14/30, pięć Vaxeen odpowiednio 31/23/42/23/41.
Są to liczniki wariantu diagnostycznego, nie błędy ukryte przez test
ani dowód zgodności z ASAP. Zastąpienie żądanego Microx 3 domyślnym
podutworem jest wykrywane przez niezgodność PCM (kontrola negatywna
ASan/UBSan bez LSan). Nie powtarzano pełnej bramki rodzin dla rozszerzenia
samego wzorca; kod produkcyjny jest identyczny z poprzednim pełnym
odbiorem SAP i jego niezależnymi testami ASAP.

Odtworzenie po kompilacji opcjonalnego wzorca w bramce SAP:
`python3 tests/probe_atari8_sap_service_corpus.py build/sap-regression/service-stream /katalog/korpusu tests/sap_service_subsongs.csv /katalog/wyników`.
Sam wzorzec zachowuje dotychczasowe wywołanie z jednym plikiem
(domysł DEFSONG, 8 kHz); dodatkowe argumenty to `song rate`.
Odebrano manifest obejmujący Das Omen, Lemmings Intro, Microx 3/4 i pięć
Vaxeen: Cygnus Lyrae, Photographic, Poison, Star Pawns, Vaxeen 4U.
Logi: `build/sap-service-subsongs-audit/rate{8000,48000}-accepted.log`,
`rate{8000,48000}/report.json`, `negative-default-song.log`,
`selected.csv`, `inputs.json`, `tools.json`. Muzyka pozostaje zewnętrzna.
Cel pięciu rodzin i zgodność całego odtwarzania pozostają otwarte.


## RMT: dłuższy odbiór odzyskanych podutworów (2026-12-16)

<span style="color: #006A4E;">Rozszerzono wzorzec publicznego wyboru
podutworów o jawne dłuższe odtwarzanie i seek końcówki.</span> Kod
produkcyjny, polityki odkrywania i model PCM nie zostały zmienione.
Dotychczasowy wzorzec miał stałe bufory ograniczające go do 500 ms.
`probe_atari8_rmt_recovered_host` przyjmuje teraz `--duration-ms N`
(500..600000 ms), z buforami zależnymi od długości i liczby kanałów.
Wszystkie odczyty referencyjnej pozycji i jawnego auto są porcjowane,
zamiast zakładać pojedynczy odczyt dowolnie dużego strumienia.
Domyślne 500 ms i dotychczasowe `--prefix` 16 ms pozostają obsługiwane.

Runner `probe_atari8_rmt_default_corpus.py` otrzymał tę samą opcję;
raport zapisuje rzeczywistą długość i liczbę ramek na wejście. Każdy
podutwór jest porównywany przez domyślne odzyskiwanie, jawne auto i
ręczny start_line pochodzący z mapy INIT świeżej konwersji ASAP.
Kontrolowane są całe PCM, odczyty po 37 ramek, reset, seek do ćwiartki
i końcowego okna, nieudany seek bez zmiany pozycji oraz dokładny EOF
jawnego limitu. Dodatkowy seek końcówki działa także w krótkiej macierzy.

To nadal dowód zgodności wyboru i odtwarzania trzech wejść publicznego
SDK Sauti, **nie porównanie PCM z rendererem ASAP**. Jawny limit nie
jest naturalnym końcem ani pełną długością utworu. Firstie [0,38] wobec
ASAP [0] i odrzucany przez ASAP Dimos Quest pozostają wyjątkami
przypisanymi do dokładnych hashy; w nich PCM dowodzi tylko spójności SDK.
Nie zamieniono tych wyjątków w zgodność z referencją.

**Wynik długiego odbioru jest niepełny: Firstie ujawnił błąd
odzyskiwania.** Krótka macierz całego korpusu nadal przechodzi:
1534 moduły, 1940 wejść SDK, mapy 1532 modułów/1937 wejść zgodne z ASAP,
plus dwa wcześniej znane wyjątki. Wybrane siedem modułów/14 wejść
sprawdzono z limitem 11 s. Sześć modułów przechodzi; Firstie jest
raportowany jako `sdk-pcm-error`, a runner kończy się kodem 1. Nie dodano
wyjątku zmieniającego ten błąd w sukces ani nie skrócono limitu testu.
Korpus krótki przeszedł ASan/UBSan/LSan; przebieg długi pod tymi samymi
sanitizerami nie zaliczył wymaganego pełnego odtwarzania.

Dokładna diagnoza: publiczny indeks 1 Firstie, start_line=38, daje
61 611 poprawnych ramek przy 8 kHz, po czym ręczny start także zwraca
`MAKTABASAUTI_E_CORRUPT_DATA` (-6). To 7,701375 s. Osobna obserwacja
natywnych ticków pokazuje BAD_FORMAT przy ticku 384, line=40,
sequence_offset=160, pattern_row=64, speed=3. Odczyt sekwencji odmawia
w `sequence_offset`, ponieważ na końcu segmentu zostały mniej niż cztery
bajty. Linie 38/39 oraz krótki ogon 40 zawierają ASCII `Noname song`.
Krótki test dowodził tylko grywalnego początku fałszywego kandydata.
ASAP nie zgłasza tego wejścia, co pozostaje zgodne z jego mapą [0].

Preflight odzyskiwania `complete_sequence_path` akceptuje dojście do
heurystycznego końca regionu kandydatów jako ukończoną ścieżkę, zanim
odczyta krótki fizyczny ogon. Następny etap musi rozróżnić takie końcowe
bajty od poprawnych skończonych/sekwencyjnie współdzielonych danych.
Nie należy naprawiać tego przez wyciszanie błędu playback ani wyjątek
według nazwy pliku. Zmiana tej reguły wymaga ponownego odbioru map całego
korpusu oraz zachowania wcześniejszych przypadków skończonych null tails,
częściowych prefiksów i współdzielonych obszarów. Obecny commit dodaje
wzorzec i diagnozę, **nie naprawia jeszcze tego fałszywego podutworu**.

Odtworzenie po zbudowaniu `build/rmt-regression/recovery-host`:
`python3 tests/probe_atari8_rmt_default_corpus.py /katalog/rmt build/rmt-regression/recovery-host /katalog/asapconv raport.json --duration-ms 11000 --jobs 2`.
Bez opcji runner używa dotychczasowego krótkiego limitu 16 ms.
Logi: `build/rmt-long-recovery-audit/corpus-short-accepted.log/.json`,
`selected-long-accepted.log/.json`, `inputs.json`, `tools.json`.
Zewnętrzne moduły i narzędzia nie są dodawane do biblioteki.


## RMT: odrzucanie niekompletnego fizycznego ogona (2026-12-16)

<span style="color: #006A4E;">Poprawiono preflight odzyskiwania
podutworów z niekompletnym fizycznym ogonem sekwencji.</span>
`complete_sequence_path` nie uznaje już dojścia do zaokrąglonej granicy
kandydatów za kompletną ścieżkę, jeżeli dalszy fizyczny ogon ma tylko
1–3 bajty i nie może zawierać minimalnego czterobajtowego wpisu.
Reguła nie zależy od tekstu, tytułu ani nazwy pliku. Zmiana dotyczy
wyłącznie preflight odzyskiwania; odtwarzanie ręcznej pozycji, stare
częściowe wykrywanie, model głosu/PCM i publiczne ABI pozostają bez zmian.

Dokładne skończone granice bez takiego ogona zachowują poprzednią
politykę. Zamknięta ścieżka ze skokiem, która nie dochodzi do fizycznego
ogona, nadal jest poprawna. Heurystyczna granica przed innymi danymi
wewnątrz segmentu nie jest utożsamiana z fizycznym ucięciem. Nowe
syntetyczne testy mono/stereo obejmują ogony 0/1/2/3 bajty, skończone
ścieżki, zamknięte skoki i jawny wybór prefiksu przez legacy. Powrót do
poprzedniego preflight powoduje niepowodzenie nowego testu.

Firstie po poprawce ma tylko start_line=0, zgodnie z ASAP. Fałszywy
start 38 interpretujący `Noname song` nie jest już oferowany jako odzyskany
podutwór. Jawny `rmt.start_line=38` nadal ma wcześniejszą semantykę:
grywalny początek, a następnie błąd po 61 611 ramkach; nie zamieniono go
w ciszę, zapętlenie ani EOF. To rozwiązanie dotyczy kompletności kandydatów,
a nie dekodowania dowolnej pamięci poza obrazem.

Pełny korpus ujawnił drugi przypadek tej klasy: Koza Fighter, SHA256
`b847170923c8cbc225a251f36e3cf10e248b7051a112be97f62c95280f998833`.
Po właściwej sekwencji jego wejście 7 zaczyna `Montezuma new main theme`
i dalsze nazwy instrumentów. Stary dekoder przechodzi 11-sekundowy
prefiks tego wejścia, lecz natywna kontrola logicznych ticków kończy się
BAD_FORMAT przy ticku 4000, line=31, sequence_offset=124, row=32,
speed=5: następna linia ma tylko dwa fizyczne bajty. Ten wynik jest
niezależny od nowego filtra, który obserwowano na poprzednim kodzie.

ASAP eksponuje Koza jako [0,7]; nowa polityka Sauti daje [0]. To jawna
rozbieżność `known-asap-data-tail-entry`, przypisana do SHA256 oraz obu
dokładnych map, **nie zgodność z referencją**. Nie przywrócono fałszywego
kandydata tylko dla zgodności z metadanymi ASAP. Firstie nie ma już wyjątku
w runnerze — ponowne pojawienie się [0,38] jest błędem porównania. Dimos
Quest nadal jest osobnym, wcześniejszym odrzuceniem konwersji ASAP.
Pozostałe nowe rozbieżności kończą odbiór błędem.

Odbiór map i krótkiego PCM: 1534 moduły, **1938 wejść SDK**,
128 ramek na wejście przy 8 kHz, domyślny wybór/auto/ręczna pozycja,
reset, seek i EOF jawnego limitu. 1532 moduły/1936 wejść mają identyczne
mapy z ASAP; pozostałe dwa przypadki to jawne Koza Fighter i Dimos Quest.
Dłuższy odbiór obejmuje osiem modułów i 14 rzeczywistych wejść nowej
mapy: **1 232 000 ramek PCM**, po 11 s na wejście, z reset, seek końcówki
i nieudanym seek. Obie macierze przeszły ASan/UBSan/LSan, kod 0.
Zgodność PCM dotyczy trzech wyborów w SDK Sauti; nie z rendererem ASAP.
Kontrole negatywne wykrywają zarówno usunięcie nowej reguły w teście
syntetycznym, jak i powrót [0,38] dla Firstie w audycie map; te odmiany
uruchomiono bez LSan. Pełna bramka RMT przeszła ASan/UBSan/LSan.

Odtworzenie: pełna bramka `sh tests/run_atari8_rmt_tests.sh`; mapy i PCM
sprawdza dotychczasowe `probe_atari8_rmt_default_corpus.py` z katalogiem
zewnętrznych modułów, wzorcem `recovery-host`, ASAPCONV i raportem JSON.
Dłuższy limit wybiera `--duration-ms 11000`. Logi lokalne:
`build/rmt-short-tail-fix-audit/rmt-accepted.log`, `corpus-final.log/.json`,
`long-final.log/.json`, `negative-before.log`, `koza-before-long.log`,
`koza-ticks.log`, `inputs.json`, `tools.json`. Pierwszy audyt
`corpus-accepted.json` zachowuje wykrytą początkowo rozbieżność Koza;
nie był odbiorem końcowym. Cel pięciu rodzin pozostaje otwarty.

## SAP-D: pełne zadeklarowane TIME, końce i checkpointy (2026-12-17)

<span style="color: #006A4E;">ukończone — wzorce prywatnego SAP-D
obejmują pełne zadeklarowane TIME, końcowe ramki, EOF i seek;
zewnętrzny ASAP potwierdza liczbę ramek, bez deklaracji zgodności
przebiegu PCM.</span>

`probe_atari8_sap_service_stream` przyjmuje teraz opcjonalne
`--declared-time` po ścieżce, numerze podutworu i częstotliwości.
Dotychczasowe wywołania zachowują 11-sekundowy prefiks z nieznaną
długością strumienia. Nowy tryb włącza istniejący mechanizm deklarowanego
EOF zarówno w bezpośrednim wykonawcy, jak i w prywatnym buforowanym
strumieniu `SERVICE_STACK`. Nie zmienia kodu dekodera, jego domyślnego
planera, ABI ani publicznej rejestracji formatów.

Porównanie obejmuje cały PCM od początku do TIME wybranego podutworu,
a nie tylko początek utworu. Następnie sprawdza długość, ostatnią ramkę,
częściowy odczyt kończący się EOF, powtarzany pusty EOF, seek dokładnie
do końca, odrzucenie seek za końcem bez zmiany pozycji oraz reset z EOF
i identyczny początek PCM. Pozostają testy seek przez checkpoint,
świeży stan i końcowe okno po zwolnieniu wejścia.

Wybór checkpointu jest teraz zależny od długości: ostatnia pełna granica
10 sekund z miejscem na porównywane okno. Seek do następnej ramki musi
odtworzyć dokładnie jedną ramkę. Nie zakładamy, że pierwszy checkpoint
10 s nadal istnieje po długim odtwarzaniu: cache mieści 32 takie stany.
Wybrane pełne nagranie dłuższe niż 320 s sprawdza także wymianę tych
stanów. Ten zewnętrzny wzorzec wymaga materiału dłuższego niż 10 s z
miejscem na 38 ramek; krótsze i zerowe TIME mają osobne testy syntetyczne.

Runner `probe_atari8_sap_service_corpus.py --declared-time` zapisuje
wybraną długość, flagę LOOP, liczniki wywołań i niedokończonych obsług.
Opcjonalne `--asapconv /ścieżka/asapconv` renderuje ten sam podutwór
zewnętrznym ASAP, przy tej samej częstotliwości. **Bez wymuszania czasu
opcją -t** liczba ramek WAV musi być identyczna z pełnym wynikiem Sauti;
raport zachowuje parametry i SHA256 WAV. Potwierdza to niezależny wybór
TIME i granicę liczby ramek, **nie zgodność przebiegu PCM z ASAP**.
Całe PCM jest porównywane między bezpośrednim i buforowanym wykonaniem
CPU/POKEY Sauti, które współdzielą model sprzętu.

Zgodnie z `ASAP_Call6502Player` i `ASAP_Call6502PreservingRegisters`
przypiętego ASAP `466f96690aefeb09e51706b793f62a16f87644f0`, kolejny
PLAYER dostaje ramkę na rzeczywistym stosie, także jeżeli poprzednia
obsługa jeszcze nie wróciła. Nie wolno traktować samego licznika
niedokończonych obsług jako awarii ani zerować stosu, by go ukryć.
Nie dowodzi to zgodności faz IRQ, zgrupowanego refresh ani zdarzeń
obu emulatorów. Jawny `SERVICE_STACK` pozostaje profilem diagnostycznym.

TIME z LOOP również kończy wyjście tylko dlatego, że wywołujący włączył
istniejące `declared_eof`. **To koniec zadeklarowanego czasu, a nie
wykrycie naturalnego zakończenia lub pętli.** Nie promujemy automatycznie
tego modelu do publicznego SDK i nie deklarujemy pełnej obsługi SAP-D.

Odbiór tego etapu:

| Zestaw | Build i częstotliwość | Konfiguracje | Porównane ramki PCM |
| --- | --- | ---: | ---: |
| Wszystkie pozycje `tests/sap_service_subsongs.csv`, pełne TIME | Zoptymalizowany -O2, 8 kHz | 9 | 13 507 920 |
| Microx 3 i 4, pełne TIME | ASan/UBSan/LSan, 8/48 kHz | 4 | 2 568 160 |
| Dotychczasowe wywołanie Das Omen, prefiks 11 s | ASan/UBSan/LSan, 8 kHz | 1 | 88 000 |

Każde z pełnych TIME ma też niezależny render ASAP i identyczną liczbę
ramek WAV. Dziewięć wejść to osiem plików i dwa różne podutwory Microx;
dwie konfiguracje 8 kHz Microx powtarzają się celowo w osobnym buildzie
z sanitizerami. Nie sumujemy tych wierszy jako unikalnego korpusu.
Najkrótszy pełny wybór ma 13,83 s, najdłuższy 388,56 s (Vaxeen Poison),
co obejmuje wymianę checkpointów po przekroczeniu 320 s. Bezpośredni
wykonawca dziewięciu pełnych TIME wykonał 84 193 PLAYER, zarejestrował
5045 niedokończonych obsług i zero pominiętych terminów. Odtworzenia
wykonywane podczas seek nie są doliczane do tych liczników.

Obie kontrole negatywne zmieniają rzeczywisty limit wyjścia o jedną ramkę,
ale zachowują pozornie poprawną raportowaną długość. Krótsza odmiana
odpada na całym odczycie PCM, dłuższa na ostatniej ramce/EOF. Oba testy
kończą się kodem 1, nie tylko rozbieżnością metadanych. Kontrole wykonano
na -O2 bez sanitizerów. Pierwszą, słabszą kontrolę samej zgłaszanej długości
również zachowano w artefaktach. Wszystkie pozytywne przebiegi skończyły
się kodem 0; źródła dekodera nie zostały zmienione. Nie powtarzano całej
bramki SAP po zmianie wyłącznie tych zewnętrznych wzorców; stary interfejs
wzorca sprawdzono wskazanym powyżej odczytem pod sanitizerami.

Odtworzenie po zbudowaniu `probe_atari8_sap_service_stream.c` z tym samym
zestawem źródeł co opcjonalny test `service-stream` w
`tests/run_atari8_sap_tests.sh`:
`python3 tests/probe_atari8_sap_service_corpus.py /ścieżka/probe /katalog/ASMA tests/sap_service_subsongs.csv /katalog/wyników --rates 8000 --declared-time --asapconv /ścieżka/asapconv`.
Bez `--declared-time` pozostaje poprzedni prefiks; `--asapconv` wymaga
pełnego trybu TIME i nie używa wymuszonej długości renderowania.

Artefakty lokalne: `build/sap-service-time-audit/group{0,1,2}-accepted/`
(raporty, logi oraz WAV ASAP), `microx-accepted/`, `prefix-accepted.log`,
`negative-{early,late}.log`, `negative-results.json`, `inputs.json`,
`source-inputs.json`, `tools.json`, `totals.json` i kody wyjścia.
Zewnętrzne moduły, kopie źródeł kontroli negatywnych i narzędzia pozostają
poza wersjonowanymi danymi biblioteki.

## SAP-D: jawny service-stack w publicznym SDK (2026-12-17)

<span style="color: #006A4E;">ukończone — publiczny adapter SAP
udostępnia jawny `service-stack` dla D z PLAYER; pełna regresja SAP,
ABI stosu i zaakceptowane IRQ wobec ASAP oraz odbiór rzeczywistych
TIME przez SDK zakończyły się powodzeniem.</span>

`sap.scheduler=service-stack` łączy istniejącego wykonawcę stosu i jego
własny strumień z warstwą wspólną SAP oraz publicznym adapterem. Opcję
rozpoznaje ten sam mechanizm parametrów hosta, bez rozróżniania wielkości
liter. Jest przyjmowana tylko dla SAP-D z PLAYER. B/C/S/R i D bez PLAYER
są jawnie odrzucane. Tag `sap.scheduler.selected` podaje `service-stack`
również po seek, resecie i przejściu kolejnej repetycji.

Dodano prywatne `atari8_sap_stream_open_model[_alloc]`; wcześniejsze
open/open_alloc są wrapperami z timing_flags=0. Auto nadal korzysta
wyłącznie z dwóch poprzednich modeli. Własny backend wykonawczy zachowuje
już wybraną flagę przy świeżych i sklonowanych stanach, więc nie dodano
kolejnego bufora, magazynu kopii ani globalnego stanu. Używane są obecne
alokatory hosta, deklarowane EOF, limit seek, cache i powtarzanie całego
utworu. Rozmiary publicznych struktur, funkcje i numer ABI pozostają
bez zmian. Kod CPU, model POKEY i fizyczne czasowanie nie są zmieniane.

Nowy test `test_maktabasauti_sap_service.c` porównuje cały PCM publicznego
SDK z bezpośrednim wykonaniem `SERVICE_STACK`, przy zachowanym I,
PLAYER zmieniającym rejestry/znaczniki, obu zegarach, mono/stereo
oraz 8/48/192 kHz. Obejmuje posiadanie wejścia po jego nadpisaniu,
autodetekcję SAP w rejestrze aplikacji, domyślny podutwór 1,
reset, seek/EOF i `loop=on`. Dwa dłuższe przypadki przechodzą przez
checkpoint 10 s. Osobne kontrole sprawdzają pięć wymaganych alokacji,
nieudany seek bez utraty poprzedniego PCM, reset po błędzie, TIME 0,
brak TIME, nieznane flagi modelu i odmowę nieobsługiwanych typów.

`probe_maktabasauti_sap_service.c` jest oddzielnym rzeczywistym wzorcem
publicznego SDK. Jego baseline wykonuje wybrany podutwór do TIME przez
natywny push, a drugi tor przechodzi przez rejestr, IO, publiczne opcje,
read/get_info/get_tag/seek/reset. Po otwarciu nadpisuje wejście. Porównuje
cały PCM, ostatnią ramkę, dokładny EOF, powtarzany EOF, seek przez
checkpoint i świeży stan oraz odmowę seek za końcem bez zmiany pozycji.
Runner `--public-sdk` wymaga jawnego potwierdzenia tej ścieżki;
nie zalicza zamiast niej poprzedniego prywatnego wzorca.

Ta opcja udostępnia dokładnie opisany model eksperymentalny. Nie stanowi
promocji do domyślnego ani automatycznego planera. Nie deklaruje zgodności
przebiegu PCM, faz IRQ, zgrupowanego refresh i obsługi zdarzeń z ASAP.
Zewnętrzne rendery ASAP potwierdzają wybór TIME i liczbę ramek; sam PCM
jest porównywany między dwiema ścieżkami CPU/POKEY Sauti. Ograniczenia
wcześniejszych audytów nadal obowiązują, w tym odróżnienie końca TIME od
naturalnego zakończenia i od punktu pętli.

Odbiór publicznej ścieżki:

| Zestaw | Build i częstotliwość | Konfiguracje | Porównane ramki PCM |
| --- | --- | ---: | ---: |
| Syntetyczne SDK: zegary/kanały/rate, reset/seek/EOF/repeat | ASan/UBSan/LSan, 8/48/192 kHz | 26 | 641 600 |
| Pełne TIME wszystkich pozycji `sap_service_subsongs.csv` przez SDK | -O2, 8 kHz | 9 | 13 507 920 |
| Pełne TIME Microx 3/4 przez SDK | ASan/UBSan/LSan, 8/48 kHz | 4 | 2 568 160 |

Pierwsza liczba PCM obejmuje baseline każdego z 26 przypadków, nie
sumuje dodatkowych odczytów repeat/seek. Cztery konfiguracje Microx
powtarzają dwie konfiguracje 8 kHz z osobnego builda.
Osiem rzeczywistych plików dostarcza dziewięć
wybranych podutworów. Vaxeen Poison przechodzi 388,56 s oraz wymianę
checkpointów. Każde pełne TIME ma niezależny render ASAP bez -t i zgodną
liczbę ramek. Nie jest to porównanie jego przebiegu dźwięku.
Wzorzec rzeczywistych plików wymaga materiału dłuższego niż 10 s z oknem
38 ramek; sam adapter nie ma tego ograniczenia i testuje także TIME 0
oraz brak TIME. Bezpośrednie baseline pełnych TIME rejestrują te same
84 193 PLAYER, 5045 niedokończonych obsług i zero pominiętych terminów,
co wcześniejszy prywatny odbiór.

Pełna bramka SAP przeszła ASan/UBSan/LSan, w tym dotychczasowe B/C/D/S/R,
standard/frame-restart/auto, GTIA/COVOX, wątki oraz replay RMT/SAP.
Opcjonalne wzorce oryginalnego ASAP potwierdziły 65 536 pełnych usług
stosowych i 32 768 granic zaakceptowanego IRQ. Nowa kontrola negatywna
pozostawia publiczny tag `service-stack`, lecz przekazuje flagę 0 do
wykonawcy. Rzeczywisty Microx 3 wtedy odpada na porównaniu PCM, a nie
samym tagu. Kontrola została wykonana na -O2 bez sanitizerów.
Źródła, testy i wzorce pozostały zamrożone podczas odbioru.

Odtworzenie pełnej bramki:
`SAP_ASAP_SOURCE_DIR=/katalog/asap sh tests/run_atari8_sap_tests.sh`.
Opcjonalny publiczny wzorzec z tego skryptu wybierają
`SAP_PUBLIC_SERVICE_STREAM_FILE`, `SAP_PUBLIC_SERVICE_SONG` (domyślnie 0)
i `SAP_PUBLIC_SERVICE_RATE` (domyślnie 8000). Jego binarium można przekazać
runnerowi z `--declared-time --public-sdk --asapconv /ścieżka/asapconv`.
Pozostałe argumenty i manifest są takie same jak w poprzednim etapie.

Logi i hashe: `build/sap-public-service-audit/sap-accepted.log`,
`group{0,1,2}-accepted/`, `microx-accepted/`, `negative-results.json`,
`source-inputs.json`, `inputs.json`, `tools.json`, `totals.json`.
Wzorce, kopie playerów i nagrania ASAP pozostają zewnętrzne; artefakty
odbioru są w ignorowanym build. Cel pełnej obsługi pięciu rodzin jest
nadal otwarty.

## RMT: pełne TIME przy odzyskiwaniu podutworów w SDK (2026-12-17)

<span style="color: #006A4E;">ukończone — rozszerzenie wzorca o osobne
czasy wejść, weryfikację rzeczywistej liczby ramek oraz wybrany odbiór
pełnych TIME. Odbiór całego korpusu 1534 modułów jest osobnym, trwającym
przebiegiem.</span>

`probe_atari8_rmt_recovered_host --per-entry-duration` przyjmuje po ścieżce
modułu argumenty `START_LINE:MILLISECONDS`, w kolejności indeksów
podutworów. Każde wejście otwiera przez domyślne odzyskiwanie SDK,
jawne `rmt.subsong.lines=auto` i ręczny start_line. Wszystkie trzy ścieżki
muszą odtworzyć pełen podany czas z identycznym PCM Sauti. Dotychczasowe
`--prefix` i `--duration-ms` zachowują swoje zakresy i zachowanie.
Nowy tryb przyjmuje także czas 0 oraz krótkie okna; rozmiar porównywanego
wycinka seek jest dopasowany do długości materiału. Czas 0 ma oddzielne
kontrole pustego EOF, resetu, dokładnego seek 0 i odmowy seek 1.

Runner `probe_atari8_rmt_default_corpus.py --full-duration` pobiera TIME
z nowej konwersji ASAP, a potem jednoznacznie kojarzy je z niezależnym
start_line z wrappera INIT. Nie zakłada, że numer wejścia SDK jest zawsze
tym samym numerem w referencji. Brak kompletnej listy czasów, niejednoznaczne
przypisanie lub czas poza zakresem opcji SDK pozostają niezweryfikowane;
pełny odbiór zwraca wtedy kod 1. Dotyczy to także wcześniejszych znanych
odrzuceń ASAP, zamiast uznawać je za pełne porównanie.

Wzorzec C raportuje dla każdego wejścia rzeczywisty indeks, start_line,
czas, liczbę ramek i liczbę kanałów. Runner sprawdza te liczby względem
całej żądanej listy. Zapisuje je w `pcm_entry_evidence`, a źródło czasu
w `pcm_time_basis=asap-time-by-start-line`. Sam kod 0 podprocesu nie
wystarcza do zaliczenia pełnego TIME. Kontrola negatywna wymusza 16 ms
we wzorcu, który nadal kończy się powodzeniem; runner wykrywa ją jako
`sdk-duration-evidence-error`, z kodem 1 i zerem zaliczonych pełnych wejść.

Odbiór wybranych rzeczywistych danych:

| Zestaw | Warunki | Zweryfikowany zakres |
| --- | --- | --- |
| Osiem wcześniej wybranych modułów, pełne TIME | -O2, PAL, 8 kHz | 7 modułów / 13 wejść, 6 615 968 ramek PCM; Dimos bez TIME z konwersji wyodrębnionego RMT |
| Pang Ingame 4, pełne TIME 40,432 s | ASan/UBSan/LSan, PAL, 8 kHz | 323 456 ramek PCM |
| Poprzedni prefiks całego wybranego zestawu | ASan/UBSan/LSan, PAL, 8 kHz | 8 modułów / 14 wejść, po 128 ramek |
| Firstie: osobne czasy 0/1/16/500 ms i stary jednolity czas 500 ms | ASan/UBSan/LSan, PAL, 8 kHz | zerowy/krótki EOF, reset, seek i zgodność starego interfejsu |

Liczby PCM oznaczają długość materiału na wejście; dodatkowe odczyty
trzech ścieżek, resetów i seek nie są doliczane. Pełne przypadki obejmują
Perplexity z siedmioma wejściami i głównym TIME 200,237 s, Atari Style
178,898 s, Flatfish 157,237 s i Firstie 135,296 s. Dwa z nich przekraczają
pojemność 16 checkpointów po 10 s; sprawdzane są odczyt całości, reset,
seek wewnątrz nagrania, nieudany seek bez zmiany pozycji, dokładny EOF
i końcowe okno odtwarzane ponownie po seek.

Koza Fighter zachowuje wcześniejszą rozbieżność map [0] wobec ASAP [0,7].
Retencjonowane wejście start_line=0 porównano przez jego TIME 22,462 s;
nie przywrócono błędnego wejścia 7 ani nie zaliczono całej mapy jako
zgodnej z ASAP. Dimos Quest nadal jest odrzucany przez ASAP, więc pełny
wybrany przebieg kończy się **kodem 1**, z
`full_duration_unverified_modules=1` i
`pcm_status=unavailable-reference-duration`. Pozostałe 13 wejść przechodzi
pełne TIME. Nie zmieniono tego wyniku w sukces całego zestawu. Poprzedni
krótki tryb nadal sprawdza spójność SDK Dimos i zachowuje kod 0 z jawnym
wyjątkiem referencji.

Czas podawany do SDK jest tu jawnym `rmt.duration_ms` pochodzącym z ASAP.
**To test pełnego zadeklarowanego czasu i wyboru podutworu, nie dowód
naturalnego końca, powtarzalności całego PCM ani zgodności przebiegu
z rendererem ASAP.** Domyślna granica cyklu sekwencji, jawna granica
cyklu sterowania instrumentami i brak granicy przy odtwarzaniu
nieskończonym pozostają odrębnymi kontraktami. Kod dekodera nie został
zmieniony. Po zmianie zewnętrznych wzorców nie powtarzano całej bramki
RMT; nowe ścieżki i zgodność poprzedniego interfejsu sprawdzono wskazanymi
odczytami pod sanitizerami.

Pełny korpus v1 zawiera 1052 RMT4 i 482 RMT8. Uruchomiony szerszy odbiór
stosuje ten sam kanoniczny runner osobno dla każdego z 1534 plików,
w czterech równoległych procesach. Każdy zachowuje własny raport,
log i status; nie pomija znanych wyjątków. Bieżące
`build/rmt-full-duration-audit/full-corpus/progress.json` ma
`complete=false`, dopóki cały przebieg nie zostanie zakończony.
Wyniki modułów dopisywane są do `results.jsonl`; końcowy `report.json`
powstaje dopiero po wszystkich przypadkach. Ten przebieg nie stanowi
jeszcze wyniku odbioru całego korpusu ani pozostałych wersji RMT.

Odtworzenie kanonicznym narzędziem:
`python3 tests/probe_atari8_rmt_default_corpus.py /katalog/rmt /ścieżka/recovery-host /ścieżka/asapconv raport.json --full-duration --jobs 4`.
Artefakty wybranego etapu: `build/rmt-full-duration-audit/selected-full.json/.log`,
`sanitized-full.json/.log`, `prefix-accepted.json/.log`,
`boundary-{0,1,16,500}-accepted.log`, `uniform-accepted.log`,
`negative-shortened.json/.log`, `source-inputs.json`, `inputs.json`,
`tools.json`, `totals.json` oraz kody wyjścia. Źródła, binaria i wzorce
pozostają zamrożone podczas pełnego odbioru.

Dodatkowa diagnoza Dimos zmienia interpretację wcześniejszego wyjątku.
Oryginalny `Dimos_Quest_Ingame.sap`, SHA256
`4a9a35dcaee67cf7046cae4223218959b47ce3c8b3572f4c3b9237c661add1d5`,
ma trzy podutwory i INIT=$37E9, PLAYER=$3403. Wrapper INIT wykonuje
`TAY; LDX $37F6,Y; LDA $37F9,Y; TAY; LDA #0; JMP $3400`.
Tablice wybierają bazy **$9C00, $AA66 i $AB97**, każdą z własnym
nagłówkiem RMT4. Wszystkie leżą w jednym załadowanym segmencie
$9C00–$ACB4. Poprzedni automatyczny wyciąg RMT obejmował ten cały segment,
a nie pojedynczy moduł wybrany przez kod oryginalnego INIT.

Na podstawie tych jawnych adresów utworzono osobne obrazy XEX:
$9C00–$AA65, $AA66–$AB96 i $AB97–$ACB4. Zawartość modułów nie jest
zmieniana; pliki dostają osobne granice ładowania. ASAP akceptuje każdy
z nich i odtwarza TIME **198,954 s, 3,068 s i 1,925 s**, dokładnie jak
trzy deklaracje oryginalnego SAP. Pochodzenie, wrapper, zakresy i hashe
zapisano w `dimos-components/provenance.json`. Nie dodano wyszukiwania
sygnatur ani zgadywania granic do dekodera. Wcześniejszy złożony wyciąg
nadal pozostaje w głównym korpusie z jawnym odrzuceniem konwersji;
wydzielone obrazy mają osobny odbiór i nie zastępują jego wyniku.
Zgodność z oryginalnym driverem SAP wymaga oddzielnego
porównania, niezależnie od poprawności standardowych składowych RMT.

Osobny pełny odbiór tych trzech wydzielonych obrazów również przeszedł:
**3 zgodne mapy wejść, 3 pełne TIME, 1 631 576 ramek PCM**, -O2/PAL/8 kHz,
przez wszystkie trzy ścieżki SDK, reset, seek i deklarowany EOF. Raport:
`dimos-components-full.json/.log`, kod 0. To dodatkowe dane o poprawnych
składowych, nie zmiana wyniku ani statusu wcześniejszego połączonego
wyciągu w podstawowym korpusie.

## RMT Dimos: pełne porównanie z oryginalnym driverem SAP (2026-12-17)

<span style="color: #006A4E;">ukończone — wszystkie trzy wydzielone
składowe Dimos mają zgodne migawki dziewięciu parametrów POKEY z
oryginalnym driverem SAP przez pełne zadeklarowane TIME.</span>

`compare_atari8_rmt_registers.py --reference-module ORYGINAL.sap` pozwala
teraz oddzielić plik wejściowy natywnego RMT od programu uruchamianego
przez zewnętrzny ASAP. `--song` wybiera podutwór tego oryginalnego SAP;
bez nowego argumentu pozostaje dotychczasowe porównanie tego samego
modułu. Plik referencyjny jest przekazywany bez zmian do `asapscan`.
Kod dekodera i jego profil nie są modyfikowane.

Wykorzystano trzy obrazy z poprzedniego audytu oraz oryginalny SAP
z INIT=$37E9, PLAYER=$3403 i przypiętym SHA256. Wstępne porównanie
1000 wierszy na część dało zgodność natywnego RMT, standardowego playera
ASAP i oryginalnego drivera SAP. Następnie oryginalny driver porównano
z natywnym RMT przez całe TIME:

| Podutwór oryginalnego SAP | Baza modułu | TIME | Zgodne migawki |
| --- | --- | ---: | ---: |
| 0 | $9C00 | 198,954 s | 9920/9920 |
| 1 | $AA66 | 3,068 s | 153/153 |
| 2 | $AB97 | 1,925 s | 96/96 |

Łącznie: **10 169 migawek i 91 521 zgodnych wartości**. Liczba migawek
wynika z ceil(TIME_ms × 1773447 / (312 × 114 × 1000)), dla PAL
oraz jednego ticku silnika na ramkę w tych modułach. Natywny dump
uruchomiono pod ASan/UBSan/LSan; zewnętrzny ASAP korzystał z istniejącego
przypiętego binarium. Bez różnic były AUDF1–4, AUDC1–4 i AUDCTL.
To migawki na granicach ramek: nie obejmują SKCTL, kolejności i czasu
zapisów wewnątrz ramki ani przebiegu PCM. Te ograniczenia pozostają
oddzielne od potwierdzonego odtwarzania danych utworów.

Kontrola negatywna zestawia natywną część 0 z podutworem 1 oryginalnego
SAP. Obie strony dostarczają 1000 wierszy i natywny dump kończy się kodem
0, lecz ścisłe porównanie zwraca kod 1 z różnicami rejestrów. Zgodność
starego interfejsu i jego bramki sprawdzono istniejącym
`test_atari8_rmt_full_duration_probe.py`: 58 przypadków wrapperów INIT,
ujemny przypadek ostatniego wiersza i brakujące/odrzucone referencje.
Nie powtarzano całej bramki RMT po tej zmianie argumentu narzędzia.

Przykład odtworzenia:
`python3 tests/compare_atari8_rmt_registers.py część1.rmt /ścieżka/asapscan /ścieżka/registers 153 --logical --strict --start-line 0 --song 1 --reference-module Dimos_Quest_Ingame.sap`.
Wyniki: `build/rmt-dimos-driver-audit/song{0,1,2}-accepted.log`,
`accepted.json`, `negative-wrong-song.log`, `gate-compatibility.log`
oraz manifesty hashy. Wcześniejszy połączony wyciąg RMT nadal ma własny
status odrzucenia konwersji; ten audyt potwierdza trzy rzeczywiste obrazy
i ich przypisanie do podutworów oryginalnego programu.

Długi odbiór całego korpusu został zakończony przez przerwanie sesji
narzędziowej. Po sprawdzeniu braku działającego procesu wznowiono go,
zachowując 58 ukończonych raportów. Ponowne użycie wymaga zgodności
hashy modułu, binariów i kanonicznego runnera; nieukończone przypadki
uruchamiane są ponownie, a wcześniejsze logi pozostają zachowane.
Oryginalny manifest oraz `resumes.jsonl` zapisują obie fazy odbioru.

Dodatkowe wznowienie korpusu RMT (2026-12-17): limit zapisu w `/tmp`
spowodował dwa komunikaty ASAP `error closing reference.sap` (Radixex
i Rain Bliss). Zachowano oryginalne raporty, logi i checkpoint.
Po potwierdzeniu zakończenia poprzedniego procesu wznowiono odbiór
z dedykowanym TMPDIR na dysku projektu, ponownie wykorzystując 230
kompletnych wyników ze zgodnymi hashami. Próby bez poprawnej referencji
są wykonywane ponownie; błąd środowiska nie jest wynikiem zgodności
dekodera. Stan i przyczyna wznowienia: `active-run.json`,
`quota-resume.json`, `full-corpus/resumes.jsonl`. Odbiór nadal trwa.

## VGM: częściowe pola i krótki nagłówek POKEY (2026-12-17)

<span style="color: #006A4E;">ukończone — poprawiona interpretacja częściowych pól i publiczna obsługa nagłówka POKEY z danymi od $B3; pełne bramki VGM/VGZ przechodzą dla NASM i portable.</span>

Dotychczasowy parser odrzucał prawidłowy nagłówek z początkiem danych
$B3, a częściowo obecne czterobajtowe pola traktował w całości jako zero.
Teraz zachowuje obecne młodsze bajty, uzupełniając zerami tylko brakujące
starsze bajty. Dotyczy to granicy danych poleceń oraz granicy dodatkowego
nagłówka: częściowy niezerowy zegar innego układu nie znika już podczas
walidacji, podobnie jak częściowy wskaźnik dodatkowego nagłówka.
Publiczne wykrywanie VGM również dopuszcza $B3. To poprawka obecnych
wersji 1.61/1.70/1.71; nie dodaje wersji ani rodziny formatów.

Podstawa: [specyfikacja VGM 1.71](https://github.com/vgmrips/vgmplay-legacy/blob/master/VGMPlay/vgmspec171.txt),
reguła zerowania nakładających się bajtów nagłówka, oraz niezależnie
[libvgm VGMPlayer::ParseHeader](https://github.com/ValleyBell/libvgm/blob/master/player/vgmplayer.cpp),
który zeruje bufor przed skopiowaniem faktycznie obecnego prefiksu.
Nie skopiowano kodu referencyjnego. ASAP nie jest referencją dla kontenera
VGM; w tym etapie właściwą referencją reguły formatu są te źródła.

Dane od $B3 pozwalają zachować trzy młodsze bajty zegara POKEY z pola
$B0. Brakujący czwarty bajt nie jest pierwszym poleceniem strumienia.
Dual POKEY wymaga czwartego bajtu zegara z bitem 30, więc obrazy dual
zaczynają dane najwcześniej pod $B4. Zakres częstotliwości pozostaje
192000–20000000 Hz; krótki nagłówek reprezentuje tylko jego część
mieszczącą się w trzech bajtach. ABI i istniejące profile są niezmienione.

Nowy odbiór obejmuje:

| Obszar | Dowód |
| --- | --- |
| Częściowe pola | 441 przypadków: trzy wersje, prefiksy 1/2/3 bajtów dziesięciu zegarów innych układów, granice danych i dodatkowego nagłówka, częściowe wskaźniki oraz niezmieniony wynik po odmowie |
| PCM i czasowanie | 144 konfiguracje, 76 620 ramek PCM: trzy wersje, cztery zegary i częstotliwości wyjściowe, pętle skończone/nieskończone, zgodny stan rdzenia, tick i cykl, seek do początku/środka/końca, EOF i odmowa seek poza końcem |
| Publiczny adapter i SDK | 165 porównań z niezależnie zbudowanym pełnym nagłówkiem: sześć granic danych, mono/dual, raw VGM, gzip 0/6/9 i dwa połączone człony gzip; poprawione względne wskaźniki GD3/pętli, tytuł, własność PCM, reset/seek/EOF i błędy alokacji |
| Regresja | Dwa pełne przebiegi ASan/UBSan/LSan, kod 0: NASM i PORTABLE=1; istniejące testy zegarów/głośności, metadanych, pętli, GD3, 145 wektorów gzip i 13 odmów, 24 porównania NOP/VGZ oraz 21 504 przypadki jądra overlap |

165 porównań wynika z 3 × (6 mono + 5 dual) × 5 reprezentacji wejścia.
Każda para przechodzi istniejący host testowy dla trzech trybów pętli.
Dostosowano go do wejścia raw: sprawdza rzeczywisty typ kontenera i dwa
punkty błędu alokacji, zachowując trzy dla VGZ. Starszy host zakładał
wejście gzip w pierwszym argumencie. Obrazy porównawcze przygotowuje
Python bez użycia parsera lub normalizatora Sauti.

Kontrola negatywna ze starym parserem odrzuca nową walidację częściowych
pól; wcześniejszy publiczny probe odrzuca poprawny obraz $B3. Zachowano
logi tych odmów. Kompilację początkowo zatrzymał limit /tmp, więc końcowe
bramki używają osobnych TMPDIR na dysku projektu. Pierwsze uruchomienia
regresji przerwano jawnie przed korektą publicznego probe i kontraktu
hosta; logi pozostają oddzielone od końcowego odbioru.

Polecenia odtworzenia: `sh tests/run_atari8_vgm_tests.sh` oraz
`PORTABLE=1 sh tests/run_atari8_vgm_tests.sh` z osobnymi ATARI8_VGM_OUT.
Artefakty: `build/vgm-compact-header-audit/accepted.log/.exit`,
`portable.log/.exit`, `before.log`, `before-sdk.log`,
`negative-probe.log/.exit`, `closure-inputs.json` i zachowane logi przerwanych prób.

To zgodność interpretacji nagłówka oraz równoważność dwóch reprezentacji
tego samego strumienia przez wspólny renderer Sauti. Nie dowodzi zgodności
analogowego PCM POKEY z niezależnym emulatorem lub sprzętem. Rdzeń
POKEY/PCM i pozostałe cztery rodziny pozostają bez zmian. Nie dodano
jądra obliczeniowego ani mechanicznej konwersji C do asemblera.


## LZSS POKEY: jawne niestandardowe profile tokenów — 2026-12-17

<span style="color: #006A4E;">ukończone — strumieniowy dekoder 114 odwracalnych
układów offset/length oraz minimum 1–16, nowe jądro NASM, jawny kodek SDK;
pełny odbiór NASM i portable przeszedł ASan/UBSan/LSan.</span>

Oryginalny producent [dmsc/lzss-sap](https://github.com/dmsc/lzss-sap),
commit `64d3542163a52899c1f4d3a23185f3f5395b7e92`, ujawnił zakres poza
trzema gotowymi presetami. Nowy `lzss-pokey-custom-experimental` jest
w domyślnym rejestrze, wymaga jawnego wyboru i parametrów
`lzss.offset_bits`, `lzss.length_bits`, `lzss.min_match`, `lzss.clock`.
Zakresy: offset 0–12, length 2–16, suma najwyżej 16, minimum 1–16.
Szerokość fizyczna zaokrągla sumę do 8/12/16. W gałęzi 12-bitowej
odrzucono offset >8: producent wykonuje wtedy przesunięcie o ujemną liczbę
bitów; nie uznano tego za odwracalny format. Uwzględniono wspólne półbajty,
nieużywane bity i zawinięcie maksymalnej długości w tokenie 16-bitowym.
Historia ma 1–4096 bajtów na rejestr, długość dopasowania sięga 65551.
Obsługa minimum 16 i długości >65535 nie obcina licznika do 16 bitów.

To rozszerzenie jednej z pięciu rodzin. Dotychczasowy dekoder, rozmiary
jego stanu i kodeki presetowe pozostają niezmienione. Nowy SysV NASM
rozpakowuje pola tokenu i wylicza długość; istnieje odpowiednik portable.
Nie przepisywano mechanicznie działającego C. Wspólny POKEY/PCM oraz
silniki RMT, SAP, VGM i MPT są niezmienione. Nie zmieniono publicznego ABI.

| Obszar | Dowód końcowy, osobno NASM i PORTABLE=1 |
| --- | --- |
| Jądro dopasowań | 119 537 664 porównania wszystkich 65536 słów × 114 układów × 16 minimów, dodatkowo odmowy, NULL, bity zapasowe, atomowość i granica 65551 |
| Oryginalny kompresor | 7328 dokładnych porównań rejestrów i EOF: 114 × 16 × current/legacy × normal/-e oraz 32 długie przypadki; krótkie przypadki każdego układu/minimum muszą faktycznie zawierać kopie, nie tylko literały |
| PCM i sterowanie | 976 konfiguracji PAL/NTSC przy 8 kHz, FASTPLAY 1; 50 656 ramek PCM porównanych z nieskompresowanymi rejestrami SAP-R; seek początek/środek/ostatnia/koniec, EOF, reset, loop, fragmentacja, WOULD_BLOCK i rollback nieudanego seek |
| Stan i limity | 26 konfiguracji alokacji, jedna alokacja i brak mapowania pełnego wejścia; maksimum dopasowania current/legacy, historia jednobajtowa, strażniki, odmowa późnego błędu bez zmiany historii/wyjścia, limity, błędy alokacji/I/O i przywracania czytnika |
| Regresja presetów | Pełna dotychczasowa bramka, w tym 300 zewnętrznych porównań rejestrów/EOF oraz 288 porównań PCM, obok nowej macierzy |
| Domyślny rejestr | `make test-maktabasauti-lzss-custom`, kod 0, sanitizer i kontrola wycieków, błędne parametry, publiczny read/reset/seek i dotychczasowa semantyka błędów SDK |

Adapter pobiera skompresowane bajty przez okno 21 bajtów. Przydziela na
żądanie jeden blok: stan (zmierzone 2240 bajtów na x86-64) plus 9×okno
historii dla wejścia nieprzewijalnego albo 18×okno dla przewijalnego;
max 39104/75968 bajtów, bez bufora całego wejścia lub rozwiniętego utworu.
Ogólne bufory czytnika SDK są dodatkowe. Drugi bank służy wyłącznie
transakcyjnemu seek. Ramka zapisuje najwyżej dziewięć komórek historii
dopiero po wszystkich walidacjach, bez kopiowania 36 KiB przy każdej ramce.
Nieudany seek odtwarza fizyczną pozycję czytnika; błąd jej przywrócenia
blokuje read błędem I/O. Istniejący SDK utrzymuje błąd seek (także
WOULD_BLOCK) do udanego seek/reset, a WOULD_BLOCK podczas read jest
wznawialny. Nie zmieniano tego wspólnego kontraktu.

Nadal obowiązują: jawny zegar i profil, mono, limit wejścia 8 MiB,
budżet najwyżej miliona ramek, domyślnie 30000; przekroczenie nie jest EOF.
Bez `lzss.frames` długość jest nieznana. Niejednoznaczne ogony `-e`
z trwającymi kopiami wymagają dokładnej liczby ramek. Nie ma sumy
kontrolnej ani automatycznego rozpoznawania; błędne parametry mogą dać
inny poprawny strumień. Seek/reset/loop wymagają przewijalnego wejścia.

Kontrole negatywne na osobnych kopiach wykryły: obcięcie licznika kopii
do 16 bitów oraz użycie tego samego banku historii przy seek. W drugim
przypadku porównanie PCM wykryło uszkodzenie kontynuacji po odmowie seek.
Obie odmowy wynikają z asercji testowych, nie błędu kompilacji.
Probe odrzucił także pomocniki zwracające zero bez kompletnego dowodu
rejestrów lub PCM. Wstępne błędy ścieżek kontroli negatywnych i wcześniejsze
próby diagnostyczne zachowano osobno; nie są dowodami końcowymi.

Odtworzenie: `LZSS_SAP_ENCODER=/path/to/lzss sh tests/run_atari8_lzss_tests.sh`
oraz to samo z `PORTABLE=1`, osobnymi `ATARI8_LZSS_OUT`,
`ATARI8_LZSS_CUSTOM_OUT` i TMPDIR na dysku projektu.
Artefakty: `build/lzss-custom-audit/accepted.log/.exit`,
`portable.log/.exit`, `default-accepted.log/.exit`, `source-inputs.json`,
`negative/` i manifesty dowodów. Źródło producenta `src/lzss.c` ma SHA-256
`4a5cb226a4510f690f737691276d4686a969b37c5a394d2506ed6499aaf7c6c1`.
Nie dołączono obcego kodu ani muzyki.

Zakres dowodu: niezależny producent kompresji oraz równoważność dwóch
reprezentacji rejestrów przez renderer Sauti. To nie jest niezależny wzorzec
analogowego PCM POKEY, pomiar sprzętu ani ukończony audyt rzeczywistych
historycznych LZSS. ASAP pozostaje wzorcem dla rodzin, które obsługuje;
nie zastępuje źródłowego producenta tego formatu. Nie zadeklarowano pełnej
gotowości pięciu rodzin. Równoległy pełnoczasowy audyt RMT trwa dalej,
z zachowanymi zamrożonymi źródłami i wcześniejszymi wynikami.

## SAP i ASAP — skrócone TIME i porównanie archiwum ASMA, 2026-12-17

<span style="color: #006A4E;">Ukończono porównanie metadanych 6337 plików
i 8349 podutworów z oryginalnym ASAP oraz test 288 wariantów nagłówka.</span>

Specyfikacja SAP opisuje czas z dwukropkiem. Oryginalny ASAP w funkcji
`DurationParser_Parse` przyjmuje również jedną lub dwie cyfry samych sekund
i opcjonalny ułamek. Sauti rozpoznaje ten wariant w SAP B/C/D/S/R.
Pozostaje ścisła kontrola końca wartości, najwyżej trzech cyfr ułamka
i zakresu 00–59 po dwukropku. Osadzone metadane RMT zachowują dawną
gramatykę. Klucze nadal rozpoczynają się w pierwszej kolumnie, wymagane
są CRLF. Dopuszczono spacje i tabulatory wokół argumentu. Odstępy
wewnątrz cudzysłowów są zachowane, wewnętrzny tabulator jest odrzucany.

Porównanie z niezmienionym asap.c o SHA-256
`08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72`
objęło liczbę i domyślny indeks podutworów, kanały, NTSC, okres wywołań,
czas i LOOP każdego podutworu. Wszystkie wartości zgodziły się na lokalnym
ASMA. W tym zbiorze nie znaleziono skróconego TIME. Rozszerzenie sprawdzono
osobno na 4 typach × 4 separatorach × 9 czasach × 2 stanach LOOP.
Poprzedni parser odrzucił pierwszy z tych nagłówków. Publiczny adapter B
dał identyczne 1200 ramek przy 48 kHz dla `0.025` i `00:00.025` po wyborze
drugiego podutworu przez DEFSONG. Sprawdzono EOF, ostatnie 17 ramek po
seek oraz reset. SAP R zachował długość wynikającą z rejestrów także
przy TIME jednej milisekundy i ośmiu błędnych wariantach czasu.

Odtworzenie wymaga ustawienia `SAP_ASAP_SOURCE_DIR` na katalog z asap.c
i asap.h podczas `sh tests/run_atari8_sap_tests.sh`. Po tej kompilacji
`find /path/to/asma -type f -iname '*.sap' | build/sap-regression/header-reference --corpus`
porównuje listę plików z wejścia standardowego. Pusta lista jest błędem.
Przy własnym `ATARI8_SAP_OUT` należy użyć tego katalogu zamiast domyślnego.
Weryfikacja archiwum dotyczy nagłówków. Pełny przebieg PCM całego ASMA
i niezależna weryfikacja analogowego brzmienia pozostają otwarte.

Pełna regresja SAP z ASan, UBSan i kontrolą wycieków zakończyła się kodem 0.
Rozszerzone przypadki SAP R oraz końcowy tryb archiwalny uruchomiono
również osobno z tymi samymi sanitizerami. Log regresji znajduje się
w `build/sap-header-audit/gate.log`.

## VGM i VGZ — odczyt czasu oraz granic pętli, 2026-12-17

Publiczny adapter udostępnia `vgm.total_ticks`, `vgm.loop.start_ticks`,
`vgm.loop.length_ticks`, `vgm.loop.base` i `vgm.loop.modifier` przez
istniejące get_tag. Pierwsze trzy liczby pochodzą z walidacji strumienia
poleceń, także przy zerowych licznikach w nagłówku. Obejmują pierwszy
przebieg w jednostkach 1/44100 s. Liczba powtórzeń i częstotliwość PCM
nie wpływają na te wartości. Bez punktu pętli dostępny jest tylko czas
całkowity. Zgodnie z vgmspec171.txt pola 0x7E i 0x7F oznaczają odpowiednio
liczbę ze znakiem i mnożnik w szesnastych częściach z domyślną wartością 16.
Odczyt nie zmienia jawnej polityki powtórzeń ani ABI.

Test z 735 taktami wstępu i 882 taktami pętli obejmuje 16 kombinacji
wartości Base i Modifier oraz trybów odtwarzania. Sprawdza skrajne wartości
ze znakiem, domyślny mnożnik, brak pętli, błędne GD3, zachowanie po
wyzerowaniu źródła, zbyt krótki bufor i brak dodatkowej alokacji.
Poprzedni adapter nie przeszedł testu publicznego odczytu długości pętli.
Porównania obrazów raw i gzip sprawdzają wszystkie pięć tagów również
po odtworzeniu PCM, przed kolejnym seek. Test dotyczy osi czasu pliku
i metadanych. Nie dostarcza niezależnego pomiaru analogowego POKEY.

<span style="color: #006A4E;">Oba przebiegi sh tests/run_atari8_vgm_tests.sh
z ASan/UBSan/LSan zakończyły się kodem 0 dla NASM i PORTABLE=1.</span>
Objęły m.in. 165 porównań nagłówków krótkich i pełnych, 24 przypadki
z NOP oraz testy GD3 i pętli. Logi są w build/vgm-timeline-audit/.

## 2026-12-17 — LZSS POKEY z rzeczywistych zrzutów SAP

<span style="color: #006A4E;">Osiem źródeł, 128 strumieni rejestrów,
320 przebiegów adapterów i 53 191 240 zgodnych ramek PCM.</span>

Nowy test `tests/probe_atari8_lzss_songs.py` przyjmuje pliki mono
SAP R w tempie obrazu albo wskazane podutwory wykonywalnego SAP.
W drugim przypadku oryginalny asapscan -d daje jeden zrzut rejestrów
na klatkę. Pobieramy tyle całych klatek, aby pokryć zadeklarowany TIME.
Końcowa klatka może więc wykraczać poza TIME o mniej niż jeden okres obrazu.
Konwerter `tests/convert_atari8_asapscan_sapr.py` obsługuje teraz także
`--ntsc`. Sprawdza znaczniki czasu z dokładnością ich zapisu do setnych
sekundy. Zegar źródła NTSC to 1789772 Hz według asapscan.c, zegar
renderera Sauti to 1789773 Hz. PAL używa 1773447 Hz. Sprawdzono pominięte
i powtórzone wiersze, mylny zegar, ucięte dane i kolejność kanałów.

| Wejście | Wiersze | Porównania adapterów | Ramki PCM łącznie |
| --- | ---: | ---: | ---: |
| Fruity_Pete_Ingame_4 (0), Pharaohs_Curse (0, NTSC), Bike (1), Sky_Computer_Network (0), Please_Change_This_Title (1) | 976 | 200 | 5 987 840 |
| Dimos_Quest_Ingame (2), Perplexity (3) | 255 | 80 | 1 636 520 |
| Lokalny plik test.sapr, SHA-256 `d5c9a253e7c29d84b5145f56e7d401d5c4cf8249ed080b64ed116408ca8aec5a` | 7100 | 40 | 45 566 880 |

Pierwsza grupa przeszła ASan/UBSan/LSan, pozostałe dwie kompilację
zoptymalizowaną -O3. Licznik PCM sumuje pierwsze przebiegi adapterów
i pomija ponownie odczytane próbki testów seek i reset. Przejście na
wspólny konwerter czasu zweryfikowano przez identyczność wszystkich
wierszy wejściowych, oczekiwanych rejestrów i liczby próbek pierwszej
i trzeciej grupy. Druga grupa przeszła bezpośrednio przez nowy konwerter.

Oryginalny dmsc/lzss-sap w wersji 64d3542163a52899c1f4d3a23185f3f5395b7e92
kompresuje każdy zrzut w profilach 8/12/16 i 10+6 z minimum 3,
w wersjach current i legacy, ze zwykłym zakończeniem i -e.
Przed porównaniem niezależnie uwzględniamy upraszczanie bitów AUDC przez
producenta. W samym test.sapr zmieniło się 9794 bajtów. Dla presetów
sprawdzamy adapter buforowany, strumieniowy i konfigurowalny. Dla 10+6
sprawdzamy adapter konfigurowalny. Zwykłe zakończenie nie dostaje liczby
wierszy. Przy -e podajemy dokładną liczbę. W każdym przypadku sprawdzamy
rejestry i EOF, pełny aktywny PCM przy 8 kHz, ostatnie 17 próbek po seek
oraz początek po resecie. Czas wynika z liczby klatek i zegara PAL/NTSC.

Odtworzenie po `sh tests/run_atari8_lzss_custom_tests.sh` za pomocą
`python3 tests/probe_atari8_lzss_songs.py /path/to/lzss build/lzss-custom-regression/0 --asapscan /path/to/asapscan --sap /path/to/Bike.sap 1 --sapr /path/to/test.sapr`.
Opcje wejścia można powtarzać. Nie dołączono muzyki ani obcego kodu.
To porównanie reprezentacji skompresowanej z SAP R przez wspólny renderer.
Nie odtwarza zmian wewnątrz klatki, w tym trzech wywołań na klatkę
w Perplexity. Nie dowodzi identyczności z oryginalnym wykonaniem SAP,
analogowym POKEY ani zgodności archiwum dawnych plików LZSS.

## 2026-12-17 — zakończony pełnoczasowy audyt korpusu RMT

<span style="color: #006A4E;">Sprawdzono komplet 1534 raportów modułów,
1937 wejść oraz 1562083504 zgodne ramki PCM w oknach TIME.</span>
Zweryfikowano unikalność i kompletność indeksów, hashe wszystkich obrazów,
binariów oraz 16 zamrożonych źródeł i zasobów. Dla każdej pozycji sprawdzono
oddzielny raport, indeks utworu, linię startową, przypisany TIME i liczbę
próbek. Przy 8 kHz każde wejście daje dokładnie TIME_ms×8 ramek.

| Wynik | Moduły |
| --- | ---: |
| Mapa wejść zgodna z ASAP | 1532 |
| Koza Fighter, znany dodatkowy wpis ASAP w obszarze nazw | 1 |
| Dimos Quest Ingame, ASAP odrzuca połączony obraz | 1 |
| Pełne okna PCM porównane | 1533 |
| Brak pełnego TIME referencyjnego | 1 |

Koza Fighter sprawdza poprawne wejście 0 przez 22462 ms. Dodatkowy
wpis ASAP 7 w danych nazw nie jest zaliczany jako poprawny podutwór.
Dimos pozostaje odmową, więc **zbiorczy kod końcowy wynosi 1**.
Jego trzy wydzielone części i oryginalny driver mają oddzielne wcześniejsze
dowody opisane powyżej, które nie zmieniają wyniku połączonego obrazu.

Przebieg jest zoptymalizowany, PAL, 8 kHz. Porównuje domyślne,
automatyczne i jawne otwarcie SDK, fragmentację odczytu, reset, seek,
odmowę seek poza końcem oraz jawny czas i EOF. Odtwarzanie PCM przez
cały korpus nie jest porównaniem z PCM oryginalnego ASAP. ASAP dostarcza
niezależną mapę INIT i TIME, natomiast przebiegi PCM Sauti korzystają
ze wspólnego silnika. To dowód zgodności ścieżek i czasu. Analogowe
brzmienie, wszystkie czasy zapisów wewnątrz ramki i naturalne granice
pętli nadal wymagają osobnego odbioru.

Dowody są w `build/rmt-full-duration-audit/full-corpus/`, szczególnie
`report.json`, `progress.json`, `results.jsonl`, `cases/` i nowym
`accepted-evidence.json`. SHA-256 końcowego raportu wynosi
`4a2b245b4beb0e961b3101315f57123be84bb81e85e40cc4ed9ef32a81341749`.
Uwzględniono 230 ponownie wykorzystanych kompletnych przypadków.
Pierwotny manifest zachował hash pierwszego sterownika odbioru.
Aktualny sterownik jest przypięty przez ostatni wpis `resumes.jsonl`,
z hashem `db1ad1673b192a405c9d60510bfe248b61e38de8e5a993f561dd63f421f1be68`.
Nie reinterpretowano przerwanych prób i błędów /tmp jako sukcesów.
Cały cel pięciu rodzin pozostaje nieukończony.

## 2026-12-17 — niezależna diagnoza PCM jawnych podutworów RMT/SAP

<span style="color: #006A4E;">Rozszerzono narzędzie porównawcze
o jawny podutwór i sprawdzono 15 wejść czterech rzeczywistych modułów.</span>
To zakończony etap diagnostyki, nie poprawka brzmienia ani deklaracja
ukończenia rodziny. Kod biblioteki i wspólny renderer nie zmieniły się.

`tests/probe_atari8_rmt_sap_pcm.py --subsong N` przekazuje ten sam indeks
obu wywołaniom ASAP i obu rendererom Sauti. Odczytuje niezależną mapę
ze sprawdzanych instrukcji INIT oryginalnego wrappera ASAP. Diagnostyczny
renderer RMT korzysta z istniejącej mapy odzyskanych wejść i zgłasza
rzeczywistą linię startową. Rozbieżność z INIT przerywa porównanie przed
wyliczeniem korelacji. Bez nowej opcji zachowano dotychczasowe zachowanie.
Obsługa mapy referencyjnej pozostaje ograniczona do klasycznego RMT v1.

| Moduł | Sprawdzone indeksy | Linie INIT ASAP | Kanały |
| --- | --- | --- | ---: |
| Please Change This Title | 0–2 | 0, 37, 39 | 1 |
| Turbo Snail | 0–3 | 2, 23, 26, 29 | 1 |
| Borek in ASCII World | 0–3 | 0, 5, 12, 15 | 2 |
| Train | 0–3 | 0, 9, 15, 26 | 2 |

Każde wejście obejmuje 3 sekundy w PAL przy 48 kHz: łącznie 2160000 ramek
na każdą ścieżkę, 23 przebiegi kanałów. RMT i wygenerowany SAP dają
**identyczny PCM w oryginalnym ASAP** dla każdego wskazanego indeksu.
Sauti używa domyślnej inicjalizacji rendererów, natywne RMT dodatkowo
opcji `--timed-writes`. Nie dopasowywano przesunięcia ani polaryzacji.
Jeden przebieg kanału jest cichy we wszystkich ścieżkach; jego korelacja
pozostaje `null`, nie jest zastępowana oceną sukcesu.

| Miara względem ASAP, 22 nieciche kanały | Natywny RMT Sauti | Wykonywalny SAP Sauti |
| --- | ---: | ---: |
| Korelacja próbek, min–max | −0,7124…0,6337 | −0,5470…0,7152 |
| Korelacja obwiedni RMS w oknach 100 ms, min–max | 0,8208…0,99998 | 0,8939…0,99998 |

Wyniki ujawniają pozostające różnice fazy, inicjalizacji lub renderowania;
same korelacje nie rozstrzygają ich przyczyny. Bliska obwiednia nie dowodzi
identyczności próbek, poprawności analogowej ani zgodności pełnego TIME,
pętli, seek/reset czy każdego podutworu archiwum. Tych trzechsekundowych
prób nie dolicza się do pełnoczasowego audytu jako niezależnie zgodnego PCM.

Osiem testów narzędzia obejmuje rozbieżną konwersję referencyjną,
nieprawidłowy kształt PCM, routing indeksu we wszystkich ścieżkach,
odmienną linię natywnego renderera i indeks poza mapą ASAP. Nowy test
`tests/test_atari8_rmt_pcm_renderer.py` sprawdza rzeczywisty renderer
mono/stereo na syntetycznych wejściach 0 i 255, różniących się PCM,
oraz po siedem niepoprawnych selektorów. Zmieniono syntetyczną obwiednię
na zależną od nuty: standardowy wzorzec z częstotliwością bezwzględną
mógł dawać identyczny PCM mimo wyboru innej nuty. Ten test jest w bramce
RMT. Odbiór skoncentrowany na rendererze przeszedł także ASan/UBSan/LSan;
rzeczywiste porównania czterech modułów używają kompilacji zoptymalizowanej.
Przeszły też dotychczasowe próby niezależności głosów przy zmianie AUDCTL
oraz równoważności PCM v0/v1 dla mono i stereo na zmienionym rendererze.
Nie powtarzano pełnych bramek pięciu rodzin przy zmianie wyłącznie narzędzi.

Dowody lokalne: `build/rmt-sap-selected-pcm/accepted.json`, osobne raporty
i logi każdego wejścia oraz `renderer-sanitized.log`. Manifest wiąże
hashe modułów, raportów, narzędzi i binariów. SHA-256 manifestu:
`794ae98aad6af06533f13598a261ab6e4c5bac8adeefaf8279c48fd4923840e2`.
ASAP pozostaje zewnętrznym narzędziem; nie dołączono obcego kodu ani muzyki.

```sh
python3 tests/probe_atari8_rmt_sap_pcm.py /path/to/module.rmt \
  /path/to/rmt-render /path/to/sap-render /path/to/asapconv \
  --subsong 1 --seconds 3 --timed-writes --json /path/to/result.json
```

## 2026-12-18 — SKCTL $23 również w profilu SAP B/C

<span style="color: #006A4E;">Usunięto odrzucanie SKCTL $23 podczas
INIT/PLAYER SAP B/C; pełna bramka SAP i oryginalne wzorce CPU ASAP
przeszły ASan/UBSan/LSan.</span> To rozszerzenie istniejącego profilu audio
bez urządzenia SIO, dotąd stosowanego tylko dla ciągłych D/S. Nie dodaje
transmisji szeregowej, serial IRQ, nowej rodziny ani zmiany ABI.

W `atari8_machine.c` wybór obsługi $23 obejmuje teraz także maszynę
host-scheduled. Surowe SKCTL, licznik żądań, lustra rejestru i adresowanie
drugiego POKEY zachowują dotychczasowy kontrakt. B/C nadal odrzucają
nieobsługiwane bity IRQEN; ich maskowanie pozostaje ograniczone do
wcześniejszego profilu ciągłego. Zwykła maszyna i prywatny rdzeń POKEY
pozostają ścisłe. Tryby spoza dotychczasowej obsługi nadal dają błąd.
Zmiana dotyczy wyboru profilu, nie jądra obliczeniowego ani konwersji C do ASM.

Negatywna kontrola na poprzedniej maszynie odrzuca host-scheduled zapis.
Poprzedni renderer SAP przerywa także wykonanie własnego programu B
na INIT, PC=$2025, przy zapisie $D22F=$23. Pierwszą próbę tego starego
renderera przerwało dodatkowo ograniczenie LeakSanitizer/ptrace; nie jest
ona zaliczana do odbioru. Osobny log z wyłączonym tylko LSan zachowuje
właściwą odmowę I/O. Końcowy pełny odbiór działał z włączonym LSan.

| Test | Faktyczny zakres |
| --- | --- |
| Maszyna | Zwykła / host-scheduled / ciągła / oba znaczniki, mono/stereo; lustra SKCTL, zachowane liczniki, IRQEN $F8 i nieobsługiwane SKCTL $33 |
| Strumień SAP | 72 pary B/C, mono/stereo, PAL/NTSC, 8/44,1/192 kHz, zapis w INIT / PLAYER / obu. Bitowo identyczny PCM $03/$23, znana długość, własność obrazu wejściowego, cztery pozycje seek, reset i EOF. 703008 ramek pierwszego odczytu na każde ustawienie, bez sumowania ponownych odczytów seek/reset |
| Publiczny adapter | 48 par przy 8 kHz, domyślny utwór 1 i jawny 0 z różnymi TIME, tag wyboru, PCM, własność wejścia, końcowy seek, reset i EOF. 34560 ramek pierwszego odczytu na ustawienie |
| Oryginalny ASAP | 24 pary własnych programów przy 8 kHz, 23040 ramek na ustawienie. Identyczność $03/$23 w ASAP, poprawny kształt i aktywność mono/stereo. Nie jest to identyczność Sauti–ASAP |
| Kontrolowane warianty drivera RMT | Atari Style (stereo, wejście 0) oraz Please Change This Title (mono, wejścia 0–2), po konwersji oryginalnym ASAP do SAP. Cztery wejścia po 2 s / 48 kHz: 384000 ramek na ustawienie i renderer. Każdy renderer osobno daje bitowo identyczny PCM $03/$23 |

W kopiach drivera RMT zmieniono dokładnie jeden bajt: operand LDY #$03
w `rmt_silence` na #$23. Są to kontrolowane warianty, nie odnalezione
historyczne pliki z taką zmianą. Zmieniany segment zaczyna się pod $0390;
operand jest pod $0665 dla stereo i $065E dla mono. Następujące zapisy
SKCTL i LDY #$08 pozostają bez zmian, podobnie jak całe dane modułu.
Nie porównuje się tu próbek między rendererami: wcześniejsze różnice
brzmienia/fazy Sauti względem ASAP pozostają otwarte. Nie uruchomiono
ponownie pełnego korpusu RMT ani nie wyprowadzono zgodności wszystkich
przełączeń zegarów lub SIO z tych krótkich prób.

Pełna bramka SAP obejmuje także CPU/IRQ/NMI, B/C/D/S/R, GTIA/COVOX,
200 równoległych sesji w 10 wątkach, adaptery, replay RMT/SAP oraz
oryginalne wzorce CPU ASAP: 719712 przypadków COVOX, 65536 wywołań
stosowych i 32768 granic RTI/IRQ/PLAYER. Wspólne CPU, POKEY i PCM nie
zmieniły się; pozostałych pełnych bramek rodzin nie powtarzano dla
lokalnej korekty wyboru profilu maszyny. Cel pięciu rodzin pozostaje aktywny.

Dowody lokalne: `build/sap-skctl-audit/`, szczególnie `full.log`,
`focused-sanitized.log`, `before.log`, `before-program-no-lsan.log`,
`asap-canonical/report.json` i `rmt-driver-pairs/report.json`.
Odtworzenie wzorca ASAP: wygenerować własne pliki przez
`test_atari8_sap_skctl /nowy/katalog`, następnie
`python3 tests/probe_atari8_sap_skctl_reference.py /nowy/katalog /path/to/asapconv /nowy/wynik`.
Opcja `SAP_ASAPCONV` w bramce SAP wykonuje ten krok we własnym, nowym
katalogu dla każdego uruchomienia. Obcy player, źródła ASAP i muzyka
nie są dołączane do biblioteki.


## 2026-12-18 — niezależny renderer VGM POKEY

<span style="color: #006A4E;">Ukończono odbiór czasu i publicznego SDK
24 par własnych VGM/VGZ przy użyciu oryginalnego libvgm/MAME.</span>

Macierz obejmuje mono/dual, PAL/NTSC, 8/44,1/48 kHz i 0/2 dodatkowe
pętle: 230344 ramki pierwszego odczytu na wariant NASM/portable,
identyczny PCM kontenerów i obu jąder VGZ, własność wejścia, chunking,
seek/reset i EOF. Obie macierze przeszły ASan/UBSan/LeakSanitizer;
pełna bramka NASM, wraz z obserwatorem nagłówków z przypiętego libvgm,
także zakończyła się powodzeniem. Błędna oczekiwana długość jest odrzucana.

To nie odbiór rzeczywistego archiwum: stare linki VGMRips zwracają 410,
a nowa strona HTML zamiast ZIP. Niskie korelacje niezależnego PCM
pozostają diagnozą. Trzy osobne czyste tony mają zgodne częstotliwości,
ale prawie przeciwną polaryzację. Nie zmieniono wspólnego POKEY ani ABI.
Szczegóły, przypięty wzorzec, ograniczenia i odtwarzanie:
[ATARI8_VGM_PCM_AUDIT.md](ATARI8_VGM_PCM_AUDIT.md).
Cel pięciu rodzin, w tym dalszy odbiór SAP i RMT, pozostaje aktywny.


## 2026-12-18 — rozstrzygnięcie polaryzacji STIMER

<span style="color: #006A4E;">Ukończono: sprzętową regresję sumowania
po STIMER oraz diagnozę różnic fazy względem MAME/libvgm i ASAP.</span>

Sauti ustawia surowe przerzutniki na 1, zgodnie z Altirra Hardware
Reference 2026-01-02, s. 107–108; przypięty MAME/libvgm ustawia je na 0.
Nowa regresja obejmuje 768 konfiguracji i 13741056 zegarów, wszystkie
maski kanałów, ton/volume-only, oba dzielniki, PAL/NTSC i istniejące dwa
profile resetu. Cały plik testów POKEY przeszedł ASan/UBSan/LeakSanitizer;
wydzielona funkcja odrzuca mutanta resetującego wyjścia do 0.

Pięć własnych SAP-B po 1 s / 48 kHz potwierdza sprzętowe znoszenie
zsynchronizowanych kanałów 1+3 w Sauti; oryginalny ASAP w tej próbie
sumuje je jak 1+2. Nie dopasowano POKEY do uproszczeń wzorca, nie zmieniono
renderera ani ABI. Ten wynik wyjaśnia część różnic referencji i nie
rozstrzyga pozostałych pełnych PCM RMT/SAP ani szumu. Pozostałe rodziny
nadal wymagają dalszego odbioru.
Szczegóły: [ATARI8_POKEY_STIMER_POLARITY.md](ATARI8_POKEY_STIMER_POLARITY.md).

Pełna bramka SAP z `SAP_ASAPCONV` przeszła ASan/UBSan/LeakSanitizer,
łącznie z nową opcjonalną diagnozą, adapterami i replay RMT/SAP.
Manifest: `build/pokey-stimer-polarity-audit/accepted-evidence.json`,
SHA-256 `71023b555725a890cc032cd7b40317f944fbb79f40209ef672bb2df61336fdd1`.


## 2026-12-18 — pełna diagnoza Vaxeen Photographic względem ASAP

<span style="color: #006A4E;">Rozszerzono niezależną diagnozę obwiedni
rzeczywistego SAP-D z 3 s do pełnego okna TIME 152,88 s.</span>

Plik `asma/Composers/Oscadal_Filip/Vaxeen_Photographic.sap` ma SHA-256
`ff8acb7e1e823b623b4310a35daa6ad669f8f882b010b6cfba9f4f4e804c29a2`.
Standardowy scheduler nadal kończy się błędem budżetu; niczego nie
zamieniono automatycznie na EOF ani nie przełączano modelu podczas gry.
Jawne frame-restart i service-stack przechodzą pilot 15 s, z korelacją
obwiedni względem ASAP odpowiednio 0,983522 i 0,975808.

Oryginalny ASAP i natywny Sauti w jawnym service-stack wyrenderowały
po 7338240 ramek mono przy 48 kHz przez całe okno TIME. W 153 koszykach
RMS korelacja wynosi 0,961806, poziom Sauti −0,6494 dB względem ASAP;
żaden koszyk nie jest cichy. Korelacje w pełnych oknach 30 s wynoszą
0,925927…0,983762, a w ostatnich 10 koszykach 0,974412. Sauti wykonało
7623 wywołania PLAYER bez pominiętych terminów; 629 usług nie zakończyło
się przed kolejnym terminem i zachowało rzeczywisty stos modelu.

Pierwsze trzy koszyki nadal dają −0,551854 w service-stack i −0,024257
w frame-restart, dokładnie jak historyczny pilot. Nie jest to dowód
nowej poprawki: zmienność tych RMS wynosi tylko 0,0965% / 0,1138%
po stronie Sauti i 0,1761% w ASAP. Tak krótka, niemal stała seria słabo
charakteryzuje zgodność utworu. Narzędzie `compare_atari8_sapb_pending.py`
pokazuje teraz liczbę koszyków i zmienność RMS obok niezmienionej korelacji.
Nie ustala progu zaliczenia brzmienia ani nie koryguje próbek.

To zoptymalizowane przebiegi diagnostyczne bez sanitizerów, natywny
renderer z CPU Sauti, nie nowy odbiór publicznego SDK. Okno jest równe
TIME z tagiem LOOP i ucięte na żądanej granicy: **nie jest naturalnym
końcem ani nowym dowodem EOF/seek/reset**. Nie porównano bitowo PCM
niezależnych rendererów i nie promowano service-stack do domyślnego trybu.
Kod produkcyjny pozostał niezmieniony. Pełny odbiór pięciu rodzin jest otwarty.

Dowody: `build/sap-photographic-audit/full/{report.json,envelope.log,asap.wav,service.wav}`,
`pilot.json`, `standard.log`, `reproduce.csv` i `evidence.json` w katalogu audytu.
Manifest ma SHA-256 `8694fce54f6673fb9be412d133dc89077d3dbf550b35936107a64d56d3651a8d`.
Odtworzenie po osobnym zbudowaniu renderera i uzyskaniu ASMA/ASAP:

```sh
python3 tests/compare_atari8_sapb_pending.py /path/to/asma-parent \
  build/sap-photographic-audit/reproduce.csv --asap /path/to/asapconv \
  --renderer /path/to/sap-render --all --declared-duration \
  --frame-restart --stack-service
```

Archiwum ma zawierać `asma/Composers/...`. Muzyka i obcy renderer nie
trafiają do repozytorium. Dotychczasowe dowody publicznego service-stack
pozostają osobnymi wynikami; nie zastępuje się nimi niezależnego PCM.


## 2026-12-18 — rzeczywiste VGM POKEY z pięciu paczek

<span style="color: #006A4E;">Ukończono odbiór 30 rzeczywistych VGM/VGZ
oraz 42 pełnych konfiguracji czasu/pętli przez SDK i niezależny libvgm.</span>

Publiczna migawka VGMRips 2024-05-18 w Internet Archive zawiera Tetris
Atari Arcade (14 utworów dual), Commando Atari 7800 (10 mono), Xevious
Atari 5200 (1 mono), Mario Bros Atari 5200 (4 mono) i Mr. Robot Atari
400/800 (1 mono). Katalog i pięć paczek pobrano przez Range, z kontrolami
CRC; muzyka pozostaje poza repozytorium. Katalog sum źródeł jest w
`tests/vgm_pokey_corpus_sources.json`.

Przy 8 kHz odebrano 23432760 ramek pierwszego odczytu, licząc osobno
VGZ i niezależnie rozwinięty VGM. Wszystkie 30 pierwszych przebiegów i
12 konfiguracji z dodatkową pętlą zachowują identyczny PCM obu kontenerów,
pełne długości, własność wejścia, seek/reset i EOF. Oryginalny libvgm
potwierdził wszystkie 42 długości; 14 par total/loop samples Tetrisa
potwierdził też osobno pobrany katalog VGMRips.

Pełna macierz korzystała z O2 bez sanitizerów. ASan/UBSan/LeakSanitizer
obejmuje wszystkie 30 realnych VGZ w NASM i portable (dokładne bajty,
granice, limity, ucięcia) oraz pełne publiczne przypadki Tetris Credit
(2460 ramek) i Xevious z dodatkową pętlą (106936 ramek). Nie powtarzano
wszystkich PCM dla portable, bo renderer jest wspólny, a rozwinięte bajty
obu jąder są identyczne.

Surowe korelacje PCM z libvgm wynoszą −0,942205…0,855491, bez korekt fazy
lub gain. Zgodność brzmienia pozostaje otwarta, podobnie jak inne
częstotliwości na rzeczywistym materiale i realne extra-header 1.70/1.71.
To odbiór konkretnej migawki, nie wszystkich możliwych VGM ani całego celu.
Nie zmieniono kodu produktu w etapie VGM.
Szczegóły: [ATARI8_VGM_REAL_CORPUS.md](ATARI8_VGM_REAL_CORPUS.md).
Manifest: `build/vgm-real-corpus-audit/real-corpus-evidence-v2.json`,
SHA-256 `d8f4d184f979e17bd1c9f0bfad308b20a42fbe942293bb5c8e1b362bcff9a184`.


## 2026-12-19 — automatyczny wybór stosowego SAP-D

<span style="color: #006A4E;">Ukończono: sap.scheduler=auto wybiera
service-stack dla D z PLAYER po pełnym ograniczonym preflight TIME.</span>

Nie używa nazw ani hashy plików i nie przełącza schedulera w trakcie gry.
Cache zachowuje dodatkową flagę modelu; tag SDK wynika z faktycznego
wyboru strumienia. Jawne modele, domyślne standard i stare bool-only
selektory zachowują poprzednie zachowanie. Publiczne ABI nie zmienia się;
nie włączono eksperymentalnych timingów STIMER/slow IRQ POKEY.

Pełna bramka SAP przeszła ASan/UBSan/LeakSanitizer. Jawny i automatyczny
model przeszły 52 konfiguracje / 1283200 ramek push-reference. Końcowy
osobny przebieg z sanitizerami obejmuje także późny JAM, TIME 0/brak,
limit i wszystkie wymagane alokacje. Native cold/hit/reset/seek zachowują
model; negatywny mutant odrzucający flagę w cache jest wykrywany.

W rzeczywistym korpusie 657 plików / 707 wejść przeszło pełny preflight
przy 8 kHz i limicie 1 h na utwór: 98890341 ms TIME, 791122728 policzonych
ramek, nie pełnego PCM. Każde wejście porównało także 37 początkowych
ramek z jawnym modelem. Po zamierzonym wznowieniu z 2 na 8 procesów
zweryfikowano i zachowano 212 ukończonych wyników oraz sprawdzono resztę;
wszystkie źródła i tożsamość sondy zweryfikowano po zakończeniu.

Publiczne auto odebrano przez pełne PCM, tagi, własność, checkpoint/fresh
seek, reset i deklarowane EOF: Photographic 0 / 48 kHz / 7338240 ramek,
Microx 3 / 8 kHz / 110640 i Microx 4 / 8 kHz / 256240. Kontrola Microx 3
zachowuje stare jawne wywołanie sondy. To porównania SDK i natywnego Sauti,
nie niezależnego PCM; TIME LOOP nie jest naturalnym końcem. Dwa pliki
korpusu wymagają podniesienia domyślnego limitu preflightu ponad 600000 ms.
Cel pięciu rodzin pozostaje aktywny.
Szczegóły: [ATARI8_SAP_AUTO_SERVICE.md](ATARI8_SAP_AUTO_SERVICE.md).
Manifest: `build/sap-auto-service-audit/accepted-evidence.json`,
SHA-256 `be4dde5716a19d8e3a97f956017a3ba17a0d4d0ddae5574e39230fd4e7a68d3f`.

### 2026-12-19 — domyślny wybór modelu SAP według typu

<span style="color: #006A4E;">Ukończono: publiczny SAP SDK wybiera domyślnie
service-stack dla D z PLAYER, bez kosztownego preflightu całego TIME.
Jawne standard/auto oraz prywatne natywne API bool zachowują znaczenie.</span>

Nowa opcja `format` jest równoważna brakowi opcji. B/C/S i D bez PLAYER
zachowują standard, R odtwarzanie rejestrów. Nie zmieniono backendu,
CPU, POKEY, struktur ani numeru ABI. Wybór odpowiada regule SAP_D
`ASAP_Call6502Player` i wcześniej odebranemu modelowi stosowemu Sauti.

Pełna bramka SAP przeszła ASan/UBSan/LeakSanitizer. Publiczna macierz
obejmuje teraz 136 konfiguracji, 2622848 ramek natywnego wzorca: cztery
wybory, PAL/NTSC, mono/stereo, 8/44,1/48/192 kHz, repeat, seek/reset,
checkpoint i EOF. Końcowy osobny przebieg dodaje TIME 0 do kontroli
pięciu alokacji, braku TIME, błędu CPU w read oraz zgodności jawnego
standard. Mutant przywracający stary default jest wykrywany.

Wszystkie 707 wejść w 657 rzeczywistych plikach przeszły publiczne
default/format z limitem preflightu 0: długości, tagi, początkowe PCM
i reset; po 26159 ramek porównania na wybór. Zestaw i hashe pokrywają
się z wcześniejszym pełnym preflightem, a backend pozostaje identyczny.
Nie powtarzano jego 27,47 godzin emulowanego TIME. Pełne SDK/push PCM,
seek/reset/EOF sprawdzono dla Photographic default / 48 kHz / 7338240,
Microx 3 format / 8 kHz / 110640 i Microx 4 default / 8 kHz / 256240,
z dodatkową kontrolą starego jawnego wywołania Microx 3.

To odbiór wyboru i cyklu życia SDK; nie niezależne PCM całego korpusu,
naturalne zakończenia TIME LOOP ani pełna zgodność sprzętowa. Pozostałe
rodziny nadal wymagają pracy. Szczegóły:
[ATARI8_SAP_FORMAT_DEFAULT.md](ATARI8_SAP_FORMAT_DEFAULT.md).

Manifest: `build/sap-format-default-audit/accepted-evidence.json`,
SHA-256 `bdd977f3777e36ce8a198b95985e4bbeb55903f1b1d235b121b34de8e01cc475`.

## 2026-12-19 — wspólny POKEY: IRQST a fizyczna linia IRQ

<span style="color: #006A4E;">Ukończono: potwierdzenie IRQEN czyści
IRQST natychmiast, ale aktywna linia IRQ pozostaje do następnego zegara.
Rozdzielono stan rejestru i pinu, bez zmiany chwil ustawiania IRQST.</span>

Odzyskano brakujące źródło C012294 z publicznego AAE, commit
`be236d421a45cc205fc1c3786fe1cb7387c7c901`. Hash c012294.c to
`4d74730bdab1dddae9b870176051aac290df6d0528766bb5d8c26b659428dd5a`,
.h `03eb6b6c984eb8598fddb412b26b2a686be6d15d07caa876270c79cf97c0c32d`:
oba identyczne z wcześniej użytym slow-filter-audit. Śledzone są tylko
metadane źródła w `tests/atari8_pokey_reference_sources.json`, nie obcy kod.
Pobranie potwierdziło tożsamość blobów niezmiennego drzewa Git.

Pilot timer 1 / AUDF=7 wykazał po IRQEN=0 prawidłowe puste statusy,
ale linię 0/1 w Sauti/C012294. Następny zegar wyrównywał ją do 0/0.
Nowy wewnętrzny irq_hold zachowuje pin przez granicę zapisu, również
przy powtarzanych zapisach i step(0). Nie zmieniono masek, serial IRQ,
ABI MaktabaSauti, miksera ani czasów zdarzeń timera. To korekta granicy
CPU-visible, nie jądro wymagające NASM lub mechanicznego przepisywania C.

Nowy test samowystarczalny sprawdza 160 konfiguracji norm, timerów,
profili zegara, AUDF, kopii/resetu, ponownych i odrzucanych zapisów.
Niezależna macierz ma 1280 konfiguracji, 949184 zegary i 961984 obserwacje
IRQST/IRQ, bez wstrzykiwania faz i zatrzasków. Test rzeczywistej magistrali
CPU obejmuje 12 przypadków PAL/NTSC mono/stereo i profili strict/SAP host/
SAP continuous. Stary rdzeń kompiluje się i nie przechodzi nowego testu.
Stary helper IRQ zachowuje sprawdzanie IRQST; nie wymaga już nieprawdziwej
identyczności rejestru i pinu po zapisie. Relację sprawdza osobna macierz.

Pełne bramki pięciu rodzin, w tym MPT/MPD/MD1/MD2 NASM i portable,
mają odbiór ASan/UBSan/LSan; dodatkowy końcowy test CPU obejmuje macierz
dodaną po kompilacji jego wersji w SAP. Pełny Photographic / 0 / 48 kHz
z publicznym default: 7338240 ramek, PCM push/SDK, własność, tagi,
checkpoint/fresh seek/reset i deklarowane EOF; 7623 PLAYER, 0 pominiętych
terminów i 629 niedokończonych usług, jak w poprzednim etapie.
Nie jest to niezależny PCM ani naturalny koniec TIME LOOP.

Zakres nie rozstrzyga wcześniejszych różnic fazy/brzmienia RMT–ASAP ani
pozostałych szczegółów POKEY. Nie uruchomiono ponownie wszystkich dawnych
opcjonalnych macierzy C012294, które mierzą IRQST, nie tę granicę pinu.
Szczegóły i źródła: [ATARI8_POKEY_IRQ_PAD.md](ATARI8_POKEY_IRQ_PAD.md).

Manifest: `build/pokey-reference-recovery-audit/accepted-evidence.json`,
SHA-256 `e15282be9037d75d78e6464f5245e04f2ae68deb4d00be8cd1da73272bcb426a`.


## 2026-12-19 — RMT, rejestrowy INIT referencji i jednoczesny split/clock

<span style="color: #006A4E;">Zakończono wąską poprawkę zachowania
niekońcowych liczników przy jednoczesnym rozłączeniu szybkiej pary
i przejściu na wolny zegar. Pełny korpus 3874 okien RMT: 148 naprawionych,
0 nowych niezgodnych; wynik 3850 zgodnych / 24 niezgodne.</span>

Nowy kontrolowany początek referencji wymaga tylko zapisów SKCTL/STIMER
i zegarów; nie wstrzykuje faz ani nie zmienia domyślnego startu SDK.
Obejmuje 1937 wejść 1533 modułów, oba harmonogramy, do 5 s skracanych
do TIME, raw/filter i poziom cyfrowy niezależnego C012294. Połączony Dimos
nadal niedostępny; fałszywy dodatkowy wpis Koza nie jest wejściem testu.
To porównanie chipa na rzeczywistych natywnych zapisach, nie niezależne
obliczenie całego playera ani pełny PCM wszystkich TIME.

Pełna macierz 43776 konfiguracji poprawia 1954 przypadki bez nowych
niezgodnych przypadków i kategorii. Nadal ma 11726 niezgodnych,
w tym 11478 z niezgodnym prefiksem: `--strict` nie jest zaliczony.
Obowiązkowa regresja 231 wybranych profili ma złote odciski wyłącznie
z C012294: 462 przebiegi PAL/NTSC, 1045376 zegarów; stary rdzeń odpada.
Odtworzenie referencji z sanitizerami daje te same wartości. Wybrane
IRQST nie stanowią dowodu pełnego czasowania każdej krawędzi IRQ.

Pełne bramki pięciu rodzin przeszły ASan/UBSan/LSan; MPT/MD1/MD2 w NASM
i portable. Rzeczywiste A/B czterech modułów z ASAP nie daje ogólnej
poprawy obwiedni: 0 poprawionych kanałów o >0,01, 1 pogorszony, średnia
zmiana −0,0013452. Nie dopasowywano przesunięcia ani polaryzacji.
Pozostałe 24 okna i ograniczenia są jawnie wymienione w
[raporcie](ATARI8_RMT_REGISTER_INIT.md). Bez nowych pól ABI, alokacji,
miksera ani przepisywania działającego C na asembler.

Manifest: `build/rmt-register-init-audit/accepted-evidence.json`,
SHA-256 `0e2ea417bfc3dc3f5539cac1d0b8282ca9f795cb3380c1c25940a89510d62990`.


## 2026-12-19 — pobrane AUDF i ostatnie wysokie zdarzenie

Kolejna granica fast-pair split zachowuje już pobrane bajty AUDF i wysokie
zdarzenie z jednym zegarem do wykonania. Niezależna macierz 229824
konfiguracji naprawia 3977 przypadków bez nowych przypadków niezgodnych;
pełna macierz nadal nie przechodzi. Nowe złote próby PAL/NTSC i referencja
z sanitizerami są zgodne, stary rdzeń odpada. Pełny korpus RMT: 3853 zgodne / 21 niezgodnych okien, trzy naprawione,
bez nowych przypadków niezgodnych i kategorii sygnałów. Bramki wszystkich
rodzin przeszły ASan/UBSan/LSan; MPT osobno NASM/portable. Zakres, niezależne A/B
z ASAP i pozostałe ograniczenia opisuje
[ATARI8_POKEY_SPLIT_RELOAD.md](ATARI8_POKEY_SPLIT_RELOAD.md).


<span style="color: #006A4E;">Odbiór etapu zakończony: zachowanie pobranego
AUDF i oczekującego wysokiego wyjścia przy split/clock. Publiczne SDK
trzech rzeczywistych modułów przeszło okna 20 s, chunking, reset, seek
z checkpointem i EOF jawnej długości: 480000 ramek na ścieżkę.</span>
Nie zaliczono naturalnych końców tych utworów ani niezależnego brzmienia.
A/B z ASAP: dla rozłożonych zapisów brak zmiany PCM, dla jednoczesnych
zmiana jednego z czterech kanałów i średnia delta obwiedni −0,00223535.
Manifest: `build/rmt-remaining-audit/accepted-evidence-final.json`,
SHA-256 `400bc623d0d374c9b90cbaae96fc932eeec707341dcfafe583decf0227b61059`.


## 2026-12-19 — wysoki borrow przed pobraniem AUDF

Rozłączenie fast pair z wysokim zdarzeniem za 2..3 zegary zachowuje teraz
zawinięty niski licznik i pierwotny termin pobrania wysokiego AUDF.
Macierz C012294: 8068 naprawionych spośród 229824 konfiguracji, bez nowych
niezgodnych przypadków i kategorii. Nadal strict nie przechodzi.
96 referencyjnych profili / 192 PAL/NTSC ma 457982 zgodne zegary;
skompilowany stary rdzeń nie przechodzi. Referencja i ponowne generowanie
złotych wartości przeszły sanitizery. Spośród 21 poprzednio niezgodnych
okien rzeczywistych RMT prototyp naprawia 12. Pełny korpus zakończony: 3865 zgodnych / 9 niezgodnych okien, bez nowych
niezgodnych przypadków i kategorii. Pełne bramki pięciu rodzin przeszły
sanitizery; MPT osobno NASM/portable. Nie zaliczono niezależnego brzmienia.
[Raport](ATARI8_POKEY_PENDING_HIGH.md) zawiera zakres i artefakty.


<span style="color: #006A4E;">Odbiór poprawki zakończony: zachowanie
niskiego zawiniętego licznika i wysokiego borrow z pobraniem AUDF przed
jego pierwotnym wyjściem. 12 naprawionych okien RMT, 0 nowych niezgodnych;
SDK siedmiu wejść Perplexity ma zgodne PCM/chunki/reset/seek/EOF.</span>
Próba SDK ma 365104 ramki na ścieżkę, dwa okna do 12 s i pięć pełnych
TIME, bez niezależnego PCM lub naturalnego końca. Dodatkowe 576 odtworzeń
kopii w porcjach zegarów przeszło sanitizery. Wszystkie 480 przesunięć
zapisu AUDF względem split przeszły niezależny model O2. Osobny prototyp
filtra Giana ma obiecującą macierz, lecz pozostaje poza biblioteką.
Manifest: `build/rmt-pending-high-audit/accepted-evidence.json`,
SHA-256 `7101998343cb16a99e4503d780c4e0479071bf73d122ddb29e1be8cfd381f233`.


## 2026-12-19 — szybki niski kanał pary jako zegar filtra

Wariant filtra dla Giana zachowuje wcześniejszy termin próbki niskiego
kanału szybkiej pary 3/4, także dla borrow rozpoczętego przed STIMER.
Split/clock: 58451 naprawionych konfiguracji z 229824, bez nowych błędnych
przypadków i kategorii; nadal 1541 niezgodnych. Nowa niezależna macierz
STIMER przechodzi wszystkie 145920 konfiguracji z sanitizerami. Istniejąca
bramka zegara również przeszła. Pełny korpus: 3867 zgodnych / 7 niezgodnych okien, dwa naprawione,
bez nowych błędnych przypadków i kategorii. Bramki wszystkich pięciu
rodzin przeszły sanitizery; MPT NASM/portable. Niezależnego brzmienia
nie zaliczono. Bez nowych pól ABI,
alokacji, zmiany początku SDK lub miksera. Szczegóły:
[ATARI8_POKEY_FAST_FILTER.md](ATARI8_POKEY_FAST_FILTER.md).


<span style="color: #006A4E;">Odbiór filtra zakończony: oba harmonogramy
Giana zgodne cyfrowo, 0 nowych niezgodnych w pełnym korpusie. Publiczne
SDK przez pełne deklarowane TIME 97,551 s / 780408 ramek ma zgodne
ścieżki PCM, chunki, reset, seek i EOF jawnej długości.</span>
Obowiązkowe 320 referencyjnych odcisków sprawdza 291840 przebiegów
PAL/NTSC i 19407360 zegarów; stary rdzeń odpada. Ponowne generowanie
wyłącznie z C012294 i końcowa bramka zegara przeszły sanitizery.
Niewielkie ujemne delty obwiedni A/B z ASAP nie uzasadniają zaliczenia
poprawy brzmienia. Osobny prototyp niskiego borrow pozostaje w build.
Manifest: `build/pokey-fast-filter-audit/accepted-evidence.json`,
SHA-256 `73d078b9b88ae1911418d23834e0c5bbf0d74f4df76c2834bdf04945430ef547`.


## 2026-12-19 — końcowy niski borrow przy wolnym impulsie

Prototyp granicy Cantaloopatari zachowuje końcowe niskie zdarzenie i wysoki
bajt przy distance=1 bez zmiany dzielnika. Osiągalna macierz 13056
przełączeń: 11387 naprawionych, 0 nowych niezgodnych; oba dzielniki,
bez wstrzykiwania stanu. Zmiana dzielnika zachowuje identyczny stary wynik
12012 niezgodnych; pierwszy zbyt szeroki prototyp odrzucono. Nowe złote
regresje PAL/NTSC mają 192 przebiegi i 1722176 zegarów, stary rdzeń odpada.
Pełny korpus: 3870 zgodnych / 4 niezgodne okna, trzy naprawione,
bez nowych błędnych przypadków i kategorii. Bramki wszystkich pięciu
rodzin przeszły sanitizery, MPT NASM/portable. Niezależnego brzmienia
nie zaliczono.
Szczegóły: [ATARI8_POKEY_WRAP_EDGE.md](ATARI8_POKEY_WRAP_EDGE.md).


<span style="color: #006A4E;">Odbiór granicy końcowego niskiego borrow
zakończony: naprawiono Cantaloopatari, Code Name Chips Challenge i Slob
ur ass on mi shiti di w odpowiednich harmonogramach. Pełne SDK dwóch
pierwszych przez deklarowane TIME ma zgodne PCM/chunki/reset/seek/EOF.</span>
Próba SDK ma 1993216 ramek pierwszego przebiegu na każdej z trzech
wspólnych ścieżek, bez niezależnego PCM lub dowodu naturalnego końca.
A/B z ASAP w domyślnym początku renderera nie zmienia PCM obu modułów
w oknach 5 s; nie zaliczono poprawy brzmienia. Pozostałe okna to Quite
a sad song, Yo Falcons, Sadeness i Im sure. Osobny prototyp dzielnika
nadal nie przechodzi pełnego okna Sadeness i pozostaje poza biblioteką.
Manifest: `build/pokey-wrap-edge-audit/accepted-evidence.json`,
SHA-256 `bcb5dcd0d7639e26483f5789033966ef15a8eed1f3397a026f85c2d87913003d`.


## 2026-12-19 — niezależny szybki zegar i zmiana dzielnika

Dwie granice Sadeness: wybór szybkiego zegara bierze wcześniejszy dzielnik,
a przeładowanie pending borrow przy powrocie na wolny maskuje też impuls
z kolejki mux. Macierze po 700416 konfiguracji: 63482 i 3985 naprawionych,
0 nowych niezgodnych przypadków i kategorii; powrót nadal ma 28830 błędnych.
508 złotych profili PAL/NTSC przechodzi 811758 zegarów, stary rdzeń odpada.
Pełny korpus: 3871 zgodnych / 3 niezgodne okna, Sadeness naprawione,
bez nowych błędnych przypadków i kategorii. Bramki wszystkich pięciu
rodzin przeszły sanitizery, MPT NASM/portable. Niezależnego brzmienia
nie zaliczono.
Szczegóły: [ATARI8_POKEY_FAST_DIVIDER.md](ATARI8_POKEY_FAST_DIVIDER.md).


<span style="color: #006A4E;">Odbiór zmian niezależnego zegara i dzielnika
zakończony: Sadeness zgodne cyfrowo w pełnym korpusie. Publiczne SDK
przeszło całe deklarowane TIME 139,267 s / 1114136 ramek w obu
harmonogramach: simultaneous i staggered.</span>
Każdy harmonogram sprawdza trzy wspólne ścieżki, PCM/chunki/reset/seek/
checkpointy/odrzucony seek/EOF jawnej długości. Nowa sonda staggered używa
istniejących kontroli SDK, bez zmiany starej sondy i biblioteki. A/B z ASAP
nie zmienia PCM w domyślnym początku renderera, nie zalicza poprawy brzmienia.
Pozostają Quite a sad song, Yo Falcons i Im sure oraz znane przypadki
szerokiej macierzy powrotu na wolny zegar. Osobny prototyp niskiego borrow
pozostaje poza biblioteką.
Manifest: `build/pokey-fast-divider-audit/accepted-evidence.json`,
SHA-256 `5f9dbbe34605875095a4dc43ba854bdd441e88d2de2772ca6ec7a9995ce7bb04`.


## 2026-12-19 — niski borrow w toku przy wolnym impulsie

<span style="color: #006A4E;">Odbiór zakończony: rdzeń zachowuje borrow
z 2..4 zegarami do wyjścia na distance=1 bez zmiany dzielnika, rozdziela
wysoki bajt i maskuje stary impuls. Pełny korpus: 3874/3874 zgodnych
okien, trzy naprawione, zero nowych błędnych przypadków i kategorii.</span>
51072 osiągalne przełączenia: 43732 naprawione, zero nowych błędnych;
pełny sweep naprawia dalsze 82, lecz nadal ma 1411 niezgodnych. Nowe
regresje PAL/NTSC mają 192 przebiegi i 1028840 zegarów, stary rdzeń odpada.
Pełne bramki wszystkich pięciu rodzin przeszły ASan/UBSan/LeakSanitizer,
MPT osobno NASM/portable. Trzy moduły przeszły pełne deklarowane TIME
w publicznym SDK, oba harmonogramy, PCM/chunki/reset/seek/checkpoint/
odrzucony seek/EOF: 4324672 ramki pierwszego przebiegu na każdą ścieżkę.
Połączony Dimos pozostaje osobno niedostępny; zbiorczy kod korpusu to 1.
Niezależne A/B ASAP nie zmienia PCM w domyślnym początku renderera.
Nie zaliczono niezależnego brzmienia ani całego celu. Następną luką jest
weryfikacja rzeczywistych zapisów i czasowania oryginalnego playera oraz
początku odtwarzania, obok znanych przypadków szerokiej macierzy POKEY.
Szczegóły: [ATARI8_POKEY_LOW_PENDING.md](ATARI8_POKEY_LOW_PENDING.md).
Manifest: `build/pokey-low-pending-audit/accepted-evidence.json`,
SHA-256 `76c7a27f2de51f13b81a5400df74ad0598a34534bf54220b0c4b11310b304a4f`.


## 2026-12-19 — oryginalne zapisy ASAP bez szacowania końca instrukcji

<span style="color: #006A4E;">Gotowa opcjonalna sonda `PokeyPair_Poke`:
przechwytuje także indeksowane/pośrednie zapisy, RMW, STX/STY i adresy
lustrzane. Kontrole PAL/mono i NTSC/stereo zachowują identyczny PCM
obserwowany/zwykły/asapconv oraz sprawdzają komplet zdarzeń.</span>
Trzy rzeczywiste RMT i ich konwersje SAP, wejście 0, po 1 s: identyczne
ślady odtwarzania ASAP RMT/SAP i PCM, 500 wywołań, 9000 zapisów na ścieżkę.
Native staggered zachowuje kolejność i wartości; simultaneous ma zgodne
końcowe rejestry przy innej kolejności. Jawne początki czasu dają +8 zegarów
względem dispatchu oraz −1 względem końca PlaySong. Bez dopasowania fazy,
korekty defaultu lub zaliczenia dokładności zegarowej i PCM Sauti.
Następny krok: uzgodnić konwencję cyklu i uwzględnić rzeczywisty INIT,
rozszerzając próbę poza trzy sekundowe wejścia. Pełny cel pozostaje otwarty.
[Raport, odtwarzanie i ograniczenia](ATARI8_ASAP_WRITE_TRACE.md).


## 2026-12-19 — zegar zapisów i zachowanie pochodzenia borrow

<span style="color: #006A4E;">Zakończono etap uzgodnienia czasu staggered
z oryginalnym ASAP: 1890 rzeczywistych zapisów zgadza się bez dopasowania
przesunięcia; CPU i trwałe próby potwierdzają zakończony cykl zapisu.</span>
POKEY zachowuje niski wrap, fizyczny wysoki licznik oraz waveform i filtr
przez łączenie, rozłączanie, dzielnik, szybki powrót i STIMER. Odrzucono
wariant, który przechodził korpus, lecz wprowadzał regresję kolejnych zapisów.
Końcowe 3874/3874 okna są zgodne po kontrolowanym Init; Dimos osobno
niedostępny, zbiorczy kod 1. Nowe złote próby: 1328 PAL/NTSC i 18274076
zegarów. Pełne bramki pięciu rodzin przeszły sanitizery, MPT NASM/portable.
Pięć modułów / sześć wejść przeszło pełne TIME w SDK w obu harmonogramach:
7462672 ramki pierwszego przebiegu na ścieżkę, PCM/seek/reset/checkpoint/EOF.
Szeroki split nadal ma 447 niezgodnych, dalsze zmiany 5610; niezależne
analogowe PCM, rzeczywisty INIT i pełny cel są otwarte. Na prośbę użytkownika
po tym etapie praca zostaje wstrzymana.
[Zakres, odtwarzanie, odrzucone prototypy i manifest](ATARI8_RMT_WRITE_DEADLINES.md).
