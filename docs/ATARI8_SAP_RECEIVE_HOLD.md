# SAP/POKEY: wejście w blokadę timerów odbiornika

2026-12-22. Odbiornik idle-high został włączony po wspólnym odbiorze v3:
pełna regresja pięciu rodzin i świeże 1840 prób SDK zakończyły się kodem 0.
Nowe jądro NASM/C wykorzystuje własne impulsy Timer4 i osobne fazy żądania
oraz blokady. Nie dodano zewnętrznych danych szeregowych ani serial IRQ.

[Końcowy zakres i wyniki](ATARI8_POKEY_COMPOUND_JOIN.md#końcowy-odbiór-wspólnego-etapu-v3--2026-12-22)
obejmują również przełączanie liczników/filtrów i deterministyczny reset.
Niezależne analogowe PCM oraz fizyczny zimny start nadal są otwarte.
Poniższy zapis zachowuje historię diagnozy i niewdrożonych wówczas
prototypów; ich statusy nie zastępują końcowego odbioru v3.

## Co wykazano

Podczas kontroli [poprawki łączenia liczników](ATARI8_POKEY_SLOW_JOIN.md)
otrzymano różnicę kanału 4 i IRQST po zapisie SKCTL w trakcie impulsu.
Kontrola bez żadnego połączenia liczników daje tę samą pierwszą różnicę
w rdzeniu z `5088b5af` i w końcowym kandydacie poprawki: zapis w cyklu 551,
różnica w 552. To istniejące ograniczenie wejścia w receive hold.

Sauti obecnie resetuje i zatrzymuje liczniki 3/4 bezpośrednio przy ustawieniu
bitu 4 SKCTL. W niezależnym C012294 ten bit zezwala na zatrzaśnięcie blokady;
wejście zależy również od próbkowania odbiornika i przejścia przez jego
stopnie. Sam zapis rejestru nie oznacza natychmiastowej blokady timerów.

Dalsze **144 własne próby** obejmują AUDCTL `$06/$07/$26/$2E`, AUDF3
0/7, AUDF4 0/1/7, zapis SKCTL w 548/551/553 oraz powrót do `$03` po
8 lub 2000 cyklach. Przed zapisem SKCTL wszystkie obserwacje Sauti i C012
są zgodne we wszystkich 144 próbach. Cały pomiar obejmuje po
`enter + hold_length + 1200` cykli od wspólnego przygotowania, łącznie
396672 cykle na model.

| Obserwacja wewnętrznej blokady modelu referencyjnego | Przypadki |
| --- | ---: |
| Pierwsze ustawienie 6 cykli po zapisie | 140 |
| Pierwsze ustawienie 13 cykli po zapisie | 1 |
| Pierwsze ustawienie 20 cykli po zapisie | 1 |
| Brak ustawienia podczas badanego przebiegu | 2 |

Dwa dłuższe opóźnienia występują przy AUDCTL `$2E`, AUDF4=0 i zapisie
w 553: dla AUDF3=0 ustawienie następuje w 566, a dla AUDF3=7 w 573.
Przy tych samych parametrach i krótkim oknie 8 cykli referencja nie zdąża
wejść w blokadę. Zastąpienie natychmiastowego resetu stałą zwłoką nie
odwzorowałoby tych wyników.

W **88 ze 144 przypadków** występuje co najmniej jedna różnica
obserwowalna: czterech wyjść, obu filtrów, poziomu cyfrowego, trzech bitów
timerów IRQST lub pinu IRQ. Pozostałe 56 nie dowodzi jednakowej chwili
wejścia w blokadę: brak impulsu w tym oknie może ukrywać różnicę sterowania.
Nie należy utożsamiać samej rozbieżności wewnętrznej blokady z błędem PCM.

## Sposób pomiaru i dalsza praca

Oba modele dostają te same publiczne zapisy i zegary. Wspólne przygotowanie
to zapis Init, 64 cykle, zwolnienie Init, STIMER i cztery cykle. Nie ma
przesuwania faz, zasilania Sauti prywatnym stanem C012 ani pomijania
niezgodnego prefiksu. Wewnętrzny stan blokady C012 jest odczytywany
wyłącznie do raportu diagnostycznego i nie steruje modelem Sauti.

Referencja C012294 jest przypięta do
`be236d421a45cc205fc1c3786fe1cb7387c7c901`; piny C/H zawiera
`tests/atari8_pokey_reference_sources.json`. C jest zbudowane z ASan/UBSan,
LSan wyłączono. Kod referencji nie jest dołączany do biblioteki.

Następny krok wymaga odwzorowania przejścia próbkowania przy stale wysokiej
linii, zachowania rozpoczętych impulsów, bramek IRQ i zwolnienia blokady.
Trzeba następnie sprawdzić pełne programy SAP, ponowione zapisy SKCTL,
Init/STIMER i zmiany AUDCTL podczas przejścia. Te pomiary nie zamykają
tego zakresu i nie uzasadniają jeszcze zmiany zachowania rdzenia.

Dowody lokalne: `build/sap-receive-hold-audit/trace-v2.c`,
`build-v2.json`, `report-v2.json`, `verified-v2.json` oraz stdout/stderr
wszystkich 144 prób.
Wcześniejsza kontrola starego/nowego rdzenia bez połączenia liczników:
`build/pokey-slow-join-audit/receive-hold-unjoined-control/`.

## Oddzielny prototyp przejścia — bez wdrożenia do rdzenia

Prototyp przedstawia przejście jako dzielnik zegara odbiornika, historię
zbocza i dwufazową zapadkę żądania/blokady. Nie dodaje stałego opóźnienia
do zapisu SKCTL. Wersja przenośna i nowe jądro NASM przechodzą po
**1296 prób i 3570048 obserwacji** wobec C012. Obejmują dziewięć wariantów:
przebieg podstawowy, powtórzenie SKCTL, krótkie wyłączenie/włączenie,
Init, przełączenie przy ostatnim stopniu historii, STIMER, zmianę dzielnika,
Init po zwolnieniu i przygotowanie zegara przez SKCTL `$20`.

To test samego bloku: jego wejściem jest obserwowany przez publiczny IRQST
impuls timera 4 referencji, z potwierdzaniem IRQ. Prywatna blokada modelu
jest wyłącznie wynikiem oczekiwanym. Tego odbioru nie przypisano całemu
natywnemu POKEY. Jądro NASM dodatkowo zgadza się z wersją przenośną dla
8192 kombinacji stanu/wejścia i miliona kolejnych kroków. Mutacja
rzeczywistego kodu, wystawiająca blokadę o jedną fazę za wcześnie, jest
odrzucana w 1066 z 1296 prób. Asembler nie jest instrumentowany sanitizerem.

W pierwszej osobnej kopii chipa (v1) podłączono następnie ten blok do **własnych impulsów
natywnego timera 4**, bez sterowania danymi referencji. Dla wcześniejszych
144 prób chwila blokady jest zgodna w każdym cyklu. Pełne obserwacje są
zgodne w 74 przypadkach zamiast wcześniejszych 56: usunięto 18 różnic,
bez nowych. Pozostaje **70 rozbieżnych przypadków** szybkiego zegara,
obejmujących końcówki impulsów i filtry. Wersje NASM i przenośna dają
identyczne pliki wyników diagnostycznych; nie zaliczono całego PCM.

Przykład pozostałej różnicy: AUDCTL `$26`, AUDF3/4=0, SKCTL w 548,
blokada w 554; pierwsza różnica filtra jest w 555, a wyjścia kanału 3 w 556.
Kolejna kopia (v3) zachowuje końcówki impulsów audio i filtrów oddzielnie
od maskowania IRQ oraz odtwarza zwolnienie blokady po bieżącym takcie
licznika. Wszystkie 144 podstawowe próby są w niej zgodne w każdym cyklu.

Szerszy test pełnego chipa obejmuje ponownie 1296 przypadków, tym razem
z własnym sprzężeniem timera 4. **1008 jest zgodnych**, a **288 nadal się
różni**: wszystkie warianty z dwoma lub trzema cyklami Init. Wersje NASM
i przenośna mają identyczne wyniki, także w niezgodnych przypadkach.
Kontrola bez włączania odbiornika odtwarza 288 różnic zarówno w obecnym
rdzeniu produkcyjnym, jak i w prototypie, z identycznym wynikiem obu
programów. Potwierdza istniejący problem krótkiego Init; nie rozstrzyga
jeszcze całej jego interakcji z odbiornikiem. Niezgodnych prób nie usunięto.

Przed wdrożeniem pozostają krótkie Init, późny STIMER, zmiany połączeń
liczników podczas wejścia/wyjścia z blokady oraz pełne programy SAP
i PCM. Prototyp oraz nowe jądro NASM pozostają poza źródłami produkcyjnymi.

Dowody: `idle-block-v1/`, `idle-block-nasm-v1/`,
`idle-block-short-pipeline/`, `integrated-v1/`, `integrated-v2/`,
`integrated-v3/`, `short-init-control/` i `idle-prototype-verified.json` pod `build/sap-receive-hold-audit/`.

## Połączenie z fizycznym zegarem Init — 2026-12-21

[Nowy model źródłowych zegarów](ATARI8_POKEY_SHORT_INIT.md) usuwa w osobnej
kopii chipa wszystkie wcześniejsze 288 rozbieżnych prób: pełne **1296/1296**
przechodzi, z własnym sprzężeniem timera 4, bez wejścia z referencji.
Rozszerzenie dwóch wariantów Init do długości 1–10 daje **12960/12960**,
**35700480 cykli**. C i faktycznie podłączone dwa jądra NASM dają identyczne
wyniki. To test całego chipa, odmienny od wcześniejszego testu samego bloku
z referencyjnym impulsem wejściowym.

Dodatkowe **20736 prób PAL/NTSC**, **57120768 cykli**, obejmuje osiem
rodzajów AUDC z różnymi generatorami na kanałach. Wszystkie obserwacje
cyfrowe i oczekiwany stan blokady zgadzają się w każdym cyklu. To pomiar
wersji przenośnej połączonego prototypu v4, a nie niezależny odbiór PCM.

Osobna macierz ma **20 wariantów, 2880 prób i 7933440 cykli**. Dodaje
siedem chwil STIMER przed wejściem, podczas blokady i przy zwolnieniu,
a także zmiany parowania i szybkiego zegara przy tych przejściach.
Pierwsza połączona wersja miała **42 rozbieżne próby**. Kolejne poprawki
zmniejszyły tę liczbę do **11** w v4:

- stan licznika zmieniony przez STIMER nie udaje rozpoczętego impulsu;
- impuls audio zachowany przez STIMER nie steruje odbiornikiem, jeżeli
  osobny impuls Timer4 został anulowany;
- zmiana parowania podczas blokady nie tworzy próbki filtra z licznika
  utrzymywanego w resecie.

Kontrola bez odbiornika odtwarza **14** rozbieżnych prób dynamicznego
AUDCTL w obecnym rdzeniu oraz w pierwszym połączonym prototypie; ich
stdout jest identyczny. Obejmuje również konfiguracje pozostałych 11
błędów, lecz nie usprawiedliwia ich zaliczenia w wariancie z odbiornikiem:
blokada może przedłużyć skutek wcześniejszej różnicy.

Dalszy wariant v5, zachowujący próbkę niskiego filtra przy łączeniu,
usunął sześć różnic, ale wprowadził trzy późne po zwolnieniu. Zachowano
również te nieudane wyniki; v5 nie zastępuje v4 jako odebranego prototypu.
Nadal potrzebne są dalsze próby dynamiczne, pełne programy SAP i PCM.
Żadna z tych wersji odbiornika nie została wdrożona do biblioteki.

Dowody: `build/sap-short-init-clock-audit/combined-v1/`–`combined-v5/`,
`dynamic-no-rx-control/`, osobne pełne stdout/stderr, manifesty i kody
zakończenia. Próby źródeł zegara i samego odbiornika pozostają odrębnymi
kategoriami dowodu; nie zastępują się wzajemnie.

W v6 usunięto trzy regresje v5: stary znacznik próbki filtra nie może
blokować nowych próbek po zwolnieniu odbiornika. Pozostało pięć różnic
przełączania szybkiego zegara. W v7 zachowano rozpoczętą próbkę również
przy przejściu połączonej pary z szybkiego zegara na wolny, wraz z jej
znacznikiem do końca faktycznego impulsu. **Wszystkie 2880 prób dynamicznych
przechodzi**, podobnie jak 1296 podstawowych i 12960 z długościami Init.
To wynik wersji przenośnej, nie zatwierdzenie wdrożenia: szersza bramka
wcześniejszych przebiegów, ponowny NASM i szumy są sprawdzane osobno.

Ponowny odbiór v7 zakończył się zgodnie także dla rzeczywiście
podłączonych jąder NASM: podstawowe 1296, rozszerzone 12960 i dynamiczne
2880 przypadków mają identyczne stdout/stderr jak C i kod 0. Ponowne
20736 prób szumów PAL/NTSC w C również przeszło. Szeroka wcześniejsza
bramka zegarów nadal jest osobnym warunkiem, podobnie jak całe SAP i PCM.

## Programy wykonywane przez CPU SAP i PCM — 2026-12-21

Prototyp v7 przeszedł **1152 własne programy SAP-D**: PAL/NTSC,
mono, oba POKEY i wyłącznie drugi układ; cztery AUDCTL, dwie pary
częstotliwości, dwie chwile wejścia i 12 sekwencji SKCTL/STIMER/AUDCTL.
Programy rzeczywiście wykonuje natywny CPU, a niezależny C012 dostaje
ich zapisy i zegary wyłącznie jako obserwator. Po jawnym Init i STIMER
badanego układu zgadzają się wszystkie badane wyjścia, filtry, poziom,
IRQST, piny IRQ i oczekiwana blokada w **14110496 obserwacjach chipów**;
**10663608 granic instrukcji** potwierdza również wejście IRQ CPU.
Nie jest to drugi niezależny CPU ani porównanie każdego cyklu tej macierzy.

Dla **48 wybranych programów** obejmujących wszystkie cztery AUDCTL
oraz 12 sekwencji sprawdzono 100 ms natywnego PCM przy 8/44,1/48 kHz.
Oba jądra NASM były rzeczywiście podłączone. Całe **160160 ramek na
backend** jest identyczne bajtowo w NASM i C. Przeszły przejęcie wejścia,
brak wpływu obserwatora, porcje 37/257, seek/reset, odrzucony seek
z zachowaniem pozycji i jawny EOF z TIME. TIME dopisano tylko do nowych
kopii metadanych: wykonywane bajty programów są identyczne z wcześniej
sprawdzonymi programami IRQ. Nie zaliczono analogowego PCM ani naturalnych
końców utworów.

Zachowano również pierwszą, nieudaną macierz programów. W 384 próbach
samego drugiego układu generator błędnie włączał IRQ nieprzygotowanego
pierwszego POKEY; nie uznano odmów sondy za zgodność. W 88 innych próbach
filtr pamiętał stan poprzedzający kwalifikowane przygotowanie. Każda z tych
88 pierwszych różnic odtwarza się bez odbiornika w trzech rdzeniach:
`2fb933bf`, kandydacie samych zegarów oraz v7. Wszystkie występują do
16 cykli po pierwszym STIMER, przed sekwencją odbiornika danego układu.
Kontrola obejmuje **264 rzeczywiste uruchomienia**. To zachowany problem
kontraktu zimnego startu; nowa macierz jawnie przygotowuje układ przed
zmianą na szybki zegar, zamiast uznawać poprzednie przebiegi za zaliczone.

Pełna wcześniejsza bramka granic zegarów również przeszła w osobnej kopii
v7, z końcowym kodem 0. To nadal prototyp: źródła odbiornika nie są
wdrożone do produkcji, a końcowy odbiór pięciu rodzin jest osobnym etapem.

Dowody: `sap-guest-v1/`, `sap-guest-v2/verified.json`,
`sap-guest-cold-controls/report.json`, `sap-pcm-v1/verified.json`
i `receiver-candidate-v7-gate-verified.json` pod
`build/sap-short-init-clock-audit/`.


## Kandydat integracji — 2026-12-22

Kandydat jest badany w osobnej kopii źródeł; nie oznacza jeszcze zmiany
zachowania opublikowanej biblioteki. Nowa implementacja zastępuje
natychmiastowy reset przy zapisie SKCTL przejściem odbiornika ze stale
wysoką linią wejściową. Impulsy audio, próbkowanie filtrów oraz impuls
Timer4/IRQ mają oddzielne reguły zachowania i anulowania. Po wyjściu
z blokady liczniki są uzbrajane po bieżącym takcie.

Nowy skalarny kernel NASM `sauti_pokey_receive_idle_step` działa w istniejącym
obiekcie DAC obok jądra zegarów; wersja przenośna ma ten sam kontrakt.
Stan ma dziesięć bitów i nie zawiera offsetów struktury, wskaźników,
alokacji ani danych referencji. Bufor cofnięcia prywatnego stanu zwiększono
z 272 do 288 bajtów, z kompilacyjną kontrolą rozłączności kopii. Publiczny
ABI jest zachowany. To nie jest odbiornik bajtów, obsługa urządzenia SIO,
zewnętrznego zegara ani nowych źródeł przerwań szeregowych.

### Trwałe testy

`tests/test_atari8_pokey_receive.c` sprawdza **13952 konfiguracje PAL/NTSC**
i **36899840 cykli**: 5760 przebiegów odbiornika/Init/STIMER/AUDCTL oraz
8192 prób zachowania rozpoczętej próbki filtra przy parowaniu i rozdzielaniu
liczników. Każdy przebieg obejmuje cały prefiks, przejście i ogon, bez
przesuwania faz. Porównuje cztery wyjścia, oba filtry, poziom, trzy bity
IRQST oraz pin IRQ. Oczekiwane fingerprinty powstały z przypiętego C012294,
po zgodności każdego cyklu; prywatny stan referencji nie steruje natywnym
układem. Opcjonalny build może powtórzyć porównanie cykl po cyklu.

Nowy test obiektu NASM/C sprawdza wszystkie **8192 kombinacje stanu/wejścia**
i milion kroków historii. Rzeczywista mutacja NASM, myląca fazę blokady,
jest odrzucana zarówno przez test obiektu, jak i cały chip z trwałymi
fingerprintami. Opublikowany `1fa6c918` również nie przechodzi nowego
testu funkcjonalnego; nie jest to błąd sanitizera. C jest badane przez
ASan/UBSan, asembler nie jest instrumentowany, LSan wyłączono.

Dotychczasowy ręczny test filtra zmieniono w kopii kandydata: rozpoczęta
próbka jest już zatrzaśnięta przed późną zmianą wyjścia źródła; późniejszy
impuls waveform nie może planować drugiej próbki. Ręczne wstrzykiwanie
stanu tego testu nie stanowi wzorca. Niezależna macierz **4096 publicznych
sekwencji zapisów**, bez wstrzykiwania stanów, obejmuje **10516480 cykli**:
420 różnic opublikowanego rdzenia, zero w prototypie. Oryginalny nieudany
test i diagnostykę zachowano, zamiast uznawać stary pomiar za zaliczony.

Pełna bramka pięciu rodzin i świeża macierz SDK kandydata pozostają
w toku. Niezależne analogowe PCM, zimny start, jednoczesny split/fast/divider
oraz pełne ukończenie pięciu rodzin nadal nie są zaliczone.

Dowody: `build/sap-receiver-integration-audit/candidate-v1/`, `negative-v1/`,
`sap-v1/`, `pcm-v1/` i `sdk-v1/`. Wcześniejsza macierz filtrów jest pod
`build/sap-short-init-clock-audit/filter-public-v1/verified.json`.


## Oryginalny AcidSAP — 2026-12-22, kandydat v3

Oryginalny zewnętrzny program Avery'ego Lee `pokey_asyncrecv.sap`
przeszedł **228 początkowych faz PAL/NTSC** w obu faktycznych backendach.
W każdej próbie CPU wykonuje trzy oryginalne porównania wyniku `checkirq`
oraz cztery sprawdzenia czasu IRQ w sekwencji WSYNC: timer 4 działa,
blokuje się po włączeniu asynchronicznego odbiornika, odblokowuje po jego
wyłączeniu, a połączona para 3+4 pomija odpowiednie okresy. Łącznie na
backend: **1596 oryginalnych kontroli, 7516512 instrukcji CPU i 22804560
cykli**. Wyniki NASM i C są identyczne; C używa ASan/UBSan, LSan wyłączony.

Nie zmieniono bajtów gościa, jego porównań, skoków, pętli odpytywania
IRQST ani WSYNC. Start w `$200D` pomija wyłącznie inicjalizację ekranu
i środowiska OS, zgodnie z kontraktem wcześniejszych sond AcidSAP.
Sonda zatrzymuje się przed oryginalnym `_testPassed`; wejście do
`_testFailed` jest błędem. To odbiór sekcji pomiarowej na natywnym CPU,
nie uruchomienie całego środowiska graficznego lub publicznego adaptera.

Kontrola negatywna wyłącza rzeczywiste użycie blokady w osobnej kopii
rdzenia. Oryginalna druga asercja odrzuca tę kopię w PAL/faza 0:
`Timer #4 IRQ fired with async recv mode active`, A=1 przy oczekiwanym 0,
JSR do `_testFailed` w `$2070`. Kod procesu wynosi 1, bez błędu sanitizera.
Pozostałych faz mutanta nie zaliczono; zakończył się na pierwszym błędzie.

Zewnętrzny plik SAP SHA-256:
`f5ad272ce03218d60285758ce8cd6ee0d1be8456f086eb8a16621ab9ad0a265f`.
Przypięto również źródło `.s`, bibliotekę makr, listing i etykiety, sondę,
binaria oraz wszystkie 2098 wejść funkcjonalnych kandydata v3. Obcy kod
nie jest dołączony do biblioteki. Pomiary nie obejmują zewnętrznych bajtów
szeregowych, serial IRQ, niezależnego analogowego PCM ani pełnego celu.
Pełna bramka pięciu rodzin i osobny SDK v3 nadal wymagają zakończenia.

Dowody: `build/pokey-compound-integration-audit/acid-async-v3/report.json`,
`verified.json`, źródło własnej sondy oraz stdout/stderr wszystkich komend.

## Powtarzalny opcjonalny test AcidSAP

Własna sonda jest teraz w `tests/probe_atari8_pokey_receive_acid.c`.
Nie zawiera obcego kodu ani pliku muzycznego. Mając osobno uzyskany
oryginalny plik o SHA-256 podanym wyżej, z katalogu repozytorium:

```sh
ACIDSAP_ASYNC_RECEIVE_FILE=/path/to/pokey_asyncrecv.sap \
  sh tests/run_atari8_pokey_receive_acid.sh
```

To samo ustawienie włącza sondę w `make test-atari8-sap` i pełnej bramce
pięciu rodzin. Bez ustawienia zewnętrzny test jest pomijany. Bezpośrednie
wywołanie skryptu bez pliku jest błędem, a nie zaliczonym pomiarem.
Sonda sprawdza typ/adres INIT i charakterystyczne bajty oryginalnego
układu; nie jest ogólnym uruchamiaczem dowolnej wersji AcidSAP.

Skrypt kompiluje rzeczywisty obiekt C i na x86-64 również NASM.
`PORTABLE=1` wybiera wyłącznie C. Można wskazać `CC`, `NASM` i osobny
`ATARI8_RECEIVE_ACID_OUT`; domyślnie wyniki trafiają do
`build/pokey-receive-acid`. Nie dodano kodu produkcyjnego ani ABI.
Sam skrypt przeszedł świeży odbiór obu backendów: po 228 faz, 1596 kontroli,
7516512 instrukcji i 22804560 cykli. Zweryfikowano również odmowę przy
braku pliku oraz identyczność własnej sondy z wcześniej odebraną wersją
z wyjątkiem ścieżki nagłówka. Dowody: `acid-durable-v1/verified.json`
pod `build/pokey-compound-integration-audit/`. Nie ponawiano pełnej bramki
pięciu rodzin dla tej opcjonalnej gałęzi testowej; jej poprzedni odbiór
dotyczy produkcyjnego `dbf229f4`, a nową gałąź wykonano bezpośrednio.
