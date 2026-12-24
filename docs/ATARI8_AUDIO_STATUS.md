2026-12-24: [porównanie z ASAP na całych zbiorach](ATARI8_ASAP_SPECTRUM.md).
Rejestry POKEY z pierwszych 500 klatek są identyczne w 1755 z 1755 plików SAP
typu C, 1529 z 1534 modułów RMT i 3798 z 3824 plików SAP typu B. Większe
różnice typu B to głównie nuty losowane przez program. `Chromatics.sap`
(PLAYER, który nie wraca) gra teraz do końca. Nagrań ze sprzętu nadal brak.

2026-12-23: czas utworu RMT liczy `atari8_rmt_song_time`. Jeden takt prędkości
to jedna klatka, 312 linii PAL. Szybszy engine skraca utwór tylko wtedy,
gdy koniec wyznacza obwiednia. Na 1557 modułach korpusu milisekundy i
flaga pętli są takie jak w ASAP. Koza Fighter zostaje przy jednym wejściu,
a jego 22462 ms zgadza się z pierwszym utworem ASAP. To nie jest naturalny
koniec odtwarzania. Adapter podaje ten raport jako `rmt.subsong.N.time_ms`
i `rmt.subsong.N.time_loop`. Zapisane TIME w `rmt.song.N.time` zostaje
tekstem metadanych. Otwarcie bez TIME nadal bierze limit cykli.
PLR/TUN i niezależne PCM pozostają otwarte.

2026-12-23: [RMT v2 — długość ścieżki 256](ATARI8_RMT_V2_SONG_MAP.md).
Bajt długości 0 oznacza 256 wierszy. Obieg `$3d` o głośności zero zostaje
wejściem. Przy `SONGS 3` lista to 0, 2 i 4. Ta sama sekwencja z długością
1 daje tylko 2 i 4, a `SONGS 3` jest wtedy odrzuceniem. Otwarcie bez mapy
zaczyna w linii 0 na 200 ms. PCM zgadza się z jawną mapą i z v1 od linii 0,
a różni się od startu w linii 2. Drugi utwór przez 101 ms zgadza się z v1
od linii 2. `SONGS 4` pozostaje odrzuceniem. Biblioteka bez zmian.
PLR/TUN i niezależne PCM pozostają otwarte.

2026-12-23: [RMT v2 — placeholder o głośności zero](ATARI8_RMT_V2_SONG_MAP.md).
Dwa obiegi grają samo `$3d` o głośności zero. Przy `SONGS 2` lista to 4 i 6.
Te obiegi nie są wejściami i nie zasłaniają późniejszych utworów. Od linii 0
wiersz zostaje na głośności zero. PCM od linii 4 przez 200 ms zgadza się
z jawną mapą i z v1, a różni się od startu w linii 0. Drugi utwór przez
101 ms zgadza się z v1 od linii 6. Na RMX1 `atari8_rmt_default_line` zostaje
przy 0. `SONGS 3` pozostaje odrzuceniem. Biblioteka bez zmian. PLR/TUN i
niezależne PCM pozostają otwarte.

2026-12-23: [RMT v2 — nuta i głośność na kanałach](ATARI8_RMT_V2_SONG_MAP.md).
Linia 0 łączy nutę o głośności zero z głośnością innego kanału. Przy
`SONGS 2` lista to 2 i 5. Ta para nie jest wejściem. Linie 2 i 3 kładą
te zdarzenia na jeden kanał i zostają wejściem. Linia 5 gra nutę 15.
PCM od linii 2 przez 200 ms zgadza się z jawną mapą i z v1, a różni się
od startu w linii 0. Drugi utwór przez 101 ms zgadza się z v1 od linii 5.
Na RMX1 `atari8_rmt_default_line` zostaje przy 0. `SONGS 3` pozostaje
odrzuceniem. Biblioteka bez zmian. PLR/TUN i niezależne PCM pozostają
otwarte.

2026-12-23: [RMT v2 — cicha linia wchodzi w pętlę](ATARI8_RMT_V2_SONG_MAP.md).
Linia 0 gra pętlę, linia 2 jest pusta i skacze do tej pętli. Przy `SONGS 2`
lista to 0 i 2. Pusta linia, która wchodzi w brzmiącą pętlę, zostaje
wejściem. Pierwszy wiersz od linii 2 nie ma nuty, drugi jest nutą linii 0.
PCM przez 200 ms zgadza się z jawną mapą i z v1 od linii 0, a różni się od
startu w linii 2. Drugi utwór przez 101 ms zgadza się z v1 od linii 2.
`SONGS 3` pozostaje odrzuceniem. Biblioteka bez zmian. PLR/TUN i
niezależne PCM pozostają otwarte.

2026-12-23: [RMT v2 — pusta pętla na początku](ATARI8_RMT_V2_SONG_MAP.md).
Dwie puste linie wracają do linii 0. Przy `SONGS 2` lista to 3 i 5.
Pusta pętla nie jest wejściem. `atari8_rmt_default_line` na RMX1 zostaje
przy 0; otwarcie bez mapy zaczyna w linii 3. PCM przez 200 ms zgadza się
z jawną mapą i z v1 od linii 3, a różni się od startu w linii 0. Drugi
utwór przez 101 ms zgadza się z v1 od linii 5. `SONGS 3` pozostaje
odrzuceniem. Biblioteka bez zmian. PLR/TUN i niezależne PCM pozostają
otwarte.

2026-12-23: [RMT v2 — wspólna pętla](ATARI8_RMT_V2_SONG_MAP.md).
Dwa wstępy wchodzą w linię 1. Przy `SONGS 2` lista to 0 i 3. Linia pętli
nie jest wejściem. Drugi wiersz obu utworów jest tą samą nutą linii 1.
PCM wstępu przez 200 ms zgadza się z jawną mapą i z v1 od linii 0, a
różni się od startu w linii 3. Drugi utwór przez 101 ms zgadza się z v1
od linii 3. `SONGS 3` pozostaje odrzuceniem. Biblioteka bez zmian.
PLR/TUN i niezależne PCM pozostają otwarte.

2026-12-23: [RMT v2 — wejście na linii skoku](ATARI8_RMT_V2_SONG_MAP.md).
Własny wzorzec zaczyna utwór skokiem z linii 0 do linii 3. Drugi utwór
jest pętlą linii 1. Przy `SONGS 2` lista to 0 i 1, nie linia z trackiem.
PCM przez 200 ms zgadza się ze startem w linii 0 i w linii 3, a różni
się od linii 1. `SONGS 3` pozostaje odrzuceniem. Biblioteka bez zmian.
PLR/TUN i niezależne PCM pozostają otwarte.

2026-12-23: [RMT v2 — ostatnia linia bez skoku](ATARI8_RMT_V2_SONG_MAP.md).
Własny wzorzec powtarza linię 0, a linia 2 jest końcem modułu i nie ma skoku.
Przy `SONGS 2` odzyskanie daje linie 0 i 2. Odtworzenie linii 2 przez
50 ms zgadza się z jawną mapą i z v1. Dłuższe żądanie 200 ms urywa się
błędem po prefiksie dłuższym niż 50 ms; stan sekwencera zostaje.
Pętla linii 0 przez 200 ms dochodzi do końca. `SONGS 3` pozostaje
odrzuceniem. Biblioteka bez zmian. PLR/TUN i niezależne PCM pozostają
otwarte.

2026-12-23: [RMT v2 — łańcuch ze wstępem](ATARI8_RMT_V2_SONG_MAP.md).
Własny wzorzec gra linię 0, potem powtarza linię 1, a drugi utwór zaczyna
w linii 3. Przy `SONGS 2` odzyskanie daje linie 0 i 3. Linia pętli nie
jest osobnym wejściem. PCM wstępu przez 200 ms zgadza się z jawną mapą
i z v1 od linii 0 oraz różni się od startu w linii 1. Drugi utwór przez
101 ms zgadza się z v1 od linii 3. `SONGS 3` pozostaje odrzuceniem.
Biblioteka bez zmian. PLR/TUN i niezależne PCM pozostają otwarte.

2026-12-23: [RMT v2 — zgodna liczba wejść](ATARI8_RMT_V2_SONG_MAP.md).
Gdy odzyskanie strukturalne znajduje dokładnie tyle wejść, ile deklaruje
`SONGS`, otwarcie bez jawnej mapy używa tej kolejności. `DEFSONG` i
`TIME` indeksują ją. Własny wzorzec trzech utworów daje wiersze 0, 2 i 4,
a PCM zgadza się z jawną mapą i z równoważnym v1. Inna liczba, `legacy`,
PLR/TUN i niezależne PCM pozostają otwarte. To nie jest pole RMX1.

2026-12-23: [RMT v1 — Ayo Electronic Odyssey, bajt `$7f`](ATARI8_RMT_ODYSSEY.md).
`$7f` i następny bajt to prędkość, tak jak `$3f`. Cały cykl to 5187 klatek
wstępu i pętla 12560 klatek (251,902 s). 18000 wierszy, przez złącze pętli,
zgadza się z ASAP w dziewięciu rejestrach. SDK czyta 361005 ms. Niezależne
PCM 361 s przy 48 kHz nie schodzi się z ASAP. LOOP nie jest naturalnym EOF.

2026-12-23: [RMT v2 — mniejsza kopia wejścia strumienia](ATARI8_RMT_V2_SONG_MAP.md).
Po pełnej walidacji nie są kopiowane ignorowane rozszerzenia v2.
Własne wejścia do 8 MiB wymagają 162–211 bajtów kopii replay/metadanych;
nie jest to limit całej pamięci dekodera. 16 profili sprawdza FASTPLAY 112,
DEFSONG 2, PCM, seek/reset/EOF i błędne końcowe segmenty. PLR/TUN oraz
automatyczna mapa pozostają otwarte; enumeracji v1 nie zmieniono.

2026-12-22: [RMT v2 — pełne PCM jawnych map wielu utworów](ATARI8_RMT_V2_SONG_MAP.md).
72 konfiguracje i 289080 ramek na ścieżkę/backend przeszły przez publiczny
SDK: trzy różne utwory, dwie kolejności mapy, DEFSONG/TIME, mono/stereo,
PAL/NTSC i 8/44,1/48 kHz. C i NASM dają identyczne wyniki; seek/reset,
rollback i stabilne EOF przechodzą. Oryginalny player uzgadnia 3072
logiczne wiersze równoważnego v1. Kontrole wykrywają błędny TIME,
DEFSONG i aliasowanie nut. Biblioteka bez zmian; automatyczna mapa,
PLR/TUN i niezależne analogowe PCM pozostają otwarte.

