# MD1/MD2 — rzeczywisty korpus i dziedziczenie V

Stan: 2026-12-20. Etap rozszerza odbiór natywnych modułów z bankami
próbek i poprawia kontekst CPU samplera. Nie kończy celu pięciu rodzin.

<span style="color: #006A4E;">Ukończono: poprawka dziedziczenia V,
odbiór 217 wejść odzyskanych par i sześć bramek sanitizerów NASM/portable.
Dwie nieudane konwersje pozostają jawnymi ograniczeniami korpusu.</span>

## Pełny MD1 Podkarpacka Nuta — 2026-12-20

Rozszerzono wcześniejsze okno 128 PLAY jednej istniejącej pary MD1+D8
(subsong 0) do naturalnego STOP: 6497 PLAY, 6253617 ramek PAL/48 kHz,
czyli 130,2836875 s. Zgadza się pełny hash PCM SDK, reset i seek do
ostatniej ramki, a następny odczyt zwraca EOF. Oryginalny program kończy
sampler z MODE=0 i PC=$FFFF; nie jest to koniec przez budżet 10000 PLAY.
Sprawdzono instrukcje, stos, rezydent i zapisy DAC oryginalnego programu.
Odebrano O2 i ASan/UBSan (LSan wyłączony), również prywatną ścieżkę
strumienia. Kontrole zachowały LIMIT po 128 PLAY i track0 po 96 PLAY
w podutworze 4 New_Ps1. Nie powtarzano pełnego korpusu 217 wejść.

Sonda miała błąd klasyfikacji: po prawidłowym powrocie oryginalnego
programu ze STOP nadal oczekiwała LIMIT dla rzeczywistego modułu.
Rozpoznaje teraz ten przypadek osobno, po potwierdzeniu oryginalnego
stanu CPU. Stara sonda odrzuca ten sam pełny przebieg, mimo zgodnego PCM
oraz EOF dekodera. Zmieniono wyłącznie test i dokumentację.

