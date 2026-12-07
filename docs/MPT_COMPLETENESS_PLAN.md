# Music ProTracker w Sauti: warianty i pozostała praca

MPT jest piątą rodziną rozwijaną wspólnie z RMT, SAP, LZSS POKEY i VGM
POKEY. Na polecenie użytkownika nie dokładamy teraz kolejnych rodzin.
„MPT” oznacza tu Atari Music ProTracker, nie OpenMPT ani format MPTM.

Są już niezależny parser układu modułów i banków próbek (`atari8_mpt.h/.c`)
oraz warstwa sterowania muzyką (`atari8_mpt_sequence.h/.c`) dla profilu
oryginalnego MPT 2.4 komponent obwiedni z jądrem NASM (`atari8_mpt_envelope.h/.c`,
`sauti_mpt_envelope.asm`) i obliczanie rejestrów
instrumentów (`atari8_mpt_instrument.h/.c`). Połączony silnik MPT/MPD
(`atari8_mpt_engine.h/.c`) publikuje uporządkowane zapisy rejestrów;
modulację i działania częstotliwości wykonują jądra NASM x86-64.
**Nie ma jeszcze kompletnej syntezy MPT ani publicznego dekodera
MaktabaSauti dla tej rodziny.** Powodzenie parsera nie oznacza poprawności
efektów, instrumentów, sterowania utworem ani gotowego odtwarzania PCM.

## Zakres wariantów

| Wariant | Elementy zestawu | Warstwa danych i sterowania | Pozostała praca |
| --- | --- | --- | --- |
| MPT | `.mpt`, bez banku | Układ, sterowanie, obwiednie i wartości rejestrów; interwał 312 linii | Harmonogram zapisów, PCM i API |
| MPD / DoublePlay | `.mpd`, bez banku | Ten sam układ i warstwa sterowania, interwał 156 linii | Odtwarzanie i porównanie harmonogramu DoublePlay |
| MD1 + D15 | `.md1` + `.d15` | Sekwencer, instrumenty, próbki i własność kanału; uporządkowane zapisy | Harmonogram D15, PCM i adapter publiczny |
| MD1 + D8 | `.md1` + `.d8` | Sekwencer, instrumenty, próbki i własność kanału; uporządkowane zapisy | Harmonogram D8, PCM i walidacja nagrań |
| MD2 + D8 | `.md2` + `.d8` | Układ modułu, bank i kontrola zgodności pary | Dwa głosy próbek, harmonogram, miks i walidacja |
| D8 / D15 | Składniki powyższych zestawów | Do 16 obszarów; MD1 odczytuje półbajty i wystawia poziomy/zapisy DAC | Czasowanie i miks, głosy MD2; ewentualny samodzielny odsłuch |

MD2 + D15 jest odrzucane jako nieobsługiwana para. Bank dostarczony do
zwykłego MPT/MPD również jest odrzucany. MD1/MD2 bez banku daje osobny wynik
`NEEDS_SAMPLES`; brak sampli nie może przechodzić po cichu jako gotowy dźwięk.
Banki D8 i D15 mają wspólny układ binarny; wybór trybu musi pochodzić od
wywołującego. Częstotliwości historycznie opisane jako „8/15 kHz” nie są
tu używane jako gotowa deklaracja zegara ani częstotliwości wyjściowego PCM.

