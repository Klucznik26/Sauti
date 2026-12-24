# POKEY — rozłączenie pary, szybki zegar i filtry

## Nowa otwarta granica: połączenie razem ze zwolnieniem zegara

2026-12-22, baza `6511e0e4`. Deterministyczna próba kolejnych zapisów
wykryła inną operację niż odebrane poniżej rozłączenie: niezależny szybki
niski licznik staje się częścią wolnej pary w jednym zapisie AUDCTL.
Minimalna reprodukcja używa wyłącznie rejestrów i zegarów:
SKCTL=0 przez 64 zegary, AUDCTL=0, cztery AUDF=7/AUDC=`$AF`, SKCTL=3,
STIMER i IRQEN=7. Następnie, licząc od końca prefiksu przed pierwszym
zegarem po STIMER: w 3436 AUDCTL=`$A4`, w 3685 AUDCTL=`$8C`.
Pierwsza różnica jest w 3688: surowe wyjście kanału 3 i cyfrowy poziom.
Impuls rozpoczęty na szybkim zegarze nie przeżywa natywnego restartu
przy jednoczesnej zmianie połączenia i zegara. Preambuła obu modeli jest
zgodna; to nie porównanie różnych zimnych resetów.

Minimalizacja usuwa zapisy, zachowując ich oryginalne czasy. Dwa zapisy
odtwarzają błąd bez pierwotnych 74 innych zmian. CPU, tracker i mikser
PCM nie uczestniczą w tym porównaniu. Wzorzec to przypięty C012294.

Izolowany prototyp najpierw koduje połączenie, potem zmianę zegara,
bez zegara pomiędzy nimi. Minimalny przypadek przechodzi 200000 zegarów
z ASan/UBSan, ale to **nie jest jeszcze zaakceptowana implementacja**
atomowego zapisu. Szeroka macierz PAL obejmuje obie pary, dwa dzielniki,
osiem trybów waveform, AUDF niskie 0/1/7/255 i wysokie 0/7, cztery
kombinacje filtrów, 114 chwil drugiego zapisu i 2048 zegarów ogona:

| Wariant | Konfiguracje | Niezgodne preambuły | Niezgodne ogony |
| --- | ---: | ---: | ---: |
| Aktualna biblioteka | 116736 | 0 | 64704 |
| Prototyp | 116736 | 0 | 12936 |

Każda ścieżka porównuje 239075328 zegarów ogonów: raw4, oba filtry,
poziom cyfrowy i trzy bity timerów IRQST. Prototyp naprawia 51768
konfiguracji, bez nowej niezgodnej konfiguracji w tej macierzy. To nie
dowodzi braku nowych różnic wewnątrz już błędnych ogonów. Macierz jest
O2 bez sanitizerów; osobny długi minimalny przypadek ma ASan/UBSan.

W 100 deterministycznych historiach po 128 zapisów liczba niezgodnych
historii spada z 82 do 74. Żadna wcześniejsza zgodna historia nie przestaje
przechodzić, lecz historia 10 ujawnia dodatkową różnicę poziomu w już
błędnym przebiegu. Zachowano wszystkie obserwacje, również ten przypadek.
Nie zaliczono ogólnej regresji, naturalnego PCM, NTSC ani pełnego modelu.
Nie włączono prototypu do biblioteki i nie zmieniono NASM, ABI lub resetu.

Dowody lokalne: `build/pokey-register-sequence-audit/`, w szczególności
`minimal.txt`, `minimize-history.json`, `long-link-first.*`,
`matrix-all-{baseline,link-first}.stdout`, `matrix-comparison.json`,
`random-comparison.json` i `accepted-discovery.json`. Kod prototypu jest
osobną kopią źródła, nie wersją produkcyjną. Kolejny krok to zachowanie
fizycznego borrow i jego reload przy tym złożonym zapisie, z osobną
kontrolą ostatnich zegarów impulsu oraz zapisów bez upływu zegara.