2026-12-22: [RMT v2 — priorytet i zastrzeżony typ segmentu](RMT_COMPLETENESS_PLAN.md).
Aktualny oficjalny projekt formatu pozostaje bez zmian. Parser odrzuca
dodatkowe segmenty `RMT0`–`RMT9`, zastrzeżone dla pierwszego modułu,
zamiast pomijać je jako nieznane. Zwykłe nieznane rozszerzenia pozostają
obsługiwane. Wiele utworów v2 działa z jawną mapą; automatyczna mapa,
PLR/TUN i pełna niezależna kwalifikacja PCM pozostają otwarte.

2026-12-22: [POKEY — nowa otwarta granica złożonego połączenia](ATARI8_POKEY_COMPOUND_JOIN.md).
Dwa zapisy AUDCTL `$A4 → $8C` po wspólnym kontrolowanym początku
ujawniają utratę impulsu przy połączeniu i zwolnieniu zegara. Izolowany
prototyp naprawia minimalny przypadek przez 200000 zegarów, ale szeroka
macierz 116736 konfiguracji nadal ma 12936 różnic (wcześniej 64704).
Prototyp pozostaje poza biblioteką; pełna poprawka i regresja są otwarte.

2026-12-22: [RMT/SAP — głośność zero i znak delty ASAP](ATARI8_ASAP_REFERENCE_CONTRACT.md).
Świeże rendery single/232 potwierdzają różnicę obecności sygnału.
ASAP przy włączeniu głosu ma raw=1, ale delta=0; zmiana jednej delty
w kopii referencji usuwa ciszę półsekundowego okna bez zmiany zapisów.
Trwała sonda obserwuje ten mechanizm w 112/224 stałych profilach,
z kompletnym raportem i diagnostycznym kodem 1. Sauti/C012294 po
kontrolowanym początku zgadzają się cyfrowo, zimny start nadal nie.
Kod biblioteki bez zmian; 81 różnic aktywności nie uznano za 81 błędów
dekodera ani za zaliczony odbiór analogowego PCM.

2026-12-22: [LZSS — niezależne wykonanie oryginałów na CPU ASAP](ATARI8_LZSS_ORIGINAL_PLAYER.md).
24 profile current/legacy × 8/12/16 uzgodniły 21504 ramki rejestrów
i logiczny END_LOOP z kanonicznym wejściem, natywnym dekompresorem
oraz oryginałem na CPU Sauti. W każdym profilu zgodne są też liczby
instrukcji, zapisów i zwolnień RTC. Błędne bajty wzorca i błędny licznik
są odrzucane. Pełna bramka LZSS z nową opcją przeszła z ASan/UBSan;
stare wywołanie zachowuje wyniki. Kod biblioteki bez zmian. RTC nadal
zwalnia harness: fizyczne czasowanie i niezależne PCM pozostają otwarte.

2026-12-22: [ASAP — wyjaśniona różnica Carry MD2 NTSC](ATARI8_MPT_STOP_REFERENCE.md).
Ślad `CPX $D40B` pokazuje X=`$82`, lecz różne VCOUNT: Sauti `$00`,
ASAP `$83` przy lokalnym cyklu równym długości ramki. Pojedyncza
kontrolna zmiana odczytu w kopii ASAP zmienia tylko końcowe Carry,
zachowując jego cykl końca i PCM. Model Sauti jest zgodny z opisanym
resetem VCOUNT; biblioteki bez zmian. Przyczyna tej różnicy ustalona,
ale ścisłe porównanie z niezmienionym ASAP nadal nie przechodzi.
Pełne czasowanie i niezależne PCM pozostają otwarte.

2026-12-22: [MD1/MD2 — późniejszy STOP przy jawnym NTSC](ATARI8_MPT_STOP_REFERENCE.md).
MD1/D8 i D15 mają zgodne końcowe rejestry oryginalnego CPU; MD2/D8
ujawnia różnicę Carry (`$63/$62`) przy tym samym końcowym PC.
Narzędzie zapisuje pełny raport i kończy NTSC kodem 1; nie osłabiono
kryterium odbioru. Wszystkie trzy natywne ścieżki mają po 2142 ramki,
stabilne EOF/seek/reset. Kontrola PAL zachowuje wcześniejsze wyniki.
Wymuszenie NTSC w ASAP jest jawnie diagnostyczne, nie konwersja
deklarowana dla surowego formatu. Biblioteki bez zmian; różnica MD2 otwarta.

2026-12-22: [MD1/MD2 — STOP przed uruchomieniem samplera](ATARI8_MPT_STOP_REFERENCE.md).
Trzy własne jawne wejścia PAL z pozycji 1 ujawniają osobny kontrakt:
Sauti kończy po 6 ramkach, oryginał przez dwie sekundy nie osiąga
zewnętrznego RTS i pozostaje w trybie 1/2. MD1 jest cichy, MD2 daje
niezerowe PCM. To ograniczenie niezależnego odbioru początkowego EOF,
nie przeniesienie wcześniejszej zgodności późniejszego STOP. Obserwatory
zachowują własne PCM i końcowy stan ASAP. Kod dekoderów bez zmian.

2026-12-22: [SAP — granica VBI w NMIST](ATARI8_SAP_NMIST_VBI.md).
**Pełna bramka SAP przeszła** z ASan/UBSan i 2111 niezmienionymi
przypiętymi plikami źródłowymi. Status jest widoczny od fizycznego slotu 7
linii 248, zgodnie z podręcznikiem Altirra, zamiast od początku linii.
4608 rzeczywistych odczytów w 64 profilach PAL/NTSC/lustra/NMIEN przeszło;
stara implementacja jest odrzucana przy slocie 0. Dostarczanie NMI
pozostaje wyłączone. Wyścig zapisu z ustawieniem, DLI, niezależny pomiar
na emulatorze/sprzęcie i pełne brzmienie nie są tym dowodem zaliczone.

2026-12-22: [LZSS — trwałe porównanie legacy z oryginalnym 6502](ATARI8_LZSS_ORIGINAL_PLAYER.md).
Nowe jawne `--version current|legacy|both` i opcjonalna gałąź bramki.
12 legacy: 10752 ramki i 84588 zapisów zgodnych z natywnym dekoderem
i kanonicznym wejściem, także logiczne EOF. Równoległe 12 current ma
identyczne artefakty i wyniki jak wcześniej. Rzeczywisty mutant kopii
legacy odrzucony w 11 próbach; 12 current i jedna legacy bez kopii
pozostają kontrolami. Bez zmiany kodu dekodera, bez zaliczenia czasu
magistrali, niezależnego CPU lub analogowego PCM.
Pełna bramka LZSS z nową gałęzią `both` przeszła z ASan/UBSan;
świeże artefakty 24 profili są zgodne z odbiorem samodzielnym.

2026-12-22: [POKEY — selektor zegara 010](ATARI8_POKEY_SERIAL_CLOCK_SELECT.md).
**Pełna bramka pięciu rodzin przeszła** z ASan/UBSan i 2110 niezmienionymi
przypiętymi plikami źródłowymi. Rdzeń dopuszcza `$21–$27` obok wcześniejszego
`$20` w profilu bez SIO/two-tone. Przeszły 4608 profili cyfrowych,
4718592 cykle wobec C012294 i 192 konfiguracje PCM adaptera VGM.
Wzorce są niezależne od native, wersja C i rzeczywiste NASM przeszły;
stary rdzeń jest odrzucany. Nie dodano transmisji ani serial IRQ.
Ponowny pomiar 14 realnych okien SAP-D zachował jedną zgodność i 13
rozbieżności; nie zaliczono nimi zimnego startu ani pełnego PCM.

2026-12-22: [RMT — nieosiągalne nuty po END innego kanału](ATARI8_RMT_EARLY_END_DISCOVERY.md).
Wykrywanie ciszy czyta teraz wiersze w kolejności playera i pomija nuty
za wcześniejszym END. 238 prób mono/stereo: 170 cichych wejść pominiętych,
68 słyszalnych kontroli zachowanych, 26112 wierszy zgodnych z oryginalnym
playerem ASAP. Publiczne SDK potwierdza mapę 306 podutworów, po 500 ms PCM
(1224000 ramek na ścieżkę), reset/seek i jawny EOF; stary kod jest
funkcjonalnie odrzucany.
Pełna samowystarczalna bramka RMT przeszła z ASan/UBSan i 2108
niezmienionymi przypiętymi plikami źródłowymi.
Nie zmieniono syntezy ani jawnego odtwarzania cichej linii. Naturalne końce
i niezależne analogowe PCM pozostają otwarte.

2026-12-22: [ponowny przegląd kontraktu ASAP](ATARI8_ASAP_REFERENCE_CONTRACT.md).
Osiem krótkich prób publicznego API potwierdza, że wymuszenie NTSC
nadpisuje również tempo MPD, mimo `CanSetNtsc=false`. Doprecyzowano
zakres diagnostyki MD1/MD2 NTSC; nie zmieniono domyślnych zegarów Sauti.
Rozdzielono zastosowania ASAP dla pięciu rodzin oraz reset cyfrowy
i renderer PCM. Bez zmiany kodu dekoderów i bez zaliczenia całego celu.

2026-12-22: [LZSS — oryginalne playery 6502](ATARI8_LZSS_ORIGINAL_PLAYER.md).
12 własnych strumieni current 8/12/16: 10752 ramki i logiczne EOF zgodne
z niezmienionym oryginalnym dekompresorem dmsc wykonanym na CPU Sauti.
84504 zapisy POKEY, kopie historii i pomijane rejestry; mutant wskaźnika
kopii odrzucony w 11 profilach, jeden pozostaje kontrolą. Nowy opcjonalny
test, bez zmiany dekodera. RTC jest zwalniane przez harness; nie zaliczono
fizycznego czasu zapisów, niezależnego CPU ani analogowego PCM.

2026-12-22: [VGM POKEY — nieużywane bloki danych](ATARI8_VGM_DATA_BLOCKS.md).
Dekoder pomija obramowane bloki `67 66`, sprawdza długość i granice,
a ich bajty nie są interpretowane jako komendy. Pełna bramka VGM przeszła;
nowy test obejmuje 24576 konfiguracji i 24 profile PCM/pętli/seek.
216 wywołań SDK potwierdza identyczne PCM base/block i VGM/VGZ;
niezależny libvgm potwierdza 18 identycznych par we własnym rendererze.
Nie dodano wykonywania DAC, banków danych ani innych chipów. Brzmienie
między silnikami i pełny cel pozostają otwarte.