Para NUTAMB.MD1/NUTAMB.D8 udostępniona przez autora we
[wpisie Makarego](https://atarionline.pl/forum/comments.php?DiscussionID=7975&page=1)
ma identyczne bajty jak wyciąg `0089.md1/.d8` z
`Composers/Makary_Brauner/Podkarpacka_Nuta.sap`. Nie zwiększa liczby
183 par ani 217 wejść. SHA-256 modułu:
`3c1fdf0a489f877f35a47929942ec01ef310a0e48c90c8c034ad63aee03c36ff`,
banku: `dbcdc483d4dd35f5a4690fe0f0964e2fa60d4f86169bc905c549f799f5b6f216`.
SAP deklaruje 130300 ms, odzyskany moduł 130282 ms; wynik wykonania nie
jest sztucznie przycięty do żadnej z tych wartości. Wspólny renderer
ogranicza niezależność porównania PCM tak samo jak wcześniejszy korpus.
Nie zaliczono całego MD1, wszystkich profili ani analogowego PCM z ASAP.

Dowody w `build/atari8-mpd-reference-audit/`: `md1-stop-accepted.json`,
`md1-stop-snapshot.json`, `md1-stop-{o2,asan}.log`, odpowiednie
`*-exit.json`, `md1-stop-private-fixed-env-exit.json` i logi kontroli.
Pierwsze dwa błędne ustawienia kontroli (subsong 0 zamiast 4 oraz publiczna
zmienna SUBSONG w sondzie prywatnej) zachowano w raportach; poprawione
wywołania są jawne w odbiorze.

Odtworzenie po zbudowaniu sondy `public-reference` zgodnie z poniższym
opisem, z oryginalnym MPT 2.4 i udokumentowaną parą zewnętrzną:

```sh
MD1_ORACLE_SUBSONG=0 MD1_ORACLE_CALL_LIMIT=10000 MD1_ORACLE_END=track0 \
  /fresh/public-reference /reference/mpt.obx /reference/mpt.labels \
  song /external/NUTAMB.MD1 d8 /external/NUTAMB.D8
```

Poniżej historyczny odbiór prefiksów i poprawki dziedziczenia V.

## Poprawka

Rzeczywiste MD1 Somemuz i Vanity ujawniły różnicę już na pierwszej
instrukcji samplera: model miał P=$27, a oryginalny program P=$67.
INIT 0 kończy obliczanie wskaźników przez `CLC; ADC #$80`, po uprzednim
dodaniu $40 do niskiego bajtu adresu modułu. Ustawia wtedy V zależnie
od adresu; kolejne INIT 3/2/5/6 go nie kasują.

Ścieżki legacy strumieni MD1 i MD2 przekazują teraz tę flagę do samplera.
Framed już ją zachowywał; korzysta teraz z tej samej małej funkcji.
Niskopoziomowe `exec_open` nadal ma swój jawny kontrakt zimnego wejścia,
bez wiedzy o wcześniej uruchomionym module. Nie zmieniono publicznego
ABI, parserów danych, polityki błędów ani wspólnego POKEY/PCM.
Nie wykazano osobno słyszalnej różnicy: poprawka zachowuje prawidłowy
kontekst i obraz stosu, a nie deklarowaną korektę barwy.

Regułę sprawdzono na wykonaniu oryginalnego MPT 2.4 z ASAP, również dla
wszystkich 256 niskich bajtów adresu. Odbiór INIT ma 7168 konfiguracji
relokacji/czasowania, dodatkowe 684 fazy PAL/NTSC z refresh i 36 prób PCM.
Mutant zwracający zawsze V=0 jest odrzucany przez porównanie z CPU.
ASAP `6502/mpt.asx` pozostaje zewnętrznym źródłem, nie częścią biblioteki.
Nowa logika to przekazanie flagi, nie jądro wymagające NASM ani konwersja C.

## Inwentaryzacja i odzyskanie danych

Przeskanowano wszystkie 6337 SAP z lokalnej migawki ASMA przez oryginalne
`ASAPInfo_Load` i `ASAPInfo_GetOriginalModuleExt`. Nie było błędów
rozpoznania. Rozpoznano 154 MD1 i 31 MD2; MPD nie znaleziono w tej migawce.
To zakres rozpoznawany przez ASAP, nie dowód braku innych wariantów.

`asapconv` odzyskał 183 kompletne pary: 153 MD1 (141 z D15, 12 z D8)
i 30 MD2 z D8. Ich natywne metadane wskazują 177 wejść MD1 i 40 MD2.
W 25 modułach występują dodatkowe wejścia wykryte przez analizator
natywnej kolejności: razem 34 ponad liczbę deklarowaną w źródłowych SAP.
Raport zachowuje różnice metadanych; nie traktuje ich jako równoważności
całej zawartości ani dowodu intencji autora.

Dwie konwersje pozostały nieudane:

| Źródło SAP | Ustalenie |
| --- | --- |
| Jastrzemski / Artic_2 | Segment banku $0fe0–$30df, 8448 bajtów; nagłówek wymaga 8224, pozostaje 224 bajtów ogona. Konwerter ASAP odrzuca ten niekanoniczny koniec segmentu |
| Sychowicz / Jogurt | Segment $8fe0–$9db5 ma 3542 bajty, podczas gdy nagłówek banku wymaga 8224: brakuje 4682 bajtów. Nie uzupełniano ich wymyślonymi danymi |

Nieudane konwersje pozostają w raporcie i powodują kod wyjścia 1 narzędzi.
To nie są dwa niezaliczone przebiegi dekodera natywnego: kompletnego
wejścia z konwertera nie uzyskano. Obsługa ich źródłowych SAP jest
oddzielną ścieżką i nie zastępuje odbioru natywnego modułu/banku.

## Odbiór odtwarzania

Korpus obejmuje wszystkie 217 wejść odzyskanych par, wybieranych przez
publiczne `mpt.subsong`. Każde porównuje natywny model i SDK z oryginalnym
programem 6502 na CPU Sauti. Obejmuje instrukcje samplera, zachowanie
stosu/rezydenta, pełny PCM sprawdzanego okna, reset i seek.

Łącznie odebrano 257 konfiguracji: 177 MD1 i 80 MD2. Publiczne porównania
pierwszego przebiegu obejmują 21749424 ramki MD1 i 9030200 MD2,
razem 30779624. Licznik MD1 pochodzi z nowego komunikatu `public boundary`,
nie starszego licznika prywatnego uwzględniającego dodatkowe INIT.
MD1 wykonał 22592 PLAY (175 limitów i 2 końce track0), MD2 10240.

| Rodzina | Okno i zakończenie |
| --- | --- |
| MD1 | PAL/48 kHz, do 128 PLAY, jawne `track0`; dwa krótsze wejścia kończą się po 96. Pozostałe osiągają LIMIT, nie EOF |
| MD2 | PAL i NTSC/48 kHz, do 128 PLAY, `track0`; kontrola sześciu celów seek/reset i granicy budżetu |

New_Ps1 i Pmix mają dodatkowe wejście 4, kończące track0 po 96 PLAY.
Ich granicę wyznaczono niezależnie z oryginalnych ZEGAR/POZSNG/POZPTR,
przed kolejnym PLAY, a następnie sprawdzono EOF SDK i reset/seek.
Ścisła polityka słusznie odmawia czytania poza logicznymi ścieżkami;
jej wcześniejsze dwa niepowodzenia pozostawiono w osobnym raporcie.
Nie skrócono globalnie prefiksu do 96 ani nie nazwano LIMIT końcem utworu.

W publicznym SDK nieudany seek przekraczający limit wykonania pozostawia
pozycję, ale daje lepki błąd hosta. Test MD2 wykonuje udany seek, aby go
skasować przed dalszym czytaniem. Nie jest to ta sama obietnica co
natychmiastowy dalszy odczyt po `E_OUT_OF_RANGE` na skończonym utworze.

Osobny pełny odbiór Spirit1 zachowuje wcześniejszy tryb bez prefiksu:
3456 PLAY, PAL 3327026 ramek i NTSC 2768365, pełny PCM i track0 EOF,
seek/reset. To regresja dotychczasowego trybu narzędzia, nie pełne
odtwarzanie wszystkich 183 par.

Bramki MD1 executor/stream/SDK, MD2 run/stream/SDK i startup przeszły
osobno dla NASM oraz portable z ASan/UBSan/LeakSanitizerem. Oryginalny
syntetyczny MD1 `run` również przeszedł: 46 konfiguracji, 357083 ramki.
Osobne rzeczywiste próby sanitizerów obejmują Somemuz, oba krótkie
wejścia MD1 i prefiks Spirit1 w PAL/NTSC. Cały korpus to O2 bez sanitizerów.

Wspólny CPU i renderer ograniczają niezależność: to nie zgodność
analogowego PCM z ASAP. Pozostają pełne okna pozostałych utworów,
inne profile/dispatcher, naturalne pętle i niezależne brzmienie.
Pozostałych rodzin nie zmieniono i nie powtarzano ich pełnych korpusów.

## Pełny MD2 Yo i krótki podutwór — 2026-12-20

Yo (wyciąg `0004.md2/.d8`, subsong 0) przeszedł 11840 PLAY do
niezależnej granicy skończonego utworu. Publiczne SDK zgadza się
z wykonaniem oryginalnego programu: PAL 11398145, NTSC 9484212 ramek,
48 kHz, refresh. Zaliczone są reset, sześć celów seek i zachowanie pozycji
po nieudanym seek poza końcem, wraz z dalszym odczytem. O2/NASM.
To rozszerzenie znanego wcześniej prefiksu 128 PLAY, nie nowa para.
Natywny TIME ASAP 237461 ms jest dłuższy od źródłowego SAP 225500 ms;
sprawdzano większe okno. Oryginalny koniec nastąpił przed dodatkowym
PLAY przewidzianym na fazę, z pełnym minimum ramek w obu zegarach.

Skończony podutwór 1 Martwa Cisha (`0115.md2/.d8`, start=36) sprawdza
klasyfikację wcześniejszego EOF przy zadanym budżecie 1000 PLAY:
koniec po 384, PAL 369670 i NTSC 307596 ramek. Ten sam utwór z budżetem
16 pozostaje prefiksem z LIMIT. Odebrano O2 i, dla końca skończonego,
ASan/UBSan (LSan wyłączony). Dodatkowe 19 konfiguracji syntetycznych
samplera/SDK ma 72383 ramki i przeszło ASan/UBSan. Nie wykonano osobnego
ASan całego Yo. Pełny korpus TIME nadal jest w toku.

Dowody: `build/mpt-time-corpus-audit/full-md2/0000.{json,log}`,
`md2-short-controls.json`, `md2-control-*.log`, `md2-sanitized-exit.json`.
Jak wcześniej, wspólny CPU/POKEY ogranicza niezależność porównania PCM.

## Jawne zakończenia i pełne okna TIME — 2026-12-20

`probe_atari8_mpt_sample_corpus.py` wymaga pełnego komunikatu publicznej
sondy zamiast dowolnego wiersza `PASS`. MD1 zapisuje powód `stop`, `track0`
lub `limit`, liczbę PLAY i ramek. MD2 wymaga obu profili PAL/NTSC z refresh
oraz obu potwierdzeń reset/seek; zapisuje osobne liczniki. Sam poprawny kod
procesu nie wystarcza do zaliczenia. MD2 opisuje teraz faktyczne zakończenie,
także gdy STOP/track0 wystąpi przed zadanym budżetem prefiksu.

`--require-finite` odrzuca poprawny prefiks kończący się LIMIT. Służy do
prób wymagających STOP/track0, nie do wymuszania EOF zapętlonym utworom.
`--metadata-time` dobiera dla każdego wejścia budżet pokrywający dodatni
TIME jego natywnego podutworu obliczony przez zewnętrzny ASAP. Wybiera
większy z tego TIME i wszystkich dodatnich TIME źródłowego SAP, aby nie
zakładać mapowania podutworów SAP na dodatkowe wejścia natywne. Dodatkowy
jeden PLAY pokrywa fazę startu. Limity `--md1-calls`/`--md2-calls` są wtedy
jawnym górnym ograniczeniem; za mały budżet jest błędem konfiguracji.

Dla profilu PAL/312 okno ma co najmniej `TIME * 48000 / 1000` ramek.
Drugi profil MD2 zachowuje to samo okno wywołań muzycznych na dokładnym
zegarze NTSC i siatce 262, z odpowiednio przeliczonym minimum ramek.
Raport odróżnia pełne okno TIME z LIMIT od niezależnie potwierdzonego
wcześniejszego STOP/track0. Nie tworzy detektora pętli audio ani nie
przypisuje jednego TIME SAP konkretnemu dodatkowemu podutworowi.

`--timeout` ustala limit pojedynczego procesu w sekundach, domyślnie 300.
Raport zapisuje okno referencyjne, minimum ramek, wynik jego pokrycia,
wybrane zmienne środowiska sondy i podsumowanie odczytanych zakończeń.
Dotychczasowe domyślne budżety i tryby strict/track0 pozostają bez zmian.

Pierwsze pełne MD2 Yo ujawniło sztywny limit 100 milionów instrukcji sondy.
Zastępuje go 64-bitowy licznik i granica zależna od przyjętej siatki PLAY,
opóźnienia oraz budżetu wywołań, z zachowaniem 100000 iteracji zapasu na
ogon. Każda iteracja przesuwa oryginalny CPU o co najmniej jeden zegar;
krótkie fixtures zachowują dawny limit. Nie zmieniono dekodera ani ABI.

Parser sprawdzono na istniejących 217 logach odbioru (257 profili), pełnym
MD1 ze STOP i pełnym Spirit1 MD2. Pięć kontroli odrzuca obcy PASS,
powielony komunikat, zerowe ramki i niepełne dowody MD2. Dziesięć prób
integracyjnych obejmuje także TIME, odrzucenie zbyt krótkiego okna oraz
rzeczywisty timeout procesu. Odtwarzają zapisane logi wyłącznie w celu
sprawdzenia narzędzia; nie są nowymi przebiegami audio.

Dowody: `build/mpt-time-corpus-audit/`, `driver-receipts.json`,
`driver-integration.json`, `source-snapshot.json` oraz logi kontroli.
Pierwsze podejście finite-only w `build/mpt-finite-corpus-audit/`
zatrzymano po wykazaniu ograniczenia sondy MD2 i rozpoznaniu LOOP
w pierwszym SAP MD1. Zachowano je z raportami `full-*-cancelled.json`;
nie są zaliczonym odbiorem. Ówczesne pełne przebiegi TIME obejmują 217 dostępnych wejść; ich
końcowe wyniki i ograniczenia są opisane w sekcji „Zamknięty przebieg
bazowy TIME a aktualny kod”. Samo uruchomienie nie zalicza korpusu.

```sh
python3 tests/probe_atari8_mpt_sample_corpus.py /fresh/extraction/report.json \
  /external/reference /tools/md1-public-reference /tools/md2-public-reference \
  /fresh/full-playback --workers 2 --md1-end track0 \
  --md1-calls 100000 --md2-calls 100000 --metadata-time --timeout 1800
```

## Budżet seek długiego okna MD1

2026-12-20: pełne okno „Big_2” ujawniło ograniczenie konfiguracji sondy:
PCM i reset przeszły, lecz seek do ostatniej ramki przekroczył domyślny
limit 600 sekund. Sonda publiczna MD1 ustawia teraz istniejącą opcję
`mpt.seek_limit_seconds` na co najmniej 600 sekund lub zaokrąglony w górę
czas przyjętego budżetu PLAY wraz z opóźnieniem początkowym i sekundą
zapasu. Mnożenie ma kontrolę przepełnienia. Domyślne limity dekodera,
ABI i długość sprawdzanego okna pozostają bez zmian.

Powtórzenie zachowało pełne 635890 ms z metadanych źródła, 31707 PLAY
i 30523734 ramki PAL/48 kHz. Przy jawnym budżecie seek 637 sekund
przeszły pełne porównanie PCM, reset i seek do końca okna. Krótki prefiks
128 PLAY zachował minimum 600 sekund; syntetyczne publiczne próby MD1
przeszły ASan/UBSan (bez LSan).

Dowody: `build/mpt-seek-budget-audit/big2-full-exit.json`,
`big2-full.log`, `small-controls.json` i `source-snapshot.json`.
Pierwotny błąd pozostaje w
`build/mpt-time-corpus-audit/full-md1/0025.json`; pozytywny wynik jest
osobnym powtórzeniem na zamrożonych źródłach, nie zmianą starego raportu.
Cały korpus MD1/MD2 nadal wymaga zakończenia i osobnego odbioru.

## Końcowy łańcuch skoków bez nowych wzorców

2026-12-20: odebrano poprawkę końca „PSH4_2” MD2. Pełny utwór ujawnił końcowe
`FF 1E` w pozycji 30 kanału 0, po 30 zwykłych pozycjach. Oryginalny
player po 4800 PLAY wchodził w pętlę parsera kolejności i dochodził do
limitu 10000 instrukcji sondy. Ślad obejmuje PC `$053B`–`$0552`;
nie jest to wydłużona, ale kończąca się obsługa wiersza.

ASAP `ASAPInfo_ParseMptSong` odróżnia ponowne odwiedzenie pozycji
w samym łańcuchu skoków od powrotu po odtworzeniu wzorca. Pierwszy
przypadek kończy utwór, drugi jest rzeczywistą pętlą muzyczną.
Źródło ASAP ma SHA-256
`08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72`.

Polityka `mpt.end=track0` rozpoznaje teraz również taki końcowy cykl
kanału 0 przed zużyciem kolejnego PLAY. Wykorzystuje istniejący,
ograniczony resolver NASM/portable na kopii stanu głosu. EOF zachowuje
licznik wywołań, timery, kanały i poprzedni wynik, tak jak fizyczny
koniec track0. Naturalny koniec ma pierwszeństwo również dokładnie
na granicy budżetu. `strict` nadal zwraca LIMIT dla cyklu skoków;
zwykłe pętle odtwarzające wzorce pozostają aktywne. Błędne adresy,
niepełne pary oraz oryginalny STOP zachowują dotychczasowe znaczenie.
Nie dodano ABI ani interfejsu asemblera.

Sonda oryginalnego CPU rozpoznaje tę granicę osobnym przejściem po
surowych bajtach pliku i rzeczywistym kursorze playera. Nie korzysta
z odpowiedzi natywnego resolvera. Zachowano guard 10000 instrukcji,
metadane 96268 ms i dopuszczone 4801 PLAY. Odtwarzanie kończy się
na niezależnie rozpoznanej granicy po 4800 PLAY:

| Profil PSH4_2 | Wynik publicznego SDK względem oryginalnego CPU |
| --- | --- |
| PAL, 48 kHz, refresh | 4620870 ramek, dokładny PCM, EOF |
| NTSC, 48 kHz, refresh, siatka 262 | 3844951 ramek, dokładny PCM, EOF |

Oba profile przeszły reset, sześć celów seek i zachowanie pozycji po
nieudanym seek za końcem. PAL obejmuje całe deklarowane 96268 ms;
NTSC ma odpowiednio krótsze okno przy tej samej liczbie PLAY.
Kontrola negatywna ze starym dekoderem i nowym niezależnym oraklem
dochodzi do błędu statusu końca strumienia. Testy sterowania przeszły
NASM i portable z ASan/UBSan, obejmując cztery warianty rodziny,
jedno- i dwupozycyjne cykle oraz koniec dokładnie przy limicie.
Dodatkowe 12 kontroli (cztery warianty i trzy pozostałe kanały) potwierdza,
że cykle skoków poza kanałem 0 nadal dają LIMIT bez zmiany stanu,
a nie EOF całego utworu; NASM i portable przeszły ASan/UBSan.

Porównanie analizy sterowania przed i po zmianie obejmuje wszystkie 217
dostępnych wejść MD1/MD2 przy budżecie 100000 wywołań analizy. Jedyną
zmianą wyniku `track0` jest PSH4_2: LIMIT przechodzi w skończony koniec
po 4800 PLAY. Wszystkie wyniki `strict` pozostają zgodne. To analiza
sterowania, bez wykonywania instrumentów, samplera i renderowania PCM;
nie zastępuje pełnego korpusu audio.

Rozszerzone porównanie obejmuje także 551 wejść w 457 modułach MPT:
wyniki `track0` i `strict` przed i po poprawce są zgodne we wszystkich
przypadkach. Dla Overmind_8 zachowano ten sam jawny zasób instrumentu
pod adresem `$DBAA` co w poprzednim pełnym audycie; nie dodano domyślnego
wypełniania pamięci. Raport `mpt-control-impact-with-memory.json` zawiera
hashe wejść, narzędzi i zasobu. Pierwszą próbę bez tego zasobu zachowano
w `mpt-control-impact-initial-diagnostic.json`; jej odmowa parsera
nie była nową regresją dekodera.

Dowody: `build/md2-psh4-audit/`, `order-layout.json`,
`diagnostic-exit.json`, `fixed-source-snapshot.json`,
`fixed-full-exit.json` i `negative-full-exit.json`. Pierwotny wynik
`build/mpt-time-corpus-audit/full-md2/0020.json` pozostaje bez zmian.
Poprawkę sprawdzono zarówno z opublikowanym POKEY v39, jak i roboczym v48.
W obu zestawach przeszły pełne regresje MPT NASM/portable z ASan/UBSan
oraz pełne PSH4_2 w PAL/NTSC. Dowody wersji opublikowanego renderera:
`main-source-snapshot.json`, `main-mpt-0-exit.json`, `main-mpt-1-exit.json`
i `main-fixed-full-exit.json`. Wyjaśnienie komentarza interfejsu po
zamrożeniu źródeł ma dowód identycznego preprocessingu
`header-comment-equivalence.json`. Standardowe pełne bramki POKEY v48
zakończyły się; [rzeczywisty VGM/VGZ na v48](ATARI8_VGM_REAL_CORPUS.md)
również przeszedł porównanie. [Dodatkowy odbiór sześciu wejść LZSS](ATARI8_LZSS_V48_CORPUS.md)
także zakończono: 96 strumieni i 240 przebiegów adapterów na rdzeń.
Wspólny renderer z oryginalnym CPU nie zalicza niezależnego analogowego
PCM ani całego korpusu.

## Odtwarzanie i dowody

`tests/probe_atari8_mpt_native_extract.py` przyjmuje archiwum, bibliotekę
współdzieloną ASAP, `asapconv` i nowy katalog wyjściowy. Bibliotekę można
zbudować z dostarczonego zewnętrznie `asap.c` przez
`cc -O2 -fPIC -shared /external/asap.c -o /fresh/libasap.so`.
Manifest zawiera hashe źródeł SAP, odzyskanych plików i narzędzi.
Muzyka, banki i obcy player nie trafiają do repozytorium.

Sondy `public-reference` budują istniejące bramki
`run_atari8_mpt_md1_exec_tests.sh` i `run_atari8_mpt_md2_run_tests.sh`
po podaniu `MPT_REFERENCE_DIR` z `mpt.obx` i `mpt.labels`.

```sh
python3 tests/probe_atari8_mpt_sample_corpus.py /fresh/extraction/report.json \
  /external/reference /tools/md1-public-reference /tools/md2-public-reference \
  /fresh/playback --workers 4 --md1-end track0 --md2-prefix-calls 128
```

Bez nowych opcji MD1 pozostaje strict, a MD2 wymaga całego STOP/track0.
Bezpośrednie próby używają `MD1_ORACLE_END=track0` lub
`MD2_ORACLE_CALL_LIMIT=128`; brak tych zmiennych zachowuje stare wywołania.

Dowody lokalne: `build/mpt-native-corpus-audit/`, raport ekstrakcji
`extracted-final/report.json`, odbiór `prefix-track0/report.json`,
`init-reference.log`, logi `*-sanitized-*`, `spirit-full-final.log`
i `conversion-diagnostics.json`. Pierwszy audyt `playback/` zatrzymano
po potwierdzeniu sztywnego limitu 100 milionów instrukcji narzędzia MD2;
częściowe wyniki i przerwane procesy zachowano w `cancelled.json`.
Nie jest zaliczonym pełnym odbiorem. `prefix-final/` zachowuje poprzednią
próbę strict z dwoma błędami poza logicznymi ścieżkami. Żadnego z tych
wyników nie zastąpiono po cichu wynikiem pozytywnym.

Manifest zaakceptowanego etapu: `accepted-evidence.json`, SHA-256
`a1b1a5c427e5333d667ccfe8538fa0f592a705a7f42593a5b49215db551d705a`.
Ma jawny kod 1 drivera korpusu przez dwie konwersje oraz 217 pozytywnych
przebiegów odzyskanych wejść. Nie oznacza ukończenia całej rodziny.

## Zarezerwowany ogon track0 — Spirit Vision 8

2026-12-20: pełne okno MD1 „Spirit_Vision_8” ujawniło parę `F0 0D`
w ostatniej pozycji 13 kanału 0 (28 bajtów tracka). Po 2496 PLAY
natywny resolver zgłaszał UNSUPPORTED: `F0` nie mieści się w tabeli
64 wzorców. Oryginalny player nie wykonuje tu STOP; próbuje odczytać
wzorzec poza tabelą. Nie dodano emulowania nieznanej pamięci gościa.

ASAP `ASAPInfo_ParseMptSong` kończy analizę metadanych, gdy odczyta
numer wzorca >=64. Wykorzystano tę wskazówkę przy doprecyzowaniu jawnej
polityki kontenera Sauti: `mpt.end=track0`, po poprawnym prefiksie,
kończy również przed wczytaniem zarezerwowanego numeru 64..253 w kanale 0,
także poprzez łańcuch skoków. Nie skrócono budżetu do błędnego miejsca:
zachowano dopuszczone 2498 PLAY, a granica następuje naturalnie po 2496.
Nie skopiowano kodu ASAP. Jego analiza metadanych sprawdza też pozostałe
kanały; Sauti zachowuje dla ich zarezerwowanych numerów błąd zamiast EOF.

`strict` nadal zgłasza UNSUPPORTED. Zarezerwowany pierwszy wpis pozostaje
błędem również w `track0`. `FE` i `FF` zachowują znaczenie STOP/skoku,
a niepoprawne adresy i niepełne dane nie stają się końcem utworu.
EOF nie zużywa dodatkowego PLAY i zachowuje stan timerów, głosów oraz
poprzedni wynik; działa także dokładnie na granicy budżetu.
Wykorzystano istniejący resolver NASM/portable, bez nowego ABI,
interfejsu asemblera i przepisywania działającego C.

Sonda MD1 ustala granicę z surowych wskaźników i bajtów pliku oraz
kursora oryginalnego CPU. Nie pyta natywnego parsera/resolvera o wynik.
Pomocniczy orakl ma testy zakresów, skróconych danych, skoków i cykli.
Dla czterech wariantów rodziny po 6080 przypadków NASM i portable
przeszło ASan/UBSan: wszystkie 190 numerów, bezpośrednio i przez skok,
limity, błędny początek, pozostałe kanały oraz niezmienność stanu/wyniku.
Nowa regresja odrzuca poprzednio opublikowany kod.

Rzeczywisty MD1, PAL/48 kHz, D15, odświeżane nieliniowe PCM, przeszedł
osobno NASM i portable już z ważonym DAC. Każdy przebieg porównał
oryginalny CPU z natywnym wykonaniem: 2496 PLAY, 534386 zapisów DAC,
2402933 ramki wewnętrznego porównania oraz 2402855 ramek publicznego
strumienia. Różne liczniki wynikają z początku i ogona osi czasu sondy;
nie są dwoma długościami pliku. Publiczny EOF, reset i seek przy końcu
przeszły. Ten profil nie zalicza pozostałych siatek ani niezależnego
analogowego PCM: oba wykonania korzystają ze wspólnego modelu POKEY.

Świeża kontrola sterowania 217 wejść MD1/MD2 zmienia wyłącznie
„Spirit_Vision_8”: UNSUPPORTED przechodzi w skończony koniec track0
po 2496 PLAY. Wszystkie wyniki strict pozostają zgodne. Kolejne 551 wejść
w 457 modułach MPT zachowuje oba wyniki; dla Overmind_8 użyto tego samego
jawnego zasobu pod `$DBAA`. To kontrola sterowania przy budżecie 100000,
a nie nowy pełny korpus PCM.

Pełne standardowe regresje MPT zakończyły się kodem 0 osobno dla NASM
i portable z ASan/UBSan (LSan wyłączony), na identycznych zamrożonych
źródłach z nowym DAC. Po ich zakończeniu rozszerzono wyłącznie narzędzia
odbioru: parser pełnego korpusu rozpoznaje jawne `track0-reserved`.
Pięć testów dowodów czasu i granic przeszło, w tym odrzucanie nieznanych,
niepełnych, zerowych i powielonych potwierdzeń. Sprawdzono rzeczywiste
logi obu nowych przebiegów, bez ponownego zaliczania ich jako nowych PCM.

Dowody: `build/md1-reserved-implementation/`, `snapshot.json`,
`unit-verified.json`, `negative.json`, `candidate-equivalence.json`,
`control-verified.json`, `real-exit.json`, `real-portable-exit.json`
`driver-verified.json`, `verified.json` i odpowiadające logi. Pierwotne niepowodzenie
`build/mpt-time-corpus-audit/full-md1/0158.json` pozostaje bez zmian.

## Zamknięty przebieg bazowy TIME a aktualny kod

Pełny przebieg na zamrożonym `a5d6284e` zakończył się błędami,
których późniejsze poprawki nie zmieniają w historyczny sukces:

| Rodzina | Wynik dostępnych wejść | Poprawnie porównane ramki pierwszego odczytu |
| --- | --- | --- |
| MD1 PAL | 175/177; Big_2 i Spirit_Vision_8 nie przeszły | 1120038949 |
| MD2 PAL i NTSC | 39/40; PSH4_2 nie przeszedł | 512012823 w 78 profilach |

Artic_2 i Jogurt pozostają niedostępne po konwersji; nie są pomijanymi
sukcesami dekodera. Dowody z ponownego odczytu logów i hashów to
`build/mpt-time-corpus-audit/full-md1-verified.json` i
`full-md2-verified.json`. Big_2 i PSH4_2 mają osobne opisane wyżej odbiory;
Spirit_Vision_8 ma odbiór nowego trybu końca opisany w poprzedniej sekcji.

Następny przebieg na zamrożonym `4ce803b0` nadal używa starego,
jednolitego DAC. Jego MD1 zakończył się sygnałem 143 po czterech
poprawnych wejściach; przyczyny przerwania nie ustalono. Nie jest pełnym
odbiorem. Zachowano pliki i `full-md1-interrupted.json` w
`build/mpt-v48-time-corpus-audit/`. Osobny MD2 zakończył się 2026-12-21:
40/40 dostępnych wejść przeszło oba profile PAL/NTSC, bez skracania TIME.
Cały sterownik zachowuje kod 1, ponieważ Jogurt pozostaje błędem konwersji.
Nie uzupełniano brakujących danych banku. Raport i poszczególne logi są w
`build/mpt-v48-time-corpus-audit/full-md2/`; ponowne parsowanie pełnych
potwierdzeń granic, reset/seek oraz exact PCM/tell dało 520478644 ramek
w 80 profilach (`full-md2-verified.json` w katalogu nadrzędnym).
Żaden wynik starego DAC nie dowodzi pełnego korpusu na nowym ważonym DAC.
Taki osobny pełny odbiór rozpoczęto w `build/md2-weighted-time-audit/`,
z zamrożonymi źródłami, NASM, tymi samymi oknami i limitami; pozostaje
nieukończony. Trwający MD1 z ważonym DAC jest odrębnym przebiegiem
w `build/md1-reserved-implementation/full-time-md1/`.