**Czy to występuje w muzyce (2026-12-24).** Policzono zapisy AUDCTL
w pierwszych 30 sekundach co dziesiątego pliku ASMA i co piątego modułu
RMT: 941 utworów, 7,5 godziny, 30874 zmiany AUDCTL. Pary liczników łączy
223 utwory, ale żaden nie zwalnia przy tym zegara niskiego kanału w tym samym
zapisie. Luka pozostaje otwarta, lecz ma niski priorytet: prototyp nie jest
pełny, a zmiana wspólnego POKEY mogłaby zepsuć przypadki, które występują.
To próbka, nie dowód dla wszystkich utworów.

2026-12-22. Zakończono odbiór i włączono wspólny etap: odbiornik
idle-high, przełączanie liczników/filtrów oraz deterministyczny reset
`Atari8Core`. Pełna bramka pięciu rodzin i świeże 1840 prób SDK przeszły.
Nie dodano formatu ani publicznego ABI. Niezależne analogowe PCM i pełne
ukończenie pięciu rodzin pozostają otwarte.

Dalsze sekcje zachowują chronologię prototypów, błędów i przerwanych prób.
Ich określenia „kandydat” oraz „w toku” opisują stan danego pomiaru;
końcowy odbiór v3 podano poniżej.

## Błędy i mechanizm poprawki

Zapis AUDCTL może jednocześnie rozłączyć wolną parę liczników, wybrać
szybki zegar i zmienić dzielnik. Impuls rozpoczęty przed połączeniem
zachowuje własne końcowe cykle. Jeśli niski licznik zdążył przekazać carry,
jego stan jest zawiniętym bajtem, a nie świeżym przeładowaniem AUDF.
Przeładowanie wysokiego licznika w toku nie może później przywrócić
niezależnemu niskiemu licznikowi wartości dawnej połączonej pary.

Kandydat zachowuje rozpoczęty niski borrow, fizyczny niezależny wysoki
licznik, carry i jego zakończenie. Dla ustalonych liczników przejście na
szybki zegar dodaje cztery cykle propagacji. Osobno zachowuje zdarzenie
wysokiego licznika mające jeden cykl do końca, którego pobranie AUDF
już nastąpiło. Zmiana przyszłego okresu nie usuwa tego zdarzenia.

Drugi błąd dotyczy zmiany zegara razem z bitami włączenia filtrów. Bity
filtrów nie zmieniają tożsamości routingu liczników. Dotychczasowy warunek
porównywał całą różnicę AUDCTL, odrzucając właściwą konwersję m.in. dla
rzeczywistego `$B2 → $F0`. Kandydat porównuje bity routingu oddzielnie;
filtry nadal zachowują własne reguły włączania, anulowania i próbkowania.

To rzadkie operacje sterowania, napisane w C. Nowe odpowiednie jądra
kroków zegara i odbiornika pozostają w NASM z przenośnym odpowiednikiem;
nie przepisano mechanicznie istniejącego kodu.

## Wykorzystanie ASAP

Ponownie sprawdzono przypięte lokalne źródła ASAP: `PokeyChannel_DoTick`,
`PokeyChannel_DoStimer`, obsługę AUDCTL/SKCTL oraz rozdzielenie
`periodCycles`, `tickCycle` i `timerCycle`. Własna kontrola **24 sekwencji
zapisów** potwierdza w ASAP zachowanie zaplanowanych tick/IRQ przy zmianie
przyszłych okresów przez AUDCTL. Kod źródłowy ASAP nie został zmieniony.

To wskazówka dotycząca modelowania zdarzeń, nie wzorzec dokładnych
wewnętrznych opóźnień. ASAP ma inny model STIMER i blokady SKCTL;
wyników nie przeniesiono jako faz do Sauti. Odbiór dokładnego czasu
pozostaje porównaniem z osobnym przypiętym C012294.