2026-12-22: [SAP — dwa poziomy IRQ timerów](ATARI8_SAP_TIMER_HANDLERS.md#dwa-poziomy-zagnieżdżenia--2026-12-22).
48 własnych programów PAL/NTSC mono/stereo: dwa handlery, dwa RTI,
stos i przywrócone rejestry zgodne z oryginalnym CPU ASAP. C012294
potwierdza 483072 kwalifikowane granice IRQST/pinu i wejścia CPU.
Przeszły natywne PCM/chunks/seek/reset/rollback i jawny EOF; mutant CPU
blokujący zagnieżdżenie jest odrzucany we wszystkich 48 przypadkach.
Nowa trwała gałąź bramki SAP, bez zmiany dekodera. IRQ/NMI, dowolna
głębokość i niezależne brzmienie pozostają otwarte.

2026-12-22: [MD1/MD2 — niezależna diagnostyka NTSC](ATARI8_MPT_ACTIVE_SAMPLER_DISPATCH.md#osobny-pomiar-ntsc--2026-12-22).
MD1/D8, MD1/D15 i MD2/D8: osiem terminów PLAY co 29868 cykli zgodnych,
ale pełny stan tylko 1/8. Zachowano rozbieżne czasy i przeplot D8 przy
zapisie 292; D15 i MD2 mają zgodne adresy/wartości 1108/1959 zapisów
w tym oknie. Obserwatory zachowują własne PCM obu silników. Nowa opcja
NTSC i testy porównywarki, bez zmiany dekodera lub zaliczenia planera/PCM.

2026-12-22: [RMT — szersza siatka zapisów PAL/NTSC](ATARI8_RMT_WRITE_DEADLINES.md).
12 nowych profili oryginalnego playera: v0/v1 PAL engine6/8 i v1 NTSC
engine1/2, mono/stereo. 648 zapisów ma identyczne czasy, adresy i wartości
w czterech wywołaniach PLAY. Trwały test rozszerzono do 32 konfiguracji;
rzeczywisty mutant +1 cykl przy engine6/8 przechodzi stare 20, lecz jest
odrzucany przez nowe przypadki. Bez zmian dekodera; ułamkowe siatki,
niezależne brzmienie i pełne utwory pozostają otwarte.

2026-12-22: [niezależna kontrola ośmiu zmienionych profili PCM](ATARI8_POKEY_COMPOUND_JOIN.md#niezależny-odbiór-ośmiu-zmienionych-profili-pcm).
Rzeczywiste ślady oryginalnego playera ASAP, siedem okien 500 ms i pełne
11 s wrap/5: po jawnym Init64/STIMER4 wszystkie wyjścia, filtry i poziomy
są zgodne z C012294 w każdym cyklu. 12500 zapisów, 49232182 obserwacje
chipów na backend/profil. Zimny start jest niezgodny we wszystkich ośmiu
próbach; wyniki zachowano. NASM/C mają identyczne wyniki, a obserwowany
i zwykły ASAP identyczne PCM. To kontrola cyfrowa; niezależnego brzmienia,
domyślnych czasów RMT ani zimnego startu nie zaliczono. Bez zmian dekodera.

2026-12-22: [odbiornik POKEY, rozłączenie pary, szybki zegar i filtry](ATARI8_POKEY_COMPOUND_JOIN.md).
Włączono wspólny etap NASM/C oraz deterministyczny reset całego `Atari8Core`.
Pełna bramka pięciu rodzin (2098 niezmienionych wejść źródłowych) i świeże
1840 prób SDK przeszły. Wszystkie bajty PCM NASM/C są identyczne;
osiem wyników zmieniło się względem `5088b5af`. Oryginalny AcidSAP potwierdza
1596 kontroli odbiornika w 228 fazach PAL/NTSC na backend, a rzeczywista
mutacja bez blokady jest odrzucana. Diagnostyka 59 RMT z obserwowanym INIT
usuwa fałszywy lewy sygnał przypadku 525 (34→33 różnice obecności sygnału).
Publiczne SDK nadal ma 81 różnic względem ASAP. Niezależne analogowe PCM,
zimny start i cały cel pozostają otwarte. Wcześniejsze wpisy opisują historię.

2026-12-22: [krótkie Init POKEY](ATARI8_POKEY_SHORT_INIT.md).
Nowy fizyczny blok zegarów NASM/C oraz zachowanie rozpoczętych próbek
filtrów usuwają 288 różnic w izolowanej kontroli. Trwały test obejmuje
5760 PAL/NTSC; pełna bramka pięciu rodzin i ponowne 1840 prób SDK
przeszły. Wszystkie bajty PCM NASM/C i baseline są identyczne w tym
korpusie. Niezależne PCM pozostaje otwarte (81 różnic obecności sygnału
ASAP). Prototyp odbiornika nadal jest osobną, niewdrożoną pracą.

2026-12-21: [POKEY — rozpoczęte impulsy przy wolnym łączeniu](ATARI8_POKEY_SLOW_JOIN.md).
Usunięto dodatkowe trzy cykle opóźnienia impulsu rozpoczętego przed
połączeniem. Zachowane są szybkie rozłączenie, kolejka dzielnika i pobranie
AUDF. Rozszerzona macierz 32768 PAL/NTSC, 393248768 obserwacji cyklu
zgadza się z C012, obejmując także licznik 256. Pełna bramka pięciu rodzin
i ponowne 1840 prób SDK przeszły; PCM NASM/C oraz baseline `5088b5af`
są w tym korpusie identyczne. Niezależne PCM pozostaje otwarte (81 różnic
obecności sygnału z ASAP). [Diagnoza odbiornika SAP](ATARI8_SAP_RECEIVE_HOLD.md)
i prototyp NASM są osobną, niewdrożoną pracą; krótkie Init nadal otwarte.

2026-12-21: [RMT v1 — PCM i cykl życia SDK](ATARI8_RMT_INSTRUMENT_SDK.md).
1792 moduły przez 500 ms oraz 48 prób po 11 s: trzy natywne ścieżki
wyboru wejścia, PCM/chunks/reset/seek/rollback i jawny EOF; pełne bajty
NASM i portable zgodne. 11392000 ramek na ścieżkę backendu/wyboru.
Kontrola zmienionego bajtu PCM odrzucona. Bez zmian dekodera.
Niezależne PCM pozostaje otwarte: 81 różnic obecności sygnału względem
ASAP; diagnoza INIT i wspólnego POKEY nie jest odbiorem tych różnic.

2026-12-21: [RMT v1 — macierz instrumentów i efektów](ATARI8_RMT_INSTRUMENT_MATRIX.md).
1792 własne moduły, 655360 logicznych wierszy zgodnych z oryginalnym
playerem ASAP: wiele instrumentów, wszystkie kanały, obwiednie `$FC–$FF`.
Rzeczywista mutacja bez zawijania indeksu odrzucona w 192 przypadkach,
64 kontrole bez zmiany. Samodzielny test i nowa opcjonalna gałąź bramki
przeszły. Bez zmian dekodera; PAL/instrument speed 1, bez odbioru
wewnątrzramkowych chwil zapisu, PCM, innych playerów lub całej rodziny.

2026-12-21: [SAP — handlery timerów, stos i RTI](ATARI8_SAP_TIMER_HANDLERS.md).
208 własnych programów: 156 handlerów i 52 kontrole drugiego POKEY.
Przeszły niezależne wyniki oryginalnego CPU ASAP, IRQ z C012294 oraz
natywne PCM/seek/reset/EOF przez 100 ms. Dwie rzeczywiste mutacje CPU
są odrzucane we wszystkich 156 przypadkach z handlerem. Produkcja bez
zmian; dokładne czasy między silnikami, zagnieżdżone IRQ/NMI, dowolny
zimny start i niezależne analogowe PCM pozostają otwarte.

2026-12-21: [MD1 — granice WSYNC przed PLAY](ATARI8_MPT_WSYNC_BOUNDARIES.md).
7296 konfiguracji fragmentów D8/D15 zgadza się z ogólnym CPU Sauti,
w NASM i portable. Konkretne STA D8 trwa 213403–213517, obejmując termin
PLAY 213408; trzy rzeczywiste błędne warianty WSYNC są odrzucane.
Kod produkcyjny bez zmian. To kontrola granic instrukcji; globalny ślad
ASAP, pełny dispatcher, sprzętowe IRQ i niezależne PCM pozostają otwarte.

2026-12-21: [SAP — Init, NTSC i stereo](ATARI8_SAP_INIT_LAYOUT_IRQ.md).
209 własnych prób zgadza się z C012294: 2061926 granic CPU i 2921246
obserwacji chipów. Obejmuje timery obu POKEY, wyłącznie drugiego układu
oraz wybrane krótkie Init; błędne podłączenie drugiego IRQ do CPU odrzucone
w 74 kontrolach. Nowy opcjonalny test i jego ścieżka w bramce przeszły.
Bez zmiany dekodera; zimny start, handlery, cały CPU i PCM nadal otwarte.

2026-12-21: [historyczne RMT v0 — polecenie 7/$80](ATARI8_RMT_HISTORICAL_V0.md).
Usunięto błędne rozpoznawanie DAC zamiast ustawienia nuty. Oryginalny player
potwierdza 262144 wiersze szerokiej macierzy i 8192 wiersze wszystkich
parametrów polecenia 7. Zachowano zgodność 150000 wierszy autentycznego v0
i brak zmian 123968 wierszy v1. Pełna bramka RMT przeszła; osobne testy
zerowego PCM, seek/reset i EOF odrzucają stary kod. Nie jest to odbiór
niezależnego analogowego PCM ani ukończenie rodziny.

2026-12-21: [SAP — rozdzielone kontrakty resetu](ATARI8_SAP_RESET_CONTRACT.md).
Znany wynik 249/252 porównuje działający reset Sauti z referencją zwolnioną
z Init w cyklu 0. Po rzeczywistym Init własnego programu wszystkie 37 prób
zgadza się w 403018 obserwacjach IRQST/pinu/wejścia CPU. Zimne próby:
34 różnice i 4 zgodności pozostają diagnostyczne. Nowa macierz wykrywa
cofnięcie zwykłego SAP do legacy. Kod produkcji i fazy resetu bez zmian;
fizycznego zimnego startu oraz PCM nie zaliczono.

2026-12-21: [niezależna granica STOP MD1/MD2](ATARI8_MPT_STOP_REFERENCE.md).
Trzy własne aktywne profile dochodzą do tego samego zewnętrznego RTS co
oryginalny CPU ASAP: zgodne PC/A/X/Y/P/SP, tryb, liczba PLAY i cel RTS.
Surowe czasy pozostają różne. Po 2573 ramki natywnego PCM, stabilne EOF,
seek/rollback i reset przeszły; obserwatory zachowują własny PCM silników.
Wszystkie sześć wariantów błędnego wczesnego/późnego końca odrzucono.
Produkcja bez zmian; NTSC, inne utwory i niezależne PCM pozostają otwarte.

2026-12-21: [aktywne próbki MD1/D8/D15 i perkusja MD2](ATARI8_MPT_ACTIVE_SAMPLER_DISPATCH.md).
Własny pełny bank 16 próbek: osiem klatek, 4446 zapisów POKEY trzech
unikalnych profili, w tym 4174 samplera. D15 i MD2 zgadzają się co do
kolejności adresów/wartości; D8 zachowuje różnicę przeplotu PLAY i zapisu
próbki po WSYNC przy indeksie 342. Czasy są różne, niezależnego PCM nie
zaliczono. Zmiana banku zmienia dane i PCM we wszystkich profilach.
Produkcja bez zmian, jawne D8 dodano wyłącznie narzędziu pomiarowemu.

2026-12-21: [pierwsze różnice instrukcji MD1/MD2 zlokalizowane](ATARI8_MPT_DISPATCH_ADMISSIONS.md#pierwsze-instrukcje-i-zapisy--2026-12-21).
Ślad wykazał różny rozkład odświeżania już w INIT oraz odczyt POT7
przez nieaktywną perkusję MD2: fizyczne 228 w Sauti, bajt wrappera 3
w ASAP. Pierwsze rejestry MD2 ponownie zgadzają się po trzech instrukcjach.
W dwóch klatkach adresy/wartości 38 zapisów MD1 i 341 MD2 są identyczne,
czasy i ogony instrukcji różne. Obserwatory zachowują własny PCM silników;
produkcja bez zmian. Aktywny MD1 i późniejsze różnice pozostają otwarte.

2026-12-21: [niezależny pomiar wejść MD1/MD2](ATARI8_MPT_DISPATCH_ADMISSIONS.md)
potwierdził wspólną siatkę 64 PLAY w obu przykładach PAL, ale pełny stan
wejścia zgadza się tylko przy pierwszym wywołaniu. Dalszych stanów nie
zaliczono jako zgodnych. Obserwatory zachowują własne PCM obu silników;
produkcja bez zmian. Rozbieżność planowania ASAP/Sauti pozostaje otwarta.

2026-12-21: [pełny libvgm potwierdza własne extra-header 1.70/1.71](ATARI8_VGM_EXTRA_PLAYBACK.md).
Po 144 konfiguracje NASM i portable przeszły: osobne zegary POKEY,
głośności absolutne/względne, wyciszenie, 8/44,1/48 kHz, pętle, VGM/VGZ,
SDK PCM/seek/reset/EOF i sześć okien granic pętli. PCM backendów jest
identyczne; po 1382064 ramek na backend w obu kontenerach. Niezależny
pełny odtwarzacz potwierdza zegary, bilans i długości. To własne dane,
bez progu analogowej zgodności, zmiany dekodera lub nowych realnych źródeł.

2026-12-21: [długie okna SDK historycznego RMT v0](ATARI8_RMT_HISTORICAL_V0.md#długie-okna-publicznego-sdk--2026-12-21)
zakończone: 10/10 modułów, po 300 s, 24000000 ramek na każdą z trzech
ścieżek wyboru wejścia. Dokładne PCM, porcjowanie, reset, wczesny i późny
seek, odrzucony seek i jawny EOF przeszły z ASan/UBSan. To build
z przenośnym DAC, bez LSan; okna zadane, bez deklaracji natywnego TIME,
naturalnych końców i niezależnej analogowej zgodności.

2026-12-21: [LZSS na ważonym DAC obejmuje osiem źródeł](ATARI8_LZSS_V48_CORPUS.md#uzupełnienie-dwóch-źródeł-na-ważonym-dac--2026-12-21).
Dimos / 2 i Perplexity / 3 uzupełniły sześć wcześniej odebranych wejść:
nowe 32 strumienie, 80 adapterów, 1636520 ramek PCM. Łącznie oba odbiory:
128 strumieni, 320 adapterów, 53191240 ramek. Nowe zrzuty uzgodniły też
9069840 zegarów z C012294 po kontrolowanym początku. To pełne okna
zrzutów przy 8 kHz, bez zmian dekodera i bez niezależnej analogowej
zgodności lub odtworzenia zmian oryginalnego SAP wewnątrz klatki.

2026-12-21: [niezależna obserwacja zwykłego SAP push](ATARI8_SAP_IRQ_CHRONOLOGY.md#niezależna-obserwacja-zwykłego-push-po-wdrożeniu-stimer--2026-12-21).
Nowy profil sondy wywołuje zwykłe API bez wymuszania STIMER: 9 aktywnych
przypadków zgadza się z C012294, 2 pozostają odmowami, 1 zachowuje znaną
trzycyklową różnicę zimnego startu. Kontrola wykrywa cofnięcie zwykłego
API do starego modelu. Pełne wyniki 54 wywołań zapisano w JSONL; kod
produkcji nie zmienił się. Nie zaliczono całej zgodności faz ani PCM.

2026-12-21: [dokładny diagnostyczny harmonogram RMT v0](ATARI8_RMT_HISTORICAL_V0.md#oryginalny-czas-zapisów-v0-w-trybie-diagnostycznym--2026-12-21)
poprawiony na podstawie oryginalnego playera. Wszystkie 2448 zapisów
mają identyczne czasy, adresy i wartości: trzy autentyczne SAP oraz
własne PAL engine 1–4 i NTSC engine 1–2. Domyślnego odtwarzania i v1
nie zmieniono. Regresja RMT bez niezmienionej bramki zegarów POKEY
przeszła z ASan/UBSan; nowe narzędzie NTSC ma osobne próby. Nie zaliczono
faz fizycznego startu, innych profili ani niezależnego analogowego PCM.

2026-12-21: [Artic_2 — kompletna para MD1/D15 odzyskana bez zmian bajtów](ATARI8_MPT_SAMPLE_RECOVERY.md).
Wszystkie 12 próbek są w SAP; konwerter odrzuca niekanoniczny koniec
segmentu. Nowe ścisłe narzędzie odtworzyło bank i odrzuciło niekompletny
Jogurt. Artic_2 przeszedł osobny pełny zakres źródłowego TIME: 5380 PLAY,
5179227 ramek SDK, reset i tail seek. Stary raport 177 wejść oraz błąd
konwertera zachowano; nowa para ma osobny dowód, bez niezależnej zgodności
analogowego PCM ani pełnego wykonania źródłowego wrappera SAP.

2026-12-21: [kandydat SAP STIMER — pełny preflight zakończony](ATARI8_SAP_PHYSICAL_STIMER_CANDIDATE.md):
707/707 wejść w 657 plikach przeszło pełne TIME bez wznowienia starych
wyników. PCM tego szerokiego testu porównywany tylko na prefiksie do
37 ramek; pełne osiem prób SDK pozostaje osobnym dowodem. Po końcowej
pełnej regresji SAP (ASan/UBSan, kod 0) włączono trzy zmiany wywołań do
zwykłego SAP/SDK. Nowy test sprawdza 16 konfiguracji PCM i seek/reset;
kontrole negatywne wykrywają stary model oraz cofnięcie samego bufora.
Jawny stary model pozostaje diagnostyką; ABI i wspólny POKEY bez zmian.

2026-12-21: [ważony DAC — pełne okna MD1/MD2](ATARI8_POKEY_DAC_WEIGHTS.md#pełne-okna-md1md2-na-ważonym-dac--2026-12-21):
177/177 dostępnych wejść MD1 PAL i 40/40 MD2 PAL/NTSC przeszło,
odpowiednio 1152965538 i 520478644 ramek PCM. Sterowniki zachowały kod 1
z powodu niekompletnych konwersji Artic_2 i Jogurt; nie zaliczono ich
w tych przebiegach. Późniejsze odzyskanie i odbiór Artic_2 opisano wyżej. To porównanie z oryginalnym 6502 na CPU Sauti, bez niezależnej
zgodności analogowego PCM i bez ukończenia całej rodziny.

# Stan pięciu rodzin audio Atari 8-bit w Sauti

2026-12-21: [autentyczny historyczny RMT v0](ATARI8_RMT_HISTORICAL_V0.md)
ma teraz przypięte źródła: dziesięć modułów, w tym stereo, oraz dawny player
złożony bajtowo zgodnie z oryginalnymi SAP. W 150000 wierszy porównano
rzeczywisty player z natywnym logicznym odtwarzaniem; wszystkie pliki
czytają się poprawnie, ale żaden nie spełnia ścisłej zgodności rejestrów.
To konkretna otwarta luka v0. Nie zastąpiono jej wcześniejszą zgodnością
syntetycznych konwersji v1/v0. Poniżej wynik późniejszej poprawki.
Włączona poprawka odtwarza start i kolejność PLAY v0: ponownie uzgodniła
150000/150000 historycznych wierszy z ASan/UBSan. Nowe własne wzorce
uzgodniły 512 wierszy i odrzucają poprzedni kod; próby PCM/seek/reset/EOF
mono/stereo przeszły. Regresja różnicowa v1: 1937 wejść, po 64 wiersze,
bez zmian. Pełna samodzielna regresja RMT z ASan/UBSan zakończona kodem 0.
Poprawka jest włączona; pełna niezależna zgodność PCM/czasowania v0
pozostaje niezaliczona.

2026-12-21: [odbiór VGM dodaje seek przy granicach pętli](ATARI8_VGM_REAL_CORPUS.md#seek-przy-granicach-pętli-i-nowe-częstotliwości--2026-12-21).
48 własnych konfiguracji przeszło ASan/UBSan z identycznym PCM NASM/portable;
kontrola wykrywa uszkodzenie niewidoczne dla dawnej listy punktów seek.
Uruchomiono pełne 42 konfiguracje rzeczywistego zbioru osobno przy 44,1 i
48 kHz, ze świeżym libvgm. Odbiór 44,1 kHz zakończony: 42/42 konfiguracji,
129173336 ramek SDK łącznie w obu kontenerach i 288 dodatkowych okien seek
przy granicach pętli. Pierwsze 48 kHz przerwane kodem 143 po 29 wynikach;
zachowano je. Nowa pełna próba 48 kHz przeszła: 42/42 konfiguracji,
140596790 ramek SDK w obu kontenerach i 288 dodatkowych okien seek.
Niezależna zgodność analogowego PCM pozostaje niezaliczona.

2026-12-21: [kandydat fizycznego STIMER w zwykłym SAP](ATARI8_SAP_PHYSICAL_STIMER_CANDIDATE.md)
przeszedł pełną samowystarczalną bramkę SAP ASan/UBSan i osiem pełnych
prób SDK (18126160 ramek pierwszego odczytu, dodatkowo seek/reset/EOF).
Sonda odbioru ma opcjonalne `--physical-stimer` zmieniające tylko natywny
wzorzec; końcowa wersja ponownie przeszła te próby i wykrywa różnicę PCM
poprzedniego SDK. Późniejszy pełny preflight 707 wejść oraz końcowa bramka
z nowym testem domyślnej ścieżki przeszły; poprawka jest teraz włączona.
Szczegóły zakresu i ograniczeń znajdują się w raporcie oraz na początku pliku.

2026-12-21: [sonda IRQ obejmuje stereo i podutwory SAP-D](ATARI8_SAP_IRQ_CHRONOLOGY.md#kontrakt-startu-stereo-i-podutwory--2026-12-21).
Nowa macierz obejmuje osobne POKEY, lustra, wejście IRQ CPU, wybór podutworu,
DEFSONG i częściowo nieaktywne stereo; ASan/UBSan i kontrole negatywne przeszły.
314 zimnych okien rzeczywistych wejść zachowuje wszystkie wcześniejsze wyniki
mono i ujawnia trzy dalsze rozbieżne podutwory. Nowe rzeczywiste stereo nie
dało aktywnego dowodu IRQ, więc nie uznano go za zweryfikowane. Specyfikacja
ustala rejestry początku, ale nie fazy; reset produkcyjny pozostał bez zmian.

2026-12-21: [wolne timery po kontrolowanym INIT](ATARI8_SAP_IRQ_CHRONOLOGY.md#wolne-timery-po-kontrolowanym-init--2026-12-21)
mają trwałą regresję 960 konfiguracji i 9603840 obserwacji IRQST/pinu,
bez różnic względem C012294; cały zmieniony program porównawczy przeszedł
ASan/UBSan, a celowo błędny profil STIMER został odrzucony. Diagnostyczny
jednakowy prefiks obu układów usuwa dziesięć wcześniejszych rozbieżności
SAP-D w badanych 50 interwałach: physical daje 11 zgodnych aktywnych
przypadków. To zmieniony początek, nie zaliczenie oryginalnych zimnych
przebiegów ani pełnego TIME/PCM. Publicznego resetu i profili nie zmieniono.

2026-12-21: [sonda IRQ SAP](ATARI8_SAP_IRQ_CHRONOLOGY.md#początek-wzorca-i-klasyfikacja-wyniku--2026-12-21)
uzgadnia widoczny początkowy SKCTL=3 z C012294 i zachowuje wykryte różnice
także bez IRQ wzorca. Kontrole negatywne wykrywają obie wcześniejsze luki
w narzędziu. W 70 SAP-D po 50 interwałów profil fizyczny daje jeden zgodny
aktywny przypadek, dziesięć rozbieżnych i 59 odmów; to nie pełne TIME korpusu.
Pełne TIME Digital Trash i krótkie próby ASan/UBSan ponownie potwierdziły
wcześniejsze liczby. Nie zmieniono produkcyjnego dekodera ani domyślnego STIMER.

2026-12-20: [diagnoza IRQ/STIMER i rzeczywistego CPU SAP](ATARI8_SAP_IRQ_CHRONOLOGY.md)
rozdziela zachowanie ASAP od niezależnego C012294. Trwała regresja obejmuje
12 konfiguracji i 5412 obserwacji; pełna samowystarczalna bramka zegara
przeszła ASan/UBSan. W rzeczywistym Digital Trash próba 50 interwałów ma 520128 obserwacji
z ASan/UBSan. Osobne pełne TIME 53,70 s w O2 daje 27870062 granice
instrukcji: zero różnic IRQST/pinu/wejścia CPU w jawnym profilu fizycznym
i 596795 w domyślnym legacy. Sonda potwierdza konkretną lukę profilu;
domyślnego odtwarzania nie zmieniono.
Zgodność całego CPU, początku, PCM i pozostałych utworów nadal jest otwarta.

2026-12-20: [aktywne IRQ w rzeczywistych SAP](ATARI8_SAP_ACTIVE_TIMER_IRQ.md)
przeszły niezależne porównanie z C012294: timery 1/2/4, 58440 zapisów,
5370771 zegarów i 14790 asercji. Rozszerzona sonda sprawdza pin IRQ
po zegarach oraz IRQST/pin natychmiast po zapisach. Powtórzone siedem
śladów RMT/SAP-D również przeszło; kontrola negatywna wykrywa błąd
potwierdzania niewidoczny w samych obserwacjach po zegarach.
To odbiór układu z kontrolowanym początkiem, bez wykonywania CPU Sauti;
pełne wykonanie IRQ, NTSC i niezależne analogowe PCM pozostają otwarte.

2026-12-20: doprecyzowano [koniec track0 rodziny MPT](ATARI8_MPT_SAMPLE_CORPUS.md#zarezerwowany-ogon-track0--spirit-vision-8)
dla zarezerwowanego ogona po poprawnym prefiksie. „Spirit_Vision_8” MD1
kończy się po 2496 PLAY; pełne porównanie z oryginalnym CPU oraz EOF,
reset i seek przy końcu przeszły na NASM i portable z ważonym DAC.
Strict, błędny początek oraz pozostałe kanały zachowują błędy.
Przeszły pełne regresje MPT obu backendów i po 6080 kontroli nowej reguły.
To jawna polityka kontenera, bez emulowania odczytów poza tabelą wzorców.
Pełny odbiór TIME aktualnego kodu nadal pozostaje otwarty; dokument korpusu
zawiera końcowe wyniki starszej bazy i odrębne wyniki poprawek.

2026-12-20: odebrano [ważony DAC POKEY](ATARI8_POKEY_DAC_WEIGHTS.md)
we wszystkich pięciu rodzinach, z nowym jądrem NASM i odpowiednikiem portable.
Po 16777216 profili obu jąder przeszło z ASan/UBSan; suma uwzględnia
bity głośności przed wspólną nieliniowością. Ukończono regresje rodzin
oraz MPT dla obu backendów, cztery rzeczywiste okna RMT, cztery pełne TIME
SAP-D, 42 konfiguracje VGM/VGZ i 96 strumieni LZSS. Nowe PCM celowo różni
się od starego jednolitego DAC. Starsze opisane poniżej porównania hashów
v39/v48 dotyczą wcześniejszego DAC. Zgodność całego analogowego PCM,
oryginalnego początku i pełnych korpusów MD1/MD2 na nowym DAC pozostaje otwarta.

2026-12-20: [diagnoza statycznych wag DAC](ATARI8_POKEY_DAC_WEIGHTS.md)
potwierdza utratę informacji w jednolitej sumie głośności Sauti.
W 57 grupach jednakowej sumy różne rozkłady kanałów mają różne wagi
modelu analogowego. Sprawdzono 65536 ustawień volume-only z ASan/UBSan.
Była to diagnoza poprzedzająca implementację opisaną wyżej; sam pomiar
statyczny nie zalicza analogowego PCM.

2026-12-20: [wszystkie 30 rzeczywistych VGM](ATARI8_VGM_REAL_CORPUS.md)
przeszło pełne cyfrowe porównanie z C012294: 82363 zapisy i 1889056105
kroków układu, bez różnic surowych wyjść, filtrów i poziomu. Zachowano
zegary plików oraz czasowanie zapisów. Wynik dotyczy kontrolowanego
początku i fizycznego STIMER; analogowe PCM, oryginalny początek oraz
aktywne IRQ pozostają poza tym odbiorem. Nie zmieniono kodu dekoderów.

2026-12-20: [pełny odbiór sześciu wejść LZSS na v48](ATARI8_LZSS_V48_CORPUS.md)
zakończono: 96 strumieni, 192 przebiegi hosta, 240 adapterów i 51554720
ramek na wersję rdzenia. PCM v39/v48 jest bajtowo identyczny; seek/reset/EOF
i hashe ponownie sprawdzono. Pełne kanoniczne SAP-R przeszły też niezależne
porównanie cyfrowe z C012294 przez 285787968 zegarów po kontrolowanym
początku. To nie jest odbiór oryginalnego wykonania SAP ani analogowego PCM.

2026-12-20: [siedem rzeczywistych śladów RMT/SAP-D](ATARI8_POKEY_REAL_TRACES.md)
przeszło cyfrowe porównanie zegar po zegarze z niezależnym C012294:
16312 zapisów i 18032979 kroków układu, również z ASan/UBSan.
Oba modele otrzymują wspólny, kontrolowany początek i fizyczny STIMER.
To nie jest odbiór oryginalnej fazy startowej, aktywnych IRQ ani analogowego
PCM; domyślny profil dekoderów pozostaje bez zmian.

2026-12-20: [rzeczywisty VGM/VGZ na v48](ATARI8_VGM_REAL_CORPUS.md)
przeszedł 42 konfiguracje ze wszystkich 30 źródeł, łącznie 168 przebiegów
SDK na v39/v48 i obu kontenerach. Całe PCM zachowało identyczne bajty,
seek/reset/EOF i długości. Zachowane niezależne długości 42 WAV libvgm
ponownie sprawdzono po hashach i kształcie; libvgm nie renderowano na nowo.
Odbiór sześciu wejść LZSS zakończono jak wyżej; niezależne analogowe PCM jest otwarte.

2026-12-20: odebrano [rdzeń v48 POKEY](ATARI8_POKEY_SPLIT_TIMING.md):
pełną bramkę pięciu rodzin NASM, osobne MPT portable i niezależny zegar
z ASan/UBSan. Trzy badane szerokie macierze nie mają rozbieżności;
nie oznacza to ukończenia całego POKEY. Zgodne są 3874 dostępne okna RMT
i sześć składowych Dimos.
Szesnaście wariantów PCM rzeczywistych RMT oraz cztery pełne okna SAP-D
(7815760 ramek na wersję) zachowują bajtowo wynik v39. Nowe porównanie
rzeczywistego VGM i sześciu wejść LZSS zakończono jak wyżej.
Niezależne analogowe PCM pozostaje otwarte.

2026-12-20: [końcowy cykl skoków PSH4_2 MD2](ATARI8_MPT_SAMPLE_CORPUS.md)
jest rozpoznawany w polityce `track0` bez dodatkowego PLAY. Przeszły
pełne PCM, EOF, reset i sześć celów seek: PAL 4620870 oraz NTSC 3844951
ramek po 4800 PLAY. Standardowe regresje całej rodziny MPT NASM/portable
z ASan/UBSan przeszły zarówno z opublikowanym POKEY v39, jak i roboczym v48.
Porównanie sterowania 217 wejść MD1/MD2 zmienia tylko PSH4_2; `strict`
pozostaje zgodny. Pełny korpus i niezależny analogowy PCM są nadal otwarte.

## Historia wcześniejszych etapów

Poniższe wpisy zachowują stan danego etapu; późniejsze odbiory podano wyżej.

2026-12-20: [nowa diagnoza ponownego łączenia POKEY](ATARI8_POKEY_RELINK_AUDIT.md)
rozszerza zakres o przeplatane filtry i STIMER. Opublikowana baza pozostaje
v39; warianty v41/v42 nie będą przyjmowane osobno, ponieważ pozostawiają
ujawnione różnice poziomu w już błędnych sekwencjach. Łączny v43 usuwa
wszystkie 16 takich profili, przechodzi długie regresje obu par
i ASan/UBSan, ale nadal oczekuje pełnego odbioru pięciu rodzin i korpusów.
Nowa sonda jest diagnostyczna; jej wynik nie zalicza zgodności brzmienia.

2026-12-20: odebrano [v39 POKEY](ATARI8_POKEY_SPLIT_TIMING.md):
zachowanie wysokiego borrow przez STIMER i fazy zawinięcia niskiego
licznika. Pełne bramki pięciu rodzin, MPT NASM/portable i niezależnego
zegara przeszły ASan/UBSan. Zgodne pozostają 3874 dostępne okna RMT,
sześć składowych Dimos i 16 wariantów rzeczywistego PCM względem v34.
Macierz dalszych zapisów ma 0 zamiast 1008 rozbieżności; osobna macierz
rozłączenia nadal ma 588. Jej poprawki v41 są w odbiorze, poza przyjętym
kodem. Niezależne brzmienie i cały cel pozostają otwarte.

2026-12-20: [długie okno MD1 Big_2](ATARI8_MPT_SAMPLE_CORPUS.md)
przeszło pełne 635890 ms, PCM, reset i seek do końca po dopasowaniu
budżetu sondy. Nie zmieniono limitów dekodera; pełny korpus nadal trwa.

2026-12-20: [pełny MD2 Yo](ATARI8_MPT_SAMPLE_CORPUS.md) przeszedł
11840 PLAY i granicę skończonego utworu: PAL 11398145, NTSC 9484212
ramek, dokładny PCM SDK/oryginalnego CPU, reset i sześć celów seek.
Krótki podutwór MD2 przeszedł również ASan/UBSan. Poprawiono limit
instrukcji sondy; szeroki odbiór TIME pozostałych wejść później zakończono (wyniki na początku pliku).

2026-12-20: [pochodny DoublePlay Komar](ATARI8_MPD_DERIVED_DOUBLEPLAY.md)
przeszedł cztery pełne okna MPT/MPD PAL/NTSC oraz dwa dodatkowe przez SDK
MPD. Dane MPT pozostają identyczne bajtowo; to test interpretacji DoublePlay,
nie nowo znaleziony autentyczny MPD. Pełne okna TIME MD1/MD2 później
zakończono dla dostępnych wejść;
[raportowanie granic](ATARI8_MPT_SAMPLE_CORPUS.md) rozróżnia pełne okno
z limitem od rzeczywistego STOP/track0. Dwie niekompletne konwersje
pozostają niezaliczone.

2026-12-20: [pełny MD1 Podkarpacka Nuta](ATARI8_MPT_SAMPLE_CORPUS.md)
osiągnął oryginalny STOP po 6497 PLAY: 6253617 ramek PAL/48 kHz,
pełny PCM sprawdzanego profilu, reset, seek i EOF; O2 oraz ASan/UBSan.
Naprawiono klasyfikację STOP w sondzie, bez zmiany dekodera.
To rozszerzenie jednej istniejącej pary, z zachowaniem ograniczeń
wspólnego renderera; pełne MD1/MD2 i niezależne PCM pozostają otwarte.

<span style="color: #006A4E;">2026-12-20: odebrano v34 — zachowanie
zakończonego borrow przez STIMER i pojedyncze wykonanie zachowanej fali.</span>
Przeszły pełne bramki pięciu rodzin, MPT NASM/portable i niezależny zegar
z ASan/UBSan. Nowa regresja obejmuje 5904 przebiegi PAL/NTSC.
Zgodne są 3874 dostępne okna RMT i sześć okien Dimos; 16 wariantów
rzeczywistego PCM zachowało hashe v32. Szersza macierz dalszych zapisów
ma 1008 zamiast 2484 niezgodnych sekwencji, bez nowych przypadków.
Pozostaje też 588 prób rozłączenia z szybkim zegarem oraz niezależne PCM.
[Zakres i dowody v34](ATARI8_POKEY_SPLIT_TIMING.md). Cały cel jest otwarty.
Poniżej zachowano historyczne wyniki wcześniejszych etapów.

<span style="color: #006A4E;">2026-12-20: odebrano v32 — faza zawinięcia,
próbka wysokiego filtra i maskowanie rzeczywistych dostarczeń POKEY.</span>
Przeszły pełne bramki pięciu rodzin, MPT NASM/portable i niezależny zegar
z ASan/UBSan. Nowe stałe regresje mają 3912 długich przebiegów PAL/NTSC.
Dwie macierze fast→slow, łącznie 459648 przypadków, nie mają rozbieżności.
Wszystkie 3874 dostępne okna RMT po kontrolowanym Init i sześć okien Dimos
są zgodne; 16 wariantów rzeczywistego PCM zachowało hashe v26.
Pozostaje 2484 dalszych sekwencji, 588 roboczych prób rozłączenia
z zachowaniem szybkiego zegara i ograniczenia niezależnego PCM.
[Zakres i dowody v32](ATARI8_POKEY_SPLIT_TIMING.md). Cały cel jest otwarty.


2026-12-20: [diagnoza widma i poly4](ATARI8_RMT_PCM_SPECTRUM.md)
wykazała w Yo Falcons różne fazy próbkowania poly4 w POKEY.
Odtworzenie samych obserwowanych zapisów bez trackera zachowało PCM
czterech nagrań; osobne wyjścia i pięć programów SAP zawęziły zakres
dalszej diagnozy. Nie zmieniono
dekoderów ani nie zaliczono niezależnego brzmienia.

<span style="color: #006A4E;">2026-12-20: odebrano v26 — maskowanie
przeładowań względem rzeczywistych dostarczeń selektora POKEY.</span>
Przeszły pełne bramki pięciu rodzin, MPT NASM/portable i niezależny zegar
z ASan/UBSan. Nowa stała regresja ma 4456 długich przebiegów PAL/NTSC;
wszystkie 3874 dostępne okna RMT po kontrolowanym Init oraz sześć okien
Dimos są zgodne. Wszystkie 16 wariantów rzeczywistego PCM zachowało wynik
v24. W odebranym kodzie pozostaje 531 krótkich oraz 2484 dalszych sekwencji;
niezależne brzmienie i cały cel są otwarte. Opisuje to stan przed pełnym odbiorem v32 podanym powyżej.
[Zakres i dowody](ATARI8_POKEY_SPLIT_TIMING.md).


<span style="color: #006A4E;">2026-12-20: odebrano v24 — zachowanie
liczników i przeniesień przy rozłączeniu pary ze zmianą dzielnika oraz
właściwej historii próbkowania filtrów.</span> Przeszły pełne bramki pięciu
rodzin, MPT NASM/portable i niezależnego zegara z ASan/UBSan. Nowe stałe
regresje obejmują 197592 przebiegi PAL/NTSC; zgodne są wszystkie 3874
dostępne okna RMT po kontrolowanym Init i sześć dodatkowych okien Dimos.
PCM czterech rzeczywistych nagrań pozostało bez zmian. Szersze macierze
nadal mają 1905 krótkich i 2886 dalszych niezgodnych sekwencji;
niezależne brzmienie i cały cel pozostają otwarte. Opisuje to stan przed
odbiorem v26 podanym powyżej. Dodano również samodzielne narzędzie
szerokiej diagnozy.
[Diagnoza i wyniki prototypu](ATARI8_POKEY_SPLIT_TIMING.md).


<span style="color: #006A4E;">2026-12-20: odebrano v14 — jednoczesne
przełączanie źródła i dzielnika w obu kierunkach, powroty oraz zachowanie
terminów próbek filtra.</span> Przeszły bramki wszystkich pięciu rodzin
z ASan/UBSan, MPT NASM/portable, niezależny zegar i 2206 stałych prób
PAL/NTSC. Zgodne są wszystkie 3874 dostępne krótkie okna RMT po jawnym
Init; jeden wzorzec ASAP pozostaje niedostępny. Cztery sekundowe próby
RMT zachowały PCM poprzedniego wariantu. Szersze zmiany routingu i
niezależna zgodność brzmienia nadal wymagają pracy.
[Zakres, wyniki i ograniczenia v14](ATARI8_POKEY_COMPOUND_TIMING.md).


<span style="color: #006A4E;">2026-12-20: poprawiono zachowanie surowych
liczników pary przy jednoczesnym wyborze wolnego zegara i dzielnika 114
zamiast 28 (v5).</span> Przeszły pełne bramki pięciu rodzin z ASan/UBSan,
MPT z NASM oraz niezależne granice zegara. Nowe 904 próby PAL/NTSC
sprawdzają przebiegi, filtry, poziom i wybrane IRQST. Cztery rzeczywiste
RMT zachowały poprzednie PCM; nie zaliczono niezależnego brzmienia.
[Raport](ATARI8_POKEY_LINKED_DIVIDER.md) opisuje również szersze, jeszcze
niewłączone prototypy i wykazane ograniczenie wzorca przy zerowym odstępie.


<span style="color: #006A4E;">2026-12-20: wznowiono cel Atari. Testowy
renderer potrafi odtworzyć rzeczywiście przechwycony INIT zamiast szacować
zegar instrukcji; cztery rzeczywiste wejścia mono/stereo nie wykazały poprawy niezależnego
PCM po tej zmianie hipotezy.</span>
[Raport](ATARI8_RMT_OBSERVED_INIT.md) rozdziela odtworzenie zapisów od
wewnętrznego resetu ASAP. Nie zmieniono domyślnego dekodera ani ABI;
niezależne brzmienie i pozostałe ograniczenia pięciu rodzin nadal są otwarte.


<span style="color: #006A4E;">2026-12-19: zakończono korektę zegara zapisów
RMT na podstawie oryginalnego ASAP oraz zachowania oczekujących borrow,
filtrów i liczników POKEY przy zmianach routingu.</span>
Końcowy korpus ma 3874/3874 zgodnych krótkich okien po jawnym Init,
bez nowych niezgodnych. Nowe złote próby mają 1328 przebiegów PAL/NTSC;
wszystkie pięć rodzin przeszło sanitizery, MPT NASM/portable, a pięć modułów
pełne deklarowane TIME przez SDK w obu harmonogramach. Szeroki split nadal
ma 447 niezgodnych, macierz dalszych zmian 5610; niezależne brzmienie
i rzeczywisty INIT pozostają otwarte. [Raport](ATARI8_RMT_WRITE_DEADLINES.md).
Po tym etapie praca została wstrzymana na prośbę użytkownika; wznowienie
2026-12-20 opisano powyżej. Cały cel pozostaje nieukończony.

## Bazowe zestawienie rodzin

Zestawienie z 2026-12-19; późniejsze odbiory opisano wyżej. Zakres obejmuje RMT, SAP, LZSS POKEY,
VGM POKEY i MPT/MPD/MD1/MD2. Cały cel pozostaje aktywny. Dekodery
są eksperymentalne, a wyniki poniżej mają różny zakres dowodu.

| Rodzina | Dostępna obsługa | Zweryfikowany zakres | Pozostałe ograniczenia |
| --- | --- | --- | --- |
| RMT | Publiczne SDK, wykrywanie wejść, jawny TIME, seek/reset, mono/stereo | Pełne okna 1937 wejść w 1533 modułach, 1562083504 ramek porównanych między ścieżkami Sauti. Korpus obejmuje 1534 moduły | Jeden połączony obraz Dimos odrzuca ASAP. Koza ma dodatkowy błędny wpis referencji w danych nazw. Pełny audyt nie porównuje PCM z niezależnym rendererem |
| SAP | B/C/D/S przez CPU i R przez rejestry, podutwory, metadane TIME, tryby schedulera, seek/reset; SDK domyślnie wybiera model według typu | Metadane wszystkich 6337 plików i 8349 podutworów zgodne z ASAP. Historyczne CSV zawierają 8339 dodatnich okien wyrenderowanych z niezerowym PCM. Są też testy oryginalnego CPU i rzeczywistych wyjątków SAP-D | Niezerowy wynik CSV nie dowodzi poprawności brzmienia. Model stosowy dla D z PLAYER poprawia wybór SDK, ale nie rozstrzyga całej zgodności wykonywania i PCM. Serial i część szczegółów POKEY pozostają ograniczone |
| LZSS POKEY | Mono, current/legacy, presety 8/12/16 i 114 konfigurowalnych układów, buforowanie lub strumieniowanie, seek/reset | Niezależny oryginalny kompresor, pełna macierz pól tokenu i granic. Osiem źródeł SAP/SAP-R, 128 strumieni i 320 przebiegów adapterów | Pliki `.lz8`, `.lz12`, `.lz16` otwierają się bez opcji (2026-12-24); bez rozszerzenia trzeba podać profil i zegar. Niejednoznaczne ogony -e wymagają dokładnej liczby wierszy. Rzeczywiste zrzuty raz na klatkę nie obejmują zmian wewnątrz niej |
| VGM POKEY | 1.61/1.70/1.71, mono/dual, niezależne zegary/głośności z extra-header, VGZ, GD3, pętle, seek/reset i tagi czasu | 30 rzeczywistych utworów z 5 paczek, 42 pełne konfiguracje SDK przy 8/44,1/48 kHz, identyczne PCM VGM/VGZ i długości zgodne z libvgm. NASM/portable rozpakowują wszystkie VGZ byte-for-byte z sanitizerami. Własne próby nagłówków i innych częstotliwości pozostają osobne | Pozostałe chipy, DAC i bloki danych są poza zakresem. Rzeczywista migawka obejmuje VGM 1.61 przy 8/44,1/48 kHz; nie wszystkie częstotliwości i extra-header. Brzmienie zgodne z libvgm: wysokość 42 z 42, widmo mediana 0,970; surowe PCM różnią się modelem przetwornika. Bez nagrań ze sprzętu |
| MPT/MPD | Natywny profil MPT 2.4, własne dane modułu i tablic, podutwory i tagi, seek/reset, polityka track0 | 551 wejść w 457 modułach MPT przez całe okna TIME, 420847042 ramek PCM przez SDK i oryginalny player na CPU Sauti. MPD ma osobne próby syntetyczne | Korpus MPT sprawdzono w PAL przy 8 kHz. Od 2026-12-24 pliki `.mpt` i `.mpd` otwierają się bez opcji, z długością i pętlą; 454 z 457 modułów ma długości zgodne z ASAP. Zbiór nie zawiera prawdziwych plików `.mpd` |
| MD1/MD2 w rodzinie MPT | Publiczne deskryptory z zasobami rezydenta i D8/D15, jawne legacy/framed INIT, podutwory i tagi, seek/reset; poprawione dziedziczenie V | 183 odzyskane pary, 217 wejść, 257 konfiguracji prefiksu/track0, 30779624 ramek publicznego PCM; MD2 w PAL/NTSC. Spirit przez pełne track0; Barymag/ZEROSIGN przez okna TIME | Dwie konwersje ASAP nie dają kompletnej pary. Od 2026-12-24 wystarcza ścieżka banku próbek; 181 ze 183 par ma długości zgodne z ASAP. Szeroki korpus PCM to krótkie okna, nie całe utwory. Niezależne brzmienie pozostaje otwarte. Starsze liczniki MD1 z INIT mają inny zakres niż PCM SDK |
| CMC (CMC, CM3, CMS, CMR, DMC) | Odmiana z rozszerzenia, podutwory, pętle i długości, mono/stereo, seek/reset | Rejestry POKEY zgodne z oryginalnym odtwarzaczem w 1751 z 1755 plików SAP przez 3000 klatek; [opis](ATARI8_CMC_FORMAT.md) | Początek serii zapisów w klatce przyjęty za stały (kolejność i odstępy jak w oryginale); prywatny dodatek odtwarzacza w jednym utworze (Lotus) |

### Otwieranie zwykłych plików — 2026-12-24

Domyślny rejestr, sama ścieżka pliku, bez opcji (dla MD1/MD2 dodatkowo
ścieżka banku). To sprawdzenie rozpoznania i otwarcia, nie brzmienia.

| Zbiór | Otwarte | Uwagi |
| --- | --- | --- |
| SAP, całe archiwum ASMA | 6337 z 6337 | |
| RMT | 1534 z 1534 | |
| CMC i odmiany | 1474 z 1474 | |
| MPT | 457 z 457 | |
| MD1/MD2 | 183 z 185 | dwa nie mają banku w zbiorze |
| VGM/VGZ | 60 z 60 | |
| LZSS | 12 z 12 | własne pliki z oryginalnego kompresora |

## Dowody i odtwarzanie

[Odbiór VGM z libvgm](ATARI8_VGM_PCM_AUDIT.md) obejmuje 230344 ramki
pierwszego odczytu SDK na wariant NASM/portable i 24 niezależnie
potwierdzone długości. Korelacje próbek są niskie; wynik jest diagnozą,
nie potwierdzeniem zgodności brzmienia. To własne krótkie strumienie,
nie rzeczywisty korpus muzyczny.

[Rzeczywisty korpus VGM](ATARI8_VGM_REAL_CORPUS.md) później uzupełnił
tę lukę dla migawki pięciu paczek VGMRips 2024-05-18: 23432760 ramek
pierwszego odczytu SDK w 42 konfiguracjach, oba kontenery, seek/reset/EOF,
niezależne długości libvgm i osobne próby sanitizerów. Nie jest to
potwierdzenie zgodności próbek, wszystkich archiwów ani całego celu.

[Diagnoza STIMER](ATARI8_POKEY_STIMER_POLARITY.md) wyjaśnia przeciwną
fazę trzech tonów VGM różnym resetem przerzutników w MAME/libvgm.
Sauti zachowuje opisane sprzętowe znoszenie kanałów 1+3 po STIMER;
ASAP w pięciu własnych próbach SAP-B sumuje je jak 1+2. Sprzętową regułę
sprawdzono w 768 konfiguracjach POKEY z sanitizerami. Nie oznacza to
pełnej zgodności brzmienia ani rozstrzygnięcia pozostałych różnic RMT/SAP.

SAP B/C dopuszcza teraz istniejący profil audio `SKCTL=$23`, wcześniej
dostępny tylko dla D/S. Przeszły syntetyczne porównania PCM `$03/$23`,
publiczny adapter, pełna bramka SAP z sanitizerami i wzorce ASAP.
To poprawka zgodności profilu audio; nie obsługa transmisji SIO lub serial IRQ.

Oddzielna diagnoza z rendererem ASAP objęła 15 jawnie wybranych wejść
czterech RMT mono/stereo, po 3 sekundy przy 48 kHz. Konwersja RMT→SAP
zachowuje bitowo PCM ASAP, a mapy INIT potwierdzają wybór wejścia Sauti.
PCM Sauti nadal różni się od ASAP: korelacja próbek obejmuje wartości
ujemne mimo zwykle bliskiej obwiedni. To rozpoznana luka zgodności
brzmienia i fazy, nie zaliczony odbiór niezależnego PCM całych utworów.

Prywatny analizator MPT rozpoznaje cykl **sterowania**, STOP lub granicę
`track0` bez odtwarzania PCM i bez alokacji. W korpusie 551 wejść wykrył
463 cykle, 27 STOP i 56 granic; pięć dalszych przebiegów odrzucił dokładnie
po wcześniej sprawdzonym TIME. SDK MPT/MPD wyznacza teraz skończoną długość
STOP lub wybranego `track0` przez dodatkowe pełne czasowanie PLAY i fazy
próbkowania. Nierozstrzygnięte przypadki i cykle pozostają bez długości;
nie są traktowane jako pętle dźwięku. MD1/MD2 nadal wymagają osobnej analizy.
Wszystkie 27 wykrytych STOP-ów potwierdził oryginalny player na CPU Sauti;
ich pełny odbiór PAL/8 kHz przez publiczne SDK dał 24337379 zgodnych ramek
PCM z seek/reset i naturalnym EOF. Wspólny CPU/renderer nadal ogranicza
niezależność tego porównania.

Szczegóły, polecenia i historyczne ograniczenia zawierają
[plan RMT i wspólnego POKEY](RMT_COMPLETENESS_PLAN.md),
[plan MPT](MPT_COMPLETENESS_PLAN.md),
[API biblioteki](MAKTABASAUTI_API.md) oraz
[README Atari](../src/decoders/retro/atari8/README.md).

Podstawowa bramka pięciu rodzin to `make test-atari8-pokey-formats`.
Bramki pojedynczych rodzin to `make test-atari8-rmt`,
`make test-atari8-sap`, `make test-atari8-lzss`, `make test-atari8-vgm`
i `make test-atari8-mpt`. Dodatkowe zewnętrzne porównania wymagają
osobno dostarczonych, przypiętych źródeł lub narzędzi. Muzyka i obcy
player nie są częścią biblioteki. Nowe odpowiednie jądra mają NASM
i wariant przenośny. Zmiany w metadanych i narzędziach nie wymagają
mechanicznej konwersji działającego C do asemblera.

Najważniejsze lokalne artefakty odbioru są w `build/` i nie trafiają
do repozytorium z muzyką. Pełny raport RMT znajduje się w
`rmt-full-duration-audit/full-corpus/report.json`, z sumą SHA-256
`4a2b245b4beb0e961b3101315f57123be84bb81e85e40cc4ed9ef32a81341749`.
Zbiorczy kod RMT wynosi 1 przez Dimos. Oddzielne obrazy Dimos mają
własne dowody i nie zmieniają tego wyniku. Pierwotne raporty MPT są
w `mpt-duration-audit/full.json`, ponowienia w `retry-cases/`, a sprawdzony wynik łączny w `accepted.json`.
Kontrolę ich kompletności zapewnia
`tests/verify_atari8_mpt_duration_evidence.py`.

## Warunki dalszej pracy

Należy rozszerzyć odbiór rzeczywistego MPD i wariantów MD1/MD2 oraz
doprecyzować wykrywanie długości
oraz pętli. SAP i RMT nadal wymagają pracy nad zgodnością wykonywania
oryginalnych playerów i szczegółami POKEY. Dla każdej rodziny potrzebne
są niezależne porównania PCM i czasowania o zakresie odpowiadającym
obsługiwanym funkcjom. Dotychczasowe dowody map, rejestrów i zgodności
wspólnego renderera pozostają oddzielnymi wynikami.


Diagnozę rzeczywistego SAP-D Vaxeen Photographic rozszerzono na pełne
okno TIME 152,88 s: po 7338240 ramek mono / 48 kHz w oryginalnym ASAP
i natywnym Sauti service-stack. Korelacja obwiedni 0,961806 i poziom
−0,6494 dB są wynikami diagnostycznymi, nie odbiorem zgodności próbek.
Standardowy scheduler nadal odmawia dalszego wykonania. Niska korelacja
pierwszych trzech niemal stałych koszyków RMS nie opisuje całego utworu;
narzędzie pokazuje teraz również zmienność i liczbę koszyków. Szczegóły
oraz zakres dowodu są w planie RMT. Nie zmieniono domyślnego schedulera.


[Auto dla SAP-D z PLAYER](ATARI8_SAP_AUTO_SERVICE.md) wybiera teraz
service-stack po pełnym preflight TIME. W 657 rzeczywistych plikach
sprawdzono wszystkie 707 wejść: pełną egzekucję TIME bez generowania
całego PCM oraz porównanie początku z jawnym modelem. Publiczne auto
przeszło pełne PCM/seek/reset/EOF Photographic i Microx 3/4, a jawne/auto
52 konfiguracje z sanitizerami. Default nadal oznacza standard; nie
zaliczono niezależnych próbek całego korpusu ani całego celu.


<span style="color: #006A4E;">2026-12-19: publiczny SAP domyślnie wybiera
model według typu (`format`), bez pełnego preflightu. D z PLAYER używa
service-stack; jawne standard i auto zachowują poprzednie znaczenie.</span>
Odbiór obejmuje pełną bramkę SAP z sanitizerami, 136 konfiguracji SDK
(2622848 ramek natywnego wzorca), wszystkie 707 wejść D+PLAYER przez
default/format i pełne PCM/cykl życia Photographic oraz Microx 3/4.
Poprzednie uwagi o standard jako default opisują wcześniejsze etapy.
[Raport i ograniczenia](ATARI8_SAP_FORMAT_DEFAULT.md) oddzielają wybór
SDK od niezależnej zgodności brzmienia. Backend i prywatne API bool nie
zmieniły się; całego celu nie zaliczono.


<span style="color: #006A4E;">2026-12-19: MD1/MD2 legacy zachowuje V
z INIT 0. Korpus 217 wejść odzyskanych par przeszedł porównania programu
6502, modelu i SDK; NASM i portable przeszły sześć bramek sanitizerów.</span>
[Raport MD1/MD2](ATARI8_MPT_SAMPLE_CORPUS.md) opisuje 34 dodatkowe wejścia
wykryte w danych natywnych, dwa krótkie track0, jawne limity i dwie
nieudane konwersje. To 30,78 mln ramek sprawdzanych okien SDK, nie pełne
PCM wszystkich utworów ani niezależny analogowy wzorzec.


<span style="color: #006A4E;">2026-12-19: wspólny POKEY rozdziela
natychmiastowe potwierdzenie IRQST od opuszczenia linii IRQ przy następnym
zegarze. Niezależny C012294 i rzeczywista magistrala CPU potwierdzają
granicę po zapisie IRQEN.</span>
[Raport IRQ](ATARI8_POKEY_IRQ_PAD.md) zawiera macierze, odzyskane źródło
o tych samych hashach co dawny wzorzec oraz zakres regresji rodzin.
Nie jest to poprawka ani zaliczenie wcześniejszych różnic analogowego PCM.


<span style="color: #006A4E;">2026-12-19: wspólny POKEY zachowuje liczniki
przy jednoczesnym rozłączeniu szybkiej pary i zmianie na wolny zegar.
Rejestrowa próba RMT/C012294 naprawia 148 z 3874 okien bez nowych
niezgodnych; pozostają 24.</span>
[Raport](ATARI8_RMT_REGISTER_INIT.md) obejmuje wszystkie wejścia i oba
harmonogramy w oknach do 5 s, 1954 naprawione przypadki szerokiej macierzy
i niezależne złote regresje. Pełne bramki pięciu rodzin przeszły sanitizery,
MPT osobno NASM/portable. Diagnostyczny INIT nie zmienia defaultu SDK;
pełna macierz chipa nadal nie przechodzi, a osobne A/B z ASAP nie wykazało
ogólnej poprawy brzmienia. To zamknięty etap poprawki, nie odbiór całego celu.


<span style="color: #006A4E;">2026-12-19: wspólny POKEY zachowuje już
pobrane AUDF i ostatnie wysokie zdarzenie przy rozłączeniu szybkiej pary
na wolne timery. Korpus RMT: kolejne trzy naprawione okna, 3853 zgodne
z 3874, bez nowych niezgodnych przypadków lub kategorii sygnałów.</span>
[Raport przeładowania](ATARI8_POKEY_SPLIT_RELOAD.md) obejmuje niezależną
macierz 229824 konfiguracji (3977 naprawionych, 0 nowych niezgodnych),
regresje PAL/NTSC, pełne bramki pięciu rodzin i rzeczywiste SDK z
seek/reset/EOF. Macierz nadal nie przechodzi w całości; niezależna
zgodność brzmienia i pozostałe 21 okien RMT pozostają otwarte.


<span style="color: #006A4E;">2026-12-19: wspólny POKEY zachowuje niski
zawinięty licznik i wysoki borrow z 2..3 zegarami do wyjścia podczas
fast-pair split. Pełny korpus RMT: 3865/3874 zgodnych okien, kolejne 12
naprawionych, 0 nowych niezgodnych przypadków i kategorii sygnałów.</span>
[Raport](ATARI8_POKEY_PENDING_HIGH.md) zawiera macierz 229824 konfiguracji
(8068 naprawionych, nadal 59992 niezgodne), regresje referencyjne i pełne
bramki pięciu rodzin z sanitizerami, MPT NASM/portable. Publiczne SDK
Perplexity sprawdza wszystkie siedem wejść, reset, seek i EOF jawnej
długości. Dziewięć okien RMT i niezależna zgodność brzmienia pozostają
otwarte. Prototyp filtra opisany w raporcie pozostaje poza biblioteką.


<span style="color: #006A4E;">2026-12-19: wspólny POKEY pobiera filtr 1
na wcześniejszym zegarze niskiego kanału szybkiej pary 3/4, zachowując
zdarzenie rozpoczęte przed STIMER. Korpus RMT: 3867/3874 zgodnych okien,
oba przypadki Giana naprawione, bez nowych niezgodnych przypadków i kategorii.</span>
[Raport filtra](ATARI8_POKEY_FAST_FILTER.md) obejmuje 145920 niezależnych
konfiguracji STIMER bez różnic, wzorcowe regresje PAL/NTSC, wszystkie
bramki rodzin z sanitizerami i pełne deklarowane TIME Giana przez SDK.
Szeroki sweep split/clock nadal ma 1541 niezgodnych konfiguracji.
Siedem okien RMT i niezależna zgodność brzmienia pozostają otwarte.


<span style="color: #006A4E;">2026-12-19: wspólny POKEY zachowuje końcowy
niski borrow przy najbliższym wolnym impulsie bez zmiany dzielnika.
Korpus RMT: 3870/3874 zgodnych okien, trzy naprawione, bez nowych błędnych
przypadków i kategorii sygnałów.</span>
[Raport](ATARI8_POKEY_WRAP_EDGE.md) zawiera osiągalną macierz 13056
przełączeń (11387 naprawionych, 0 nowych niezgodnych), niezależne regresje
PAL/NTSC, wszystkie bramki rodzin z sanitizerami i pełne deklarowane TIME
dwóch modułów przez SDK. Jednoczesna zmiana dzielnika zachowuje stary,
nadal niepoprawny wynik. Cztery okna RMT i niezależna zgodność brzmienia
pozostają otwarte. Eksploracyjny prototyp Sadeness nie jest kodem biblioteki.


<span style="color: #006A4E;">2026-12-19: wspólny POKEY używa poprzedniego
dzielnika przy wyborze niezależnego szybkiego zegara i maskuje oczekujący
impuls mux przy kończeniu przeładowania. Korpus RMT: 3871/3874 zgodnych
okien, Sadeness naprawione, bez nowych błędnych przypadków i kategorii.</span>
[Raport](ATARI8_POKEY_FAST_DIVIDER.md) zawiera macierze obu kierunków,
wzorcowe regresje PAL/NTSC, wszystkie bramki rodzin z sanitizerami oraz
pełne deklarowane TIME Sadeness przez SDK w simultaneous i staggered.
Powrót na wolny zegar nadal ma 28830 niezgodnych przypadków szerokiej
macierzy; trzy okna RMT i niezależna zgodność brzmienia pozostają otwarte.


<span style="color: #006A4E;">2026-12-19: wspólny POKEY zachowuje również
niski borrow z 2..4 zegarami do wyjścia przy najbliższym wolnym impulsie,
bez zmiany dzielnika. Wszystkie 3874 okna rzeczywistych RMT są teraz
zgodne cyfrowo z niezależnym modelem: trzy naprawione, zero nowych błędów.</span>
[Raport](ATARI8_POKEY_LOW_PENDING.md) oddziela ten wynik od całych TIME,
oryginalnego playera i analogowego PCM. Połączony Dimos pozostaje osobno
niedostępny. Szeroka macierz nadal ma 1411 różnic, mimo 82 naprawionych.
Wszystkie bramki pięciu rodzin przeszły sanitizery, MPT NASM/portable.
Publiczne SDK trzech modułów przeszło pełne deklarowane TIME w obu
harmonogramach z seek/reset/EOF. A/B z ASAP nie wykazało zmiany PCM przy
domyślnym początku; niezależna zgodność brzmienia nadal jest otwarta.


<span style="color: #006A4E;">2026-12-19: dostępna niezależna sonda zapisów
oryginalnego ASAP z kontrolą zachowania PCM; obejmuje także formy zapisów
pomijane przez dawną analizę tekstowych instrukcji.</span>
[Diagnoza trzech RMT i ich konwersji SAP](ATARI8_ASAP_WRITE_TRACE.md)
potwierdza 9000 uporządkowanych wartości native staggered. Zgodność
początku i konwencji zegara wymaga dalszej analizy; całego PCM Sauti
oraz oryginalnych playerów nie zaliczono. Biblioteka nie zmieniła się.
