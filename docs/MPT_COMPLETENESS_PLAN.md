# Music ProTracker w Sauti: warianty i pozostała praca

MPT jest piątą rodziną rozwijaną wspólnie z RMT, SAP, LZSS POKEY i VGM
POKEY. Na polecenie użytkownika nie dokładamy teraz kolejnych rodzin.
„MPT” oznacza tu Atari Music ProTracker, nie OpenMPT ani format MPTM.

Są już niezależny parser układu modułów i banków próbek (`atari8_mpt.h/.c`)
oraz warstwa sterowania muzyką (`atari8_mpt_sequence.h/.c`) dla profilu
oryginalnego MPT 2.4 i komponent obwiedni (`atari8_mpt_envelope.h/.c`).
**Nie ma jeszcze kompletnej syntezy MPT ani publicznego dekodera
MaktabaSauti dla tej rodziny.** Powodzenie parsera nie oznacza poprawności
efektów, instrumentów, sterowania utworem ani gotowego odtwarzania PCM.

## Zakres wariantów

| Wariant | Elementy zestawu | Warstwa danych i sterowania | Pozostała praca |
| --- | --- | --- | --- |
| MPT | `.mpt`, bez banku | Układ, sterowanie, strojenie i obwiednie; interwał 312 linii | Częstotliwość/modulacja instrumentów, wykonanie efektów, PCM i API |
| MPD / DoublePlay | `.mpd`, bez banku | Ten sam układ i warstwa sterowania, interwał 156 linii | Odtwarzanie i porównanie harmonogramu DoublePlay |
| MD1 + D15 | `.md1` + `.d15` | Układ modułu, bank i kontrola zgodności pary | Jeden głos próbek, wyzwalanie i czasowanie, miks z POKEY |
| MD1 + D8 | `.md1` + `.d8` | Układ modułu, bank i kontrola zgodności pary | Jeden głos próbek w tym trybie i walidacja nagrań |
| MD2 + D8 | `.md2` + `.d8` | Układ modułu, bank i kontrola zgodności pary | Dwa głosy próbek, harmonogram, miks i walidacja |
| D8 / D15 | Składniki powyższych zestawów | Do 16 obszarów spakowanych próbek, tablica stron i granice danych | Dekodowanie próbek, poziomy i czasowanie; ewentualny samodzielny odsłuch |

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

Polecenia częstotliwości 1..7 są na razie **deskryptorami**, z parametrem
wybranym z bajtów 0x28..0x2F. Są rozpoznawane i przekazywane, ale nie są
wykonywane: częstotliwość, modulacja, odczyt RANDOM i wspólne bity AUDCTL
wymagają następnego komponentu. Wynik obwiedni nie jest gotowym kompletem
rejestrów POKEY. Dostęp jest ograniczony końcem obrazu modułu, nie kolejnym
wskaźnikiem instrumentu; nieużywane bajty parametrów nie są wymagane. Błąd
nie zmienia stanu ani ramki wyjściowej. Całość nie alokuje pamięci.

## Testy i granice obecnego etapu

`make test-atari8-mpt` uruchamia syntetyczną regresję pod ASan/UBSan
z wykrywaniem wycieków. `make test-atari8-pokey-formats` obejmuje wszystkie
pięć rodzin; MPT sprawdza układ, banki, sterowanie i obwiednie, nadal nie PCM.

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
   playerem, oddzielnie dla zwykłego MPT i DoublePlay. Obwiednie i deskryptory
   działań już są; pozostały częstotliwość, modulacja i wykonanie działań.
3. Dodać wyzwalanie i dwa tryby banków, jeden/dwa głosy próbek, harmonogram
   DAC i wspólną syntezę PCM. Nie zastępować brakujących banków ciszą.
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