ASAP C SHA-256:
`08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72`.
C012294: `be236d421a45cc205fc1c3786fe1cb7387c7c901`, piny C/H w
`tests/atari8_pokey_reference_sources.json`. Żaden stan referencji nie
steruje kodem natywnym. Referencje nie są dołączane do biblioteki.

## Zakończone pomiary prototypów

- **2048 konfiguracji PAL/NTSC**, **24578048 cykli**: stare 2048 różnic
  zmniejszano w kolejnych kopiach do 1648, 1344, 304, 176, 48 i zera.
  Każdy ostatecznie zgodny przebieg obejmuje pełny prefiks 12001 cykli;
  wcześniejsze niezgodne pomiary kończyły przypadek przy pierwszej różnicy.
  Nie zaliczono im całych ogonów. W kolejnych porównanych kopiach żaden
  wcześniej zgodny przypadek tej macierzy nie przestał przechodzić.
- Rozszerzenie: **16384 konfiguracje PAL/NTSC**, **196624384 cykle**,
  osiem faz, osiem opóźnień i AUDF wysokiego licznika 0/1/2/3/7/127/254/255.
  Wszystkie prefiksy 12001 cykli są zgodne. To nie jest pełny maksymalny
  okres dla każdej dużej wartości licznika.
- **4096 publicznych sekwencji zegara i filtrów**, **45119488 cykli**:
  dwa kierunki, obie pary i dzielniki, zmiany filtrów, 32 fazy, częstotliwości
  0/127 oraz 10000 cykli po przełączeniu. Poprzedni prototyp ma 3072
  rozbieżne przebiegi; po rozdzieleniu bitów filtrów od routingu wszystkie
  są zgodne. Ten pomiar obejmuje PAL.
- **59 rzeczywistych śladów oryginalnego playera ASAP**, przygotowanie
  Init64/STIMER4, oba POKEY: 54415228 cykli, **88540032 obserwacje chipów**.
  Wszystkie cztery wyjścia, oba filtry i poziom są zgodne w każdym cyklu.
  Wynik poprawiono z 58/59 do 59/59 bez regresji. Przyczyną przypadku 525
  był `$B2 → $F0`; wcześniej pierwszy niski błąd występował w 711670,
  wysoki/poziom w 719240. Przebiegi porównano bez wyrównywania faz.

Pomiary nie są niezależnym odbiorem analogowego PCM, całego CPU, czasu
oryginalnego INIT, naturalnych końców lub wszystkich możliwych zapisów.
Znane różnice zimnego startu oraz 81 wcześniejszych różnic obecności
sygnału z ASAP pozostają odrębnymi ograniczeniami. Kandydat odbiornika
ma własny, niezależny etap odbioru.

## Trwałe testy i dalszy odbiór

W nowej kopii integracyjnej przygotowano test pełnych 16384 konfiguracji
compound oraz osobny test zmian zegara/filtrów rozszerzony do PAL/NTSC
(8192 próby). Ich oczekiwane dane są generowane dopiero po porównaniu
każdego cyklu z C012294. Następnie wymagane są kontrole starego kodu,
regresja wcześniejszych przebiegów, PCM i SDK wszystkich pięciu rodzin.
Tego odbioru nie zaliczono na podstawie samych powyższych pomiarów.

Dowody lokalne: `build/sap-short-init-clock-audit/compound-retain-v1/`–`v6/`,
`compound-extended-v6b/verified.json`, `clock-filter-matrix-v7/verified.json`,
`compound-real59-v7/verified.json`, `compound-clock-v6/`, `compound-clock-v7/`,
`build/asap-pokey-revisit-20261222/verified.json` i
`build/pokey-compound-integration-audit/candidate-v1/`.
Nieudany pierwszy build rozszerzonego generatora zachowano osobno
(`compound-extended-v6/failed-build-receipt.json`); nie uruchomił testów.


