# RMT v0 — historyczne pliki i niezależny player

Stan: 2026-12-21, baza Sauti `abc5e117`. Etap pozyskania wzorca i pomiaru
rozbieżności, bez zmiany dekodera ani progów odbioru.

## Materiał i kontrola wzorca

[Oficjalny wykaz wersji RMT](https://github.com/raster-atari-org/RASTER-Music-Tracker/blob/78f89a9cdbbc021417ecbe2ba11312612ec02c8a/doc/rmt_versions.md)
wskazuje archiwa 1.00, 1.01 i 1.02 beta oraz źródła dawnego playera.
Pobrano pięć małych ZIP z podanych adresów autora. Wersje HTTPS odmawiały
połączenia; oryginalne odnośniki HTTP działały. URL, rozmiary i lokalne
SHA-256 zapisano w `tests/rmt_v0_historical_sources.json`.

Archiwa zawierają dziesięć różnych, autentycznych modułów z bajtem wersji
0: dziewięć RMT4 i jeden RMT8. Nie są konwersjami z v1. Trzy utwory mają
także gotowe historyczne eksporty SAP. Źródło `rmtplayr.a65` deklaruje
wersję `0.20030203` i obsługuje mono oraz stereo.

Niezmienione źródło złożono XASM 3.3.0 dla `STEREO8T=0` i `1`.
Wszystkie 2049 bajtów mono oraz 2302 bajty stereo zapisane w obiektach
są identyczne pod tymi samymi adresami z kodem gotowych SAP Delta i First.
Potwierdza to użyty player, bez zastępowania go nowym driverem ASAP.
Windowsowych plików EXE nie uruchamiano.

## Wynik porównania

Najpierw porównano trzy oryginalne moduły z ich niezmienionymi eksportami
SAP, po 300 wierszy. Każdy natywny przebieg zwrócił kod 0, ale ścisłe
porównanie rejestrów nie przeszło. Odczyt modułu wyjętego bezpośrednio
z eksportu SAP daje taki sam natywny strumień jak oryginalny plik RMT;
różnic nie wyjaśnia więc pomylenie wersji utworu z tego archiwum.

Następnie użyto złożonego starego playera i niezmienionego pierwszego
segmentu każdego modułu w diagnostycznych SAP. Własny krótki INIT wybiera
linię 0 i wywołuje oryginalne wejście playera. Dla trzech gotowych
eksportów pierwsze 301 wierszy takich opakowań jest identyczne z wynikiem
niezmienionych historycznych SAP. Wszystkie moduły mają instrument speed 1.

Każdy z dziesięciu modułów porównano przez 15000 wierszy przy granicach
ramek PAL: natywny tryb logiczny Sauti oraz oryginalny player uruchomiony
przez niezmieniony `asapscan`. Bez przesuwania wierszy i doboru fazy:

| Moduł | Kanały | Identyczne całe wiersze / 15000 | Ścisły odbiór |
| --- | ---: | ---: | --- |
| delta | 4 | 13740 | nie przeszedł |
| horror | 4 | 14156 | nie przeszedł |
| first | 8 | 13532 | nie przeszedł |
| audctl | 4 | 14994 | nie przeszedł |
| bassandnoise | 4 | 14992 | nie przeszedł |
| speedchanges | 4 | 14976 | nie przeszedł |
| likeac64 | 4 | 14745 | nie przeszedł |
| multiecho | 4 | 3702 | nie przeszedł |
| humblebee | 4 | 10334 | nie przeszedł |
| trackloops | 4 | 7382 | nie przeszedł |

To 150000 porównanych wierszy, bez błędów natywnego odczytu. Żaden moduł
nie spełnił warunku zerowych różnic. Liczba zgodnych wierszy nie jest
procentem ukończenia kodeka. Są to ograniczone okna, nie dowód naturalnego
EOF, wszystkich wejść ani zgodności PCM. Próby wykonano w O2 bez
sanitizerów. Referencję przerwano zamknięciem jej stdout po zebraniu
żądanego prefiksu; zapisany SIGPIPE nie oznacza błędu dekodowania SAP.

## Wniosek do dalszej implementacji

Dawny `rmt_play` najpierw wykonuje `SetPokey`, zapisując poprzednio
przygotowane wartości, a dopiero później aktualizuje tempo i instrumenty.
INIT wcześniej przygotowuje pierwszy wiersz oraz instrumenty. Pierwszy
zapis playera daje zerowe rejestry, podczas gdy natywny krok Sauti już
zwraca nutę. Trzeba odtworzyć pełną kolejność i semantykę v0, także dla
zmian wiersza, instrumentów i stereo.

Diagnostyczne porównanie po przesunięciu o jeden krok nie uzgadnia całych
przebiegów; nie przyjęto go jako poprawki ani zaliczenia. Dotychczasowa
zgodność sztucznie przepakowanych v1/v0 sprawdzała interpretację danych,
ale nie dowodzi zgodności z historycznym playerem. Obsługa v0 pozostaje
nieukończona i eksperymentalna. Tego wyniku nie przenosi się na v1/v2.

Dowody lokalne: `build/rmt-historical-v0-audit/` — `downloads.json`,
`inventory.json`, `extracted.json`, `original-player-bytecheck.json`,
`probe-build.json`, `pilot.json`, `captured-registers.json`,
`baseline-report.json`, kompletne strumienie w `baseline/` oraz logi.
Muzyka, ZIP, kod obcego playera i jego obiekty pozostają poza Git.

## Poprawka semantyki v0 — 2026-12-21

Po powyższym pomiarze przygotowano i zweryfikowano osobnego kandydata,
a następnie włączono poprawkę do głównego kodu. Odtwarza trzy zachowania oryginalnego
playera: przygotowanie pierwszego wiersza w INIT, zapis poprzednio
obliczonych rejestrów na początku PLAY oraz wstępne załadowanie pierwszej
wartości tabeli instrumentu. Uwzględnia też początkowy licznik tempa,
stałą tabelę jednoelementową, aktualizowanie tuningu przygotowanych głosów
i obecność oczekujących rejestrów w porównaniu stanu cyklu.

| Próba kandydata | Wynik | Zakres dowodu |
| --- | --- | --- |
| Dziesięć autentycznych modułów z tabeli powyżej | 150000/150000 identycznych wierszy | Te same oryginalne referencje, bez przesunięcia; ponowione z ASan/UBSan |
| Osiem własnych przykładów mono/stereo | 512/512 identycznych wierszy | Wzorce wygenerowane oryginalnym playerem, tabela jedno-/dwuelementowa, tryb względny i kumulacyjny |
| Kontrola negatywna nowych wzorców | Poprzedni kod odrzucony | Test wykrywa rzeczywisty błąd startu, nie tylko powtarzalność nowej implementacji |
| Własny strumień v0 mono/stereo | 8 konfiguracji przeszło | PAL/NTSC × 8/48 kHz, własność wejścia, porcjowanie, seek z checkpointami i od początku, reset, odrzucony seek, TIME/EOF i limit cyklu; ASan/UBSan |
| Dodatkowe własne wzorce oryginalnego playera | 24/24 przebiegi zgodne, po 64 wiersze | Mono/stereo, tempo 1/4, instrument speed 1/2/3/4/6/8; dokładne dzielniki ramki PAL |
| Regresja v1 względem poprzedniego kodu | 1937/1937 wejść, 123968 identycznych wierszy | Po 64 logiczne wiersze z każdego dostępnego wejścia istniejącego zbioru; porównanie różnicowe, bez nowego niezależnego odbioru PCM |

LSan był wyłączony z powodu środowiska ptrace. Dotychczasowe niezmienione
testy playera, analizy cyklu i strumienia przeszły. Test identycznego PCM
v0/v1 oraz test głosu zakładający identyczny start obu wersji mają błędne
założenie historyczne. W izolowanym kandydacie zastępują je niezależne
wzorce rejestrów oraz porównanie adaptera SDK ze strumieniem natywnym v0;
porównanie układu danych instrumentu pozostaje, z jawnym wyrównaniem jego
stanu początkowego. Zachowano pierwotny wynik odrzucenia starego testu.

Pełna samodzielna regresja RMT zakończyła się kodem 0 po 1371,35 s:
`sh tests/run_atari8_rmt_tests.sh`, ASan/UBSan, LSan wyłączony, bez
opcjonalnych zewnętrznych referencji. Zawiera pełną wspólną regresję
zegarów POKEY oraz nowe wzorce v0. Końcowe porządkowanie komentarzy
i formatowania nie zmieniło tokenów obu jednostek C po preprocessingu;
nowe próby v0 powtórzono na końcowych źródłach z wynikiem dodatnim
i kontrolą negatywną poprzedniego kodu. Nie zmieniono publicznego ABI
ani wspólnego POKEY. Powyższe wyniki nie dowodzą niezależnej zgodności
analogowego PCM, dokładnych chwil zapisów wewnątrz klatki, wszystkich
podutworów ani naturalnych końców. W chwili tego odbioru diagnostyczny harmonogram timed-writes nie miał
jeszcze niezależnego odbioru v0; późniejszy pomiar i poprawkę opisano poniżej. Nie rozszerzono zaliczenia na
v2 ani na cały cel pięciu rodzin.

Dowody: `build/rmt-v0-semantics-candidate/`: zachowany pierwszy kandydat,
`v2/comparison.json`, `v2/unchanged-tests/`, `v3/playback-snapshot.json`,
`v3/targeted/results.json`, `v3/playback-tests/results.json`,
`v3/original-fixtures/`, `v3/historical-asan/results.json`,
`v3/speed-matrix/results.json`, `v3/v1-regression/results.json` oraz
`v3/gate.log`, `v3/gate-exit.json`, `v4/snapshot.json`,
`v4/playback-tests/results.json` i `v4/promotion-verified.json`.
Stałe własne przykłady i wzorce są w `tests/rmt_v0_playback_fixture.py`
oraz `tests/rmt_v0_playback_golden.json`; sprawdza je
`tests/test_atari8_rmt_v0_playback.py` wraz z sondą strumienia v0.

## Oryginalny czas zapisów v0 w trybie diagnostycznym — 2026-12-21

Pasywny obserwator niezależnego ASAP przechwycił rzeczywiste wywołania
zapisu POKEY w niezmienionych historycznych SAP Delta, Horror i First.
W każdym przypadku PCM wersji z obserwatorem, zwykłej kompilacji i
asapconv jest identyczne. Oś czasu rozpoczyna się w zapisanej granicy
zakończenia PlaySong; nie przesuwano śladów w celu dopasowania.

Przejęty z v1 harmonogram diagnostycznego `timed-writes` zapisywał v0
za wcześnie. Oryginalny v0 odczytuje AUDCTL instrukcją absolutną LDY,
a v1 stosuje operand natychmiastowy: różnica wynosi dwa cykle przed
wszystkimi zapisami. W stereo dodatkowe absolutne LDA przed końcowymi
AUDCTL dodaje kolejne dwa cykle. To różnice instrukcji w oryginalnych
źródłach, osobno potwierdzone na rzeczywistym dispatchu.

| Harmonogram | Cykle pierwszej pary zapisów | Cykle końcowych AUDCTL |
| --- | --- | --- |
| v0 mono | 40, 44 | 96 |
| v0 stereo | 40, 44 | 173, 177 |
| dotychczasowe v1 mono | 38, 42 | 94 |
| dotychczasowe v1 stereo | 38, 42 | 169, 173 |

Poprawka wybiera osobne stałe v0 wyłącznie w diagnostycznym trybie
przesuniętych zapisów. Domyślne jednoczesne odtwarzanie, publiczne ABI,
wspólny POKEY i harmonogram v1 pozostają bez zmian. Narzędzie
`trace_atari8_rmt_writes.c` przyjmuje dodatkową jawną flagę `--ntsc`;
dotychczasowe dwa sposoby wywołania zachowują stdout i stderr bajtowo.

Odbiór obejmuje dokładne adresy, wartości i czasy wszystkich zapisów:

| Niezależny wzorzec | Przebiegi | Zgodne zapisy |
| --- | ---: | ---: |
| Trzy niezmienione historyczne SAP, po 50 wywołań PAL | 3 | 1800 |
| Własne moduły i oryginalny player, mono/stereo, PAL engine 1–4, po 4 wywołania | 8 | 432 |
| Własne moduły i oryginalny player, mono/stereo, NTSC engine 1–2, po 4 wywołania | 4 | 216 |

Razem **2448/2448 zapisów**, bez dopasowania fazy. Każde przechwycenie
ma kontrolę identyczności PCM obserwatora, zwykłej referencji i konwertera.
Natywne ślady wykonano z ASan/UBSan i wyłączonym LSan; referencja jest
kompilacją O2. Rozszerzony stały test ma 20 konfiguracji, 540 zapisów,
dwa pełne wywołania każdej; stary harmonogram jest odrzucany.
Trzy domyślne ślady bez flagi timed-writes pozostały identyczne.

Wykonano wszystkie pozostałe kroki aktualnej samodzielnej bramki RMT
z ASan/UBSan i wyłączonym LSan: kod 0. Pominięto tylko niezmienioną
wspólną bramkę zegarów POKEY, wcześniej odebraną osobno. W tej bramce
jest 16 prób czasowania PAL; cztery nowe próby NTSC oraz zgodność CLI
sprawdzono dodatkowo na końcowym narzędziu. Nie zmieniano zamrożonych
źródeł podczas testu.

NTSC porównano tylko dla dokładnych dzielników 262 i 131 scanline'ów.
Nie ustalano zaokrąglenia FASTPLAY dla innych prędkości. Wynik dotyczy
modelowych chwil dispatchu emulatora, nie dowodzi faz fizycznego startu
POKEY, wszystkich zmodyfikowanych playerów, analogowego PCM ani pełnego
ukończenia rodziny RMT.

Dowody: `build/rmt-v0-write-dispatch-audit/` — pierwotne przechwycenia,
`baseline-comparison.json`, `instruction-source-pins.json`,
`candidate-snapshot.json`, `candidate-verified.json`, `gate-exit.json`,
`promotion-verified.json`, logi i pełne ślady. NTSC:
`build/rmt-ntsc-write-dispatch-audit/` — `snapshot.json`, cztery osobne
przechwycenia, `verified.json` i `promotion-verified.json`. Obcy player,
muzyka, binaria oraz PCM pozostają poza Git.

## Długie okna publicznego SDK — 2026-12-21

Wszystkie dziesięć autentycznych modułów z pierwszej tabeli przeszło
osobny przebieg publicznego SDK: dziewięć mono i First stereo, każde
przez zadane **300000 ms przy 8 kHz PAL**, po 2400000 ramek. Łącznie to
**24000000 ramek na ścieżkę porównania**. SDK wykryło po jednym wejściu,
linię 0; nie jest to dowód wszystkich potencjalnych ukrytych wejść.

Jawnie zarejestrowany kodek RMT porównano trzema sposobami wyboru wejścia:
bezpośrednia linia sekwencji, domyślne odzyskiwanie oraz jawne odzyskiwanie
automatyczne. Nie jest to osobny test automatycznego wykrywania kodeka.
Całe PCM S16 jest identyczne między tymi ścieżkami. Sprawdzono odczyty
po 37 i 4096 ramek, reset i prefiks, seek do ćwiartki i końcówki okna,
seek dokładnie do EOF, odrzucenie pozycji za EOF bez zmiany wyjścia
`actual`, dalsze poprawne PCM po odrzuconym seek oraz końcowy EOF.

Wykonano zamrożony program z pełnej regresji kandydata semantyki v0,
z ASan/UBSan i wyłączonym LSan. Ten build używa przenośnego DAC;
nie przedstawia się go jako sanitizowanego przebiegu NASM. Późniejsze
poprawki dotyczące diagnostycznego timed-writes nie zmieniły używanej
ścieżki domyślnej. Weryfikator sprawdził źródła, biblioteki i tokeny
preprocessora poza wyłącznie opcjonalnym blokiem timed-writes. Nie
przypisano starszemu plikowi wykonywalnemu nowego commita.

Każdy z dziesięciu przebiegów zwrócił kod 0. Końcowy weryfikator sprawdził
kompletność, wszystkie dokładne komunikaty, wykryte mapy, hashe wejść,
programu i źródeł. Nie użyto krótszych prefiksów zamiast zadanych okien.
To porównanie ścieżek Sauti; nie stanowi niezależnego wzorca analogowego
PCM, natywnego TIME ani naturalnego końca utworów. Te pliki nie dostarczają
tutaj podstawy do takiej deklaracji.

Dowody: `build/rmt-v0-public-window-audit/`: `snapshot.json`,
`report.json`, `verify.py`, `verified.json`, wszystkie dziesięć par logów
mapy i odtwarzania. Binarny SHA-256:
`d37a50570f891c3b601d67745ff16cbd43f7d9952b219c1745e9a0b931f3e3bb`.
Muzyka i pliki wykonywalne pozostają poza Git. Cel pięciu rodzin jest
nadal aktywny.

## Polecenie 7 z parametrem `$80` — 2026-12-21

Szersza macierz efektów ujawniła kolejny rzeczywisty błąd v0. Historyczny
`rmtplayr.a65` w wersji `0.20030203` zawsze zapisuje parametr polecenia 7
jako nową nutę. Dotyczy to również `$80`, który przechodzi przez zwykłą
obsługę nut spoza zakresu. Sauti błędnie używało w tym miejscu późniejszej
konwencji DAC: dawało słyszalny sygnał i pozostawiało poprzednią nutę.

Poprawka ogranicza rozpoznawanie domyślnego znacznika DAC `$80` do
instrumentów innych niż historyczne v0. Zachowuje domyślne zachowanie v1
oraz jawny profil `ATARI8_RMT_COMMAND7_AUDCTL` ze znacznikiem `$FF`.
Nie zmienia ABI, wspólnego POKEY ani pozostałych rodzin.

| Weryfikacja poprawki | Wynik i granice dowodu |
| --- | --- |
| 1024 własne poprawne moduły v0, po 512 mono/stereo | 262144 identyczne wiersze z oryginalnym playerem; polecenia 0–7, zmienne tabele, obwiednie i tempa |
| Wszystkie 256 parametrów polecenia 7, mono/stereo | 512 przypadków, 8192 identyczne wiersze; poprzedni kod różni się wyłącznie dla parametru `$80` w obu układach kanałów |
| Dziesięć nowych stałych przykładów | Parametry 24, 127, 128, 129 i 255, mono/stereo; 640 nowych wierszy. Osiem wcześniejszych przypadków zachowano, łącznie 18 przypadków i 1152 wiersze |
| Dziesięć autentycznych historycznych modułów | 150000 wierszy nowego kandydata zgodnych z istniejącymi przypiętymi referencjami; nie regenerowano starego wzorca |
| Regresja v1 | 1937 wejść, 123968 wierszy identycznych ze świeżo zbudowaną bazą; porównanie różnicowe |
| Własny przypadek `$80`, mono/stereo | Całe 11 s PCM zerowe w PAL/NTSC przy 8/48 kHz; porcjowanie, własność wejścia, seek z checkpointami i od początku, reset, odrzucony seek i TIME/EOF przeszły. Dwa przebiegi starego kodu odrzucone przez warunek ciszy |

Nowe wzorce wykonują niezmieniony historyczny player na przypiętym CPU
ASAP. Własny ograniczony most kończy się normalnie po żądanej liczbie
ramek; nie przerywa się tych nowych referencji przez SIGPIPE. Kod Sauti
zbudowano z ASan/UBSan i wyłączonym LSan. Kompilacja zewnętrznego ASAP
ma dodatkowo wyłączone `shift-base` z powodu znanego przesunięcia w jego
konstruktorze sinc. Ta ulga nie dotyczy Sauti.

Pełna samodzielna bramka `sh tests/run_atari8_rmt_tests.sh` zakończyła
się kodem 0, z ASan/UBSan i wyłączonym LSan. Obejmuje wspólną regresję
zegarów POKEY i 18 wzorców rejestrów. Dodatkowy warunek zerowego PCM
sprawdzono osobno na końcowych plikach testów; nie był częścią tej
uruchomionej wcześniej bramki. Zamrożonych źródeł nie zmieniano w trakcie
pracy. Końcowe pliki kodu i testów sprawdzono względem obu odebranych kopii.

Wymóg zerowego PCM jest własną niezmienniczą cechą tego wyciszonego
przykładu, nie niezależnym odbiorem analogowego PCM wszystkich utworów.
Szeroki test v1 sprawdza brak regresji rejestrów, nie nowy pełny TIME.
Wyniki nie zamykają faz sprzętowego początku, zmodyfikowanych playerów,
nieokreślonych payloadów PLR/TUN v2 ani całego celu pięciu rodzin.

Dowody lokalne: `build/rmt-v0-command7-audit/`, w szczególności
`wide/results.json`, `all-command7/report.json`, `goldens-verified.json`,
`historical/results.json`, `v1-regression/results.json`,
`extra-tests-exit.json`, `focused-verified.json`, `gate-terminal.json`,
`promotion-verified.json`, zamrożone źródła, ślady
i logi. Pierwotny generator z błędnym numerem instrumentu zachowano
w `build/rmt-v0-wide-effects-audit/`; jego odrzucenia nie uznano za błąd
kodeka. Player, muzyka i pliki wykonywalne pozostają poza Git.

## Zwalnianie kanału filtru i PCM do końca cyklu (2026-12-26)

W historycznym v0 bieżące PLAY wysyła poprzednio przygotowane rejestry
i oblicza kolejny zestaw. Przy rozłożonych zapisach układ POKEY w chwili
tych obliczeń nadal zawierał wartości o jedno wywołanie starsze od zestawu
wysyłanego. Jeśli filtr pożyczył nieaktywny kanał 3 lub 4, a następnie go
zwolnił, Sauti mogło przywrócić starszy dzielnik. Dotyczyło to także
wyciszonych kanałów. W trybie logicznym i przy jednoczesnych zapisach
bieżący zestaw był już wpisany do POKEY, więc wcześniejsze porównanie
150 000 wierszy nie wykrywało tego błędu.

Przed poprawką Delta miała 33 różnice, Likeac64 160, Humblebee 112.
Pierwsza różnica w Delcie wystąpiła przy zegarze 91 054 152 od końca
INIT. Pod $D204 player zapisał 92, a Sauti 91. Teraz dla nieaktywnych
kanałów v0 zachowujemy AUDF i AUDC z wysyłanego zestawu. Harmonogram
zapisów i reguły v1/v2 pozostały bez zmian.

Nowa próba w `tests/test_atari8_rmt_write_cycles.py` przełącza oba filtry
co wywołanie. W dziewięciu PLAY sprawdza łącznie 243 operacje mono i stereo
wraz z wartościami. Poprzedni kod różnił się w 8 i 16 miejscach, poprawiony
we wszystkich miejscach odpowiada historycznemu playerowi. Testy śladu
wraz z przypadkami granicznymi przeszły z ASan, UBSan i LeakSanitizerem.

| Odniesienie PAL, linia 0 | PLAY | Zgodne zapisy PLAY | Ramki 48 kHz | Maks. błąd S16 | Maks. RMS błędu kanału |
| --- | ---: | ---: | ---: | ---: | ---: |
| 3 oryginalne SAP (Delta, Horror, First) | 8 512 | 99 648 | 8 194 340 | 2 | 0,527714 |
| 7 modułów z historycznym playerem i testowym INIT | 5 568 | 50 112 | 5 360 205 | 2 | 0,513054 |

Sonda sprawdza niezmienność PCM ASAP po podłączeniu obserwatora, następnie
zegar, adres i wartość każdego zapisu PLAY. Model C012294 dostaje zapisy
INIT i PLAY z oryginalnego programu. Obowiązuje [metoda z limitem 7 jednostek
S16](ATARI8_RMT_SKCTL_PCM.md#wzorzec-pcm-i-granica-błędu) i profil
`staggered` z `skctl64` oraz ramką INIT. Próbki float adaptera Sauti
odpowiadały dokładnie S16 z publicznego SDK po podzieleniu przez 32768.
Sprawdzono EOF, ponowne odczyty od ostatniej ramki, jednej trzeciej oraz
początku. Wszystkie rekordy wyników dla NASM i C były identyczne.

Żaden z trzech eksportów nie określa TIME. W każdym module zastosowano
limit Sauti (wstęp i jeden obieg), bez nadpisywania długości w SDK.
Liczby PLAY są przypiętymi wartościami regresyjnymi. ASAP generuje pełne
milisekundy, ale porównanie kończy się po zegarze ostatniej próbki Sauti.
To dowód zgodności w tym przedziale. Nie ustala czasu zakończenia
zamierzonego przez autora, stanu sprzętu po włączeniu ani zachowania
innych sterowników i linii wejścia.

### Powtórzenie pomiaru

Katalog audytu zawiera rozpakowane pliki z manifestu w
`extracted/rmt10b/beta10/` i dwa lokalne obiekty `original-player-0.obx`
oraz `original-player-1.obx` opisane wyżej. Sonda sprawdza ich SHA-256.
Zbuduj sondę [SDK z adapterem](ATARI8_RMT_SKCTL_PCM.md#adapter-odtwarzacza-z-mapą)
jako `build/sap-map-player`, z flagą `-DRMT_COMPARE_PLAYER`.
Podaj ścieżkę nowego raportu.

```bash
src=src/decoders/retro/atari8
cc -O3 -std=c11 -DSAUTI_RMT_ROW_EXTERNAL tests/trace_atari8_rmt_writes.c \
  "$src"/atari8_{rmt,rmt_voice,rmt_cycle,rmt_player,pokey,pcm}.c \
  build/sauti_rmt_row.o -lm -o build/v0-trace
python3 tests/probe_rmt_v0_pcm.py build/rmt-historical-v0-audit "$ASAP_SOURCE" \
  "$RMT_POKEY_REFERENCE_DIR" build/v0-trace build/sap-map-player build/v0-pcm.json --jobs 6
```

Dla wersji C pomiń definicje `SAUTI_RMT_ROW_EXTERNAL` i
`SAUTI_POKEY_DAC_EXTERNAL` oraz obiekty NASM. Konwersję PCM adaptera
dołącz przez `src/portable/sauti_rmt_pcm_portable.c`.

### Wszystkie linie startowe v0

Dodaj `--all-lines` do powyższego wywołania Pythona i wybierz nowy plik
raportu. Dla 10 modułów PAL sprawdzono 19 linii wzorców oraz 10 końcowych
skoków. Dla linii 0 w Delta, Horror i First użyto oryginalnego SAP.
Pozostałe wejścia uruchamia własny INIT z numerem linii przekazanym
historycznemu odtwarzaczowi. W First start od linii 1–4 daje 10 wywołań
PLAY wstępu i 2560 w pętli. Pomiar kończy się na granicy cyklu Sauti.

| Start | PLAY | Zapisy POKEY | Różnice zapisów | Ramki PCM |
| --- | ---: | ---: | ---: | ---: |
| 10 linii zerowych | 14 080 | 149 760 | 0 | 13 554 545 |
| 19 dodatkowych linii | 43 560 | 507 600 | 0 | 41 934 380 |
| Razem | 57 640 | 657 360 | 0 | 55 488 925 |

W obu kompilacjach (C i NASM) wyniki każdej pozycji były identyczne.
Porównano takt, adres i wartość zapisu. Dla PCM C012294 przy 48 kHz,
`staggered`, `skctl64` i `init_frame=on` największe odchylenie wyniosło
2 jednostki S16 przy tolerancji 7, a maksymalny RMS błędu wyniósł 0,52824.
Sprawdzono publiczne API, wybór dodatkowego wpisu mapy w adapterze,
przewijanie do jednej trzeciej i ostatniej ramki oraz reset.

Test zakresów z ASan, UBSan i kontrolą wycieków objął syntetyczne moduły
v0 i v1 z nazwami, w tym uszkodzone metadane. Test okna X11 sprawdził
przeciąganie mapy, zmianę wpisu i profilu, błędną mapę i ponowne otwarcie
dla v1 mono i v0 stereo z nazwami. [Przykłady map](rmt-maps/README.md)
pozwalają wybierać wzorce Delta i First. Pomiar nie rozstrzyga, które
linie autor przewidział jako samodzielne podutwory.