Warianty i zależności banków potwierdza
[dokumentacja ASAP](https://asap.sourceforge.net/formats.html). Dalsze
modyfikacje driverów i tablic strojenia należy zinwentaryzować osobno;
ta tabela nie deklaruje obsługi każdej historycznej zmiany playera.

## Warianty zapisu danych

Parser przyjmuje pojedynczy segment z sześciobajtowym nagłówkiem oraz
znacznikiem `FF FF` lub `00 00`. Bada granice tablic 32 instrumentów,
64 patternów, czterech ścieżek i obszarów danych. Obszar 256 bajtów od
offsetu pliku `0xC6` zawiera cztery tablice strojenia po 64 bajty, nie nazwy
instrumentów. Wcześniejsze pole `instrument_names` było błędnym opisem
tego obszaru i zostało zastąpione przez `frequency_tables`. Odczyt zachowuje
własne tablice modułu, bez podstawiania przybliżonego strojenia.
`atari8_mpt_frequency` wybiera bank 0..3 i maskuje wysokość do sześciu bitów,
zgodnie z funkcją `CZEST` oryginalnego playera. Wynik jest bajtem częstotliwości,
nie samodzielną syntezą instrumentu ani deklaracją częstotliwości w Hz.
Wskaźniki zerowe oznaczają brak obiektu. Współdzielone adresy są zachowane.
Widok obiektu kończy się przy następnym większym adresie z tablic lub na
końcu segmentu; nie jest to walidacja wewnętrznej struktury instrumentu
ani rzeczywista długość strumienia patternu. Pattern może współdzielić
końcówkę z innym patternem i czytać za jego wskaźnik wejściowy; sekwencer
ogranicza odczyt końcem obrazu modułu, nie kolejnym adresem w tablicy.
Wiersze patternu i tempo są zachowane jako surowe bajty, bez zgadywania
semantyki wartości szczególnych.

Obsługiwany jest też historyczny zapis z fizycznymi ścieżkami o jednakowej
długości pierwszej ścieżki, mimo krótszych długości wynikających z adresów.
Różnica długości musi dokładnie wyjaśniać nadmiar bajtów pliku. Parser
zachowuje oryginalny obraz i wystawia poprawnie przesunięte widoki danych;
nie przyjmuje dowolnych nadmiarowych bajtów jako naprawialnego pliku.
Układ zweryfikowano na lokalnym `lifetime.mpt` (6 dodatkowych bajtów), obok
zwykłego `Komar.mpt` i par `barymag.md1`/`.d15`, `spirit1.md2`/`.d8`.
Muzyka, banki i kod oryginalnego playera nie są dodane do repozytorium.

Źródła semantyki układu: lokalny ASAP `466f966`, funkcje odczytu MPT/banków
i oryginalny player
[`6502/mpt.asx`](https://github.com/pfusik/asap/blob/master/6502/mpt.asx).
Sauti nie kopiuje ani nie linkuje tego playera. Parser nie wykonuje 6502.

## Sterowanie muzyką

Dekodowanie poleceń wiersza i rozwiązywanie pozycji/skoków ścieżki wykonują
domyślnie jądra NASM x86-64 `sauti_mpt_pattern.asm` i `sauti_mpt_order.asm`.
C zarządza kolejnością kanałów, zegarem i polityką zakończenia. Wariant
PORTABLE używa odpowiedników w C.

Jeden krok sekwencera odpowiada wywołaniu playera. Wczytanie pozycji utworu
i odczyt wiersza są odrębnymi krokami. Ścieżki są ładowane od kanału 0 do 3,
wiersze rozpatrywane od kanału 3 do 0, więc ostatnia komenda tempa wygrywa.
Skok w późniejszym kanale może zmienić pozycję czytaną przez pozostałe kanały
bez ponownego ładowania wcześniejszych. `FE` w ścieżce zatrzymuje player;
`FF` skacze, a cel >=128 zatrzymuje. Skoki bez upływu czasu mają ochronę
przed nieskończonym cyklem. Inne numery patternów >=64 nie są wykonywane.

Patterny obsługują surowe nuty `00..3F`, wybór instrumentu `40..7F`
(młodsze pięć bitów), odstępy `80..BF`, tłumienie `C0..CF`, tempo `D0..DF`
i przerwanie patternu `E0..FD/FF`. `FE` oznacza brak nowej nuty, nie ciszę.
Wybranie instrumentu kasuje wcześniejsze tłumienie z tej samej grupy poleceń;
odstęp wierszy przechodzi między pozycjami utworu. Zachowane są działania
modulo 256 i testy znaku liczników, zamiast sprowadzania każdego bajtu tempa
do dodatniego odstępu matematycznego. Dotyczy to też wartości szczególnych
0/1 i przejścia przez 128. Kursor patternu jest ośmiobitowy.

Sam sekwencer nie wykonuje instrumentów, nie wyzwala sampli i nie zapisuje POKEY.
Zwraca zdarzenia i końcowy stan kanałów, nie uporządkowany log każdego
polecenia. Wymaga limitu wywołań; pojedynczy łańcuch patternu jest ograniczony
do 256 bajtów. Błąd pozostawia stan i wynik bez zmian. Udokumentowany stop
daje ostatnią ramkę, a następny krok EOF. Początek utworu jest ograniczony
do 0..127 zgodnie z ośmiobitowym indeksem par bajtów tego playera.

Logiczne długości ścieżek są oddzielone od fizycznego dopełnienia starego
zapisu. Przy historycznej naprawie brakujące bajty dłuższej ścieżki mają
wartość FF. Nie wykonujemy odczytów poza logiczną ścieżką do sąsiedniej
pamięci. Domyślna polityka `END_STRICT` zgłasza przekroczenie jako błąd.
Jawna polityka `END_TRACK0` kończy skończony utwór przed następnym wczytaniem
pozycji po sekwencyjnym przejściu ostatniego wpisu ścieżki 0. Zegar ostatniego
wiersza musi wcześniej odczekać do granicy ładowania. Nie jest wykonywane
dodatkowe wywołanie playera, kanały i liczniki zachowują ostatni poprawny stan;
zmieniają się tylko aktywność i powód zakończenia. EOF nie nadpisuje ramki
wyjściowej i ma pierwszeństwo przed limitem wywołań osiągniętym dokładnie
na końcu. Jawny stop ma odrębny powód i dotychczasową semantykę zerowania.

Politykę wybiera się w świeżym sekwencerze. Obejmuje do 128 pozycji, również
sekwencyjne zawinięcie indeksu bajtowego przy 128 wpisach. Skok poza dowolną
ścieżkę albo wcześniejszy koniec krótszego kanału pozostaje błędem; powrót
przez skok tworzy normalny przebieg pętli, ograniczany limitem wywołań.
Większe układy niż 128 pozycji nie obsługują tej polityki. `spirit1.md2`
kończy się w niej po 3456 zgodnych wywołaniach, zamiast próbować czytać
sąsiednią ścieżkę. Jest to **jawna reguła skończonego odtwarzania**, nie
twierdzenie, że kod oryginalnego playera wykonuje tam stop. Automatyczny
wybór długości, subsongi i ogólne wykrywanie pętli nadal wymagają pracy.

## Obwiednie instrumentów MPT 2.4

`atari8_mpt_envelope` wykonuje jeden krok kanału po wywołaniu sekwencera.
Odczytuje 16 par głośność/polecenie i później podtrzymuje ostatnią głośność
z opcjonalnym wygaszaniem. Zachowuje odejmowanie tłumienia modulo 256
i oryginalną regułę maskowania SPRVOL=0x10, bez zamiany na nasycone
odejmowanie samej czterobitowej głośności. Licznik wygaszania jest ładowany
z parametru instrumentu przy nucie i nie działa przed końcem 16 kroków;
okres zero wyłącza wygaszanie. Dekrementacja nie wychodzi poza dolny
półbajt głośności.

Nowa nuta restartuje obwiednię i parametry wygaszania. Zmiana instrumentu
bez nuty zachowuje kursor i wcześniej zapamiętany okres/licznik, ale czyta
kolejne bajty już z nowego instrumentu. Brak danych instrumentu daje
zerowy wkład głośności i AUDCTL bez resetowania starego kursora/liczników.
Jawny stop zeruje wyjście, głośność i parametry wygaszania; zachowanie
wewnętrznych bajtów zerowej strony odpowiada oryginalnemu INIT i nie jest
mylone z zerowym wkładem do wyjścia. Naturalny EOF nie wykonuje dodatkowego
kroku obwiedni.

Polecenia częstotliwości 1..7 są deskryptorami na poziomie samej obwiedni,
z parametrem wybranym z bajtów 0x28..0x2F. Wykonuje je opisany poniżej
komponent instrumentów. Dostęp jest ograniczony końcem obrazu modułu,
nie kolejnym wskaźnikiem instrumentu; nieużywane bajty parametrów nie są
wymagane. Błąd nie zmienia stanu ani ramki wyjściowej.

## Częstotliwość i wartości rejestrów MPT 2.4

`atari8_mpt_instrument` łączy cztery obwiednie i stany częstotliwości.
Każda ramka sekwencera, także ładowanie pozycji i oczekiwanie, daje jeden
krok. Zmiana instrumentu bez nuty zachowuje zapamiętany tryb, amplitudę,
opóźnienie i bank; nuta przeładowuje parametry. Działa osiem trybów
modulacji, czterokrokowa transpozycja, opóźnienie, siedem działań obwiedni,
sumowanie AUDCTL i wpływ filtrów kanałów 0/1 na częstotliwości 2/3.
Zachowano kolejność kanałów 3→0, arytmetykę bajtową i dodawanie z carry
w filtrze. Zwykła transpozycja wchodzi do CZEST za maskowaniem, więc ten
odczyt zachowuje surowy indeks ośmiobitowy; pozostałe ścieżki stosują
maskowanie zgodnie z oryginalnym kodem.

Akcja 7 wymaga jawnego bajtu RANDOM osobno dla każdego kanału i momentu
odczytu. Parowanie basu wymaga jawnych tablic niskiego/wysokiego bajtu
konkretnego drivera. Obsługiwany zakres indeksów deklaruje wywołujący:
oryginał używa surowego NUMDZW, również poza nominalnymi nutami. Brak lub
zbyt krótka tablica i brak potrzebnego RANDOM daje `UNSUPPORTED`, bez
zgadywania strojenia ani zmiany całego stanu/wyjścia. Tablice playera nie
są osadzone w kodzie produkcyjnym. Obrazy i tablice są pożyczone.

Wynik zawiera końcowe AUDF/AUDC/AUDCTL, ale nie czas ani kolejność zapisów
magistrali. Nie wyzwala sampli i nie generuje PCM. Cały krok czterech
kanałów jest transakcyjny; przyszły renderer musi objąć transakcją również
wcześniejszy krok sekwencera. Jawny stop zeruje wyjście i stan częstotliwości;
naturalny EOF nie wykonuje dodatkowego kroku.

## Testy i granice obecnego etapu

`make test-atari8-mpt` uruchamia syntetyczną regresję pod ASan/UBSan
z wykrywaniem wycieków. `make test-atari8-pokey-formats` obejmuje wszystkie
pięć rodzin; MPT sprawdza układ, banki, sterowanie, obwiednie i częstotliwości, nadal nie PCM.

Testy sprawdzają oba układy zapisu i oba znaczniki nagłówka dla czterech
wariantów muzycznych, współdzielone wskaźniki, bezpieczny odczyt wpisów
ścieżek, D8/D15, zgodność i brak banków, nieprawidłowe rozmiary/adresy,
obcięcia, 4096 mutacji modułów i 4096 mutacji banków. Parser nie alokuje
pamięci i nie wykonuje operacji plikowych. Obrazy są pożyczone i muszą
pozostać niezmienne oraz żywe podczas używania widoków i zestawu. Limit
modułu wynosi 128 KiB, banku 65568 bajtów; nadmiarowy koniec banku jest
raportowany osobno, bez dopisywania go do ostatniej próbki. Błąd nie zmienia
poprzedniego wyniku.

Pomocniczy program testowy przyjmuje także jawny wariant i lokalny plik:

    build/mpt-regression/layout mpt /path/to/song.mpt
    build/mpt-regression/layout md1 /path/to/song.md1 d15 /path/to/song.d15

Nie rozpoznaje automatycznie wariantu z zawartości ani nie poszukuje banku
przez zgadywanie nazwy. Publiczna integracja musi zapewnić jawne przekazanie
drugiego wejścia i jego własność, obsługę błędów oraz wybór zegara/playera.

Walidacja 2026-12-07: pełna bramka pięciu rodzin przeszła ASan/UBSan
z wykrywaniem wycieków, wraz z dotychczasowymi kontrolami RMT/SAP/LZSS/VGM
i 20 porównaniami kompresora LZSS. Lokalny odczyt dwóch MPT i dwóch par
MD1+D15 / MD2+D8 również przeszedł sanitizery. MPD i para MD1+D8 mają na
tym etapie testy syntetyczne. C99 z ostrzeżeniami jako błędami, składnia
skryptu i kontrola białych znaków przechodzą. To nie jest walidacja PCM MPT.

Kolejny krok: sekwencer i opcjonalne porównanie sterowania z oryginalnym
playerem. Oryginalny `mpt.asx` należy złożyć poza repozytorium:

    mkdir -p /tmp/mpt-reference
    xasm /path/to/original/mpt.asx -q \
        -o /tmp/mpt-reference/mpt.obx -t /tmp/mpt-reference/mpt.labels
    MPT_REFERENCE_DIR=/tmp/mpt-reference make test-atari8-mpt

Probe uruchamia dostarczony kod 6502 w maszynie używanej przez SAP i porównuje
stan po każdym wywołaniu: tempo, zegar, wiersz, następną pozycję, aktywność
oraz osiem pól i adres instrumentu każdego kanału. Sampler i obliczanie PCM
są wyłączone. 47 deterministycznych przypadków daje zgodność przez 46091
wywołań, 5126 wierszy i 3652 wczytania pozycji. Osobno po 10000 wywołań
`Komar.mpt`, `lifetime.mpt` i `barymag.md1` oraz 3456 `spirit1.md2` również
daje zgodny stan. Dalsze wywołanie MD2 w trybie ścisłym przekracza logiczną
ścieżkę i jest jawnie odrzucane. Jawna polityka skończona kończy przed nim.
To porównanie natywnego sterowania z oryginalnym kodem,
nie niezależny dowód dokładności emulacji 6502, czasu magistrali, brzmienia,
samplera MD1/MD2 ani kompletności utworu. Pełne testy MPT i te kontrole
przeszły ASan/UBSan z wykrywaniem wycieków; przechodzą też C99, składnia
Pythona/powłoki i kontrola białych znaków. Inne rodziny i wspólny POKEY/PCM
nie zmieniły się w tym kroku.

Walidacja kolejnego kroku: 54 przypadki porównano z oryginalnym kodem przez
51274 wywołania, 6175 wierszy i 3677 ładowań pozycji; obejmują siedem
nowych przypadków skończonego końca, w tym 128 pozycji i nietypowe timery.
Odczyt wszystkich banków i wszystkich 256 wartości wysokości nuty daje
55296 zgodnych wyników funkcji `CZEST`. Syntetyczne tablice mają różne,
niezerowe wartości, więc pomylenie obszaru nagłówka nie jest maskowane ciszą.
Po 1024 odczyty strojenia i porównania sterowania wykonano też dla czterech
lokalnych modułów. `spirit1.md2` w trybie skończonym daje EOF po 3456
zgodnych wywołaniach; kod oryginalny poza granicą nie jest wykonywany.

Testy sprawdzają też dokładny koniec na limicie wywołań, brak dodatkowej
ramki, zachowanie kanałów, rozróżnienie jawnego stopu, błędnego skoku i
krótszego kanału, a także prawdziwą pętlę kontrolną ograniczoną budżetem.
Pełna bramka MPT, 54 przypadki oryginalnego kodu i kontrole lokalnych modułów
przeszły ASan/UBSan z wykrywaniem wycieków. Instrumenty, sampler i PCM nadal
nie są implementowane; wspólne POKEY/PCM i pozostałe cztery rodziny pozostają
bez zmian.

## Następne etapy

1. Rozszerzyć dowody warstwy sterowania o dalsze warianty playerów i ustalić
   automatyczne długości oraz subsongi; podstawowe komendy patternów,
   sterowanie MPT 2.4 i jawna polityka skończonego końca już działają.
2. Odtworzyć instrumenty i zapisy rejestrów POKEY. Porównać je z oryginalnym
   playerem, oddzielnie dla zwykłego MPT i DoublePlay. Wartości rejestrów,
   modulacja, działania i kolejność zapisów już są; pozostały dokładne
   czasy magistrali i integracja POKEY.
3. Dodać harmonogram D8/D15, dwa głosy MD2, miks DAC/POKEY i PCM.
   Kontroler MD1 już łączy zdarzenia sekwencera ze strumieniem próbek
   i własnością kanału. Nie zastępować brakujących banków ciszą.
4. Dodać subsongi, zakończenie/pętle, dokładny seek/reset, własność wejść
   i publiczny adapter. Automatyczne rozpoznawanie musi uwzględnić brak
   niezawodnego rozróżnienia wariantów w samych danych.
5. Zweryfikować rzeczywiste utwory i niecodzienne warianty driverów dla
   wszystkich obsługiwanych zestawów. Wyniki układu, rejestrów, PCM i
   zgodności sprzętowej raportować osobno.

## Walidacja komponentu obwiedni

Po wypchnięciu `dcd08be` dodano testy obwiedni i obserwację oryginalnego
wywołania AKJMPZ. Porównywany jest bajt głośności, kursor, oba liczniki
wygaszania, AUDZER oraz numer działania i parametr w rejestrze A przed
wykonaniem działania. 452 przypadki dają zgodność dla 121805 wywołań playera,
462848 odczytów strojenia i 487220 kroków kanałowych obwiedni. Są wśród nich
wszystkie działania 1..7 i osiem slotów parametrów, operacje tłumienia
z pożyczką, okresy wygaszania 0/1/2/255, zmiana instrumentu bez nuty,
brak instrumentu oraz stop. To nie jest porównanie wyniku wykonania
działań częstotliwości ani gotowego PCM.

Po 10000 wywołań lokalnych `Komar.mpt`, `lifetime.mpt` i `barymag.md1`
oraz 3456 `spirit1.md2` również daje zgodne obwiednie (łącznie 133824 kroki
kanałowe), przy wyłączonym samplerze. Bramka MPT, 452 kontrole oryginalnego
kodu i lokalne porównania przeszły ASan/UBSan z wykrywaniem wycieków.
Przechodzą C99 z ostrzeżeniami jako błędami, składnia Pythona/powłoki
i kontrola białych znaków. Wspólny POKEY/PCM i pozostałe rodziny są bez zmian.

## Walidacja komponentu częstotliwości

Po wypchnięciu `cb2d6ef` rozszerzono sondę o porównanie dziewięciu bajtów
stanu częstotliwości każdego kanału, wspólnego licznika i końcowych
AUDF/AUDC/AUDCTL po każdym wywołaniu. Obserwator pobiera RANDOM tuż po
oryginalnym odczycie AND $D20A, osobno dla każdego kanału. Sonda przekazuje
te wartości natywnemu modelowi, więc sprawdza jego działania, a nie własny
harmonogram odczytów. Tablice parowanego basu są pożyczane z zewnętrznego
obrazu playera, także dla surowych indeksów poza nominalnymi nutami.

602 deterministyczne przypadki dają zgodność przez 275405 wywołań,
43601 wierszy, 4647 ładowań pozycji, 616448 odczytów strojenia i 1101620
kroków kanałowych. Nowe przypadki obejmują osiem trybów, amplitudy
0/1/7/15, cztery banki, opóźnienia, transpozycje z zawijaniem, sprzężenia
filtrów, parowanie basu i zmianę instrumentu bez nuty. Testy jednostkowe
sprawdzają brak RANDOM/tablic, za krótkie tablice, dynamiczne granice
transpozycji/filtra, stop i brak częściowej zmiany stanu przy błędzie.

Po 10000 wywołań `Komar.mpt`, `lifetime.mpt` i `barymag.md1` oraz 3456
`spirit1.md2` daje dodatkowo 133824 zgodne kroki kanałowe. Pełna bramka MPT,
602 kontrole i te cztery lokalne porównania przeszły ASan/UBSan z wykrywaniem
wycieków. Sampler pozostaje wyłączony. To porównanie stanu i końcowych
rejestrów z kodem uruchomionym na CPU Sauti, bez niezależnej walidacji CPU,
czasowania zapisów, PCM i sampli MD1/MD2. Wspólny POKEY/PCM oraz pozostałe
cztery rodziny nie zostały zmienione w tym kroku.

## Połączony silnik i jądra NASM

`atari8_mpt_engine_step` obejmuje jednym zatwierdzeniem sekwencer, obwiednie,
częstotliwości i listę zapisów. Brak RANDOM/tablic basu, błędny odczyt lub
limit nie zużywa nuty, wiersza, timera ani kroku instrumentu. Wywołujący
może dostarczyć brakujące dane i powtórzyć to samo wywołanie. Naturalny EOF
zachowuje metadane zakończenia sekwencera, nie tykając instrumentów ani
ramki wyjściowej. Jawny stop publikuje własną ostatnią ramkę.

Normalne wywołanie daje dziesięć zapisów: SKCTL=3, AUDF kanałów 0..3,
AUDC kanałów 0..3 i AUDCTL. Wartości powtarzające się nie są pomijane.
Jawny stop daje dziewięć zerowań od $D208 do $D200, bez zapisu SKCTL.
Silnik obsługuje MPT i MPD; MD1/MD2 odrzuca jako `UNSUPPORTED`, bo ich
próbki wymagają innej ścieżki zapisów. Dotychczasowe porównania komponentów
MD1/MD2 z wyłączonym samplerem pozostają testami częściowymi.

W `sauti_mpt_modulate.asm` działają inicjalizacja nuty, transpozycja
z opóźnieniem, sprzężenie filtrów, osiem trybów modulacji i siedem działań
częstotliwości, w NASM x86-64 z ABI SysV. Przenośne odpowiedniki w
`src/portable/sauti_mpt_modulate_portable.c` służą jako wzorzec testów i dla
`make PORTABLE=1 test-atari8-mpt`; domyślna ścieżka x86-64 linkuje NASM.
Sprawdzenie układu struktury w C chroni offsety pól używane przez ASM.
Jądra nie alokują pamięci, zachowują rejestry ABI i nie wymagają SIMD.
Nie jest to deklaracja osiągnięcia projektowego celu 90% ASM; kontrola
wejść, transakcji i integracja pozostają obecnie w C.

Lista zapisów nie ma jeszcze znaczników cykli. Nie należy wykonywać całej
ramki w jednym momencie i na tej podstawie deklarować zgodnego brzmienia.
Kolejny krok to czasy odczytów RANDOM i zapisów w obrębie wywołania, również
dla DoublePlay, następnie podłączenie wspólnego POKEY/PCM.

Walidacja NASM i silnika: 524288 porównań modulacji i 458752 porównań
działań z C daje zgodny stan oraz zachowanie bajtów ochronnych. Natywna
i przenośna bramka przechodzą ASan/UBSan z wykrywaniem wycieków; sam ASM
nie jest instrumentowany przez sanitizery. 602 przypadki oryginalnego
kodu nadal daje 275405 zgodnych wywołań. Dla MPT/MPD dodatkowo porównano
138236 kroków połączonego silnika i wszystkie 1382359 zapisów w kolejności.
MD1/MD2 pozostają przy oddzielnych komponentach i wyłączonym samplerze.

Cztery lokalne moduły przeszły też nową ścieżkę NASM: po 10000 wywołań
`Komar.mpt`, `lifetime.mpt` i `barymag.md1`, a `spirit1.md2` 3456 do jawnej
granicy skończonej. Dwa MPT dają dodatkowo 200000 zgodnych uporządkowanych
zapisów silnika. Testy MD1/MD2 nadal wyłączają sampler. Wszystkie te
porównania przeszły ASan/UBSan z wykrywaniem wycieków.

## Dalsze przeniesienie arytmetyki częstotliwości do ASM

Jądra `sauti_mpt_note`, `sauti_mpt_transpose` i `sauti_mpt_filter` wykonują
teraz inicjalizację parametrów nuty z dwóch bajtów nagłówka, transpozycję,
licznik jej czterech kroków, opóźnienie oraz częstotliwość kanału zależnego
od filtra. Kod C sprawdza dostępność bajtów, zanim poda je do NASM.
Nie przekazuje do jądra niezweryfikowanego wskaźnika instrumentu. Tablice
strojenia pozostają pożyczonym obszarem 256 bajtów z modułu.

Zachowano różnicę między maskowaną nutą początkową, surowym indeksem
transpozycji `CZEST+2` i maskowaną wysokością filtra. Kernel transpozycji
wykonuje modulację tylko po wygaśnięciu opóźnienia; filtr uwzględnia carry-in
oryginalnego SEC ADC i nie zmienia źródłowego stanu. Nadal obowiązują
transakcje całej ramki i cofanie sekwencera przy błędzie.

Dodane porównania z C obejmują 393216 inicjalizacji (wszystkie 65536 par
bajtów nagłówka i sześć wysokości), 1048576 kroków transpozycji oraz 1048576
wyników filtrów. Razem z wcześniejszymi testami to 3473408 porównań jąder.
Testy transpozycji pokrywają wszystkie pary surowa wysokość/bajt transpozycji,
cztery banki i opóźnienia 0/1/63/255; filtry sprawdzają wszystkie pary
wysokość/parametr, banki i offsety 0/1/127/255. Porównywany jest cały stan
wraz z bajtami ochronnymi, a dla filtra także brak zmiany źródła.

Ponieważ ASM nie jest instrumentowany przez ASan, dodatkowy test umieszcza
stan i tablice przy obu krańcach stron otoczonych PROT_NONE. Tablice są
tylko do odczytu, podobnie jak stan podczas testu filtra. Sprawdzane są
wszystkie pięć jąder, w tym indeksy na końcu tablicy. Test wymaga POSIX
mmap/mprotect i należy do hostowej bramki MPT. Nie jest pełnym dowodem
bezpieczeństwa wszystkich odczytów, ale wykrywa dostęp poza tymi granicami.

Walidacja tego kroku: natywna i przenośna bramka MPT przechodzą ASan/UBSan
z wykrywaniem wycieków. Nowy ASM zachowuje zgodność 602 przypadków
z oryginalnym kodem: 275405 wywołań, w tym 138236 kroków silnika MPT/MPD
i 1382359 uporządkowanych zapisów. Cztery lokalne moduły dają po 10000
wywołań trzech utworów i 3456 MD2 do jawnej granicy skończonej; dwa MPT
dają kolejne 200000 zgodnych zapisów. MD1/MD2 nadal sprawdzane są wyłącznie
komponentowo przy wyłączonym samplerze. Czasowanie magistrali, sampler,
PCM i publiczny adapter pozostają do wykonania; wspólny rdzeń i pozostałe
cztery rodziny nie zmieniły się w tym kroku.

## Wykonywanie obwiedni w NASM

`atari8_mpt_envelope_tick` zachowuje kontrolę argumentów i zatwierdzenie
ramki, a przebieg obwiedni wykonuje teraz `sauti_mpt_envelope_step` w NASM
x86-64 z ABI SysV. Jądro obsługuje 16 par głośność/polecenie, tłumienie
bajtowe z maską SPRVOL, restart nuty, wybór parametru działania, AUDCTL,
podtrzymanie i późniejsze wygaszanie. Brak instrumentu zeruje wkład bez
resetowania kursora i liczników. Jawny stop zachowuje oryginalny kursor
oraz wewnętrzny AUDZER, ale emituje zerową ramkę i zeruje parametry fade.

Jądro sprawdza długość nagłówka i obecność używanego bajtu parametru przed
pierwszą zmianą stanu lub wyniku. Nie wymaga nieużywanych parametrów.
Fałszywy wynik pozostawia stan i ramkę bez zmian również na poziomie samego
ASM; opakowanie nadal zatwierdza pełną strukturę dopiero po powodzeniu.
Offsety pięciu bajtów stanu za wskaźnikiem modułu i wszystkich sześciu
bajtów ramki sprawdzane są przy kompilacji C. Sam wskaźnik i padding
struktury pozostają nietknięte. C jest przenośnym wariantem i wzorcem
porównawczym, nie domyślną ścieżką wykonania na x86-64.

Dodano 1704448 porównań z C: wszystkie bajty głośności/tłumienia dla
wybranych poleceń, wszystkie bajty sterowania, kursory i obcięcia 0..48,
restart nuty, okres/licznik fade, brak instrumentu i stop. Test sprawdza
całe struktury z bajtami ochronnymi oraz brak częściowych zmian przy
błędzie. Dodatkowe 13328 przypadków umieszczają stan, ramkę i instrument
przy obu krańcach chronionych stron pamięci. Instrument jest tylko do
odczytu; obcięty parametr na końcu dostępnego obszaru nie może spowodować
odczytu za granicą. Łącznie z częstotliwościami daje to 5177856 porównań
jąder z C, poza dodatkowymi testami stron pamięci.

Walidacja obwiedni ASM: bramki natywna i PORTABLE=1 przechodzą ASan/UBSan
z wykrywaniem wycieków. 602 przypadki oryginalnego kodu zachowują zgodność
275405 wywołań, 1101620 kroków obwiedni i 1382359 uporządkowanych zapisów
silnika MPT/MPD. Cztery lokalne moduły również przechodzą: trzy po 10000
wywołań i MD2 do jawnej granicy po 3456; dwa MPT dają dodatkowo 200000
zgodnych zapisów. Sampler pozostaje wyłączony. Wspólny POKEY/PCM i pozostałe
cztery rodziny nie zmieniły się; dokładne czasy magistrali, sampler i PCM
MPT są nadal następnymi etapami.

## Parser wiersza patternu w NASM

`atari8_mpt_sequence` przekazuje kanał, obraz patternu do końca modułu,
trzy bajty {wiersz,zegar,tempo}, liczbę wierszy i flagi do
`sauti_mpt_pattern` (NASM x86-64, ABI SysV). Jądro wykonuje nuty 00..3F,
wybór instrumentu 40..7F z maską pięciu bitów, odstępy 80..BF, tłumienie
C0..CF, tempo D0..DF, przerwanie E0..FD/FF oraz FE bez nowej nuty.
Zachowuje kolejność poleceń, reset tłumienia po wyborze instrumentu,
transpozycję modulo 256 i istniejące bity flag. C nadal wykonuje kolejność
kanałów 3→0, ładowanie ścieżek, liczniki odstępów i decyzję o końcu.

Kanał, wspólne trzy bajty i flagi są kopiowane na stos i zapisywane do
wywołującego dopiero po poprawnym końcu wiersza. Odczyt spoza dostępnego
obrazu daje BAD_FORMAT, 256 poleceń bez nuty/FE daje LIMIT. Nie są
zatwierdzane nawet wcześniejsze polecenia tempa lub wyboru instrumentu.
Nuta/FE w pozycji 256 jest jeszcze prawidłowym zakończeniem. Kursor
pozostaje ośmiobitowy; NULL oznacza brak patternu bez jakiejkolwiek zmiany
stanu. Granicą jest obraz modułu, nie wskaźnik następnego patternu, więc
współdzielone końcówki pozostają obsługiwane. Jądro nie alokuje pamięci,
nie wywołuje CPU ani syntezy i nie wymaga kodu oryginalnego playera.

Sprawdzenie układu przy kompilacji obejmuje wszystkie 11 bajtów kanału,
maski zdarzeń i numery wyników używane przez ASM. Domyślna bramka x86-64
linkuje NASM, a PORTABLE=1 odpowiednik w C. C służy też jako wzorzec testów.
Dodano 1049600 porównań: wszystkie 65536 par prefiksów dla trzech pozycji
kursora i trzech transpozycji, końce w każdej z 256 pozycji łańcucha,
wszystkie kursory i obcięcia 0..256 dla czterech typów poleceń oraz brak
patternu ze wszystkimi flagami. Cały stan, flagi, liczniki i bajty ochronne
muszą być zgodne; błąd lub brak patternu musi zachować stan wejściowy.

Dodatkowe 6168 przypadków umieszczają kanał, wspólne bajty, flagi i obraz
przy granicach chronionych stron. Obraz jest tylko do odczytu. Brak patternu
sprawdzany jest też ze stanem tylko do odczytu, aby wykryć zbędne zapisy.
Łącznie dotychczasowe jądra częstotliwości, obwiedni i patternu mają
6227456 porównań z C, poza przypadkami chronionych stron pamięci.

Walidacja parsera NASM: natywna i przenośna bramka przechodzą ASan/UBSan
z wykrywaniem wycieków. 602 przypadki nadal dają 275405 zgodnych wywołań,
43601 wierszy, 4647 wczytań pozycji i 1382359 uporządkowanych zapisów silnika
MPT/MPD. Cztery lokalne moduły również zachowują zgodny stan: trzy po
10000 wywołań, MD2 do jawnej granicy po 3456; dwa MPT dają dodatkowo 200000
zgodnych zapisów. Sampler pozostaje wyłączony. Dokładne czasy magistrali,
sampler i PCM MPT pozostają do dodania; inne rodziny i wspólny rdzeń są
bez zmian w tym kroku.

## Rozwiązywanie pozycji i skoków ścieżki w NASM

`atari8_mpt_sequence` wywołuje `sauti_mpt_order` osobno dla kanałów 0→3,
przekazując obraz ścieżki, jej długość fizyczną i logiczną, tryb zapisu oraz
pozycję. Jądro NASM x86-64 rozwiązuje FF/skok, FE/stop, FF z celem >=128
jako stop i numery patternów 0..63. Nieobsługiwane numery 64..FD dają
UNSUPPORTED. Pozycja rozwiązana w jednym kanale przechodzi do następnego,
zgodnie z oryginalnym współdzielonym indeksem, bez ponownego ładowania
wcześniejszych kanałów.

Długość logiczna jest sprawdzana przed fizycznym odczytem. W historycznym
zapisie dopełnionym wpis zaczynający się za fizycznymi danymi daje FF/FF;
nie naprawia się tak zwykłych zapisów ani niepełnej pary zaczynającej się
w danych. Odczyt nie wychodzi do sąsiedniej ścieżki. Bitowa mapa 128 pozycji
na stosie wykrywa cykle bez upływu czasu; cel o ustawionym bicie 7 jest
zatrzymaniem, nie indeksem bitmapy. Nie ma alokacji ani wykonania CPU.

Zwykły sukces zatwierdza pattern, transpozycję i rozwiązaną pozycję oraz
zeruje kursor i licznik skip kanału. Stop tylko zwraca znacznik; stan całego utworu
zeruje dotychczasowe opakowanie. Błędy pozostawiają kanał i oba bajty wyniku
bez zmian. Na poziomie czterech kanałów nadal obowiązuje transakcja całego
kroku sekwencera i połączonego silnika. Kompilacja sprawdza układ kanału
oraz numery wyników używane przez ASM. PORTABLE=1 używa odpowiednika w C.

Dodano 979976 porównań z C: wszystkie bajty pattern/argument dla pozycji
0/63/127 i obu trybów zapisu, łańcuchy 1..128 z każdej pozycji, cykle,
stop, wszystkie długości fizyczne/logiczne 0..256 dla wybranych pozycji,
niepoprawne pozycje, brak danych oraz 4096 deterministycznych mutacji.
Sprawdzany jest cały stan i bajty ochronne, brak częściowych zmian przy
błędzie oraz brak zmiany kanału przy stopie. Dodatkowe 61680 przypadków
stawiają ścieżkę, kanał i wynik przy granicach chronionych stron pamięci;
ścieżka jest tylko do odczytu. Stop i błędy są sprawdzane też ze stanem
wywołującego tylko do odczytu. Łącznie jądra mają 7207432 porównania z C,
poza testami chronionych stron pamięci. To kontrola przeniesienia do ASM,
nie implementacja samplera, PCM ani czasu magistrali.

Walidacja resolvera NASM: bramki natywna i PORTABLE=1 przechodzą ASan/UBSan
z wykrywaniem wycieków. 602 przypadki oryginalnego kodu nadal dają 275405
zgodnych wywołań, 4647 wczytań pozycji i 1382359 uporządkowanych zapisów
silnika MPT/MPD. Cztery lokalne moduły również zachowują zgodny stan:
trzy po 10000 wywołań, MD2 do jawnej granicy po 3456; dwa MPT dają dodatkowo
200000 zgodnych zapisów. Sampler pozostaje wyłączony. Dokładne czasy
magistrali, sampler i PCM MPT pozostają do dodania; inne rodziny i wspólny
rdzeń nie zmieniły się w tym kroku.

## Pierwszy działający strumień samplera MD1

`atari8_mpt_md1.h/.c` dodaje nową funkcjonalność: odczyt danych próbek
MD1 z obowiązkowego banku D8/D15. Otwieranie sprawdza zgodność pary;
brak banku zwraca NEEDS_SAMPLES, MD2 i zwykłe MPT/MPD są odrzucane.
Obrazy i sparsowane struktury są pożyczone, bez alokacji ani I/O.

Jawne wyzwolenie dostaje surową nutę 0..63 i kanał 0..3. Dla instrumentu
31 oryginał wybiera `(nuta-1)&15`, bez transpozycji ścieżki; nuta zero
wybiera slot 15. Wyzwolenie zastępuje poprzednią próbkę i zaczyna od jej
górnego półbajtu. Pusty slot obecnego, poprawnego banku daje nieaktywny
strumień z zachowaniem numeru kanału, zgodnie z zerowymi wpisami drivera.
Nie jest to zastępowanie brakującego pliku banku ciszą.

Każdy krok daje jeden zapis AUDC pod $D201+2*kanał oraz poziom 0..15.
Najpierw wychodzi `(bajt>>4)|0x10`, potem **cały bajt** OR 0x10. Górne bity
drugiego zapisu nie są maskowane: tryb volume-only daje właściwy dolny
półbajt, a surowy zapis pozostaje zgodny z oryginałem. Kursor przesuwa się
po dolnym półbajcie, także przez granice stron. Ostatni krok ustawia `last`;
następny zwraca EOF bez zmiany wyniku/stanu. Nie dopisuje się zerowania DAC
ani nie zwalnia automatycznie własności kanału na końcu próbki. Ręczne
anulowanie też nie emituje zapisu sprzętowego. Błędy są transakcyjne.

To komponent strumienia, jeszcze bez automatycznych wywołań z instrumentu
31, kasowania wskaźników instrumentów, anulowania przy zwykłej nucie ani
harmonogramu D8/D15. Start komponentu jest neutralny, nie odtwarza całego
stanu inicjalizacji oryginalnego drivera. Główny `atari8_mpt_engine` nadal
odrzuca MD1/MD2, aby ten częściowy etap nie udawał gotowego odtwarzania.
MD2 wymaga osobnego silnika wysokości i dwóch głosów; nie używa tej samej
reguły wyzwalania. PCM i publiczny adapter nadal wymagają pracy.

Nowe testy generują własne banki z jedno-/dwustronicowymi próbkami,
wszystkimi wartościami spakowanego bajtu, wszystkimi surowymi nutami
i kanałami. 393216 zapisów sprawdza kolejność półbajtów, adres, poziom,
koniec strony/próbki, wymianę w połowie bajtu, anulowanie, puste sloty,
błędne wejścia i zachowanie wyjścia przy EOF. Nie zmieniano istniejących
jąder NASM ani wspólnego POKEY/PCM.

Opcjonalny nowy oracle wywołuje N6 (wybór próbki) i J7 (wejście pętli
samplera) z zewnętrznego oryginalnego playera. Oryginał wykonuje rzeczywiste
odczyty próbek i zapisy DAC; obserwator porównuje każdy zapis z nowym
strumieniem. Sprawdza też wskaźnik końca, aktywność, kanał i wyczyszczenie
wskaźnika instrumentu przez N6. To porównanie bajtów i stanu, nie natywnego
czasu ani zgodności analogowego PCM.

    MPT_MD1_REFERENCE_DIR=/tmp/mpt-reference make test-atari8-mpt
    build/mpt-regression/md1-reference /tmp/mpt-reference/mpt.obx \
        /tmp/mpt-reference/mpt.labels d15 /path/to/song.d15

`MPT_REFERENCE_DIR` uruchamia dotychczasowe porównania i nowy oracle;
`MPT_MD1_REFERENCE_DIR` pozwala uruchomić tylko nową kontrolę MD1 wraz
z samowystarczalną bramką. 1024 wyzwolenia i 442368 zapisów DAC banków
syntetycznych są zgodne z oryginałem. Lokalny `barymag.d15` daje dodatkowo
64 wyzwolenia i 65536 zgodnych zapisów. Muzyka, banki i kod oryginalnego
playera nie są dodawane do repozytorium.

Walidacja nowego etapu MD1: samowystarczalne bramki natywna i PORTABLE=1,
nowe porównanie syntetyczne oraz rzeczywisty bank przechodzą ASan/UBSan
z wykrywaniem wycieków. Istniejące jądra i wspólny rdzeń nie zmieniły się;
wcześniejszego opcjonalnego oracle 602 przypadków sterowania nie powtarzano
w tym kroku. Nowa sonda wymaga adresów próbek >=0x4000 i poza obszarem I/O,
aby nie nadpisać zewnętrznego kodu/tablicy w RAM; natywny strumień nie
mapuje danych do gościnnej pamięci i nie ma tego ograniczenia położenia.

## MD1: integracja zdarzeń muzycznych, instrumentów i próbek

`atari8_mpt_md1_player.h/.c` dodaje osobny kontroler MD1 z wymaganym bankiem
D8/D15. Jeden krok uruchamia sekwencer, przetwarza nuty kanałów 3→0,
wykonuje instrumenty i zwraca uporządkowane zapisy POKEY. Osobny
`next_sample` oddaje kolejne zapisy DAC pomiędzy krokami muzyki; zegar tych
wywołań nadal zapewnia wywołujący. Otwieranie jest transakcyjne i ustawia
początkową własność kanału 0, zgodnie z zerowaniem KANSMP przez INIT.

Instrument 31 z nową nutą wyzwala próbkę z surowej nuty i usuwa rzeczywisty
wskaźnik instrumentu kanału. Kolejne kroki pamiętają tę zmianę, zamiast
ponownie włączać instrument na podstawie samego numeru w sekwencerze.
Jawny wybór instrumentu bez nuty przywraca dostępny wskaźnik, zachowując
próbkę i jej własność. Zwykła nuta kasuje próbkę/własność tylko na jej
kanale i tylko przy rzeczywiście dostępnym instrumencie. Brak instrumentu
nie anuluje próbki. Wiele nut w jednym kroku zachowuje kolejność 3→0;
niższy kanał może zastąpić próbkę wyzwoloną wcześniej przez wyższy.

Własność kanału trwa po końcu próbki i po wyzwoleniu pustego slotu. Lista
zapisów muzycznych pomija AUDC właściciela także wtedy, gdy sampler jest
nieaktywny. Zwykła nuta z dostępnym instrumentem przywraca zapis AUDC.
Frame udostępnia maski wyzwoleń, anulowań, dostępnych instrumentów i
pominiętego AUDC. `music.control` zachowuje zamiar sekwencera, a maska
żywych instrumentów opisuje rzeczywiste wskaźniki. `music.registers.audc`
na pomijanym kanale jest wkładem obwiedni, nie zatrzaśniętą wartością DAC.
Do wykonania służy lista zapisów, bez dopisywania pominiętych rejestrów.

Błąd dowolnego etapu cofa sekwencer, wskaźniki, instrumenty i sampler,
również po wyzwoleniu nowej próbki w niedokończonym kroku. Można dostarczyć
RANDOM/tablice basu i ponowić ten sam krok bez utraty częściowo odczytanej
próbki. Jawny stop wyłącza sampler, zeruje żywe wskaźniki i publikuje
oryginalne dziewięć zerowań rejestrów. Naturalna polityka końca nie wykonuje
kroku ani nie kasuje próbki: można ją odczytać do końca po EOF muzyki.

Nowe testy obejmują równoczesne wyzwolenia, zmianę bez nuty, pusty slot,
koniec z zachowaniem własności, brak instrumentu, zwykłą nutę anulującą,
stop, skończony EOF oraz błąd RANDOM po wyzwoleniu próbki na innym kanale.
Sprawdzają zachowanie próbki odczytanej do połowy i poprawne ponowienie.
Nie zmieniono istniejących jąder ASM ani wspólnego POKEY/PCM.

Rozszerzony oracle wykonuje pełne PLAY oryginalnego kodu w trybie MD1,
porównuje kolejność/wartości zapisów, własność i aktywność samplera oraz
wszystkie rzeczywiste wskaźniki instrumentów. Następnie odczytuje całą
próbkę pętlą J7 i porównuje każdy zapis DAC. Próbki są opróżniane między
wywołaniami muzyki; test nie odwzorowuje przerwań w środku półbajtu ani
natywnego zegara. Częściowe odczyty i wycofanie sprawdza własny test.
Sonda relokuje bank tylko w RAM oryginalnego playera, aby uniknąć nakładania
się modułu i próbek; natywny kontroler dalej czyta niezmieniony bank wejścia.

    build/mpt-regression/md1-reference /tmp/mpt-reference/mpt.obx \
        /tmp/mpt-reference/mpt.labels md1 /path/to/song.md1 d15 /path/to/song.d15

Cztery syntetyczne przebiegi MD1+D8/D15 (także działania z RANDOM) dają
68 zgodnych wywołań muzyki, 626 uporządkowanych zapisów i 8192 zapisy DAC.
Dotychczasowe 1024 wyzwolenia i 442368 zapisów samego strumienia również
pozostają zgodne. Nadal brakuje harmonogramu odczytów i zapisów w cyklach,
ciągłej syntezy PCM oraz publicznego adaptera. MD2 pozostaje osobnym etapem;
genericzny `atari8_mpt_engine` nadal obsługuje MPT/MPD, a MD1 ma własny
kontroler z wymaganym bankiem.

Walidacja kontrolera: bramka natywna i PORTABLE=1 przechodzą ASan/UBSan
z wykrywaniem wycieków. Oracle uruchomiony na ścieżce natywnej sprawdził
również pełny zestaw `barymag.md1` + `barymag.d15`: 1000 zgodnych wywołań
PLAY, 9336 uporządkowanych zapisów muzycznych i 82432 zapisy DAC. Kontrola
obejmuje teraz rzeczywiste zdarzenia utworu z samplerem włączonym, a nie
tylko strumień banku lub sterowanie z wyłączonym samplerem. Próbki nadal
opróżniane są między wywołaniami muzyki, więc to nie dowód poprawnego zegara
ani brzmienia PCM. Sonda pełnego MD1 przyjmuje na razie kompaktowy zapis
modułu i bank mieszczący się w wolnej przestrzeni RAM gościa. Natywny
kontroler nie wymaga relokacji danych. Inne rodziny, istniejące jądra ASM
oraz wspólny rdzeń pozostały bez zmian.