Trwałe testy nowej kopii zostały już odebrane w obu rzeczywistych
backendach: po **24576 przypadków i 286863360 cykli** w NASM oraz C.
Oczekiwane fingerprinty zgadzają się z osobnym porównaniem każdego cyklu
z C012294. Oba testy odrzucają poprzedni rdzeń odbiornika; osobne mutacje
propagacji 4→3 i pominięcia maski bitów filtra też są odrzucane, bez błędu
sanitizera. Wcześniejsze testy DAC, zegara, Init i odbiornika również
przeszły w tej bramce. Pełny odbiór pięciu rodzin i SDK nadal trwa.

Dodatkowe cztery wywołania publicznego SDK dla przypadku 525
(odbiornik/compound × NASM/C, 500 ms) przechodzą wszystkie trzy natywne
ścieżki wyboru, PCM/chunks, seek/reset, rollback i jawny EOF. Backendy
dają identyczne PCM, ale kandydat zmienia **873 z 16000 bajtów** starego
baseline. Ani stary, ani nowy wynik nie jest identyczny z zachowanym
PCM ASAP. Zgodności analogowej nie zaliczono; nie wolno utożsamiać
naprawionego cyfrowego śladu rejestrów z całym odbiorem brzmienia.
Dowody: `candidate-v1/backend-verified.json`, `negative-v1/verified.json`
i `public525-v1/verified.json` pod `build/pokey-compound-integration-audit/`.


## Reset wspólnego stanu i regresja MPT — 2026-12-22

Pierwsza pełna bramka odbiornika zakończyła się błędem MPT, mimo
identycznego PCM przy porcjach 1 i 257. Diagnostyka wykazała wyłącznie
trzy różne bajty paddingu na końcu `Atari8Core`; oba stany POKEY były
identyczne. Reset zerował układy i ustawiał `stereo`, lecz pozostawiał
bajty pomiędzy końcem ostatniego pola a końcem struktury. Zmiana rozmiaru
prywatnego POKEY ujawniła istniejącą niedeterministyczność.

Kandydat v3 zeruje najpierw całą strukturę, potem inicjalizuje układy.
Nowy trwały test 24 konfiguracji PAL/NTSC i mono/stereo rozpoczyna od
różnych wzorców pamięci i wymaga identycznego pełnego snapshotu, również
po resecie działającego układu. Stary reset jest przez ten test odrzucany.
Nie usunięto ani nie osłabiono kontroli byte-exact w testach MPT.

Oryginalny test MPT/MPD/MD1/MD2 przechodzi po poprawce: **96 konfiguracji,
955512 ramek PCM i 1920 scalar-checked odczytów RANDOM**. Pełny odbiór
pięciu rodzin i świeże SDK muszą jednak zostać powtórzone na końcowych
źródłach v3. Starsze wyniki nie są przypisywane nowemu kodowi. Z tego
powodu odbiornik, poprawki przełączania i deterministyczny reset stanowią
wspólny kandydat do publikacji, wymagający pełnego odbioru.

Dowody: `build/sap-receiver-integration-audit/candidate-v1/terminal.json`
(zachowany kod make 2), `mpt-state-diagnostic-v1/` oraz
`build/pokey-compound-integration-audit/candidate-v3/targeted-verified.json`.


## Przerwana bramka końcowa — 2026-12-22

Pierwszy proces pełnej regresji v3 zakończył się sygnałem przerwania
(status narzędzia 143), zanim sterownik zapisał wynik końcowy. Zachowany
log zawiera poprawne wyniki nowych testów compound i filtrów oraz części
MPT, ale nie jest dowodem przejścia całej bramki. Wszystkie 2098 przypiętych
wejść funkcjonalnych pozostały identyczne. Ponowienie używa tych samych
źródeł i osobnego logu; nie nadpisuje przerwanego pomiaru. SDK v3 działa
osobno i nie został z tego powodu ponownie uruchomiony.

