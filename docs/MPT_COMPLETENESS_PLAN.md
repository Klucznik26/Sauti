# Music ProTracker w Sauti: warianty i pozostała praca

MPT jest piątą rodziną rozwijaną wspólnie z RMT, SAP, LZSS POKEY i VGM
POKEY. Na polecenie użytkownika nie dokładamy teraz kolejnych rodzin.
„MPT” oznacza tu Atari Music ProTracker, nie OpenMPT ani format MPTM.

Są już niezależny parser układu modułów i banków próbek (`atari8_mpt.h/.c`)
oraz warstwa sterowania muzyką (`atari8_mpt_sequence.h/.c`) dla profilu
oryginalnego MPT 2.4, komponent obwiedni z jądrem NASM (`atari8_mpt_envelope.h/.c`,
`sauti_mpt_envelope.asm`) i obliczanie rejestrów
instrumentów (`atari8_mpt_instrument.h/.c`). Połączony silnik MPT/MPD
(`atari8_mpt_engine.h/.c`) publikuje uporządkowane zapisy rejestrów;
modulację i działania częstotliwości wykonują jądra NASM x86-64.
**Nie ma jeszcze kompletnej obsługi całej rodziny MPT.** Publiczny adapter
`mpt-experimental` obejmuje już MPT/MPD z jawnym profilem MPT 2.4;
MD2 ma również publiczny adapter `md2-experimental` z jawnie dostarczonym
profilem i bankiem D8 w prywatnym rejestrze aplikacji; MD1 udostępnia
analogiczny adapter `md1-experimental` z jawnym wyborem D8/D15 i rygorystycznym
profilem własnej pamięci. Powodzenie parsera nie oznacza poprawności
efektów, instrumentów, sterowania utworem ani gotowego odtwarzania PCM.

## Zakres wariantów

| Wariant | Elementy zestawu | Warstwa danych i sterowania | Pozostała praca |
| --- | --- | --- | --- |
| MPT | `.mpt`, bez banku | Publiczny adapter z jawnym profilem: INIT/PLAY, własny RANDOM, PCM, reset, seek i jawny koniec | Zegar NTSC i niezależne nagrania; pliki otwierają się bez opcji (2026-12-24) |
| MPD / DoublePlay | `.mpd`, bez banku | Ten sam publiczny adapter; domyślny interwał 156 linii | Zegar NTSC i niezależne nagrania; prawdziwe pliki `.mpd` (dotąd dane pochodne) |
| MD1 + D15 | `.md1` + `.d15` | Publiczny adapter z jawnym profilem i własnymi obrazami, reset/seek; pełny wykonawca samplera, własny RANDOM, WSYNC/refresh i PCM | Zegar NTSC i niezależne nagrania; wystarcza ścieżka banku (2026-12-24) |
| MD1 + D8 | `.md1` + `.d8` | Ten sam publiczny adapter; jawny wybór D8 i dwie instrukcje WSYNC na półbajt | Jak D15; zachowana oddzielna weryfikacja obu wariantów |
| MD2 + D8 | `.md2` + `.d8` | Publiczny adapter z jawnym profilem/D8: wykonawca K2–K8, siatka PLAY, własna strona zerowa, stos i rezydentna pamięć, reset/seek, RANDOM/I/O i PCM; obie próbki oraz instrumenty 0/1 | Domyślny profil i pełny dispatcher, szerszy korpus i odkrywanie podutworów |
| D8 / D15 | Składniki powyższych zestawów | Do 16 obszarów; MD1 odczytuje półbajty i wystawia poziomy/zapisy DAC | Czasowanie i miks całych utworów; ewentualny samodzielny odsłuch |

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

## Następne etapy (stan 2026-12-11)

1. Rozszerzyć dowody warstwy sterowania o dalsze warianty playerów i ustalić
   automatyczne długości oraz subsongi; podstawowe komendy patternów,
   sterowanie MPT 2.4 i jawna polityka skończonego końca już działają.
2. Domknąć porównania całych MPT/MPD i niestandardowych driverów. Instrumenty,
   modulacja, działania, uporządkowane i czasowane zapisy, POKEY/integrator
   oraz publiczny profil MPT/MPD już działają; pozostają automatyczne długości,
   pętle i szerszy odbiór nagrań.
3. Związać prywatny instrukcyjny MD1 i automatyczny profil PLAY z domyślnym
   ładowaniem/harmonogramem całego utworu. Planowanie mapy i kanonizacja
   obrazów oraz właściciel wejść z reset/seek już działają prywatnie; pozostaje
   rekonstrukcja pamięci gościa i domyślny profil. Odtwarzanie dwóch głosów MD2 ma
   oddzielne natywne komponenty; wymaga pełnej integracji. Nie zastępować
   brakujących banków ani brakujących odczytów pamięci ciszą/zerami.
4. Rozszerzyć publiczny adapter MPT/MPD o pełną politykę podutworów/pętli,
   a MD1/MD2 o publiczny adapter. MD1 ma prywatną własność par wejść i liniowy
   seek/reset dla jawnego profilu; MD2 wymaga analogicznej integracji.
   Rozpoznawanie musi uwzględnić brak niezawodnego rozróżnienia wariantów
   w samych danych.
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

## Zegar ciągłej pętli samplera MD1

Poniższy pierwszy etap używał przybliżonej granicy WSYNC. Korekta RDY
z 2026-12-10, opisana na końcu dokumentu, zastępuje tę fazę i aktualizuje
punkty po zapisach WSYNC; okresy D8/D15 pozostają takie same.

Po wypchnięciu `8de63ec` dodano `atari8_mpt_md1_clock.h/.c`. Komponent
planuje znaczniki cykli dla nieprzerwanej pętli J7 oryginalnego MPT 2.4,
rozpoczynanej świeżo po wyzwoleniu próbki. D8 zachowuje dwa zapisy WSYNC
na półbajt, D15 zastępuje pierwszy trzema NOP. Zapis AUDC przypada pięć
cykli po granicy linii; odstępy wynoszą odpowiednio 228 i 114 cykli zegara
głównego. Nie podstawia się za to idealnych częstotliwości 8/15 kHz.

Pierwszy zapis uwzględnia instrukcje inicjalizacji pętli i fazę wejścia
w linię. WSYNC czeka do **ściśle następnej** granicy, również gdy zapis
wypada na samej granicy. `finish_cycle` obejmuje po ostatnim zapisie
aktualizację wskaźnika i RTS; dla nieaktywnej próbki obejmuje krótki powrót
bez zapisów. Zwracany `cycle` to granica zakończenia cyklu zapisu do DAC,
zgodna z obserwatorem magistrali, nie moment początku instrukcji STA.

`clock_open` dostaje aktualny strumień i granicę przed pierwszą instrukcją
J7; nie dolicza sztucznego kosztu hostowego JSR. Aktywna próbka musi być
świeżo wyzwolona, przed górnym półbajtem. `clock_next` przesuwa zegar
**i ten sam strumień** atomowo, zwracając zapis z czasem. Zmiana strumienia
poza zegarem daje błąd; po nowym wyzwoleniu, anulowaniu lub interwencji
muzyki trzeba jawnie ustawić zegar ponownie. Niedokończona pętla po
przerwaniu wymaga osobnego modelu. EOF i błędy nie zmieniają wyjścia ani
stanu; przed otwarciem sprawdzany jest overflow całej serii i powrotu.

Zakres jest celowo konkretny: ciągłe J7 bez przerwań, dodatkowych zatrzymań
DMA/odświeżania i czasu wykonania PLAY. To pierwszy natywny zegar samplera,
nie harmonogram całego MD1. Nowy komponent nie zapisuje jeszcze wspólnego
POKEY, nie generuje PCM i nie zmienia istniejących jąder. Następny etap
musi umieścić wywołania muzyki pomiędzy zapisami próbki oraz zachować fazę
pętli i układu dźwiękowego.

Test własny obejmuje 1400832 znaczniki zapisów: wszystkie 114 faz wejścia,
D8/D15, cztery kanały, próbki jedno-/dwustronicowe, granice stron, EOF,
niedozwolone wznowienie, zmianę strumienia i overflow blisko UINT64_MAX.
Rozszerzony oracle przesuwa oryginalny CPU do zadanej fazy, wywołuje J7
i porównuje każdy cykl zapisu oraz czas powrotu RTS z nowym zegarem.
Wszystkie fazy są pokryte w obu wariantach: 1024 serie i 442368 zapisów
DAC. Jest to zgodność z oryginalnym kodem uruchomionym na maszynie Sauti,
bez niezależnego dowodu dokładności CPU/WSYNC ani zgodności sprzętowej.

Walidacja zegara: bramki natywna i PORTABLE=1 przechodzą ASan/UBSan
z wykrywaniem wycieków. Oracle nowego zegara przeszedł na ścieżce natywnej,
łącznie z czasem powrotu po każdej z 1024 serii. `barymag.d15` daje dodatkowo
64 serie i 65536 zgodnych cykli zapisów, również przez wielostronicowe
próbki. Kontrole pełnego PLAY nadal przechodzą w 68 syntetycznych
wywołaniach, lecz tam próbki są opróżniane między callbackami i nie ma
natywnego modelu przerwań. Nie zmieniono istniejącego kodu NASM ani
wspólnego rdzenia; połączenie zegara samplera z muzyką i ciągłym PCM
pozostaje następnym etapem.

## PCM pojedynczej próbki MD1

`atari8_mpt_md1_pcm.h/.c` łączy nowy zegar pętli J7 ze wspólnym POKEY
oraz integratorem PCM. Wymaga modułu MD1 i banku D8/D15; surowa nuta
wybiera próbkę, a kanał adres DAC. To natywny odsłuch jednej próbki,
bez wykonywania CPU i bez alokacji, jeszcze nie dekoder całego utworu.
Pozostałe kanały zaczynają wyzerowane i nie grają instrumentów muzycznych.

Otwieranie zaczyna świeżą pętlę od cyklu 0. Podczas każdego cyklu renderer
integruje dotychczasowy poziom dźwięku, przesuwa POKEY, a dopiero na końcu
cyklu stosuje zaplanowany zapis DAC. Dzięki temu granica zmiany poziomu
odpowiada oryginalnej magistrali. Próbki PCM są mono (drugi element ramki
zerowy), 8000..192000 Hz, z liniową sumą cyfrowych poziomów i opcjonalnym
wspólnym filtrem DC. NTSC korzysta z dokładnego zegara 1789772,5 Hz.
Nie dodaje się wyrównywania maksymalnej głośności pojedynczego kanału ani
własnej krzywej analogowej.

Długość jest liczbą pełnych ramek PCM przez czas powrotu z J7, z dokładnym
ułamkiem zegara. Końcowy niepełny fragment nie jest dopełniany ciszą.
Ostatni poprawny odczyt doprowadza stan układu i integratora do końca
pętli, bez dopisania zerowania/fade. Bardzo krótki nieaktywny przebieg,
który nie daje żadnej pełnej ramki, jest dokończony przy otwieraniu. EOF
nie zmienia stanu ani bufora. `seek` odtwarza dokładnie od czystego początku,
także wstecz i po EOF; błędne otwarcie, seek lub odczyt jest transakcyjny.
Stan strumienia zawiera wstępnie pobrany przyszły zapis, więc jego kursor
nie opisuje momentu zastosowania zapisu w sprzęcie; do tego służy `cycle`.

Test własny obejmuje 96 przypadków PAL/NTSC, D8/D15, 8/44,1/48/192 kHz,
filtr DC włączony/wyłączony, różne kanały oraz próbki jedno-/dwustronicowe.
Porównuje PCM ze skalarnym śladem poziomów volume-only (344564 ramki
w przebiegach aktywnych; są też puste sloty), końcowy
stan integratora, zatrzaśnięty DAC, replay/seek/reset, błędne wejścia i
wycofanie odczytu po błędzie kolejki zdarzeń.

Nowy oracle wykonuje oryginalny sampler od J7 na jednakowo wyzerowanym
POKEY/integratorze, porównuje każdą ramkę PCM z nowym rendererem i cały
końcowy stan dźwiękowy. 96 przypadków daje 344572 identyczne ramki PCM
(razem z krótkimi pustymi przebiegami). Jest to dowód poprawnego połączenia
natywnego zegara i odczytu danych z używanym modelem dźwięku; CPU, POKEY
oraz integrator po stronie oryginału nadal pochodzą z Sauti. Nie jest to
niezależna walidacja analogowego brzmienia Atari.

Odsłuch dostępny jest przez wewnętrzne `open`/`next`/`seek`. Nie rejestruje
publicznego kodeka ani nie zmienia `maktabasauti_decoder_open`. Pełny utwór
nadal potrzebuje zegara wywołań muzyki, przerwań pętli próbek i miksu
z pozostałymi instrumentami. Istniejące jądra ASM i wspólny rdzeń nie
zostały zmienione; wykorzystano je w nowym komponencie.

Walidacja odsłuchu: bramki natywna i PORTABLE=1 przechodzą ASan/UBSan
z wykrywaniem wycieków. Oracle PCM uruchomiono na ścieżce natywnej;
lokalny `barymag.d15` daje dodatkowo 4740 identycznych ramek PCM pierwszej
próbki przy PAL/48 kHz z filtrem DC, z identycznym stanem końcowym.
Dotychczasowe kontrole strumienia, zegara i syntetycznych callbacków MD1
również przechodzą. Nie powtarzano starego oracle 602 przypadków sterowania,
którego kod wykonawczy nie zmienił się w tym kroku.

## Wstrzymanie i wznowienie MD1 na wejściu J7

Zegar samplera udostępnia teraz `clock_boundary` i `clock_resume`.
Po dolnym półbajcie, jeśli próbka trwa, można zaplanować dojście do J7
po aktualizacji wskaźnika. Dla zwykłego bajtu jest to 5 cykli po zapisie,
a na granicy strony 18. Ostatni bajt nie tworzy takiego punktu: pętla
kończy się powrotem. Zapytanie po samym górnym półbajcie jest odrzucane.
To rzeczywisty punkt programu, nie umowne przesunięcie muzyki do dowolnej
najbliższej ramki audio.

Wywołujący dochodzi do tej granicy, wykonuje muzykę z zachowaniem rejestrów
CPU i przekazuje nowy czas wejścia do J7. `resume` wiąże zegar z aktualnym
strumieniem: może on kontynuować tę samą próbkę, zaczynać nową po nucie
instrumentu 31 lub zakończyć się po anulowaniu. Kontynuacja zachowuje
pozycję bajtu i korzysta z krótszej ścieżki J7 (bez LDY #0/INC CZYSMP),
zamiast powtarzać inicjalizację nowej próbki. Pierwszy zapis po wznowieniu
ponownie wynika z fazy WSYNC. Długość reszty i overflow są sprawdzane przed
zmianą zegara. Zbyt wczesny czas wejścia i punkt po górnym półbajcie nie
zmieniają stanu; zwykłe `open` nadal wymaga świeżego wyzwolenia.

Własny test obejmuje 912 przypadków: wszystkie 114 faz nowego wejścia,
D8/D15, pozycje 1/255/256/511 w dwustronicowej próbce, 467400 zapisów
pozostałych ogonów, ponowne wyzwolenie, anulowanie, EOF i błędy czasów.
Dotychczasowe testy ciągłego zegara i PCM pojedynczej próbki nadal działają.

Rozszerzony oracle zatrzymuje oryginalny CPU dokładnie przed instrukcją
J7, wykonuje pełne PLAY i przywraca rejestry do miejsca przerwania,
zachowując zmiany w pamięci. Nowy kontroler wykonuje ten sam krok muzyki,
a zegar dostaje czas powrotu zmierzony przez oryginalny CPU. Potem każdy
adres, bajt i cykl DAC jest porównany przy dalszym odczycie. Przypadki
obejmują wznowienie przez granicę strony, zmianę próbki, wybór instrumentu
bez nuty, pusty slot, anulowanie i stop.

Cztery syntetyczne przebiegi dają 68 wywołań muzyki w toku próbki,
30 punktów J7 i 2100 zgodnych zapisów ze znacznikami cykli. Z wcześniejszymi
ciągłymi odczytami jest to 136 wywołań, 1252 zapisy muzyczne i 10292 DAC;
nie miesza się ich z 442368 zapisami pierwotnego nieprzerwanego zegara.
Zestaw barymag.md1+d15 daje dodatkowo 1000 wywołań z interwencjami,
663 punkty J7 i 5902 zgodne zapisy DAC z czasem. Osobny nieprzerwany
przebieg 1000 wywołań nadal przechodzi.

Bramki natywna i PORTABLE=1 przechodzą ASan/UBSan z wykrywaniem wycieków.
Oracle wznowień działa na ścieżce natywnej. Zachowano także 96 przypadków
porównania PCM pojedynczej próbki (344572 ramek). Nie zmieniano istniejących
jąder ASM ani wspólnego rdzenia.

To nie jest jeszcze pełna obsługa IRQ: tylko wejście J7 po pełnym bajcie.
Czas wykonania PLAY jest podany z zewnątrz; sonda nie emuluje tutaj kosztu
sprzętowego wejścia/wyjścia IRQ ani zapisywania rejestrów przez ISR. Brakuje
natywnego modelu długości callbacku, wznowienia w środku instrukcji/pary
półbajtów oraz połączenia wszystkich zdarzeń muzyki i samplera ze wspólnym
ciągłym PCM. API nie kwantyzuje samoczynnie prawdziwych przerwań do tych
punktów. MD2 pozostaje osobnym etapem.

## Wznowienie bezpośrednio po górnym półbajcie MD1

`clock_half_boundary` i `clock_resume_half` dodają drugi konkretny punkt
programu: zaraz po STA górnego półbajtu, przed LDA przygotowującym dolny.
Nie jest on równoważny J7. Rejestry X/Y przerwanej pętli są zachowane,
a muzyka może w tym czasie zmienić adres próbki i właściciela kanału.
Model przyjmuje jawny końcowy rodzaj zmiany: kontynuacja, wyzwolenie lub
anulowanie (wyzwolenie ma pierwszeństwo przed wcześniejszym anulowaniem).

Po powrocie oryginał zawsze wykonuje jeszcze dolny zapis pod **starym
adresem kanału**, nawet po anulowaniu lub jawnym stopie. Kontynuacja
czyta dotychczasowy bajt; wyzwolenie czyta nowy bank pod starym indeksem Y.
Dopiero następne J7 inicjalizuje nową próbkę. Gdy stary Y=255, aktualizacja
wskaźnika przed J7 może od razu zakończyć nową próbkę jednostronicową albo
pominąć pierwszą stronę dłuższej. Nowy zegar zachowuje te efekty, zamiast
bezwarunkowo zaczynać od pierwszego górnego półbajtu.

Po anulowaniu logiczny sampler jest już nieaktywny, ale `remaining` zegara
nadal obejmuje zapis pozostający w toku. `clock_next` emituje go i atomowo
zatwierdza wynikowy stan. Nie wolno kończyć kolejki tylko na podstawie
`sampler.active`. Czas ostatniego powrotu uwzględnia właściwą ścieżkę:
bezpośredni koniec strony/próbki, dojście do nieaktywnego J7 lub dalszy odczyt.
Po przeładowaniu przy Y=255 zegar pamięta oczekującą inicjalizację nowej
próbki także wtedy, gdy kolejna interwencja nastąpi przed J7. Test ustawia
wrażliwe fazy WSYNC w obu trybach, aby różnica siedmiu cykli nie została
przypadkowo zamaskowana przez oczekiwanie do linii.

Wyzwolenie pustego slotu ustawia adres odczytu na zero. Dolny zapis może
wtedy czytać zerową stronę RAM pod starym Y, a nie dane banku. Takiej
wartości nie da się ustalić wyłącznie z pliku próbki. API wymaga jawnego
bajtu `unmapped_byte`; bez niego daje UNSUPPORTED i nie zmienia zegara.
Sonda dostarcza rzeczywistą wartość RAM oryginalnego CPU. Produkcyjny
harmonogram będzie potrzebował odpowiedniego stanu/callbacku pamięci;
nie podstawia się arbitralnego zera.

5700 przypadków własnych obejmuje wszystkie 114 faz wznowienia, D8/D15,
stare pozycje 0/1/254/255/511, kontynuację, anulowanie, nowe próbki jedno-/
dwustronicowe i puste sloty, 1989300 zapisów, zmiany kanału, kolejny punkt
J7, błędne czasy i overflow. Błędy pozostawiają zegar/strumień bez zmian.

Oracle wykonuje PLAY przy zachowaniu A/X/Y/P i wraca do tego samego
miejsca po górnym STA. Oprócz poprzednich J7 testuje wyłącznie takie punkty
oraz przebiegi mieszane, w tym świeżą inicjalizację po pominięciu strony.
Dodatkowe przypadki wymuszają nową nutę przy Y=255 i osiągają jawny stop,
sprawdzając zapis pozostający w toku również po stopie.
Syntetycznie sprawdzono 356 wywołań muzyki, 3276 zapisów muzycznych,
20628 DAC; 288 wywołań odbywa się w przebiegach z interwencjami. Zawierają
68 wznowień po górnym STA i 68 zgodnych zapisów pozostających w toku.
Wszystkie 12436 zapisy DAC z interwencji zgadzają się także w cyklach.

Rzeczywisty barymag.md1+d15 przechodzi cztery przebiegi po 1000 wywołań:
ciągły, J7, po górnym STA i mieszany. W przebiegach z interwencjami jest
3000 wywołań, 986 wznowień po górnym STA i 986 zapisów pozostających w toku;
łącznie 17044 zapisy DAC mają zgodne wartości i cykle. Bramka natywna
oraz PORTABLE=1 przechodzą ASan/UBSan z wykrywaniem wycieków. Pozostają
też zgodne poprzednie testy ciągłego zegara i 96 kontroli PCM próbki.
Istniejące jądra ASM i wspólny rdzeń nie zmieniły się.

Na tym etapie nie były modelowane dowolne miejsca IRQ; kolejny punkt
po LDA dolnego bajtu opisano poniżej.
Czas PLAY i koszt ISR wciąż są dostarczane z zewnątrz; ciągły natywny
harmonogram utworu, wszystkie fazy przerwań i PCM całego utworu wymagają
dalszej pracy. Nowy model nie kwantyzuje rzeczywistych IRQ do wygodnych
punktów i nie deklaruje zgodności analogowego sprzętu.

### MD1: wznowienie po dolnym LDA

`clock_loaded_boundary` wskazuje punkt pięć cykli po górnym STA,
bezpośrednio po odczycie bajtu przez dolne LDA. `clock_resume_loaded`
zachowuje A/X/Y: po wyzwoleniu innej próbki lub pustego slotu zapisuje
jeszcze stary bajt na starym kanale. Dopiero dalszy przebieg używa zmienionego
wskaźnika. Dla pustego slotu nie potrzeba tu `unmapped_byte`: odczyt odbył
się przed wywołaniem muzyki. Bajty banku muszą pozostać niezmienne.
Przejścia wskaźnika, pominięcie strony przy Y=255 oraz oczekująca świeża
inicjalizacja J7 są wspólne z punktem po STA. Przed pierwszym WSYNC pozostaje
6 cykli dla D8 albo 12 dla D15; model uwzględnia to przy ponownym fazowaniu.

Test półbajtów sprawdza teraz oba punkty: 11400 przypadków i 3978600 zapisów,
wszystkie fazy, pięć starych pozycji i pięć działań. Sonda oryginalnego
playera wznawia również po dolnym LDA, zachowując rzeczywisty rejestr A.
To trzeci obsługiwany punkt; dowolne miejsca IRQ, natywny czas PLAY/ISR
oraz PCM całego utworu pozostają do wykonania. Wspólny rdzeń i istniejące
jądra ASM nie zmieniły się.

Porównanie syntetyczne przechodzi 466 wywołań muzyki / 4288 zapisów
muzycznych / 25808 DAC, w tym 40 wznowień po dolnym LDA. Łącznie 17616
zapisów DAC w przebiegach z interwencjami zgadza się wartością i cyklem.
Rzeczywisty barymag.md1+d15 przechodzi pięć przebiegów po 1000 wywołań;
nowy przebieg obejmuje 657 wznowień po LDA. W czterech przebiegach
z interwencjami zgadza się 22936 zapisów DAC. Bramki natywna i PORTABLE=1
przechodzą ASan/UBSan z wykrywaniem wycieków, w tym wcześniejsze testy PCM próbki.

### MD1: wznowienie po przygotowaniu bajtu DAC

`clock_prepared_boundary` / `clock_resume_prepared` dodają czwarty punkt:
po dolnym `ORA #$10`, przed `K15H2Z` (STA WSYNC dla D8, trzy NOP dla D15).
Od górnego STA minęło siedem cykli. A zawiera gotowy bajt DAC, więc zmiana
próbki ani kanału nie zmienia zapisu pozostającego w toku. Obowiązuje
zachowanie A/X/Y/P i niezmienny bank. Przejścia wskaźnika i świeżego J7 są
wspólne z punktem po LDA, lecz przed pierwszym WSYNC pozostają cztery cykle
D8 albo dziesięć D15. Zegar nie dodaje już kosztu wykonanej instrukcji ORA.

Test półbajtów obejmuje teraz trzy miejsca instrukcji, wszystkie 114 faz,
D8/D15, pięć pozycji i pięć działań: 17100 przypadków / 5967900 zapisów.
Sonda wykonuje oryginalny PLAY przy zachowaniu rejestrów i wraca dokładnie
do K15H2Z; osobny przebieg obejmuje też barymag.md1+d15. To nadal wybrane
punkty instrukcji, bez natywnego kosztu PLAY/ISR i bez PCM całego utworu.

Walidacja: natywna i PORTABLE=1 bramka przechodzą ASan/UBSan z kontrolą
wycieków. Oracle syntetyczny: 576 wywołań muzyki, 5300 zapisów muzycznych,
30988 DAC; 22796 zapisów w przebiegach z interwencjami zgadza się wartością
i cyklem, w tym 40 wznowień po ORA. Rzeczywisty barymag przechodzi sześć
przebiegów po 1000 wywołań, w tym 657 wznowień po ORA. Pięć przebiegów
z interwencjami potwierdza 28828 czasowanych zapisów DAC. Ciągły zegar
samplera oraz wcześniejsze 96 kontroli PCM próbki również pozostają zgodne.
Istniejące jądra ASM i wspólny rdzeń nie zostały zmienione.

### MD1: punkty po WSYNC i zapis poza fazą scanline

`clock_sync_boundary` / `clock_resume_sync` obsługują dwa kolejne punkty:
`AFTER_PATCH` (po pierwszym WSYNC D8 albo po trzech NOP D15) oraz
`BEFORE_DAC` (po drugim WSYNC, tuż przed STA AUDC,X). Pierwszy pozostawia
jeszcze jedno oczekiwanie WSYNC; drugi emituje zapis dokładnie pięć cykli po
podanym czasie powrotu. Nie powtarza oczekiwania zakończonego przed muzyką.
Nadal obowiązuje zachowanie A/X/Y/P i niezmienny bank próbek.

Przy powrocie po drugim WSYNC zapis może mieć dowolną fazę scanline.
Dlatego zegar wylicza osobno kolejny górny półbajt z czasu wejścia do J7,
uwzględniając Y=255, zmieniony wskaźnik i świeżą inicjalizację nowej próbki.
Dalsze zapisy wracają do siatki WSYNC; nie dodaje się bezwarunkowo stałego
okresu do tego jednego opóźnionego zapisu. Koniec strumienia jest sprawdzany
przed zatwierdzeniem całego wznowienia, również pod kątem overflow.

Test półbajtów obejmuje teraz pięć punktów, D8/D15, wszystkie 114 faz,
pięć pozycji i pięć działań: 28500 przypadków / 9946500 zapisów.
Sonda oryginalnego playera wraca dokładnie przed drugim STA WSYNC lub przed
STA DAC, zachowując rejestry po PLAY. Dowolne przerwania podczas oczekiwania
WSYNC, pozostałe miejsca instrukcji, koszt natywnego PLAY/ISR i PCM całego
utworu pozostają do wykonania. Wspólny rdzeń i istniejące jądra ASM są bez zmian.

Walidacja WSYNC przechodzi w bramkach natywnej i PORTABLE=1 z ASan/UBSan
oraz kontrolą wycieków. Oracle syntetyczny: 796 wywołań muzyki / 7324 zapisy
muzyczne / 41348 DAC; 33156 zapisów w przebiegach z interwencjami zgadza
się wartością i cyklem. Nowe punkty mają po 40 wznowień. Rzeczywisty
barymag przechodzi osiem przebiegów po 1000 wywołań; oba nowe punkty mają
po 657 wznowień. Siedem przebiegów z interwencjami potwierdza 40612 zapisów
DAC wraz z czasem. Poprzednie testy ciągłego zegara i 96 kontroli PCM próbki
również przechodzą. Jest to zgodność z oryginalnym kodem uruchomionym na
modelu CPU/POKEY Sauti, bez deklaracji analogowej zgodności sprzętu.

### MD1: wznowienie po dolnym STA, przed aktualizacją wskaźnika

`clock_byte_boundary` wskazuje moment po rzeczywistym dolnym STA DAC,
jeszcze przed INY i ewentualnym zwiększeniem strony wskaźnika.
`clock_resume_byte` wykonuje w modelu oczekujący koniec iteracji i zatwierdza
zegar **oraz strumień razem**, bez dodatkowego zapisu DAC. Zachowuje się
A/X/Y/P i podaje końcową akcję kontrolera. API nie przyjmuje dolnego zapisu
przejściowego wygenerowanego przez inne wznowienie półbajtu.

Przy starym Y=255 zwiększany jest wskaźnik po callbacku, więc nowa próbka
jednostronicowa może zakończyć się bez odczytu, a dwustronicowa zacznie od
strony drugiej. Jeżeli CZY nadal oznacza świeży start, następne J7 wykona
LDY/INC mimo już przesuniętego wskaźnika. Anulowanie lub pusty slot nie
powodują tu dodatkowego DAC. Czas powrotu po końcu strony, anulowaniu i
pustym slocie jest liczony od nowego miejsca (27/18/31 cykli).

Punkt obejmuje również ostatni bajt: logiczny strumień ma już EOF, ale
oryginalny CZYSMP nie został jeszcze wyzerowany. Kontroler wybiera akcje
według właściciela kanału, więc wcześniejszy logiczny EOF nie pomija nuty
ani anulowania. Sonda sprawdza tę konkretną różnicę stanu, zamiast wymagać
przedwczesnego wyzerowania fizycznej flagi. Zegar pozostawia w toku koniec
iteracji i może przyjąć nową nutę przed RTS.

Własny test: 4560 przypadków / 1400832 dalsze zapisy, D8/D15, wszystkie
114 faz, pozycje po bajtach 1/255/256/512, kontynuacja, anulowanie, nowe
próbki jedno-/dwustronicowe i puste sloty, błędna akcja/czas oraz overflow.
Błędy nie zmieniają zegara ani strumienia. Pozostałe fazy IRQ, koszt
PLAY/ISR, wznowienia po przejściowym dolnym zapisie i PCM utworu pozostają
do wykonania. Istniejące jądra ASM i wspólny rdzeń nie zmieniły się.

Walidacja przechodzi w bramkach natywnej i PORTABLE=1 z ASan/UBSan oraz
kontrolą wycieków. Oracle syntetyczny: 906 wywołań muzyki / 8336 zapisów
muzycznych / 46528 DAC, w tym 40 wznowień po dolnym STA; 38336 zapisów DAC
w przebiegach z interwencjami zgadza się wartością i cyklem. Rzeczywisty
barymag przechodzi dziewięć przebiegów po 1000 wywołań, w tym 657 wznowień
w nowym punkcie. Osiem przebiegów z interwencjami potwierdza 46504 zapisy
DAC wraz z czasem. Poprzednie testy zegara, półbajtów i PCM próbki również
przechodzą. Oracle korzysta z oryginalnego kodu na modelu CPU/POKEY Sauti;
nie jest to deklaracja analogowej zgodności ze sprzętem.

### MD2: pierwszy rdzeń toru melodycznego K6

Nowy prywatny `atari8_mpt_md2_melody` obsługuje MD2+D8. Nie jest silnikiem
utworu: dostaje jawnie numer instrumentu (slot `instrument&15`), 16-bitowy
przyrost adresu w jednostkach 1/256 bajtu oraz bieżącą 16-bajtową mapę DAC.
Przyrost częstotliwości i mapa głośności nie są zgadywane. Oryginał wyznacza
je w sterowaniu nutą i głośnością; tę integrację pozostawiono na kolejny etap.

K6 dodaje przyrost przed odczytem. Bit 7 części ułamkowej wybiera górny
lub dolny półbajt. Przekroczenie strony końcowej zeruje przyrost, ale ten
jeden wynik to surowy numer strony końcowej w A, bez odczytu próbki i mapy
DAC. Nie jest to EOF ani dopisane zerowanie. Następne wywołania czytają
zamrożony adres, który może już leżeć w kolejnej próbce banku. Dlatego
odczyt sprawdza cały bank, a brakujący bajt pamięci gościa wymaga jawnego
`external_byte`. Bez niego zwracane jest UNSUPPORTED, bez zmiany stanu.
Pusty slot ustawia adres zero i przyrost zero, zamiast wymyślać ciszę.
Open jest neutralny i wymaga wyzwolenia; nie udaje inicjalizacji drivera.

Własny test obejmuje 589824 kombinacje: wszystkie 65536 przyrostów, trzy
pozycje i trzy fazy ułamkowe, granice stron, zamrożenie i odczyt następnej
próbki, puste sloty, jawny RAM i transakcyjne błędy. Opcjonalny oracle
wykonuje oryginalny K6 i porównuje A, adres, ułamek i wyzerowany przyrost.
Używa 60 przyrostów z oryginalnych tablic i ośmiu dodatkowych wartości,
32 instrumentów i trzech jawnych map DAC. Oryginalny player i muzyka są
poza repozytorium. Uruchomienie: `MPT_MD2_REFERENCE_DIR=/sciezka/do/playera make test-atari8-mpt` (katalog zawiera mpt.obx i mpt.labels).

Pozostają: tor perkusyjny, inicjalizacja i automatyczne sterowanie MD2,
wyznaczanie przyrostu i mapy DAC, zegar pętli K2..K5, interwencje muzyki,
miks i PCM oraz adapter publiczny. Wynik K6 nie jest jeszcze czasowanym
zapisem $D205. Istniejące jądra ASM i wspólny rdzeń POKEY/PCM bez zmian.

Walidacja: bramki natywna i PORTABLE=1 przechodzą ASan/UBSan z wykrywaniem
wycieków. Oracle dwóch własnych banków daje po 6528 przypadków: 944472
wywołania K6 / 792 zatrzymania oraz 6093504 / 6336. Rzeczywista para
spirit1.md2+d8 daje 6528 przypadków / 7503570 zgodnych wywołań / 2106
zatrzymań. To ręczne wyzwolenia toru na banku rzeczywistej pary, bez
wykonywania sekwencji utworu. Każdy przebieg jest ograniczony do 8192
wywołań; bardzo wolne przyrosty przy długiej próbce nie muszą w nim dojść
do końca. Osobny test fazowy sprawdza samo przekroczenie strony końcowej.
Wartości wyjściowe i stany są zgodne z oryginalnym kodem na modelu CPU
Sauti; nie jest to dowód zgodności czasowania ani analogowego PCM.

### MD2: tor perkusyjny w parach bajtu

`atari8_mpt_md2_drum` odwzorowuje nieprzerwane pary K2/K4. Niepusty
instrument wybiera slot instrument&15, zeruje niski bajt adresu, ustawia
liczbę stron i włącza zapisy D207. Pusty slot wyłącza zapisy i zeruje
wyłącznie wysoki bajt adresu: stary niski bajt oraz licznik stron zostają.

Para daje najpierw `(packed>>4)|0x10`, a dolny zapis zachowuje cały
`packed|0x10`. W ostatnim bajcie oryginał modyfikuje STA na LDA jeszcze
przed dolnym zapisem, więc ostatni dolny półbajt nie trafia do POKEY.
Model zwraca osobne flagi write_upper/write_lower i nie dopisuje zerowania.
Po wyłączeniu adres i 8-bitowy licznik stron nadal ewoluują, także przez
zawinięcie 64 KiB. Pominięte odczyty RAM/POKEY przy wyłączonych zapisach
nie są symulowane; wartości ramki mają znaczenie tylko dla ustawionych flag.
Open jest neutralny i nie emituje inicjalnego zapisu INIT drivera.

Test własny obejmuje 64 wyzwolenia, 27612 zapisów, koniec próbki, puste
sloty i pełne zawinięcie wyłączonego kursora. Oracle używa rzeczywistych
ND (wyzwolenie) oraz K2..K5, z neutralnym K6 melodycznym. Porównuje zapisy
D207, adres, licznik stron oraz zmodyfikowane opkody. `--drum-only` pomija
już sprawdzoną macierz melodii; w bramce wybiera go MPT_MD2_DRUM_ONLY=1.
Nadal brakuje wspólnego sterowania obu torów, ich cykli VCOUNT/przerwań,
pochodzenia przyrostów/map głośności, miksu PCM i publicznego adaptera.
Nie modeluje się wyzwolenia w połowie pary ani całej maszyny oryginału.

Walidacja perkusji: natywna i PORTABLE=1 bramka MPT przechodzą ASan/UBSan
z wykrywaniem wycieków. Oracle dwóch własnych banków potwierdza 1632 pary /
3068 zapisów / 4 zakończenia oraz 12384 / 24544 / 32. Rzeczywista para
spirit1.md2+d8 daje 19552 pary / 38900 zapisów / 12 zakończeń. Są to ręczne
wyzwolenia toru perkusyjnego, z neutralną melodią; czas ani sekwencja utworu
nie są jeszcze porównywane. Zgodność dotyczy oryginalnego kodu na modelu
CPU/POKEY Sauti, bez deklaracji analogowego brzmienia całego MD2.

### MD2: wspólna nieprzerwana para melodii i perkusji

`atari8_mpt_md2_sampler` łączy istniejące rdzenie w jeden logiczny krok
K2..K5. Wyjściowa lista zawiera do czterech zapisów w kolejności:
D207 górny (jeśli włączony), D205 pierwszego K6, D207 dolny (jeśli nadal
włączony), D205 drugiego K6. Każdy K6 osobno zwiększa ułamkowy adres;
na końcu perkusji pozostają trzy zapisy, po jej wyłączeniu dwa melodyczne.

Oba głosy i cała lista są zatwierdzane razem. Jeżeli dopiero drugi K6
potrzebuje brakującego bajtu RAM, pierwszy odczyt, zatrzymanie melodii,
aktualizacja perkusji i lista zapisów zostają wycofane. Wywołujący dostarcza
jedną mapę DAC dla pary oraz opcjonalne dwa rzeczywiste bajty RAM dla
odczytów poza bankiem. Open nadal jest neutralny; melodia wymaga jawnego
wyzwolenia, także dla pustego slotu. Nie są wykonywane inicjalne zapisy
oryginalnego INIT, callbacki między półbajtami ani czasowanie.

Oracle porównuje teraz pełną kolejność D205/D207 oryginalnego K2..K5
z obiema aktywnymi ścieżkami. Instrumenty wyzwalają rzeczywiste NB i ND;
obserwacje K3/K5 zapisują oba wyniki K6 i ich kursory. Bajty zewnętrzne
pochodzą z rzeczywistego RAM gościa. Macierz obejmuje pierwszy/ostatni
slot, alias instrumentu 16, instrument 31 i cztery wysokości. Każdy
przypadek trwa co najmniej 520 par albo do trzech par po końcu perkusji;
nie każdy wolny ton długiej próbki musi w tym czasie dojść do końca.
Nadal pozostają: automatyczne sterowanie muzyką i głośnością, inicjalizacja,
cykle VCOUNT/przerwań, PCM całego utworu i adapter publiczny.

Walidacja wspólnej pary: dwa własne banki dają po 64 przypadki / 33280 par,
ze zgodnymi 99280 i 115648 uporządkowanymi zapisami. Rzeczywista para
spirit1.md2+d8 daje 64 przypadki / 82192 pary / 311792 zgodne zapisy,
z 25 zatrzymaniami melodii. Porównywane są oba powroty K6, stan perkusji
oraz kolejność i wartości wszystkich D205/D207. Natywna i PORTABLE=1
bramka przechodzą ASan/UBSan z wykrywaniem wycieków. To ręczne wyzwolenia
obu torów na banku, bez sekwencji utworu i bez porównania cykli.

### MD2: sterowanie nutą i głośnością obu torów

Prywatny `atari8_mpt_md2_control` łączy sekwencer ze wspólnym samplerem.
Obsługuje wyzwolenia w kolejności kanał 3, potem 2. Melodia używa końcowej
8-bitowej wysokości po transpozycji do odczytu jawnych tablic przyrostu;
perkusja wybiera wyłącznie instrument&15. Zmiana instrumentu bez nuty
zachowuje kursor. Każdy przetworzony wiersz kanału 2, również FE i zmiana
samej głośności, wybiera mapę DAC według attenuation^15. Pominięty wiersz
nie zmienia mapy. Pierwszy zwykły krok inicjalizuje wiersz DAC 0.

Tablice wysokości i pełna 256-bajtowa tabela DAC są jawnymi danymi drivera.
Brak wymaganej tablicy lub za krótka tablica wycofuje cały krok: sekwencer,
oba głosy, mapę i wyjście. Jawny STOP zachowuje stan próbek i DAC; decyzja
o parze będącej w toku należy do przyszłego harmonogramu. Skończony EOF
zatwierdza tylko metadane końca sekwencji. Nie dodano instrumentów kanałów
0/1, pełnego INIT z bezczynną melodią, zegara, PCM utworu ani publicznego
kodeka. Sampler nadal wymaga jawnego wyzwolenia melodii przed pierwszą parą.

Testy własne sprawdzają nuty, transpozycję, FE, zmianę instrumentu bez nuty,
puste sloty, kontynuację obu kursorów, STOP/EOF i ponowienia po błędzie.
Osobny oracle wykonuje oryginalny PLAY: po 8 wywołań dla dwóch własnych
banków daje po 3 wyzwolenia melodii, 4 perkusji i 6 aktualizacji DAC.
Pierwsze 1000 wywołań spirit1.md2 daje 82 wyzwolenia melodii, 49 perkusji
oraz 83 aktualizacje DAC; kursory, przyrost i mapa zgadzają się z oryginałem.
Ten przebieg ładuje tylko nagłówek banku, ponieważ jego próbki nakładają się
na obszar modułu. Nie wykonuje K2 ani nie porównuje zwykłych instrumentów;
próbki są sprawdzane osobnym oracle par, opisanym powyżej. Nie jest to
porównanie pełnego wykonania utworu ani czasu i PCM.

Cała równoległa bramka pięciu rodzin z ASan/UBSan i kontrolą wycieków
przeszła ponownie z nowym kontrolerem i syntetycznym oracle PLAY.
MPT przeszło także PORTABLE=1; rzeczywisty oracle wykonano osobno.

### MD2: połączenie PLAY z instrumentami POKEY 0/1

Po commicie `69779cc` dodano prywatny `atari8_mpt_md2_player`. Jeden krok
zatwierdza kontroler nut/DAC oraz instrumenty 0/1 i uporządkowaną listę
zapisów razem. Wspólne obliczenia obwiedni, modulacji i działań nadal używają
istniejących jąder NASM; nowy wariant instrumentów pomija przetwarzanie 2/3,
łącznie z ich akcjami, obwiedniami i odczytami RANDOM. Częstotliwości 2/3
pozostają dostępne dla sprzężeń filtrów z 0/1. Obsługiwany jest też parowany
bas z jawną tablicą drivera. Brak danych RANDOM/basu wycofuje również
przygotowane nuty obu próbek i aktualizację DAC.

Normalne wywołanie publikuje SKCTL, cztery AUDF, AUDC0/1 i AUDCTL. Każde
wyzwolenie perkusji, również pustego slotu, poprzedza je zapisem D207=18,
wykrytym przy porównaniu rzeczywistego ND/PLAY. Poza tym AUDC2/3 należą do
samplera. STOP publikuje dziewięć zerowań od D208 w dół, zachowując kursory
próbek; harmonogram musi zakończyć wywoływanie par. Naturalny skończony EOF
nie wykonuje dodatkowego kroku instrumentów ani nie publikuje zapisów.

Rozszerzony oracle porównuje teraz wszystkie zapisy PLAY wraz z kontrolą
próbek. Dwa banki i po trzy własne moduły (bez zwykłych instrumentów,
filtry/bas, RANDOM) dają po 8 wywołań i 69 zgodnych zapisów na przebieg.
Pierwsze 1000 wywołań spirit1.md2 daje 8049 zgodnych uporządkowanych zapisów,
82 wyzwolenia melodii, 49 perkusji i 83 aktualizacje mapy DAC. Dane RANDOM
są obserwowane w rzeczywistych punktach odczytu oryginału, a tablice basu,
przyrostu i DAC pochodzą z jego RAM. Nadal jest to osobne wykonanie PLAY
bez uruchamiania pętli samplera i bez nakładającego się payloadu banku.
Poprzednie ograniczenie oracle dotyczące zwykłych instrumentów już tu nie
obowiązuje; pełny INIT/bezczynna melodia, interwencje w parze, cykle,
miks i PCM całego utworu oraz publiczny adapter pozostają do dodania.

Walidacja nowego etapu: równoległa bramka wszystkich pięciu rodzin przeszła
ASan/UBSan z wykrywaniem wycieków, MPT także PORTABLE=1. Rzeczywisty oracle
PLAY i wcześniejsze oracle par/perkusji również przeszły. Po usunięciu
zdublowanej reguły RMT sprawdzono rozwinięcie bramki przez make -n:
pięć osobnych skryptów bez ostrzeżenia o nadpisaniu reguły.

### MD2: jawne wejście INIC8 i bezczynna melodia

`atari8_mpt_md2_player_init_sampler` modeluje wejście oryginalnego INIC8 do
K2. Zwraca pojedynczy nietaktowany zapis D207=18, ustawia wskaźnik melodii
na jawny adres rezydentnego bajtu RESSMP+1, zeruje przyrost i wyłącza zapisy
perkusji. Zachowuje fazę ułamkową melodii, stronę końcową, kursor/licznik
perkusji i już wybraną mapę DAC. Na świeżym stanie wymaga pełnej jawnej
tablicy DAC i inicjalizuje jej wiersz 0; brak tablicy wycofuje całą operację.
Sekwencer i instrumenty nie wykonują kroku. Adres drivera nie jest zaszyty
w kodzie; odczyty bezczynnej melodii poza bankiem wymagają rzeczywistych
bajtów RAM, tak jak pozostałe odczyty zewnętrzne. Dzięki temu para samplera
może już działać przed pierwszą nutą, bez wymyślania próbki ciszy.

Testy własne obejmują świeży start, ponowne wejście po aktywnej próbce,
zachowanie mapy i fazy, brak RAM z wycofaniem całej pary oraz zawinięcie
wyłączonego kursora perkusji. Oracle wykonuje prawdziwe INIC8 i następujące
po nim pary K2..K5: po 144 warianty / 432 pary / 864 zgodne zapisy D205
na każdym z dwóch własnych banków i na banku spirit1.d8. Warianty łączą
cztery fazy, trzy kursory perkusji, trzy liczniki stron i cztery mapy DAC;
początkowy D207 jest porównywany osobno w każdym wariancie. Oracle PLAY
wykonuje teraz również jawny start natywny; rzeczywiste spirit1.md2 nadal
potwierdza 8049 zapisów w pierwszych 1000 wywołaniach.

Nie jest to pełny INIT modułu ani restart utworu. Operacja nie odtwarza
instrukcji CPU, nie ustawia zegara ani nie obsługuje interwencji wewnątrz
pary. Pętlę samplera i PLAY nadal sprawdzamy osobno; czasowanie, pełne
połączenie obu przebiegów, miks/PCM całego utworu i adapter pozostają otwarte.

Walidacja wejścia samplera: natywna i PORTABLE=1 bramka MPT przeszły
ASan/UBSan z wykrywaniem wycieków. Oracle INIC8 i PLAY przeszedł także
na rzeczywistej parze spirit1.md2+d8. Bez ponawiania niezmienionych bramek
pozostałych rodzin i bez deklaracji kompletnego czasowania MD2.

### Pomiary czasu zapisów PLAY

Opcjonalny oracle sekwencera zapisuje teraz cykle rzeczywistych zapisów
POKEY, sprawdza ich ścisłą kolejność i podaje zakresy czasu pierwszego zapisu
oraz rozpiętości zapisów w wywołaniu. Pomiar zaczyna się przy wejściu do
PLAY przez funkcję hosta, bez kosztu instrukcji JSR. W przebiegu 570
syntetycznych przypadków, 18637 wywołań PLAY i wyłączonego samplera pierwszy
zapis wystąpił po 248–3100 cyklach, a rozpiętość zapisów wyniosła 80–140
cykli. Przypadki obejmują MPT, MPD, MD1 i MD2; nie są pomiarem pełnego
wykonania MD1/MD2 z aktywnym samplerem. Zakresy nie dowodzą zgodności
czasowania natywnego silnika: ten nadal publikuje tylko uporządkowane zapisy.
Potwierdzają natomiast, że czas pierwszego zapisu zależy od przebiegu PLAY i
że stosowanie wszystkich zapisów jednocześnie pomija istotną część modelu.

### MPT/MPD: względne cykle zapisów POKEY

`atari8_mpt_engine_write_offsets` oblicza odstępy od pierwszego zapisu danej
klatki dla niezmienionego kodu playera MPT 2.4, także po jego relokacji.
Normalny przebieg ma dziesięć zapisów; przy połączonym basie uwzględnia
przekroczenia stron 6502 w obu tablicach pod wskazanymi adresami. Adres PLAY
pozwala uwzględnić przekroczenia stron przez skoki warunkowe; STOP ma dziewięć
zapisów w odstępach 10 lub 11 cykli. Funkcja nie wyznacza czasu pierwszego
zapisu względem PLAY; zmodyfikowany kod wymaga osobnego modelu. Względne
czasy nie wystarczają jeszcze do odtwarzania PCM.

Oracle oryginalnego playera potwierdził wartości, kolejność i względne cykle
1402839 zapisów w 140284 wywołaniach silnika MPT/MPD, w 606 przypadkach
obejmujących także przekroczenia stron obu tablic basu. Osobno 1000 wywołań
rzeczywistego Komar.mpt zgodziło się dla 10000 zapisów. Bramka MPT przeszła
ASan/UBSan bez LeakSanitizera, który w tym środowisku nie działa pod ptrace.

Po relokacji oryginalnego kodu pod $05C2 i $05EB powtórzono pełny oracle:
po 606 przypadków, 140284 wywołania silnika i 1402839 zgodnych czasowanych
zapisów dla każdego położenia. Sprawdzono także Komar.mpt, przekroczenie
stron obu tablic basu i STOP z odstępem 11 cykli. To dowód odstępów między
zapisami, bez czasu pierwszego zapisu i bez PCM całego utworu.

### MD2: czas wykonania melodii K6 (2026-12-10)

Wewnętrzna funkcja `atari8_mpt_md2_melody_next_timed` wykonuje istniejący
krok melodii i zwraca liczbę cykli jego oryginalnej procedury K6, łącznie
z RTS, bez kosztu JSR wywołującego. Uwzględnia przeniesienie przyrostu
adresu, koniec próbki, wybór półbajtu oraz przekroczenia stron przez trzy
skoki warunkowe i indeksowaną tablicę DAC. Wywołujący podaje rzeczywisty
adres K6 i tablicy. Model dotyczy niezmienionego układu MPT 2.4, binarnej
arytmetyki, Y=0 i dostępów RAM bez IRQ, DMA oraz stanów oczekiwania.
Kod C jedynie dobiera sumę cykli do istniejącego kroku; nie przepisywano
jąder obliczeniowych ani dotychczasowego asemblera. Brak nowych alokacji.
Stan, wynik kroku i licznik cykli są publikowane dopiero po powodzeniu.

Test natywny obejmuje 24576 układów adresu kodu/tablicy DAC i dróg wykonania,
z porównaniem stanu i wartości do dotychczasowego kroku oraz atomową odmową.
Opcjonalny oracle porównał czas wykonania 7037976 wywołań oryginalnego K6
na dwóch własnych bankach. Osobna macierz przenosi 49 bajtów oryginalnego
kodu w RAM gościa i poprawia jego dwa samomodyfikujące adresy: łącznie
6144 zgodne przebiegi dla wszystkich 256 faz położenia kodu, obu półbajtów,
przeniesienia, zatrzymania i przekroczenia strony tablicy DAC. Bajtów
playera nie zapisano w repozytorium. Krótszą macierz można uruchomić jako:

```sh
build/mpt-regression/md2-melody-reference /ścieżka/mpt.obx /ścieżka/mpt.labels --timing-pages-only
```

To czas samego K6, nie chwila zapisu D205 ani zegar całej pary. Nadal trzeba
połączyć go z instrukcjami K2..K5, oczekiwaniem na VCOUNT, wywołaniami PLAY,
przerwaniami, pełnym INIT i rendererem PCM całego utworu. Nie deklarujemy
jeszcze kompletnego MD2 ani zgodności analogowego dźwięku.

Walidacja etapu 2026-12-10: `make -j5 test-atari8-pokey-formats` — PASS
pod ASan/UBSan z wykrywaniem wycieków dla RMT, SAP, LZSS POKEY, VGM POKEY
i MPT. Osobna bramka z `MPT_MD2_REFERENCE_DIR` potwierdziła cykle K6,
a krótszy oracle sprawdził wszystkie fazy relokacji. Macierz natywna K6
i `git diff --check` także przechodzą. Nie jest to dowód PCM całego MD2.

### MD2: nieprzerwana czasowana para K2..K5 (2026-12-10)

`atari8_mpt_md2_sampler_next_timed` łączy istniejące kroki melodii i perkusji
z modelem K6 oraz pętlami CPX VCOUNT/BEQ. Zwraca kompletną parę wartości,
bezwzględne cykle zakończenia zapisów D205/D207 i cykl następnego wejścia K2
albo końca RTS. Tryb repeat odpowiada niezerowemu TYPSMP; nie zeruje stanu
próbek pomiędzy parami. Wywołujący podaje początek pary na globalnej osi
ANTIC, PAL/NTSC, adres K2, K6 i aktualnej tablicy DAC. Zachowany jest
odczyt VCOUNT na końcu cyklu magistrali oraz koszt skoków przez strony.
Wygaszenie ostatniej strony perkusji wyłącza dolny STA przed jego wykonaniem.
Wyłączone zapisy stają się LDA z takim samym kosztem, a kursor nadal rośnie.

Długość oczekiwania na zmianę VCOUNT jest ograniczona liczbą iteracji jednej
zmiany licznika (228 cykli), niezależnie od długości utworu. Arytmetyka
cykli jest sprawdzana bez zawijania uint64_t. Stan i wszystkie wyniki są
zatwierdzane razem po powodzeniu; brak drugiego odczytu RAM albo przepełnienie
nie konsumuje żadnej części pary. Zwykły i czasowany interfejs współdzielą
wykonanie próbki, bez powielonego kroku ani nowych alokacji. Logika
harmonogramu jest w C; istniejących jąder NASM nie przepisywano.

Test natywny obejmuje 1824 pary: wszystkie 228 faz, PAL/NTSC, zwykły krok,
przekroczenie strony perkusji, końcowy bajt i wyłączony tor. Porównuje stan
oraz wartości ze zwykłym krokiem, kolejność i granice czasów oraz atomowe
odmowy przy braku RAM i przepełnieniu. Oracle oryginalnego kodu porównał
133120 kolejnych par na dwóch własnych bankach w PAL i NTSC: 429856 zgodnych
wartości i cykli zapisów. W co drugiej parze sprawdzany jest powrót do K2,
w pozostałych RTS, z porównaniem czasu końca wykonania.

Dodatkowo oracle przenosi w RAM gościa 121 bajtów oryginalnej pętli i K6,
relokując JSR, adresy samomodyfikacji i tablicę DAC. Przechodzi 16384 pary:
wszystkie 256 faz położenia kodu, PAL/NTSC, cztery fazy wejścia (w tym
koniec klatki), oba sposoby powrotu, koniec strony/próbki oraz wyłączona
perkusja. Porównywane są czasy i wartości każdego zapisu, końcowy cykl
oraz kursory. Kod playera nie jest przechowywany w repozytorium. Polecenia:

```sh
MPT_MD2_REFERENCE_DIR=/ścieżka MPT_MD2_PAIR_TIMING_ONLY=1 make test-atari8-mpt
# Po zbudowaniu oracle:
build/mpt-regression/md2-melody-reference /ścieżka/mpt.obx /ścieżka/mpt.labels --pair-timing-only
```

Założenia: oryginalny układ MPT 2.4, binarna arytmetyka, Y=0, stała mapa
DAC i brak IRQ, DMA, PLAY lub modyfikacji RAM w środku pary. Diagnostyczna
macierz ustawia fazę licznika master_cycles przed wykonaniem, nie dowodzi
faz analogowego POKEY. To model czasu pary, nadal bez pełnego INIT utworu,
interwencji wewnątrz pary, integracji PLAY z samplerem ani PCM całego MD2.

Walidacja czasowanej pary: natywna i `PORTABLE=1` bramka
`make test-atari8-mpt` — PASS pod ASan/UBSan z wykrywaniem wycieków.
Osobny oracle oryginalnego kodu także przeszedł pod sanitizerami.
`sh -n tests/run_atari8_mpt_tests.sh` i `git diff --check` bez błędów.
Wspólny CPU/POKEY/PCM i pozostałe cztery rodziny nie były zmieniane;
ich ostatnia pełna wspólna bramka jest opisana przy poprzednim etapie.

### MD2: PLAY pomiędzy połowami pary (2026-12-10)

Nowe `atari8_mpt_md2_sampler_begin` kończy się bezpośrednio po pierwszym
STA D205, przed kolejnym LDX VCOUNT. Wykonuje pierwszy krok melodii, lecz
zachowuje kursor i licznik stron perkusji: oryginalny kod zwiększa je
dopiero po drugim odczycie bajtu. Zwrócona granica zawiera czas oraz
identyfikację modułu, banku, położenia K2/K6 i zegara.

`atari8_mpt_md2_sampler_resume` zaczyna od tej granicy albo późniejszego
czasu podanego przez wywołującego. Odczytuje aktualny bajt perkusji, zwiększa
jej kursor i wykonuje drugi krok aktualnej melodii z aktualną mapą DAC.
Pozwala zatem wywołać kontroler PLAY pomiędzy połowami: nowa nuta, pusty
instrument, zmiana samej głośności lub STOP dotyczą dalszych instrukcji,
a pierwsze wyemitowane zapisy pozostają przeszłością. Można zmienić adres
mapy DAC i wybór powrotu do K2/RTS. Moduł/bank, K2/K6 i PAL/NTSC muszą
pozostać zgodne, a czas nie może poprzedzać granicy.

Każda połowa zatwierdza stan i wyniki razem. Błąd wznowienia nie konsumuje
granicy; brak RAM można uzupełnić i ponowić. Sukces zużywa granicę, więc
powtórne wznowienie jest odrzucane. Dotychczasowy pełny czasowany krok
korzysta z begin/resume na stanie roboczym i nadal wycofuje całą parę przy
błędzie drugiej połowy. Nie dodano buforów ani alokacji, nie przenoszono
istniejącego kodu C do asemblera.

Macierz natywna ma 384 interwencje: PAL/NTSC, cztery fazy, zachowanie lub
ponowne wyzwolenie melodii, podmianę/pusty slot/wyłączony tor perkusji,
zmienioną mapę DAC i cztery opóźnienia do 1140 cykli. Sprawdza brak
przedwczesnego zwiększenia kursora perkusji, wartości względem zwykłych
kroków, granice czasów, atomowe odmowy zbyt wczesnego wejścia/przepełnienia,
ponowienie brakującego RAM i jednokrotne zużycie granicy.

Oracle wykonuje oryginalny player aż do granicy, rzeczywiste PLAY, a potem
resztę pary. A/X/Y/P są zachowane przez diagnostycznego wywołującego wokół
PLAY, zaś faktyczny czas jego wykonania zwiększa oś cykli. Na dwóch własnych
bankach i trzech modułach sterowania dla PAL/NTSC potwierdzono 96 interwencji
oraz 336 zgodnych czasowanych zapisów samplera, z normalnymi zapisami PLAY
sprawdzanymi osobno. Obejmuje nuty, perkusję, wiersze głośności, puste
instrumenty i STOP. Polecenie dodatkowego przebiegu:

```sh
MPT_MD2_REFERENCE_DIR=/ścieżka MPT_MD2_HALF_PLAY_ONLY=1 make test-atari8-mpt
# Oracle po zbudowaniu:
build/mpt-regression/md2-melody-reference /ścieżka/mpt.obx /ścieżka/mpt.labels --half-play-only
```

Granica jest jedna, ściśle określona instrukcjami. Nie obsługuje jeszcze
interwencji wewnątrz K6, przed pierwszym zapisem D205 ani pozostałych faz
pętli. Kod nie wyznacza chwili IRQ ani jego prologu/epilogu, nie gwarantuje
zgodności modyfikowanych playerów i nie odtwarza jeszcze całego MD2 jako PCM.
Odwołania wyłączonej perkusji do zewnętrznego RAM/urządzeń zachowują
ograniczenia poprzedniego modelu. Pełny INIT i integracja zegara PLAY z
samplerem pozostają do wykonania.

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

### MD2: renderowanie czasowanych zapisów do PCM (2026-12-10)

Nowy wewnętrzny `atari8_mpt_pcm` łączy natywne czasowane zdarzenia MPT/MD2
ze wspólnym POKEY i integratorem. Przyjmuje do 16 uporządkowanych zdarzeń
na porcję, a zapis jest stosowany po wskazanym cyklu magistrali. Porcja
może obejmować połowę/parę samplera, zapisy PLAY albo pustą przerwę.
Ułamkowa faza, pole integracji, historia blokady DC i stan chipu przechodzą
między porcjami bez zerowania, dopełniania końca lub sztucznej ciszy.
To komponent renderujący, bez samodzielnego wyznaczania chwil PLAY/IRQ.

Otwarcie udostępnia czysty mono POKEY w PAL/dokładnym NTSC (1789772,5 Hz),
8–192 kHz, opcjonalną blokadę DC i wspólną nieliniową krzywą. Seed kopiuje
już zainicjalizowany stan chipu/integratora z dowolnej granicy czasowej.
Kolejka kopiuje zdarzenia, sprawdza ich porządek, adresy i zakres czasu oraz
przepełnienia pozycji PCM przed publikacją. Brak alokacji, I/O i kodu CPU.
Logika kolejki jest w C; istniejących jąder NASM nie przepisywano.

EOF z odczytu oznacza wyczerpanie danej porcji, nie koniec utworu. Może
zawierać prefiks PCM. Ostatni odczyt porcji doprowadza zegar do jej granicy,
również po wydaniu ostatniej pełnej próbki. Częściowa próbka zostaje w
integratorze dla kolejnej porcji; jej stan nie jest doliczany jako pełna
ramka PCM. Zapisy przy bieżącym cyklu są stosowane przed następnym feed.

Nowa bramka łączy natywne 520 kolejnych par MD2 na konfigurację z tym
rendererem. 32 konfiguracje (cztery częstotliwości, PAL/NTSC, DC i model
mieszania) dają 311024 próbki zgodne z osobnym skalarnym przebiegiem cykli.
Obejmuje koniec melodii z surowym DAC, późniejsze zamrożone odczyty,
koniec perkusji, różne rozmiary bufora oraz ułamkowe granice porcji.
Testy kolejki sprawdzają zdarzenie w cyklu 0, puste przerwy, stan seed,
zerowy odczyt, błędne kolejki/pojemności oraz atomową odmowę przepełnienia.

Oracle wykonujący oryginalny player porównuje teraz również PCM ze zdarzeń
natywnego samplera. Dla par sprawdza wszystkie próbki i końcowy stan POKEY
oraz integratora: 272411 ramek przy 8000 Hz i 1501657 przy 44100 Hz na dwóch
własnych bankach w PAL/NTSC. Dla PLAY pomiędzy połowami porównano dodatkowo
700 ramek przy 8000 Hz i 16704 przy 192000 Hz. Czasy zapisów samplera są
wyznaczane natywnie; czasy normalnych zapisów PLAY w tym sprawdzeniu pochodzą
z obserwacji oryginalnego CPU. Nie dowodzi to natywnej predykcji czasów PLAY.

```sh
make test-atari8-mpt
PORTABLE=1 make test-atari8-mpt
MPT_MD2_REFERENCE_DIR=/ścieżka MPT_MD2_PAIR_TIMING_ONLY=1 MPT_MD2_PCM_RATE=44100 make test-atari8-mpt
MPT_MD2_REFERENCE_DIR=/ścieżka MPT_MD2_HALF_PLAY_ONLY=1 MPT_MD2_PCM_RATE=192000 make test-atari8-mpt
```

Oba warianty bramki i dodatkowe oracles przeszły ASan/UBSan z wykrywaniem
wycieków. Składnia skryptu i git diff --check bez błędów. Porównanie dotyczy
wykonania oryginalnego kodu pod modelem Sauti, nie fizycznego DAC Atari ani
niezależnego modelu analogowego. Nadal brakuje pełnego INIT, harmonogramu
PLAY/IRQ i obsługi wszystkich miejsc przerwania samplera, a także adaptera
publicznego i odtwarzania całych utworów tej rodziny.

## Korekta WSYNC/RDY w MD1 i maszynie SAP (2026-12-10)

Wspólna maszyna nie wykonuje już całego oczekiwania wewnątrz zapisu WSYNC.
Zachowuje okna RDY dla obu zapisów RMW i wstrzymuje późniejszy odczyt CPU.
Wzorzec to rozdział 4.9 [Altirra Hardware Reference Manual](https://virtualdub.org/downloads/Altirra%20Hardware%20Reference%20Manual.pdf).
Test zewnętrzny AcidSAP potwierdza sześć wyników RANDOM w 228 kombinacjach
PAL/NTSC i fazy wejścia; uruchamiana jest sekcja pomiarowa, bez ekranu i OS.
Nie jest to zaliczenie całego Acid800 ani pomiar analogowego dźwięku.

Natywny zegar MD1 jest dostosowany do tego zachowania: zapisy AUDC kończą
się w fazie 109 linii, zamiast dawnej fazy 5. Odstępy nadal wynoszą
228/114 cykli. AFTER_PATCH D8 i BEFORE_DAC są teraz punktami po instrukcji
zapisu, w których RDY może nadal oczekiwać. Zegar zachowuje to okno przy
krótkiej interwencji; BEFORE_DAC nie oznacza bezwarunkowo entry+5. Osobny
test pokrywa powrót bez opóźnienia oraz po jednym cyklu. Reset, seek i EOF
odsłuchu próbki wynikają z poprawionego czasu i pozostają deterministyczne.

Oracle oryginalnego playera sprawdza ponownie 1024 serie / 442368
czasowanych zapisów, 96 przypadków PCM oraz wszystkie wcześniejsze punkty
interwencji J7, półbajtu, LDA, ORA, WSYNC i dolnego STA. Na bazowym położeniu
playera daje 344542 identyczne próbki PCM i zgodny końcowy stan dźwięku.
Natywna macierz odsłuchu ma 344534 próbki (96 konfiguracji).
To kontrola samplera, nie PCM pełnego utworu ani kompletny zegar IRQ.
Odświeżanie nadal ma przybliżoną obsługę zapisów CPU; DMA obrazu,
powtarzane skutki uboczne odczytu podczas RDY i pełne NMI pozostają otwarte.

Odtworzenie zewnętrznych kontroli (pliki referencyjne spoza repozytorium):

```sh
ACIDSAP_WSYNC_FILE=/path/to/AcidSAP/standalone/antic_wsync.sap make test-atari8-sap
MPT_MD1_REFERENCE_DIR=/path/to/player make test-atari8-mpt
PORTABLE=1 MPT_MD1_REFERENCE_DIR=/path/to/relocated-player make test-atari8-mpt
```

Katalog playera musi zawierać mpt.obx oraz mpt.labels. Sonda AcidSAP oczekuje
układu kodu z lokalnego wydania Acid800: pomiar $200D..2075 oraz wyniki
$C8..CD; sprawdza wejście i zatrzymuje się przed makrami raportującymi.

Walidacja: po zmianie maszyny pełna bramka pięciu rodzin z opcjonalnym
AcidSAP przeszła ASan/UBSan i wykrywanie wycieków. Następnie bramka MPT
po dostosowaniu natywnego MD1 przeszła z bazowym playerem; PORTABLE=1
przeszło także po relokacji playera pod $05EB, z identycznymi licznikami
oryginalnego oracle. Nowe krótkie wznowienia również przeszły. Składnia
skryptu i git diff --check bez błędów.

## Faza VCOUNT wspólna dla SAP i MD2 (2026-12-10)

Maszyna SAP oraz natywny sampler MD2 korzystają teraz z jednego prywatnego
atari8_antic_vcount. Argumentem jest fizyczny slot magistrali; wywołania
z granicy zakończenia LDX/CPX odejmują jeden cykl. Nowa wartość licznika
jest widoczna od h=111, trzy cykle przed kolejną linią. Na ostatniej linii
ramki h=111 zwraca jednorazowo 156 PAL / 131 NTSC, a h=112 już zero.
Wcześniejszy model dzielenia czasu przez 228 pomijał oba zachowania.
Reguła pochodzi z rozdziału 4.10
[Altirra Hardware Reference Manual](https://www.atari800xl.eu/docs/reference/altirra-hardware-reference-manual.pdf).
Obliczenie najpierw redukuje czas modulo ramki, bez przepełnienia uint64_t.

Test maszyny odczytuje wszystkie 16 luster VCOUNT przez dwa pełne przebiegi
PAL i NTSC: 130872 rzeczywiste odczyty callbacku magistrali. Osobny wzorzec
przedziałów 228-cyklowych oraz kontrola wielkich timestampów sprawdzają
fazę i zawijanie. Zewnętrzny AcidSAP potwierdza cztery wartości w środku
ramki i dwie przy rollover dla 228 faz wejścia PAL/NTSC. Sekcje $200A..2043
i $20DF..2113 są wykonywane bez zmiany instrukcji, z pominięciem wyłącznie
inicjalizacji ekranu/OS i makr raportujących. Stary kod z commita c96deef1
odtwarza błąd już w pierwszym przypadku: d2=02 zamiast oczekiwanego 03.
Nie jest to tylko test zgodności nowej implementacji z własnym wzorcem.

Natywna macierz par MD2 obejmuje teraz 1904 przypadki: pełne 228 faz oraz
10 kolejnych wejść przy końcu ramki. Rozszerzony oracle przenosi oryginalną
pętlę we wszystkie 256 faz położenia kodu i sprawdza dodatkowe początki
wokół wczesnego przejścia oraz jednocyklowej wartości końca ramki. Zmiana
wpływa na momenty DAC i PCM, bez zmiany wartości próbek ani kroku nuty.
Macierz natywnego renderera potwierdza 311012 próbek w 32 konfiguracjach.
Pełny INIT/IRQ, harmonogram PLAY i PCM całych utworów nadal wymagają pracy.

Opcjonalny oracle sprzętowy jest dostępny przez:

```sh
ACIDSAP_VCOUNT_FILE=/path/to/AcidSAP/standalone/antic_vcount.sap make test-atari8-sap
MPT_MD2_REFERENCE_DIR=/path/to/player MPT_MD2_PAIR_TIMING_ONLY=1 make test-atari8-mpt
```

Pliki referencyjne pozostają poza repozytorium. Obsługa DMA obrazu,
pełnych przerwań ANTIC i różnic analogowych nie wynika z tej kontroli.

Walidacja fazy VCOUNT: pełna bramka pięciu rodzin z obiema sondami AcidSAP
i oryginalnym MD2 — PASS pod ASan/UBSan z wykrywaniem wycieków. Rozszerzony
oracle par potwierdził 40960 relokowanych przypadków na dwóch bankach oraz
272413 identycznych próbek PCM przy 8 kHz. Osobny test PLAY pomiędzy
połówkami potwierdził 16704 próbki przy 192 kHz i końcowy stan POKEY/PCM.
PORTABLE=1 z playerem pod $05C2 potwierdził ponownie 40960 przypadków i
272405 próbek przy 8 kHz; inna liczba wynika z położenia kodu i czasu
wykonania. PCM porównywano osobno w każdym położeniu, nie między nimi.
Czasy zapisów PLAY nadal pochodzą z obserwatora CPU, nie z natywnej predykcji.
Składnia skryptu i git diff --check bez błędów.

## Połączenie silnika MPT/MPD z PCM (2026-12-10)

Prywatny atari8_mpt_engine_pcm_step łączy krok sekwencera, instrumentów
i obwiedni z kolejką atari8_mpt_pcm. Natywnie oblicza względne cykle
wszystkich dziesięciu zapisów zwykłego PLAY albo dziewięciu zerowań STOP.
Uwzględnia położenie PLAY i tablic parowanego basu. Silnik i kolejka są
zatwierdzane razem; odmowa kolejki, przepełnienie lub brak danych RANDOM
nie konsumują nuty. Najpierw należy opróżnić poprzednią kolejkę. Jawny
STOP zachowuje kolejność i odstępy; skończony koniec ścieżki publikuje tylko
metadane końca bez dodatkowego wyciszania i bez przesunięcia instrumentów.
Odczyt PCM zachowuje historię fazy, częściową próbkę i DC między kolejkami.

To nie jest jeszcze autonomiczny odtwarzacz utworu. Wywołujący nadal podaje
bezwzględny czas pierwszego zapisu, koniec interwału, kod-layout PLAY,
tablice basu i bajty RANDOM właściwe ich chwilom odczytu. Nowa funkcja nie
wykonuje INIT ani nie przewiduje czasu od wejścia PLAY do pierwszego STA,
przerwań lub odczytów RANDOM. Nie należy wszystkich zapisów przesuwać na
początek ramki ani traktować tego jawnego czasu jako ukończonego zegara.
Następny brak to predykcja całego wykonania PLAY i źródła RANDOM oraz
inicjalizacja i publiczny adapter. MD1/MD2 pozostają oddzielnymi torami.

Test natywny obejmuje 24 kombinacje MPT/MPD, PAL/dokładnego NTSC,
8/44,1/192 kHz i miksu liniowego/nieliniowego, odczyt po jednej próbce,
uporządkowany STOP, EOF i transakcyjne ponawianie. Osobno sprawdza
skończony koniec ścieżki bez zmiany kolejki ani obwiedni.
Oracle oryginalnego MPT 2.4 porównuje także PCM i pełny końcowy stan
POKEY/integratora po każdym wywołaniu MPT/MPD. Czas pierwszego zapisu oraz
RANDOM pochodzą z obserwacji CPU, a dalsze czasy i wartości z silnika Sauti.
To porównanie oryginalnego programu wykonywanego na maszynie Sauti,
nie niezależny model analogowy ani sprzętowy pomiar pełnego utworu.

Samodzielną kontrolę tylko sekwencera/PCM (bez powtarzania oracle sampli)
uruchamia MPT_SEQUENCE_REFERENCE_DIR. Dotychczasowe MPT_REFERENCE_DIR
nadal wybiera wszystkie oracles. Sonda obsługuje MPT_ENGINE_PCM_RATE,
MPT_ENGINE_PCM_NTSC=1 i MPT_ENGINE_PCM_GRID=1. Ta ostatnia opcja dodaje
przerwy do granic interwałów 312/156 linii, zachowując obie historie PCM.
Nie modeluje opóźnień VBI/IRQ. Zewnętrzny player i muzyka nie są pakowane
z repozytorium; używane są oryginalny player i własne wygenerowane moduły.

Odtworzenie kontroli silnika/PCM:

```sh
MPT_SEQUENCE_REFERENCE_DIR=/path/to/player make test-atari8-mpt
python3 tests/probe_atari8_mpt_engine_pcm_grid.py build/mpt-regression/reference /path/to/player/mpt.obx /path/to/player/mpt.labels
```

Bramka natywna z oryginalnym playerem potwierdziła 606 przypadków
sterowania/instrumentów, w tym 304 przypadki MPT/MPD, 140284 wywołania
połączonego silnika i 715972 identyczne próbki PCM przy 8 kHz.
Macierz odstępów ramkowych obejmuje 12 konfiguracji i 768 wywołań:
MPT/MPD, PAL/dokładny NTSC, 8/44,1/192 kHz i parowany bas. Na bazowym
położeniu oryginalnego playera daje 935677 identycznych próbek PCM.
Obie strony zaczynają z tym samym stanem po INIT; sam INIT jest jeszcze
wykonywany przez CPU i nie stanowi dowodu natywnej inicjalizacji.

Walidacja mostu: bramki MPT natywna i PORTABLE=1 — PASS pod ASan/UBSan
z wykrywaniem wycieków. Wariant przenośny obejmuje także skończony EOF
bez zmiany PCM/obwiedni. Sonda odstępów PCM przeszła na przenośnym
silniku z oryginalnym playerem relokowanym pod $05EB: ponownie 935677
identycznych próbek i zgodne stany w każdej konfiguracji. Składnia skryptów
i git diff --check bez błędów. Wspólne CPU, POKEY, integrator oraz SAP,
RMT, LZSS i VGM/VGZ nie były modyfikowane w tym etapie.

## Natywna dźwiękowa część INIT (2026-12-10)

Prywatny atari8_mpt_init planuje komendy oryginalnego MPT 2.4:
0 (ustawienie modułu), 1 (stop) i 2 (start). Zwraca dziewięć zerowań
D208..D200 z pełnymi czasami oraz koniec wywołania. Nie korzysta z czasu
pierwszego zapisu dostarczonego przez CPU. Model uwzględnia dwa odczyty
tablic dispatch, przeniesienia adresu modułu, indeksowane ładowanie tablic
ścieżek, zerowanie 99 bajtów zmiennych i skoki między stronami. Punktem
odniesienia jest adres INIT z niezmienionego układu oryginalnego playera;
inna struktura drivera wymaga osobnego modelu. Nie dolicza hostowego JSR,
DMA/refresh ani IRQ.

Dla standardowego INIT=$0BCD i modułu=$4000 pierwszy zapis i koniec
wywołania wynoszą odpowiednio: komenda 0 — 1254/1344 cykli, komenda 1 —
1035/1125, komenda 2 — 1041/1165. Czas jest granicą zakończenia cyklu
magistrali. Prywatne init_queue zatwierdza plan i kolejkę renderera razem;
przepełnienie, kolejka w toku lub wejście przed aktualną pozycją nie
zmieniają stanu ani wyjścia. Po opróżnieniu kolejki można wykonać następny
etap inicjalizacji, zachowując POKEY, fazę ułamkową i historię DC.

Zakres jest dźwiękowy. Komponent nie emuluje ani nie modyfikuje RAM playera,
nie dostarcza banku sampli i nie inicjalizuje komend 3..7. Świeży stan
sekwencera i instrumentów MPT/MPD nadal tworzy engine_open, zweryfikowany
na wcześniejszych porównaniach. Pełny INIT samplerów MD1/MD2, predykcja
pierwszego czasu PLAY, RANDOM/IRQ oraz publiczny adapter pozostają otwarte.

Oracle sekwencera/PCM startuje teraz oba tory z czystego stanu. Po testach
tablic częstotliwości ponownie ładuje player/moduł, a tor natywny wykonuje
INIT 0 i 2 przez model dźwiękowy zamiast kopiować stan po oryginalnym CPU.
Dla obu komend porównuje dziewięć zapisów, koniec wywołania i końcowy stan
POKEY/integratora przed pierwszym PLAY. Zastępuje to wcześniejszy seed
z CPU; czas pierwszego zapisu PLAY i RANDOM nadal są jawne.

Osobny oracle przenosi oryginalne 156 bajtów tablic/inicjalizacji w RAM
przez wszystkie 256 faz położenia. Relokuje odwołania wewnętrzne, nie
przepisuje programu. Dziewięć adresów modułu obejmuje obie strony przeniesień
i indeksowane odczyty przez stronę: 6912 porównań z oryginalnym wykonaniem.
Dodatkowe 36 konfiguracji PCM (komendy 0/1/2, PAL/dokładny NTSC,
8/44,1/192 kHz i oba miksy) zaczyna od żywego tonu, a nie od samej ciszy:
1994 identyczne próbki i zgodne końcowe stany. Macierz natywna ma 196608
przypadków fazy/adresu/komendy, kontrole granicy uint64_t i odmowy kolejki.
To porównanie oryginalnego kodu na maszynie Sauti, nie niezależny model
analogowy. Wspólny CPU/POKEY/PCM pozostaje bez zmian.

Odtworzenie:

```sh
MPT_INIT_REFERENCE_DIR=/path/to/player make test-atari8-mpt
MPT_SEQUENCE_REFERENCE_DIR=/path/to/player make test-atari8-mpt
```

Pierwsza zmienna wybiera tylko nowy oracle INIT; druga także szersze
porównanie silnika/PCM. Wymagane są zewnętrzne mpt.obx i mpt.labels,
bez dodawania kodu oryginalnego playera do produkcyjnej biblioteki.

Walidacja natywnego INIT: bramki MPT natywna i PORTABLE=1 — PASS pod
ASan/UBSan z wykrywaniem wycieków. Oracle INIT przeszedł także z playerem
pod $05EB (6912 przypadków oraz 36 konfiguracji PCM). Szersza macierz
606 przypadków sterowania/instrumentów obejmuje 304 przypadki MPT/MPD
od czystego stanu: 715895 zgodnych próbek PCM. Macierz 12 konfiguracji
z interwałami 312/156 linii potwierdza 935675 próbek, zarówno na natywnych
jądrach i bazowym playerze, jak i PORTABLE=1 z playerem pod $05EB.
Różnica względem wcześniejszych liczników PCM wynika z usunięcia fazy
odziedziczonej po diagnostycznych wywołaniach CPU. Wszystkie porównania
wewnątrz danego przebiegu są dokładne. Składnia skryptów i git diff --check
bez błędów; wspólny CPU/POKEY/PCM i pozostałe cztery rodziny nie zmienione.

## Natywny zegar części sterującej PLAY MPT/MPD (2026-12-10)

Prywatny atari8_mpt_control_clock_step łączy istniejący krok sekwencera
z predykcją czasu od wejścia PLAY do początku R5 (przetwarzania instrumentów)
albo wejścia INIC2 przy stopie. Uwzględnia ładowanie pozycji, skoki ścieżek,
liczniki tempa/odstępów, puste patterny, wszystkie klasy poleceń wiersza,
wybór instrumentu i inicjalizację nowej nuty wraz z wywołaniem CZEST.
Pozostawia istniejące jądra NASM jako źródło zmian wartości; warstwa czasu
nie wykonuje ani nie pakuje kodu 6502. Ponownie odczytuje ograniczony
strumień poleceń, aby zliczyć rzeczywiście wybraną drogę sterowania.

Model bierze adres PLAY z niezmienionego układu oryginalnego MPT 2.4
oraz adresy danych z modułu. Rozróżnia koszty pobrań indeksowanych i skoków
przez strony. Nadal zachowuje KANSMP: po INIT wynosi zero i pierwsza
odpowiednia nuta w kanale 0 wykonuje dłuższą gałąź, mimo wyłączonego
samplera. Pominięcie tego stanu prowadziłoby do błędnego czasu sterowania.
Sekwencja, zegar i wynik zatwierdzają się razem. LIMIT, błędne dane i
nieobsługiwane warianty nie konsumują wywołania. Naturalny skończony EOF
aktualizuje tylko dotychczasowe metadane końca, bez nowego przebiegu CPU.

To nie jest jeszcze pełny czas PLAY ani czas pierwszego zapisu POKEY.
Brakuje predykcji części R5..R7 i cyklicznych ticków obwiedni, modulacji,
akcji/RANDOM oraz dalszego powrotu. MD1/MD2 są jawnie nieobsługiwane przez
ten zegar, ponieważ ich parser nut prowadzi do innych ścieżek samplera.
DMA/refresh, wejścia IRQ/NMI i hostowy JSR pozostają poza modelem.
Natywny renderer nadal dostaje jawny czas pierwszego zapisu PLAY.

Podstawa semantyki: oryginalny
[6502/mpt.asx](https://github.com/pfusik/asap/blob/master/6502/mpt.asx)
i jego lokalna niezmieniona kompilacja MPT 2.4. Oracle porównuje przed
wykonaniem instrukcji chwilę dotarcia do R5/INIC2 oraz końcowy KANSMP.
Osobny test API sprawdza zgodność wartości ze zwykłym krokiem, stałe
kontrolne 324 cykle przy pierwszym załadowaniu pozycji i 92 do wejścia
stopu dla standardowego układu, wyczerpanie limitu, odmowy i skończony EOF.

Dodatkowa sonda składa oryginalny player z jedną zmianą ORG we wszystkich
256 fazach strony. Cztery własne moduły obejmują STOP, zmianę instrumentu,
skoki między kanałami oraz dopełniane ścieżki: 1024 przypadki, 13312
wywołań i 3518763 zgodne cykle części sterującej. Tymczasowe źródła,
binarne playery i moduły nie są dodawane do repozytorium. To niezależny
oryginalny program uruchomiony na maszynie Sauti, nie dowód sprzętowego
PCM ani całego harmonogramu odtwarzania.

Odtworzenie:

```sh
MPT_SEQUENCE_REFERENCE_DIR=/path/to/player make test-atari8-mpt
python3 tests/probe_atari8_mpt_control_relocation.py build/mpt-regression/reference /path/to/6502/mpt.asx --xasm /path/to/xasm
```

Sonda wymaga oryginalnego pojedynczego ORG $0500; rozpoznaje go przed
złożeniem kopii. Ten test potwierdza przesunięcia stron w obecnym modelu,
nie zgodność dowolnie zmodyfikowanych driverów.

Walidacja zegara sterowania: bramki MPT natywna i PORTABLE=1 — PASS pod
ASan/UBSan z wykrywaniem wycieków. Szeroki oracle 606 przypadków potwierdza
140284 przewidziane wejścia R5/STOP MPT/MPD, zachowując wcześniejsze 715895
identycznych próbek PCM. Przenośny oracle z playerem pod $05EB obejmuje
574 przypadki (bez dodatkowej puli losowej, po 32 wywołania poza testami
skończonego końca): 9820 przewidzianych wejść i 1600648 zgodnych cykli.
Sonda 256 faz ORG daje identyczny wynik na obu zestawach jąder: 13312
wywołań / 3518763 cykle. Macierz interwałów na wersji przenośnej potwierdza
935675 próbek PCM w 12 konfiguracjach, także po włączeniu asercji czasu
sterowania. Składnia skryptów i git diff --check bez błędów. Wspólne
algorytmy CPU/POKEY/PCM i pozostałe cztery rodziny nie były zmieniane.

## Zegar instrumentów MPT/MPD i odczytów RANDOM (2026-12-10)

Prywatny `atari8_mpt_instrument_clock` przyjmuje stan instrumentów sprzed
wywołania oraz gotową ramkę sterowania. Zwraca czas od wejścia R5 do końca
pierwszego STA SKCTL i względne chwile końca AND RANDOM dla kanałów 3..0.
Zero w harmonogramie RANDOM oznacza brak odczytu. Do przewidzenia czasu
nie potrzebuje wartości RANDOM, tablic basu ani wykonania CPU. Stan wejścia
pozostaje bez zmian; odmowa zachowuje wynik. STOP i MD1/MD2 są jawnie
nieobsługiwane przez ten komponent.

Model obejmuje puste instrumenty, ponowne wyzwolenie nuty, kroki obwiedni,
zanikanie głośności, siedem działań, opóźnienie i osiem trybów modulacji,
transpozycję oraz sprzężenia filtrów. Koszty pobrań indeksowanych i skoków
zależą od rzeczywistych adresów instrumentów, tablic i PLAY. Źródłem
semantyki pozostaje oryginalny MPT 2.4 (`6502/mpt.asx`); stałe adresowe
opisują jego układ, nie przechowują instrukcji playera. Istniejące jądra
NASM lub ich przenośne odpowiedniki wyliczają potrzebny stan nuty/modulacji.
Nowa warstwa zlicza ścieżki sterowania w C; nie przepisuje działających jąder.

Oracle porównuje osobno moment końca każdego AND RANDOM i pierwszego
zapisu POKEY względem R5. Dotychczasowe porównania wartości, kolejności
zapisów i PCM pozostają aktywne. Szeroki przebieg natywny przechodzi 606
przypadków, w tym 140284 wywołania MPT/MPD (zegar instrumentów sprawdzany
na wywołaniach bez STOP), oraz 715895 identycznych ramek PCM. Relokacja
oryginalnego playera przez wszystkie 256 faz strony przechodzi 1024
przypadki / 13312 wywołań z asercjami nowego zegara. Macierz PAL/NTSC,
MPT/MPD i 8/44,1/192 kHz daje 935675 zgodnych ramek PCM. Test kontraktu
obejmuje pusty instrument, cztery uporządkowane odczyty RANDOM we wszystkich
256 fazach, błędne stany, nieobsługiwane tryby i zachowanie wejść/wyniku.

Odtworzenie: polecenia z poprzedniego etapu uruchamiają również nowe
asercje; skrypty odrzucają sondę bez potwierdzenia zegara instrumentów.
Macierz PCM: `python3 tests/probe_atari8_mpt_engine_pcm_grid.py
build/mpt-regression/reference /path/to/mpt.obx /path/to/mpt.labels`.

To nadal nie jest autonomiczny harmonogram utworu. Most PCM otrzymuje
jawny czas pierwszego zapisu i końca interwału, a wartości RANDOM w oracle
pochodzą z maszyny referencyjnej. Pozostaje połączyć oba zegary, ścieżkę
STOP, końcowe zapisy i powrót, pobierać RANDOM z własnego POKEY w
przewidzianych chwilach oraz wdrożyć planowanie INIT/PLAY/IRQ i publiczne API.
Refresh/DMA/IRQ pozostają poza liczeniem cykli tej funkcji. Porównanie
oryginalnego programu na maszynie Sauti nie dowodzi zgodności sprzętowej
POKEY. Wspólny CPU/POKEY/PCM i pozostałe cztery rodziny nie są zmieniane.

Walidacja końcowa: bramki MPT z NASM i PORTABLE=1 przechodzą pod
ASan/UBSan z wykrywaniem wycieków. Przenośny szeroki oracle także obejmuje
606 przypadków i 140284 wywołania MPT/MPD, z playerem pod $05EB:
717716 dokładnie zgodnych ramek PCM. Liczba ramek różni się od bazowego
ORG wskutek kosztów przejść stron; zgodność jest sprawdzana osobno w każdym
przebiegu. Oba zestawy jąder przechodzą relokację 256 faz i macierz PCM
935675 ramek. Końcowy test kontraktu przechodzi na obu zestawach jąder;
kontrola składni skryptów i `git diff --check` bez błędów.

## Natywny PLAY MPT/MPD połączony z PCM (2026-12-10)

Prywatny `atari8_mpt_play_pcm_step` łączy zegary sterowania i instrumentów
z silnikiem oraz kolejką PCM. Przyjmuje czas wejścia do PLAY, oryginalny
układ adresowy, jawne tablice basu i opcjonalny koniec interwału. Nie wymaga
czasu pierwszego zapisu, końca wykonania PLAY ani bajtów RANDOM z zewnątrz.
`interval_end=0` kończy interwał na przewidzianym RTS; jawny koniec musi
obejmować cały PLAY i może dodawać ciszę magistrali przed następnym wejściem.
Również odstęp między opróżnionym audio a wejściem jest renderowany.

Wszystkie odczyty RANDOM następują przed pierwszym zapisem POKEY tego
wywołania. Harmonogram przesuwa kopię własnego rdzenia do końca każdego
AND RANDOM, pobiera bajt i używa go do obliczenia rzeczywistych rejestrów.
Żywy rdzeń i integrator PCM przesuwają się dopiero podczas opróżniania
kolejki. STOP używa tego samego modelu zerowania co INIT, z pominięciem
kosztu dyspozycji polecenia. Końcowe zapisy i RTS są liczone natywnie.
Sekwencja, ukryty stan KANSMP, instrumenty, kolejka i wynik zatwierdzają się
razem; błędy niczego nie konsumują. Skończony EOF może opublikować tylko
metadane granicy sekwencji, bez dodatkowego wywołania i PCM.

Oracle przekazuje wyłącznie czas wejścia i opcjonalny ustalony interwał
312/156 linii. Obserwacje CPU służą tylko asercjom: pierwszego zapisu,
wszystkich czasów i wartości RANDOM, powrotu, wartości/kolejności zapisów,
pełnego stanu POKEY/integratora oraz PCM. Natywny przebieg 606 przypadków
obejmuje 140284 wywołania MPT/MPD i 715895 zgodnych ramek PCM. Relokacja
256 faz strony przechodzi 1024 przypadki / 13312 wywołań, w tym STOP.
Macierz 12 konfiguracji PAL/NTSC, MPT/MPD i 8/44,1/192 kHz daje 935675
identycznych ramek PCM z natywnymi czasami i własnym RANDOM.

Nowy test kontraktu obejmuje 24 konfiguracje (także liniowy/nieliniowy
miks), 204764 ramek PCM, 480 odczytów RANDOM sprawdzonych skalarnie cykl
po cyklu, odstępy przed/po PLAY, porcje PCM 1 i 257 ramek, ponowne otwarcie,
STOP/EOF, limit wywołań, overflow oraz wycofanie całego kroku przy błędzie.
Test nie zastępuje niezależnego oryginalnego programu; uzupełnia oracle
kontrolą kolejki i kontraktu API. Dotychczasowy most z jawnym czasem i
zewnętrznym RANDOM pozostaje dostępny do diagnostyki.

Odtworzenie: bramka `make test-atari8-mpt` uruchamia test kontraktu;
`MPT_SEQUENCE_REFERENCE_DIR=/path/to/player make test-atari8-mpt` dodaje
oracle, a wcześniej opisane skrypty relokacji i macierzy PCM wymagają teraz
potwierdzenia autonomicznego PLAY. Wariant przenośny: `PORTABLE=1`.

Pozostaje automatyczne planowanie całego utworu i dźwiękowego INIT,
refresh/DMA oraz IRQ/ISR, seek/podutwory/długości na poziomie dekodera,
publiczny adapter i pełna integracja samplerów MD1/MD2. Natywny harmonogram
opisuje niezmieniony MPT 2.4 bez kradzieży cykli i przerwań; wynik oracle
na maszynie Sauti nie stanowi dowodu sprzętowej zgodności POKEY/PCM.
Wspólne CPU/POKEY/PCM i pozostałe cztery rodziny pozostają bez zmian.

Walidacja końcowa tego etapu: bramki MPT z NASM i PORTABLE=1 przechodzą
ASan/UBSan z wykrywaniem wycieków. Przenośny szeroki oracle z playerem
pod $05EB także sprawdza 606 przypadków / 140284 wywołania MPT/MPD,
717716 dokładnie zgodnych ramek PCM i skończony EOF przez nowe API.
Oba zestawy jąder przechodzą relokację 256 faz, macierz PCM 935675 ramek
i końcowy test kontraktu z późnym błędem zbyt krótkiego interwału.
Różne liczby ramek między układami kodu wynikają z kosztów stron;
każde porównanie wewnątrz przebiegu jest dokładne. Składnia skryptów
i `git diff --check` bez błędów.

## MPT/MPD: czas magistrali z odświeżaniem ANTIC (2026-12-10)

Natywny harmonogram INIT/PLAY może teraz uwzględniać odświeżanie pamięci
w modelu bez aktywnego obrazu. Nowe jądro NASM x86-64
`sauti_atari8_cpu_clocks` przelicza cykle CPU na czas POKEY, pomijając
sloty 25,29,...,57 każdej linii 114-cyklowej. W linii zostaje 105 slotów
CPU. Obliczenie wybiera ostatni wykonany slot: nie dodaje odświeżania
następującego dopiero po nim, a zerowa liczba cykli nie przesuwa czasu.
Równolegle dostępny jest przenośny wariant C. To nowe jądro arytmetyczne;
nie przepisywano działających jąder instrumentów.

`Atari8MptPlaySchedule.refresh=true` przelicza każdy zapis, koniec AND
RANDOM i RTS od wspólnego początku PLAY. Nie dodaje osobno zaokrąglanych
odstępów. RANDOM nadal pochodzi z własnego POKEY, przesuwanego do
przewidzianego cyklu. STOP używa tego samego zegara. Nowe
`atari8_mpt_init_queue_refresh` obejmuje wszystkie dziewięć zapisów i koniec
INIT 0/1/2. Dawne API surowych cykli pozostają dostępne do diagnostyki.
Błędy i EOF zachowują dotychczasowe zasady zatwierdzania stanu.

Test jądra obejmuje 7671104 przypadki: skalarny przebieg 1..65536 cykli
dla każdej ze 114 faz, porównanie ASM/C oraz 200000 dużych wartości,
łącznie z UINT32_MAX we wszystkich fazach. Sprawdza też liczbę faktycznie
wykonanych slotów CPU i składanie dwóch odcinków czasu. Kontrakt PLAY
obejmuje teraz oba tryby: 48 konfiguracji / 409528 ramek PCM / 960
skalarnie sprawdzonych odczytów RANDOM, porcje 1/257 ramek, ponowne
otwarcie, odstępy, STOP/EOF, błędy interwału i overflow. INIT sprawdza
wycofanie kolejki w obu trybach.

Oracle włącza rzeczywiste odświeżanie w maszynie wykonującej oryginalny
MPT 2.4, nie tylko przesuwa oczekiwane liczby. Porównuje wszystkie zapisy,
RANDOM, czasy powrotu, POKEY, integrator i PCM. 606 przypadków obejmuje
140284 wywołania MPT/MPD: 777161 identycznych ramek PCM na NASM i bazowym
układzie kodu, 779304 na PORTABLE=1 z playerem pod $05EB. Różnice liczby
ramek między układami wynikają z kosztów stron; każde porównanie wewnątrz
przebiegu jest dokładne. INIT przechodzi 6912 relokowanych przypadków,
684 dodatkowe fazy wejścia PAL/NTSC i 36 konfiguracji PCM (2162 ramki).

Oba zestawy jąder przechodzą wszystkie 256 faz ORG: 1024 przypadki /
13312 wywołań / 3819498 cykli części sterującej z odświeżaniem. Macierz
12 konfiguracji PAL/NTSC, MPT/MPD, 8/44,1/192 kHz i jawnych interwałów
312/156 linii daje 935672 zgodne ramki PCM na obu zestawach. Test bez
odświeżania nadal przechodzi 574 przypadki / 9820 wywołań MPT/MPD.

```sh
MPT_ENGINE_PCM_REFRESH=1 MPT_SEQUENCE_REFERENCE_DIR=/path/to/player make test-atari8-mpt
PORTABLE=1 MPT_ENGINE_PCM_REFRESH=1 MPT_SEQUENCE_REFERENCE_DIR=/path/to/player make test-atari8-mpt
MPT_ENGINE_PCM_REFRESH=1 python3 tests/probe_atari8_mpt_control_relocation.py build/mpt-regression/reference /path/to/6502/mpt.asx
MPT_ENGINE_PCM_REFRESH=1 python3 tests/probe_atari8_mpt_engine_pcm_grid.py build/mpt-regression/reference /path/to/mpt.obx /path/to/mpt.labels
```

Są to testy istniejącego modelu odświeżania maszyny Sauti (HALT dla obu
kierunków magistrali), a nie dowód wszystkich faz fizycznego arbitrażu DMA.
Nie modelują obrazu, WSYNC ani IRQ. MD1/MD2 wymagają własnego planowania
samplerów/przerwań. Pozostają automatyczny harmonogram całego utworu,
publiczny adapter, seek/podutwory/długości na jego poziomie i porównania
pełnych nagrań. Nie zmieniono wspólnych CPU/POKEY/PCM ani pozostałych rodzin.

Walidacja końcowa: bramki MPT NASM i PORTABLE=1, oryginalne odświeżane
INIT/PLAY, relokacja 256 faz i macierz PCM — PASS pod ASan/UBSan z kontrolą
wycieków. Końcowe sondy dodatkowo potwierdzają niezerowe postoje odświeżania
rzeczywistej maszyny referencyjnej, a test NASM uwzględnia UINT32_MAX w
każdej fazie. Składnia skryptów i `git diff --check` bez błędów.

## Natywny odtwarzacz całego MPT/MPD (2026-12-10)

Prywatny `atari8_mpt_player` łączy dźwiękowy INIT 0/2, silnik instrumentów,
zegar PLAY z własnym RANDOM i renderer PCM. Nie wykonuje CPU ani nie
przyjmuje obserwowanych czasów lub stanu POKEY od programu referencyjnego.
Konfiguracja jawnie dostarcza profil adresów oryginalnego MPT 2.4, tablice
basu, pozycję startową, limit wywołań, zegar i politykę końca. Obraz modułu
oraz tablice są pożyczone i muszą pozostać niezmienne. Nie ma alokacji.
Istniejące jądra NASM nadal wykonują obliczenia nut, instrumentów i refresh;
nowa warstwa w C zarządza kolejnością wywołań i odczytem.

PCM INIT jest odrzucany z zachowaniem całej fazy sprzętu i integratora.
Pozycja utworu zaczyna się od zera; pierwsze PLAY następuje bezpośrednio po
powrocie INIT 2. Następne wywołania mają stałą siatkę 312/156 linii z modułu
lub jawnie podaną inną liczbę linii. NTSC zmienia zegar POKEY/PCM, ale nie
przestawia automatycznie tej siatki na 262/131. To jawny kontrakt planowania,
nie wykrywanie ustawień historycznego programu odtwarzającego. Zbyt długie
PLAY pomija zajęte terminy i raportuje ich liczbę; wywołania nie nakładają się.

STOP kończy PCM na RTS ostatniego wywołania, bez dodatkowego interwału ciszy.
Polityka TRACK0 kończy na dotychczasowej jawnej granicy sekwencera, bez
wykonania kolejnego PLAY. Pętla w trybie STRICT dochodzi do LIMIT, a nie do
fikcyjnego EOF. Późny błąd może zwrócić poprawny prefiks PCM i pozostaje
zapamiętany do resetu/seeku. Błędne planowanie nie publikuje częściowego
stanu silnika, zegara ani kolejki. Zero pojemności nie zmienia stanu.

Reset ponownie wykonuje INIT. Seek odtwarza od początku dokładnie do ramki
PCM, również do końca; za końcem zwraca OUT_OF_RANGE. Nieudany seek zachowuje
poprzedni odtwarzacz. Nie ma jeszcze przyspieszenia przez checkpointy.
Pozycja startowa jest wybierana jawnie, bez deklaracji automatycznego
wykrywania podutworów, długości lub pętli.

Test obowiązkowy sprawdza 96 konfiguracji i 315647 ramek PCM: oba warianty,
PAL/NTSC, 8/44.1/192 kHz, surowy/odświeżany czas oraz normalną i przeciążoną
siatkę. Porównuje odczyty po 1/113/257 ramek, STOP i skończony koniec,
start od pozycji 1, seek do początku/środka/ostatniej ramki/dokładnego końca,
reset, odmowę seeku za końcem i zapamiętywanie błędu limitu.

Opcjonalny oracle `probe_atari8_mpt_player_reference.py` używa oryginalnego
zewnętrznego MPT 2.4 wykonywanego przez maszynę SAP. Maszyna niezależnie
wykonuje kod INIT/PLAY i wyznacza pominięte terminy; natywny odtwarzacz
otrzymuje tylko konfigurację oraz żądania PCM. Porównywane są próbki PCM,
stan POKEY/integratora, silnika i właściciela kanału, a także PCM po seeku
i resecie. Przypadki obejmują STOP, zmianę instrumentu, RANDOM, połączony bas,
skończoną politykę TRACK0 i inną pozycję startową. Wzorzec wykonania playera
jest niezależny od natywnego sekwencera, lecz używa tego samego POKEY/PCM;
nie dowodzi analogowej zgodności ze sprzętem.

Polecenia odtworzenia:

```sh
MPT_SEQUENCE_REFERENCE_DIR=/path/to/original-player make test-atari8-mpt
PORTABLE=1 MPT_SEQUENCE_REFERENCE_DIR=/path/to/original-player make test-atari8-mpt
python3 tests/probe_atari8_mpt_player_reference.py build/mpt-regression/reference /path/to/mpt.obx /path/to/mpt.labels
```

Pozostają publiczny adapter MaktabaSauti, wybór/dostarczanie profili driverów,
automatyczne podutwory/pętle/długości, pełne rzeczywiste nagrania oraz osobna
integracja INIT/PLAY/samplerów/IRQ MD1 i MD2. Ten odtwarzacz jawnie odrzuca
MD1/MD2. Nie modeluje obrazu, WSYNC ani IRQ. Wspólne CPU/POKEY/PCM i pozostałe
cztery rodziny nie zostały zmienione w tym etapie.

Wynik oracle całego odtwarzacza: 144 przypadki, 1234570 identycznych ramek
PCM i 11004 pominięte terminy przeciążonej siatki. Obejmuje także porównania
PCM/stanu po seeku i resecie. Osobna dotychczasowa bramka oryginalnego
sekwencera nadal przechodzi 606 przypadków / 279501 wywołań, w tym 140284
wywołania połączonego silnika MPT/MPD. Test odtwarzacza dodatkowo sprawdza
atomową odmowę przepełnienia czasu i licznika pominiętych terminów.

Walidacja końcowa: NASM i PORTABLE=1 — PASS pod ASan/UBSan z wykrywaniem
wycieków, zarówno obowiązkowe komponenty/odtwarzacz, jak i oryginalny player
oraz nowa macierz 144 przypadków. Końcowy oracle NASM także sprawdza
seek/reset. Składnia skryptów i `git diff --check` bez błędów. Nie uruchamiano
ponownie wspólnej bramki pięciu rodzin, ponieważ ich wspólny kod nie zmienił się.

## Publiczny adapter MPT/MPD i rzeczywiste pliki (2026-12-10)

`maktabasauti_mpt.c` udostępnia natywny odtwarzacz jako `mpt-experimental`
w domyślnym rejestrze MaktabaSauti. Rozpoznawanie pozostaje jawne:
`params.codec="mpt-experimental"`, `mpt.profile=mpt24`, `mpt.variant=mpt|mpd`
i `mpt.clock=pal|ntsc`. Warianty nie są rozróżniane przez zgadywanie treści.
Adapter kopiuje moduł i opcjonalną parę tablic basu do własnego stanu przez
alokator hosta; odczyt, reset i seek nie alokują. Domyślna ścieżka używa
istniejących pięciu jąder NASM, a PORTABLE odpowiadających jąder C.

Nie dołączono kodu drivera ani jego danych. `mpt.bass_low/high` przyjmują
parę jednakowo długich tablic 1–256 bajtów jako tekst hex. Brak danych
nie zastępuje użytego basu ciszą: właściwy indeks daje wtedy
E_UNSUPPORTED_FEATURE z poprawnym wcześniejszym prefiksem PCM i trwałym
błędem do resetu/udanego seeku. Profile relokowane mają jawne adresy PLAY
oraz obu tablic; domyślne wartości dotyczą oryginalnego MPT 2.4.
Wszystkie opcje i ograniczenia opisuje [API](MAKTABASAUTI_API.md).

PCM jest mono S16, domyślnie 48 kHz, z blokadą DC, liniowym miksem i
headless refresh. Długość na razie UNKNOWN_LENGTH. Działają STOP i jawna
polityka track0, wybór pozycji, reset oraz dokładny seek przez odtwarzanie.
Domyślny limit 30000 wywołań PLAY jest zabezpieczeniem, nie końcem utworu;
LIMIT mapuje na E_UNSUPPORTED_FEATURE. `loop=on` jest jawnie nieobsługiwane.
Domyślny seek jest ograniczony do 600 sekund i można go skonfigurować.

Test adaptera porównuje cały PCM z natywnym odtwarzaczem w 24
konfiguracjach MPT/MPD × PAL/NTSC × 8/44.1/192 kHz × STOP/track0,
łącznie z pozycją startową 1 dla track0. Sprawdza własność modułu/tablic po
zmianie danych wejściowych, błędne opcje, niepełny profil, obie odmowy
alokacji, limit wywołań, limit seeku, końce z prefiksem, seek/reset i
zachowanie błędnych odczytów. Osobna ścieżka przez publiczny host wykonuje
słyszalny fragment i dokładny seek/reset; cel Make sprawdza także domyślny
rejestr całej biblioteki.

Dostępne lokalnie rzeczywiste `Komar.mpt` i `lifetime.mpt` porównano
z oryginalnym MPT 2.4 przez po 20000 wywołań PLAY przy PAL/8000 Hz i
headless refresh. Każdy dał 3208937 identycznych ramek PCM i zgodny końcowy
stan POKEY/integratora oraz wszystkie 200000 uporządkowanych zapisów.
`lifetime.mpt` używa historycznego dopełnienia ścieżek. W tych oknach nie
wystąpił STOP ani skończona granica track0: to ok. 401 sekund na plik,
nie dowód pełnej długości, podutworów ani końca pętli. Kod muzyki/playera
pozostaje poza repozytorium. Nowy skrypt raportuje wyraźnie window-only
w takim przypadku, zamiast uznawać wyczerpanie budżetu za EOF.

Odtworzenie:

```sh
make test-atari8-mpt
make test-maktabasauti-mpt
make PORTABLE=1 OBJDIR=build/mpt-public-portable test-maktabasauti-mpt
# Po zbudowaniu sondy przez MPT_SEQUENCE_REFERENCE_DIR:
python3 tests/probe_atari8_mpt_files_reference.py build/mpt-regression/reference /path/to/mpt.obx /path/to/mpt.labels /path/to/Komar.mpt /path/to/lifetime.mpt
```

Nadal pozostają automatyczne podutwory/pętle/długości, wygodniejsze
zarządzanie pełnymi profilami driverów, dalszy korpus i niezależna weryfikacja
sprzętowa oraz pełna integracja samplerów/INIT/PLAY/IRQ i adapter MD1/MD2.
Ten etap nie zmienia wspólnego CPU, POKEY ani PCM.

Następny punkt integracji samplerów: komenda INIT 3 (`INIC5`) ustawia
wskaźnik banku bez uruchamiania pętli. Komenda 5 (`INIC7`) włącza pętlę MD1,
komenda 6 (`INIC8`) włącza pętlę MD2, a 7 (`INIC9`) ją wyłącza.
Komend 5/6 nie wolno modelować jako zwykłego krótkiego wywołania z RTS:
pozostają w pętli samplera do zmiany trybu. Kolejny etap musi zachować te
przejścia oraz momenty przerwań pomiędzy zapisami DAC/WSYNC, korzystając
z istniejących kontrolerów i zegarów zamiast odtwarzać próbki niezależnie
od muzyki. Źródło: zewnętrzny oryginalny `6502/mpt.asx`, tablice INIADL/H
oraz ścieżki INIC5/7/8/9.

Walidacja końcowa adaptera: 24 konfiguracje i publiczny host — PASS zarówno
z NASM, jak i pięcioma przenośnymi jądrami C. Domyślny rejestr całej biblioteki
przechodzi `test-maktabasauti-mpt` w oddzielnych kompilacjach NASM i PORTABLE,
także z bezwzględnym OBJDIR. Pełna bramka `make -j5 test-atari8-pokey-formats`
przeszła dla RMT, SAP, LZSS POKEY, VGM POKEY i MPT. Wszystko pod ASan/UBSan
z wykrywaniem wycieków. Rzeczywiste okna obu plików przeszły z przenośnymi
jądrami oraz powtarzalnym skryptem z NASM: łącznie 6417874 identyczne ramki
PCM w każdej z tych wersji. Składnia skryptów i `git diff --check` bez błędów.

## Czasowane wejście i wyjście samplerów MD1/MD2 (2026-12-10)

`atari8_mpt_sampler_init_plan/queue` rozszerzają prywatną inicjalizację o
komendy oryginalnego dispatchera INIT: 3 (ustawienie wskaźnika banku),
5 (wejście MD1), 6 (wejście MD2) i 7 (wyłączenie samplera). Nie zmieniają
kontraktu wcześniejszych komend 0/1/2. Oddzielny wynik rozróżnia pełny RTS
od granicy pierwszej instrukcji ciągłej pętli. Komenda 5 kończy plan na J7,
po wykonanym JSR z K1; komenda 6 na K2. Nie symulujemy fikcyjnego powrotu
z pętli ani nie włączamy jej do zwykłego harmonogramu MPT/MPD.

| INIT | Koniec planowanego odcinka | Zapisy POKEY | Surowe cykle przy INIT=$0bcd |
| --- | --- | --- | --- |
| 3 | RTS po ustawieniu wskaźnika banku | Brak | 51 |
| 5, parzyste X (D8) | Pierwsza instrukcja J7 | Brak | 100 |
| 5, nieparzyste X (D15) | Pierwsza instrukcja J7 | Brak | 95 |
| 6 | Pierwsza instrukcja K2 | D207=$18 w cyklu 47 | 77 |
| 7 | RTS po wyłączeniu | Brak | 53 |

Są to czasy od początku INIT, bez hostowego JSR. Relokacja może dodać
cykle indeksowanych odczytów tablic dispatchera i skoku BCC wybierającego
łatę D8/D15. Opcjonalny headless refresh przelicza czas przez istniejące
jądro NASM, osobno dla zapisu i granicy. Kolejka odtwarza cały prefiks PCM,
łącznie z czasem bez zapisów, zachowując istniejące latches i fazę. Nie ma
sztucznego zerowania po ustawieniu banku lub wyłączeniu samplera. Odmowa
przy przepełnieniu, niedokończonej poprzedniej kolejce lub wejściu w
przeszłości nie publikuje częściowych zmian audio ani wyniku.

Plan dotyczy czasu i dźwięku: nie wiąże sam banku, nie zapisuje RAM gościa,
nie zmienia kontrolera i nie wykonuje pętli próbek. Wywołujący musi połączyć
odpowiadającą zmianę stanu kontrolera z tym planem oraz uruchomić istniejący
zegar J7/K2 od uzyskanej granicy. Komenda 4 (odsłuch wskazanej próbki)
pozostaje nieobsługiwana. Pełny utwór MD1/MD2 nadal wymaga harmonogramu
PLAY/IRQ i poprawnych punktów wznowienia samplera; publiczny adapter nadal
obsługuje MPT/MPD.

Test obowiązkowy sprawdza 262144 kombinacje fazy adresu INIT, całego X i
komend, w tym dokładny skraj uint64_t i odmowę przepełnienia. Osobno
sprawdza granice J7/K2/RTS, brak niezamówionego zerowania POKEY, raw/refresh,
ciągłość kolejek i odmowy bez zmiany stanu.

Nowy zewnętrzny oracle wykonuje oryginalny MPT 2.4 od INIT aż do RTS albo
rzeczywistego PC J7/K2. Porównuje czasy, zapisy POKEY, dokładny PCM i cały
końcowy stan POKEY/integratora. Kontroluje też skutki RAM oryginalnego kodu:
wskaźnik banku, tryb, aktywność, właściciela kanału, obie łaty D8/D15,
wskaźnik bezczynnej melodii i wyzerowany przyrost MD2, zachowane ułamki,
końce i kursor perkusji. Obserwacje CPU nie są wejściem natywnego planu.
Bazuje na zewnętrznym playerze i wspólnym rendererze sprzętu Sauti,
nie na niezależnym analogowym wzorcu PCM.

Wyniki: 7768 przypadków oryginalnej inicjalizacji, 6523 zgodne ramki PCM;
relokacja całego playera we wszystkich 256 fazach przez zewnętrzny xasm:
14336 przypadków i 19968 zgodnych ramek PCM. Macierze obejmują PAL/NTSC,
raw/refresh, parzyste/nieparzyste X i 8/44.1/192 kHz. Źródło i kod playera
pozostają poza repozytorium; skrypt relokacji zmienia wyłącznie ORG kopii
oryginału w katalogu tymczasowym.

```sh
MPT_INIT_REFERENCE_DIR=/path/to/original-player make test-atari8-mpt
PORTABLE=1 MPT_INIT_REFERENCE_DIR=/path/to/original-player make test-atari8-mpt
python3 tests/probe_atari8_mpt_sampler_init_relocation.py build/mpt-regression/sampler-init-reference /path/to/6502/mpt.asx
```

Wspólne CPU/POKEY/PCM, publiczne API i pozostałe cztery rodziny pozostają
bez zmian. Następny etap: połączenie planu wejścia z kontrolerem MD2 i
pierwszą parą K2/K6, a dla MD1 z kontrolerem i zegarem J7, następnie pełny
harmonogram muzyki/przerwań.

Walidacja końcowa tego etapu: pełna bramka MPT z oryginalnymi INIT 0/1/2
oraz nowymi 3/5/6/7 — PASS w NASM i PORTABLE pod ASan/UBSan z wykrywaniem
wycieków. Relokacja wszystkich 256 faz także przechodzi w obu wersjach
z tymi samymi 14336 przypadkami / 19968 ramkami. Obowiązkowa bramka obejmuje
również publiczny adapter MPT/MPD, reset/seek/EOF oraz istniejące MD1/MD2.
Składnia skryptów i `git diff --check` bez błędów. Wspólna bramka pięciu
rodzin została wykonana przy poprzednim etapie adaptera; ponieważ wspólny
sprzęt i pozostałe rodziny nie zmieniły się, nie powtarzano jej tutaj.

## MD2: połączenie kontrolera INIT i par z PCM (2026-12-10)

Prywatny `atari8_mpt_md2_pcm` zatwierdza zmianę kontrolera i kolejkę PCM
razem. `pcm_init` łączy natywne INIC8 z czasowanym prefiksem INIT 6:
ustawia bezczynną melodię z przyrostem zero, wyłącza zapisy perkusji,
zachowuje ułamek/końce/kursor i dotychczasową mapę DAC przy ponownym wejściu,
a jednocześnie kolejkuje D207=$18 aż do początku K2. Brak świeżej mapy DAC,
przepełnienie albo zajęta kolejka nie mogą zmienić tylko jednej części stanu.

`pcm_pair` wykonuje istniejący zegar nieprzerwanej pary K2/K6 na kopii
samplera, używa skopiowanego w kontrolerze wiersza DAC i kolejkuje zapisy
D205/D207 do następnego K2 lub RTS. Dopiero powodzenie kolejki publikuje
zmiany obu głosów. Nie posuwa sekwencera ani normalnych instrumentów.
Profil jawnie dostarcza INIT i adres aktualnego wiersza DAC; K2, K6 oraz
adres bajtu bezczynnego wynikają z niezmodyfikowanego układu MPT 2.4.

W przeciwieństwie do ogólnego komponentu samplera most może sam rozwiązać
wyłącznie znany rezydentny bajt $18 pod adresem RESSMP+1 (INIT+$144).
Inne odczyty spoza banku nadal wymagają dokładnych bajtów gościa; nie są
zastępowane tym bajtem ani ciszą. Błąd drugiego odczytu lub przepełnienia
licznika wyjściowego PCM wycofuje całą parę, kolejkę i wynik. Brak alokacji,
CPU, kodu drivera i importu stanu sprzętu.

To połączenie korzysta z **surowego czasu par bez refresh/DMA/IRQ**.
Odświeżane prefiksy INIT są nadal dostępne osobno, lecz nie wolno podłączać
ich do tego nieodświeżanego modelu par jako kompletnego odtwarzacza.
Pełne MD2 wymaga jeszcze wspólnego harmonogramu PLAY/IRQ, interwencji we
wszystkich potrzebnych fazach i odświeżania pętli. Nie dodano publicznego
adaptera MD2, automatycznego końca, resetu ani seeku całego utworu.

Test obowiązkowy: 24 konfiguracje i 259916 ramek PCM. PAL/NTSC,
8/44.1/192 kHz, miks liniowy/nieliniowy, świeże i ponowne wejście. Sprawdza
520 kolejnych par na konfigurację, początkowy idle, późniejsze obie próbki
z banku, końce próbek i zatrzymane kursory, odczyt dokładnych bajtów spoza
banku, porcje 1/17 ramek i odmowy bez częściowej zmiany stanu.

Nowy zewnętrzny oracle rozpoczyna obie ścieżki od czystego sprzętu.
Oryginalny player wykonuje INIT 0/3/2/6, a natywna ścieżka używa własnych
planów i kontrolera. Nie seeduje POKEY/integratora z CPU i nie przekazuje
jego czasów zapisów. Po każdym odcinku porównuje całe PCM i stan sprzętu,
a po 260 kolejnych bezczynnych parach także dokładne zapisy, wskaźniki,
ułamek, wyzerowany przyrost i zawijanie kursora wyłączonej perkusji.
Test ponownego wejścia jawnie ustawia odpowiadające sobie początkowe stany
samplerów/map DAC; nie kopiuje pomiędzy nimi sprzętu ani wyniku odtwarzania.
Wartości map DAC pochodzą z jawnych danych zewnętrznego profilu drivera.

Wynik dla oryginalnego położenia kodu: 96 konfiguracji, 24960 par i 531084
identyczne ramki PCM. Dodatkowo dwa oryginalne playery z ORG $05eb/$05c2:
po 96 konfiguracji / 24960 par, odpowiednio 531084 i 531094 ramek. Różnica
liczby ramek między relokacjami wynika z ich czasów INIT i przekroczeń stron,
a nie tolerancji porównania — w każdej konfiguracji PCM jest identyczne
z jej własnym oryginalnym wykonaniem. Obejmuje cztery fazy startu, PAL/NTSC,
trzy częstotliwości wyjścia, oba miksy i świeże/ponowne wejście.
To wzorzec wykonania playera ze wspólnym POKEY/PCM, nie pomiar analogowy.

```sh
MPT_INIT_REFERENCE_DIR=/path/to/original-player make test-atari8-mpt
PORTABLE=1 MPT_INIT_REFERENCE_DIR=/path/to/original-player make test-atari8-mpt
build/mpt-regression/md2-init-pcm-reference /path/to/relocated/mpt.obx /path/to/relocated/mpt.labels
```

Wspólne CPU/POKEY/PCM i pozostałe cztery rodziny pozostają bez zmian.

Walidacja końcowa: pełna bramka pięciu rodzin RMT/SAP/LZSS/VGM/MPT — PASS;
pełna przenośna bramka MPT z zewnętrznymi oryginalnymi INIT i nowym
oracle INIT→pary MD2 — PASS. Testy obowiązkowe oraz dodatkowe odmowy
brakującego dopiero drugiego odczytu i przepełnienia licznika PCM przeszły
z NASM i C. Końcowy oracle NASM także potwierdza pełną mapę DAC i dwa
relokowane playery. ASan/UBSan z wykrywaniem wycieków bez błędów; składnia
skryptu i `git diff --check` bez błędów. Kod AyoOS nie był zmieniany.

## MD2: odświeżanie pamięci w pętli par i PCM (2026-12-10)

Pary K2/K6, ich podział begin/resume oraz most `atari8_mpt_md2_pcm`
obsługują teraz jawny tryb `refresh`. Przeliczanie odcinków CPU wykonuje
istniejące jądro NASM `sauti_atari8_cpu_clocks` (PORTABLE: odpowiednik C).
Dziewięć postojów na 114 cykli wynika z modelu maszyny bez obrazu,
wspólnego z SAP; nie dodano osobnego przybliżonego zegara dla MD2.

Każdy odcinek CPU dochodzi do rzeczywistej krawędzi odczytu VCOUNT,
następnie warunek pętli jest ponownie sprawdzany. Dotyczy to obu LDX i
wszystkich CPX, zapisów D205/D207, K6 oraz końcowej gałęzi K2/RTS. Nie
rozciągamy gotowej surowej pary. Test znajduje 1904 kontrprzykłady takiej
metody: dodatkowe postoje zmieniają liczbę iteracji oczekiwania na VCOUNT,
więc przeskalowany dawny koniec nie jest końcem prawdziwej odświeżanej pary.

`Atari8MptMd2PairTiming.refresh=false` zachowuje dotychczasowe surowe
czasy. Granica pierwszej połowy zapisuje wybrany tryb; wznowienie nie może
zmienić go w trakcie pary. Most PCM przenosi `profile.refresh` do INIT 6 i
każdej pary. Dzięki temu odświeżane prefiksy inicjalizacji można już połączyć
z odświeżaną pętlą. Pozostają wideo DMA, arbitralne IRQ i pełny automatyczny
harmonogram PLAY oraz końce/seek/reset/publiczny adapter całych MD2.

Obowiązkowa macierz rozszerzona do 3808 przypadków surowych/odświeżanych:
pełne fazy VCOUNT i granice ramki, PAL/NTSC, obie gałęzie końca perkusji,
RTS/powrót do K2, zachowanie stanu i odmowy przepełnienia. Podział pary ma
768 przypadków interwencji; kontroluje też odmowę zmiany trybu refresh bez
częściowego zużycia granicy. Most INIT→pary PCM sprawdza 48 konfiguracji
oraz 519832 ramek, porcje, odczyty banku/idle/pamięci zewnętrznej i odmowy.

Zewnętrzny oracle od czystego startu sprzętu przechodzi 192 konfiguracje,
49920 par i 1063176 identycznych ramek PCM. Obejmuje zarówno surowy, jak
i odświeżany przebieg wszystkich INIT 0/3/2/6 i kolejnych bezczynnych par,
PAL/NTSC, trzy częstotliwości wyjścia, oba miksy i ponowne wejście z
zachowaną mapą DAC oraz ułamkiem. Nie importuje stanu sprzętu z CPU.

Osobna opcja sondy `MPT_MD2_REFRESH=1` włącza odświeżanie rzeczywistej
maszyny oryginalnego playera dla `--pair-timing-only` lub `--half-play-only`.
Każda porównana para/połowa musi faktycznie zawierać postoje refresh.
Przechodzą 133120 par z próbkami (banki 2/16 slotów, oba zegary, nuty,
puste sloty, końce melodii/perkusji, RTS/K2) i 40960 przypadków relokacji
we wszystkich 256 fazach kodu, w tym odczyty przy granicy ramki i tabel DAC.
PCM próbkowych par: 272396 identycznych ramek przy 8 kHz, z pełną zgodnością
końcowego POKEY/integratora. To porównanie wykonania oryginalnego drivera
ze wspólnym modelem dźwięku, nie pomiar sprzętu analogowego.

Test PLAY między połówkami pary również przechodzi w trybie odświeżanym:
rzeczywisty PLAY zmienia nuty/perkusję/DAC, po czym sampler wznawia się z
zachowanymi rejestrami CPU. Moment interwencji i czas PLAY nadal dostarcza
ta sonda; nie jest to jeszcze natywny harmonogram IRQ ani całego utworu.

```sh
MPT_INIT_REFERENCE_DIR=/path/to/player MPT_MD2_REFERENCE_DIR=/path/to/player MPT_MD2_PAIR_TIMING_ONLY=1 MPT_MD2_REFRESH=1 make test-atari8-mpt
PORTABLE=1 MPT_INIT_REFERENCE_DIR=/path/to/player MPT_MD2_REFERENCE_DIR=/path/to/player MPT_MD2_PAIR_TIMING_ONLY=1 MPT_MD2_REFRESH=1 make test-atari8-mpt
MPT_MD2_REFERENCE_DIR=/path/to/player MPT_MD2_HALF_PLAY_ONLY=1 MPT_MD2_REFRESH=1 make test-atari8-mpt
```

Wspólne CPU/POKEY/PCM, publiczny MPT/MPD i pozostałe cztery rodziny pozostają
bez zmian. Zmienione struktury zegara/profilu są prywatne, bez zmiany ABI.

Walidacja końcowa: pełne bramki MPT NASM i PORTABLE z oryginalnymi INIT,
odświeżanym INIT→pary PCM oraz odświeżaną macierzą próbek/relokacji — PASS.
Końcowe sondy z NASM i C sprawdzają też rzeczywiste nowe postoje podczas
obu połówek pary rozdzielonych PLAY: po 724 zgodne ramki PCM przy 8 kHz.
Regresja oryginalnych par bez refresh nadal przechodzi: 133120 par,
40960 relokacji i 272413 zgodnych ramek PCM. Różne liczby ramek między
surowym i odświeżanym przebiegiem są porównywane z odpowiadającym im
oryginalnym wykonaniem, nigdy wzajemnie uznawane za tolerancję.
ASan/UBSan z wykrywaniem wycieków, składnia skryptu i `git diff --check`
bez błędów. Wspólna bramka pięciu rodzin przeszła przy poprzednim etapie;
w tym etapie nie zmieniono wspólnego sprzętu ani SAP/RMT/LZSS/VGM.

## MD2: natywny zegar sterującej części PLAY (2026-12-10)

`atari8_mpt_md2_control_clock_step` przewiduje surowy czas od pierwszej
instrukcji PLAY do R5 (przetwarzania instrumentów) albo INIC2 przy STOP.
Współdzieli istniejący zegar parsera pozycji/wierszy z MPT/MPD, ale modeluje
odrębne ścieżki nut MD2. Kanały 0/1 inicjalizują zwykłe instrumenty;
kanał 2 wykonuje NB i odczyty pitch/banku, a kanał 3 wykonuje ND i zapis
D207=$18. Zapis perkusji występuje **przed R5**: wynik zawiera jego własną
krawędź czasową `drum_write_cycle`, również dla pustego slotu. Zero oznacza
brak tego zapisu, nie zapis w chwili początku PLAY.

Profil pożycza rzeczywisty bank D8 i podaje adresy jego nagłówka oraz obu
tablic pitch. Zawartość tablic pitch nie jest potrzebna do liczenia czasu;
są potrzebne ich adresy i końcowy 8-bitowy indeks nuty. Obecność slotu z
banku wybiera oryginalną gałąź pustego/zapełnionego sampla. Uwzględnione są
przekroczenia stron tablic i skoków, wybór instrumentu w tym samym wierszu,
transpozycja modulo 256, kolejne kanały, część sterowania DAC oraz STOP.
Tryb MD2 zakłada wejście po INIT samplera z właścicielem kanału 2.

Funkcja zmienia wyłącznie kopię sekwencera i publikuje ją po powodzeniu.
Nie wyzwala sampli, nie zmienia map DAC/kursora samplera i nie aplikuje
zapisów do POKEY. Błąd pozostawia stan i wynik bez zmian; skończony EOF może
opublikować wyłącznie metadane końca, bez nowego PLAY. Surowe offsety można
przeliczyć istniejącym zegarem NASM z tej samej chwili wejścia PLAY, osobno
dla R5 i wcześniejszego zapisu perkusji. Nie trzeba importować chwil CPU.

To nie jest jeszcze predykcja pozostałej części PLAY, wejść IRQ, przełączeń
samplera ani automatyczny odtwarzacz całych MD2. Wcześniejszy publiczny
adapter nadal obsługuje MPT/MPD; pełna integracja MD1 pozostaje osobną pracą.

Test obowiązkowy: 524288 porównań z sekwencerem, 262144 wczesne zapisy
perkusji, 196608 nut melodycznych i 65536 STOP. Obejmuje wszystkie 256 faz
adresów kodu, nagłówka banku i tablic oraz wszystkie surowe transpozycje,
limit wywołań, odmowy i EOF, także skończony track0 bez dodatkowej ramki.

Oracle oryginalnego playera sprawdza każdorazowo dojście do rzeczywistego
PC R5/INIC2 i krawędź pierwszego zapisu D207. Działa również podczas
odświeżanego PLAY wstawionego między połówki pary; rzeczywiste postoje
maszyny są kontrolowane. Nie przekazuje czasów obserwowanych CPU do zegara.
Relokacja całego playera we wszystkich 256 fazach oraz przesunięcie nagłówka
banku dały 6144 przypadki / 49152 wywołania / 24576 zapisów perkusji bez
różnic. Macierz obejmuje surowy/odświeżany czas, PAL/NTSC, banki 2/16 slotów,
puste i pełne sloty, zwykłe oraz próbkowe kanały, zmianę głośności i STOP.

Rzeczywisty lokalny `spirit1.md2` z `spirit1.d8` przechodzi 1000 wywołań
odświeżanego oryginalnego PLAY: 82 nuty melodii, 49 nut perkusji i 8049
zgodnych zapisów. Zegar niezależnie przewiduje granicę prefiksu i 49 krawędzi
D207. To kontrola ograniczonego okna sterowania, nie PCM samplera, pełny
utwór, długość ani automatyczne podutwory. Dane i kod playera pozostają
poza repozytorium.

```sh
MPT_SEQUENCE_REFERENCE_DIR=/path/to/player MPT_MD2_REFERENCE_DIR=/path/to/player MPT_MD2_HALF_PLAY_ONLY=1 MPT_MD2_REFRESH=1 make test-atari8-mpt
PORTABLE=1 MPT_INIT_REFERENCE_DIR=/path/to/player MPT_MD2_REFERENCE_DIR=/path/to/player MPT_MD2_HALF_PLAY_ONLY=1 MPT_MD2_REFRESH=1 make test-atari8-mpt
python3 tests/probe_atari8_mpt_md2_control_relocation.py build/mpt-regression/md2-melody-reference /path/to/6502/mpt.asx
MPT_MD2_REFRESH=1 build/mpt-regression/md2-melody-reference /path/to/mpt.obx /path/to/mpt.labels /path/to/spirit1.md2 /path/to/spirit1.d8 --control-clock-only
```

Następny element natywnego PLAY MD2 to czas R5→SKCTL, odczytów RANDOM i
pozostałych zapisów instrumentów kanałów 0/1, połączenie z wczesnym D207,
a następnie planowanie PLAY względem wykonywanej pętli samplera i IRQ.
Wspólne CPU/POKEY/PCM i pozostałe cztery rodziny pozostają bez zmian.

Walidacja końcowa: pełna natywna bramka MPT z oryginalnym MPT/MPD
(606 przypadków / 279501 wywołań, w tym 140284 połączone MPT/MPD),
144 przypadkami całego odtwarzacza oraz odświeżanym MD2 między połówkami
pary — PASS. Pełna bramka PORTABLE z oryginalnymi INIT, INIT→pary MD2 i
odświeżanym PLAY między połówkami także przechodzi. Końcowe obowiązkowe
kontrole, macierz relokacji 6144/49152/24576 oraz okno spirit1.md2 przechodzą
zarówno z NASM, jak i C. Końcowe orakle jawnie sprawdzają nowe rzeczywiste
postoje refresh w każdym PLAY. ASan/UBSan z wykrywaniem wycieków, składnia
skryptów i `git diff --check` bez błędów. Wspólnego sprzętu ani pozostałych
czterech rodzin nie zmieniono; ich ostatnia pełna bramka przeszła przy etapie
mostu INIT→PCM MD2.

## MD2: zegar instrumentów i RANDOM do pierwszego SKCTL (2026-12-10)

Wspólny `atari8_mpt_instrument_clock` obsługuje teraz oryginalny tryb MD2:
R5 rozpoczyna od kanału 1, pomija zmianę indeksu na 3 i przechodzi przez
właściwe porównania właściciela kanału 2 w R6. Wykonuje normalne obwiednie,
działania, modulację i filtry tylko dla kanałów 1/0. Kanały samplera 2/3
nie konsumują workspace instrumentów ani odczytów RANDOM. Dotychczasowy
przebieg czterech kanałów MPT/MPD pozostaje zachowany.

Funkcja zwraca surowy offset pierwszego STA SKCTL i końce odczytów AND
RANDOM względem wejścia R5. Nie potrzebuje wartości RANDOM ani obserwowanych
czasów CPU, nie zmienia stanu instrumentów i nie aplikuje zapisów. Zegar
sterowania dostarcza PLAY→R5; suma obu offsetów jest przeliczana z chwili
wejścia PLAY przez istniejący zegar NASM, osobno dla każdego zdarzenia.
Wcześniejszy D207 z nuty perkusji pozostaje osobnym wynikiem zegara sterowania.

To nadal nie obejmuje czasów zapisów po SKCTL ani końca RTS całego PLAY,
nie wykonuje automatycznego planowania PLAY/IRQ i nie stanowi kompletnego
odtwarzacza MD2. Zegar zakłada tryb MD2 po INIC8 z właścicielem kanału 2;
MD1 i STOP pozostają jawnie nieobsługiwane przez tę funkcję.

Test obowiązkowy sprawdza kotwicę pustych instrumentów: 209 surowych cykli
R5→SKCTL dla czterech kanałów MPT/MPD i 122 dla dwóch kanałów MD2.
We wszystkich 256 fazach kodu sprawdza kolejność czterech/dwóch odczytów
RANDOM i brak odczytów kanałów samplera, także z nieużywanym workspace 2/3.
Sprawdza też brak mutacji wejść/wyniku przy odmowie.

Rozszerzony oracle MD2 porównuje przed wykonaniem następnego PLAY
natywną predykcję z rzeczywistymi zapisami SKCTL i odczytami RANDOM
oryginalnego kodu. Kontrola działa również z PLAY między odświeżanymi
połówkami pary. Macierz relokacji wymaga teraz obu niezależnych kontroli:
sterowania i instrumentów, a nie samego znacznika starego zegara.
Przechodzi 6144 przypadki / 49152 wywołania, w tym 43008 krawędzi SKCTL
oraz 24576 odczytów RANDOM, wszystkie 256 faz kodu/nagłówka banku,
PAL/NTSC, raw/refresh i banki 2/16 slotów. Wartości instrumentów nadal
wykonują dotychczasowe jądra NASM; ich implementacji nie przepisywano.

Rzeczywisty spirit1.md2 z D8 przechodzi 1000 odświeżanych PLAY, w tym
1000 przewidzianych zapisów SKCTL. W tym oknie nie wystąpił RANDOM;
odczyty tego rejestru są weryfikowane osobno na własnych utworach testowych.
To ograniczone okno, nie dowód pełnego PCM, długości lub podutworów.

Opcja `MPT_MD2_INSTRUMENT_MATRIX=1` w trybie `--control-clock-only`
rozszerza własne przypadki o siedem działań, osiem trybów modulacji i
parametry 0/7/15. Działania kończą przetwarzanie przed modulacją, więc
nie generuje się pozornych kombinacji obu wykonywanych jednocześnie.
Tryb ten porównuje wartości, stan oraz rzeczywiste czasy z playerem.

```sh
MPT_SEQUENCE_REFERENCE_DIR=/path/to/player MPT_MD2_REFERENCE_DIR=/path/to/player MPT_MD2_HALF_PLAY_ONLY=1 MPT_MD2_REFRESH=1 make test-atari8-mpt
PORTABLE=1 MPT_INIT_REFERENCE_DIR=/path/to/player MPT_MD2_REFERENCE_DIR=/path/to/player MPT_MD2_HALF_PLAY_ONLY=1 MPT_MD2_REFRESH=1 make test-atari8-mpt
python3 tests/probe_atari8_mpt_md2_control_relocation.py build/mpt-regression/md2-melody-reference /path/to/6502/mpt.asx
MPT_MD2_INSTRUMENT_MATRIX=1 MPT_MD2_REFRESH=1 build/mpt-regression/md2-melody-reference /path/to/mpt.obx /path/to/mpt.labels --control-clock-only
```

Wspólne CPU/POKEY/PCM, publiczne API i pozostałe cztery rodziny pozostają
bez zmian. Następny krok: pozostałe zapisy i koniec PLAY MD2, własne pobranie
RANDOM na przewidzianych krawędziach oraz połączenie z pętlą samplera/IRQ.

Walidacja końcowa: pełna natywna bramka MPT z oryginalnym MPT/MPD
(606 przypadków, 279501 wywołań, w tym 140284 połączone MPT/MPD),
144 przypadkami całego odtwarzacza oraz odświeżanym MD2 między połówkami
pary — PASS. Pełna bramka PORTABLE z oryginalnymi INIT, INIT→pary MD2
i odświeżanym PLAY między połówkami również przechodzi. Końcowe orakle
NASM i C potwierdzają wszystkie relokacje i okno spirit1.md2. Dodatkowa
macierz instrumentów w każdej wersji przechodzi po 192 przypadki raw oraz
192 refresh: po 1344 krawędzie SKCTL i 192 odczyty RANDOM na tryb.
ASan/UBSan z wykrywaniem wycieków, składnia skryptów i `git diff --check`
bez błędów. Wspólnego sprzętu ani SAP/RMT/LZSS/VGM nie zmieniono; ich
ostatnia wspólna bramka przeszła przy etapie mostu INIT→PCM MD2.

## MD2: pełne natywne PLAY, własny RANDOM i PCM (2026-12-10)

Prywatny `atari8_mpt_md2_play_pcm_step` łączy zegary sterowania/instrumentów,
kontroler MD2 i renderer PCM. Przewiduje wszystkie zapisy PLAY i powrót RTS,
łącznie z wcześniejszym D207=$18 przy wyzwoleniu perkusji, SKCTL, czterema
AUDF, AUDC0/1 oraz AUDCTL. W MD2 pomija normalne zapisy AUDC2/3, ponieważ
należą do samplera; uwzględnia inną gałąź zapisu AUDCTL. STOP korzysta z
oryginalnego czasu INIC2 i dziewięciu malejących zerowań, z końcem na RTS.

Nie przyjmuje czasów zapisów ani RANDOM z CPU. Kopia własnego POKEY dochodzi
do przewidzianego wczesnego zapisu perkusji, aplikuje go, a następnie pobiera
RANDOM na rzeczywistych przewidzianych krawędziach kanałów 1/0. Oryginalny
stan audio/integratora nie jest przy tym konsumowany. Dopiero powodzenie
kontrolera i całej kolejki publikuje razem player, próbki, instrumenty,
audio oraz wynik. Brak danych pitch/DAC/basu, za krótki interwał, przepełnienie
lub zajęta kolejka nie mogą opublikować części pierwszej nuty/zapisu.

Profil jawnie dostarcza oryginalny PLAY, adresy nagłówka banku, tablic pitch
i basu oraz same dane tablic. Bank musi odpowiadać obu głosom playera.
Pozycja wejścia i opcjonalny koniec interwału pochodzą od wywołującego;
zero końca oznacza RTS, dodatni może dodać bezczynny ogon. Refresh mapuje
każdy odczyt/zapis/RTS z tej samej chwili wejścia, przez istniejący zegar NASM.
Skończony EOF publikuje wyłącznie metadane końca sekwencji, bez kolejnego
PLAY, zmiany próbek/instrumentów lub nowej kolejki PCM. Brak alokacji i CPU.

To kompletne czasowane **wywołanie PLAY**, nadal nie automatyczny odtwarzacz
całego MD2. Nie wybiera terminów PLAY ani miejsc przerwania samplera,
nie wykonuje prologu/epilogu IRQ i wideo DMA, nie oferuje jeszcze seeku,
długości/podutworów ani publicznego adaptera MD2. Wywołujący zachowuje i
wznawia osobno model samplera wokół wywołania.

Test obowiązkowy: 48 konfiguracji / 25108 ramek PCM / 288 odczytów RANDOM.
Obejmuje obie ścieżki instrumentów (RANDOM/bas+filtry), raw/refresh,
PAL/NTSC, 8/44.1/192 kHz i oba miksy. Sprawdza zapisy/RTS, przerwy,
bezczynny ogon, porcje 1/257 ramek, STOP, skończony track0, limit, odmowę
przepełnienia czasu/licznika PCM i brakujących danych oraz zachowanie
stanu/wyniku przy odmowie. Testy startują po jawnym natywnym INIT samplera.

Oracle oryginalnego playera wykonuje teraz pełny dispatcher INIT 6 zamiast
bezpośredniego wejścia INIC8. Osobna natywna ścieżka audio rozpoczyna od
czystego stanu i odtwarza dźwiękowe INIT 0/3/2/6, bez importowania POKEY lub
integratora z CPU. Dla każdego PLAY natywny scheduler planuje całość PRZED
wykonaniem oryginalnego kodu. Dopiero potem porównywane są wszystkie czasy,
wartości i kolejność zapisów, RTS, własne odczyty RANDOM, cały stan playera,
PCM oraz końcowy POKEY/integrator. Dotychczasowy oddzielny kontroler z
obserwowanym RANDOM pozostaje dodatkowym wzorcem wartości.

W trybie interwencji między połówkami pary używa wcześniejszej diagnostyki
samplera z zadanym stanem wejścia i momentem interwencji, ale PLAY jest już
przewidywane samodzielnie. Usunięto przekazywanie obserwowanych czasów PLAY
do jego kolejki PCM. Rzeczywiste koszty prologu IRQ i automatyczny wybór
miejsca przerwania pozostają poza tym testem.

Macierz relokacji wymaga znacznika pełnego natywnego PLAY, nie tylko zegarów
prefiksu: 6144 przypadki / 49152 wywołania / 24576 zapisów perkusji,
43008 SKCTL i 24576 odczytów RANDOM, 289103 identyczne ramki PCM.
Wszystkie 256 faz kodu/nagłówka, raw/refresh, PAL/NTSC i banki 2/16 slotów.
Kontroluje też wszystkie końce RTS i dziewięć zapisów każdego STOP.

Rzeczywisty spirit1.md2 + D8 przechodzi 1000 odświeżanych PLAY, 8049 zapisów
oraz 1607 ramek PCM przy 8 kHz. To PCM czasu wykonywania samych wywołań,
bez ramkowych przerw i samplera pomiędzy nimi; nie jest nagraniem całego
utworu ani deklaracją jego długości. Wzorzec wykonania playera jest
niezależny od natywnego schedulera, lecz używa wspólnego POKEY/PCM, więc
nie dowodzi analogowej zgodności ze sprzętem.

```sh
MPT_INIT_REFERENCE_DIR=/path/to/player MPT_MD2_REFERENCE_DIR=/path/to/player MPT_MD2_HALF_PLAY_ONLY=1 MPT_MD2_REFRESH=1 make test-atari8-mpt
PORTABLE=1 MPT_INIT_REFERENCE_DIR=/path/to/player MPT_MD2_REFERENCE_DIR=/path/to/player MPT_MD2_HALF_PLAY_ONLY=1 MPT_MD2_REFRESH=1 make test-atari8-mpt
python3 tests/probe_atari8_mpt_md2_control_relocation.py build/mpt-regression/md2-melody-reference /path/to/6502/mpt.asx
MPT_MD2_REFRESH=1 build/mpt-regression/md2-melody-reference /path/to/mpt.obx /path/to/mpt.labels /path/to/spirit1.md2 /path/to/spirit1.d8 --control-clock-only
```

Wspólne CPU/POKEY/PCM i pozostałe cztery rodziny pozostają bez zmian.

Walidacja końcowa: pełna bramka pięciu rodzin RMT/SAP/LZSS/VGM/MPT z
odświeżanym oryginalnym MD2 oraz pełna bramka MPT PORTABLE — PASS.
Końcowe obowiązkowe przypadki, relokacja 49152 wywołań / 289103 ramek,
rzeczywisty moduł i rozszerzone działania/modulacje przechodzą z NASM i C.
Macierz działań daje 9580 zgodnych ramek raw / 10381 refresh. Interwencje
PLAY między połówkami par sprawdzono przy 8/44.1/192 kHz: odpowiednio
726/3981/17343 identyczne ramki w obu wersjach. Zmienione pełne wejście
INIT 6 przesuwa fazę względem wcześniejszych sond wchodzących w INIC8
bez dispatchera; nie jest to tolerancja błędu PCM.

Końcowa sonda bierze moment wejścia PLAY z własnego `planned.cycle`;
dodatkowo wymaga zgodności tej chwili z CPU, a nie seeduje jej z obserwacji.
Stan audio/integratora standalone pozostaje natywny od czystego INIT.
ASan/UBSan z wykrywaniem wycieków, składnia skryptów i `git diff --check`
bez błędów. Wspólnego sprzętu ani kodu AyoOS nie zmieniono.

### MD2: ciągłe PCM przez połówki samplera i PLAY (2026-12-10)

Most `atari8_mpt_md2_pcm_begin/resume` łączy istniejące czasowane połówki
samplera z kolejką PCM. Wywołujący przechowuje checkpoint, opróżnia kolejkę
pierwszej połówki, wykonuje pełne natywne PLAY lub znane opóźnienie i wznawia
drugą połówkę. Wznowienie korzysta z aktualnych nut, perkusji i skopiowanej
tabeli DAC. STOP nie usuwa oczekującego drugiego zapisu D205: `repeat=false`
kończy parę dopiero po nim i RTS. Stan samplera, audio, wynik i checkpoint
są publikowane razem; odmowa kolejki zachowuje checkpoint do ponowienia.
Podwójne begin/resume oraz zmiana kodu, banku lub trybu refresh są odrzucane.
NULL zewnętrznego bajtu rozwiązuje wyłącznie znane rezydentne idle `$18`;
inne odczyty spoza banku wymagają jawnych danych pamięci gościa.

Test obowiązkowy: 96 konfiguracji / 2996 ramek, w tym 24 ogony STOP i
24 ponowienia po brakującym bajcie. Obejmuje PAL/NTSC, raw/refresh,
8/44.1/192 kHz, oba miksy, zgodność całej pary z połówkami bez interwencji,
retrigger, zmianę DAC, opóźnienie, jednokrotne zużycie checkpointu oraz
atomowe odmowy przepełnienia czasu i licznika PCM.

Sonda oryginalnego playera zachowuje teraz **ten sam natywny stan audio od
czystego INIT 0/3/2/6 przez wszystkie połówki, PLAY i STOP**. Obie połówki
są planowane przed CPU. Nie seeduje POKEY/integratora na granicach i nie
pobiera obserwowanych bajtów próbki ani czasów do kolejki natywnej. Jawny
resolver zero-page `$0000` pochodzi ze znanej inicjalizacji RAM fixture,
a adres DAC z natywnego poziomu głośności. Porównuje też końcowy sprzęt i
integrator; POKEY/PCM pozostają wspólne dla obu ścieżek, więc wynik nie
dowodzi zgodności analogowej ze sprzętem.

Powtarzalna macierz trzech relokacji kodu/nagłówka (`$0500/$05c2/$05eb`),
trzech częstotliwości i raw/refresh wymaga znaczników ciągłego PCM oraz
pełnego PLAY dla wszystkich 12 przypadków PAL/NTSC i banków 2/16 slotów:

Wynik NASM i PORTABLE (każdy osobno): 216 przypadków / 1728 interwencji PLAY / 6048 zapisów samplera /
129697 identycznych ramek PCM. Nie są to pełne utwory: PLAY jest wywoływane
przy jawnie wybranej granicy połówki, bez okresowego kalendarza przerwań.

```sh
python3 tests/probe_atari8_mpt_md2_split_pcm_reference.py build/mpt-regression/md2-melody-reference /path/to/6502/mpt.asx
```

To usuwa zależność połączonego PCM od obserwowanego stanu CPU. Nadal jest
to **jawna interwencja po pierwszym D205**, z zachowaniem rejestrów i flag
przez wywołującego. Nie wybiera automatycznie terminów PLAY ani dowolnego
punktu przerwania, nie modeluje prologu/epilogu IRQ. Cały scheduler utworu,
adapter MD2, seek/reset/podutwory/długość pozostają do wykonania; analogiczna
integracja MD1 pozostaje osobnym zadaniem. Istniejące jądra NASM są używane
bez mechanicznego przepisywania C. Pozostałe rodziny i AyoOS bez zmian.

Pełna bramka MPT z oryginalnym INIT i odświeżanym split/PLAY oraz powyższa
macierz przeszły z NASM i PORTABLE przy ASan/UBSan i wykrywaniu wycieków.
Składnia skryptu bramki i `git diff --check` bez błędów.

### MD1: zegar instrumentów R5→SKCTL/RANDOM (2026-12-11)

`atari8_mpt_md1_instrument_clock` współdzieli istniejący zegar obwiedni,
akcji, modulacji i filtrów. Tryb MD1=1 wykonuje tę samą czterokanałową
ścieżkę R5/R6 co MPT/MPD=0; nie stosuje dwukanałowego skrótu MD2=2.
Aktualny właściciel samplera również przechodzi normalną pętlę DZWIEK:
o aktywności decyduje fizyczny wskaźnik instrumentu, nie numer kanału.

Wejściem jest stan instrumentów sprzed tego ticku, bieżąca ramka sterowania
oraz maska `Atari8MptMd1PlayerFrame.live_instruments` po obsłużeniu nut.
Zegar ustawia z niej widok `instrument_selected`, nie zmieniając ramki
wywołującego. Nuta samplowa kasuje wskaźnik mimo zachowanej intencji
sekwencera; wybór instrumentu bez nuty może go przywrócić. Pomylenie tych
stanów doliczałoby nieistniejące obwiednie/modulacje i odczyty RANDOM.
Nie potrzeba wartości RANDOM ani obserwowanych czasów CPU do predykcji.
STOP jest osobną ścieżką i pozostaje nieobsługiwany przez ten zegar.
Odmowy zachowują wejścia i wynik; dotychczasowe API MPT/MPD/MD2 bez zmian.

Obowiązkowy test: 4096 masek wskaźników/faz kodu (16 × 256), uporządkowane
odczyty RANDOM tylko dla aktywnych wskaźników, zgodność ścieżek trybu 0/1,
niezmienność wejść oraz atomowe odmowy. Wspólne jądra NASM nadal obliczają
stan nut/modulacji; nie przepisano ich ani C na asembler.

Sonda oryginalnego MD1 planuje zegar **przed wykonaniem PLAY przez CPU**:
etapuje kopię natywnego kontrolera, by otrzymać maskę wskaźników. Do tej
pomocniczej kopii podaje zerowe wartości RANDOM, które nie wpływają na maskę;
sam zegar ich nie przyjmuje. Następnie sprawdza pierwszą krawędź SKCTL
i każdy odczyt RANDOM względem zaobserwowanego wejścia R5. To oracle
**relatywnego odcinka R5**, nie predykcja chwili wejścia R5 od PLAY.
Dotychczasowe niezależne porównanie wartości używa obserwowanych RANDOM.

Pełny oracle MD1 obejmuje 906 wywołań muzycznych, w tym 828 krawędzi SKCTL
i 284 odczyty RANDOM, również wokół wszystkich istniejących punktów
zawieszenia samplera. Zachowuje porównania wartości, checkpointów i PCM
(96 przypadków / 344542 ramek); nowy zegar nie emituje PCM. Rzeczywisty
`barymag.md1` + D15 przechodzi 1000 krawędzi SKCTL, bez odczytów RANDOM.

Opcja `MPT_MD1_INSTRUMENT_CLOCK_ONLY=1` ogranicza zewnętrzną sondę do
wywołań PLAY z ciągłym opróżnianiem samplera. Dla fixture sprawdza oba
banki D8/D15, 2/16 slotów i normalne/RANDOM instrumenty. Dla rzeczywistego
modułu pomija dodatkowe interwencje, zachowując oryginalne porównanie PLAY.
Nie pomija asercji zegara ani wartości. Macierz relokacji składa oryginalny
zewnętrzny player we wszystkich 256 fazach i wymaga obu liczników zegara:

```sh
MPT_MD1_REFERENCE_DIR=/path/to/player make test-atari8-mpt
python3 tests/probe_atari8_mpt_md1_instrument_relocation.py build/mpt-regression/md1-reference /path/to/6502/mpt.asx
MPT_MD1_INSTRUMENT_CLOCK_ONLY=1 build/mpt-regression/md1-reference /path/to/mpt.obx /path/to/mpt.labels md1 /path/to/barymag.md1 d15 /path/to/barymag.d15
```

Nadal pozostają: prefiks sterowania PLAY z gałęziami nut MD1 i zmianą
KANSMP, pozostałe zapisy AUDF/AUDC/AUDCTL z pomijaniem AUDC właściciela,
RTS, własne czasowane RANDOM i połączone PCM. Potem potrzebny jest pełny
harmonogram INIT/PLAY/przerwań MD1/MD2 oraz publiczne adaptery, seek/reset,
podutwory i końce utworów. Ten etap nie deklaruje pełnego PLAY ani IRQ.

Walidacja: NASM i PORTABLE przeszły pełną bramkę MPT z oryginalnym MD1;
PORTABLE dodatkowo oryginalny odświeżany split/PLAY/PCM MD2. Macierz MD1
dała 34816 wywołań PLAY / 320512 uporządkowanych zapisów, 32768 SKCTL
i 22528 odczytów RANDOM, we wszystkich 256 fazach kodu. Wersja przenośna
potwierdza także relokację `$05EB` (128 SKCTL / 88 RANDOM). ASan/UBSan,
wykrywanie wycieków, składnia skryptu i `git diff --check` bez błędów.
Wspólnego CPU/POKEY/PCM, pozostałych rodzin i AyoOS nie zmieniono;
równoległe zmiany Opus pozostawiono poza tym etapem.

### MD1: prefiks sterowania PLAY→R5/INIC2 (2026-12-11)

`atari8_mpt_md1_control_clock_step` przewiduje czas od wejścia PLAY do R5,
a dla STOP do INIC2. Współdzieli odczyt orderów/patternów ze sprawdzonym
zegarem MPT/MPD/MD2, dodając gałąź trybu 1, wybór sampla `(raw_note-1)&15`,
odczyty nagłówka D8/D15, puste sloty, kasowanie fizycznego wskaźnika oraz
zmianę właściciela. Zwykła nuta kasuje własność tylko na kanale właściciela
z niezerowym wskaźnikiem instrumentu; wskaźnik po nucie samplowej pozostaje
zerowy do jawnego wyboru instrumentu. Sama intencja sekwencera nie wystarcza.

Stan zegara przechowuje właściciela i maskę fizycznych wskaźników niezależnie
od sekwencera. Początek po INIT 0/2: owner=0, maska=0. Profil wymaga banku
D8/D15 i rzeczywistego adresu jego nagłówka w pamięci gościa; wartości
próbek i tabel częstotliwości nie są potrzebne. Zliczane są rzeczywiste
cykle CPU i przeniesienia stron/skoków. Nie ma wykonania CPU, przydziałów,
POKEY/PCM, refresh, JSR hosta ani prologu/epilogu IRQ. Odmowa zachowuje
sekwencer, zegar i wynik; skończony EOF publikuje tylko metadane końca.
STOP zeruje maskę i właściciela, nie dodając wywołania samplera.

Obowiązkowy test krzyżuje wszystkie 256 faz kodu i 256 faz nagłówka banku.
Porównuje ramki sekwencera, właściciela i liveness z oddzielnym natywnym
kontrolerem MD1: D8/D15, banki 2/16 slotów, puste sample, transpozycje
8-bitowe i banki lookup przy inicjalizacji zwykłej nuty. Sprawdza też
STOP, finite TRACK0 EOF, limity oraz atomowość odmów.

Oracle oryginalnego playera utrzymuje teraz osobny natywny sekwencer i zegar
od początku utworu. Przed CPU przewiduje R5/INIC2 oraz sprawdza własny
stan względem natywnego kontrolera. Potem porównuje przewidziane absolutne
wejście z oryginalnym CPU. Początek zegara instrumentów jest już podany
przez natywny prefiks; nie jest seedowany z obserwowanego R5. Porównywane
są też dotychczasowe SKCTL/RANDOM, wartości i checkpointy samplera.
Sonda przyjmuje `MPT_MD1_BANK_LOW=0..255`; macierz relokacji używa tego
do porównania wszystkich faz kodu i nagłówka z oryginalnym programem.

```sh
MPT_MD1_REFERENCE_DIR=/path/to/player make test-atari8-mpt
python3 tests/probe_atari8_mpt_md1_instrument_relocation.py build/mpt-regression/md1-reference /path/to/6502/mpt.asx
MPT_MD1_BANK_LOW=255 MPT_MD1_INSTRUMENT_CLOCK_ONLY=1 build/mpt-regression/md1-reference /path/to/mpt.obx /path/to/mpt.labels
```

To domyka czasowanie sterowania nutami, nie cały PLAY: pozostają zapisy
po SKCTL, RTS, własne czasowane RANDOM/PCM oraz automatyczny harmonogram
INIT/PLAY/przerwań MD1/MD2. Publiczne adaptery, pełne seek/reset, podutwory
i odbiór końców utworów nadal wymagają dalszej pracy. Dotychczasowe jądra
NASM są używane dalej; nie przepisano działającego C na asembler.

Integracja z istniejącymi checkpointami ujawniła istotny postój wejścia:
po zakończeniu zapisu WSYNC pending RDY może jeszcze opóźnić drugi odczyt
rozpoczynającego się PLAY. Surowy zegar CPU nie powinien doliczać tego jako
kosztu instrukcji. `atari8_mpt_md1_clock_play_stall` wylicza osobno ten
postój z natywnego checkpointu AFTER_PATCH/BEFORE_DAC i czasu wejścia.
Uwzględnia jeden wolny cykl po WSYNC, wygaśnięcie okna oraz brak WSYNC
po trzech NOP w D15. Nie odczytuje pól WSYNC ani czasów z maszyny CPU.
Wywołujący dodaje wynik do prefiksu; nie jest to model dowolnego HALT/IRQ.

Pełny oracle potwierdza 906 prefiksów / 597348 surowych cykli, a osobno
60 oczekujących okien / 6000 cykli postoju. Bez doliczenia natywnego RDY
sonda wykrywa różnicę 98 cykli przy pierwszym odpowiednim checkpointcie.
Wersja bez interwencji na rzeczywistym barymag.md1/D15 potwierdza 1000
prefiksów / 126643 cykle. Macierz kodu/nagłówka potwierdza 34816 wywołań /
16002420 surowych cykli oraz dotychczasowe SKCTL/RANDOM. W tej macierzy
sampler jest opróżniany między wywołaniami, więc okna RDY sprawdza osobny
pełny oracle checkpointów, a nie sam przebieg relokacji.

Walidacja końcowa: pełne bramki MPT z NASM i PORTABLE, oryginalnym MD1
oraz odświeżanym split/PLAY/PCM MD2 — PASS pod ASan/UBSan i kontrolą
wycieków. Obowiązkowy MD1 sprawdza 1114112 wywołań, 262144 wywołania
z triggerem, 98304 anulowania i 65536 STOP; osobno 58368 przypadków RDY.
Końcowa macierz NASM oraz wcześniejsza przenośna potwierdzają 16002420
cykli prefiksu w 34816 wywołaniach oryginału. Składnia skryptu i
`git diff --check` bez błędów. Wspólne CPU/POKEY/PCM i pozostałe rodziny
bez zmian; równoległy Opus pozostawiono poza commitem.

### MD1: wszystkie zapisy po SKCTL i powrót z PLAY (2026-12-11)

`atari8_mpt_md1_player_write_time` uzupełnia prefiks i zegar instrumentów
o czas końcowej części wywołania. Zwraca krawędzie magistrali względem
pierwszego zapisu, końcowe RTS oraz dla STOP czas od INIC2 do pierwszego
zerowania. Obsługuje cztery AUDF, opcjonalny paired-bass z przeniesieniami
stron obu tabel, maskowanie AUDC właściciela samplera, AUDCTL i dziewięć
malejących zapisów STOP. Relokacja zmienia również krawędzie pomijających
AUDC skoków BEQ i pętli zerującej zmienne/rejestry.

W MD1 tryb=1 wykonuje dodatkowy odczyt KANSMP i pomija tylko AUDC bieżącego
właściciela; pozostałe ścieżki różnią się od MPT/MPD i MD2. Własność
pozostaje po zakończeniu sampla, więc sam `sampler.active` nie wybiera
zapisów. Po anulowaniu właściciela maska=0 publikuje wszystkie cztery AUDC.
Natywny player udostępnia teraz rzeczywisty indeks `music.bass_pitch`,
potrzebny do obliczenia stron przy paired-bass. Nie zmieniono wartości
rejestrów ani stanu odtwarzania.

Plan wymaga prawdziwej ramki MD1 i adresów oryginalnego PLAY/tabel. Sprawdza
liczbę/kolejność adresów, pojedynczą maskę lub brak właściciela i zera STOP.
Odmowa nie zmienia ramki ani wyniku. Nie wykonuje CPU, nie pobiera RANDOM,
nie przydziela pamięci i nie renderuje PCM; liczy surowe cykle. Początek
zapisów daje wcześniej gotowy prefiks + zegar instrumentów, z osobnym
natywnym postojem RDY tam, gdzie jest wymagany.

Testy zawierają jawne złote czasy dla wszystkich właścicieli i braku
właściciela, basu z przeniesieniami obu tabel, granic stron odpowiednich
BEQ i obu pętli STOP, RTS oraz atomowych odmów błędnych ramek.
Oracle oryginalnego playera planuje teraz **wszystkie zapisy i koniec RTS
przed wykonaniem CPU**, bez importowania pierwszej krawędzi ani czasu
powrotu. Nadal niezależnie porównuje wartości przy obserwowanych RANDOM.
Pełny zestaw daje 906 wywołań / 8336 zgodnych czasów zapisów, również przy
60 oczekujących oknach WSYNC. Rzeczywisty barymag.md1/D15 daje 1000 wywołań
i 9336 czasowanych zapisów.

Macierz `probe_atari8_mpt_md1_instrument_relocation.py` wymaga również
znacznika sprawdzenia całego write-tail/RTS. Obejmuje wszystkie 256 faz
kodu/nagłówka, D8/D15 i banki 2/16 slotów. To kompletne czasowanie
pojedynczego PLAY w zweryfikowanym profilu, **nie autonomiczny odtwarzacz**:
pozostają własne wartości RANDOM w przewidzianych chwilach, kolejka PCM
i automatyczne terminy INIT/PLAY/przerwań MD1/MD2, a dalej publiczne
adaptery i odbiór seek/reset/podutworów/końców utworów.

Walidacja: NASM i PORTABLE przeszły pełne bramki MPT z oryginalnym MD1
oraz odświeżanym split/PLAY/PCM MD2 pod ASan/UBSan i kontrolą wycieków.
Obie macierze relokacji potwierdzają 34816 powrotów RTS i 320512 czasów
zapisów POKEY, w tym STOP i ścieżkę bez właściciela. Wcześniejsze porównania
wartości, samplera/checkpointów i PCM pozostają zielone. `git diff --check`
bez błędów; wspólne CPU/POKEY/PCM, pozostałe rodziny i równoległy Opus
pozostały poza zmianami tego etapu.

### MD1: pełne pojedyncze PLAY z własnym RANDOM i PCM (2026-12-11)

Prywatny `atari8_mpt_md1_play_pcm_step` łączy natywny prefiks,
instrumenty i write-tail. Pobiera RANDOM z kopii własnego POKEY w
przewidzianych chwilach, wylicza wszystkie zapisy oraz RTS i kolejkuje
PCM do końca wywołania lub jawnego końca bezczynnej przerwy. Wymaga
opróżnionej kolejki mono, zainicjalizowanego playera i jawnych adresów
PLAY, tabel basu oraz nagłówka banku. Nie pobiera czasów ani wartości
RANDOM z wykonania CPU. Używa istniejących jąder NASM i ich odpowiedników
przenośnych; nowy kod to koordynacja stanu, bez przepisywania działającego C.

Player, kolejka i wynik są zatwierdzane razem. Błędy, także limit liczby
ramek wykryty po odczytach RANDOM, pozostawiają wszystkie trzy bez zmian.
Skończone EOF publikuje wyłącznie stan końca sekwencji. Czasy końca są
sprawdzane przed przesuwaniem kopii POKEY przez przerwę wejściową.
Obsługiwane są surowe cykle z jawnym postojem RDY z natywnego checkpointu
oraz refresh bez postoju. **Refresh razem z postojem RDY jest jawnie
odrzucany** do czasu modelowania odświeżanych checkpointów samplera MD1.

Obowiązkowy test obejmuje 144 konfiguracje D8/D15, PAL/dokładne NTSC,
8/44,1/192 kHz, miks liniowy/nieliniowy, zwykłe instrumenty i RANDOM,
surowe cykle/refresh/postój RDY: 123596 ramek i 1584 własne odczyty RANDOM
sprawdzone osobnym krokiem po jednym cyklu. Sprawdza porcje PCM 1/257,
STOP, skończone TRACK0 EOF, bezczynny ogon i atomowe odmowy, w tym
przepełnienia czasu z zachowaniem fazy refresh.

Oracle oryginalnego MD1 porównuje teraz dokładne PCM i końcowy stan
POKEY/integratora, własne RANDOM oraz wszystkie krawędzie zapisu/RTS.
**Każde PLAY dostaje diagnostyczny stan sprzętu i integratora z oracle**;
to sprawdzenie pełnego pojedynczego wywołania, a nie ciągłego utworu od
natywnego INIT. Skrypt relokacji wymaga tego porównania dla wszystkich
256 faz kodu/nagłówka. Oryginalny player jest niezależnym wzorcem
sterowania, ale oba przebiegi korzystają ze wspólnego modelu POKEY/PCM;
zgodność nie dowodzi dokładności analogowej względem sprzętu Atari.

Nadal pozostają: ciągłe MD1 INIT/sampler/PLAY bez diagnostycznych seedów,
automatyczne terminy wywołań/przerwań MD1/MD2, odświeżane checkpointy MD1,
publiczne adaptery MD1/MD2 oraz odbiór seek/reset/podutworów/końców utworów.
Nie zmieniono wspólnego CPU/POKEY/PCM ani innych rodzin Atari.

Walidacja NASM i PORTABLE: pełne bramki MPT pod ASan/UBSan i kontrolą
wycieków z oryginalnym MD1 oraz odświeżanym split/PLAY/PCM MD2 — PASS.
Pełny oracle MD1 daje 906 wywołań / 30212 dokładnych ramek, z 60 oknami
RDY; barymag.md1/D15 daje 1000 wywołań / 25800 ramek. Obie macierze
256 faz potwierdzają po 34816 wywołań / 972531 dokładnych ramek,
320512 czasowanych zapisów i 22528 odczytów RANDOM. Składnia skryptu
oraz `git diff --check` bez błędów. Równoległy Opus poza commitem.

### MD1: ciągłe INIT/sampler/PLAY i atomowe wznowienia (2026-12-11)

Prywatny `atari8_mpt_md1_stream_pcm` spina dotychczasowe zegary i kolejkę
PCM bez diagnostycznych seedów. INIT 5 wykonuje natywne wyłączenie aktywności
samplera, dobiera D8/D15 z banku i zatrzymuje przed pierwszym opcode J7.
`next` kolejkuje pojedynczy DAC lub końcowy ogon do RTS, `park` zatrzymuje
na jednym z siedmiu checkpointów: J7, po górnym STA, po LDA, po ORA,
po pierwszym patchu WSYNC/NOP, po drugim WSYNC, po dolnym STA. Każdy
przedział trzeba opróżnić przed następną operacją.

`play` pobiera własne RANDOM, wylicza postój wejściowy z oczekującego WSYNC,
wykonuje kontroler i wznawia sampler zgodnie z końcowym trigger/cancel/keep.
Uwzględnia stary X/Y i bajt już załadowany przed PLAY; STOP może pozostawić
jeden zapis DAC w locie. Dopiero powodzenie wznowienia i kolejki zatwierdza
player, zegar, audio oraz wynik. Brak dokładnego bajtu dla niemapowanego
odczytu po pustym triggerze pozostaje jawną odmową, nie sztucznym zerem.
`loop` modeluje odczyt trybu, skok K1 z ewentualnym przekroczeniem strony
oraz JSR po zakończonym J7 i parkuje na następnym wejściu. Wymaga dalszego
trybu MD1; nie modeluje przełączenia do innego trybu przez obcy kod.

Obowiązkowy test bez zewnętrznych plików przechodzi 14 konfiguracji D8/D15
× siedem checkpointów, w tym 112 wznowień i 112 przejść K1. Sprawdza
własność kolejki, STOP/ogon/EOF i odmowy bez zmiany wszystkich obiektów,
również przy limicie PCM po przeliczeniu PLAY lub kroku samplera.
Oracle oryginału dodaje 168 ciągłych konfiguracji D8/D15, PAL/dokładne NTSC,
8/44,1/192 kHz, zwykłych/RANDOM instrumentów i miksu liniowego/nieliniowego.
Prowadzi obie strony od zimnego resetu przez natywne plany INIT 0/3/2/5,
przeplatane PLAY i sampler, pełny pierwszy sample/page-end oraz STOP.
Porównuje każdy przedział PCM i końcowy stan POKEY/integratora, bez kopiowania
sprzętu, fazy PCM, obserwowanych RANDOM ani czasów magistrali z CPU do modelu.
Dla NTSC oba zimne integratory są jawnie inicjalizowane dokładnym zegarem;
domyślny zaokrąglony zegar maszyny nie jest właściwym wzorcem tego profilu.

To ciągła ścieżka przy **jawnych checkpointach i wywołaniach hosta**.
Host zachowuje A/X/Y/P wokół PLAY; nie jest to dowód automatycznego wejścia
IRQ w dowolnym miejscu programu. Cały refresh jest w tym bridge jawnie
odrzucany do czasu odświeżanych checkpointów MD1. Nadal pozostają harmonogram
rzeczywistych przerwań/wywołań, publiczne MD1/MD2, odbiór seek/reset,
podutworów i końców utworów oraz szersza zgodność sprzętowa POKEY.
Nowa warstwa koordynuje istniejące jądra NASM; nie przepisuje działającego C.
Wspólne CPU/POKEY/PCM, SAP, RMT i pozostałe rodziny bez zmian.

Końcowe porównanie ciągłego PCM z oryginałem: układ bazowy — 168 konfiguracji,
2856 PLAY, 87528 zapisów DAC i 839489 dokładnych ramek; ORG $05c2 — 839566
ramek; ORG $05eb — 839520 ramek, przy tych samych liczbach konfiguracji,
wywołań i zapisów. Relokacje sprawdzają oba czasy skoku K1 oraz zmienione
strony PLAY. Test obowiązkowy sprawdza dodatkowo dwie późne odmowy po pustym
triggerze bez bajtu guest RAM, skuteczne ponowienie z tym bajtem i PLAY EOF
pozostawiające checkpoint zaparkowany.

Walidacja końcowa: pełne bramki MPT z NASM i PORTABLE, oryginalnym MD1
oraz odświeżanym split/PLAY/PCM MD2 — PASS pod ASan/UBSan i kontrolą
wycieków. Obie wersje potwierdzają 839489 ramek ciągłego PCM w bazowym
układzie; dwie dodatkowe relokacje sprawdzono końcową sondą NASM.
Składnia skryptu i `git diff --check` bez błędów. Równoległy Opus poza
zakresem tego etapu i commitem.


### MD1: ciągły sampler z odświeżaniem ANTIC (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — prywatny zegar nieprzerwanego samplera i odsłuch pojedynczej próbki z opcjonalnym headless refresh.</span>

`atari8_mpt_md1_clock_open_timed` uwzględnia postoje odświeżania w slotach
25,29,…,57 linii ANTIC, używając istniejącego jądra NASM
`sauti_atari8_cpu_clocks` (z odpowiednikiem PORTABLE). Dotychczasowe `open`
zachowuje profil bez refresh. Zegar obejmuje początek J7, obie połówki
bajtów, przejścia stron, pusty slot i końcowy RTS. Nowe
`atari8_mpt_md1_pcm_open_timed` udostępnia ten profil w prywatnym odsłuchu
próbki; seek/reset zachowuje wybór i odtwarza stan od czystego początku.
Nie przepisywano działającego C na asembler; nowa warstwa korzysta
z istniejącego jądra obliczania zegarów.

Oracle ujawnił dwie granice: refresh może zużyć wolny cykl po WSYNC,
a opóźnienie powtarza się przy górnych połówkach kolejnych bajtów D15,
nie tylko przy pierwszym zapisie. Górna połówka może kończyć się w fazie
110 zamiast 109, dolna wraca do 109; wejście po zmianie strony ma osobną
ścieżkę. Dlatego zegar wyznacza każdy następny zapis przez odcinek CPU
i oczekiwanie WSYNC, zamiast przyjmować stały odstęp DAC dla D15.
Stan/wyjście pozostają atomowe przy odmowie i przepełnieniu czasu.

Obowiązkowy test zegara obejmuje 2 801 664 zapisy, wszystkie 114 faz,
D8/D15, cztery kanały i próbki jedno-/dwustronicowe z/bez refresh.
Dwa jawne wektory D15 utrwalają fazy graniczne; test obejmuje również
puste wywołania i przepełnienie czasu. Test PCM daje 192 konfiguracje /
689 068 ramek z osobnym skalarnym śladem poziomów, PAL/dokładnym NTSC,
8/44,1/48/192 kHz, DC, seek/reset i EOF. Dwie kontrolne mutacje —
nieuwzględnienie refresh przed wolnym odczytem WSYNC oraz przywrócenie
stałego odstępu — zawodzą na asercji rzeczywistych czasów DAC.

Oryginalny player MPT sprawdza 2048 burstów / 884 736 czasowanych zapisów
oraz 192 przypadki / 689 084 dokładne ramki PCM, łącznie dla obu profili.
Weryfikowane są wartości i kolejność zapisów, czas RTS i końcowy
POKEY/integrator. Sonda wykonuje oryginalny kod CPU; oba renderery nadal
używają wspólnego modelu POKEY/PCM. To niezależny wzorzec wykonania playera,
nie pomiar analogowego sprzętu Atari. Użyty `mpt.obx` ma SHA-256
`f77c242313282af0383be8887a2cbea4b7f2a4560c1e65f95da31b6c8a9cb4ab`;
plik pozostaje lokalnym wejściem opcjonalnego oracle.

**Granica:** nowy profil dotyczy nieprzerwanego samplera/odsłuchu.
Checkpointy interwencji są w nim niedostępne, a ciągły bridge
INIT/sampler/PLAY nadal odrzuca refresh. Odbiór jego odświeżanych wznowień,
automatycznych przerwań/wywołań, publicznych MD1/MD2, całych podutworów
i ich końców pozostaje otwarty. Nie promowano eksperymentalnych flag POKEY,
nie zmieniono wspólnych CPU/POKEY/PCM ani innych rodzin Atari.


Walidacja etapu: pełne bramki NASM i PORTABLE MPT z oryginalnymi MD1
i MD2 — PASS pod ASan/UBSan i kontrolą wycieków. Obie wersje potwierdzają
nowe czasy DAC, PCM i zachowanie profilu przy seek/reset. Pełne bramki SAP, RMT, LZSS POKEY i VGM POKEY — PASS. Dodatkowe
oryginalne kontrole SAP fastirqst/slowinit/fastdispatch — PASS po wskazaniu
właściwych wejść: odpowiednio Acid800 `pokey_timertiming.xex`, AcidSAP
`pokey_inittiming.sap` i `pokey_irqtiming.sap`. Wcześniejsze ręczne wskazanie
innego pliku zostało odrzucone przez strażnika formatu/układu przed pomiarem;
nie był to wynik wykonania testu IRQ. Obie relokacje MD1 ORG $05c2/$05eb
przechodzą pełny oracle, również nowy profil refresh.
Logi: `/tmp/sauti-md1-refresh-final-{nasm,portable}.log`,
`/tmp/sauti-md1-refresh-four.log`, `/tmp/sauti-md1-refresh-reloc-{05c2,05eb}.log`
i `/tmp/sauti-md1-refresh-acid-{fast,slow,dispatch}.log`.
Równoległe prace Opus pozostają poza tym etapem i commitem.


### MD1: odświeżane wznowienia INIT/sampler/PLAY (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — siedem checkpointów i ciągły prywatny bridge MD1 z opcjonalnym headless refresh.</span>

Zegar zachowuje profil refresh przy wznowieniu J7, po górnym STA,
po LDA, po ORA, po patchu WSYNC/NOP, po drugim WSYNC i po dolnym STA.
Czasuje również pojedynczy zapis pozostający w locie po anulowaniu,
przejście strony, ponowny trigger (także pusty slot) i ogon do RTS.
Oczekujące okno WSYNC pozostaje przypisane do zakończonego store;
krótka interwencja nie powtarza tego store ani nie pomija jego RDY.

`clock_play_stall` mierzy teraz dodatkowe oczekiwanie względem pierwszych
dwóch odczytów CPU w wybranym profilu. PLAY mapuje te odczyty i RDY,
a pozostałe cykle CPU liczy od uzyskanej fazy refresh. Samo dodanie
stałego postoju **po** przeliczeniu całego PLAY nie jest równoważne.
Wszystkie własne odczyty RANDOM, zapisy POKEY i RTS korzystają z tej samej
osi czasu; predykcja nadal nie pobiera obserwowanych czasów z CPU.

`atari8_mpt_md1_stream_pcm_init_timed` wybiera profil; dotychczasowe INIT
zachowuje surowy zegar. INIT 5, kolejne DAC, siedem park/resume, PLAY
oraz powrót K1/JSR utrzymują ten wybór. PLAY z innym profilem zostaje
odrzucony bez zmiany playera, zegara, audio ani wyniku. Nie dodano
obserwatora CPU ani importu stanu sprzętu do modelu. Warstwa koordynuje
istniejące jądra NASM; wspólne CPU/POKEY/PCM pozostają bez zmian.

Obowiązkowy `test_atari8_mpt_md1_refresh_resume.c` sprawdza **18 560**
przypadków siedmiu checkpointów przez osobne skalarne zliczanie slotów
magistrali, odczytów RDY i zapisów WSYNC (bez użycia jądra zegara w
referencji). Obejmuje wszystkie fazy 0..113, zerową/jednocyklową przerwę,
keep/cancel/retrigger/empty, Y=255, ostatni bajt, końcowe RTS, wartości
DAC i atomowe przepełnienie. Osobna referencja arbitrażu sprawdza
**116 736** wejść PLAY D8/D15 z/bez refresh, oba checkpointy WSYNC oraz
wygaśnięcie okna przy opóźnieniu 0..127.

Test bridge rozszerzono do **28** konfiguracji, **224** parkowań,
**224** powrotów K1 i **4** odmów/ponowień po pustym triggerze. Test
całego pojedynczego PLAY obejmuje **192** konfiguracje i **169 428**
ramek, w tym łączne refresh/RDY, porcje PCM 1/257, STOP, skończone EOF
i atomowe błędy kolejki/czasu. Nie zastępuje to publicznego seek całego utworu.

Oryginalny player porównuje ciągły dźwięk od zimnego resetu przez natywne
INIT 0/3/2/5, PLAY przeplatane samplerem, page-end i STOP w obu profilach:
**336** konfiguracji / **5712** PLAY / **175 056** zapisów DAC /
**1 692 829** dokładnych ramek PCM. PAL/dokładne NTSC, 8/44,1/192 kHz,
D8/D15, zwykłe i RANDOM instrumenty oraz oba miksy. Porównywany jest każdy
przedział PCM i końcowy POKEY/integrator. Nie ma diagnostycznego seedowania
sprzętu ani przekazywania zaobserwowanych RANDOM/czasów z CPU do modelu.
Host zachowuje A/X/Y/P i wywołuje PLAY w jawnych checkpointach.
Muzyka i banki w tej macierzy są syntetycznymi fixturami; oryginalny jest
kod playera. To nie jest nowy odbiór korpusu rzeczywistych nagrań.

Dwie kontrolne mutacje zostały wykryte: potraktowanie odświeżanego ogona
jako surowych cykli zawodzi na skalarnym czasie RTS; dodanie RDY po
przeliczeniu całego PLAY zawodzi na długości ciągłego przedziału PCM.
Błąd kompilacji ani sanitizer crash nie były liczone jako wykrycie.

Ten etap zastępuje wcześniejszą odmowę refresh w prywatnym bridge;
historyczne opisy tej granicy powyżej dotyczą starszych commitów.
**Nadal otwarte:** automatyczny harmonogram rzeczywistych przerwań/wywołań,
IRQ w dowolnym miejscu programu, publiczne MD1/MD2, pełne seek/reset,
podutwory i końce całych utworów oraz niezależny odbiór sprzętowego PCM.
Obie strony oracle współdzielą model POKEY/PCM; zgodność z oryginalnym
programem nie jest dowodem dokładności analogowej Atari.


Walidacja końcowa: pełne bramki MPT **NASM i PORTABLE — PASS** pod
ASan/UBSan i kontrolą wycieków, z oryginalnym MD1 oraz odświeżanym
split/PLAY/PCM MD2. Oba warianty potwierdzają powyższy bazowy wynik
ciągłego PCM. Oracle NASM przechodzi także ORG $05c2 (1 692 953 ramki)
i ORG $05eb (1 692 860 ramek), przy tej samej liczbie konfiguracji,
PLAY i DAC. Pełne bramki SAP, RMT, LZSS POKEY i VGM POKEY — PASS;
SAP obejmuje dodatkowo oryginalne fastirqst/slowinit/fastdispatch.
Składnia skryptu i `git diff --check` bez błędów.
Logi: `/tmp/sauti-md1-resume-final-{nasm,portable}.log`,
`/tmp/sauti-md1-resume-four.log`, `/tmp/sauti-md1-resume-reloc-{05c2,05eb}.log`
oraz `/tmp/sauti-md1-resume-{tail,play}-mutant.log`.
Równoległe zmiany Opus pozostają poza tym etapem i commitem.


### Przegląd ASAP dla dalszej integracji MD1/MD2 (2026-12-11)

<span style="color: gray;">plan 2026-12-11 — wykorzystać istniejący ASAP szerzej jako wzorzec uruchamiania i testów całych podutworów.</span>

Na prośbę użytkownika ponownie sprawdzono lokalny ASAP `466f966`;
śledzone źródła są niezmienione (lokalny `asapscan` jest plikiem
nieśledzonym). Nie przeniesiono kodu ASAP do Sauti.

| Obszar | Konkretne źródło ASAP | Zastosowanie w dalszej pracy |
| --- | --- | --- |
| Banki towarzyszące | `asap.fu`: `ASAPMptSamples.Load/DoLoad/Relocate` | Zestawy testowe nazw i par: MD1 najpierw D15, potem D8; MD2 D8; granice i relokacja banku, zachowanie przy braku pliku. Sam loader zależy od callbacka dostawcy plików. |
| Uruchomienie MD1/MD2 | `asap.fu`: inicjalizacja playera MPT/MD1/MD2 | Kolejność funkcji oryginału: INIT 0, bank 3, pozycja 2, następnie pętla 5 dla MD1 lub 6 dla MD2; tryb banku w X. Wzorzec do testu spójnego otwierania całego utworu. |
| Ciągły sampler i muzyka | `Call6502Player`, `Call6502PreservingRegisters`, `HandleEvent` | MD1/MD2 zachowują rejestry przy okresowym wywołaniu PLAY+3. Harmonogram przechowuje następny termin i dodaje `114 * GetPlayerRateScanlines()`. To materiał do niezależnego porównania automatycznych wywołań zamiast dalszego ręcznego dobierania checkpointów. |
| Podutwory i seek | `asapinfo.fu`: `ParseMptSong`; `asap.fu`: `PlaySong/SeekSample` | Porównanie pozycji startowych, liczby podutworów i restartu; wyniki nadal należy sprawdzić na rzeczywistych modułach i własnym PCM. |

ASAP w `HandleEvent` dodaje zagregowane dziewięć cykli odświeżania na
linię z wyjątkiem rozpoznanego WSYNC. Nie jest to dowód zgodności każdego
odczytu RDY w naszym natywnym, odświeżanym samplerze. Jego `pokey.fu`
ma też `TODO: TickCycles` przy AUDCTL. Dlatego ASAP przyspiesza głównie
integrację formatów/playerów i testy funkcjonalne; dokładne granice
POKEY/RDY zachowują osobne wzorce. Ten przegląd nie zmienia statusu
publicznych MD1/MD2 ani nie dodaje kolejnej rodziny formatów.


### MD1: wykonanie całej pętli i automatyczny profil PLAY/PCM (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — prywatny pełny wykonawca i jawny automatyczny profil PLAY/PCM zweryfikowane; publiczna integracja MD1 pozostaje otwarta.</span>

Nowe `atari8_mpt_md1_exec.h/.c` opisują własnym stanem pełną pętlę J7/K1
profilu MPT 2.4: rejestry A/X/Y i używane N/Z/C, fizyczny wskaźnik i koniec
próbki, CZYSMP, kanał zapisu, D8/D15, ogon strony i nieaktywne odpytywanie.
Wejście odpowiada kanonicznemu INIT 5 z X=0/1 dla D8/D15 i wejściowym Y=0;
dispatcher pozostawia Y=5. Każdy krok kończy się na rzeczywistej granicy instrukcji. Trzy NOP-y D15
są oddzielnymi instrukcjami. Dwa okna NMOS WSYNC i opcjonalne odświeżanie
obsługują również czas po powrocie z callbacku. Nie wybiera się już jednego
z siedmiu dogodnych checkpointów. Dotychczasowy bridge pozostaje dostępny.

`atari8_mpt_md1_run.h/.c` łączy wykonawcę z natywnym PLAY i rendererem PCM.
Wywołujący podaje pierwszy termin i okres w liniach. Żądanie czeka na
zakończenie aktualnej instrukcji, wraz z RDY; kolejne terminy pozostają
na pierwotnej siatce, bez dryfu o długość callbacku. Zaległe terminy są
obsługiwane przed następną instrukcją samplera. Profil jawnie modeluje
zachowujący rejestry wrapper PHP/PHA/TXA/PHA/TYA/PHA/JSR oraz
PLA/TAY/PLA/TAX/PLA/RTI, po 22 cykle CPU z uwzględnieniem WSYNC/refresh.
Hostowy zapis powrotnego PC nie zużywa w tym profilu cykli CPU.

Każde `run_next` kolejkuje całą instrukcję lub wrapper/PLAY do PCM;
odbiorca opróżnia kolejkę przed kolejnym krokiem. RANDOM i czasy zapisów
wylicza natywny PLAY. STOP pozwala kodowi w locie dojść do RTS K1.
Naturalne EOF polityki TRACK0 publikuje wyłącznie koniec sekwencji przy
zachowanym checkpointcie; dalszym opróżnianiem samplera zarządza odbiorca.
Limit liczby wywołań nadal daje LIMIT, nie jest zamieniany na koniec utworu.
Błędy i brak danych RAM nie konsumują stanu ani wyjścia.

Arytmetyka zegara oraz jądra sterowania/instrumentów nadal używają
istniejącego NASM x86-64, z testowanym wariantem portable. Nowe C opisuje
sterowanie wykonaniem i transakcje; nie przepisano działających jąder C
na asembler ani nie dołączono binarnego playera do produkcji.

| Kontrola | Wynik / zakres |
| --- | --- |
| Obowiązkowy wykonawca | 912 burstów, 8 062 992 instrukcje, 700 416 zgodnych krawędzi DAC względem wcześniej zweryfikowanego zegara burstu; D8/D15, wszystkie fazy raw/refresh, koniec próbki i STOP. |
| Obowiązkowy automatyczny PCM | 8 konfiguracji, 136 wywołań, 5126 zapisów DAC, 69 826 ramek; identyczność chunków 1/37 i ponownego otwarcia, siatka bez dryfu, STOP, naturalny TRACK0 EOF i transakcyjne błędy/kolejki/przepełnienia. |
| Oryginał: instrukcje | 456 konfiguracji, 9 122 280 instrukcji, 293 664 dokładne krawędzie DAC; porównanie PC, A/X/Y, N/Z/C i fizycznego RAM samplera. 2280 jawnych interwencji z czasem podanym przez host; to osobny test, nie dowód automatycznego harmonogramu. |
| Oryginał: automatyczne callbacki i PCM | 306 konfiguracji, 5202 wywołania, 255 828 zapisów DAC, 2 386 438 identycznych ramek; D8/D15, PAL/dokładne NTSC, liniowy/nieliniowy miks, raw/refresh, własny RANDOM; okresy 1/37/156/262/312 linii, wszystkie 114 faz jednego profilu, 29 PC callbacku i 4440 opóźnionych wejść. |
| Niezależność siatki | Oracle utrzymuje własny termin na podstawie oryginalnego CPU i okresu; nie bierze decyzji o wywołaniu z wyniku natywnego run. Prefiks/RTS/suffix, kolejność i wartości zapisów, PCM i stan integratora są porównywane oddzielnie. |
| Rzeczywisty `barymag.md1` + D15 | 1000 automatycznych wywołań, 76 948 zapisów DAC, 962 762 identyczne ramki; PAL/refresh, okres 312 linii, pierwszy termin J7+111 cykli, limit 1000 kończy próbę transakcyjnie. To ograniczony prefiks, nie długość całego utworu. |
| Kontrole ujemne | Mutacja zakotwiczająca termin w końcu callbacku zamiast w siatce zawodzi w teście obowiązkowym. Mutacja początkowego Y=0 zamiast Y=5 zawodzi na pierwszej instrukcji oracle oryginału. Kompilacja obu przechodzi. |
| Sanitizery i integracja | Skupiona bramka z oryginałem i rzeczywistym prefiksem — PASS w NASM i portable pod ASan/UBSan i kontrolą wycieków. Pełna samowystarczalna bramka MPT z dołączonym nowym runnerem — PASS. |

Próba rzeczywista relokuje własną kopię nagłówka banku do wspólnego,
niekolidującego położenia dla modelu natywnego i oryginalnego CPU.
Surowy bank `.d15` nakłada się na moduł `$A000…$B5A2`; jego bezpośrednie
wczytanie niszczyłoby moduł. Ten test potwierdza potrzebę planowania mapy
pamięci przy przyszłym loaderze, zgodnie z regułami omawianymi w ASAP.
Sama biblioteka run nie wybiera ani nie relokuje plików.

Runner: `tests/run_atari8_mpt_md1_exec_tests.sh`, dołączony do bramki MPT.
Opcjonalne `MPT_MD1_REFERENCE_DIR` wskazuje oryginalne `mpt.obx/mpt.labels`;
`MPT_MD1_EXEC_MODULE`, `MPT_MD1_EXEC_BANK` (opcjonalnie
`MPT_MD1_EXEC_BANK_VARIANT`) dodają próbę rzeczywistego prefiksu.
Logi: `/tmp/sauti-md1-exec-final-{nasm,portable}.log` oraz końcowa bramka
`/tmp/sauti-md1-exec-mpt-full.log`; manifest źródeł:
`/tmp/sauti-md1-exec-final-inputs.json`.

To własny wykonawca określonej pętli, nie ogólny interpreter 6502 ani
pinowy model IRQ. Oba końce porównania PCM korzystają ze wspólnego POKEY;
oryginalny player/CPU sprawdza tu natywne sterowanie i czasowanie, nie
analogowy dźwięk sprzętu. Dostęp poza bankiem wymaga jawnego callbacka
pamięci gościa; nie rekonstruujemy jeszcze całego workspace/stack RAM.
Nie ustalono standardowej zgodności pierwszego wywołania z pełnym
dyspozytorem zdarzeń ASAP, automatycznej mapy plików i banków, publicznych
MD1, pełnego seek/reset/podutworów ani końców całych nagrań. MD2 pozostaje
oddzielnym zadaniem. Wcześniejsze wzmianki o braku automatycznych wywołań
opisują historię; obecny profil ma wyżej określony zakres i ograniczenia.

Nie zmieniono wspólnego CPU/POKEY/PCM ani SAP, RMT, LZSS POKEY i VGM POKEY.
Ich wyniki z `02b7ff2a` pozostają wynikami niezmienionych źródeł; nie
powtarzano dużych macierzy innych rodzin dla tej izolowanej zmiany MD1.
Równoległe zmiany Opus pozostają poza etapem.


### MPT/MD1/MD2: kanoniczne obrazy i planowanie pamięci (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — prywatna kanonizacja modułów, relokacja banków i plan mapy pamięci; integracja publicznych MD1/MD2 nadal otwarta.</span>

Przegląd lokalnego ASAP `466f966` przełożył się na własne
`atari8_mpt_load.h/.c`. Komponenty przyjmują parsowane, pożyczone obrazy;
nie czytają plików, nie alokują pamięci ani nie inicjalizują RAM gościa.
Kopia modułu zachowuje 256 bajtów tablic częstotliwości, aliasy instrumentów
i patternów oraz zerowe wskaźniki. Pozostałe wskaźniki, także niezerowe
`FFFF`, są relokowane modulo 65536. Historyczne równo zapisane ścieżki
są składane do długości logicznych bez utraty ostatniego wiersza. Jeśli
logiczna ścieżka wykracza poza fizycznie zapisaną długość, brakujące bajty
otrzymują `FF`, zgodnie z konwersją ASAP. To normalizacja formatu, nie
dowód poprawności muzycznej takiego wejścia.

Nowe jądro `sauti_mpt_relocate.asm` wykonuje relokację słów LE w SSE2,
z zachowaniem nulli, niewyrównanymi wektorami i dokładnym ogonem skalarnym.
Ma osobny wariant portable; nie przepisano istniejącego kodu C.
Obrazy obsługują dokładną operację w miejscu lub rozłączne bufory;
częściowe nakładanie jest odrzucane. Walidacja poprzedza zapis, więc błędy
zachowują wyjście i licznik zapisanych bajtów.

Plan standardowego MPT 2.4 rezerwuje `$0000…$0EFF` dla playera/workspace
oraz `$D000…$FFFF` dla I/O/ROM. Zachowuje bezpieczne adresy albo przenosi
moduł do `$1000`, a bank wybiera w oryginalnym, niskim lub wysokim położeniu.
Nagłówek banku ma 32 bajty przed pierwszą stroną danych. Sprawdzenie kolizji
obejmuje też bajty końcowe pliku banku; brak miejsca daje LIMIT, bez
nadpisywania modułu. Nadal obowiązują pary MPT/MPD bez banku, MD1+D8/D15
i MD2+D8; MD2+D15 jest odrzucane.

| Kontrola | Wynik / zakres |
| --- | --- |
| Jądro NASM kontra portable | 405 696 prób, wszystkie wartości słowa, sześć przesunięć, wyrównania, ogony i wartowniki. |
| Własne obrazy i plan mapy | 80 prób relokacji/normalizacji czterech wariantów; zwarte/padded i brakujące wiersze, aliasy/nulle, operacja w miejscu, kolizje z końcówką banku, brak miejsca i transakcyjne błędy. |
| Niezależny transfer ASAP | 4176 identycznych bajtowo obrazów; cztery warianty, oba układy ścieżek, brakujące wiersze i 256 faz adresu. Opcjonalny oracle korzysta z osobno dostarczonego `asap.c`; źródeł/playera ASAP nie dołączono do produktu. |
| Oryginalny player MD1 | Test rzeczywistego `barymag.md1`+D15 korzysta teraz z tych komponentów zamiast ręcznej relokacji. Moduł pozostaje `$A000…$B5A2`, bank zaczyna dane od `$1000`, nagłówek od `$0FE0`. Wynik ograniczonego prefiksu i profili syntetycznych jest zgodny z tabelą poprzedniego etapu w NASM i portable. |
| Kontrole ujemne | Kompilujące się mutacje usuwające ochronę nulli albo dwa rzeczywiste bajty ścieżki są wykrywane przez testy. |
| Sanitizery | Skupione bramki obrazów (z ASAP) i MD1 (z oryginałem i rzeczywistym prefiksem) przeszły w NASM i portable pod ASan/UBSan/LSan. Pełna samowystarczalna bramka MPT z nowym runnerem również przeszła. |

Runner `tests/run_atari8_mpt_load_tests.sh` jest częścią bramki MPT;
`MPT_ASAP_REFERENCE_DIR` opcjonalnie wskazuje katalog lokalnego ASAP.
Logi: `/tmp/sauti-mpt-load-final-{nasm,portable}.log`,
`/tmp/sauti-mpt-load-md1-{nasm,portable}.log` oraz
`/tmp/sauti-mpt-load-full.log`. Manifest wejść:
`/tmp/sauti-mpt-load-inputs.json`.

Ten etap zastępuje testową relokację opisaną wyżej, lecz nie buduje jeszcze
właściciela strumienia ani pełnego workspace/stack RAM. Nowe prywatne
komponenty są budowane przez bramki MPT, nie dołączone do publicznego
adaptera MPT/MPD. Nadal potrzebne są standardowy harmonogram, publiczne
MD1/MD2, pełne seek/reset, podutwory i weryfikacja całych nagrań. Oba końce
porównań PCM nadal współdzielą POKEY: oracle sprawdza sterowanie i czas,
nie analogowy dźwięk sprzętu. CPU/POKEY/PCM i pozostałe cztery rodziny
nie zmieniły się; równoległy Opus pozostaje poza tym etapem.


### MD1: własność strumienia, reset i seek (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — prywatny strumień MD1 dla jawnego profilu, z kopiami wejść i liniowym reset/seek; domyślny profil, pamięć gościa i adapter publiczny nadal otwarte.</span>

`atari8_mpt_md1_stream.h/.c` łączy plan mapy i kanonizację z wykonawcą
instrukcji, natywnym PLAY i PCM. Strumień posiada kopie modułu, banku i tablic
bass; pierwotne obrazy można zwolnić po otwarciu. Opcjonalny alokator obsługuje
wszystkie trzy alokacje, także sprzątanie przy nieudanym otwarciu. Błąd
alokacji daje LIMIT i zachowuje wskaźnik wyjściowy. Nie dodano binarnego
playera, tablic ASAP ani nowej rodziny formatów.

Otwarcie wykonuje i odrzuca PCM INIT 0/3/2/5, zachowując fazę sprzętu,
ułamkową całkę i historię DC. Pozycja zero oznacza J7, nie początek INIT.
Pierwszy termin jest podawany względem J7, a okres jawnie w liniach,
również dla NTSC. Profil wymaga oryginalnego układu MPT 2.4 poniżej `$0F00`
oraz jawnych adresów/tablic. Nie jest to jeszcze domyślny dyspozytor ASAP.

Reset odtwarza początek bez nowych alokacji. Seek odtwarza od INIT do
żądanej ramki, zachowując fragment aktualnej kolejki, stan instrumentów,
rejestry samplera, RANDOM, fazę PCM i filtr DC. Koszt jest liniowy, bez
cache. Nieudany seek nie zmienia dotychczasowego odtwarzania ani jego
błędu. Dokładne EOF jest poprawnym celem, dalszy cel daje OUT_OF_RANGE.
Zwracany prefiks pozostaje ważny także przy późnym błędzie; błąd jest trwały
do reset/seek. Odczyt zerowej pojemności nie konsumuje stanu.

Jawny STOP opróżnia kod do RTS K1. TRACK0 pozostaje wybraną polityką cięcia
na checkpointcie końca sekwencji, bez sztucznego ogona ani wyciszania.
Limit wywołań daje LIMIT, nigdy EOF. Pozycja startowa jest jawna;
nie dodano automatycznego wykrywania podutworów ani długości.

| Kontrola | Wynik / zakres |
| --- | --- |
| Własny strumień | 16 podstawowych konfiguracji, 137 859 ramek; D8/D15, PAL/dokładne NTSC, raw/refresh, miks liniowy/nieliniowy, aktywny paired-bass, zgodność chunków 1/37 i resetu. Wzorzec powstaje przed nadpisaniem wejściowych modułu, banku i tablic. |
| Seek i końce | Początek, wnętrze, ostatnia ramka i dokładne EOF; porównanie PCM po seek z nieprzerwanym renderem. Nieudany seek za EOF lub do LIMIT zachowuje stan, co sprawdza następny odczyt. Osobne STOP, TRACK0 i wybór pozycji startowej 1. |
| Odmowy | Każdy punkt alokacji, przepełnienie pierwszego terminu, nieobsługiwany układ kodu; późny LIMIT oraz rzeczywisty odczyt brakującej pamięci, bez podstawiania zer. |
| Kontrole ujemne | Kompilujące się mutacje pozostawiające pożyczone tablice bass albo pomijające zastosowanie stanu po seek są wykrywane przez końcowy test. |
| Sanitizery | Skupiona bramka MD1 z oryginałem i rzeczywistym prefiksem — PASS w NASM i portable pod ASan/UBSan/LSan; po wzmocnieniu fixture paired-bass ponownie przeszła sama jednostka strumienia w obu wariantach. |
| Oryginał | Rozszerzony oracle porównuje skrót całego PCM po INIT z właścicielem strumienia w 306 profilach oraz dla ograniczonego rzeczywistego prefiksu MD1+D15 opisanego wyżej. Sprawdza też końcowe EOF/LIMIT. Brakujące odczyty RAM są zapisane z oryginalnego gościa i odtwarzane według adresu/cyklu, nie zastępują przewidywania callbacków ani RANDOM. |

Pozostaje ważne ograniczenie: strumień nie rekonstruuje całego workspace
ani stosu Atari. Odczyty poza bankiem wymagają jawnego, czystego callbacka
z deterministycznym kontekstem ważnym aż do zamknięcia, także podczas
powtórnego seek. Oracle z zapisem odczytów nie dowodzi samodzielności
tej pamięci. Wspólny POKEY obu końców nadal nie stanowi wzorca analogowego.
Nowy komponent jest prywatny i nie jest dołączony do publicznego adaptera
MPT/MPD. MD2 wymaga własnej integracji. Sterowanie nowym strumieniem jest
w C; obliczenia czasu i muzyki nadal wykonują istniejące odpowiednie jądra
NASM/portable, bez mechanicznego przepisywania działającego C.

Runner: `tests/run_atari8_mpt_md1_exec_tests.sh`, już część bramki MPT.
Logi: `/tmp/sauti-md1-stream-final-{nasm,portable}.log` (z oryginałem)
oraz `/tmp/sauti-md1-stream-{nasm,portable}.log` (końcowa próba własności
z aktywnym paired-bass). Kontrole ujemne: `/tmp/sauti-md1-stream-{borrowed-bass,seek}-mutant.log`. Manifest: `/tmp/sauti-md1-stream-inputs.json`.
Wspólne CPU/POKEY/PCM, SAP, RMT, LZSS POKEY, VGM POKEY i równoległy Opus
pozostały poza zmianą; dla tej integracji nie powtarzano ich dużych macierzy.


### Wspólny POKEY: nieterminalny impuls slow-fast (2026-12-11)

Zachowanie impulsu wolnego dzielnika w połączonej parze poprawiono we
wspólnym POKEY. Zakres nowych macierzy, regresji pięciu rodzin i nadal
niepoprawnych diagnostyk opisuje
[plan RMT/SAP](RMT_COMPLETENESS_PLAN.md#rmtsappokey-impuls-slow-fast-w-połączonej-parze-2026-12-11).
Nie zmieniono własności wejść, harmonogramu ani API prywatnego strumienia
MD1; otwarte zadania MD1/MD2 i całych nagrań pozostają aktualne.


### Wspólny POKEY: połączone źródło i zegar filtru (2026-12-11)

Poprawiono próbkowanie filtru przy połączonym źródle, historię jego zegara
podczas zmiany połączenia/STIMER oraz zachowanie nieterminalnych impulsów
podczas łączenia i rozdzielania wolnych par. Zakres nowych regresji oraz
nadal niepoprawne przypadki opisuje
[plan RMT/SAP](RMT_COMPLETENESS_PLAN.md#rmtsappokey-zegar-filtru-niezależny-od-połączenia-źródła-2026-12-11).
Nie zmieniono API ani własności wejść MD1; pełne MD1/MD2 i wcześniejsze
pozostałe ograniczenia rodziny MPT są nadal otwarte.


### Wspólny POKEY: minimalne okresy i powtórzenia STIMER (2026-12-11)

Poprawiono tworzenie wysokiego borrow połączonej wolnej pary podczas
resetu oraz zachowanie wcześniejszych momentów anulowania IRQ przy
powtórzeniach STIMER. Dotyczy istniejącego precyzyjnego profilu;
nie zmienia wyboru profilu ani API MD1/MD2. Zakres nowych regresji oraz
pozostałe błędy opisuje
[plan RMT/SAP](RMT_COMPLETENESS_PLAN.md#rmtsappokey-minimalny-okres-i-powtarzany-stimer-2026-12-11).
Pełna integracja MD1/MD2 i wcześniejsze ograniczenia rodziny MPT pozostają otwarte.


### Wspólny POKEY: terminalne borrow przy zmianie zegara (2026-12-11)

Poprawiono zachowanie terminalnych zdarzeń i pobranego AUDF podczas
przełączania zegara połączonej pary w obu kierunkach. Zakres dowodów,
regresji i nadal błędnych kombinacji STIMER/szybkiego powrotu zegara opisuje
[plan RMT/SAP](RMT_COMPLETENESS_PLAN.md#rmtsappokey-propagacja-terminalnego-borrow-przy-zmianie-zegara-2026-12-11).
Nie zmieniono API ani własności wejść MD1; pełna integracja MD1/MD2
oraz wcześniejsze ograniczenia rodziny MPT pozostają otwarte.


### Wspólny POKEY: diagnostyka szybkiego powrotu zegara (2026-12-11)

Dodano osobną, nadal nieprzechodzącą macierz dwóch zmian zegara połączonej
pary z odstępem 0…8 cykli. Osobno mierzy przebieg, zatrzaski i wybrane IRQST;
wyniki i odrzucony prototyp opisuje
[plan RMT/SAP](RMT_COMPLETENESS_PLAN.md#rmtsappokey-macierz-szybkiego-powrotu-zegara-2026-12-11).
Kod produkcyjny i wcześniejsze dowody MPT nie zmieniły się w tym etapie;
pełna integracja MD1/MD2 oraz pozostałe ograniczenia są nadal otwarte.


### Wspólny POKEY: odwrotne zapisy bez upływu cyklu (2026-12-11)

Dokładna zmiana i powrót bitu zegara jednej połączonej pary, bez cyklu
lub innego skutecznego zapisu, zachowują wcześniejszy stan timerów.
Zakres, koszty wewnętrznego stanu i wciąż błędne powroty po upływie czasu
opisuje [plan RMT/SAP](RMT_COMPLETENESS_PLAN.md#rmtsappokey-odwrotne-zapisy-zegara-bez-cyklu-2026-12-11).
Nie zmieniono API MD1/MD2; pełna integracja samplerów i pozostałe
ograniczenia rodziny MPT nadal są otwarte.


### Wspólny POKEY: powrót zegara po upływie cykli (2026-12-11)

Poprawiono konwersję oczekujących borrow, reload i próbek filtru przy
powrocie zegara już połączonej pary. Dawna macierz odstępów 0…8 jest teraz
zgodna w obu kierunkach; zakres rozszerzonych i długich prób oraz osobne
nadal błędne kombinacje STIMER/łączenia par opisuje
[plan RMT/SAP](RMT_COMPLETENESS_PLAN.md#rmtsappokey-powrót-zegara-po-upływie-cykli-2026-12-11).
Pełna bramka MPT przeszła w NASM i portable pod ASan/UBSan/LSan.
Nie zmieniono API MD1/MD2; pamięć gościa, domyślne profile, integracja
publiczna i wcześniejsze ograniczenia samplerów pozostają otwarte.


### Wspólny POKEY: STIMER i zachowany zegar filtru (2026-12-11)

Zweryfikowano zawężoną poprawkę drugiej, spóźnionej próbki filtru 2 po STIMER
przecinającym zachowane wysokie zdarzenie po slow→fast. Wyniki przed/po,
owe obowiązkowe odciski, otwarte 224 przypadki IRQ w przeciwnym kierunku
i stan bramek są w
[planie RMT/SAP](RMT_COMPLETENESS_PLAN.md#rmtsappokey-stimer-po-zmianie-zegara-a-filtr-2-2026-12-11).
API, profil i pamięć gościa MD1/MD2 pozostają poza tą zmianą.

Końcowa wersja v2 zachowuje próbki przy zmianach routingu podczas STIMER;
pełne MPT NASM/portable i pozostałe cztery rodziny przeszły z sanitizerami.
224 błędy wybranych IRQ po fast→slow pozostają osobnym etapem, a pełna
integracja MD1/MD2 nadal jest otwarta.


### Wspólny POKEY: końcowy takt STIMER i IRQ wolnego zegara (2026-12-11)

Poprawiono anulowanie IRQ po fast→slow: końcowy takt STIMER nie wymaga
już, aby timer nadal używał szybkiego zegara. Obowiązkowe odciski i pełna
macierz 656 640 przypadków sprawdzają także wszystkie dawne 224 błędy IRQ.
MPT NASM/portable i pozostałe cztery rodziny przeszły z sanitizerami;
zakres oraz nadal otwarte łączenie par opisuje
[plan RMT/SAP](RMT_COMPLETENESS_PLAN.md#rmtsappokey-anulowanie-irq-stimer-po-przejściu-na-wolny-zegar-2026-12-11).
Pełna integracja MD1/MD2, pamięć gościa i wcześniejsze ograniczenia pozostają otwarte.


### MD1: własna strona zerowa i żywy workspace (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — prywatny obraz strony zerowej i żywy workspace MD1 zweryfikowane bez zewnętrznego śladu RAM; pełna pamięć i publiczna integracja pozostają otwarte.</span>

Prywatny strumień MD1 z pustym `guest_read` rekonstruuje teraz stronę
zerową zimnego profilu MPT 2.4. Opcjonalne `initial_low_ram` wskazuje 236
bajtów `$00…$EB`, kopiowanych przy otwarciu; brak wejścia oznacza zimny
początek z zerami tego obszaru. Reset i liniowy seek korzystają z własnej
kopii. Jawny callback zachowuje wcześniejsze pierwszeństwo i kontrakt
czystego odczytu `(kontekst, adres, cykl)` — nie zmieniono jego semantyki.
Adresy poza stroną zerową, których nie obsługuje bank ani jawny callback,
nadal dają UNSUPPORTED, bez podstawiania zer.

| Obszar | Stan odtwarzany natywnie |
| --- | --- |
| `$EC/$ED` | Ostatni wskaźnik instrumentu kanału 0 po normalnym PLAY; po STOP wskaźnik ścieżki, która go wywołała. |
| `$EE/$EF` | Wskaźnik ostatniej zwykłej nuty, zachowany przez sample-trigger i późniejsze odtwarzanie. |
| `$F0…$F3`, `$F4…$F7` | Fizyczne cache AUDZER i pozycje obwiedni; STOP zachowuje wcześniejsze bajty. |
| `$F8`, `$FC/$FD` | Żywy koniec sampla, zerowy dolny bajt i bieżąca strona wskaźnika samplera. |
| `$F9…$FB` | Zimny stan MD1, nieużywany przez jego pętlę samplera. Nie jest to model MD2. |
| `$FE/$FF` | Adres nagłówka banku użyty przez INIT 3. |

Sekwencer publikuje prywatne `stop_channel`, ważne tylko przy jawnym STOP.
To potrzebne do zachowania rzeczywistego scratch-pointer; wcześniejszy
prototyp zatrzymał się na `$EC` po STOP, zamiast zakładać, że zostaje tam
ostatni instrument. Dodano testy STOP z czterech ścieżek, w czterech
wariantach rodziny i przez bezpośrednie FE oraz FF z ujemną pozycją.
Nowe funkcje w `atari8_mpt_md1_run.c` projektują stan z zakończonych
natywnych callbacków i żywego samplera; nie wykonują ani nie dołączają
oryginalnego kodu playera. Sterowanie jest w C; dotychczasowe odpowiednie
jądra muzyki i czasu pozostają w NASM/portable, bez mechanicznej konwersji.

Audyt oryginału potwierdził, że wcześniejsze 306 profili trafiło na 256
odczytów poza bankiem z dziewięciu adresów, wszystkie równe zero.
Kontrolowany niezerowy początek `$00…$EB` dał 254 niezerowe odczyty.
Dalsze odstępy 250/256/266 linii ujawniły także niezerowe `$EF/$F5/$FF`
aktywnego workspace. Dlatego zwykłe zerowanie brakującej pamięci nie
stanowi rozwiązania. Audyt: `/tmp/sauti-md1-guest-audit/{summary,workspace-cases}.json`.

Nowy tryb zewnętrznego oracle `run-memory` obejmuje 64 konfiguracje:
D8/D15, PAL/dokładne NTSC, raw/refresh, zimne/niezerowe początkowe RAM
oraz okresy 37/250/256/266 z pierwszym wywołaniem po 74 cyklach.
Oryginał otrzymuje taki sam kanoniczny adres nagłówka banku jak własny
strumień; wcześniejsze przypadki z jawnym callbackiem zachowano.
Wartości wszystkich 20 bajtów workspace są porównywane po każdej
instrukcji. Własny strumień działa w tym trybie bez callbacka i bez
odtwarzania zapisanych odczytów RAM. Porównuje cały PCM oraz reset po
nadpisaniu wejściowej pamięci. Zoptymalizowany test przeszedł: 1088
wywołań, 643 352 ramki, 16 odczytów gościa/14 niezerowych, w tym 12
niezerowych odczytów workspace. Końcowe testy pod ASan/UBSan/LSan potwierdziły te wyniki
w NASM i portable.

Samowystarczalne próby obejmują 32 konfiguracje własnej strony zerowej,
319 300 ramek, porcji 1/37, reset i seek/EOF; dwa przypadki rzeczywiście
zmieniają PCM po zmianie początkowego RAM. Jawna odmowa callbacka nadal
sprawdza sticky UNSUPPORTED. Granice odczytów i nieudana aktualizacja
workspace zachowują wyjście/stan. Dotychczasowe testy strumienia pozostają.

To nie jest pełna pamięć Atari: stos, obraz kodu drivera, I/O i odczyty
innych adresów nadal wymagają dalszego modelu lub jawnego dostawcy.
Publiczny adapter MD1 i integracja MD2 pozostają otwarte. SAP/RMT,
LZSS POKEY, VGM POKEY i wspólny POKEY nie zmieniają się w tym etapie;
nie powtarzano ich szerokich macierzy. Równoległy Opus pozostaje poza zmianą.

Runner: `tests/run_atari8_mpt_md1_exec_tests.sh`, już część bramki MPT;
opcjonalny oryginał wymaga `MPT_MD1_REFERENCE_DIR` lub `MPT_REFERENCE_DIR`.
Logi: `/tmp/sauti-md1-zero-page-final-{nasm,portable}.log` (PASS),
`/tmp/sauti-md1-guest-audit/owned.log` (optymalizowany oracle).
Manifest źródeł, testów i wzorców: `/tmp/sauti-md1-zero-page-inputs.json`.


Skupione bramki MD1 z oryginalnym odtwarzaczem i rzeczywistym prefiksem
przeszły w NASM i portable pod ASan/UBSan/LSan. Nowe 64 profile bez
replay RAM mają taki sam wynik jak test zoptymalizowany powyżej;
dotychczasowe 306 profili zachowuje jawną ścieżkę callbacka i także
sprawdza już wszystkie 20 bajtów workspace. Barymag MD1+D15 nadal
przechodzi ograniczony prefiks 1000 callbacków / 962 762 ramek.
To osobny test z dotychczasowym jawnym profilem gościa, nie odbiór całego utworu.
Pełna bramka rodziny MPT/MPD/MD1/MD2 przeszła sekwencyjnie
w NASM i portable pod ASan/UBSan/LSan; logi `/tmp/sauti-md1-zero-page-family-{nasm,portable}.log`.

Trzy kompilujące się kontrole ujemne zawodzą: podstawianie zer za stronę
zerową w strumieniu nie zgadza się z oryginalnym PCM; pominięcie kopii
początkowego RAM usuwa wymagany wpływ seeda na PCM; zgłaszanie zawsze
ścieżki 0 jako źródła STOP łamie test czterech źródeł. Logi:
`/tmp/sauti-md1-zero-page-{zero,seed,stop}-mutant.log`.


Końcowa weryfikacja tego etapu: skupione bramki z oryginałem i pełne
bramki rodziny MPT w obu wariantach — PASS pod ASan/UBSan/LSan.
Wszystkie 374 zamrożone wejścia źródeł, testów i wzorców pozostały
niezmienione podczas końcowych pomiarów. Porównanie oryginalnego CPU
z natywnym playerem używa wspólnego POKEY; nie jest wzorcem analogowego
DAC. Nie zaliczamy stosu, kodu drivera, I/O ani publicznych MD1/MD2.
Końcowy snapshot z dokumentacją: `/tmp/sauti-md1-zero-page-final-inputs.json`.


### MD1: fizyczne odczyty posiadanych obrazów wejścia (2026-12-11)

<span style="color: #006A4E;">wykonane 2026-12-11 — mapa posiadanych obrazów modułu i banku zweryfikowana z ASAP oraz konsumentem MD1 w NASM i portable; pozostała pamięć i integracja publiczna nadal otwarte.</span>

Domyślny dostawca pamięci prywatnego strumienia MD1 po stronie zerowej
korzysta teraz także z własnych kanonicznych obrazów modułu i banku.
Moduł mapuje sam payload pod adresem załadowania — sześć bajtów nagłówka
pliku nie należy do pamięci Atari. Bank mapuje cały plik od adresu
nagłówka: 32 bajty deskryptorów, dane sampli i zachowane końcowe bajty.
Jawny callback nadal ma wcześniejsze pierwszeństwo. Luki w mapie,
stos, obraz drivera i I/O pozostają nieodtworzone, bez podstawiania zer.
To dalsza prywatna integracja MD1, nie pełna pamięć Atari ani publiczny dekoder.

`atari8_mpt_image_read` jest wspólnym, niemutującym czytnikiem obrazów
rodziny MPT. Odrzuca zawijanie zakresu, nakładanie obrazów, brak wymaganych
buforów i odczyty luk, zachowując bajt wyjściowy przy odmowie. Korzysta
z rozmiarów plików planu; nie ogranicza banku do logicznych sampli.
Nie alokuje pamięci ani nie zmienia mapy podczas odtwarzania. Strumień
korzysta z obrazów skopiowanych już przy otwarciu, również po reset/seek.
Sterowanie mapą pozostaje w C; odpowiednie dotychczasowe jądra muzyki
pozostają w NASM/portable, bez mechanicznego przepisywania C.

| Kontrola | Wynik / zakres |
| --- | --- |
| Mapa całej przestrzeni adresowej | 16 układów czterech wariantów rodziny, compact/padded i missing-row; 1 048 576 odczytów, wszystkie luki, brak banku, nagłówki/dane/trailing, ostatni bajt FFFF, odrzucenie kolizji/wrap/braku wejścia — PASS w NASM i portable pod ASan/UBSan/LSan. |
| Niezależny ASAP | 4176 zgodnych obrazów; dodatkowo 2 204 928 bajtów fizycznego payloadu zgadza się z osobnym serializerem ASAP przy tych adresach. Sprawdza też granice luk i wyłączenie nagłówka pliku. PASS z sanitizerami w obu wariantach; ASAP i jego player nie są dołączone do produktu. |
| Kontrole ujemne | Kompilujące się mutacje mapujące nagłówek pliku zamiast payloadu albo dopuszczające bajt za końcem modułu zawodzą w nowej jednostce. |
| Własny strumień i oryginał MD1 | Skupiona bramka NASM z oryginałem przeszła, w tym 64 profile własnej pamięci bez replay. Portable również przeszło pod ASan/UBSan/LSan. To zachowanie wcześniejszego zakresu PCM; nowa mapa statycznych obrazów nie jest dowodem całych utworów przechodzących przez nieznany stos lub kod. |

Nie zmieniono wspólnego POKEY/CPU/PCM, SAP/RMT, LZSS ani VGM. Ostatnia
pełna bramka rodziny MPT dotyczy poprzedniego etapu; w tym etapie właściwe
kontrole obejmują zmieniony loader i jego konsumenta MD1. Publiczne MD1/MD2,
pełne pamięci i rzeczywiste całe utwory nadal pozostają otwarte.
Równoległy Opus pozostaje poza zmianą.

Logi: `/tmp/sauti-md1-image-memory-load-{nasm,portable}.log`,
`/tmp/sauti-md1-image-memory-md1-{nasm,portable}.log`,
`/tmp/sauti-md1-image-memory-{file-header,end}-mutant.log`.
Manifest źródeł, testów i wzorców: `/tmp/sauti-md1-image-memory-inputs.json`.


Końcowe bramki obrazów z ASAP i skupione MD1 z oryginalnym odtwarzaczem
przeszły w NASM i portable pod ASan/UBSan/LSan. Wszystkie 376 zamrożonych
wejść źródeł, testów i wzorców pozostały niezmienione podczas pomiarów.
Próba FFFF sprawdza granicę czytnika obrazów; standardowy plan odtwarzania
nadal rezerwuje I/O/ROM od D000 i nie emuluje urządzeń tym odczytem.
Końcowy snapshot z dokumentacją: `/tmp/sauti-md1-image-memory-final-inputs.json`.


### MD2: sampler zatrzymywany pomiędzy dowolnymi instrukcjami K2–K8 (2026-12-12)

Dotychczasowe begin/resume dzieliło parę tylko po pierwszym zapisie
AUDC3. To nie wystarcza do pełnego harmonogramu MD2: PLAY może wejść
pomiędzy instrukcje dodawania kursora, odczyt próbki, pętlę VCOUNT lub
oddzielne modyfikacje obu opkodów perkusji. Nowy prywatny
`atari8_mpt_md2_exec.h/.c` zachowuje taki częściowy stan.

Wykonawca obejmuje wszystkie 32 pozycje instrukcji K2–K5 i 27 K6–K8.
W trakcie jego działania nie wolno używać na tym samym stanie funkcji
całej pary ani begin/resume; częściowe flagi i rejestry należą do wykonawcy.
Końcowy RTS pętli oznacza `returned` i znacznik PC=FFFFh; pamięć stosu
nie jest przez ten model odtwarzana.
Przechowuje A/X/Y, pełny rejestr P w trybie binarnym, PC, wewnętrzny
adres powrotu K6, ułamkowy kursor melodii, kursor/licznik stron perkusji,
obie osobne flagi STA/LDA i tryb powtarzania. ADC aktualizuje również
V; BIT zmienia N/V/Z. Ma to znaczenie dla przyszłego wrappera zachowującego
P, nawet gdy bieżąca pętla nie rozgałęzia się od V. Tryb dziesiętny jest
jawnie odrzucany. Każde wywołanie wykonuje jedną pełną instrukcję.

VCOUNT jest odczytywany na ostatnim fizycznym takcie instrukcji.
Rozgałęzienia uwzględniają przekroczenie strony kodu, lookup — strony
tablicy, a adresowanie pośrednie — strony danych. Opóźnienia refresh
korzystają z istniejącego jądra NASM / portable `sauti_atari8_cpu_clocks`.
Sterowanie instrukcjami pozostaje w C; nie przepisywano mechanicznie
działających jąder. Nie dodano alokacji, ABI publicznego ani binarnego
playera do produktu.

Odczyt sampla szuka najpierw w niemutowalnych obszarach banku. Brakujący
bajt wymaga jawnego callbacka z adresem i fizycznym czasem odczytu.
Dotyczy to także odczytu D207 po zamianie STA na LDA, mimo że nie emituje
on DAC. Nie podstawia się zera. Pauza zachowuje rejestry i częściowo
zmieniony stan; sam czas wywołania PLAY pozostaje jawny. Trigger perkusji
ustawia obie flagi zapisu, ale jej naturalny koniec zmienia je oddzielnie,
tak jak dwie instrukcje oryginału. Błędy, nieznany PC, brak RAM i overflow
zachowują stan oraz wyjście.

Otwarcie wymaga już zainicjalizowanego/wyzwolonego samplera, adresów
K2/K6/DAC oraz jawnego zegara. Zaczyna na K2 z Y=0, neutralnymi A/X i
P=20h; wywołujący może podać znane rejestry rzeczywistego wejścia.
To nie jest natywny INIT 6, automatyczny harmonogram PLAY, emulacja stosu
ani publiczny adapter. Moduł/bank i kontekst callbacka są pożyczone.

Weryfikacja obejmuje:

| Kontrola | Zakres |
| --- | --- |
| Samowystarczalny test | 13 680 pary, 1 447 632 instrukcje i 41 040 zapisów DAC zgodnych z dotychczasowym modelem czasowanej pary; PAL/NTSC, raw/refresh, wszystkie 114 faz linii, początek i koniec ramki obrazu, trzy układy kodu, crossing tablicy, końce próbek, puste sloty, zawinięcie kursora FFFF→0000 i licznika stron 0→255; krok 01C1h sprawdza także ustawienie V przez BIT/ADC. Testuje też transakcyjność błędów, odmowę brakującego RAM i ponowienie odczytu D207. |
| Oryginalny player 6502 | W podstawowym układzie 6384 konfiguracje, 1 306 372 instrukcje, 35 568 zapisów DAC i 218 880 jawnych pauz. Po każdej instrukcji porównuje PC, A/X/Y, pełny P, czas, oba kursory, ułamek, inkrementy, końce stron i osobne opkody perkusji. Osiągnięcie wszystkich 32+27 pozycji jest wymagane, nie tylko raportowane. |
| PCM przez kolejkę | 63 686 dokładnie zgodne ramki w podstawowym układzie, przy 8/48/192 kHz, PAL/exact NTSC, mieszaniu liniowym/nieliniowym i raw/refresh, także po pauzach i zmianach próbki/lookupu. Porównuje też stan integratora; oba tory używają wspólnego POKEY, więc nie jest to niezależny wzorzec analogowego DAC. |
| Kontrola ujemna | Wariant kasujący obie flagi perkusji już przy pierwszej instrukcji STA nadal przechodzi test całych par. Wzorzec instrukcyjny odrzuca go przy różnicy `8D/AD` kontra `AD/AD`, zanim doszedłby do kolejnego DAC. To sprawdza dodatkową obserwowalność stanów pomiędzy instrukcjami. |

Źródłem semantyki był lokalny ASAP `466f96690aefeb09e51706b793f62a16f87644f0`,
`6502/mpt.asx` oraz `Call6502PreservingRegisters` w `asap.fu`. Oryginał,
jego dwie relokacje i etykiety pozostają zewnętrzne. Native nie otrzymuje
zaobserwowanych czasów CPU; jawne odczyty poza bankiem w tym teście
korzystają jednak z pamięci/POKEY maszyny wzorcowej. Nie jest to dowód
własnej pełnej pamięci gościa ani zgodności pełnego dispatchera ASAP.
Pauzy i zmiany stanu są jawnie wstawiane w obu torach; ten test nie
zastępuje niezależnego odbioru całego PLAY/IRQ.

Nowa skupiona bramka `tests/run_atari8_mpt_md2_exec_tests.sh` jest częścią
`tests/run_atari8_mpt_tests.sh`. Opcjonalny wzorzec wymaga
`MPT_REFERENCE_DIR` (mpt.obx/mpt.labels); `ATARI8_MPT_MD2_EXEC_OUT` pozwala
izolować jej wyniki. Zwykła bramka nie potrzebuje zewnętrznego playera.
Następny brak to połączenie INIT, wrappera i automatycznego PLAY z tym
wykonawcą oraz własną pamięcią gościa; potem publiczny dekoder,
podutwory i pełne utwory. Nie dodano nowej rodziny formatów.

Wstępny audyt MD1 wykonał również ograniczony rzeczywisty prefiks bez
replay RAM. Porównanie strumienia przeszło, lecz tymczasowy test zakończył
się kodem 1 na końcowym warunku pokrycia odczytów workspace (ten utwór
nie wygenerował wymaganych odczytów). Nie zaliczamy tej próby jako PASS
ani ukończenia pamięci MD1. Log: `build/md1-public-audit/real-owned.log`.
To nie ujawniło nowej podstawy do zastępowania brakujących adresów zerami.


Audyt adaptera publicznego: `maktabasauti_mpt.c` nadal przyjmuje wyłącznie
warianty MPT/MPD. `maktabasauti_host_t` mapuje jeden reader i nie ma jeszcze
interfejsu zasobów towarzyszących dla banku D8/D15. Oprócz samplera i
harmonogramu konieczna będzie więc jawna ścieżka dostarczenia banku przez
hosta, zgodna z zasadą wejścia wyłącznie przez usługi hosta. W tym etapie
nie rozszerzono tego ABI ani nie dodano operacji plikowych do kodeka.


Końcowy odbiór: pełna bramka MPT/MPD/MD1/MD2 oraz skupiona MD2 z
oryginałem zakończyły się kodem 0 pod ASan/UBSan/LSan w NASM i portable.
Po ostatnim rozszerzeniu wektorów wszystkie kontrole końcowe powtórzono
na niezmienionych źródłach. Wzorzec instrukcyjny wymaga obu wyników BCC,
BNE i BMI w K6. Jeśli dane położenie kodu przecina stronę, wymaga też
rzeczywiście wykonanego skoku przez tę granicę. Przypadek kontynuacji
sampla przez stronę jest oddzielny od jego końca; zawinięcie FFFF→0000
sprawdza ścieżkę zakończenia.

Dwa dodatkowe układy złożono lokalnym xasm 3.3.0 bezpośrednio ze źródła
ASAP, zmieniając wyłącznie ORG. Świeży wariant 0500h jest bajtowo
identyczny z dotychczasowym mpt.obx. Każdy poniższy wynik jest taki sam
w NASM i portable; każdy obejmuje 6384 konfiguracje i 39 216 zapisów DAC.

| ORG playera | Instrukcje oryginału/native | Dokładne ramki PCM | Szczególny zakres |
| --- | ---: | ---: | --- |
| 0500h | 1 306 372 | 63 686 | układ bazowy |
| 05c2h | 1 305 060 | 63 688 | crossing gałęzi pary |
| 05ebh | 1 306 372 | 63 686 | druga relokacja całego playera |
| 0564h | 1 304 536 | 63 697 | K6=DD9h  wykonany BMI przez stronę |
| 0570h | 1 301 424 | 63 698 | K6=DE5h  wykonane BCC i BNE przez stronę |

Materiały: `build/md1-public-audit/accepted-{0,1}.log`,
`accepted-{0,1}-{05c2,05eb,0564,0570}.log`,
`accepted-family-{0,1}.log`, `mutant-{unit,reference}.log` oraz
`inputs.json`. Wszystkie 389 zamrożonych wejść źródeł, testów, jąder
NASM/portable i wzorców pozostało niezmienionych podczas końcowego odbioru.
Źródła, wyniki i obrazy zewnętrznego playera nie są pakowane do produktu.
SAP, RMT, LZSS POKEY, VGM POKEY i ich wspólny rdzeń nie zmieniły się
w tym etapie; ostatni ich pełny odbiór pozostaje w etapie `8dfecdb5`.
Nie powtarzano ich szerokich macierzy bez zmiany konsumenta lub rdzenia.
Równoległy Opus i AyoOS pozostają poza zmianą. Cel pięciu rodzin jest
nadal otwarty, a nowy wykonawca MD2 pozostaje komponentem prywatnym.


### MD2: automatyczna siatka PLAY z zachowaniem częściowego samplera (2026-12-12)

Prywatny `atari8_mpt_md2_run` łączy wykonawcę instrukcyjnego z czasowanym
PLAY i kolejką PCM. Przyjmuje zainicjalizowany stan na granicy instrukcji,
pierwszy termin oraz okres w liniach po 114 taktów. Termin przesuwa się
od poprzedniego terminu, a nie od końca PLAY. Wywołanie czeka na koniec
bieżącej instrukcji; zaległe wywołania wykonują się przed następną.
To jawna siatka hosta, nie sprzętowy IRQ ani kompletny dispatcher ASAP.

Wrapper odpowiada `Call6502PreservingRegisters`: 22 cykle CPU wejścia
PHP/PHA/TXA/PHA/TYA/PHA/JSR i 22 wyjścia PLA/TAY/PLA/TAX/PLA/RTI.
Refresh oblicza istniejące jądro NASM/portable. A/X/Y, pełny binarny P,
PC i wewnętrzny powrót K6 pozostają zachowane; do PLAY trafiają aktualne
kursory samplera. Nowy trigger aktualizuje próbkę, ale PLAY bez triggera
zachowuje osobne opkody perkusji, także mieszaną parę STA/LDA. Nowy
wiersz DAC zaczyna obowiązywać dopiero po PLAY. Logika sterująca pozostaje
w C; nie przepisywano działających jąder na asembler.

STOP wyłącza kolejne wywołania PLAY i kończy pozostałe instrukcje samplera,
wraz z zapisami DAC i końcowym RTS. Polityka skończonego końca TRACK0
publikuje wyłącznie metadane końca sekwencji przy należnym PLAY, bez
wykonania kolejnego interwału. Inne błędy zachowują cały stan, PCM,
termin i wyjście. Brak tablic/RAM, niedrenowana kolejka, przekroczenie
limitu wywołań oraz overflow czasu/pozycji są testowane oddzielnie.

Odczyty POKEY korzystają z kopii własnego rdzenia przesuniętej do końca
fizycznego taktu odczytu. VCOUNT i jego lustra używają rzeczywistej fazy
PAL/NTSC, w tym pojedynczego slotu końca ramki. Znany bezczynny bajt
playera ma jawną wartość. Pozostałe odczyty spoza banku wymagają czystego
callbacka pamięci; nie są zastępowane zerami. Nie odtworzono stosu,
workspace ani pełnego obrazu pamięci gościa.

Źródłem semantyki są lokalne `asap.fu` i `6502/mpt.asx` ASAP
`466f96690aefeb09e51706b793f62a16f87644f0`. Sonda oryginału samodzielnie
wykonuje INIT oraz wrapper i PLAY na CPU 6502; terminy i rejestry nie
pochodzą z native. Zewnętrzny player otrzymuje własne syntetyczne utwory,
bank, tablice wysokości i DAC. Nie dołączono obcych bajtów do produktu.

| Kontrola | Wynik i ograniczenie |
| --- | --- |
| Dziesięć zapisanych wzorców | 45 720 ramek PCM i 6986 zapisów, hashe zdarzeń i stanu; 8/44,1/48/192 kHz, PAL/NTSC, raw/refresh, liniowe/nieliniowe mieszanie, odczyt blokami 1/37 i ponowne otwarcie. Jawna zimna mapa testowej RAM obejmuje wyłącznie określone obszary, bez stosu i workspace playera. |
| Częściowy stan przy PLAY | Osobny przypadek STA/LDA po zakończeniu dolnej połowy perkusji oraz K6 po TAY z Y różnym od zera; sprawdzany powrót wewnętrzny, kursory, rejestry i PCM. |
| Opcjonalny oryginał | Układ bazowy: 170 konfiguracji, 1360 wywołań PLAY, 4 606 796 instrukcji samplera i 495 760 dokładnych ramek PCM. 1071 opóźnionych wejść i 34 różne PC przy callbackach; nie wszystkie 59 pozycji wykonawcy. Pozostała RAM jest w tej sondzie pobierana z maszyny wzorcowej (30 539 odczytów), więc nie dowodzi własnej kompletnej pamięci. |
| Ujemne kontrole | Wymuszone resetowanie obu opkodów przy każdym PLAY odrzuca wzorzec nr 8. Cofnięcie odczytu POKEY o takt odrzuca test POTGO. Generator `--golden` daje identyczne dziesięć wzorców także po zastąpieniu wszystkich wywołań native RUN odmową: wartości nie pochodzą z natywnego harmonogramu. |

PCM oryginału i native korzysta ze wspólnego modelu POKEY Sauti;
porównanie nie jest pomiarem analogowego sprzętu. Nie obejmuje pełnych
rzeczywistych nagrań, własnej pamięci, podutworów ani publicznego seek/reset.
Test nie zastępuje pełnego dispatchera ASAP. MD1 nie zmienia się w tym etapie.

Skupiony runner `tests/run_atari8_mpt_md2_run_tests.sh` jest włączony do
pełnej bramki MPT. `MPT_REFERENCE_DIR` wskazuje zewnętrzne mpt.obx/mpt.labels;
`ATARI8_MPT_MD2_RUN_OUT` izoluje wyniki, a `PORTABLE=1` wybiera jądra C.
Bez tych plików uruchamia się samowystarczalny test zapisanych wzorców.

Pozostają: integracja INIT i domyślnego harmonogramu, własna pamięć gościa,
pełne utwory/banki, seek/reset/podutwory oraz adapter publiczny MD1/MD2.
ABI hosta nadal wymaga osobnego rozwiązania dostarczania banków D8/D15;
nie zmieniono go tutaj. SAP, RMT, LZSS POKEY, VGM POKEY i wspólny rdzeń
nie zostały zmienione; ostatni ich pełny odbiór to `8dfecdb5`.
Równoległy Opus i AyoOS pozostają poza zmianą. Cel pięciu rodzin jest otwarty.

Końcowy odbiór: pełna bramka MPT oraz skupiony RUN z oryginałem w pięciu
układach przeszły pod ASan/UBSan/LSan w NASM i portable (kody wyjścia 0).
Każdy układ obejmuje 170 konfiguracji i 1360 wywołań; wyniki obu jąder
są identyczne:

| ORG playera | Instrukcje samplera | Dokładne ramki PCM | Różne PC callbacków |
| --- | ---: | ---: | ---: |
| 0500h | 4 606 796 | 495 760 | 34 |
| 05c2h | 4 590 044 | 495 771 | 33 |
| 05ebh | 4 606 338 | 495 759 | 35 |
| 0564h | 4 596 380 | 495 781 | 36 |
| 0570h | 4 585 254 | 495 759 | 38 |

Materiały lokalne: `build/md2-grid-audit/accepted-{0,1}.log`,
`accepted-{0,1}-{05c2,05eb,0564,0570}.log`, `accepted-family-{0,1}.log`,
`negative-{flags,io,disabled}.log`, `goldens-final.txt` i `inputs.json`.
395 wejść innych niż dokumentacja (źródła, testy, jądra i wzorce)
pozostało niezmienionych podczas końcowych testów. Manifest obejmuje też
README, uzupełniany osobno dokumentacją wyników. `sh -n` i
`git diff --check` przechodzą. Nie powtarzano szerokich macierzy pozostałych
rodzin bez zmiany ich kodu lub wspólnego rdzenia.


### MD2: własna strona zerowa jako dane próbek (2026-12-12)

Prywatny `atari8_mpt_md2_memory` usuwa zależność od RAM maszyny wzorcowej
w dotychczasowym przebiegu RUN. Audyt adresów oryginału pokazał, że jego
30 539 dodatkowych odczytów w bazowej macierzy trafia w stronę zerową.
Nie należy zastępować ich ogólnym zerem: samplery mogą czytać także własne
wskaźniki, ułamek i zmienne po wywołaniu PLAY.

Model utrzymuje jawne 256 bajtów początkowej strony zerowej. NULL przy
otwarciu oznacza określony zimny obraz wypełniony zerami, zgodnie z ładowaniem
ASAP, a nie fallback dla dowolnego nieznanego adresu. FE/FF zawiera rzeczywisty
adres nagłówka banku. Dynamiczne F8..FD są odczytywane z bieżącego wykonawcy:
licznik stron perkusji, ułamek melodii i oba wskaźniki. Także pomiędzy dolnym
i górnym zapisem kursora odczyt pokazuje aktualny częściowy stan.
Inicjalizacja stanu muzycznego/samplera pozostaje obowiązkiem wywołującego.

Po udanym PLAY aktualizuje się EC/ED (ostatni wskaźnik), EE/EF (ostatni
normalny note setup), AUDZER i LICSLP dla kanałów 0/1. Kanały samplera 2/3
nie wykonują tej ścieżki instrumentów. Brak aktywnego instrumentu nie
zapisuje LICSLP. STOP zachowuje workspace strony zerowej oprócz wskaźnika
ścieżki, która go wywołała; finite EOF nie stosuje kolejnej ramki PLAY.
Odmowa aktualizacji zachowuje cały model, a nieznany adres nie zmienia
wyniku odczytu. Komponent nie alokuje pamięci ani nie rozszerza ABI.

Źródło semantyki: lokalny ASAP
`466f96690aefeb09e51706b793f62a16f87644f0`, `Load`/`PlaySong` w `asap.fu`
oraz `newdzw`, `dzwiek`, `INIC2`, `INIC8` i K2–K8 w `6502/mpt.asx`.
Istniejące obliczenia wzorców, obwiedni i taktów nadal używają jąder NASM
lub portable; nowa reprezentacja pamięci jest logiką sterującą w C.

Weryfikacja nowego modelu:

| Kontrola | Zakres |
| --- | --- |
| Zapisane wzorce | Dotychczasowe dziesięć hashy PCM/zdarzeń/stanu nie zmieniło się: 45 720 ramek i 6986 zapisów, odczyt blokami 1/37, reopen, STOP i finite EOF. Callback jednostkowy korzysta teraz z własnej strony zerowej. |
| Wszystkie bajty po każdej granicy | Sonda oryginału porównuje całą stronę zerową po każdej instrukcji samplera i każdym PLAY, obok rejestrów, kursorów, POKEY i PCM. Niezmienny prefiks sprawdza blokowo, workspace bajtowo. |
| Odczyty strony zerowej jako sampla | Dodatkowe 512 rzeczywistych instrukcji LDA: każdy adres 00..FF osobno przez wskaźnik perkusji i melodii. Sprawdza również odczyt bajtów własnego wskaźnika, pełną stronę zerową, flagi CPU i PCM. To ograniczone próby instrukcji, nie dodatkowe pełne utwory. |
| Własny callback RAM | Sonda odczytuje wyłącznie nowy model. Nieznany adres zwraca odmowę; nie ma pobierania bajtu z maszyny wzorcowej. Dla bazowych 170 konfiguracji wszystkie 30 539 odczytów przechodzą tą ścieżką. |
| Błędy i zimna pamięć | Własny jawny niezerowy obraz, FE/FF, sześć dynamicznych bajtów, in-place open, odrzucenie adresu spoza strony, brak argumentów, błędny instrument/STOP i zachowanie pozostałych bajtów. |

Tablice wymagane przez istniejący profil są nadal jawnymi danymi wejściowymi;
sonda opcjonalna bierze część niezmiennych tablic basowych z zewnętrznego
playera. Nie oznacza to dostarczania dynamicznych bajtów RAM przez oracle.
Oba tory używają modelu POKEY Sauti, więc PCM nie jest niezależnym pomiarem
analogowego sprzętu. Obcy player nie jest pakowany do produktu.

Pozostają: rezydentny kod/workspace poza stroną zerową, stos i pozostałe
obszary RAM, integracja domyślnego INIT/dispatchera, pełne rzeczywiste
utwory, podutwory/seek/reset oraz adapter MD1/MD2 z zasobami D8/D15.
Nowy komponent nie deklaruje pełnego obrazu pamięci ani pełnego MD2.
SAP, RMT, LZSS POKEY, VGM POKEY i wspólny rdzeń nie zmieniły się; ostatni
pełny odbiór tych rodzin to `8dfecdb5`. Opus i AyoOS pozostają poza zmianą.


Audyt rzeczywistego MD2: osobna lokalna próba `spirit1.md2` + `spirit1.d8`
z przykładów ASAP, z oryginalnymi tablicami, nie ukończyła zamierzonych
32 wywołań. Pierwszy wariant (PAL, raw, jawny okres 312 linii) doszedł do
czterech porównanych PLAY; przy kroku 35 018 następny odczyt danych
perkusji pod 0100h zwrócił `UNSUPPORTED`. To strona stosu, której nowy
komponent nie modeluje. Nie podstawiono zera, nie pominięto odczytu i nie
zaliczamy tej próby jako PASS ani odbioru rzeczywistego utworu. Dalsze
warianty nie zostały uruchomione po tej odmowie.

Próba zachowała muzykę i zawartość próbek, przenosząc bank oficjalnym
`atari8_mpt_bank_image` na stronę 31h z nagłówkiem 30E0h, aby usunąć jego
kolizję z modułem A000h. Używała tego samego jawnego wrappera testowego,
a nie całego dispatchera ASAP. Materiały diagnostyczne (poza bramką
regresyjną): `build/md2-memory-audit/real-prefix.{py,c,log}` oraz
`real-prefix-inputs.json`. Własna zgodna historia stosu i dalszej pamięci
jest zatem następnym wymaganiem przed weryfikacją całego tego utworu.


Końcowy odbiór komponentu: pełna bramka MPT i skupiona RUN z zewnętrznym
oryginałem w pięciu układach kodu przeszły pod ASan/UBSan/LSan w NASM i
portable (wszystkie kody wyjścia 0). Każdy układ obejmuje dodatkowe 512
odczytów strony zerowej oraz macierz 170 konfiguracji / 1360 PLAY.
W obu implementacjach wyniki są identyczne:

| ORG playera | Instrukcje samplera w macierzy | Dokładne ramki PCM | Własne odczyty strony zerowej |
| --- | ---: | ---: | ---: |
| 0500h | 4 606 796 | 495 760 | 30 539 |
| 05c2h | 4 590 044 | 495 771 | 30 467 |
| 05ebh | 4 606 338 | 495 759 | 30 532 |
| 0564h | 4 596 380 | 495 781 | 30 517 |
| 0570h | 4 585 254 | 495 759 | 30 509 |

Kontrola ujemna z zamrożonym dolnym bajtem wskaźnika perkusji jest odrzucana
zarówno przez test jednostkowy, jak i oryginalny wzorzec strony zerowej.
Generator oryginału `--golden` nadal daje identyczne dziesięć zapisanych
wzorców. Nie zmieniano danych oczekiwanych, aby dopasować je do nowego modelu.
276 zamrożonych wejść źródeł, testów, jąder i wzorców pozostało niezmienionych
podczas końcowego odbioru. `sh -n` i `git diff --check` także przechodzą.

Materiały: `build/md2-memory-audit/accepted-{0,1}.log`,
`accepted-{0,1}-{05c2,05eb,0564,0570}.log`, `accepted-family-{0,1}.log`,
`mutant-{unit,reference}.log`, `goldens.txt` i `inputs.json`.
Zakres tego PASS jest komponentowy; opisany wyżej niezaliczony audyt
`spirit1` pozostaje ograniczeniem pełnego dekodera.


### MD2: własna historia stosu i pozostałości po PLAY (2026-12-12)

Prywatny `atari8_mpt_md2_stack` modeluje 256 bajtów strony 0100h i 8-bitowy
SP. Samo odtworzenie SP po powrocie nie wystarcza: bajty zapisane przez
JSR/PHA/PHP pozostają danymi, które sampler może później odczytać.
Komponent przyjmuje jawny początkowy obraz (NULL = określony zimny obraz
zerowy). Nie importuje stosu ani bajtów RAM z oryginalnej maszyny.

Obsługiwane są jawne hostowe ramki RTS, zakończone INIT 0/3/2 (w tym
wewnętrzny JSR INIT 2), JSR/RTS K6, końcowy RTS oraz kompletne interwały
wrappera zachowującego rejestry i PLAY. Wrapper zapisuje PC, P z bitem B,
A/X/Y i własny adres powrotu. Właściwy adres wrappera jest parametrem;
test używa 0200h, a nie lokalizacji dispatchera ASAP. Wejście do K6
zachowuje drugi poziom ramki. SP i adresy zawijają się w obrębie strony.
RTS sprawdza zgodność zapisanej destynacji; błędna historia jest odrzucana.

Po zakończonym PLAY model odtwarza bajty pozostawione przez NEWDZW,
setup nuty, CZEST, funkcje akcji 1–7, modulację 0–7 i filtr. Tymczasowe
PHA w setup nuty zostaje później nadpisane przez JSR tego samego wywołania;
model publikuje stan na końcu PLAY, nie przebieg każdej jego instrukcji.
Wewnątrz PLAY sampler pozostaje zatrzymany. Ostatnie nadpisanie na danym
poziomie stosu ma znaczenie także wtedy, gdy później inna gałąź nie wykona
już zagnieżdżonego wywołania. STOP i finite EOF nie tworzą fikcyjnych
kolejnych ramek. Nie zmieniono planowania/czasu PCM ani publicznego ABI.

Semantyka pochodzi z lokalnego ASAP
`466f96690aefeb09e51706b793f62a16f87644f0`, `6502/mpt.asx` i wrappera w
`asap.fu`. Świeży listing xasm 3.3.0 posłużył do sprawdzenia adresów
powrotów. Produkt używa arytmetyki adresów i własnego stanu, bez ładowania
binarnego playera. Sterowanie historią pozostaje w C; istniejące jądra
NASM/portable nadal wykonują obliczenia nut, wzorców i taktów.

| Kontrola | Zakres |
| --- | --- |
| Dziesięć niezależnych hashy stosu | Generator `--stack-golden` wykonuje wyłącznie oryginalny CPU. Hash obejmuje wszystkie 256 bajtów i SP po każdym interwale. Test jednostkowy sprawdza te wartości obok dotychczasowych niezmienionych wzorców PCM/zdarzeń/stanu, bloków 1/37 i reopen. |
| Każda granica | Sonda porównuje całą stronę stosu i SP po każdej instrukcji samplera oraz każdym PLAY; porównanie strony zerowej, rejestrów i dokładnego PCM pozostaje aktywne. |
| Dane próbek | 1024 rzeczywiste instrukcje LDA: każdy adres 0000..01FF osobno przez wskaźnik perkusji i melodii. Są to próby pojedynczych odczytów, nie pełne dodatkowe utwory. |
| Zawinięcie SP | Niezerowy obraz i wszystkie 256 początkowych SP, JSR/RTS K6 oraz 768 wrapperów PLAY, także z zagnieżdżonym setup nuty. Sprawdza pełne bajty obu stron, SP, kontekst CPU i PCM, a nie wyłącznie licznik głębokości. |
| Akcje i modulacja | Macierz powiększona ze 170 do 266 konfiguracji: akcje 0–7 w PAL/NTSC i raw/refresh oraz modulacja 0–7 z opóźnieniem i filtrem. Bazowy układ: 2128 PLAY, 5 141 998 instrukcji samplera, 576 119 dokładnych ramek, 1652 spóźnione wejścia i 37 PC callbacków. |
| Odmowy | Jawny zimny/niezerowy obraz, wszystkie SP, in-place open, błędna ramka instrukcji, uszkodzony adres powrotu, nieobsługiwany INIT i błąd wewnątrz planu PLAY zachowują cały stos przy odmowie. |

Prywatny wykonawca nadal nie wykonuje dowolnego kodu playera; klient
aktualizuje model historii po udanej instrukcji/PLAY i musi stosować
spójny stan. Zmiana historii i odtwarzacza wymaga wspólnego stagingu w
przyszłym strumieniu. Ten etap nie jest publicznym adapterem ani pełnym
modelem pamięci. Nie dodano asemblerowego przepisywania działającego C.

Audyt rzeczywistego `spirit1.md2` + D8 usunął poprzednią odmowę 0100h.
Przy samych dwóch stronach następny nieobsługiwany odczyt nastąpił pod
0200h po siedmiu PLAY. Osobny lokalny callback podał następnie własny
jawny obraz 0200h–04FFh: zdefiniowany wrapper i zimne, niezmieniane bajty.
Każda granica sprawdza ten cały obraz z RAM oryginału, lecz callback
nie pobiera z niego danych. Ten wariant doszedł do 17 porównanych PLAY;
krok 174 431 odmówił odczytu 0500h, początku rezydentnego playera.
Zamierzone 32 PLAY nadal nie zostały ukończone. Próba kończy się kodem 1;
nie zaliczamy jej jako PASS, pełnego utworu ani pełnej pamięci.

Audyt zachowuje muzykę/próbki, przenosi bank oficjalnym helperem na stronę
31h i używa oryginalnych tablic jako jawnych wejść. Jest diagnostyką O2
poza bramką sanitizowaną: `build/md2-stack-audit/real-prefix.{py,c}`,
`real-prefix.log` (odmowa 0200h) i `real-host-prefix.log` (odmowa 0500h).
Kolejny brak to własny rezydentny obraz kodu/danych i workspace, a potem
pełna integracja INIT/dispatchera, utwory, podutwory, seek/reset i adapter
MD1/MD2 z zasobami D8/D15. PCM obu torów korzysta ze wspólnego POKEY;
nie jest niezależnym pomiarem analogowego sprzętu.

SAP, RMT, LZSS POKEY, VGM POKEY i wspólny rdzeń nie zostały zmienione;
ostatni pełny odbiór tych rodzin to `8dfecdb5`. Opus i AyoOS pozostają
poza zmianą. Pełny cel pięciu rodzin pozostaje otwarty.


Końcowy odbiór komponentu: pełna bramka MPT i skupiona RUN w pięciu
układach oryginalnego kodu przeszły pod ASan/UBSan/LSan w NASM i portable
(kody wyjścia 0). Każdy układ obejmuje dodatkowe 1024 odczyty obu stron,
256 pozycji SP / 768 wrapperów oraz macierz 266 konfiguracji / 2128 PLAY.
Wyniki obu implementacji są identyczne:

| ORG playera | Instrukcje samplera w macierzy | Dokładne ramki PCM | Spóźnione wejścia | Różne PC callbacków |
| --- | ---: | ---: | ---: | ---: |
| 0500h | 5 141 998 | 576 119 | 1 652 | 37 |
| 05c2h | 5 123 086 | 576 192 | 1 547 | 35 |
| 05ebh | 5 141 098 | 576 108 | 1 575 | 37 |
| 0564h | 5 130 122 | 576 152 | 1 601 | 38 |
| 0570h | 5 117 300 | 576 129 | 1 551 | 39 |

Kontrola ujemna przesuwająca zapisany adres JSR o jeden bajt jest
odrzucana przez unit oraz oryginalny CPU (`3E` zamiast `3D` na stosie).
Generator dziesięciu hashy `--stack-golden` daje identyczne wartości
również po zastąpieniu otwarcia natywnego stosu odmową. Nie wyprowadza
zatem oczekiwań z tego modelu. 280 zamrożonych wejść źródeł, testów,
jąder i wzorców pozostało niezmienionych podczas końcowego odbioru.
`sh -n` i `git diff --check` także przechodzą.

Materiały: `build/md2-stack-audit/accepted-{0,1}.log`,
`accepted-{0,1}-{05c2,05eb,0564,0570}.log`, `accepted-family-{0,1}.log`,
`negative-return-{unit,reference}.log`, `negative-disabled-golden.log`,
`stack-goldens.txt` i `inputs.json`. Diagnostyczny audyt `spirit1` ponowiono
z końcowymi źródłami: `real-host-prefix-final.log` potwierdza odmowę 0500h
po 17 PLAY, kod 1. `real-inputs.json` identyfikuje te dodatkowe materiały.
Ta niezaliczona próba pozostaje ograniczeniem pełnego dekodera.


### MD2: własna rezydentna pamięć profilu MPT 2.4 (2026-12-12)

Prywatny `atari8_mpt_md2_resident` obejmuje obraz od PLAY−3 do
PLAY−3+0920h (kod, tablice i workspace oryginalnego układu MPT 2.4).
Jest to model pamięci dla natywnego wykonawcy, nie interpreter playera.
Zimny obraz profilu jest jawnym zewnętrznym wejściem, kopiowanym przed
INIT. Produkt nie zawiera binarnego playera ani domyślnego obrazu.
Profil musi mieć oryginalny układ instrukcji/danych i wspólną relokację;
sprawdzana sygnatura wejścia nie dowodzi zgodności dowolnie zmienionego kodu.
Usunięcie tej zależności zewnętrznej pozostaje częścią przyszłej integracji.

Otwarcie wylicza modyfikacje INIT 0/3/2/6: wskaźniki instrumentów,
wzorców i tablic częstotliwości, adresy ścieżek, tempo, czyszczenie
workspace, początkową pozycję i cel dispatchera INIT. Po PLAY aktualizuje
zmienne kanałów, obwiednie, modulację, transpozycję, zegary, kursory wzorców,
scratch PRZECH/LICPTR oraz samomodyfikowane skoki akcji i modulacji.
STOP czyści dokładnie 99 bajtów workspace i CZYGRC; zachowuje pozostałe
modyfikacje kodu. Nie pobiera zmian z RAM oryginalnego CPU.

Odczyt nakłada osiem dynamicznych bajtów pochodzących z bieżącego samplera:
osobne opkody perkusji, oba bajty przyrostu melodii, stronę końca próbki,
wskaźnik DAC i tryb samplera. Zachowuje to stan pomiędzy pojedynczymi
instrukcjami zapisującymi operand. Pozostałe bajty pochodzą z własnej
kopii zimnego obrazu lub własnych aktualizacji PLAY. Odmowa i nieznany
adres pozostawiają stan/wyjście bez zmian. Brak alokacji, operacji plikowych
i rozszerzenia publicznego ABI; wspólny rdzeń POKEY/CPU nie zmienia się.

Źródło semantyki: lokalny ASAP
`466f96690aefeb09e51706b793f62a16f87644f0`, `6502/mpt.asx`,
`LoadWithExtraFiles`/`PeekHardware` w `asap.fu` i `Peek` w `cpu6502.fu`.
Istniejące jądra NASM/portable nadal wykonują obliczenia nut, wzorców,
modulacji i taktów; nowy komponent opisuje pamięć w C.

| Kontrola | Zakres |
| --- | --- |
| Samowystarczalny test | Własny deklarowany obraz, kopiowanie i in-place open, sygnatura/rozmiar, brak adresu, początkowe patche INIT, osiem nakładanych bajtów, błąd aktualizacji i STOP. Nie jest to wykonywanie losowo zmienionego kodu. |
| Cały rezydent po każdej granicy | Sonda porównuje wszystkie 2336 bajtów, obok pełnej strony zerowej, stosu/SP, rejestrów i dokładnego PCM. Dotychczasowa macierz ma 266 konfiguracji, 2128 PLAY i 576 119 zgodnych ramek w bazowym układzie. |
| Kontrola ujemna | Pominięcie zapisu celu AKJMPZ jest wykrywane po drugim PLAY: własne FFFF kontra oryginalne 09C0. Nowe porównanie sprawdza więc także zmienione bajty kodu, które w krótkiej próbce nie muszą jeszcze wpłynąć na PCM. |
| Niezależność wzorców | Odmowa otwarcia natywnego rezydenta nie zmienia żadnego z dziesięciu hashy generatora oryginalnego PCM/stanu ani dziesięciu hashy stosu. Nie dopasowano oczekiwań do implementacji. |

Sonda ma nowy tryb `--song moduł.md2 bank.d8 limit_wywołań`. Używa
istniejącego planu ładowania i kanonicznych obrazów modułu/banku, a następnie
wykonuje utwór do STOP lub granicy TRACK0. Limit jest ochroną pracy testu;
osiągnięcie go nie daje zaliczonego końca utworu. Natywne EOF sprawdza się
przed wykonaniem następnego wrappera we wzorcu — skończona polityka hosta
nie jest fikcyjną instrukcją 6502 ani dodatkowym wyciszeniem.

Dla prawdziwego utworu callback ma zadany zimny obraz pozostałej pamięci,
moduł, bank, wrapper i własne modele obu niskich stron/rezydenta.
Odczyty sprawdzają zgodność z oryginałem, ale zwracają własny bajt.
Nieużywane adresy I/O mają jawny profil RAM według mapowania ASAP;
GTIA PAL/NTSC/CONSOL są jawne, a POKEY, fizyczny VCOUNT i status NMIST
pozostają modelem Sauti. To określony profil headless, nie uniwersalny
model sprzętu Atari ani ścisła zgodność całego dispatchera ASAP.
Oba tory używają POKEY/PCM Sauti, więc zgodność PCM nie jest niezależnym
pomiarem analogowego sprzętu ani porównaniem z wyjściem biblioteki ASAP.

Uruchomienie zewnętrznego odbioru:

```sh
MPT_REFERENCE_DIR=/katalog/z/playerem \
MPT_MD2_RUN_MODULE=/katalog/spirit1.md2 \
MPT_MD2_RUN_BANK=/katalog/spirit1.d8 \
sh tests/run_atari8_mpt_md2_run_tests.sh
```

Katalog playera zawiera `mpt.obx` i `mpt.labels`. `MPT_MD2_RUN_MAX_CALLS`
(domyślnie 10000) ogranicza wywołania. Bez plików zewnętrznych zwykły
runner pozostaje samowystarczalny. `PORTABLE=1` wybiera jądra C;
`ATARI8_MPT_MD2_RUN_OUT` izoluje wyniki. Nie skopiowano utworu, banku
ani zewnętrznego kodu do repozytorium lub produktu.

Pozostają: domyślny profil bez zewnętrznego playera, własny zintegrowany
strumień/hostowy adapter MD2, szerszy korpus utworów i podutworów,
seek/reset oraz publiczny interfejs zasobów D8/D15 dla MD1/MD2.
Nie należy utożsamiać zgodności modelu z gotowym publicznym dekoderem.
SAP, RMT, LZSS POKEY, VGM POKEY i ich wspólny rdzeń nie zostały zmienione;
ostatni pełny odbiór tych rodzin to `8dfecdb5`. Opus i AyoOS pozostają
poza zmianą. Pełny cel pięciu rodzin pozostaje otwarty.


Końcowy odbiór: pełna bramka MPT i macierz komponentowa z całym rezydentem
w pięciu układach kodu przeszły pod ASan/UBSan/LSan w NASM i portable
(kody wyjścia 0). Każdy układ obejmuje 266 konfiguracji / 2128 PLAY,
1024 odczyty obu niskich stron i 256 SP / 768 wrapperów. Wyniki liczby
instrukcji/PCM są takie jak w poprzednim etapie stosu; doszło sprawdzanie
wszystkich bajtów rezydenta na każdej granicy.

Rzeczywisty przykład ASAP `spirit1.md2` + `spirit1.d8` przeszedł do
skończonej granicy TRACK0 w bazowym układzie 0500h. To polityka końca
kontenera hosta, nie naturalny RTS/STOP oryginalnego zapętlonego playera.
Granica została osiągnięta po oczekiwanych 3456 PLAY; wzorzec nie wykonuje
kolejnego wywołania. Wynik obejmuje końcowy interwał samplera do należnego
checkpointu EOF. Jedna melodia/pozycja startowa, jawny profil pamięci i siatka;
nie jest to szerszy korpus, odkrywanie podutworów ani publiczny seek/reset.
Każdy wynik poniżej jest identyczny w NASM i portable, z ASan/UBSan/LSan:

| Konfiguracja | PLAY | Dokładne ramki PCM | Własne odczyty pamięci poza próbkami |
| --- | ---: | ---: | ---: |
| PAL, raw, 312 linii | 3456 | 3 327 026 | 177 994 |
| PAL, refresh, 312 linii | 3456 | 3 327 026 | 177 553 |
| NTSC, raw, 262 linie | 3456 | 2 768 365 | 150 261 |
| NTSC, refresh, 262 linie | 3456 | 2 768 365 | 150 101 |

283 zamrożone wejścia źródeł, testów, jąder i zewnętrznych wzorców pozostały
niezmienione podczas końcowego odbioru. `sh -n` i `git diff --check` także
przechodzą. Materiały: `build/md2-resident-audit/accepted-{0,1}.log`,
`accepted-{0,1}-{05c2,05eb,0564,0570}.log`, `accepted-family-{0,1}.log`,
`negative-stale-action-reference.log`, `negative-disabled-{golden,stack-golden}.log`
i `inputs.json`.

Wcześniejszy diagnostyczny `song.log` zawiera cztery zgodne przebiegi,
lecz jego runner zakończył się kodem 2: edycja działającego skryptu zmieniła
położenie jego końcówki w odczytywanym pliku. Nie zaliczamy tej bramki jako
PASS. Końcowe odbiory wykonano od początku na zamrożonych źródłach i każdy
zakończył się kodem 0; ich wyniki powyżej nie pochodzą z tego logu.
Wstępny `real-full.log` zatrzymał się na D000h po 3001 PLAY, przed dodaniem
jawnego profilu odczytów I/O. Ta odmowa nie jest maskowana zerami.


### MD2: strumień z własnością wejść, resetem i seek (2026-12-12)

Prywatny `atari8_mpt_md2_stream` łączy natywny harmonogram/PCM, stronę
zerową, stos i rezydenta. Po udanym open posiada kanoniczny moduł, D8,
zimny profil i początkowe 236 bajtów niskiej RAM. Oryginalne wejścia można
zwolnić lub zmienić; reset i seek nadal korzystają z kopii. Domyślnego
profilu i publicznego adaptera nadal nie ma. Profil jest jawnym wejściem,
nie dołączonym playerem. Nie rozszerzono ABI ani listy rodzin formatów.

Otwarcie używa istniejącego planu ładowania, odrzuca kolizje rezydenta
lub wrappera z modułem/bankiem i wyprowadza adresy/tablice z tego samego
profilu MPT 2.4. INIT 0/3/2/6 jest wykonywany natywnie i cicho drenowany,
z zachowaniem zegara, fazy PCM i DC. Pozycja strumienia zero zaczyna się
na K2. Odtwarzacz posiada cały stan stron zerowej/stosu/rezydenta;
pozostała RAM ma jawny zimny obraz zerowy i znany wrapper. To określony
profil pamięci, nie zastępowanie nieznanych obrazów bajtem zero.

Każda instrukcja/PLAY pracuje na kandydującym stanie. RUN, kolejka PCM,
strona zerowa, rezydent i stos są publikowane dopiero po powodzeniu
wszystkich etapów. Błąd zostaje sticky, a już zwrócony prefiks PCM jest
ważny. Limit wywołań daje LIMIT, nie EOF. STOP drenuje sampler przez RTS;
TRACK0 kończy na należnym checkpointcie bez kolejnego PLAY ani wymuszonej
ciszy. Odczyt zerowej pojemności jest no-op. Strumień nie wykonuje operacji
plikowych; opcjonalny allocator/context pozostaje własnością klienta.

Reset oraz liniowy seek odtwarzają stan od własnego INIT. Nieudany seek
zachowuje poprzednią pozycję, kolejkę, fazę i sticky status. Dokładna
granica EOF jest seekowalna; dalej jest OUT_OF_RANGE. Jawna pozycja
startowa jest obsługiwana, ale nie jest odkrywaniem/listowaniem podutworów.
Konwencja wejścia odpowiada dotychczasowemu sprawdzonemu hostowi: INIT
calls przy SP=FDh, pending RTS=FFFFh przed samplerem przy SP=FDh oraz
jawne P=24h, X=Y=0 na wejściu INIT 6. To nie cały dispatcher ASAP.

Tablice wysokości zawierają 256 rzeczywistych bajtów z **zainicjalizowanego**
rezydenta, nie tylko podstawowe 60 wpisów. Wyjście poza podstawową tablicę
czyta także instrukcje i operandy zmienione przez INIT (m.in. INIC1 i J4).
Użycie zimnych bajtów w tych miejscach dałoby błędny krok próbki.
DAC i widoki basowe pochodzą z tej samej własnej kopii profilu.
Istniejące jądra NASM/portable nadal wykonują obliczenia nut, wzorców,
modulacji i taktów; własność/buforowanie pozostają logiką C.

| Kontrola | Zakres |
| --- | --- |
| Samowystarczalny test strumienia | 16 konfiguracji / 60 664 ramki: PAL/NTSC, raw/refresh, dwa okresy, liniowe/nieliniowe mieszanie, odczyt blokami 1/37, reset i seek, STOP/TRACK0. Dodatkowo mutacja wszystkich wejść po open, niezerowa kopiowana RAM i jej wpływ na PCM, pozycja startowa 1/odmowa 128, kolizje wrappera, awarie wszystkich trzech alokacji, sticky LIMIT i nieudany seek bez zmiany dalszego PCM. |
| Oryginalny CPU kontra nieprzezroczysty strumień | 43 konfiguracje / 261 884 dokładne ramki. Strumień nie udostępnia stanu; PCM i tell porównywane są w oknach wyznaczonych przez oryginalny CPU. Kod bezpośredniego RUN nie generuje oczekiwanego PCM w tej ścieżce. |
| Seek/reset kontra wzorzec | PCM oryginalnego CPU zostaje zachowany. Reset, seek do początku, 1, 37, środka, ostatniej ramki i EOF, a także kontynuacja po nieudanym seek, porównują się z właściwym fragmentem tego wzorca, nie tylko z drugim przebiegiem Sauti. |
| Rzadkie wysokości | Próby obejmują m.in. fizyczne indeksy 60, 98/99, 127, 158/159, 200, 218/219, 255 i zawinięcie transpozycji. Sprawdzają podstawowe granice oraz operandowe obszary po INIT, nie wyłącznie losowy odczyt poza 60 wpisami. |

Sonda ma nowy `--stream` dla powyższych krótkich przebiegów oraz
`--song-stream moduł.md2 bank.d8 limit` dla rzeczywistego pliku. W tym
drugim trybie granica TRACK0 wynika niezależnie ze stanu RAM oryginalnego
CPU (załadowany order, POZSNG, POZPTR i ZEGAR), a nie z decyzji natywnej
sekwencji. Na tej granicy strumień musi zwrócić EOF bez kolejnej ramki.
Oryginalny CPU nadal sam wykonuje instrukcje i generuje oczekiwany PCM.
Wspólny model POKEY oznacza jednak, że nie jest to niezależny pomiar
analogowego sprzętu ani porównanie z waveformem biblioteki ASAP.

Dotychczasowy runner dołącza test własnego strumienia do pełnej bramki
MPT. Przy `MPT_REFERENCE_DIR` wykonuje także `--stream`. Dla całego pliku:

```sh
MPT_REFERENCE_DIR=/katalog/z/playerem \
MPT_MD2_RUN_MODULE=/katalog/spirit1.md2 \
MPT_MD2_RUN_BANK=/katalog/spirit1.d8 \
MPT_MD2_RUN_STREAM=1 \
sh tests/run_atari8_mpt_md2_run_tests.sh
```

Bez `MPT_MD2_RUN_STREAM=1` zachowano poprzednią sondę bezpośredniego RUN.
Źródłem semantyki jest lokalny ASAP
`466f96690aefeb09e51706b793f62a16f87644f0`, `6502/mpt.asx`, mapowanie
`PeekHardware`/`Peek` oraz wcześniejsze własne modele Sauti. Wejścia playera,
utwory i banki pozostają poza produktem/repozytorium.

Pozostają domyślny profil, publiczny adapter MD1/MD2 z zasobami D8/D15,
pełny dispatcher oraz szerszy korpus i podutwory. Nowy strumień jest
prywatny i nie jest deklaracją ukończenia rodziny. SAP, RMT, LZSS POKEY,
VGM POKEY i ich wspólny rdzeń nie zostały zmienione; ostatni ich pełny
odbiór to `8dfecdb5`. Opus i AyoOS pozostają poza zmianą.


Końcowy odbiór: pełna bramka MPT i skupiony runner ze strumieniem,
oryginalnym CPU oraz całym `spirit1` przeszły pod ASan/UBSan/LSan w
NASM i portable (kody wyjścia 0). Wszystkie 286 zamrożonych wejść
źródeł, testów, jąder i wzorców pozostały niezmienione podczas odbioru.
`sh -n` oraz `git diff --check` także przechodzą.

Dla każdej relokacji wykonano 266 konfiguracji bezpośredniego RUN,
kontrole obu stron/stosu i 43 konfiguracje nieprzezroczystego strumienia
z reset/seek do PCM oryginalnego CPU. Poniższe wyniki strumienia są
identyczne w obu implementacjach:

| ORG playera | Konfiguracje strumienia | Dokładne ramki wzorca (bez ponownego liczenia replay seek) |
| --- | ---: | ---: |
| 0500h | 43 | 261 884 |
| 05c2h | 43 | 261 942 |
| 05ebh | 43 | 261 884 |
| 0564h | 43 | 261 885 |
| 0570h | 43 | 261 889 |

Rzeczywisty plik `spirit1.md2`/D8 z przykładów ASAP w bazowym układzie
0500h przeszedł w nieprzezroczystym strumieniu do niezależnego checkpointu
TRACK0 CPU wzorcowego po 3456 PLAY:

| Konfiguracja | Dokładne ramki PCM | Wynik |
| --- | ---: | --- |
| PAL, raw, 312 linii | 3 327 026 | PASS |
| PAL, refresh, 312 linii | 3 327 026 | PASS |
| NTSC, raw, 262 linie | 2 768 365 | PASS |
| NTSC, refresh, 262 linie | 2 768 365 | PASS |

Każdy wynik uzyskano z ASan/UBSan/LSan zarówno w NASM, jak i portable.
To jedna pozycja startowa i zadany profil/siatka; nie jest to szerszy
korpus, pełny dispatcher ani automatyczna długość wyznaczona przez ASAP.
Całe rzeczywiste pliki sprawdzają odczyt/EOF/tell. Seek/reset kontra
niezależny zapis PCM sprawdzają krótsze 43 konfiguracje, a nie wszystkie
pozycje tej pełnej melodii.

Kontrola ujemna zastępująca zainicjalizowaną tablicę wysokości zimnymi
bajtami jest odrzucana przez wzorzec PCM. Mutant publikujący kandydata
po nieudanym seek jest odrzucany przez unit i oryginalny CPU; kontrole
obejmują pozycję i dalszy PCM, nie wyłącznie kod błędu.

Materiały: `build/md2-stream-audit/accepted-{0,1}.log`,
`accepted-{0,1}-{05c2,05eb,0564,0570}.log`, `accepted-family-{0,1}.log`,
`negative-cold-pitch-reference.log`, `negative-failed-seek-{unit,reference}.log`
i `inputs.json`. Zewnętrzny player/utwór nie zostały dodane do produktu.

### MD2: publiczne API z jawnym profilem i bankiem D8 (2026-12-15)

Nowy `include/maktabasauti/maktabasauti_md2.h` udostępnia
`maktabasauti_md2_codec_init()`. Aplikacja tworzy opis `md2-experimental`
z własnym `maktabasauti_md2_resources_t`, dodaje go przez istniejące
`maktabasauti_registry_add()`, a następnie korzysta ze zwykłego
`maktabasauti_decoder_open/read/seek/reset/close`. Wspólne ABI hosta i
parametrów otwarcia nie zmieniło się. Konfiguracja zasobów wykorzystuje
istniejące `codec.user_data`; nie dodano globalnego magazynu ani dostępu
kodeka do plików. Domyślny rejestr nie otrzymał bezwarunkowego rozpoznawania
MD2: sam moduł nie dostarcza wymaganego profilu i banku.

Zasoby zawierają cały plik D8 (nagłówek 32 B, dane i końcowe bajty), zimny
obraz oryginalnego układu MPT 2.4 o długości 2336 B od `PLAY-3`, adresy
PLAY i wrappera oraz jawną siatkę wywołań (liczba linii i opóźnienie pierwszego
PLAY względem K2). Obraz musi już odpowiadać wskazanemu adresowi PLAY;
cały plik `.obx` nie jest tym samym co wycięty obraz rezydentny. Opcjonalne
236 B inicjalizują zimną stronę zerową `$00..$EB`; ich brak oznacza zera.
Opis i konfiguracja muszą pozostać poprawne dla przyszłych otwarć; po udanym
otwarciu aktywny dekoder nie odczytuje ich ponownie, także przy reset/seek.
Moduł, bank, profil i niska RAM są kopiowane przez alokator hosta. Sam opis
kodeka musi żyć dłużej niż rejestr i dekodery, zgodnie z kontraktem rejestru.

Wymagana opcja `mpt.clock=pal|ntsc` nie jest odgadywana z banku.
`sample_rate` / `mpt.sample_rate` przyjmuje 8000–192000 Hz;
`mpt.start_position` 0–127, `mpt.call_limit` 1–1000000 (domyślnie 30000),
`mpt.seek_limit_seconds` domyślnie 600, `mpt.end=strict|track0`.
Włączone są refresh, nieliniowy miks POKEY i filtr DC. `loop=on` jest nadal
nieobsługiwane, a samo TIME lub limit wywołań nie tworzy sztucznego EOF.
Limit PLAY jest raportowany jako nieobsługiwana granica wykonania, natomiast
odmowa alokatora przy otwarciu jako `E_NO_MEMORY`. Nierozpoznany układ profilu
jest `E_UNSUPPORTED_FEATURE`; uszkodzony bank/moduł jest `E_CORRUPT_DATA`.

Read wystawia mono S16 i zachowuje poprawny częściowy wynik na EOF/błędzie.
Niepełny ostatni odczyt zwraca OK, kolejny EOF z zerem ramek.
Reset i seek odtwarzają własne zimne wejścia; nieudany seek zachowuje kolejkę,
pozycję i dalsze PCM. Nadal nie ma automatycznego wykrywania podutworów ani
pełnego planowania ASAP. Jest to integracja zweryfikowanego jawnego strumienia,
nie deklaracja obsługi wszystkich historycznych modyfikacji MD2.

Szkielet konfiguracji (aplikacja samodzielnie wczytuje i utrzymuje zasoby):

```c
maktabasauti_md2_resources_t resources = {0};
resources.struct_size = sizeof resources;
resources.resident = cold_image; resources.resident_size = 2336;
resources.bank = d8_file; resources.bank_size = d8_size;
resources.play_address = 0x0503; resources.wrapper_address = 0x0200;
resources.scanlines = 312; resources.first_play_delay = 0;
/* Siatka powyżej jest jawnym wyborem, nie wykrytym domyślnym dispatcherem. */
maktabasauti_codec_t codec;
/* Sprawdź każdy zwrot; codec/resources muszą żyć odpowiednio długo. */
maktabasauti_md2_codec_init(&codec, &resources);
maktabasauti_registry_add(registry, &codec);
/* params.registry = registry; params.codec = "md2-experimental";
   params.options musi zawierać mpt.clock; params.io dostarcza plik MD2. */
```

Odbiór końcowy (zamrożone wejścia, oba tory NASM/portable):

| Kontrola | Wynik i granica dowodu |
|---|---|
| Publiczny adapter i rejestr | 12 konfiguracji PAL/NTSC × 8/44,1/192 kHz × STOP/TRACK0; mono PCM, różne porcje odczytu, EOF, reset, seek i zachowanie PCM po nieudanym seek; kopiowanie modułu, banku, profilu, niskiej RAM i konfiguracji, dwa niezależne dekodery. |
| Odmowa pamięci i kontrakt | Wszystkie cztery alokacje adaptera/strumienia oraz kolejne punkty alokacji całego hosta; błędy otwarcia nie przejmują wejścia. Testowane także niepoprawne zasoby, bank, profil, opcje, zerowy odczyt, limit PLAY i limit seek. |
| Publiczne API wobec oryginalnego CPU | Po **57 konfiguracji / 217 150 identycznych ramek PCM** na każdy tor: ORG `$0500/$0564/$0570`, po 19 konfiguracji na profil. Obejmuje PAL/NTSC, siatki 37/312 linii, 8/48/192 kHz, fizyczne indeksy strojenia poza 60, STOP oraz reset/seek/nieudany seek do zachowanej referencji oryginalnego CPU. |
| Cały `spirit1.md2` + `spirit1.d8` przez publiczne API | ORG `$0500`, jawna siatka PAL 312 / NTSC 262 linii, refresh, start 0; po 3456 PLAY, **3 327 026 / 2 768 365 ramek PCM**, bez różnic do niezależnego punktu TRACK0 oryginalnego CPU i EOF. Oba tory. Nie wykonywano seek do wszystkich pozycji tego długiego nagrania. |
| Prywatna ścieżka | Dotychczasowe 266 konfiguracji bezpośrednich i 43 konfiguracje strumienia przeszły na obu torach. Powtórzono też cały `spirit1` dla PAL/NTSC z refresh i bez; to dodatkowa regresja prywatnego strumienia. |
| Wykrywanie błędnego PCM | Osobny build podający zerowy drugi kanał zamiast mono został odrzucony przy porównaniu próbek z oryginalnym CPU. Nie zmieniano wersji odbieranej. |
| Integracja | Pełna bramka rodziny MPT z NASM; główna kompilacja `build/test_maktabasauti_mpt_default` i test MPT/MPD; obecność eksportowanej funkcji oraz jądra relokacji. Publiczny nagłówek przechodzi C++11, adapter ścisły C99. |

Końcowe bramki MD2 obu torów i cała bramka MPT/NASM przeszły z
ASan/UBSan oraz wykrywaniem wycieków. Główny duży test rejestru wykonano
z wyłączonym LSan; nie rozszerza to powyższej deklaracji LSan na cały projekt.
Nie powtarzano bramek pozostałych czterech rodzin: ich wykonawcy i wspólne
POKEY/PCM/6502 nie zmieniły się w tym etapie.

Wzorzec to oryginalny `6502/mpt.asx` z lokalnego ASAP
`466f96690aefeb09e51706b793f62a16f87644f0`, ponownie złożony XASM;
SHA-256 OBX: `f77c242313282af0383be8887a2cbea4b7f2a4560c1e65f95da31b6c8a9cb4ab`.
Kod 6502 wytwarza referencję; nie pobiera PCM z natywnego MD2.
Model 6502 i POKEY/PCM pochodzi z Sauti, dlatego jest to porównanie natywnego
playera z oryginalnym programem, nie niezależny analogowy renderer, fizyczny
POKEY ani pełny dispatcher biblioteki ASAP.

Dowody lokalne: `build/md2-public-audit/accepted-{0,1}.log`,
`accepted-{0,1}-{0564,0570}.log`, `family-0.log`, `main-build*.log`,
`negative-reference.log`; `inputs.json` zawiera 216 niezmienionych wejść,
a `tools.json` wersje narzędzi. Muzyka, profile i kopia kontrolna błędnego
adaptera pozostają poza wersjonowanym produktem.
Odtworzenie rozszerzonego odbioru:

```sh
MPT_REFERENCE_DIR=/katalog/oryginalnego-playera \
MPT_MD2_RUN_MODULE=/katalog/spirit1.md2 \
MPT_MD2_RUN_BANK=/katalog/spirit1.d8 MPT_MD2_RUN_STREAM=1 \
PORTABLE=0 ATARI8_MPT_MD2_RUN_OUT=build/md2-odbior-0 \
sh tests/run_atari8_mpt_md2_run_tests.sh
```

Drugi tor używa `PORTABLE=1` i innego katalogu wyników. Bez zewnętrznych
wejść pozostają samodzielne testy MD2 oraz nowy test publicznego adaptera.
Nadal wymagane są domyślny profil/dispatcher, szerszy korpus i podutwory MD2
oraz dokończenie pamięci i publicznego odtwarzacza MD1/D8/D15. Ten etap nie
zamyka celu pięciu rodzin.

## MD1: pełny binarny rejestr P przed własnym obrazem stosu — 2026-12-15

<span style="color: #006A4E;">wykonane — zachowanie pełnego binarnego P
w prywatnym wykonawcy MD1, 2026-12-15</span>. Publiczny adapter MD1 i pełna
pamięć gościa pozostają w toku.

Dotychczasowy wykonawca J7/K1 przechowywał wyłącznie N/Z/C, wystarczające
do swoich rozgałęzień. Odtworzenie fizycznych bajtów stosu wrappera
PHP/PHA/JSR wymaga również rzeczywistych I/V/U. Wykonawca zachowuje teraz
pełny P w jawnym profilu binarnym: U ustawione, B/D wyzerowane, I i V
zachowywane przez instrukcje, które ich nie zmieniają. Aktualizacja N/Z oraz
LSR nie kasuje pozostałych bitów. CMP nadal zmienia wyłącznie N/Z/C.

Kanoniczny zimny profil INIT 5 zaczyna J7 z P=$24 dla D8 i $25 dla D15.
Wywołujący korzystający z innego znanego I/V może ustawić je w prywatnym
stanie przed wykonaniem. Nie jest to obsługa trybu dziesiętnego ani
wykrywanie dowolnego historycznego dispatchera. Wcześniejszy częściowy zapis
N/Z/C bez U jest teraz odrzucany. Prywatna struktura zachowuje układ;
wspólne ABI biblioteki i publiczne kodeki pozostają bez zmian.

Końcowy odbiór, osobno NASM i portable, z ASan/UBSan/LeakSanitizer:

| Kontrola | Wynik na każdy tor |
|---|---|
| Kontrakt P | Wszystkie 256 bajtów: 32 poprawne stany binarne zachowane przez NOP, 224 niepoprawne odrzucone atomowo. |
| Instrukcje oryginalnego programu | **122880 identycznych stanów** PC/A/X/Y/P, cyklu i pól RAM: 11 pozycji instrukcji, wszystkie 32 poprawne wejściowe P, wszystkie wartości bajtu i pięć operandów CMP. Oczekiwane flagi wylicza CPU wykonujący oryginalne instrukcje, nie skopiowana formuła testowa. |
| Ciągły sampler | 456 konfiguracji D8/D15, raw/refresh i wszystkich 114 faz; **9122280 instrukcji**, 293664 identyczne zbocza DAC i 2280 jawnych callbacków. Dotychczasowa maska N/Z/C we wzorcu została usunięta: porównywany jest cały P. |
| Siatka PLAY i PCM | 306 konfiguracji, 5202 PLAY, **2386438 identycznych ramek PCM**; także 64 konfiguracje własnej strony zerowej / 643352 identyczne ramki. Obejmuje zachowanie pełnego P po powrocie z wrappera, PAL/exact NTSC, D8/D15 i granice odświeżania. |
| Własny strumień | Przeszły dotychczasowe 16 konfiguracji / 137859 ramek oraz 32 konfiguracje zimnej niskiej RAM / 319300 ramek: porcje, reset/seek, STOP/TRACK0, EOF, limity, odmowy pamięci i zachowanie po błędzie. To regresja prywatnego strumienia, nie publiczny adapter. |
| Rzeczywisty moduł | `barymag.md1` + `barymag.d15`, PAL, refresh, 48 kHz: kontrolowany prefiks 1000 PLAY i **962762 identyczne ramki PCM**. Dalej test oczekuje LIMIT; nie jest to dowód naturalnego końca całego nagrania. |
| Kontrola negatywna | Wariant kasujący I/V w LSR przy zachowaniu poprawnego binarnego U został odrzucony. Stan $22 zamiast $26 wykryto w wektorze 16384; odbierana wersja nie była modyfikowana. |

Referencją jest zewnętrzny `6502/mpt.asx` ASAP
`466f96690aefeb09e51706b793f62a16f87644f0`, ORG $0500, SHA-256 OBX
`f77c242313282af0383be8887a2cbea4b7f2a4560c1e65f95da31b6c8a9cb4ab`.
Oryginalny program wykonuje silnik 6502 Sauti ze wspólnym POKEY/PCM.
Dowodzi to zgodności z programem w jawnym profilu; nie jest niezależnym
pomiarem analogowego POKEY ani pełnym dispatcherem ASAP. Kod playera,
muzyka i bank nie są dołączane do produktu.

Dowody: `build/md1-flags-audit/accepted-{0,1}.log`, `real-0.log`,
`negative-flags.log`, `inputs.json` (105 wejść) i `tools.json`.
Nie powtarzano pełnych bramek innych rodzin: wspólne CPU/POKEY/PCM,
zegary i jądra NASM/portable nie zmieniły się. Przed publiczną integracją
MD1 pozostają własny stos, rezydentne bajty i patche drivera oraz pozostałe
fizyczne odczyty gościa; tego etapu nie należy utożsamiać z ich ukończeniem.

## MD1: własna strona stosu, wrapper i odczyty gościa — 2026-12-15

<span style="color: #006A4E;">wykonane — stos prywatnego profilu MD1 i
integracja ze strumieniem, 2026-12-15</span>. Pamięć rezydentna i publiczny
adapter MD1 nadal pozostają w toku.

`atari8_mpt_md1_stack` przechowuje wszystkie 256 bajtów `$0100..$01FF`
i SP. Odtwarza ślady INIT 0/3/2, wejście host-call INIT 5 do pierwszego
J7, JSR K1 i powroty J7/J5/outer RTS oraz zachowane bajty po całym wrapperze
PHP/PHA/TXA/PHA/TYA/PHA/JSR–PLAY–restore/RTI. Uwzględnia wewnętrzne
wywołania przy dekodowaniu wiersza, inicjalizacji instrumentu, akcjach,
modulacji i filtrze, w kolejności kanałów 3→0. Zakończenie wywołania
przywraca SP, ale nie zeruje bajtów zapisanych poniżej niego. Stos opisuje
stan na granicach instrukcji/callbacków, nie pośredni ślad instrukcji PLAY.

Proste operacje przechowywania bajtów, słów, odczytów i śladów powrotów są
wspólne z MD2 w `atari8_mpt_stack.h`. Każdy tryb zachowuje własną logikę
wywołań; nie zastąpiono jej ogólnym interpreterem ani kodem ASAP.

Prywatny strumień MD1 inicjalizuje własny zimny stos z zerami i SP=$FD.
Do `Atari8MptMd1StreamConfig` dodano wymagany `wrapper_address`, np. `$0200`:
15 bajtów wrappera musi leżeć od `$0200` do PLAY−3, bez nakładania na
driver. Nie odgaduje się tego adresu. Odczyty gościa bez zewnętrznego
callbacku korzystają teraz także z własnej strony stosu. Jawny `guest_read`
zachowuje poprzednie pierwszeństwo i kontrakt czasu życia. Reset/seek
odtwarzają zimne wejścia i cały stos; nieudany seek zachowuje dotychczasowe
odtwarzanie. Krok publikuje sampler, PLAY, audio, stronę zerową i stos
wspólnie; błąd aktualizacji nie zatwierdza częściowego stanu. Nie dodano
alokacji podczas odczytu ani dodatkowych alokacji podczas otwierania.

Odbiór z ASan/UBSan/LeakSanitizer, dla NASM i portable:

| Kontrola | Wynik i granica dowodu |
|---|---|
| Cała strona i SP względem oryginalnego CPU | Na każdy tor: 306 konfiguracji / **11833286 porównań**, 64 konfiguracje własnej niskiej RAM / **3600880 porównań** oraz rzeczywisty prefiks MD1/D15 / **6226456 porównań**. Porównywano wszystkie 256 bajtów i SP po INIT, instrukcji samplera lub całym callbacku PLAY. |
| Fizyczne wejście samplera | **233472 zgodne stany instrukcji**: wszystkie 256 adresów stosu przez oba miejsca LDA `(ADRS2),Y`, D8/D15, raw/refresh i 114 faz. Oryginalny CPU czyta swój RAM, natywny wykonawca własny stos. Są to wymuszone przypadki fizycznego odczytu, nie deklaracja osiągnięcia każdego adresu przez rzeczywisty utwór. |
| Zawijanie i błędy | Wszystkie 256 początkowych SP, 65536 odczytów, niezerowy obraz początkowy, INIT/K1/RTS, niepoprawny zakres czasu kroku, uszkodzony adres powrotu i odczyty spoza strony. Błędy zachowują bajty, SP i wyjściowy znacznik. Terminalny profil samplera wymaga powrotu `$FFFF`. |
| Wewnętrzne ślady PLAY | 1024 konfiguracje / 4096 porównań na każdy tor: cztery kanały × osiem trybów modulacji × osiem akcji × zerowe/niezerowe opóźnienie × filtr. Dodatkowo NASM: te same przypadki po relokacji oryginalnego playera na ORG `$0564` i `$0570`. Test utrzymuje sampler na jawnym checkpointcie; nie jest testem siatki ani PCM. |
| Wrapper i PCM | Adresy `$0200` i `$02F8` w porównaniach własnej pamięci; także odmowa adresu zerowego, stosu, nakładania na driver i przepełnienia zakresu. Nadal zgodne 2386438 ramek w 306 konfiguracjach callbacków oraz 643352 ramki w 64 konfiguracjach własnej strony zerowej na każdy tor. |
| Strumień i rzeczywisty moduł | Przeszły porcje, reset/seek/nieudany seek, STOP/TRACK0, EOF, limity, odmowy pamięci i kopiowanie wejść. `barymag.md1`/D15: kontrolowane 1000 PLAY / 962762 zgodne ramki PCM na każdy tor; dalszy LIMIT nie jest naturalnym końcem utworu. |
| Kontrola negatywna | Wariant zmieniający bit V bajtu zapisanego przez PHP został wykryty: stos `$01F7` zawierał `$74` zamiast `$34`. Odbierana implementacja pozostała niezmieniona. |
| Regresja MD2 | NASM: oryginalne odczyty strony zerowej/stosu, 256 SP, 266 konfiguracji callbacków, 43 konfiguracje własnego strumienia i 19 publicznego adaptera względem CPU. NASM i portable: własny/publiczny strumień, 10 oryginalnych goldenów, PCM, reset/seek, EOF i limity. |

Referencja: zewnętrzny `mpt.asx` ASAP
`466f96690aefeb09e51706b793f62a16f87644f0`, wykonywany przez CPU Sauti ze
wspólnym POKEY/PCM; nie jest to niezależny analogowy renderer ani fizyczny
pomiar sprzętu. Kod 6502 i muzyka pozostają poza wersjonowanym produktem.
Wspólne CPU/POKEY/PCM i jądra ASM nie zmieniły się; pełnych bramek pozostałych
czterech rodzin nie powtarzano. Publiczne ABI pozostaje bez zmian.

Dowody: `build/md1-stack-audit/accepted-{0,1}.log`,
`{stack,stream,actions}-accepted-{0,1}.log`, `actions-{0564,0570}.log`,
`md2-regression.log`, `md2-portable.log`, `negative-php.log`,
`inputs.json` i `tools.json`. Bramka MD1 przyjmuje teraz
`ATARI8_MPT_MD1_EXEC_OUT` do odseparowania wyników. Otwarty zakres MD1 to
nadal rezydentny obraz i patche drivera, pozostałe odczyty RAM/I/O oraz
publiczna integracja, korpus, podutwory i pełny dispatcher.

## MD1: własny obraz rezydentny i wspólna projekcja MD1/MD2 — 2026-12-15

<span style="color: #006A4E;">wykonane — pamięć rezydentna prywatnego
profilu MD1 i integracja ze strumieniem, 2026-12-15</span>. Pozostałe RAM/I/O,
publiczny adapter, pełny dispatcher i szerszy korpus pozostają w toku.

`atari8_mpt_resident` współdzieli układ oryginalnego MPT 2.4 między MD1 i
MD2. Przyjmuje jawny zimny obraz 2336 B od PLAY−3, kopiuje go i projektuje
INIT oraz zakończone PLAY. Nie zawiera drivera ani nie wykonuje dostarczonych
bajtów jako kodu. Sprawdza podstawową sygnaturę/adres INIT, nie dowolną
zgodność binarną z MPT 2.4. Osobne adaptery zachowują różnice trybów.

Dla MD1 model obejmuje cztery kanały instrumentów, rzeczywiste aktywne
wskaźniki po wyzwoleniu/anulowaniu próbki, jej właściciela, zmienne robocze,
patche dekodera, akcji i modulacji oraz sześć bajtów WSYNC/NOP dla D8/D15.
WSKSMP/CZYSMP/TYPSMP są odczytywane z bieżącego samplera, także między
instrukcjami. Pełne porównanie wykryło dodatkowy wymagany efekt PLAY:
operand VOLSMP jest aktualizowany przez dekodowanie kanału 2 także w MD1,
mimo że ten tryb nie wykonuje pętli melodii MD2. Zostało to odwzorowane.

Prywatny `Atari8MptMd1StreamConfig` ma opcjonalne `resident/resident_size`.
Para NULL/0 zachowuje profil bez obrazu; podany obraz musi mieć dokładnie
2336 B, nie nakładać się na moduł/bank i odpowiadać adresowi PLAY. W tym
trybie wymagane są fizyczne 256-bajtowe tablice basu i ich adresy zgodne z
obrazem (`PLAY+$4C3` / `PLAY+$502`). Zimne bajty są kopiowane podczas open;
aktywne strumienie, reset i seek nie odczytują później zasobów wywołującego.
Nie dodano alokacji ponad dotychczasowe trzy ani alokacji podczas read.
Obraz rezydentny zatwierdza się wspólnie z PLAY, audio, stroną zerową i
stosem. Jawny callback gościa zachowuje dotychczasowe pierwszeństwo.

Oba strumienie korzystają też ze wspólnego odczytu 15 bajtów zadeklarowanego
wrappera. Pozostałe nieopisane adresy MD1 nadal są nieobsługiwane; nie
uzupełniano ich fikcyjnymi zerami. Rozszerzenie prywatnej konfiguracji nie
zmienia publicznego ABI i nie rejestruje automatycznie nowego kodeka.

Odbiór z ASan/UBSan/LeakSanitizer:

| Kontrola | Wynik i granica dowodu |
|---|---|
| Obraz wobec oryginalnego CPU | Na każdy tor NASM/portable: 306 konfiguracji / **5508 pełnych porównań 2336 B** po INIT/PLAY; 64 konfiguracje własnej niskiej RAM / **1152 porównania**; rzeczywisty prefiks MD1/D15 / **1001 porównań**. Trzy pola samplera sprawdzano także po każdej instrukcji. |
| Fizyczne wejście samplera | **2130432 identyczne stany instrukcji** na każdy tor: wszystkie 2336 adresów przez oba miejsca LDA `(ADRS2),Y`, D8/D15, raw/refresh i 114 faz. Oryginalny CPU czyta swój RAM, wykonawca natywny własny obraz. To wymuszone wektory; w badanych prefiksach utworów licznik naturalnych odczytów z rezydencji pozostał zerowy. |
| Akcje i relokacja | 1024 konfiguracje / 4096 porównań całego obrazu i stosu na każdy tor: cztery kanały, osiem trybów/akcji, opóźnienie i filtr. Dodatkowo NASM ORG $0564/$0570. W izolowanej próbie akcji RANDOM jest maskowany zerem; niezerowe maski mają osobny czasowany wzorzec z własnym RANDOM w bramce callbacków. |
| Własność i błędy zasobów | Osiem konfiguracji D8/D15 × PAL/NTSC × raw/refresh: po open zwalniano wejściowy obraz wraz z tablicami basu i kasowano konfigurację. Dwa strumienie, reset/seek/EOF i odmowy wszystkich trzech alokacji przeszły. Błędne rozmiary, adres/tablice i sygnatura są odrzucane bez częściowego wyniku. Syntetyczny obraz służy wyłącznie testowi kontraktu; wzorzec zachowania korzysta z rzeczywistych bajtów oryginalnego programu. |
| PCM i końce | Nadal zgodne 2386438 ramek w 306 konfiguracjach callbacków oraz 643352 ramki w 64 konfiguracjach własnej pamięci. `barymag.md1`/D15: 1000 PLAY / 962762 zgodne ramki; dalszy LIMIT nie jest naturalnym końcem utworu. Przeszły też dotychczasowe seek/reset, STOP/TRACK0 i późne błędy prywatnego strumienia. |
| Kontrola negatywna | Pominięcie zmiany operandu kanału 2 zostało wykryte na $0DA1: $45 zamiast $35. Odbierana implementacja pozostała niezmieniona. |
| MD2 i biblioteka | NASM: oryginalne odczyty stosu/ZP, 256 SP, 266 konfiguracji callbacków, 43 własnego i 19 publicznego strumienia. NASM/portable: własny/publiczny MD2, PCM i 10 goldenów. Główna biblioteka skompilowała wspólny moduł; domyślny rejestr MPT/MPD przeszedł także z sanitizerami. |

Referencja: `6502/mpt.asx` ASAP
`466f96690aefeb09e51706b793f62a16f87644f0`, zewnętrzne profile XASM ORG
$0500/$0564/$0570. Kod oryginalny wykonuje CPU Sauti ze wspólnym POKEY/PCM;
nie jest to niezależny analogowy renderer ani fizyczny pomiar sprzętu.
Wspólne CPU/POKEY/PCM i jądra ASM nie zmieniły się; pełnych bramek innych
czterech rodzin nie powtarzano. Muzyka, banki i driver nie są dołączane.

Dowody: `build/md1-resident-audit/accepted-{0,1}.log`,
`actions-{0564,0570}.log`, `md2-{0,1}.log`, `negative-operand.log`,
`main-{build,accepted}.log`, `inputs.json` i `tools.json`.


## MD1: publiczny adapter z jawnymi zasobami D8/D15 — 2026-12-15

<span style="color: #006A4E;">wykonane — publiczne API MD1 dla
rygorystycznego profilu MPT 2.4, 2026-12-15</span>. Pozostałe RAM/I/O,
pełny dispatcher, podutwory i szerszy korpus nadal wymagają pracy.

`include/maktabasauti/maktabasauti_md1.h` udostępnia
`maktabasauti_md1_codec_init()`. Aplikacja rejestruje własny deskryptor
`md1-experimental` przez istniejące `maktabasauti_registry_add` i wybiera
go jawnie w open. Główny build biblioteki zawiera adapter; nie dopisano
niedookreślonego profilu do automatycznego wykrywania. ABI istniejących
struktur, funkcji i rejestru pozostaje bez zmian.

Zasoby obejmują 2336 B zimnej rezydencji od PLAY−3, pełny bank z nagłówkiem
i końcowymi bajtami, opcjonalne 236 B zimnego $00..$EB, adresy PLAY/wrappera,
siatkę scanlines i pierwsze opóźnienie PLAY. Wymagane `bank_format=8` lub
`15` wybiera D8/D15; rozszerzenie nazwy ani zawartość nie zgadują wariantu.
Tablice basu i INIT wynikają z jawnego układu MPT 2.4. Otwarcie kopiuje
wszystkie potrzebne bajty. Odczyt, reset i seek nie odwołują się później
do zasobów aplikacji ani `user_data`; deskryptor musi nadal żyć według
reguł rejestru. Są cztery alokacje adaptera/strumienia i brak alokacji read.
Nie przenoszono działających obliczeń z C do asemblera; adapter korzysta
z istniejących jąder NASM lub ich przenośnych odpowiedników.

Opcja `mpt.clock=pal|ntsc` jest obowiązkowa. Pozostałe: sample_rate lub
mpt.sample_rate 8000..192000 (domyślnie 48000), mpt.start_position 0..127,
mpt.call_limit 1..1000000 (domyślnie 30000), mpt.seek_limit_seconds
(domyślnie 600), mpt.end=strict|track0 i loop=off. Refresh, nieliniowy
miks i filtr DC są włączone. Wyjście to mono S16, długość nieznana,
seek przez deterministyczne odtworzenie od INIT. STOP/TRACK0 daje EOF;
limit PLAY daje błąd z komunikatem, nigdy pozorny koniec utworu. Częściowy
PCM przy późnym błędzie pozostaje poprawnym prefiksem. Nieudany seek
zachowuje poprzednią pozycję i dalszy PCM.

Profil używa wyłącznie własnej strony zerowej, stosu, aktualizowanej
rezydencji, wrappera i kanonicznych obrazów modułu/banku. Publiczny adapter
nie przyjmuje callbacku RAM. Pozostały RAM/I/O nadal zwraca unsupported;
publiczny dostęp nie jest deklaracją pełnej maszyny, dispatchera ani
kompletności MD1. Jawny callback starego prywatnego API zachowano.

### Jak wykorzystano ASAP

Podstawą jest lokalna rewizja ASAP
`466f96690aefeb09e51706b793f62a16f87644f0`, oryginalny `6502/mpt.asx`
i przykład `barymag.md1`/D15. Kod `asap.fu` potwierdza zerowanie zimnej
pamięci oraz INIT 0/3/2/5, ale `PeekHardware` obsługuje m.in. RANDOM,
IRQST, VCOUNT i NMIST według własnego modelu czasowania. Nie skopiowano
samego zerowego fallbacku do profilu Sauti bez modelu tych odczytów.
To osobny następny zakres, razem z pełnym dispatcherem ASAP.

Wzorzec testowy wykonuje oryginalny odtwarzacz na emulowanym CPU Sauti;
most publiczny przekazuje tylko zasoby i parametry otwarcia. Nie przekazuje
PCM ani śladu odczytów pamięci dekoderowi. Porównanie całego początkowego
PCM, ponownego resetu i ostatniej ramki po seek sprawdza SDK, a nie tylko
prywatny strumień. Wspólne CPU/POKEY/PCM ograniczają niezależność wzorca:
nie jest to porównanie z rendererem audio ASAP ani analogowym sprzętem.
Rzeczywisty plik ma w tej bramce limit 1000 PLAY; nie opisujemy go jako
pełnego nagrania lub naturalnego EOF.

Przykład konfiguracji z zasobami dostarczonymi przez aplikację:

```c
maktabasauti_md1_resources_t resources = {0};
resources.struct_size = sizeof resources;
resources.resident = cold_resident;
resources.resident_size = 2336;
resources.bank = bank_file;
resources.bank_size = bank_file_size;
resources.bank_format = 15; /* jawnie D15; dla D8: 8 */
resources.play_address = 0x503;
resources.wrapper_address = 0x200;
resources.scanlines = 312;
resources.first_play_delay = 111;
maktabasauti_codec_t codec;
maktabasauti_md1_codec_init(&codec, &resources);
maktabasauti_registry_add(registry, &codec);
/* params.registry = registry; params.codec = "md1-experimental";
 * options: mpt.clock=pal; pozostałe parametry według aplikacji.
 * Kod aplikacji musi sprawdzać wyniki obu funkcji. */
```

Adresy/siatka przykładu są jawne i nie stanowią uniwersalnych parametrów
każdego pliku MD1. Bajty zasobów muszą odpowiadać tym adresom.

Odbiór bazowy wykonano osobno na NASM i portable z ASan, UBSan i
LeakSanitizer. Liczby poniżej dotyczą jednego backendu, nie sumy powtórzeń
po reset/seek:

| Kontrola | Wynik i granica dowodu |
| --- | --- |
| Adapter wobec prywatnego strumienia | 24 konfiguracje D8/D15 × PAL/NTSC × 8/44,1/192 kHz × STOP/TRACK0; dokładny PCM, zniszczone zasoby po open, reset/seek/nieudany seek/EOF — PASS |
| SDK/rejestr | Dwa niezależne dekodery, niepoprawne opcje/zasoby, wszystkie cztery alokacje adaptera/strumienia i kolejne odmowy alokatora SDK, limit PLAY i komunikat błędu — PASS |
| Oryginalny player → publiczny SDK | 46 konfiguracji, 357083 początkowe ramki PCM; D8/D15, PAL/NTSC, pięć siatek, działania RANDOM, wybrane fazy 0/1/37/113, tylko refresh — PASS |
| Oryginalny player → publiczny SDK, zimny/niezerowy seed RAM | 32 konfiguracje, 321804 początkowe ramki PCM; cztery siatki, reset i ostatnia ramka po seek — PASS |
| Rzeczywisty barymag.md1/D15 przez publiczny SDK | PAL, 48 kHz, refresh, siatka 312, 1000 PLAY i 962762 ramki PCM; reset i seek do ostatniej ramki, następnie poprawny LIMIT — PASS; ograniczony prefiks, nie naturalny EOF |
| Dodatkowe relokacje NASM $0564/$0570 | Po 32 konfiguracje i 321804 ramki, publiczny SDK, zimny/niezerowy seed, reset/seek/EOF — PASS |
| Niezależna kontrola wyboru D15 | Kopia adaptera celowo otwierająca D15 jako D8 odrzucona przez porównanie PCM (exit 1); źródło produktu niezmienione |
| Regresja prywatnego MD1 | Pełne wektory instrukcji/flag/stosu/rezydencji, 306 konfiguracji callbacków, 64 konfiguracje własnego RAM, 1024 konfiguracje PLAY/akcji oraz dotychczasowe stream/reset/seek — PASS |
| Główna biblioteka MPT/MPD | Build z adapterem MD1 i dotychczasowy test domyślnego rejestru z ASan/UBSan/LSan — PASS |
| Publiczne nagłówki | C99 pedantic i C++17 — PASS |

W publicznych 32 konfiguracjach z seedem, także po relokacji, wystąpiło
**0 naturalnych odczytów samplera poza bankiem**, w tym 0 z workspace.
To dowód całego PCM/reset/seek z przyjętymi zasobami, nie funkcjonalny
wektor każdego bajtu RAM. W prywatnych 64 konfiguracjach raw/refresh
pozostaje 16 takich odczytów (14 niezerowych), w tym 12 niezerowych
workspace. Asercja wymagająca ich także w ograniczonym publicznym profilu
refresh została poprawiona; liczniki nadal jawnie pokazują zerowe pokrycie.
Wymuszone wejścia stosu/rezydencji nadal sprawdzają osobne testy wykonawcy,
bez przedstawiania ich jako naturalnie osiągniętej ścieżki utworu.

Odtworzenie podstawowej bramki: `make test-atari8-md1`; jest ona również
częścią `make test-atari8-mpt` i bramki pięciu rodzin. Opcjonalny wzorzec
wymaga katalogu MPT_REFERENCE_DIR z mpt.obx/mpt.labels, zbudowanego ze
wskazanego zewnętrznego źródła. Rzeczywisty prefiks dodają
MPT_MD1_EXEC_MODULE, MPT_MD1_EXEC_BANK i jawny wariant
MPT_MD1_EXEC_BANK_VARIANT=d15. Dla drugiego backendu PORTABLE=1.
Logi: `build/md1-sdk-audit/accepted-{0,1}.log`,
`accepted-{0564,0570}.log`, `negative-d15.log`, `main-build.log`,
`main-accepted.log`, `headers.log`; `inputs.json` obejmuje 165 wejść,
a `tools.json` wersje kompilatora, NASM i ASAP.


## Start MD1/MD2 przed samplerem — 2026-12-16

<span style="color: #006A4E;">ukończone — prywatny silnik i zegary PLAY
w jawnym trybie TYPSMP=0 dla MD1/MD2. Pełny dispatcher ASAP i przejście
przez przerywalne INIT 5/6 pozostają do wykonania.</span>

ASAP nie kończy INIT 5/6 przed pierwszym PLAY. W `ASAP_RestartSong`
po INIT 0/3/2 ustawia PC=INIT, A=5/6 i SP=$FF, następnie zeruje
`nextPlayerCycle`. Pierwszy `ASAP_HandleEvent` obsługuje PLAY przy cyklu 9,
zanim CPU wykona pierwszą instrukcję tego INIT. `TYPSMP` nadal wynosi 0:
wszystkie cztery kanały wykonują zwykłe instrumenty, także instrument 31.
Dotychczasowe prywatne strumienie MD1/MD2 zaczynają po ukończeniu INIT
samplera i **nadal nie odwzorowują tej kolejności**.

Dodane `atari8_mpt_engine_open_mode0`,
`atari8_mpt_mode0_control_clock_step` i
`atari8_mpt_mode0_instrument_clock` wybierają jawnie ten stan, zachowując
oryginalny wariant i obraz modułu. Scheduler `atari8_mpt_play_pcm_step`
używa teraz tych zegarów. Oblicza zapisy, własne odczyty RANDOM i powrót
RTS również dla MD1/MD2 w trybie 0, bez banku i bez uruchamiania CPU.
Współdzieli istniejące jądra NASM sterowania, obwiedni i częstotliwości;
nie powstała kopia algorytmów ani mechaniczna konwersja C do asemblera.
Dotychczasowe zwykłe `engine_open` i `control_clock_step` nadal odrzucają
MD1/MD2. Zegary aktywnych samplerów i publiczne API nie zmieniają kontraktu.

Weryfikacja obejmuje dwie odrębne rzeczy:

| Wzorzec | Co sprawdza | Granica wniosku |
| --- | --- | --- |
| Oryginalny, zewnętrzny ASAP: Barymag MD1/D15 i Spirit1 MD2/D8 | Pasywny obserwator pierwszych dwóch wywołań: PC=INIT, A=5/6, SP=255, cykl=9, tryb 0 przy pierwszym PLAY oraz 1/2 przy drugim | Niezależny CPU i dispatcher ASAP; nie porównanie jego PCM z Sauti |
| Zewnętrzny binarny MPT 2.4 wykonywany na CPU/POKEY Sauti | Tryb 0: oryginalne instrukcje kontra natywny silnik, zapisy z czasami, stan sterowania/instrumentów, RANDOM, RTS, PCM oraz końcowy stan POKEY/integratora | CPU i PCM wzorca współdzielą implementację Sauti; brak dowodu zgodności analogowej z ASAP lub sprzętem |
| Domyślna regresja MPT | Cztery warianty w trybie 0, podział odczytów, ponowne otwarcie, STOP/EOF, błędne harmonogramy, limity i przepełnienia | Nie jest testem całego dispatchera ani naturalnych końców rzeczywistych MD1/MD2 |

Macierz oryginalnego playera zawiera 96 przypadków: MD1/MD2, PAL/NTSC,
raw/refresh, 8/44,1/192 kHz, instrument 31, RANDOM, paired bass/filter i STOP.
Dla podstawowej relokacji daje **3 859 644 identyczne ramki PCM**.
Natywna macierz ma 96 konfiguracji, 955 512 ramek i 1 920 odczytów
RANDOM sprawdzonych skalarnie. Osobna regresja pełnego odtwarzania MPT/MPD
względem oryginalnego playera przeszła 144 przypadki i 1 234 570 ramek,
w tym seek/reset, STOP, granicę TRACK0 oraz 11 004 pominięte wejścia
przy celowo zbyt gęstej siatce. Kontrola negatywna przywracająca błędny
wybór dwóch kanałów MD2 na podstawie rozszerzenia została odrzucona już
na pierwszym PLAY: R5→SKCTL 122 zamiast 209 cykli.

To test samego trybu 0, celowo dłuższy niż rzeczywisty początkowy PLAY;
nie jest przedstawiany jako pełne odtworzenie tych ścieżek w ASAP.

Odtworzenie: domyślne `make test-atari8-mpt`; opcjonalnie
`MPT_SEQUENCE_REFERENCE_DIR=/katalog/z/mpt.obx/i/mpt.labels`
włącza także `tests/probe_atari8_mpt_mode0_reference.py`.
Niezależna obserwacja dispatchera:
`python3 tests/probe_atari8_mpt_asap_startup.py ASAP_DIR OUTPUT_DIR MODULE.md1 MODULE.md2`.
Sidecary D8/D15 muszą pozostać przy modułach. Obserwator wymaga SHA-256
`asap.c` = `08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72`
(rewizja ASAP `466f96690aefeb09e51706b793f62a16f87644f0`).
Nie importuje kodu ani playera do produktu. W oryginalnej jednostce ASAP
wyłącza wyłącznie kontrolę `shift-base`, ponieważ inicjalizacja sinc zawiera
`j << 10` dla ujemnych j; natywny kod Sauti zachowuje pełny UBSan.

Następny krok: zachować stan sekwencji, instrumentów, pamięci i POKEY
z tego pierwszego PLAY podczas rzeczywistego przejścia przez INIT 5/6,
z prawidłowym wrapperem, stosem oraz granicami przerwania i refresh.
Ponowne otwarcie utworu w chwili włączenia samplera utraciłoby wykonany
PLAY i nie zastąpi takiego przejścia. Domyślne profile, cały dispatcher,
szerszy korpus, podutwory i naturalne końce pozostają otwarte.

Odbiór etapu: pełna domyślna bramka MPT z ASan/UBSan/LSan zakończona
kodem 0; macierz trybu 0 przeszła również backend portable. Zewnętrzny
player sprawdzono w relokacjach INIT=$0500/$0564/$0570 na NASM oraz
$0500 na portable: łącznie **384 przypadki i 15 438 576 identycznych ramek**.
Osobna obserwacja oryginalnego ASAP również zakończyła się kodem 0.
Logi, identyfikatory wejść i kontrola negatywna:
`build/mpt-mode0-audit/{mpt-accepted.log,asap-accepted.log,
nasm-0500-accepted.log,nasm-0564-accepted.log,nasm-0570-accepted.log,
portable-0500-accepted.log,portable-unit-accepted.log,
mpt-mpd-player-accepted.log,negative.log,inputs.json}`.


## Zachowanie stanu przy włączeniu MD1/MD2 — 2026-12-16

<span style="color: #006A4E;">ukończone — prywatne przekazanie stanu
z trybu 0 przez INIT 5/6 do kolejnych PLAY, z zachowaniem historii
instrumentów i wskaźnika głośności. Pełny dispatcher, stos i projekcja
RAM tego startu w strumieniach nadal wymagają integracji.</span>

`atari8_mpt_md1_player_from_mode0` oraz
`atari8_mpt_md2_player_from_mode0` przejmują istniejącą sekwencję,
licznik wywołań, limit, politykę końca i wszystkie cztery instrumenty.
Nie otwierają utworu ponownie. MD1 zachowuje KANSMP=0/$FF z zegara
trybu 0 oraz fizyczną obecność wskaźników instrumentów; po INIT 5
sampler jest nieaktywny. MD2 przygotowuje głos idle i wyłączony drum,
zwraca zapis D207=$18, a mapę DAC pobiera z rzeczywiście wybranego
wiersza VOLSMP. Brak danych DAC lub błędne wejścia nie zmieniają
źródła, wyniku ani zwracanego zapisu. Dane modułu i banku pozostają
pożyczone; przejście nie alokuje pamięci.

Oryginalny `mpt.asx` ujawnił cztery istotne szczegóły:

| Stan | Zachowanie oryginalnego playera | Zmiana w Sauti |
| --- | --- | --- |
| VOLSMP | Każdy rzeczywiście przetworzony wiersz kanału 2, także FE i także przed INIT 6, zmienia wskaźnik DAC na `(ADCVol XOR 15)*16`; INIT 6 go zachowuje | Zegar trybu 0 przechowuje `volume_level`, początkowo 0; przekazanie do MD2 kopiuje właściwy wiersz DAC |
| KANSMP i ADRIN | Zwykła nuta kanału 0 może ustawić KANSMP=$FF jeszcze w trybie 0; INIT 5 nie resetuje go ani wskaźników instrumentów | MD1 przejmuje właściciela i rzeczywistą obecność instrumentów, zamiast wymuszać ponownie kanał 0 i puste wskaźniki |
| VOLUME/AUDZER kanałów 2/3 | R5 w trybie 2 nie tyka ich obwiedni, lecz końcowy zapis AUDCTL nadal OR-uje wszystkie cztery AUDZER | MD2 zachowuje ich zapamiętane wkłady, zamiast zastępować je zerami w wyniku ticka |
| STOP | INIC2 zeruje wszystkie cztery VOLUME oraz stan częstotliwości; AUDZER i kursory obwiedni w stronie zerowej pozostają | MD2 czyści również odziedziczone głośności kanałów 2/3, zachowując wskazane bajty strony zerowej |

Cały `Atari8MptControlClock` należy wyzerować przy zimnym starcie.
Ciepłe INIT 0/2 resetuje właściciela, lecz nie resetuje fizycznego
wskaźnika VOLSMP; model nie zeruje go przy STOP. Nie jest to zmiana
publicznego ABI. Obliczenia instrumentów nadal korzystają z istniejących
jąder NASM/portable, a przekazanie strukturalnego stanu pozostaje w C.

Nowa domyślna bramka `tests/run_atari8_mpt_startup_tests.sh` jest częścią
`make test-atari8-mpt`. Sprawdza przekazanie po 0/1/3/5/7 wywołaniach,
zachowanie źródła, polityki i limitu, mapy DAC, właściciela, wskaźników,
zapamiętanego AUDCTL, STOP i odmowy bez częściowego zapisu.
Opcjonalne `MPT_STARTUP_REFERENCE_DIR` (lub `MPT_REFERENCE_DIR`)
zawierające `mpt.obx` i `mpt.labels` uruchamia również oryginalny player.
`PORTABLE=1` wybiera alternatywne jądra.

Wzorzec wykonuje oryginalne instrukcje MPT 2.4 na CPU/POKEY Sauti.
Przewidywania natywne mają własne czasy i RANDOM; nie importują stanu
sprzętu ani czasów z obserwatora. Porównanie obejmuje początkowe
INIT 0/3/2, zwykłe PLAY, pełny INIT 5 do J7 lub INIT 6 do K2,
a następnie kolejne PLAY aż do prawdziwego STOP playera. Sprawdza każdy
zapis z czasem, PCM, końcowy stan POKEY/integratora oraz wszystkie cztery
VOLUME, AUDZER, kursory obwiedni i częstotliwości. Podstawowa macierz:
180 przypadków MD1/D8, MD1/D15 i MD2/D8, PAL/NTSC, raw/refresh,
8/44,1/192 kHz; 3 060 PLAY, 31 908 zapisów i 200 680 identycznych ramek PCM.

**Granica odbioru:** to test przekazania stanu, nie całego dispatchera.
Między PLAY celowo nie wykonuje pętli samplera. Prefiksy dłuższe niż
pierwszy PLAY służą wymuszeniu niezerowych stanów; nie są przedstawiane
jako rzeczywisty harmonogram startu ASAP. CPU i renderer wzorca są
wspólne z Sauti, więc zgodność bitowa nie dowodzi zgodności analogowej
z ASAP lub sprzętem. Obserwacja samej kolejności startu na niezależnym
CPU ASAP pozostaje opisana w poprzednim etapie.

Prywatne strumienie i publiczne adaptery nadal rozpoczynają po INIT
samplera. Przed zmianą ich profilu trzeba przenieść wynik początkowego
PLAY do żywej strony zerowej, rezydenta i stosu oraz odtworzyć wrapper,
ramkowe oczekiwanie po INIT i siatkę wywołań ASAP. Samo przeniesienie
sekwencji i instrumentów nie zastąpi tych mechanizmów.

Odbiór: pełna domyślna bramka MPT z opcjonalnym wzorcem przejścia,
backendy NASM i portable oraz relokacje INIT=$0500/$0564/$0570
zakończone z ASan/UBSan/LSan kodem 0. Łącznie **1 080 przypadków,
18 360 PLAY, 191 448 zapisów i 1 205 546 identycznych ramek PCM**.
Osobna regresja pełnego odtwarzania MPT/MPD nadal daje 144 przypadki
i 1 234 570 ramek, z seek/reset, STOP, TRACK0 i pomijaniem spóźnionych
wywołań. Trzy kopie kontrolne odrzuciły osobno utratę właściciela MD1,
reset VOLSMP w MD2 i pominięcie odziedziczonego AUDCTL.

Logi: `build/mpt-handoff-audit/mpt-accepted.log`,
`nasm-{0564,0570}-accepted.log`, `portable-{0500,0564,0570}-accepted.log`,
`legacy-accepted.log`, `negative-{owner,volume,audctl}.log` oraz
`inputs.json` i `tools.json`. Bramka nie wymaga zewnętrznych playerów
przy zwykłym uruchomieniu; opcjonalny wzorzec nie jest dołączony do repo.


## Fizyczny rezydent przed samplerem — 2026-12-16

<span style="color: #006A4E;">ukończone — prywatny obraz rezydenta
po INIT 0/3/2, po PLAY w trybie 0 i po INIT 5/6. Strona zerowa, stos
i siatka wywołań całego startu nadal wymagają osobnej integracji.</span>

`atari8_mpt_resident_open_mode0` odtwarza stan oryginalnego MPT 2.4
przed włączeniem samplera. Zachowuje zimne instrukcje samplera,
TYPSMP=0 i KANSMP=0, docelowy adres INIT 2 oraz zapisany numer pozycji
startowej. Nie udaje gotowego trybu MD1/MD2 na podstawie rozszerzenia
modułu. Nadal wymaga jawnego obrazu zimnego rezydenta o rozmiarze
2336 bajtów; player nie został dołączony do produktu.

`atari8_mpt_resident_mode0_play` aktualizuje pamięć po udanym PLAY.
Uwzględnia wszystkie cztery kanały także dla modułu MD2, łącznie
z operandami efektów, modyfikacją skoku modulacji, VOLSMP i właścicielem.
Pozostawienie tu dwukanałowego modelu aktywnego MD2 gubiłoby fizyczne
bajty zmienione przez zwykłe instrumenty kanałów 2/3 przed INIT 6.

`atari8_mpt_resident_mode0_sampler_init` stosuje rzeczywiste zmiany
INIT 5/6 przy jawnym Y=0. Dla MD1 zachowuje KANSMP i wynik wcześniejszego
PLAY, czyści aktywność oraz ustawia sześć bajtów NOP/WSYNC według
bitu 0 zapisanego X. Dla MD2 ustawia tryb/właściciela, zmienia opkody
zapisów drum na LDA i zeruje operandy kroku melody. Zachowuje VOLSMP
oraz pozostałą historię instrumentów. Nie wykonuje instrukcji, nie
aktualizuje strony zerowej/stosu i nie kolejkuje audio; te warstwy
muszą zastosować to samo zdarzenie osobno.

Współdzielony model zachowuje dotychczasowe funkcje dla już uruchomionych
samplerów. Nowe operacje nie alokują pamięci ani nie zwiększają rozmiaru
rezydenta; błąd nie publikuje częściowo zmienionych bajtów. Nie dodano
publicznego ABI ani nowego profilu adaptera. Obliczenia instrumentów
nadal wykonują istniejące jądra NASM/portable.

Domyślna bramka startu obejmuje nowe operacje, oba warianty, wszystkie
256 wartości X, zachowanie niezwiązanych bajtów, wybraną pozycję
startową, odrzucenie ponownego INIT z niewłaściwego stanu i błędne
wywołania. Opcjonalny wzorzec MPT 2.4 rozszerzono o odczyt i porównanie
**wszystkich 2336 bajtów** po INIT 0/3/2, każdym PLAY prefiksu i przy
pierwszym J7/K2 po INIT samplera. Macierz zawiera także efekty
wykonywane wyłącznie na zwykłych instrumentach kanałów 2/3.
Dla podstawowej relokacji jest to 180 przypadków i 2 186 496 zgodnych
porównań fizycznych bajtów, obok kontroli czasów zapisów i PCM.

Granice dowodu pozostają takie jak w poprzednim etapie: oryginalny
player działa na CPU/POKEY Sauti, bez samplera pomiędzy kolejnymi PLAY;
testuje pamięć rezydenta i przekazanie stanu, nie cały dispatcher ani
niezależny renderer. Prefiksy dłuższe niż pierwszy PLAY wymuszają
niezerowe stany. Pamięć poza rezydentem, żywa strona zerowa i stos nie
są objęte tym porównaniem. Integracja z posiadanymi strumieniami oraz
publicznymi adapterami nadal pozostaje otwarta.


Odbiór etapu: NASM i portable, relokacje INIT=$0500/$0564/$0570,
łącznie **1 080 przypadków i 13 118 976 zgodnych porównań bajtów
rezydenta**. Rozszerzone warianty efektów dały również 18 360 PLAY,
191 448 zgodnych zapisów i 1 193 958 identycznych ramek PCM. Pełna
bramka MPT wraz z opcjonalnym wzorcem przejścia zakończona kodem 0
z ASan/UBSan/LSan. Kontrole negatywne wykryły pominięcie kanałów 2/3
w trybie 0 (operand pod $071E) oraz błędne wyzerowanie właściciela
MD1 przy INIT 5 ($0E19: 0 zamiast $FF).

Odtworzenie: `make test-atari8-mpt`; zewnętrzny player dołącza
`MPT_STARTUP_REFERENCE_DIR=/katalog/z/mpt.obx/i/mpt.labels`.
Artefakty: `build/mpt-startup-memory-audit/mpt-accepted.log`,
`nasm-{0564,0570}-accepted.log`, `portable-{0500,0564,0570}-accepted.log`,
`negative-{channels,owner}.log`, `inputs.json`, `tools.json`.


## Żywa strona zerowa początkowego PLAY — 2026-12-16

<span style="color: #006A4E;">ukończone — współdzielona projekcja
strony zerowej dla trybu 0, MD1 i MD2 oraz zachowanie workspace przy
INIT samplera. Stos, ramkowe oczekiwanie po INIT i harmonogram całego
startu w strumieniach nadal wymagają integracji.</span>

`atari8_mpt_memory.h` zawiera wspólny, 256-bajtowy obraz i projekcję
pamięci. Dotychczasowe funkcje MD1/MD2 korzystają teraz z tego samego
mechanizmu, z jawnym wyborem trybu, zastępując dwie odrębne ścieżki.
Typy prywatne pozostają 256-bajtowe, a publiczne API i profile adapterów
nie zmieniają się. MD1 nadal kopiuje tylko zadeklarowaną początkową
pamięć $00–$EB, MD2 zachowuje dotychczasowe zasady własnego obrazu.
Nakładanie pól żywego wykonawcy samplera na F8–FD pozostaje w
istniejących funkcjach odczytu MD1/MD2.

Nowy zimny konstruktor trybu 0 przyjmuje jawny obraz strony zerowej
(NULL oznacza zadeklarowane zera) i ustawia rzeczywisty adres banku
w FE/FF. Nie inicjalizuje instrumentów ani wykonawców: ich stan musi
zgadzać się z przekazanym workspace. Po udanym PLAY aktualizuje ADDR,
WORD, AUDZER i kursory obwiedni wszystkich czterech zwykłych kanałów.
W tym trybie instrument 31 jest zwykłym instrumentem i może zmienić
WORD. Dopiero w aktywnym MD1 jego nuta jest próbką i pomija tę zmianę.

| Zdarzenie | Zmiana strony zerowej |
| --- | --- |
| INIT 0/3/2 przed pierwszym PLAY | Zachowanie jawnego zimnego obrazu; INIT 3 zapisuje FE/FF |
| PLAY w trybie 0 | Cztery kanały instrumentów, także 31; nieaktywna obwiednia zachowuje fizyczny kursor |
| INIT 5 | Brak zmian strony zerowej; zachowanie wyniku wcześniejszego PLAY |
| INIT 6 | Wyłącznie ADRS1 (FA/FB) wskazuje rzeczywisty bajt idle rezydenta; brak resetu frakcji, stron drum i workspace |
| Dalszy PLAY MD1 | Cztery kanały z rzeczywistymi wskaźnikami; nuta próbki nie zmienia WORD |
| Dalszy PLAY MD2 | Aktualizacja instrumentów 1/0; zachowanie odziedziczonych bajtów kanałów 2/3 |

Operacje nie alokują pamięci. Zmiany po błędnym PLAY są odrzucane
łącznie, także po późnym błędzie kanału 0. Domyślna bramka sprawdza
kopię i obraz in-place, wszystkie 65 536 adresów idle, zachowanie
pozostałych bajtów, bank, surowe odczyty i niepublikowanie częściowego
wyniku. Kod strukturalnej projekcji pozostaje w C; obliczenia instrumentów
nadal wykonują istniejące jądra NASM/portable.

Opcjonalny wzorzec MPT 2.4 porównuje wszystkie 256 bajtów po
INIT 0/3/2, każdym PLAY prefiksu i INIT 5/6. Pamięć $00–$EB ma
niezerowy, znany wzorzec, więc test nie sprowadza się do porównania
pustych obrazów. Dodatkowy wariant ma nuty tylko na wysokich kanałach
z instrumentem 31 i wykrywa mylenie trybu 0 z aktywnym MD1.
Po dalszych PLAY aż do STOP porównywane jest również 250 bajtów
workspace. **F8–FD są w tej części wyłączone**, ponieważ należą do
wykonawcy samplera, który w tym wzorcu nie pracuje między PLAY;
nie są zastępowane wymyśloną pamięcią.

Podstawowa macierz daje 239 616 porównań całej strony zerowej oraz
621 000 porównań workspace po włączeniu samplera, obok sprawdzania
pełnego rezydenta, zapisów POKEY, PCM i stanu instrumentów.
To nadal test pierwotnego playera na CPU/POKEY Sauti, bez kompletnego
dispatchera ASAP ani niezależnego wzorca analogowego. Profile publicznych adapterów nadal zaczynają po INIT samplera;
przełączenie ich na pełny start pozostaje otwarte.


Odbiór: NASM i portable, relokacje INIT=$0500/$0564/$0570,
łącznie **1 080 przypadków, 1 437 696 porównań całej strony zerowej
na starcie i 3 726 000 porównań workspace po włączeniu samplera**.
Równolegle sprawdzono 13 118 976 bajtów rezydenta, 18 360 PLAY,
191 448 zapisów i 1 189 380 identycznych ramek PCM. Pełna bramka MPT
zakończona kodem 0 z ASan/UBSan/LSan; obejmuje także dotychczasowe
strumienie i publiczne adaptery, reset/seek, EOF oraz błędy pamięci.
Zachowano również kontrakt projekcji opartej na samych metadanych
adresowych i migawce klatki: obraz modułu nie jest w niej odczytywany.

Kontrole negatywne wykryły błędne pominięcie instrumentu 31 w trybie 0
(WORD: $EE, 0 zamiast $4A) i zerowanie workspace podczas INIT 6
(AUDZER kanału 2: $F2, 0 zamiast $60).
Odtworzenie: `make test-atari8-mpt`; zewnętrzny player dodaje
`MPT_STARTUP_REFERENCE_DIR=/katalog/z/mpt.obx/i/mpt.labels`;
`PORTABLE=1` wybiera alternatywne jądra.
Logi: `build/mpt-startup-zp-audit/mpt-accepted.log`,
`nasm-{0564,0570}-accepted.log`, `portable-{0500,0564,0570}-accepted.log`,
`negative-{instrument31,workspace}.log`, `inputs.json`, `tools.json`.


## Stos początkowego PLAY i bezpośredniego INIT — 2026-12-16

<span style="color: #006A4E;">ukończone — prywatna projekcja stosu
trybu 0, bezpośredniego INIT ASAP i wejścia INIT 5/6 do samplera.
Ramkowy czas inicjalizacji i harmonogram startu strumieni nadal otwarte.</span>

`atari8_mpt_stack_play.h` współdzieli projekcję zachowującego rejestry
wrappera oraz zagnieżdżonych JSR przez tryb 0, MD1 i MD2. Wybiera
rzeczywisty tryb, zamiast wnioskować go z rozszerzenia modułu. Dla
trybu 0 uwzględnia zwykłe nuty instrumentu 31 i instrumenty czterech
kanałów; aktywny MD1/MD2 zachowuje dotychczasowe reguły próbek.
Dotychczasowe funkcje stosu delegują do tego samego mechanizmu.

Stan wejściowy PC/A/X/Y/P i adres wrappera są jawne. Projekcja zapisuje
przerwany PC, PHP/PHA/TXA/PHA/TYA/PHA, powrót JSR i rzeczywiste ślady
wewnętrznych wywołań playera, po czym przywraca SP. Nie zgaduje
rejestrów z inicjalizacji i nie wykonuje CPU ani zegara. Przy błędzie
zachowuje wszystkie bajty i SP; D=1 pozostaje poza profilem playera.

Nowe operacje w `atari8_mpt_stack.h` rozróżniają dwa wejścia:

| Etap | Zachowanie stosu |
| --- | --- |
| Zakończone ASAP INIT 0/3/2 | Jawne $D1FF w $1FE/$1FF, wymuszone SP=$FD przed INIT, po RTS SP=$FF; INIT 2 pozostawia również powrót własnego JSR INIC2 w $1FC/$1FD |
| Pending INIT 5 po pierwszym PLAY | Brak zewnętrznej ramki hosta; JSR K1→J7 nadpisuje tymczasowy powrót NOPY na tej samej głębokości i pozostawia SP pomniejszone o 2 |
| Pending INIT 6 do K2 | Brak zapisu stosu i brak zmiany SP; zachowanie wcześniejszego wrappera/PLAY |

Stare profile prywatnych strumieni z zewnętrznym powrotem $FFFF nadal
korzystają z dotychczasowych funkcji wejścia. Operacje bezpośredniego
INIT nie zastępują ich automatycznie. Typ stosu i publiczne API
pozostają bez zmian, bez alokacji. Logika strukturalna jest w C,
a rekonstrukcja parametrów instrumentów używa istniejącego jądra NASM
lub portable, bez mechanicznego przepisywania działającego kodu.

Domyślna bramka sprawdza 8192 kombinacje wszystkich SP oraz 32 zestawów
flag C/Z/I/V/N przy D=0: pełną zawartość, zawijanie strony, wrapper,
INIT, odmowę D=1 i błędnego efektu bez częściowego zapisu.
Opcjonalny nowy wzorzec wykonuje oryginalne MPT 2.4 na CPU Sauti:
3840 przypadków MD1/D8, MD1/D15 i MD2/D8, prefiksy 0/1/3/5/7,
wszystkie SP, zmienne flagi i rejestry, efekty, modulacje, filtry i bass.
Porównuje SP i wszystkie 256 bajtów po INIT, każdym zachowującym PLAY
i wejściu do J7/K2 — 12 288 PLAY i 7 077 888 porównań bajtów dla
jednej relokacji/backendu. Konteksty są wejściem własnego testu;
porównanie nie importuje obserwowanych rejestrów do modelu.

Osobny pasywny obserwator **oryginalnego CPU i dispatchera ASAP**
sprawdza wszystkie 256 bajtów zimnego stosu przed pierwszym PLAY
rzeczywistych Barymag MD1/D15 i Spirit1 MD2/D8. Potwierdza cztery
zmienione bajty oraz zerową resztę strony przy SP=$FF. Nadal używa
przypiętego SHA `asap.c` z poprzednich etapów. Oryginalny ASAP ma
wyłączoną wyłącznie kontrolę `shift-base` dla znanego ujemnego
przesunięcia w inicjalizacji sinc; Sauti ma pełny UBSan.

Granice: duża macierz stosu korzysta z CPU Sauti, bez PCM i bez
przeplatania samplera między PLAY. Niezależny ASAP potwierdza zimny
punkt wejścia, nie całą tę macierz. Nie dowodzi to jeszcze pełnego
startu adaptera: pozostają czas całych ramek oczekiwania po INIT,
wejście przez wektor playera oraz zachowanie ciągłej siatki wywołań.


Odbiór etapu: NASM i portable, relokacje INIT=$0500/$0564/$0570,
łącznie **23 040 przypadków, 73 728 zachowujących PLAY i 42 467 328
zgodnych porównań bajtów stosu**. Pełna bramka MPT i obserwacja
oryginalnego ASAP zakończone kodem 0 z sanitizerami. Stare strumienie
MD1/MD2 zachowują swoje złote wyniki stosu, PCM, reset/seek i EOF.
Kontrole negatywne odrzuciły pominięcie zwykłego instrumentu 31
w trybie 0, użycie wektora $FFFF zamiast $D200 oraz dodatkową
zewnętrzną ramkę przed INIT 5.

Odtworzenie: `make test-atari8-mpt`; zewnętrzny player dodaje
`MPT_STARTUP_REFERENCE_DIR=/katalog/z/mpt.obx/i/mpt.labels`;
`PORTABLE=1` wybiera alternatywne jądra. Osobną obserwację ASAP
uruchamia dotychczasowe `probe_atari8_mpt_asap_startup.py` z katalogiem
ASAP, katalogiem wyjścia i plikami MD1/MD2 z sidecarami.
Logi: `build/mpt-startup-stack-audit/mpt-accepted.log`,
`nasm-{0564,0570}-accepted.log`, `portable-{0500,0564,0570}-accepted.log`,
`asap-accepted.log`, `negative-{instrument31,init-vector,outer-frame}.log`,
`inputs.json`, `tools.json`.


## Ramkowy prefiks sprzętu i początek PCM — 2026-12-16

<span style="color: #006A4E;">ukończone — prywatna kompozycja zimnego
INIT 0/3/2 z pełnym oczekiwaniem ramek, pamięcią, sprzętem, świeżym
początkiem PCM i kontekstem pending INIT. Ciągła siatka samplera oraz
przełączenie publicznych adapterów nadal otwarte.</span>

`atari8_mpt_startup_prefix_open` zwraca stan **przed pierwszym PLAY**:
połączony silnik trybu 0, zegar, rezydent, stronę zerową, stos i POKEY,
a także PC/A/X/Y/P pending INIT 5/6 oraz czas pierwszego dopuszczenia
wrappera. Kopiuje zimny rezydent i znane obrazy pamięci; pożycza
sparsowany moduł. Adres i format banku są jawne, a jego ładowanie
i wiązanie pozostają zadaniem właściciela strumienia. Konstruktor
odrzuca kolizję modułu z niezmodyfikowanym playerem i obszary poza
zadeklarowaną RAM $0200–$CFFF; warstwa ładowania może wcześniej
przenieść moduł. Brak alokacji, błędy pozostawiają wynik bez zmian.

Nowa `atari8_mpt_framed_init_queue` uwzględnia wejście przez wektor
JMP playera, właściwy INIT, RTS oraz zaparkowany czas sprzętu do
końca całej ramki. Zimny prefiks wykonuje kolejno 0/3/2: PAL daje
3×35 568 cykli, NTSC 3×29 868. Dotychczasowe planery bez oczekiwania
ramek zachowują swoje kontrakty i pozostają w starych profilach.

Po tej inicjalizacji sprzęt jest już przesunięty o trzy ramki,
lecz integrator użytkowego PCM jest świeży: pozycja i faza próbek
zaczynają się od zera. Próbki INIT są odrzucone. Samo odrzucenie
buforów przy zachowaniu starej fazy integratora dawałoby inny początek
strumienia. Obserwacja oryginalnego ASAP potwierdza trzy ramki CPU
przy nadal zerowym `sampleOffset` przed pierwszym PLAY.

Pierwszy wrapper jest dopuszczany w cyklu 9 kolejnej ramki. Jego
pending kontekst ma A=5/6, X według D8/D15, SP=$FF, **Y=2** oraz
zachowane V z INIT 0; pozostałe flagi to U, z C/I/D/Z/N wyzerowanymi.
V wynika z drugiego ADC w INIT 0, przed przejęciem rejestrów przez hosta.
Dotychczasowe testy INIT 5/6 miały jawne Y=0, co nie opisywało tego
konkretnego wejścia ASAP. Nowa funkcja rezydenta z jawnym Y zachowuje
zapisany bajt 2; stary interfejs nadal oznacza Y=0. Oryginalny ASAP
potwierdza Y=2 na pierwszym wejściu i zapisany Y=2 po aktywacji samplera.

**Dwa poziomy czasowania:** granice ramek i pierwsze dopuszczenie
hosta pochodzą z ASAP. Krawędzie instrukcji i zapisów używają własnego
modelu ANTIC Sauti (sloty refresh 25,29,…,57), a nie zgrubnego dodawania
9 cykli przez ASAP przy zdarzeniu linii. Nie przedstawiamy tych dwóch
modeli jako identycznych co do każdej krawędzi ani PCM jako bitowo
zgodnego z rendererem ASAP.

Nowy wzorzec wykonuje oryginalne MPT na CPU/POKEY Sauti: trzy pełne
INIT z parkowaniem, zerowanie fazy użytkowego integratora, pierwszy
zachowujący PLAY i pending INIT 5/6 do J7/K2. Porównuje czasy RTS,
każdy zapis POKEY, PCM, cały stan sprzętu/integratora oraz wszystkie
znane bajty rezydenta, strony zerowej i stosu. Nie importuje stanu
sprzętu ani rejestrów CPU do konstruktora. Macierz podstawowa ma
288 przypadków: MD1/D8, MD1/D15, MD2/D8; PAL/NTSC; 8/44,1/192 kHz;
pozycje 0/1 i osiem przesunięć adresu modułu obejmujących obie strony
granic ADC i stron pamięci. Sprawdza też STOP jako pierwszy PLAY.
Konstruktor produktu zatrzymuje się przed tym PLAY; dalsze przejście
jest na tym etapie składane w teście z istniejących komponentów.

Pozostaje produkcyjne połączenie pierwszego PLAY i INIT samplera
z wykonawcą instrukcji oraz zakotwiczenie kolejnych dopuszczeń do
właściwej siatki. Publiczne adaptery nadal używają swoich jawnych
poprzednich profili; ten etap nie promuje nowego domyślnego odtwarzania.


Odbiór etapu: NASM i portable, relokacje playera $0500/$0564/$0570,
łącznie **1728 konfiguracji, 90 768 identycznych początkowych ramek PCM
i 14 764 032 zgodne porównania znanych bajtów pamięci**. Dotyczy to
prefiksu i pierwszego PLAY/INIT samplera, z dużą częścią ciszy INIT/STOP,
a nie odbioru całych utworów. Cała dotychczasowa bramka MPT i niezależna
obserwacja oryginalnego ASAP zakończone kodem 0 z sanitizerami.
Kontrole negatywne wykryły zachowanie starej fazy PCM z INIT,
zgubienie Y=2, pominięcie JMP wektora oraz pominięcie pełnego oczekiwania
ramkowego. Stare wywołania INIT i domyślne profile zachowują zachowanie.

Odtworzenie: `make test-atari8-mpt`; zewnętrzny player dodaje
`MPT_STARTUP_REFERENCE_DIR=/katalog/z/mpt.obx/i/mpt.labels`;
`PORTABLE=1` wybiera alternatywne jądra. Logi i identyfikatory wejść:
`build/mpt-framed-init-audit/mpt-accepted.log`,
`nasm-{0564,0570}-accepted.log`, `portable-{0500,0564,0570}-accepted.log`,
`asap-accepted.log`, `negative-{pcm-origin,pending-y,vector-jmp,frame-wait}.log`,
`inputs.json`, `tools.json`.


## Pierwszy PLAY i wejście wykonawcy samplera — 2026-12-16

<span style="color: #006A4E;">ukończone — prywatna produkcyjna kolejka
pierwszego zachowującego PLAY i INIT 5/6 oraz przekazanie do wykonawców
instrukcji MD1/MD2. Kolejne dopuszczenia muzyki i publiczne adaptery
pozostają otwarte.</span>

`atari8_mpt_startup_first_queue` zastępuje ręczne składanie pierwszego
PLAY/INIT w teście. Uwzględnia prolog i epilog wrappera, wektor JMP,
oryginalny kontekst pending INIT oraz projekcję rezydenta, strony zerowej
i stosu. Zdarzenia PLAY i INIT tworzą jedną kolejkę PCM. Nie odrzuca
początku dźwięku: klient odbiera próbki od pozycji zero, po czym dopiero
może wykonywać instrukcje samplera. Operacja jest jednorazowa;
błąd także po części obliczeń pozostawia stan i wynik bez zmian.

Nowy prywatny nagłówek `atari8_mpt_startup_sampler.h` wiąże ten stan
z istniejącymi wykonawcami MD1 albo MD2. Zachowuje rzeczywiste PC,
A/X/Y/P i czas wejścia do J7/K2, w tym I=0 oraz V odziedziczone z INIT 0,
zamiast domyślnych flag dawnego konstruktora wykonawcy. Oba wyniki
(player i executor) zatwierdza razem. Dane banku są pożyczone;
nie dodaje alokacji, całego obrazu RAM ani zastępczych zer dla nieznanych
odczytów. Właściciel nadal dostarcza znane obszary pamięci i musi
opróżnić kolejkę audio do cyklu wejścia przed krokiem CPU.

Wzorzec uruchamia oryginalny player MPT z ASAP na CPU/POKEY Sauti,
a następnie porównuje wynik produkcyjnego rozruchu i **128 kolejnych
instrukcji samplera**: PC, rejestry, flagi, czasy, cały stos i stronę
zerową, zapisy POKEY, PCM oraz stan sprzętu i integratora. Dla każdej
instrukcji korzysta z bieżących projekcji pamięci, bez importowania
rejestrów i sprzętu ze wzorca do produktu. Odrębne testy sprawdzają
późny błąd bez częściowego zapisu, ponowne wywołanie, niezgodne flagi
lub zegar oraz odbiór PCM po jednej próbce.

Odbiór: NASM i portable, relokacje $0500/$0564/$0570, łącznie
**1728 konfiguracji, 221 184 granice instrukcji, 134 448 ramek PCM
i 66 465 792 porównania znanych bajtów pamięci**. Pełna bramka MPT
oraz sześć konfiguracji backend/relokacja zakończone kodem 0 pod
ASan/UBSan/LSan. Cztery kontrole negatywne wykrywają odrzucenie
początkowego PCM, wymuszenie I=1, zgubienie V i brak epilogu wrappera.
Kontrole negatywne uruchomiono z ASan/UBSan bez sprawdzania wycieków.

**Zakres dowodu:** początek samplera w tej macierzy jest w dużej części
nieaktywny lub bezczynny. Nie dowodzi to jeszcze odgrywania kolejnych
nut, siatki okresowych PLAY, pełnych utworów ani naturalnego końca.
Nadal obowiązuje rozróżnienie modeli czasowania ASAP/Sauti z poprzedniego
etapu: oryginalne instrukcje są wzorcem wykonanym na sprzęcie Sauti;
nie jest to deklaracja bitowej zgodności z rendererem audio ASAP.
Publiczne strumienie i ich wcześniejsze profile pozostają bez zmian.
Następny krok to zakotwiczenie kolejnych dopuszczeń PLAY do siatki ramek,
z zachowaniem żywego kontekstu samplera i jawnej polityki końca.

Odtworzenie: `make test-atari8-mpt` z
`MPT_STARTUP_REFERENCE_DIR=/katalog/z/mpt.obx/i/mpt.labels`;
`PORTABLE=1` wybiera alternatywne jądra. Logi i identyfikatory wejść:
`build/mpt-bootstrap-audit/mpt-accepted.log`,
`nasm-{0564,0570}-accepted.log`, `portable-{0500,0564,0570}-accepted.log`,
`negative-{discard,irq-flag,overflow-flag,epilogue}.log`,
`inputs.json`, `tools.json`. Są to lokalne artefakty odbioru w ignorowanym
katalogu build, nie dodatkowe zasoby wymagane przez bibliotekę.


## Siatka PLAY po ramkowym rozruchu MD1/MD2 — 2026-12-16

<span style="color: #006A4E;">ukończone — prywatne połączenie ramkowego
rozruchu z istniejącą siatką instrukcyjną i kolejnymi zachowującymi PLAY,
także podczas aktywnego samplowania. Publiczna ścieżka rozruchu i polityka
końca utworu pozostają otwarte.</span>

`atari8_mpt_startup_run.h` wiąże pierwszy PLAY/INIT z istniejącą pętlą
MD1 albo MD2. Termin następnego PLAY wynosi **początek ramki po INIT
plus okres**, a nie czas pierwszego dopuszczenia (początek +9) ani jego
powrotu. Dalsze terminy zwiększają się o stały okres bez dryfu.
Pętla dopuszcza wywołanie na pierwszej ukończonej granicy instrukcji
po terminie, z dotychczasową obsługą WSYNC. Nie zmieniono publicznych
adapterów ani starego konstruktora pętli MD1.

Nowy `atari8_mpt_md1_run_open_entry` przyjmuje gotowy stan wykonawcy:
kopiuje jego rejestry, flagi, PC, wskaźniki i oba okna WSYNC, zamiast
budować świeży stan z domyślnym I=1. MD2 korzysta z istniejącego
konstruktora przyjmującego wykonawcę. Konstruktor rozruchu zatwierdza
player i pętlę wspólnie; nie zmienia źródła, nie konsumuje audio ani
nie przydziela pamięci. Zbyt wczesny termin, poprzedzający wejście
samplera, jest jawnie odrzucany. Błędy wejścia i przepełnienie czasu
pozostawiają wyniki bez zmian. Test sprawdza m.in. zachowanie pełnego
stanu MD1 z oknami WSYNC dla wszystkich 32 dozwolonych kombinacji
binarnych flag w czterech profilach rozruchu MD1.

Właściciel nadal odpowiada za opróżnianie kolejki PCM i spójne projekcje
rezydenta, strony zerowej i stosu po instrukcjach i PLAY. Nie powstaje
obraz całego RAM ani nowa polityka odczytów nieznanych obszarów.
Nie zmieniono istniejącego terminalnego RTS do $FFFF: ramkowy rozruch
ASAP nie ma takiej zewnętrznej ramki, więc nie wolno traktować starej
polityki zakończenia jako rozwiązanej dla nowej ścieżki.

Nowy wariant wzorca `probe_atari8_mpt_framed_reference --periodic`
wykonuje zimny INIT 0/3/2, pierwszy PLAY i INIT 5/6, a potem osiem
**kolejnych** PLAY z wykonywaniem samplera między nimi. Używa własnego
pełnego banku 16 próbek, dzięki czemu sprawdza faktyczne zapisy DAC,
a nie tylko początkowe bezczynne pętle. Każda instrukcja i każde
wywołanie porównują PC/A/X/Y/P, cykl, stos, stronę zerową, zapisy
POKEY, PCM i stan sprzętu/integratora; po PLAY porównywany jest też
cały rezydent z nakładkami bieżącego samplera. Wzorzec to oryginalne
instrukcje MPT z ASAP wykonywane na CPU/POKEY Sauti. Macierz obejmuje
MD1/D8, MD1/D15 i MD2/D8, PAL/NTSC, adresy modułu z V=0/V=1 i 8 kHz.
Dotychczasowy test rozruchu zachowuje szerszą macierz 8/44,1/192 kHz.

Osobny pasywny obserwator oryginalnego ASAP zapisuje teraz osiem
pierwszych dopuszczeń z ich absolutnymi terminami i cyklami wejścia.
Dla rzeczywistych `barymag.md1` i `spirit1.md2` potwierdza terminy
0, 35 568, 71 136, … względem początku odtwarzania po trzech INIT,
z wejściem CPU przy terminie lub później w tej samej linii. Dotyczy
to tych dwóch przykładów PAL. Nie zrównujemy zgrubnych zdarzeń linii
ASAP z krawędziami ANTIC Sauti ani ich rendererów PCM.

Odbiór siatki po rozruchu: NASM i portable, relokacje $0500/$0564/$0570,
łącznie **72 konfiguracje, 576 kolejnych PLAY,
3 182 832 granice instrukcji, 93 752 zapisy samplera,
84 958 ramek PCM i 816 708 096 porównań bajtów pamięci**.
Macierz i pełna bramka MPT przeszły z ASan/UBSan/LSan; dotychczasowe
strumienie zachowują wyniki reset/seek/STOP/TRACK0 i błędów. Trzy kontrole
negatywne wykrywają przesunięcie początku siatki o 9 cykli, wymuszenie I=1
i dryf terminu po powrocie PLAY; te odmiany uruchomiono bez LSan.
Obserwator oryginalnego ASAP przeszedł z sanitizerami z dotychczasowym
wyjątkiem wyłącznie `shift-base` dla jego inicjalizacji sinc.

Nie jest to odbiór całych utworów, ich naturalnego końca ani kompletnego
planera zdarzeń ASAP. Przed promocją pozostają właściciel nowej ścieżki,
jej reset/seek i podutwory oraz poprawna polityka końca bez sztucznej
ramki $FFFF. Ta macierz nie rozszerza dowodu na te obszary.

Odtworzenie: dotychczasowe `make test-atari8-mpt` z
`MPT_STARTUP_REFERENCE_DIR=/katalog/z/mpt.obx/i/mpt.labels` uruchamia
teraz także wariant okresowy; `PORTABLE=1` wybiera alternatywne jądra.
Pasywny pomiar ASAP nadal uruchamia `probe_atari8_mpt_asap_startup.py`
z katalogiem ASAP, katalogiem wyjścia oraz plikami MD1/MD2 z sidecarami.
Logi: `build/mpt-periodic-startup-audit/mpt-accepted.log`,
`nasm-{0564,0570}-accepted.log`, `portable-{0500,0564,0570}-accepted.log`,
`asap-accepted.log`, `asap-accepted/md{1,2}-startup.txt`,
`negative-{anchor,irq-flag,drift}.log`, `inputs.json`, `tools.json`.
Artefakty lokalnego odbioru pozostają w ignorowanym build.


## STOP bez zewnętrznej ramki RTS — 2026-12-16

<span style="color: #006A4E;">ukończone — prywatna ramkowa ścieżka
MD1/MD2 kończy jawny STOP na granicy przed zewnętrznym RTS, po oddaniu
PCM rozpoczętych instrukcji. Nie wykonuje powrotu przez niezainicjalizowany
stos. Publiczna promocja, reset/seek i podutwory nowej ścieżki pozostają
otwarte.</span>

Oryginalny sampler po wyzerowaniu TYPSMP przez STOP wychodzi z J7/K1
lub K2. Ostatni RTS oczekuje zewnętrznej ramki, której rozruch ASAP
nie zakłada. Zimny stos tego profilu ma SP=$FF i zera pod $0100/$0101;
wykonanie instrukcji skierowałoby CPU pod $0001. Nie wolno dopisywać
na potrzeby samplera fikcyjnego adresu $FFFF do rzeczywistej historii
stosu. Dodatkowy krok oryginalnego CPU we wzorcu potwierdza ten skok,
lecz jest wykonywany dopiero po porównaniu logicznego końca, poza
zakresem PCM produktu.

Pętle MD1/MD2 mają prywatną opcję `stop_before_outer_rts`. Nowe
konstruktory ramkowego rozruchu włączają ją; istniejące konstruktory
zostawiają wyłączoną, zachowując poprzedni profil ze sztucznym powrotem.
Po jawnym STOP wywołania muzyki ustają, ale wykonywany jest rozpoczęty
fragment samplera, w tym wewnętrzne powroty ze stosu i ewentualne
pozostałe zapisy DAC. EOF pojawia się dopiero przed zewnętrznym RTS:
MD1 przy `INIT+$13A`, MD2 przy `K2+71`, poza K6. Wymaga logicznego
STOP sekwencji, TYPSMP=0 i opróżnionej kolejki audio. Stan wykonawcy
nie udaje wykonanego RTS: `returned` pozostaje false, PC/stos/sprzęt
pozostają na tej granicy. Ponowny EOF nie zmienia stanu ani wyniku.
Nie dopisuje się sześciu cykli RTS, próbek ciszy ani ramki powrotu.

Weryfikacja obejmuje także odrzucenie żądania EOF przy nieodebranym
PCM lub nieprawidłowych flagach oraz zachowanie starego profilu:
po wyłączeniu opcji ten sam wykonawca nadal wykonuje terminalny RTS.
Opcja nie zmienia znaczenia istniejącego TRACK0, które jest skończoną
polityką hosta przy kolejnym terminie PLAY, a nie fizycznym STOP playera.
Nie jest to twierdzenie o naturalnym końcu dowolnego zapętlonego utworu
ani o dalszej pracy CPU ASAP po STOP. Pierwszy PLAY będący już STOP
przed INIT 5/6 nadal wymaga obsługi przez przyszłego właściciela strumienia.

Wariant `probe_atari8_mpt_framed_reference --stop` idzie od zimnego
rozruchu przez nuty, aktywne próbki i następny rozkaz STOP w tracku.
Porównuje każdą instrukcję i każdy PLAY z oryginalnym playerem na
CPU/POKEY Sauti: PC/A/X/Y/P, cykle, cały stos i stronę zerową, rezydent
po PLAY, zapisy POKEY, PCM i stan sprzętu/integratora. Nie dopuszcza
przedwczesnego EOF w chwili STOP. Weryfikuje powtarzalność EOF oraz
osobno diagnozuje skok oryginalnego RTS pod $0001. Nie rozszerza to
wcześniejszych dowodów na pełny dispatcher lub renderer audio ASAP.

Odbiór: NASM i portable, relokacje $0500/$0564/$0570, MD1/D8,
MD1/D15 i MD2/D8, PAL/NTSC, moduł z V=0/V=1, 8 kHz. Łącznie
**72 zakończenia STOP, 1 152 kolejnych PLAY,
7 381 574 porównań instrukcji samplera, 129 608 zapisów DAC,
169 740 ramek PCM i 1 893 079 040 porównań bajtów pamięci**.
Po STOP wykonano jeszcze 286 rozpoczętych instrukcji łącznie, bez
wykonania zewnętrznego RTS w produkcie. Macierz i pełna bramka MPT
przeszły ASan/UBSan/LSan; poprzednie testy profili ze sztucznym powrotem,
TRACK0, reset/seek i błędów pozostały zgodne. Trzy kontrole negatywne
wykrywają wykonanie zewnętrznego RTS oraz przedwczesny EOF po STOP
osobno dla MD1/MD2; te odmiany uruchomiono bez LSan.

Odtworzenie: dotychczasowe `make test-atari8-mpt` z
`MPT_STARTUP_REFERENCE_DIR=/katalog/z/mpt.obx/i/mpt.labels` uruchamia
teraz także `--stop`; `PORTABLE=1` wybiera alternatywne jądra.
Logi: `build/mpt-unframed-stop-audit/mpt-accepted.log`,
`nasm-{0564,0570}-accepted.log`, `portable-{0500,0564,0570}-accepted.log`,
`negative-{outer-rts,md1-early,md2-early}.log`, `inputs.json`, `tools.json`.
Artefakty odbioru pozostają w ignorowanym build.


## Właściciel ramkowego odtwarzania, reset i seek — 2026-12-16

<span style="color: #006A4E;">ukończone — prywatne strumienie MD1/MD2
przyjmują jawny profil ramkowego rozruchu, kopiują jego zasoby i obsługują
odczyt PCM, reset, seek oraz STOP. Publiczny wybór tego profilu i szerszy
odbiór rzeczywistych utworów pozostają otwarte.</span>

Opcja `framed_startup` w prywatnych konfiguracjach istniejących strumieni
włącza sprawdzone INIT 0/3/2, pierwszy PLAY w trybie 0, pending INIT 5/6
i siatkę samplera. Domyślne false zachowuje wcześniejszy profil; publiczny
SDK nadal wybiera dotychczasowe zachowanie. Nie zmieniono publicznego
ABI, rejestru formatów ani wspólnych jąder POKEY/CPU. Nowy profil wymaga
zimnego rezydenta, refresh=true, wrappera $D200 i first_play_delay=0:
terminy wynikają z początku ramki, nie z dowolnej zwłoki po INIT.
MD1 nie przyjmuje tu zastępującego pamięć callbacku guest_read.

Moduł, bank, rezydent, tabele i opcjonalny obraz niskiej RAM pozostają
kopiowane do właściciela. Pierwsza kolejka audio nie jest opróżniana
przy otwarciu: użytkownik otrzymuje PCM od świeżej pozycji zero, bez
próbek trzech ramek INIT. Player, pętla, strona zerowa, stos i rezydent
pochodzą z jednego rozruchu. Reset odtwarza go z zachowanych kopii;
seek liniowo odgrywa do żądanej próbki i zatwierdza wynik dopiero po
powodzeniu. W odczycie, reset i seek nie ma nowych alokacji. Otwarcie
nadal ma trzy miejsca alokacji: właściciela oraz obrazy modułu i banku.
Kontekst własnego alokatora musi jak dotąd żyć do zamknięcia strumienia.

Zwykły STOP korzysta z granicy przed zewnętrznym RTS. Jeśli już pierwszy
PLAY był STOP, właściciel oddaje całą kolejkę pierwszego PLAY/INIT,
a następnie zwraca EOF bez wykonywania samplera i kolejnego PLAY.
To jawna polityka końca hosta, nie deklaracja dalszej pracy CPU ASAP
po tym STOP. Dokładny EOF jest przewijalny; seek poza nim pozostawia
bieżące odtwarzanie bez zmian. LIMIT pozostaje trwałym błędem odczytu,
a nie EOF; również nieudany seek z takim błędem nie zmienia pozycji.

W nowym profilu $D200 jest adresem wirtualnego pobierania instrukcji
wrappera, a odczyty danych POKEY zachowują znaczenie sprzętowe. Nie
zwracamy przy nich syntetycznych bajtów kodu wrappera. W MD2 wyłączono
dla tego profilu stary ogólny fallback zerowej RAM: poza własnymi obrazami,
projekcjami i zdefiniowanymi odczytami I/O brak danych pozostaje błędem.
Stary jawny profil MD2 zachowuje swoją zadeklarowaną zimną RAM.

Wariant wzorca `probe_atari8_mpt_framed_reference --owned` porównuje
cały PCM do STOP z oryginalnym MPT na CPU/POKEY Sauti, a potem sprawdza
odczyty strumienia, reset, seek do początku/środka/ostatniej próbki/EOF,
nieudany seek poza końcem, porcje 1/37, trzy błędy alokacji, błędne
konfiguracje, trwały LIMIT i brak alokacji po otwarciu. Nadpisuje oryginalne
moduł, bank i rezydent po sukcesie open. Macierz obejmuje też pozycję 1,
gdzie pierwszy PLAY od razu wykonuje STOP. Nie rozszerzamy tej zgodności
na bitowy PCM renderera ASAP ani pełny dispatcher zdarzeń.

Odbiór: NASM i portable w relokacjach $0500/$0564/$0570, MD1/D8,
MD1/D15 i MD2/D8, PAL/NTSC, adresy modułu z V=0/V=1, start 0/1 i 8 kHz.
Łącznie **144 konfiguracje strumienia**, każda z porównaniem PCM,
reset, seek i próbami błędów; wzorzec obejmuje 170 172 ramek PCM,
7 381 574 instrukcje samplera i 1 893 489 152 porównania bajtów
pamięci. Liczniki dotyczą wzorca oryginalnego CPU i nie doliczają
wielokrotnych odtworzeń podczas testów seek. Pełna bramka MPT oraz
macierz nowych strumieni przeszły ASan/UBSan/LSan; dotychczasowe złote
wyniki publicznych adapterów i starych profili zostały zachowane.
Trzy kontrole negatywne wykrywają odrzucenie początkowego PCM,
pominięcie pierwszego STOP i częściowe zatwierdzenie nieudanego seek;
negatywne odmiany uruchomiono bez LSan.

Odtworzenie: dotychczasowe `make test-atari8-mpt` z
`MPT_STARTUP_REFERENCE_DIR=/katalog/z/mpt.obx/i/mpt.labels` uruchamia
teraz także `--owned`; `PORTABLE=1` wybiera alternatywne jądra.
Logi: `build/mpt-owned-framed-audit/mpt-accepted.log`,
`nasm-{0564,0570}-accepted.log`, `portable-{0500,0564,0570}-accepted.log`,
`negative-{pcm-drop,initial-stop,seek-rollback}.log`, `inputs.json`, `tools.json`.
Artefakty odbioru pozostają w ignorowanym build.

Do promocji pozostają publiczna konfiguracja profilu, szersze rzeczywiste
MD1/MD2, podutwory i odbiór skończonych polityk innych niż jawny STOP na
tej nowej ścieżce. Wzorzec obejmuje dwa jawne start_position; nie dowodzi
jeszcze automatycznego wykrywania wszystkich podutworów. Nadal wymagane
są jawne zasoby oryginalnego układu playera, bez dołączania jego binariów.


## Rzeczywiste MD1/MD2 i jawna zimna RAM — 2026-12-16

<span style="color: #006A4E;">ukończone — ramkowy profil odtwarza
zweryfikowane rzeczywiste prefiksy barymag/spirit1; usunięto odmowę
odczytu zimnej RAM przez nieaktywną perkusję MD2. Publiczna promocja,
pełne utwory i podutwory nadal wymagają dalszego odbioru.</span>

`spirit1.md2` wykazał ograniczenie poprzedniego profilu: nieaktywny tor
perkusji nadal wykonuje LDA (ADRS2),Y i zwiększa wskaźnik. Po dojściu do
$0200 strumień zgłaszał UNSUPPORTED, mimo że oryginalny player kontynuuje
odczyt zimnej RAM. Diagnoza wskazała $0200 w cyklu 342 938 przy PC=$0D30;
PAL/8 kHz kończył się błędem po 1065 ramkach zamiast poprawnego prefiksu.
Nie należy zastępować całego nieaktywnego toru ciszą: wciąż wykonuje
instrukcje i może czytać pamięć lub sprzęt.

ASAP w `ASAP_LoadWithExtraFiles` zeruje `cpu.memory` przed ładowaniem
modułu, banku i playera. Ramkowy profil MD1/MD2 deklaruje teraz pozostałą
RAM **$0200–$CFFF jako zimną, zerową pamięć**. Własne obrazy modułu/banku,
rezydent, strona zerowa i stos zachowują pierwszeństwo. W tym stałym
playerze zmienne zapisy należą do tych projekcji; nietknięte obszary nie
wymagają osobnego bufora ani alokacji. Granica nie obejmuje I/O ani ROM;
pozostają wcześniejsze jawne odczyty sprzętowe i odmowa nieznanych
obszarów poza zadeklarowaną RAM. Starsze profile zachowują swoje kontrakty.
To rozszerza deklarację pamięci prywatnego `framed_startup`, a nie
wprowadza ogólnego fallbacku dla dowolnego playera lub programu 6502.

Nowy `probe_atari8_mpt_framed_song.c` ładuje zewnętrzne rzeczywiste
pliki z ASAP: `barymag.md1` z `barymag.d15` oraz `spirit1.md2` z
`spirit1.d8`. Zgodnie z istniejącym planem ładowania tworzy ich obrazy
kanoniczne. Oryginalny player na CPU/POKEY Sauti wykonuje samodzielnie
trzy INIT z parkowaniem pełnych ramek, pierwszy PLAY i INIT 5/6 oraz
kolejne zachowujące PLAY. Nie importuje stanu CPU/POKEY do strumienia.
Strumień jest nieprzezroczystym właścicielem; porównywane są cały PCM,
pozycja, reset, wybrane seek oraz zachowanie po nieudanym seek.

Każdy przypadek kończy się przy następnym terminie po 128 rzeczywistych
PLAY, przed wstrzyknięciem 129. wywołania. Strumień musi wtedy zwrócić
LIMIT, także przy powtórnym odczycie; seek poza ten prefiks ma zwrócić
LIMIT i zachować dotychczasową pozycję. **To nie jest EOF, cały utwór ani
naturalny koniec.** Wzorzec kontroluje oryginalne granice instrukcji,
a przez nieprzezroczysty interfejs porównuje PCM, nie pełne wewnętrzne
rejestry strumienia. Nie deklarujemy bitowej zgodności z osobnym
rendererem ASAP ani jego zgrubnym planerem zdarzeń linii.

Pełna bramka MPT przeszła ASan/UBSan/LSan; dotychczasowe profile
zachowały wyniki. Usunięcie obsługi zimnej RAM ponownie kończy test
UNSUPPORTED po 1065 ramkach PAL/8 kHz, więc wzorzec wykrywa tę regresję
(kontrola negatywna z ASan/UBSan bez LSan). Dodatkowa odmiana, która
zwraca zero przed sprawdzeniem projekcji RAM, przechodzi ten prefiks
spirit1: nie uznajemy tego krótkiego utworu za dowód czułości na wszystkie
priorytety pamięci. Wynik tej próby zachowano w `negative-results.json`.
Brak katalogu playera przy włączonym teście utworów jest jawnie odrzucany,
zamiast pomijać porównanie.

Odbiór rzeczywistych prefiksów: NASM i portable, relokacje
$0500/$0564/$0570, oba moduły, PAL/NTSC i 8/48 kHz: **48 przypadków,
6 144 PLAY i 3 160 560 identycznych ramek PCM**.
Oryginalny CPU przeszedł 47 999 772 granic wykonywania w tym wzorcu;
liczba nie dolicza odtworzeń wykonywanych przez strumień przy seek.
Cała macierz zakończona kodem 0 pod ASan/UBSan/LSan.

Odtworzenie: `MPT_STARTUP_REFERENCE_DIR=/katalog/z/playerem`
`MPT_FRAMED_SONG_DIR=/katalog/asap/examples make test-atari8-mpt`;
`PORTABLE=1` wybiera alternatywne jądra. Bez katalogu piosenek pozostaje
standardowy dotychczasowy odbiór. `MPT_FRAMED_SONG_CALLS` zmienia limit
prefiksu (domyślnie 128); wzorzec nie interpretuje go jako długości utworu.
Logi: `build/mpt-framed-song-audit/mpt-accepted.log`,
`nasm-{0564,0570}-accepted.log`, `portable-{0500,0564,0570}-accepted.log`,
`unmapped.log`, `negative-ram-refusal.log`, `inputs.json`, `tools.json`.
Artefakty odbioru oraz oryginalne zewnętrzne zasoby pozostają poza
wersjonowanymi danymi biblioteki.

## Jawny ramkowy rozruch MD1/MD2 w SDK — 2026-12-17

<span style="color: #006A4E;">ukończone — publiczne adaptery MD1/MD2
udostępniają opcjonalny rozruch ramkowy, bez zmiany ABI i domyślnego
profilu legacy; macierz PCM, reset/seek/STOP i pełna regresja MPT
przeszły ASan/UBSan/LSan.</span>

Adaptery `md1-experimental` i `md2-experimental` udostępniają sprawdzony
prywatny rozruch przez **`mpt.startup=framed`**. Dotyczy to MD1 z D8/D15
oraz MD2 z D8. Nadal trzeba dostarczyć zimny rezydent oryginalnego MPT 2.4,
bank, adres PLAY i okres w liniach. Nie dołączamy binarnego playera,
nie dodajemy automatycznego wykrywania profilu, wyszukiwania banków ani
rejestracji domyślnej. Wzorcowy kod playera i dwa przykłady utworów
pochodzą z przypiętego ASAP `466f96690aefeb09e51706b793f62a16f87644f0`.

| Wybór | Wymagania zasobów | Zachowanie |
| --- | --- | --- |
| Brak opcji lub `mpt.startup=legacy` | Dotychczasowy wrapper: 15 bajtów od co najmniej $0200, przed bazą playera PLAY−3; jawne opóźnienie pierwszego PLAY | Dotychczasowy profil od wejścia samplera, z jego kontraktem pamięci i siatki |
| `mpt.startup=framed` | Wrapper $D200, first_play_delay=0, jawny okres scanlines | INIT 0/3/2 po pełnej ramce, zachowujący pierwszy PLAY i INIT 5/6; PCM od nowego początku po trzech ramkach; dalsze PLAY zakotwiczone w początku ramki |
| Inna wartość lub niespójny wrapper/opóźnienie | — | INVALID_ARGUMENT, bez otwartego strumienia |

**Rozmiar struktur zasobów, funkcje i numer ABI nie zmieniają się.**
Pole tekstowej opcji korzysta z istniejącego mechanizmu SDK. Walidacja
zasobów przy tworzeniu deskryptora dopuszcza teraz także $D200/zerowe
opóźnienie; otwarcie sprawdza jego zgodność z wybranym profilem. Samo
utworzenie deskryptora z nowymi zasobami nie włącza rozruchu ramkowego.
Dotychczasowe zasoby bez nowej opcji zachowują poprzednie działanie.

Właściciel nadal kopiuje moduł, bank, rezydent, tabele i opcjonalne 236
bajtów niskiej RAM. Reset/seek nie potrzebują ponownego dostępu do
oryginalnych zasobów. Ramkowy profil wykorzystuje istniejące projekcje
strony zerowej, stosu i rezydenta; nietknięta RAM $0200–$CFFF jest jawnie
zerowa po sprawdzeniu załadowanych obrazów i projekcji. Nie alokuje to
osobnego bufora 64 KiB. I/O nie jest częścią tej zerowej RAM. Pierwsza
kolejka PCM pozostaje do odczytu, także gdy pierwszy PLAY zatrzymuje
utwór; naturalny STOP kończy się przed RTS bez zewnętrznej ramki stosu.

Limit PLAY pozostaje ograniczeniem pracy, **nie długością ani EOF**.
Adapter zwraca przy nim istniejący UNSUPPORTED_FEATURE i komunikat
`PLAY call limit reached`, także z poprawnymi ramkami przed błędem.
SDK zapamiętuje ten błąd. Seek, który ponownie przekroczy limit, zachowuje
pozycję i nie zapisuje actual, lecz pozostawia SDK w stanie błędu do
udanego seek/reset. OUT_OF_RANGE, np. przekroczenie limitu czasu seek,
pozostaje nielepki; można kontynuować od poprzedniej pozycji. Testy
rozróżniają te ścieżki zamiast traktować LIMIT jako zwykły EOF.

Nowa odmiana `probe_atari8_mpt_framed_reference --public-owned` otwiera
strumień przez SDK i prywatny rejestr aplikacji. Porównuje cały nieliniowo
miksowany PCM z oryginalnymi instrukcjami playera wykonywanymi przez CPU
Sauti. Sprawdza trzy profile banku/samplera, PAL/NTSC, dwa położenia
modułu i dwie pozycje startowe, w tym STOP na pierwszym PLAY. Po otwarciu
nadpisuje moduł, bank, rezydent i struktury zasobów. Obejmuje reset,
wycinki seek, ostatnią ramkę, dokładny EOF, odmowę seek za końcem i
ponowny odczyt EOF. Jednostkowe testy adapterów sprawdzają też wybór
profilu i odmowę czterech kolejnych alokacji bez wycieków. Istniejące
porównania PCM legacy obejmują zarówno brak opcji, jak i jawne `legacy`.

`probe_atari8_mpt_framed_song --public` obejmuje `barymag.md1`/D15
oraz `spirit1.md2`/D8, PAL/NTSC i 8/48 kHz, po 128 PLAY. Przechodzi
przez SDK i rejestr, porównuje cały nieliniowy PCM prefiksu, reset,
seek oraz lepkie błędy limitu i odzyskanie po udanym seek. Poprzedni
prywatny wariant z liniowym miksem pozostaje osobną regresją.
**To nadal wzorzec oryginalnych instrukcji na CPU/POKEY Sauti, nie dowód
bitowej zgodności z osobnym rendererem ani planerem zdarzeń ASAP.**
Odbiór nie deklaruje pełnych utworów, ich długości ani odkrywania
podutworów. Obowiązują wcześniejsze ograniczenia profilu MPT 2.4.

Odtworzenie podstawowego odbioru:
`MPT_STARTUP_REFERENCE_DIR=/katalog/z/playerem`
`MPT_FRAMED_SONG_DIR=/katalog/asap/examples sh tests/run_atari8_mpt_tests.sh`.
Dla alternatywnych jąder: `PORTABLE=1` oraz
`sh tests/run_atari8_mpt_startup_tests.sh` z tymi samymi zmiennymi.
Bez jawnych katalogów zewnętrzne porównania pozostają opcjonalne;
jednostkowe testy adapterów i rozruchu działają bez tych zasobów.

Macierz publicznego profilu: NASM i portable, relokacje playera
$0500/$0564/$0570, ASan/UBSan/LSan:

| Zestaw | Konfiguracje | Identyczne ramki PCM |
| --- | ---: | ---: |
| Syntetyczne MD1/D8, MD1/D15, MD2/D8 do STOP lub STOP na pierwszym PLAY | 144 | 170 172 |
| Rzeczywiste prefiksy dwóch plików, po 128 PLAY | 48 | 3 160 560 |

Syntetyczny licznik obejmuje dodatkowo 1152 kolejnych zachowujących
callbacków PLAY (bez pierwszych PLAY rozruchu). Rzeczywisty wzorzec
wykonał 6144 PLAY i 47 999 772 granice samplera. Liczby nie doliczają
odtworzeń na potrzeby reset/seek. Cała macierz zakończyła się kodem 0.
Kontrola negatywna wyłączająca przekazanie `framed_startup` z adapterów
została wykryta osobno przez publiczny test MD1 i MD2 (obie odmowy
otwarcia; ASan/UBSan, bez LSan).

Artefakty w `build/md-public-framed-audit/`: `mpt-accepted.log`,
`portable-accepted.log`, `{nasm,portable}-{0564,0570}-accepted.log`,
`{nasm,portable}-song-{0564,0570}-accepted.log`, `negative-results.json`,
`source-inputs.json`, `tools.json`, `totals.json`. Zawierają także hashe
zewnętrznych playerów, źródeł ASAP i dwóch zestawów moduł/bank.
Źródła, testy i wzorce pozostały zamrożone podczas odbioru.

Pełna bramka `tests/run_atari8_mpt_tests.sh` również zakończyła się
kodem 0 pod ASan/UBSan/LSan, w tym dotychczasowe MPT/MPD, MD1/MD2,
wykonawcy, pamięć, PCM, reset/seek, limity i profile legacy. Odbiór
portable obejmował pełny skrypt rozruchu oraz dodatkowe relokacje
publicznego profilu, nie ponowne wykonanie całej bramki MPT.

## MPT: rzeczywisty korpus i wszystkie wejścia ASAP (2026-12-17)

<span style="color: #006A4E;">ukończone — powtarzalny audyt pozycji
startowych i poprawka porównania paddingu w teście. Odbiór korpusu nadal
zwraca kod 1: Overmind_8 wymaga obsługi pamięci spoza obrazu modułu.</span>

ASAP `466f96690aefeb09e51706b793f62a16f87644f0` rozpoznał w lokalnym ASMA
457 oryginalnych obrazów MPT, 154 MD1 i 31 MD2. Ten audyt odtwarzania
obejmuje **tylko 457 MPT**. Obrazy wyeksportowano przez zewnętrzny
`asapconv`, zachowując ścieżki źródłowych SAP, hashe obu plików i wynik
konwersji. Wszystkie źródłowe SAP tego podzbioru są PAL/312 scanlines.
Nie importowano muzyki ani kodu ASAP do biblioteki lub repozytorium.

Oryginalne SAP deklarują razem 478 podutworów (8 plików wielopodutworowych).
Po osobnej konwersji wyeksportowanych MPT do SAP, ASAP wskazuje jednak
**551 pozycji startowych**, w tym 68 modułów z więcej niż jedną pozycją.
Zatem sama lista SONGS oryginalnego SAP nie pokrywa wszystkich wejść
analizowanych przez ASAP w obrazie natywnym. Nie oznacza to jeszcze
551 różnych muzycznie utworów ani gotowego odkrywania wejść w Sauti.

Nowy `tests/probe_atari8_mpt_all_subsongs.py` sprawdza każdą taką pozycję.
Rozpoznaje wyłącznie dwa układy instrukcji INIT emitowane przez przypięty
writer MPT ASAP: pojedyncze wejście $04F3 i tabela wejść z INIT=$04EF,
z PLAYER=$0503. Weryfikuje pełny obraz modułu, względne położenie tabeli,
instrukcje rozruchu, JMP oryginalnego playera, unikalność pozycji 0..127,
liczbę SONGS, brak nakładających się segmentów i niepowtarzalność tagów.
Nie zgaduje map nieznanych wrapperów. Historyczny nienormalizowany zapis,
którego obrazu nie można potwierdzić, pozostaje niezweryfikowany.
Podstawa układu wrapperów: zewnętrzny `asap.c`, funkcje
`ASAPWriter_WriteExecutableHeaderForSongPos`, `ASAPWriter_WriteMptInit`
i `ASAPWriter_WriteMptPlaySong`; parser narzędzia jest niezależny.

Dla każdej pozycji runner uruchamia istniejący
`probe_atari8_mpt_sequence_reference`: oryginalny player MPT 2.4 na CPU
Sauti przeciwko natywnemu silnikowi, od INIT, z własnym czasowaniem i
RANDOM. Porównuje sterowanie, instrumenty, uporządkowane zapisy i cykle,
PCM, końcowy stan POKEY/integratora oraz reset/seek. Wymaga kodu procesu
0 i jednoznacznego dowodu liczby wywołań/PCM; krótsze okno bez jawnego
STOP/granicy TRACK0 jest błędem. Raport zapisuje także odmowy i kończy
się kodem 1, jeśli choć jeden moduł pozostaje nieporównany.

Wyniki PAL/8 kHz, NASM, -O2, po maksymalnie 128 PLAY na wejście:

| Zakres | Wynik |
| --- | --- |
| Pierwsza pozycja każdego z 457 modułów | 456 porównań zgodnych; 1 odmowa parsera |
| Wszystkie pozycje z potwierdzonych wrapperów | 550/551 zgodnych, 456/457 kompletnie porównanych modułów |
| Porównane wywołania i PCM wszystkich wejść | 70 400 PLAY, 11 295 350 identycznych ramek PCM |
| Naturalne zakończenia w tym oknie | 0 STOP, 0 granic TRACK0; wszystkie sukcesy obejmują całe 128 PLAY |
| Rzeczywiste przypadki pod ASan/UBSan/LSan | Crazy Frog, Orto Puzzle i Das Boot X: 12/12 wejść, 246 444 ramki PCM, kod 0 |
| Regresja syntetyczna pod ASan/UBSan/LSan | 144 konfiguracje MPT/MPD, PAL/NTSC, raw/refresh, 8/44,1/192 kHz, zwykła/przekroczona siatka; 1 234 570 ramek PCM, 11 004 pominięte terminy, kod 0 |

Nie dodaje się do tych sum ponownych odtworzeń na reset/seek ani osobnego
pierwszego przebiegu korpusu. Pełny korpus uruchomiono w -O2 bez
sanitizerów; sanitizery obejmują jawnie wymieniony podzbiór i syntetykę.
To porównania z oryginalnymi instrukcjami na **CPU/rendererze Sauti**,
nie bitowa zgodność z osobnym rendererem ASAP. Nie potwierdzają pełnych
TIME, pętli, długości, naturalnych końców ani domyślnego SDK wszystkich
podutworów. MD1/MD2 i rzeczywisty korpus MPD pozostają poza tym odbiorem.

Pierwsza próba -O2 ujawniła też wadę testu: `memcmp` całego Atari8Core
obejmował bajty paddingu po `stereo`. Na tej konfiguracji sizeof(Core)=1012,
sizeof(Pokey)=504, offset(stereo)=1008, a różnił się bajt 1009.
Ten sam plik przechodził istniejący wariant -O1/ASan. Teraz porównanie
sprawdza `stereo` oraz pełne obrazy obu POKEY osobno. Nadal porównuje
cały integrator i wszystkie ramki PCM; nie wyłącza sprawdzania sprzętu.
Wszystkie 457 pierwotnych odmów paddingu zachowano oddzielnie od wyników
po tej poprawce. Kod produkcyjny nie został zmieniony.

### Pozostała luka: Overmind_8

`Composers/Sychowicz_Lukasz/Overmind_8.sap` ładuje moduł $DE00–$EA47
oraz player $04F3–$0DB2. Wskaźnik instrumentu 31 ma wartość **$DBAA**, poza
oboma segmentami. To faktycznie używane dane, nie martwy wpis: pattern 0
zaczyna się od `5F BF 06`, a oryginalny player wybiera instrument 31 na
kanałach 2 i 3 już w pierwszym dekodowanym wierszu.

Osobna kopia diagnostyczna parsera ignoruje wyłącznie ten jeden wpis
w metadanych, zachowując wszystkie oryginalne bajty dla CPU. Oryginalny
CPU raportuje instrument 31/$DBAA na obu kanałach. Native z potraktowaniem
go jako nieobecny przewiduje 1644 cykle prefiksu sterowania zamiast
2094 na oryginalnym CPU (z refresh). Diagnostyka kończy się kodem 1;
nie jest zaliczona do odbioru ani włączona do biblioteki.

Samo pominięcie wskaźnika lub podstawienie pustego instrumentu gubi więc
również rzeczywistą ścieżkę czasową. Następna implementacja musi rozróżnić
zerowy wskaźnik od istniejącego instrumentu odczytywanego z pamięci poza
plikiem, jawnie dostarczyć/odtworzyć odpowiednią pamięć i zachować cykle.
Dotychczasowa ścisła odmowa parsera pozostaje do czasu takiej implementacji.
Nie przyjęto ogólnej reguły ignorowania nieprawidłowych wskaźników.

Nowy `test_atari8_mpt_subsong_probe.py`, włączony do bramki MPT, sprawdza
układy 1/2/32 wejść, zmienione obrazy i instrukcje, duplikaty, nakładanie,
ucięcia, nieprzedstawialne pozycje oraz status procesu/kompletność dowodu
PCM. Udawany krótki sukces bez końca jest odrzucany; jawna granica
skończonego odtwarzania pozostaje dopuszczona. Test przeszedł. Po zmianie
narzędzi nie powtarzano całej bramki produkcyjnych dekoderów MPT.

Odtworzenie audytu:
`python3 tests/probe_atari8_mpt_all_subsongs.py KORPUS PROBE PLAYER LABELS ASAPCONV RAPORT.json --calls 128 --rate 8000 --jobs 2`.
PROBE to bieżące binarium `probe_atari8_mpt_sequence_reference.c`, budowane
również przez `MPT_SEQUENCE_REFERENCE_DIR=... sh tests/run_atari8_mpt_tests.sh`.
Szybkie testy narzędzia: `python3 tests/test_atari8_mpt_subsong_probe.py`.

Artefakty: `build/mpt-corpus-audit/extraction.json`,
`all-entries.json/.log/.exit` (kod 1), `sanitized.json/.log/.exit`,
`synthetic-sanitized.log/.exit`, `source-inputs.json`,
`accepted-totals.json`, `prefix/report.json`, zachowane odmowy sprzed
poprawki paddingu oraz `dangling-trace.log/.exit`. Hashe 146 plików
źródeł i testów pozostały zgodne przez odbiór. Długi odbiór RMT działa
oddzielnie i nie używa zmienionych tu narzędzi MPT.

## MPT: jawna pamięć instrumentów i własność SDK (2026-12-17)

<span style="color: #006A4E;">ukończone — jawny zasób instrumentów MPT/MPD, publiczny konstruktor z własnością bajtów i porównanie Overmind_8 przez całe 5500-wywołaniowe okno; obie pełne bramki rodzinne przeszły.</span>

Nowa ścieżka rozwiązuje potwierdzony przypadek aktywnego instrumentu
Overmind_8 poza plikiem bez usuwania jego wskaźnika. Prywatne
`atari8_mpt_parse_instruments()` przyjmuje dodatkowy, niemodyfikowalny
`Atari8MptInstrumentMemory`: bajty, rozmiar i fizyczny adres jednego
ciągłego okna. `atari8_mpt_parse()` nadal używa poprzedniej ścisłej
walidacji. Jawne okno jest obecnie obsługiwane tylko przez MPT/MPD;
MD1/MD2 zachowują dotychczasowe kontrakty zasobów.

Niezerowy wskaźnik instrumentu zachowuje fizyczny adres i pozostaje
obecnym instrumentem nawet przy samych zerowych bajtach. Wspólna funkcja
sprawdza dostępną końcówkę właściwego bufora; obwiednia, modulacja i oba
zegary używają jej zamiast odejmowania wskaźników dwóch różnych alokacji.
Parser nie zmienia bajtów modułu, nie podstawia pustego instrumentu i nie
konstruuje brakującej RAM. Zewnętrzny instrument nie skraca logicznych
ścieżek ani widoków obiektów w samym pliku.

Zasób musi być rozłączny z modułem, stroną zerową/stosem oraz I/O
$D000–$D7FF, mieścić się przed końcem 64 KiB i pokrywać 48 bajtów od
każdego używanego zewnętrznego wskaźnika. Player dodatkowo odrzuca kolizje
z oryginalnym układem rezydenta [PLAY−3, PLAY−3+$920) i tablicami basu,
a także zawijanie ich zakresów. Patterny i ścieżki pozostają ograniczone
do modułu. To model jawnych, stałych danych instrumentu, nie pełna
emulacja dynamicznej RAM, stosu, samomodyfikującego drivera lub I/O.
Relokacja modułu z takimi odwołaniami wymaga osobnego rozwiązania;
obecne narzędzia relokacji zachowują ścisły parser i odmawiają.

Publiczny `maktabasauti_mpt_codec_init()` i osobny nagłówek
`maktabasauti/maktabasauti_mpt.h` wprowadzają deskryptor z takimi zasobami
do prywatnego rejestru aplikacji. Wymaga nadal jawnego profilu MPT 2.4,
wariantu/zegara i odpowiednich tablic basu. Deskryptor oraz zasoby żyją
dla przyszłych otwarć. Każdy aktywny dekoder posiada kopię modułu, basu
i dokładnie podanego okna: nadpisanie wejścia i struktury zasobów po
open nie zmienia read/reset/seek. Nowy profil wykonuje trzy alokacje;
wbudowany ścisły deskryptor nadal dwie. Nie ma rezerwacji 64 KiB ani
automatycznego wyboru/wyzerowania nieznanej pamięci.

Dodano nową strukturę i symbol SDK. Układy istniejących **publicznych**
struktur i numer ABI są niezmienione; prywatny Atari8Mpt dostał widok
opcjonalnego okna. Istniejące jądra NASM nadal wykonują sterowanie,
obwiednie i modulację; nowa logika dotyczy opisu, granic i własności
buforów, bez mechanicznego przepisywania działającego C do asemblera.

### Odbiór

| Obszar | Wynik |
| --- | --- |
| Granice parsera | 8 profili MPT/MPD; ścisły parser/NULL, niezmieniony moduł i zasób, dokładna końcówka 48 bajtów, okno większe i widok przesunięty, alias hostowego bufora z wejściem, błędne wskaźniki i atomowe odmowy zakresów/I/O/kolizji; MD1/MD2 z tym oknem odrzucone |
| Kolizje playera | Odmowa rezydenta i jego obszaru zapisywalnego, obu tablic basu i zawijających się zakresów bez zmiany stanu wyjściowego |
| Publiczny właściciel | 8 konfiguracji, 20 283 zgodne ramki PCM: MPT/MPD, PAL/NTSC, 8/48 kHz, prywatny rejestr SDK; zniszczone źródłowe bajty i zasoby po open, reset/seek/EOF, wszystkie 3 odmowy alokacji i sprzątanie błędów konfiguracji |
| Oryginalny player | 288 konfiguracji, 1 089 441 zgodnych ramek PCM i 144 naturalne STOP; zero/filter/RANDOM, adresy $9000/$90F1/$FFD0, MPT/MPD, PAL/NTSC, raw/refresh, 8/48 kHz, zapisy/cykle/stan i reset/seek |
| Publiczny SDK przeciw CPU | 144 powyższe konfiguracje z refresh, w tym 72 naturalne STOP; cały PCM, rejestr, wczesny i późny seek, reset, rzeczywisty EOF lub odzyskanie po lepkim limicie |
| Pełna regresja rodzinna | Dwa pełne przebiegi ASan/UBSan/LSan, kod 0: NASM i PORTABLE=1, z MPT_SEQUENCE_REFERENCE_DIR; obejmują istniejące testy MPT/MPD/MD1/MD2, pamięci/PCM/seek/reset/limitów oraz porównania oryginalnego playera MPT |
| Publiczne nagłówki | C99 pedantic i C++17, stałe ABI i struct_size, kod 0 |

Liczby macierzy podano na jeden wariant bramki; nie sumuje się powtórzeń
NASM/portable ani replay na seek/reset. Publiczny MPT zachowuje istniejący
profil z refresh. Surowe taktowanie jest oddzielną regresją prywatnego
silnika; nie wprowadzono nowej opcji SDK do jego przełączania.

Wzorzec CPU ładuje zasób **bezpośrednio z argumentów CLI**, niezależnie od
widoku utworzonego przez parser. Pierwsza kontrola negatywna zamienia
dostarczone bajty na zera w prywatnym widoku; druga zeruje tylko kopię
właściciela SDK. Obie zostają wykryte dla niezerowego instrumentu:
pierwsza na czasie prefiksu sterowania (1917 zamiast 1921 w wybranym
przypadku raw), druga przez różnicę PCM publicznego SDK przy zgodnym
prywatnym silniku. Sam test rzeczywistego Overmind_8 z zerową RAM nie
wykryłby takiego błędu, stąd osobne niezerowe przypadki.

Overmind_8 ma osobny odbiór ASan/UBSan/LSan, PAL/8 kHz, NASM, jawne
48 zerowych bajtów pod $DBAA: **5500 PLAY, 55 000 uporządkowanych zapisów,
882 458 ramek PCM**, wszystkie zgodne przez prywatny player i publiczny
SDK z oryginalnymi instrukcjami na CPU Sauti. To 110,30725 s wyjścia,
obejmujące deklarowane przez źródłowy SAP TIME 107,84 s, z dodatkowym
późnym seek/reset i odzyskaniem SDK po limicie. Nie wystąpił STOP ani
TRACK0: limit pozostaje błędem pracy, nie EOF ani wykrytą długością.
Źródłowy plik i wskaźnik $DBAA nie są poprawiane ani relokowane.

Poprzedni raport 550/551 pozostaje historycznym wynikiem **bez zasobu**
i nadal ma kod 1. Nowy odbiór potwierdza dodatkową, jawnie skonfigurowaną
ścieżkę dla jego jedynej odmowy. Nie przeliczono tego raportu na sukces
ani nie dodano automatycznego uzupełniania pamięci w domyślnym profilu.
Wbudowany deskryptor nadal odmawia Overmind_8 bez zasobu aplikacji.

Dalsze ograniczenia: automatyczne profile/zasoby, odkrywanie podutworów,
pętli i długości, pełne przyjęcie szerszego korpusu MD1/MD2 i zgodność
sprzętowa POKEY pozostają otwarte. Oryginalny program wykonuje CPU i
renderer **Sauti**; porównanie nie jest zewnętrznym analogowym wzorcem
PCM ani pełnym dispatcherem ASAP. Nie zmieniono pozostałych rodzin.

Odtworzenie:
`MPT_SEQUENCE_REFERENCE_DIR=/katalog/z/playerem ATARI8_MPT_OUT=build/mpt-memory-check sh tests/run_atari8_mpt_tests.sh`;
wariant przenośny: `PORTABLE=1` i inny ATARI8_MPT_OUT.
Publiczne nagłówki: `make test-maktabasauti-headers`.
Dla rzeczywistego przypadku probe przyjmuje końcowe
`--instrument-memory 0xdbaa zero-instrument.bin`; publiczne porównanie
wybierają `MPT_PUBLIC_INSTRUMENT_MEMORY=1`, `MPT_AUTOMATIC_PLAYER=1`,
`MPT_ENGINE_PCM_REFRESH=1`, `MPT_ENGINE_PCM_RATE=8000`. Wartość 5500 jest
budżetem wywołań, nie deklaracją końca. Profile i player pochodzą z
przypiętego zewnętrznego ASAP; nie są częścią biblioteki.

Artefakty `build/mpt-instrument-memory-audit/`: `accepted.log/.exit`,
`portable.log/.exit`, `overmind-sdk-accepted.log/.exit`,
`negative-zero.log/.exit`, `negative-owned-zero.log/.exit`,
`headers.log/.exit`, `source-inputs.json`, `reference-inputs.json`,
`headers-inputs.json`, `tools.json` i `accepted-totals.json`.
Wyniki są wydzielone od wcześniejszego audytu korpusu. Zgodność hashy
256 plików wejściowych jest sprawdzana po odbiorze. Długi odbiór RMT
korzysta z własnych niezmienionych binariów i źródeł.

## 2026-12-17 — mapa podutworów MPT/MPD i wybór przez SDK

<span style="color: #006A4E;">Wykrywanie wejść i wybór przez mpt.subsong
przeszły porównanie 551 pozycji w 457 modułach z oryginalnym odtwarzaczem.</span>

Nowe `atari8_mpt_songs` przechodzi tablice kolejności w module.
Każdy dotąd nieodwiedzony początek jest kandydatem. Skok FF na ścieżce
0 przenosi odczyt na wskazaną pozycję. Kandydat musi dojść do przynajmniej
jednego zestawu czterech numerów wzorców mniejszych od 64. Oddzielny numer
przejścia odróżnia cykl od wejścia we wspólną końcówkę. Sam STOP albo
cykl samych skoków nie tworzy podutworu. Każde przejście obejmuje najwyżej
128 pozycji. Odczyty respektują długości logiczne i fizyczne kanałów.
Skanowanie nie uruchamia CPU, nie alokuje pamięci i nie zmienia odtwarzacza.

W profilu mpt24 `mpt.subsong` wybiera indeks od zera. Bez tej opcji
pozostaje surowa pozycja 0 lub podane `mpt.start_position`.
Równoczesny wybór obiema metodami jest błędem. Tagi `mpt.songs`,
`mpt.subsong` oraz `mpt.start_position` udostępniają liczbę wejść,
indeks i pozycję startową. Ręczne wejście wewnątrz podutworu może nie
mieć odpowiadającego indeksu. Nie zmieniono publicznych struktur ABI.

Za wzorzec służą nowe konwersje oryginalnego asapconv oraz kod INIT
w wygenerowanym SAP, sprawdzany przez `probe_atari8_mpt_all_subsongs.py`.
Wybór przez SDK dostaje wyłącznie numer podutworu. Oryginalny player 6502
dostaje pozycję odczytaną z INIT. Sprawdzane są indeks, liczba wejść,
pozycja, pełny prefiks PCM, wczesny i późny seek, reset i wynik po limicie.
Próba obejmuje 457 modułów, w tym 68 wieloutworowych, oraz wszystkie
551 wejść. Zgodne jest 11 315 887 ramek mono przy 8 kHz PAL.
Wszystkie przebiegi osiągnęły budżet 128 wywołań PLAY. Żaden nie osiągnął
STOP ani końca ścieżki w tym oknie. Oryginalny program korzysta z CPU
i renderera Sauti. To kontrola wyboru, czasu i cyfrowego przebiegu
we wskazanym oknie bez niezależnej weryfikacji analogowego brzmienia.

Dla Overmind_8 podano oddzielnie 48 zerowych bajtów pod adresem DBAA
przez istniejący mechanizm pamięci instrumentu. Pozostałe moduły używają
zwykłego deskryptora. Wcześniejsza odmowa bez zasobu pozostaje aktualna.
Do standardowego wywołania skryptu korpusu należy dodać
`--native-subsongs --instrument-memory Composers__Sychowicz_Lukasz__Overmind_8.sap.mpt 0xdbaa cold.bin`.
Raport i hashe narzędzi są w `build/mpt-song-map/corpus.json`.
Kontrole negatywne odrzucają brak potwierdzenia SDK, błędną liczbę
podutworów, nieprawidłową pozycję i różnicę w liczbie ramek.

Próby syntetyczne MPT oraz MPD obejmują dwa różnie brzmiące wejścia,
porównanie indeksu 1 z pozycją 2, EOF, seek do ostatnich 32 próbek,
reset, skoki do wcześniejszego utworu, samopętlę, zakończenie na innym
kanale, niepełną ścieżkę, konflikt parametrów i zakres indeksów.
Mapa opisuje strukturę kolejności. Nie wylicza długości z tempa i poleceń
wzorca ani nie certyfikuje odtwarzalności danych instrumentu.
Moduły o ponad 128 pozycjach, zerowym tempie lub zerowej liczbie wierszy
pozostają poza tym trybem. Wybór MD1/MD2 przez indeks, rozpoznawanie
profilu i rzeczywiste czasy oraz granice pętli wymagają dalszej pracy.

Pełne bramki rodziny MPT przeszły dla NASM i PORTABLE=1 z ASan, UBSan
i kontrolą wycieków. Oba procesy zakończyły się kodem 0. Dowody obejmują
nowy test podutworów oraz istniejące testy MPT/MPD/MD1/MD2. Logi są
w `build/mpt-song-map/suite-0.log` i `suite-1.log`.

## 2026-12-17 — wybór podutworu także w MD1 i MD2

Adaptery `md1-experimental` i `md2-experimental` przyjmują teraz opcję
`mpt.subsong`. Po sprawdzeniu modułu i banku używają mapy kolejności
`atari8_mpt_songs`, a wskazaną pozycję przekazują do istniejącego
strumienia. Nie zmieniono samego playera ani publicznego ABI.
Równoczesne `mpt.start_position` daje `E_INVALID_ARGUMENT`, indeks
spoza mapy daje `E_OUT_OF_RANGE`. Parametry banku i rezydenta pozostają
jawne. Odczyt tagów mapy w tych dwóch adapterach pozostaje do dodania.

<span style="color: #006A4E;">Testy adapterów MD1 i MD2 przeszły dla NASM
i portable z ASan/UBSan/LSan, cztery procesy zakończyły się kodem 0.</span>
Dodatkowe 18 konfiguracji obejmuje MD1 z D8 i D15 oraz MD2 z D8,
PAL/NTSC i 8000/44100/192000 Hz. Syntetyczna ścieżka zawiera STOP na
pozycji 1, a drugi podutwór zaczyna się na pozycji 2. PCM wybranego
indeksu 1 porównano z ręcznie otwartym strumieniem pozycji 2.
Sprawdzono pełny wynik, EOF, seek, kontynuację po nieudanym seek,
reset i własność danych po wyzerowaniu zasobów aplikacji.
Istniejące przypadki domyślnego wyboru nadal są uruchamiane oddzielnie.
Testy sprawdzają też ujemny indeks, indeks spoza mapy i konflikt opcji.

Pierwsza wersja danych testowych dawała mniej niż 112 próbek przy 8 kHz.
Wydłużono okres wywołań tylko dla nowych przypadków do 131 linii,
aby wszystkie dotychczasowe punkty seek mieściły się w utworze.
Skrypty pomocnicze początkowo tylko kompilowały program. Końcowe dowody
obejmują wykonanie wszystkich czterech binariów. Logi i polecenia są
w `build/md-subsong-audit/`. Odtworzenie przez standardowe skrypty
`tests/run_atari8_mpt_md1_exec_tests.sh` i
`tests/run_atari8_mpt_md2_run_tests.sh`, także z `PORTABLE=1`.
Zakres tego etapu obejmuje syntetyczne podutwory. Pełny korpus rzeczywistych
MD1/MD2, ich długości i zgodność sprzętowa nadal wymagają odbioru.
Obie kontrole negatywne wymuszające pozycję 0 zamiast wykrytej pozycji
podutworu zakończyły się kodem 1 na porównaniu liczby próbek i PCM.
Niepowodzenia dotyczą wykonania testów, oba programy się skompilowały.

## 2026-12-17 — MD1 z rzeczywistych plików przez wybór podutworu SDK

Rozszerzono test oryginalnego programu MD1 o zmienną
`MD1_ORACLE_SUBSONG`. Numer jest sprawdzany w mapie modułu, a pozycja
przekazywana do prywatnego playera i rejestru X oryginalnego INIT 2.
Most publicznego SDK przekazuje zamiast pozycji opcję `mpt.subsong`.
Po otwarciu kontynuuje istniejące porównania pełnego PCM, końca budżetu,
resetu i seek. Brak zmiennej zachowuje dotychczasowe wywołania testu.
Test nie zmienia źródeł oryginalnego playera.

Dwa lokalne moduły MD1 z D15, `barymag.md1` i `ZEROSIGN.MD1`, mają po
jednym wejściu pod pozycją 0. Oba przeszły oryginalny player z profilem
PAL, odświeżaniem i nieliniowym miksem przy 48 kHz przez 1000 wywołań
PLAY. Dla każdego uzyskano 962762 zgodne ramki PCM oraz zgodny wynik po
resecie i seek. Budżet daje LIMIT, a nie naturalny EOF.
Dla Barymag sprawdzono 76948 zapisów DAC i 6226456 porównań całego
stosu, dla ZEROSIGN 146318 zapisów DAC i 5447897 porównań stosu.
Każdy przebieg sprawdzał też 1001 pełnych obrazów rezydenta 2336 bajtów.
To wynik kompilacji zoptymalizowanej. Nie obejmuje innych indeksów ani
całych rzeczywistych utworów.

Odtworzenie wymaga skompilowania public-reference przez
`tests/run_atari8_mpt_md1_exec_tests.sh` z `MPT_MD1_REFERENCE_DIR`.
Bezpośrednie wywołanie ma postać
`MD1_ORACLE_SUBSONG=0 /path/to/public-reference /path/to/mpt.obx /path/to/mpt.labels song /path/to/music.md1 d15 /path/to/bank.d15`.
Dla tego wariantu zmienna wymaga rzeczywistego modułu i publicznego
binarnego testu z definicją MD1_PUBLIC_ORACLE.
Artefakty są w `build/md1-real-subsong/`, wraz z hashami wejść.
Źródłem porównania jest oryginalny program 6502 wykonywany przez CPU
Sauti ze wspólnym rendererem. Zgodność analogowego brzmienia pozostaje
oddzielnym wymaganiem.

<span style="color: #006A4E;">Barymag przeszedł również pełny opisany
prefiks pod ASan/UBSan/LSan, kod 0 i te same 962762 ramki.</span>
Próba indeksu 1 przy mapie z jednym wejściem została odrzucona kodem 1.

## 2026-12-17 — rzeczywisty MD2 przez indeks podutworu SDK

Rozszerzono publiczny test oryginalnego MD2 o `MD2_ORACLE_SUBSONG`.
Dla trybu `--song-stream` numer jest sprawdzany w mapie modułu.
Oryginalny INIT 2 dostaje pozycję w X, prywatny model otrzymuje tę samą
pozycję, a publiczny adapter wybiera wejście wyłącznie przez `mpt.subsong`.
Bez zmiennej pozostaje wcześniejsza ścieżka testowa.

Lokalny przykład ASAP `spirit1.md2` z `spirit1.d8` ma jedną pozycję
początkową 0. Przebieg PAL przez publiczne SDK porównuje cały strumień
z oryginalnym programem 6502, wykonuje 3456 wywołań i daje 3327026 ramek
przy 48 kHz. Włączone są odświeżanie pamięci i nieliniowy mikser.
Koniec jest polityką `track0` sprawdzaną niezależnie na stanie oryginalnego
CPU, bez wymagania, aby oryginalny program wykonał STOP. Granica jest
sprawdzana przed kolejnym PLAY, a dodatkowy odczyt musi dać EOF.
Próba nieistniejącego indeksu 1 daje kod 1 przed odtwarzaniem.
Ten rzeczywisty plik nie sprawdza wyboru kolejnych indeksów.

Odtworzenie po kompilacji public-reference przez
`tests/run_atari8_mpt_md2_run_tests.sh` z `MPT_REFERENCE_DIR`:
`MD2_ORACLE_SUBSONG=0 /path/to/public-reference /path/to/mpt.obx /path/to/mpt.labels --song-stream /path/to/spirit1.md2 /path/to/spirit1.d8 10000`.
Ostatnia liczba jest budżetem bezpieczeństwa wywołań, a nie długością.
Logi, polecenia i SHA-256 źródeł oraz zewnętrznych zasobów znajdują się
w `build/md2-real-subsong/`. Nie dołączono obcej muzyki ani playera do
biblioteki. Wzorzec wykonuje oryginalny program na CPU Sauti i wspólnym
rendererze, więc zgodność analogowego POKEY nadal wymaga osobnego dowodu.

<span style="color: #006A4E;">Pełne odtwarzanie Spirit1 przez wybór
podutworu SDK przeszło dla PAL i NTSC, także pod ASan/UBSan/LSan.</span>
Każdy przebieg wykonał 3456 wywołań. PAL dał 3327026 próbek mono,
NTSC dał 2768365. Odbiór obejmuje koniec `track0` i kolejny odczyt EOF.
Te dwa wyniki pochodzą z wcześniejszej wersji testu bez bufora całego PCM.

Rozszerzony test przy jawnym `MD2_ORACLE_SUBSONG` zachowuje wzorcowy PCM
z oryginalnego CPU. Bufor istnieje wyłącznie w narzędziu, zaczyna od
65536 ramek i rośnie przez realloc ze sprawdzaniem przepełnienia.
Porównywane są próbki po resecie oraz seek do pozycji 0, 1, 37, połowy,
ostatniej próbki i końca. Próba seek poza koniec musi zachować pozycję
oraz dalsze próbki. Bez zmiennej rzeczywiste pliki zachowują poprzedni
tryb bez tego bufora, a syntetyczne testy nadal używają swojego wzorca.

<span style="color: #006A4E;">Rozszerzony test reset/seek przeszedł dla
PAL i NTSC zarówno w -O2, jak i z ASan/UBSan/LSan, kod 0.</span>
Pierwsze przebiegi dały łącznie 6095391 zgodnych ramek PCM. Liczba ta
nie dolicza próbek ponownie odtworzonych w sześciu próbach seek i resecie.
Hashy końcowego źródła należy szukać w `seek-inputs.json`, a hashy
wcześniejszej wersji testu w `inputs.json`. Log końcowy ma nazwę
`spirit-seek-sanitized.log`. Oddzielny log `spirit-sanitized.log`
dokumentuje wcześniejszy odbiór odtwarzania i EOF.

## 2026-12-17 — odbiór MPT/MPD według zadeklarowanego TIME

Nowa opcja `--declared-time` w `probe_atari8_mpt_all_subsongs.py`
wybiera dla każdego wejścia liczbę wywołań wystarczającą do pokrycia
TIME z nowo skonwertowanego pliku ASAP. `--calls` jest wtedy maksymalnym
budżetem, a nie wspólną długością prefiksu. Okres wynosi 312 linii dla
MPT i 156 dla MPD, zegar PAL 1773447 Hz. Wymagana liczba wywołań to
sufit z TIME podzielonego przez ten okres. Weryfikowana jest również
liczba wydanych próbek, co zapobiega przyjęciu przedwczesnego EOF.
Dopuszczone końcowe pokrycie może wykraczać poza TIME o mniej niż
jeden okres. Brak czasu, zero, niepoprawne pole, inny FASTPLAY, NTSC
w referencji lub przekroczenie maksymalnego budżetu oznaczają odmowę.
To osobny tryb obok dotychczasowego testowania prefiksów.

Testy kontrolne obejmują obie częstotliwości wywołań MPT/MPD, próg
budżetu, liczbę wpisów TIME, zerowy i niepoprawny czas, niewłaściwy
zegar, za mało próbek po STOP oraz krótszy nieterminalny przebieg.
`--cases` wymaga nowego pustego katalogu. Zapisuje manifest narzędzi,
parametrów i hashy modułów, następnie atomowo zapisuje osobny JSON po
każdym ukończonym module. Ponowienie do zajętego katalogu jest błędem,
więc nie miesza dowodów różnych przebiegów. Test CLI sprawdza te pliki
oraz odmowę ponownego użycia katalogu.

<span style="color: #006A4E;">Pięć rzeczywistych modułów przeszło próbę
pełnych okien TIME, 1047396 zgodnych ramek PCM przez SDK i oryginalny
player 6502.</span> To Golonka, Magic_of_Words_1/2/3 oraz Overmind_8.
Dla ostatniego użyto istniejącego jawnego widoku 48 zerowych bajtów
instrumentu pod DBAA. Żaden domyślny mechanizm nie dopisuje tych danych.
Artefakty tego odbioru to `build/mpt-duration-audit/selected.json/.log`.

Inwentaryzacja nowych konwersji ASAP wskazała dodatnie TIME dla 551
wejść w 457 modułach. Wyliczono 2622969 wywołań, najwyżej 20736 na
wejście. Pełny odbiór został uruchomiony z czterema procesami roboczymi
oraz `--native-subsongs --declared-time --calls 100000` i istniejącym
jawnym zasobem Overmind_8. Jego wyniki będą w
`build/mpt-duration-audit/full.json`, `full.log` i `cases/`.
**Pełny zbiór nie jest jeszcze odebrany.** Raport pięciu modułów nie
stanowi dowodu pozostałych przypadków. Podczas odbioru zachowujemy
źródła skryptu i binaria wskazane hashami w `cases/manifest.json`.

TIME określa okno porównania, a nie automatycznie wykrytą długość
natywnego playera. Dekoder nadal może wymagać jawnej polityki końca lub
budżetu. Nie potwierdzono ponowienia pętli na podstawie flagi LOOP ani
analogowego brzmienia niezależnym emulatorem lub sprzętem. Wzorzec
nadal wykonuje oryginalny player na CPU i rendererze Sauti.

## 2026-12-17 — dokładna granica budżetu w teście oryginalnego playera

Długi audyt wykrył błędne oczekiwanie końcowego statusu publicznego
SDK. Gdy ostatnie dopuszczone PLAY kończy ostatni wzorzec, surowy
sekwencer w pętli testowej nie wykonał jeszcze kroku rozpoznającego
koniec ścieżki. SDK wykonuje ten krok przy kolejnym read i poprawnie
daje EOF bez próbek, zamiast błędu limitu. Dekoder sprawdza `track0`
przed budżetem i nie wymaga następnego wywołania oryginalnego CPU.

Test `probe_atari8_mpt_sequence_reference.c` sprawdza teraz kopię stanu
przy dokładnym wyczerpaniu budżetu. Akceptuje koniec ścieżki wyłącznie
gdy krok kopii zwraca EOF z odpowiednią przyczyną i bez zwiększenia
licznika wywołań. W pozostałych przypadkach wymaga LIMIT.
Nie wykonuje dodatkowego CPU PLAY i nie dopisuje PCM. Produkcyjny
player oraz polityka końca pozostają niezmienione.

Zachowany test diagnostyczny dla Intro_X pokazał rzeczywisty wynik
SDK EOF/0 próbek przy 3456 wywołaniach i 554504 zgodnych próbkach,
przy oczekiwanym przez stary test E_UNSUPPORTED_FEATURE.
Osobny przebieg poprawionego testu objął Intro_X, Puzzlenoid_2 i
Puzzlenoid_3, razem pięć wejść i 1879152 zgodne ramki PCM przez
zadeklarowane okna TIME. Raport jest w
`build/mpt-intro-duration-diagnostic/fixed.json`.

Długi audyt `build/mpt-duration-audit/` nadal wykonuje wcześniejsze,
niezmienione binarium. Jego odmowy pozostają w oryginalnych raportach.
Wyniki poprawionego narzędzia są osobnymi dowodami i nie zastępują
ich automatycznie. Pełny zbiór nadal wymaga końcowego odbioru.

<span style="color: #006A4E;">Osobny odbiór poprawionego testu przeszedł
również ASan/UBSan/LSan, kod 0, pięć wejść i 1879152 ramek PCM.</span>
`fixed-sanitized.json` zawiera identyczne liczniki jak `fixed.json`.
Trzy wejścia kończą się dokładnie na granicy ścieżki, dwa pozostają
w stanie granicy budżetu. Te dwa rodzaje wyników są raportowane osobno.

## 2026-12-17 — MD1 przez okna TIME oryginalnego ASAP

Test `probe_atari8_mpt_md1_exec_reference.c` obsługuje teraz jawny
`MD1_ORACLE_CALL_LIMIT=1..100000` dla rzeczywistego modułu. Domyślne
1000 wywołań pozostaje bez zmian. Wybrany budżet obejmuje oryginalny
CPU, model sekwencji i publiczny adapter oraz końcową kontrolę LIMIT.
Limit liczby kroków instrukcji rośnie proporcjonalnie do liczby PLAY
z arytmetyką 64-bitową. Nie zmieniono produkcyjnego dekodera.
Próby wartości 0, 100001, −1, pustej, z sufiksem i przekraczającej
zakres liczby zostały odrzucone przed odtwarzaniem.

Nowo wygenerowane przez oryginalny asapconv SAP deklarują Barymag
292655 ms i ZEROSIGN 84715 ms, oba z LOOP. Okna zweryfikowano dla
PAL, 312 linii, odświeżania i nieliniowego miksu przy 48 kHz.
Liczba wywołań pochodzi z sufitu TIME podzielonego przez nominalny
okres 312×114/1773447 s. Odpowiada to 14592 i 4224 wywołaniom.
Zbiorczy licznik próbek oryginalnego CPU obejmuje także inicjalizację
porównywaną z prywatnym modelem PCM. Hash publicznego SDK obejmuje
część po INIT. Te zakresy nie są tożsame i sam zbiorczy licznik nie
wyznacza liczby próbek wydanych przez SDK. Test porównuje faktyczny PCM
z oryginalnego programu, a nie tylko nominalną długość.

ZEROSIGN przeszedł 4224 wywołania, 688658 zapisów DAC i 4066446
zgodnych ramek PCM. Sprawdzono publiczny rejestr i dekoder, reset,
seek oraz błąd LIMIT po budżecie. Taki wynik obejmuje zadeklarowany
czas, ale nie jest automatycznie wykrytą długością czy dowodem końca
pętli. Zadeklarowaną flagę LOOP zachowano jedynie jako metadane.
Artefakty są w `build/md1-duration-audit/`, w tym `windows.json`,
`inputs.json`, `invalid-budgets.json`, konwersje SAP i logi.
Odtworzenie polega na dodaniu `MD1_ORACLE_CALL_LIMIT` do wywołania
public-reference opisanego w poprzednim etapie.

Nowy parametr budżetu przeszedł też ASan/UBSan/LSan w krótkim przebiegu
ZEROSIGN, 128 wywołań i 123304 próbki. W tym prefiksie oryginalny
sampler nie zapisał DAC, więc nie rozszerza to zakresu sanitizerów na
całą późniejszą aktywność próbek. Pełne okna tego etapu są porównywane
w kompilacji zoptymalizowanej, a wcześniejszy etap ma oddzielny odbiór
1000 wywołań Barymag pod sanitizerami.


<span style="color: #006A4E;">Barymag i ZEROSIGN przeszły całe wyznaczone
okna TIME przez oryginalny CPU i publiczny adapter, kod 0.</span>
Barymag wykonał 14592 PLAY i 2625774 zapisów DAC. Zbiorczy licznik
PCM wyniósł 14047524, w tym inicjalizacja porównywana prywatnie.
ZEROSIGN ma analogiczny licznik 4066446. Łącznie 18113970 dotyczy
przebiegu CPU i modelu, z wyżej opisanym zakresem publicznego SDK.
Sprawdzenie SDK obejmuje pełny hash po INIT, ponowienie po resecie,
seek do ostatniej próbki, tell oraz LIMIT bez dodatkowej próbki.
Dla Barymag porównano 74149922 pełne obrazy stosu i 14593 obrazy
rezydenta. Nie wykonano pełnych okien pod sanitizerami w tym etapie.
Nie traktujemy LOOP ani końca budżetu jako dowodu rzeczywistej pętli.

## 2026-12-17 — tagi wyboru MD1 i MD2

Deskryptory MD1 i MD2 udostępniają teraz `mpt.songs`, `mpt.subsong`
i `mpt.start_position` przez istniejący get_tag. Przy otwarciu zapisują
wyłącznie liczby i informację o dostępności mapy. Wspólny wewnętrzny
helper `atari8_mpt_selection_tags.h` nie zachowuje wskaźników modułu.
Odczyt nie alokuje pamięci, nie odtwarza muzyki i nie zmienia pozycji.
Publiczne struktury ABI i format PCM są niezmienione.

Przy ręcznym starcie wewnątrz utworu tag indeksu zwraca E_OUT_OF_RANGE.
Gdy mapa jest nieobsługiwana, liczba i indeks dają E_UNSUPPORTED_FEATURE.
Surowa pozycja nadal jest dostępna. Otwarcie wcześniejszego profilu
surowej pozycji nie zależy od sukcesu wykrywania. Sprawdzono to dla
zerowego tempa, które oryginalny licznik interpretuje z zawijaniem.
Nazwy tagów są identyczne i rozróżniają wielkość liter jak w MPT/MPD.

Testy MD1/D8/D15 i MD2/D8 obejmują wartości dla pierwszego i drugiego
podutworu, trzy częstotliwości, PAL/NTSC, własność po wyzerowaniu muzyki,
banku, rezydenta i struktur aplikacji, zbyt krótki bufor, pomiar potrzebnej
pojemności, NULL, nieznany klucz i niezmienione wyjście przy błędzie.
Sprawdzono także odczyt przez publiczny dekoder SDK. Pozostawiono pełne
istniejące porównania PCM, seek/reset/EOF i błędów alokacji adapterów.
Skrypty odtworzenia to `run_atari8_mpt_md1_exec_tests.sh` i
`run_atari8_mpt_md2_run_tests.sh`, także z PORTABLE=1. Artefakty odbioru
adapterów są w `build/md-selection-tags/`. Jest to metadana mapy kolejności,
a nie dowód długości, naturalnego końca ani odtwarzalności każdego wejścia.

<span style="color: #006A4E;">Cztery końcowe odbiory adapterów MD1/MD2
przeszły ASan/UBSan/LSan dla NASM i portable, wszystkie z kodem 0.</span>
Logi mają prefiks `accepted-md`. Wcześniejszy test publicznego SDK
błędnie zakładał jedno wejście w syntetycznych danych. Tablice zawierają
kolejny zestaw wzorców za STOP, więc mapa ma dwa wejścia. Poprawiono
oczekiwanie testu; nie zmieniano przez to algorytmu wykrywania.
Nie powtarzano pełnych porównań z oryginalnym CPU po tej zmianie tagów.

## 2026-12-17 — kontrola kompletności raportów długiego MPT

`tests/verify_atari8_mpt_duration_evidence.py` sprawdza pierwotny audyt
oraz osobne ponowienie i zapisuje pochodzenie każdego wybranego raportu.
Wymaga dokładnie jednego rekordu każdego modułu, kompletnego ponowienia
wszystkich wcześniejszych odmów, identycznych map, hashy modułu i SAP,
czasów, budżetów i parametrów uruchomienia. Wynik poprawnie odebranego
wejścia z pierwotnego audytu nie może zmienić liczby wywołań ani próbek.
Sprawdzane są osobne dowody publicznego SDK i oryginalnego playera,
minimalna liczba próbek, liczba wywołań wynikająca z TIME oraz zgodność
statusu końcowego z surowym logiem. Lista musi być kompletna względem
manifestu, a aktualne pliki modułów i narzędzi muszą mieć przypięte hashe.
Jawna pamięć instrumentu również wymaga pliku o zgodnym SHA-256.
Wyjście nie może nadpisać raportów wejściowych.

Testy odmowy obejmują mieszanie referencji, brak i duplikaty modułów,
zmienione pokrycie, zbyt krótki PCM po STOP, krótsze nieterminalne okno,
brak dowodu SDK i niespójność danych raportu. Włączono je do standardowej
bramki MPT. Test integracyjny w `build/mpt-duration-audit/verifier-check/`
objął 24 rzeczywiste moduły, 38 wejść i 25511685 ramek, z weryfikacją
plików wejściowych. To próba narzędzia na jawnym podzbiorze, a nie odbiór
całego korpusu. Pełne ponowienie nadal trwa.

Docelowe wywołanie po zakończeniu ponowienia ma postać
`python3 tests/verify_atari8_mpt_duration_evidence.py full.json retry.json cases/manifest.json /path/to/modules accepted.json --instrument-memory cold.bin`.
Wynik zachowuje SHA-256 trzech raportów źródłowych i wybór źródła
każdego modułu. Nie kasuje ani nie poprawia historycznych odmów.
Nie interpretuje zgodności cyfrowego playera i wspólnego renderera
jako niezależnego pomiaru analogowego brzmienia.

## 2026-12-17 — zakończony odbiór pełnych okien korpusu MPT

<span style="color: #006A4E;">Końcowy verifier zaakceptował 457 modułów,
551 wejść i 420847042 zgodne ramki PCM przez zadeklarowane okna TIME.</span>
Wszystkie obrazy tego korpusu mają wariant MPT. MPD pozostaje objęty
oddzielnymi testami syntetycznymi. Przebieg jest zoptymalizowany, PAL,
8 kHz, z odświeżaniem pamięci, wyborem indeksu podutworu przez publiczne
SDK i oryginalnym programem 6502 wykonywanym na CPU Sauti.

Pierwotny audyt dał 495 poprawnych wejść i 56 odmów starego testu
końcowego statusu. Dla każdej odmowy zakończyło się oddzielne ponowienie
poprawionym testem. Ponowienie obejmuje 56 modułów i 99 wejść, także
ich pozostałe wcześniej poprawne utwory. Dało 66772670 ramek i kod 0.
Zbiorczy verifier sprawdził pierwotny raport, ponowienie, pełną listę
hashy modułów, mapy, dane referencyjne, narzędzia oraz jawny plik pamięci
instrumentu. Wcześniej poprawne wejścia zachowały liczbę wywołań i próbek.
Nie sumowano ponownie zduplikowanych wejść z obu przebiegów.

| Końcowy wynik okna | Wejścia |
| --- | ---: |
| Osiągnięty budżet wywołań odpowiadający TIME | 495 |
| Koniec ścieżki track0 dokładnie na granicy tego budżetu | 56 |
| Oryginalny STOP przed końcem okna | 0 |

Łącznie wykonano 2622969 PLAY, od 192 do 20736 na wejście.
Deklarację LOOP ma 461 wejść. Weryfikacja obejmuje pełny PCM okna,
wczesny i późny seek, reset, EOF lub błąd LIMIT zgodnie z polityką.
Nie jest to dowód właściwego punktu ponowienia LOOP ani nowa funkcja
wyznaczania długości przez produkcyjny dekoder. Poza track0 limit
pozostaje błędem budżetu, a nie naturalnym EOF. Wszystkie okna mają
co najmniej liczbę próbek wymaganą przez TIME.

Dla Overmind_8 nadal potrzebny jest jawny zasób 48 zerowych bajtów
pod adresem DBAA. Domyślny deskryptor bez niego zachowuje wcześniejszą
odmowę. Tablice basu i układ oryginalnego drivera pochodzą z przypiętych
zewnętrznych zasobów. Pełnego korpusu nie uruchamiano pod sanitizerami.
Osobne wcześniejsze przypadki sanitizowane obejmują krótsze i pełne
wybrane okna, w tym test dokładnej granicy końca ścieżki.

Odtworzenie końcowej kontroli:
`python3 tests/verify_atari8_mpt_duration_evidence.py build/mpt-duration-audit/full.json build/mpt-duration-audit/retry.json build/mpt-duration-audit/cases/manifest.json build/mpt-corpus-audit/modules build/mpt-duration-audit/accepted.json --instrument-memory build/mpt-song-map/cold`.
Wszystkie trzy raporty źródłowe są zachowane wraz z ich hashami.
SHA-256 wyniku `accepted.json` wynosi
`8089e24d40676e4849ced7584bb1e028c58bdb4e6400e08f0eac861862701a35`.
SHA-256 `retry.json` wynosi
`892b7a770dfc558b8a8141fbd1bacb8132965a1ad14c90b0d6fb6142010d9d41`.
Pierwotny raport nadal zachowuje swój wynik niepowodzenia. Zbiorczy
wynik ma własne pochodzenie i nie nadpisuje wcześniejszych odmów.

Oryginalny player jest niezależnym programem, ale CPU i renderer są
wspólne z Sauti. Nie potwierdzono tym odbiorem analogowej zgodności
z hardware, wszystkich wariantów MD1/MD2 ani kompletności pięciu rodzin.
Zwięzłe zestawienie pozostałej pracy zawiera
[stan audio Atari](ATARI8_AUDIO_STATUS.md).

## 2026-12-17 — dokładny analizator cykli sterowania MPT/MPD/MD1/MD2

<span style="color: #006A4E;">Dodano prywatne API analizy cyklu
sterowania, zweryfikowane dla 551 rzeczywistych wejść i 160 syntetycznych
przypadków na każdy backend.</span> To krok w stronę wykrywania granic,
nie automatyczna długość publicznego dekodera ani dowód pętli PCM.

`atari8_mpt_analyze_control` w `atari8_mpt_sequence.h` analizuje świeżą
sekwencję od wybranej pozycji i polityki końca. Zwraca długość wstępu
i okres w wywołaniach PLAY albo liczbę wywołań przed STOP/`track0`.
STOP obejmuje ostatnie rzeczywiste wywołanie. `track0` pozostaje jawną
polityką granicy kontenera; nie jest zamieniany na STOP oryginalnego kodu.
EOF sprawdzany dokładnie na granicy budżetu nie zużywa dodatkowego PLAY.

Algorytm Brenta przechowuje stałą liczbę stanów, bez alokacji i tablicy
historii. Porównuje wszystkie semantyczne pola kanałów, timer, tempo,
wiersz, pozycję i oczekującą granicę, pomijając licznik wywołań i padding.
Równe pozycje order nie wystarczają do uznania cyklu. Budżet 1–1000000
ogranicza przebieg wykrywania; za mały budżet daje LIMIT, także gdy krótszy
cykl istnieje, lecz nie nastąpiło jeszcze spotkanie stanów. Dwie kolejne
fazy wyznaczają początek. Błędy pozostawiają wynik niezmieniony. Kod
korzysta z dotychczasowych jąder NASM lub portable dekodowania order/wierszy;
nie przepisuje działającego C do asemblera. Nie zmieniono odtwarzania,
publicznego ABI, domyślnych końców ani seek/reset.

| Wynik korpusu 457 modułów / 551 wejść MPT, budżet 100000 | Wejścia |
| --- | ---: |
| Dokładny cykl sterowania, odtworzone wszystkie stany i zdarzenia kolejnych okresów | 463 |
| Jawny STOP sekwencji | 27 |
| Granica `track0` | 56 |
| Odmowa dalszej analizy | 5 |

Warianty NASM i portable dały identyczne klasyfikacje, liczniki i wyniki
odtworzenia wszystkich 551 wejść, także pięciu odmów. Najdłuższy wykryty
okres sterowania wynosi 20736 wywołań; największy wstęp 13825.

Pierwotny zbiorczy przebieg ma kod 1; pięciu odmów nie zaliczono jako
sukces ani EOF. Picca (wejścia 0 i 1) zwraca UNSUPPORTED po 256 i 640
poprawnych wywołaniach. Joshgoa, Ogluszacz Intro i Revenge kompozytora
Sławka Śledzia zwracają BAD_FORMAT po odpowiednio 8256, 3584 i 6912.
Te liczby są dokładnie budżetami wcześniejszych, zaakceptowanych okien
ASAP TIME. Dalsza analiza dociera więc do danych poza tamtym dowodem;
nie unieważnia poprzedniego wyniku ani nie uzasadnia uznania błędu za
naturalny koniec. Przyszła polityka końców musi rozstrzygnąć te konwencje
osobno. Overmind 8 nadal otrzymuje jawne 48 bajtów pamięci instrumentu
pod DBAA, bez automatycznej naprawy pliku.

Rzeczywiste MD1 Barymag i ZEROSIGN dają odpowiednio wstęp/okres
1538/13056 oraz 514/4224 wywołań. MD2 Spirit kończy się przez `track0`
po 3456 wywołaniach. To analiza warstwy muzycznej; nie uruchamia banków
próbek, rezydenta ani samplera. Rzeczywistego MPD w tym korpusie nie ma.

Osobny oryginalny player MPT z ASAP na CPU Sauti porównano przez wstęp
i **trzy okresy** Crazy Frog (7426 wywołań), Overmind 4 / wejście 1
od pozycji 16 (2690) oraz GMG (62954). Łącznie 73070 wywołań zachowuje
zgodność stanu sterowania i istniejących kontroli oryginalnego playera.
Wykorzystano niezmienione binarium wcześniejszego wzorca i sprawdzono,
że kod dotychczasowej sekwencji jest dokładnym prefiksem aktualnego
pliku: nowy analizator jest dopisany, nie zmienia step/open. To oryginalny
program 6502 na wspólnym CPU/renderowaniu, nie niezależny analogowy PCM.
Nie użyto tutaj pełnego planowania odstępów PLAY, więc liczników segmentów
PCM z tych logów nie interpretuje się jako czasu odtwarzania całych okresów.

Wszystkie 27 wejść sklasyfikowanych jako STOP przeszły następnie kontrolę
oryginalnego playera aż do rzeczywistej instrukcyjnej ścieżki STOP:
151711 wywołań łącznie, zgodny stan sterowania, zapisy i wyzerowanie
głośności. To osobna kontrola bez pełnych odstępów między PLAY;
nie rozszerza jej się na 56 końców wynikających wyłącznie z polityki track0.

Wszystkie te 27 wejść przeszło też osobny **pełny przebieg z odstępami
PLAY PAL/312 przy 8 kHz i jawnym wyborem podutworu przez publiczne SDK**:
24337379 ramek PCM, zgodny oryginalny CPU/native/public output,
wcześniejszy i końcowy seek, reset oraz EOF z zerem nowych ramek po STOP.
Budżet wywołań odpowiada rzeczywistemu STOP, nie zadeklarowanemu TIME.
Raport `public-stops.json` ma SHA-256
`2acc7ec930b2a266bb9509a00fb176407af1ed096a818ad901f87aadea38a3f0`.
Przebieg całej grupy jest zoptymalizowany, bez sanitizerów. Renderer i CPU
nadal są wspólne z Sauti; nie jest to porównanie PCM z rendererem ASAP.
Dimension X / wejście 0 przeszedł dodatkowo pełny naturalny STOP przez
publiczne SDK z ASan/UBSan/LSan: 2129 wywołań i 341437 ramek PCM,
seek/reset oraz EOF. Log: `public-stop-Dimension_X-sanitized.log`.

Nowy test historii przechowuje pełne kolejne stany i niezależnie znajduje
pierwsze powtórzenie. Obejmuje wszystkie cztery warianty, oba końce,
wejścia, STOP/skoki, brak wzorca, dziedziczone zatrzaski, odstępy oraz
surowe tempa 0/1/128/255 i długości wzorca 0/1/2. Po 160 przypadków
NASM i portable oraz dotychczasowy test sekwencji przeszły ASan/UBSan/LSan.
Mutant pomijający timer w porównaniu jest odrzucany. Dodatkowe kontrole
obejmują błędne argumenty, LIMIT, niedozwolone order i nienaruszalność
wyniku/wejścia. Test włączono do `make test-atari8-mpt`; pełnej bramki
renderowania wszystkich pięciu rodzin nie powtarzano dla dopisania API
niewywoływanego jeszcze przez istniejące ścieżki odtwarzania.

Dowody lokalne: `build/mpt-control-cycle-audit/corpus.json`,
`exceptions.json`, `md-examples.json`, `original-cycles.json`,
`original-stops.json`, `public-stops.json`, `accepted-{nasm,portable}.log`
i `accepted-evidence.json`. Raport korpusu
ma SHA-256 `2ae3e5d2b694f8ff9c0d01d53ab6217a76dc660513a484e043d2672d4aca58d9`.
Narzędzie `tests/probe_atari8_mpt_control_cycle.c` odtwarza każdy stan
i zdarzenie przez kolejne okresy albo weryfikuje skończony koniec.
Przyjmuje moduł, wariant 0=MPT/1=MPD/2=MD1/3=MD2, start, politykę
0=strict/1=track0 i budżet; opcjonalnie dziesiętny adres i plik pamięci
instrumentu. Obcy player i muzyka pozostają zewnętrznymi zasobami.

Powtarzalny stan sterowania nie zawiera obwiedni instrumentów, faz POKEY,
generatorów szumu ani pozycji samplera. Nie wolno na tej podstawie
zapętlać bufora PCM, skracać TIME lub ogłaszać kompletności dekodera.

## 2026-12-18 — dokładna skończona długość w publicznym SDK MPT/MPD

<span style="color: #006A4E;">Publiczny adapter publikuje dokładne
`total_frames` dla potwierdzonego STOP lub wybranego track0; dodano nowe
jądro NASM szybkiego RANDOM i pełny, bezpróbkowy planer czasu.</span>
Nie zmieniono publicznego ABI ani nie dodano nowej rodziny lub pętli PCM.

Sam licznik PLAY nie daje dokładnej długości. Liczy się także INIT,
pozostała faza próbkowania, czas powrotu STOP, relokacja kodu/tablic,
odświeżanie pamięci, instrumenty, odczyty RANDOM i pominięte terminy przy
zbyt krótkim FASTPLAY. `atari8_mpt_player_length` najpierw sprawdza
skończoność sterowania, a następnie przechodzi przez ten sam pełny planer
PLAY co odtwarzanie. Renderuje tylko INIT w celu zachowania zgodnej fazy.
Podczas dalszej analizy nie generuje przebiegu POKEY ani PCM utworu.
Końcową liczbę ramek wylicza dokładnie z całkowitych jednostek zegara,
także dla NTSC 1789772,5 Hz. Aktywny player nie jest przewijany ani zmieniany.

Nowy `sauti_mpt_random_jump` w istniejącym pliku jąder NASM podnosi
afiniczną transformację wspólnego 17-bitowego rejestru do potęgi liczby
zegarów. Używa stałych rozmiarów macierzy na stosie, czasu logarytmicznego
i podstawowych instrukcji x86-64, bez sterty lub globalnego cache.
Konfigurowalny skrócony/wydłużony generator, Init, oba opóźnienia wyboru
i pierwszy zegar resetu pozostają zgodne z pełnym modelem. Przenośny
odpowiednik C jest niezależnie porównywany z prostą rekursją i POKEY.
To nowe jądro obliczeniowe; nie przepisano mechanicznie istniejącego C.

Wyciągnięto wspólny planer PLAY. Zwykła ścieżka audio nadal renderuje
pełne POKEY/PCM; zmienia się wyłącznie przewidywanie odczytów RANDOM
na kopii minimalnego stanu. Nowy `atari8_mpt_play_time_step` realizuje
wyłącznie czasowanie i RANDOM. Jego wyniku nie wolno używać jako
checkpointu do wznowienia słyszalnego PCM, ponieważ nie zawiera faz
przebiegu, timerów, filtrów i integratora.

Otwarcie SDK MPT/MPD próbuje analizy w budżecie `mpt.call_limit`.
Potwierdzony koniec daje dokładne `total_frames` już przed odczytem.
Próba nie przydziela dodatkowej pamięci na stercie ani bufora utworu.
Cykl sterowania, LIMIT lub błąd dalszych danych pozostawiają nieznaną
długość i dotychczasowe zachowanie poprawnego początku. Nie stają się
EOF ani przyczyną odmowy prawidłowego open. Znana długość przyspiesza
odmowę seek poza końcem, zachowując pozycję i możliwość dalszego czytania.

| Odbiór | Zakres i wynik |
| --- | --- |
| Jądro RANDOM | 395520 porównań z prostą rekursją / odpowiednikiem C, wszystkie 131072 stany w każdym z trzech trybów, skoki i składanie liczników 64-bitowych |
| Minimalny stan a pełny POKEY | 2880 odcinków PAL/NTSC, zmiany AUDCTL/SKCTL, krótkie stany Init, reset i odcinki zerowej długości; zgodne bity i opóźnienia |
| Skończony czas a rzeczywisty render | 96 konfiguracji MPT/MPD, PAL/NTSC, 8/44,1/192 kHz, refresh on/off, normalna siatka i nadmierne PLAY, STOP/track0; zgodne wszystkie 315647 ramki |
| Publiczne metadane korpusu, track0, budżet 100000 | 551 wejść: 83 znane długości, 468 nieznanych; suma znanych 48601264 ramek. Wynik NASM i portable identyczny |
| Publiczne metadane korpusu, strict, budżet 100000 | 551 wejść: 27 znanych długości rzeczywistych STOP, 524 nieznane; suma znanych 24337379 ramek |
| Ponowny pełny PCM 27 STOP-ów przez aktualne SDK | 151711 PLAY, 24337379 ramek PAL/8 kHz, dokładne `total_frames`, oryginalny player na CPU Sauti, seek/reset i EOF; wszystkie liczby ramek identyczne z poprzednim odbiorem |

Z 83 skończonych długości 27 porównano z nowym pełnym przebiegiem
oryginalnego playera/SDK, a 56 z zachowanymi pełnymi przebiegami track0
z poprzedniego odbioru. Każde otwarcie metadanych pozostaje na pozycji 0.
Pięć wcześniej opisanych błędnych kontynuacji pozostaje bez długości.
468 nieznanych w track0 to te pięć oraz 463 cykle sterowania. Nowy
`probe_maktabasauti_mpt_length.c` korzysta z publicznego API; zewnętrzny
OBX dostarcza tylko tablic basu. Nie jest wykonywany w tym narzędziu.

Pełne samowystarczalne bramki MPT/MPD/MD1/MD2 przeszły osobno w NASM
i portable z ASan/UBSan/LSan, w tym modele przed włączeniem samplera,
nowy RANDOM, dokładna długość, własność zasobów, usterki alokacji,
seek/reset/EOF i sticky LIMIT. Zmiana nie dotyka wspólnego rdzenia
POKEY, SAP/RMT/LZSS/VGM; ich pełnych bramek nie powtarzano. Nowa długość
dotyczy MPT/MPD, nie aktywnego samplera MD1/MD2 i jego przerwań.

Rzeczywisty Dimension X / wejście 0 przeszedł także nowy pełny przebieg
z ASan/UBSan/LSan: 2129 wywołań, 341437 ramek PCM i zgodne znane
`total_frames`, seek/reset oraz naturalny STOP/EOF. To osobny wybrany
przypadek sanitizowany, nie sanitizowany odbiór całego korpusu.

Dowody lokalne: `build/mpt-length-audit/`, szczególnie
`full-{nasm,portable}.log`, `metadata-{corpus,strict,portable}.json`,
`finite-length-stops.json` oraz logi poszczególnych STOP-ów.
SHA-256 raportu metadanych track0:
`cb1c87e2f3d37ad255cfbd76bb9fef2a519d19dc3ff614ec8c779297f5e8d7d5`.
SHA-256 ponownego pełnego odbioru STOP:
`45124b8bf0314c0b98570f41bdd2305eed0911e60c403f987c7b4c93c50d455d`.
Muzyka, tablice i oryginalny player pozostają zasobami zewnętrznymi.
To zgodność czasu i PCM we wspólnym CPU/renderowaniu, nie niezależny
analogowy wzorzec ASAP ani zakończenie celu pięciu rodzin.

## 2026-12-19 — rzeczywisty korpus MD1/MD2 i odziedziczone V

<span style="color: #006A4E;">Ukończono: legacy MD1/MD2 zachowuje V
z INIT 0; odebrano 217 wejść odzyskanych par, z jawnym rozróżnieniem
prefiksu LIMIT i skończonego track0.</span>

ASAP przeskanował wszystkie 6337 SAP bez błędu rozpoznania. Rozpoznał
154 MD1 i 31 MD2; 183 pary moduł/bank udało się odzyskać. Pozostają
Artic_2 (niekanoniczny koniec segmentu) i Jogurt (segment banku krótszy
od rozmiaru z nagłówka); nie naprawiano ich przez wymyślanie danych.
W 25 odzyskanych modułach natywne metadane ASAP wskazują dodatkowe
wejścia: razem 177 MD1 i 40 MD2, 34 więcej niż deklarują źródłowe SAP.
MPD nie rozpoznano w tej migawce; nie rozszerza to jego odbioru rzeczywistego.

Somemuz i Vanity ujawniły P=$27 zamiast oryginalnego $67 na pierwszej
instrukcji. INIT 0 ustawia V przez końcowe ADC #$80; dalsze INIT go
zachowują. Model legacy przekazuje teraz ten bit, a framed używa wspólnej
reguły bez zmiany zachowania. Oryginalny CPU potwierdził ją także dla
wszystkich 256 niskich bajtów adresu. Bramka INIT ma 7168 konfiguracji,
684 dodatkowe fazy refresh i 36 prób PCM. Mutant V=0 jest odrzucany.
Nie zmieniono ABI, zimnego kontraktu exec_open ani wspólnego POKEY.

Odbiór wszystkich 217 odzyskanych wejść obejmuje 257 konfiguracji SDK:
MD1 PAL i MD2 PAL/NTSC, 48 kHz, do 128 PLAY i jawne track0. Porównano
21749424 ramki publicznego MD1 i 9030200 MD2, razem 30779624, z oryginalnym
programem na CPU Sauti. To pełny PCM sprawdzanych okien, nie pełnych TIME.
Nowy licznik public boundary nie zawiera dodatkowego prywatnego INIT.
New_Ps1 i Pmix / wejście 4 kończą track0 po 96 PLAY; granicę sprawdzono
w oryginalnych ZEGAR/POZSNG/POZPTR przed PLAY, potem przez SDK EOF/reset/seek.
Pozostałe 175 wejść MD1 osiąga LIMIT. Ścisłe odrzucenie dwóch kontynuacji
za ścieżkami pozostało w poprzednim raporcie, bez ukrywania niepowodzeń.

MD1, MD2 i startup przeszły osobno NASM/portable z ASan/UBSan/LSan;
realne Somemuz, dwa krótkie track0 i Spirit prefix mają osobne sanitizowane
próby. Pełny Spirit zachowuje 3456 PLAY i 3327026/2768365 ramek PAL/NTSC,
seek/reset i track0 EOF. Syntetyczny oryginalny MD1 run: 46 konfiguracji,
357083 ramki. Narzędzia korpusu zachowują kod 1 przez dwie konwersje mimo
217 pozytywnych przebiegów. Nie jest to zaliczenie wszystkich źródeł.

Szczegóły, odtwarzanie, częściowy przerwany audyt pełnego MD2 i ograniczenia:
[ATARI8_MPT_SAMPLE_CORPUS.md](ATARI8_MPT_SAMPLE_CORPUS.md).
Pozostają pełne okna pozostałych utworów, profile/dispatcher, pętle i
niezależne brzmienie. Pozostałe rodziny nie zmieniły się; cel pozostaje aktywny.

Manifest: `build/mpt-native-corpus-audit/accepted-evidence.json`,
SHA-256 `a1b1a5c427e5333d667ccfe8538fa0f592a705a7f42593a5b49215db551d705a`.

## 2026-12-21 — odzyskany kompletny bank MD1 Artic_2

[Osobny odbiór Artic_2](ATARI8_MPT_SAMPLE_RECOVERY.md) uzupełnia wcześniejszy
zbiór 177 dostępnych wejść. Bank jest w całości obecny w SAP; konwerter
odrzuca niekanoniczny koniec segmentu. Nowe narzędzie zachowuje wszystkie
8448 bajtów, w tym 12 kompletnych próbek i 224 końcowe bajty. Nie zmieniono
starych raportów ani kodu 1 konwertera. Osobna pełna próba źródłowego TIME
przeszła: 5380 PLAY, 5179227 publicznych ramek PAL/48 kHz z reset/seek,
ważony NASM DAC, oryginalny 6502 na CPU Sauti. To nie jest niezależny model
analogowy ani odbiór całego wrappera źródłowego SAP. Jogurt ma rzeczywiście
niekompletny bank i pozostaje odrzucony, bez wymyślania brakujących danych.


## Niezależne wejścia PLAY MD1/MD2 — 2026-12-21

[Pomiar oryginalnego ASAP i natywnego framed stream](ATARI8_MPT_DISPATCH_ADMISSIONS.md)
obejmuje po 64 wejścia barymag/D15 i spirit1/D8, PAL. Terminy są zgodne,
lecz 63/64 dalszych stanów w każdej próbie różnią się; pierwsza różnica
występuje już przy drugim PLAY. Obserwatory nie zmieniają własnego PCM
silników. To jawny brak niezależnej równoważności planowania, bez zmiany
produkcji i bez przenoszenia wyniku testów CPU Sauti na cały ASAP.
Następne badanie powinno ustalić pierwszą różnicę instrukcji/zapisów,
a nie dopasowywać fazy lub zmieniać domyślny profil na podstawie samej
zgodności terminów. Dotychczasowy obserwator ośmiu wejść pozostaje zgodny.


## Lokalizacja pierwszych różnic ASAP — 2026-12-21

[Ślad instrukcji, I/O i zapisów POKEY](ATARI8_MPT_DISPATCH_ADMISSIONS.md#pierwsze-instrukcje-i-zapisy--2026-12-21)
lokalizuje pierwszą różnicę czasu już w INIT: ASAP dodaje 9 cykli przed
STA przy początku linii, Sauti ma postoje w fazach 25,29,…,57.
Pierwsza różnica rejestrów MD2 powstaje przy LDA $D207 w nieaktywnej
perkusji: Sauti czyta POT7=228, ASAP RAM wrappera=3. Rejestry ponownie
zgadzają się po LDA stanu melodii. Nie zmieniono produkcji ani nie
wyjaśniono tym wszystkich późniejszych rozbieżności. Dwie klatki dają
38/38 i 341/341 zgodnych adresów/wartości zapisów, przy różnych czasach.
MD1 pozostaje w tym oknie bez aktywnej próbki; MD2 ma aktywną melodię.
Opcjonalne `--trace-frames` zachowuje surowe ślady i nierówne ogony,
a obserwatory przechodzą porównanie PCM z własnymi wersjami bez obserwacji.
Kolejny zakres: aktywny sampler MD1 i perkusja MD2 wobec niezależnych
instrukcji, z jawnym rozdzieleniem fizycznego I/O i semantyki RAM ASAP.


## Aktywny MD1/D8/D15 i perkusja MD2 wobec ASAP — 2026-12-21

[Własny bank i niezależny oryginalny CPU](ATARI8_MPT_ACTIVE_SAMPLER_DISPATCH.md)
uzupełniają bezczynne poprzednie prefiksy. Trzy profile, po osiem PLAY:
MD1/D15 1206 zapisów (1114 samplera), MD1/D8 906 (814), MD2/D8 2334
(2246), powtórzony MD2 liczony raz. D15/MD2 mają zgodne adresy/wartości
w globalnej kolejności, przy różnych czasach. D8 ma globalną różnicę
przy indeksie 342: natywne STA kończy się po postoju WSYNC przed PLAY,
a ASAP dopuszcza PLAY przed tym STA. Oddzielne dane samplera są zgodne,
lecz nie zastępuje to zgodności przeplotu i nie zaliczono pełnego planera.
Trzy rzeczywiste zmiany banku zmieniają PCM i dane obu wyjść samplera.
Eksporter własnych danych i jawne D8 są w narzędziach; dekodery bez zmian.
Pozostają dłuższe niezależne przebiegi, zakończenia, NTSC i niezależne PCM.


## Niezależny STOP i granica zewnętrznego RTS — 2026-12-21

[Nowa sonda trzech aktywnych profili](ATARI8_MPT_STOP_REFERENCE.md)
porównuje naturalny STOP numer17 z rzeczywistym CPU ASAP. Wszystkie
PC/A/X/Y/P/SP, tryb i cel RTS zgadzają się; cykle pozostają różne.
Natywny EOF następuje przed zewnętrznym RTS ($0D07/$0D74), którego
wykonanie prowadziłoby pod $0001. MD2 zachowuje jeszcze rzeczywisty zapis
$D205=$1B po zerowaniu przez STOP. Po 2573 ramki, EOF/seek/reset i kontrola
PCM obserwatora przechodzą. Sześć rzeczywistych wariantów zbyt wczesnego
lub późnego końca odrzucono, w tym wczesne zakończenia wewnętrznie spójne
z własnymi testami seek. To własne dane PAL/start0, bez rozszerzenia wyniku
na wszystkie wejścia, początkowy STOP, TRACK0, NTSC lub niezależne PCM.


## MPT/MPD otwierane bez opcji — 2026-12-24

Kodeki `mpt` i `mpd` grają zwykły plik bez parametrów (opis w
[MAKTABASAUTI_API.md](MAKTABASAUTI_API.md)). `mpt-experimental` pozostaje
bez zmian. Nowe są: rozpoznawanie, wysokości nut basowych drivera MPT 2.4
liczone w kodzie, mikser nieliniowy, liczenie przejść utworu
(`atari8_mpt_song_pass`) oraz koniec po zadanej liczbie wywołań PLAY.

Sprawdzenie na 457 modułach `.mpt` z archiwum SAP, wobec ASAP:

- 454 mają tę samą liczbę podutworów i te same długości (do 25 ms);
- `Igor_Side_A` i `Kaszel_1`: ASAP pomija przy liczeniu czasu skoki
  w kanałach 2–4, a my liczymy je tak jak oryginalny driver;
- `Mayhem_X`: my 147,6 s, ASAP 137,3 s. Dźwięk obu odtwarzaczy zgadza się
  przez pierwsze 140 s, więc tempo jest dobre, a dalej jest cisza;
- pierwsze 12 s każdego utworu: mediana korelacji widma 0,969, 5% najgorszych
  poniżej 0,938, mediana głośności 0,947. Największe różnice głośności
  sprawdzone w `Dimension_X` i `Druid` pochodzą z tonów 15–22 kHz, które nasz
  filtr tłumi mocniej.

To porównanie z ASAP, nie z nagraniem prawdziwego Atari. Zbiór nie zawiera
plików `.mpd`, więc MPD sprawdzają testy i dane pochodne. NTSC wymaga
`mpt.clock=ntsc`.


## MD1/MD2 z samym bankiem próbek — 2026-12-24

Kodeki `md1` i `md2` potrzebują tylko pliku i ścieżki banku (`mpt.samples`).
Znika wymaganie obrazu pamięci oryginalnego drivera. Zastępują go liczby:
wysokości nut basowych, skala głośności (16 prostych) i wysokości samplera,
czyli częstotliwości 60 nut od C1 w Hz, zaokrąglone w dół. Wszystkie bajty
tablic są równe oryginałowi z MPT 2.4. Adaptery `md1-experimental`
i `md2-experimental` pozostają bez zmian.

Sprawdzenie na 183 parach z archiwum SAP (153 MD1, 30 MD2), wobec ASAP:

- 181 par ma tę samą liczbę podutworów i te same długości (do 25 ms);
  pary 0087 i 0099 różnią się o 1,2 s i 5,1 s, a dźwięk zgadza się w nich
  także za miejscem, w którym ASAP podaje koniec;
- pierwsze 6 s: mediana korelacji widma w czterech częściach zbioru
  0,970–0,982 dla MD1 i 0,992–0,996 dla MD2, głośność 0,934–0,947.

To porównanie z ASAP, nie z nagraniem prawdziwego Atari.