Dowody: `candidate-v3/interrupted-attempt-1.json`, `gate.log`,
`gate-retry-1.log` i po zakończeniu `terminal-retry-1.json` pod
`build/pokey-compound-integration-audit/`. Sam prefiks SDK nie stanowi
odbioru wszystkich 1840 prób.


## Ponowienie diagnostyki startu RMT na v3

Świeży renderer v3 powtórzył **59 wcześniejszych rozbieżnych modułów
single**, każdy przez sekundę przy 48 kHz (**2832000 ramek**). Odtwarza
rzeczywiste zapisy INIT i używa eksperymentalnego czasowania zapisów PLAY;
nie zmienia to domyślnego publicznego SDK. Wejścia, ślady, binarium,
źródła i pełne PCM zostały przypięte, a niezmienione PCM ASAP z wersją
obserwowaną i bez obserwatora pozostają niezależnymi danymi.

W pierwszych 500 ms liczba rozbieżności obecności sygnału wynosi teraz
**33 zamiast 34**. Przypadek **525** ma prawidłowo cichy lewy kanał
(`false/true`, jak ASAP), zamiast poprzedniego `true/true`; brak regresji
obecności sygnału w tej macierzy. Zmieniło się **30626 ze 192000 bajtów**
jego pełnego sekundowego PCM. Pozostałe 58 wyników jest bajtowo identyczne
z wcześniejszą diagnostyką. To inne okno i profil niż 500 ms/8 kHz
publicznego SDK; nie należy przenosić tej liczby na jego 81 różnic.

Pięć wyników jest identycznych z ASAP wyłącznie dlatego, że oba PCM są
całkowicie ciche. Żadnemu aktywnemu wynikowi nie przypisano dokładnej
zgodności niezależnego PCM. Jedyny nadal brakujący sygnał tej macierzy,
przypadek 518, pozostaje otwarty. Wynik poprawia diagnozę, ale nie jest
odbiorem analogowym, naturalnych końców ani całej rodziny RMT.

Dowody: `build/pokey-compound-integration-audit/startup-v3/report.json`
i `verified.json`; zachowane pełne dane wszystkich 59 prób.


Osobna kontrola przypadku **518** odtwarza wszystkie 236 rzeczywistych
zapisów do cyklu 922292, z fizycznym kontraktem STIMER w obu profilach.
Przy deterministycznym zimnym starcie zarówno Sauti, jak i C012294 mają
zerowy poziom przez całe okno po INIT: sama cisza nie jest sprzeczna
z drugim niezależnym modelem. Surowe wyjścia i filtr nadal różnią się
od cyklu 27; zachowano **972193 różniące się obserwacje składowych**
(wiele na jeden cykl), więc nie zaliczono całego zimnego przebiegu.
Po osobno zadeklarowanym Init64/STIMER4 oba modele są zgodne we
wszystkich obserwacjach cyfrowych i mają po 1266 niezerowych cykli.
To dowód zależności od historii inicjalizacji, nie zgoda na dodanie do
produkcji sztucznego prerollu lub dobranie fazy w celu uzyskania dźwięku.
Pozostaje ustalenie i niezależny odbiór właściwego kontraktu startu.
Dowody: `build/pokey-compound-integration-audit/startup-518-v3/verified.json`
i pełne stdout/stderr obu profili; zimny proces diagnostyczny ma kod 1,
przygotowany kod 0, bez błędów sanitizera.


## Końcowy odbiór wspólnego etapu v3 — 2026-12-22

Ponowiona pełna bramka `make -j5 test-atari8-pokey-formats` zakończyła
się kodem 0 po 1942 s. RMT, SAP, LZSS POKEY, VGM POKEY i MPT/MPD/MD1/MD2
przeszły razem z testami zegarów oraz rzeczywistymi obiektami NASM/C.
Wszystkie **2098 wejść funkcjonalnych** były niezmienione przez cały
pomiar. Przerwanego wcześniejszego przebiegu nie zaliczono; log i status
143 zachowano osobno. Starsza kopia v2 zakończyła się błędem MPT paddingu
(kod make 2); końcowy v3 zawiera opisany wyżej reset całego obiektu.

Świeże SDK v3 przeszło **1792 moduły przez 500 ms oraz 48 prób po 11 s**,
łącznie **1840 prób, 11392000 ramek na ścieżkę backendu/wyboru wejścia**
i **34000000 wyeksportowanych bajtów PCM na backend**. Trzy natywne
wybory wejścia, porcjowanie, reset, seek, rollback i jawny EOF przeszły.
Wszystkie bajty NASM i C są identyczne. Build, źródła, moduły, binaria,
stdout/stderr i pełne pliki PCM sprawdzono oddzielnie od statusu procesu.

Względem baseline `5088b5af` zmieniło się osiem wyników:

| Okno | Macierz / indeks | Różniące się bajty |
| --- | --- | ---: |
| 500 ms | single / 143 | 5812 |
| 500 ms | single / 525 | 873 |
| 500 ms | multi / 191 | 7572 |
| 500 ms | multi / 200 | 1582 |
| 500 ms | multi / 275 | 6264 |
| 500 ms | multi / 300 | 7149 |
| 500 ms | multi / 416 | 3079 |
| 11 s | wrap / 5 | 27289 |

Pozostałe 1832 wyniki są bajtowo identyczne. Tych ośmiu zmian nie uznano
za niezależny dowód poprawnego brzmienia: cyfrowe poprawki mają osobne
kontrole C012294, a pełna niezależna kwalifikacja PCM pozostaje otwarta.
Macierz SDK nadal ma **81 różnic obecności sygnału względem ASAP**;
pomiar 59 modułów z obserwowanym INIT opisuje odmienny profil diagnostyczny.
Nie zaliczono naturalnych końców na podstawie jawnego czasu SDK.

Nowy odbiornik jest we wspólnym rdzeniu pięciu rodzin, sterowany własnym
Timer4. Jądro krokowe ma NASM i C; nie ma zewnętrznego źródła bajtów SIO
ani serial IRQ. Prywatne snapshoty zachowują cały nowy stan, a reset
zeruje również padding. Publiczne ABI nie zmienia się. Pozostają zimna
faza sprzętu, szersze kombinacje zapisów, niezależne analogowe PCM oraz
pozostałe ograniczenia poszczególnych rodzin.

Dowody końcowe: `build/pokey-compound-integration-audit/candidate-v3/`
(`gate-verified.json`, `terminal-retry-1.json`, `actual-tool-terminal-retry-1.json`,
`gate-retry-1.log`, `sources.json`) oraz `sdk-v3-verified.json`,
`sdk-v3/actual-tool-terminal.json`, `sdk-v3/terminals.json` i pełne wyniki
`sdk-v3/results/`. Oryginalny AcidSAP i negatywną kontrolę odbiornika
opisuje [raport SAP](ATARI8_SAP_RECEIVE_HOLD.md#oryginalny-acidsap--2026-12-22-kandydat-v3).

## Niezależny odbiór ośmiu zmienionych profili PCM

2026-12-22, po publikacji rdzenia `dbf229f4` i testów `4c93e781`.
Ponownie przechwycono rzeczywiste zapisy oryginalnego CPU/playera ASAP
dla dokładnie ośmiu wyników zmienionych w końcowym SDK. Siedem ma okno
500 ms, `wrap/5` pełne 11 s. Nie zastąpiono długiego okna krótkim prefiksem.
Obserwowany i nieobserwowany ASAP wygenerowały identyczne pełne PCM
48 kHz: łącznie po **696000 ramek** na wariant. Przypięte źródło ASAP jest
niezmienione; własny bridge ma wyłącznie zwiększony limit 2→11 s.

Te same zapisy odtworzono w bieżącym Sauti i niezależnym C012294.
Każdy cykl obejmuje cztery surowe wyjścia, dwa zatrzaski filtrów i poziom
cyfrowy. Nie ma podawania stanów referencji do Sauti, przesuwania faz,
skalowania wyników ani odrzucania niezgodnego prefiksu. Okno zaczyna się
przed rzeczywistym INIT, kończy po pełnym czasie od granicy PLAY;
zachowano również cały ślad, w tym nadmiar ostatniej klatki ASAP poza oknem.

Każdy przypadek wykonano osobno na dwóch początkach:

- **Zimny kontrakt**: deterministyczny reset Sauti i reset modelu C012294,
  bez dodatkowego Init/STIMER. Oba używają fizycznego kontraktu STIMER
  dla ewentualnych zapisów gościa. Nie twierdzimy, że ich reset oznacza
  tę samą fazę fizycznego włączenia sprzętu.
- **Jawny prefiks**: dodatkowe Init przez 64 cykle, zwolnienie, STIMER
  i cztery cykle w obu modelach przed identycznym śladem. Nie jest to
  zmiana domyślnego startu publicznego RMT ani faza dobrana do utworu.

| Macierz / indeks | Okno | Różne obserwacje składowych, zimny start | Po jawnym prefiksie |
| --- | ---: | ---: | ---: |
| single / 143 | 500 ms | 5052011 | 0 |
| single / 525 | 500 ms | 2665963 | 0 |
| multi / 191 | 500 ms | 1761201 | 0 |
| multi / 200 | 500 ms | 1624063 | 0 |
| multi / 275 | 500 ms | 3489302 | 0 |
| multi / 300 | 500 ms | 1917829 | 0 |
| multi / 416 | 500 ms | 809879 | 0 |
| wrap / 5 | 11 s | 86648035 | 0 |

Licznik różnic sumuje składowe obu chipów, więc może przekraczać liczbę
cykli. Łącznie na backend i profil początkowy: **25999529 cykli głównych,
49232182 obserwacje chipów i 12500 zużytych zapisów**. NASM i C są zgodne
we wszystkich wynikach, także niezgodnych zimnych. Po jawnym prefiksie
każdy cykl wszystkich ośmiu przebiegów przechodzi; zimne procesy mają
kod 1, przygotowane kod 0. Nie zaliczono zimnych przebiegów na podstawie
tego, że wykonały się do końca.

To wzmacnia cyfrowy odbiór profili, których PCM zmienił się po poprawce.
Nie porównuje jednak domyślnego czasowania zapisów RMT z rzeczywistymi
czasami CPU ASAP i nie jest niezależnym odbiorem analogowego PCM.
Oryginalny CPU dostarcza tu ślad, a nie potwierdzenie fizycznych chwil
magistrali. IRQST/pin, naturalne końce i podutwory nie są przedmiotem
tego konkretnego porównania. Wszystkie 81 różnic obecności sygnału SDK,
właściwy kontrakt startu i pozostałe ograniczenia nadal są otwarte.

Sauti i C012294 kompilowano z ASan/UBSan, LSan wyłączony; NASM nie jest
instrumentowany. Obserwowany/plain ASAP to osobne buildy O2 bez
sanitizerów. Zweryfikowano 220 przypiętych źródeł/wejść, cztery binaria,
wszystkie 54 komendy, moduły, ślady, stdout/stderr i pełne PCM ASAP.
Pierwszy build narzędzia v1 nie wykonał pomiarów: brakowało deklaracji
POSIX dla `strdup`. Błąd i log zachowano, v2 dodaje wymagane
`-D_POSIX_C_SOURCE=200809L`, bez zmiany kodu ASAP.

Dowody lokalne: `build/pokey-changed-pcm-audit/v2/` (`report.json`,
`actual-tool-terminal.json`, `verified.json`, pełne dane ośmiu prób),
sterownik `run-v2.py`, weryfikator `verify-v2.py` oraz zachowane nieudane
`v1/`. Nie zmieniano kodu produkcyjnego ani oczekiwań wcześniejszych testów.
