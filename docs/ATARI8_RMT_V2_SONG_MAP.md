# RMT v2 — pełne okna wielu utworów przez publiczny SDK

2026-12-22, baza `f916ac0f`. Etap rozwija weryfikację v2 zgodnie z nowym
priorytetem. Nie zmienia biblioteki, POKEY, NASM ani ABI i nie zamyka
całej rodziny RMT. Dotyczy zdefiniowanego podzbioru v2 bez PLR/TUN.

## Dane i zakres

Nowy własny wzorzec ma trzy różne nuty, trzy ścieżki i trzy prywatne pętle
sekwencji zaczynające się w liniach 0/2/4. Stereo gra inną nutę na drugiej
kości. Pierwszy segment v2 jest bajtowo identyczny z wersją v1 poza numerem
formatu. RMX1 deklaruje `SONGS 3`, `DEFSONG 2` i trzy różne `TIME`:
37, 101 oraz 223 ms. NTSC i stereo są deklarowane w metadanych.
RUNAD wskazuje minimalny stub RTS, którego dekoder audio nie wykonuje;
wyświetlanie metadanych przez Atari DOS pozostaje poza tym wzorcem.

| Wymiar | Wartości |
| --- | --- |
| Wyjście | mono, stereo |
| Zegar | PAL, NTSC; v2 wybiera NTSC z RMX1, v1 przez jawną opcję |
| Częstotliwość PCM | 8000, 44100, 48000 Hz |
| Jawna mapa | `0,2,4`, `4,0,2` |
| Wybrany utwór | 0, 1, 2 oraz dodatkowo domyślne `DEFSONG 2` |

To **72 konfiguracje i 289080 ramek pełnego PCM na ścieżkę/backend**.
Nie dolicza się tu ponownych odczytów wykonywanych przez reset i seek.
Liczba ramek jest liczona niezależnie jako `floor(TIME_ms * rate / 1000)`;
przykład 37 ms przy 44,1 kHz wymaga 1631 ramek, nie zaokrąglenia w górę.
Wyniki C i rzeczywistego jądra NASM DAC są identyczne we wszystkich
przebiegach. C obu buildów ma ASan/UBSan, LSan wyłączono ze względu na ptrace.

Publiczny SDK otwiera pliki przez IO/registry i jawny kodek RMT. Sprawdzono:

- pełny PCM v2 w porcjach po 37 ramek względem v1 z jawną linią i długością,
  odczytywanego po 4096 ramek;
- zgodność tagów mapy, wyboru i domyślnego utworu z odpowiednim PCM;
- pełny domyślny utwór w porcjach po 257 ramek, także po zmianie kolejności mapy;
- dokładny seek do 0, 1, środka, ostatniej ramki i EOF, w tym częściowy odczyt ogona;
- odrzucenie seek za końcem bez nadpisania wyniku i bez zmiany następnego PCM;
- reset po EOF i ponowny pełny odczyt, stabilne EOF oraz nienaruszony bufor po EOF;
- niezerowe PCM i różne prefiksy wszystkich trzech utworów, niezależnie od długości.

## Niezależny oryginalny player

Opcjonalna sonda kompiluje przypięty ASAP i wykonuje oryginalny player
na równoważnym pierwszym segmencie v1. ASAP sam odkrywa trzy wejścia;
sonda wymaga mapy 0/2/4 i wybiera je publicznym `ASAP_PlaySong`.
Natywny dump dostaje pełne v2 i jawne linie. Wszystkie **12 porównań,
3072 logiczne wiersze rejestrów** zgadza się bajtowo, a wejścia są różne
również w tym niezależnym wykonaniu.

ASAP nie interpretuje tutaj RMX1. W NTSC jawnie wymuszamy jego konfigurację
dla równoważnego v1; nie jest to dowód deklarowanej przez ASAP konwersji
surowego formatu lub implementacji v2. Porównujemy logiczne wiersze,
nie czasy magistrali, analogowe PCM ani końce utworów. Rewizja i SHA-256
ASAP C/H są takie jak w [kontrakcie referencji](ATARI8_ASAP_REFERENCE_CONTRACT.md).
Tylko zewnętrzna jednostka ASAP ma wcześniejszy wyjątek `shift-base`.

## Kontrole i powtarzanie

Trzy rzeczywiste mutacje kopii dekodera są odrzucane: przypisanie wszystkim
utworom pierwszego TIME, wymuszenie domyślnego utworu 0 oraz aliasowanie
wszystkich linii odtwarzania na 0. Ostatnia zmienia jednocześnie v1 i v2,
więc wykrywa ją niezależny warunek różnych przebiegów, a nie samo ich
wzajemne porównanie. Niezależna sonda oryginalnego playera także odrzuca
aliasowanie: pierwszy utwór przechodzi, drugi ma inne rejestry.

Pierwszy pilot wzorca odrzucono: używał instrumentu z bezpośrednimi
częstotliwościami, więc różne nuty dawały ten sam początek sygnału.
Finalny wzorzec używa nut względnych. Zachowano pilot, źródło i błąd
warunku różności; nie wliczono go do odbioru.

```sh
sh tests/run_atari8_rmt_v2_tests.sh
# Opcjonalny niezależny oryginalny player:
RMT_V2_ASAP_DIR=/ścieżka/przypiętego/asap sh tests/run_atari8_rmt_v2_tests.sh
# Lub samo porównanie oryginału, z nowym katalogiem wynikowym:
python3 tests/probe_atari8_rmt_v2_map_reference.py /ścieżka/asap NOWY_KATALOG
```

Bramka v2 została dodana do zwykłej bramki RMT. Przeszedł jej samodzielny
przebieg z oboma backendami i włączonym porównaniem ASAP; nie powtarzano
całych kosztownych bramek pięciu rodzin dla zmiany samych testów.
Dowody lokalne: `build/rmt-v2-map-audit/final-v2/`, `gate-v2/`,
`reference-v1/`, `negative-v1/`, `reference-negative-v1/` i manifest odbioru.

Jawna mapa jest dostarczana przez aplikację. Wynik nie definiuje brakującej
automatycznej mapy RMX1 i nie rozszerza obsługi PLR/TUN. EOF dotyczy
zadanych TIME; nie dowodzi naturalnego zaniku dźwięku lub końca playera.
Niezależna kwalifikacja analogowego PCM i pełne v2 pozostają otwarte.

## 2026-12-23: pamięć strumienia i wskazówki z korpusu

Strumień v2 waliduje teraz cały oryginalny plik przed alokacją, a następnie
kopiuje tylko moduł, metadane RMX1 z kodem wyświetlania i RUNAD.
Nie przechowuje zweryfikowanych, nieznanych rozszerzeń, które nie wpływają
na odtwarzanie. Limit wejścia pozostaje równy 8 MiB. Późny PLR/TUN nadal
daje UNSUPPORTED, a uszkodzony lub zastrzeżony segment daje BAD_FORMAT;
odrzucenie następuje przed wywołaniem alokatora strumienia. Nie zmieniono
ABI ani ścieżki v0/v1.

Nowa regresja zasobów obejmuje **16 profili**: mono/stereo × PAL/NTSC ×
małe/maksymalne wejście × zwykłe tempo/FASTPLAY 112. Maksymalne wejście
ma dokładnie 8 MiB i 1024 nieznane rozszerzenia. Alokator testowy odrzuca
każde żądanie powyżej 64 KiB. Kopia danych odtwarzania ma w tych własnych
wzorcach **162–211 bajtów**, a blok sterowania 6600 bajtów w badanym buildzie.
To pomiar alokacji wewnętrznego strumienia, nie limit całego dekodera:
IO może nadal przechowywać oryginalny plik, a checkpointy długich utworów
mają osobne koszty. Nie wprowadzono globalnego limitu 64 KiB.

Po otwarciu zerowane jest całe wejście właściciela. Test wymaga zachowania
własnej kopii metadanych (SONGS 3, DEFSONG 2, TIME, NTSC, FASTPLAY),
pełnych 1784 ramek PCM wybranego utworu, ponownego odczytu po resecie,
seek, rollback i stabilnego EOF. Długość cyklu FASTPLAY 112 jest liczona
osobno z zegara PAL/NTSC. Sześć błędnych końcowych rozszerzeń sprawdza
pełną walidację mimo odmowy pierwszej alokacji; osobne próby sprawdzają
sprzątanie po odmowie obu kolejnych alokacji i odrzucenie wejścia >8 MiB.

FASTPLAY 112 i DEFSONG 2 wybrano na podstawie przekazanego raportu korpusu
1562 modułów. Są to własne wzorce regresji, nie ponowny odbiór tego korpusu.
Enumeracja v1 i wycinanie danych z SAP pozostają w oddzielnej pracy.
Różnic niestandardowych driverów i tabel strojenia nie uznano automatycznie
za błędy standardowego playera.

Sprawdzono także konkretne ścieżki eksportu/odczytu upstream 1.36 przy
rewizji [`166605b7`](https://github.com/raster-atari-org/RASTER-Music-Tracker/tree/166605b7ecd588a3aa1ead3aff6271b45c2beb2a):
C++ i Java SongIO zapisują V1 oraz odrzucają odczyt wersji >V1.
Nazwa funkcji ExportV2 oznacza dyspozytor eksportów i nie dowodzi zapisu
pliku formatu v2. Zbadane pliki nie dostarczają kontraktu binarnego PLR/TUN;
nie przenosimy globalnego tuning.ini do domniemanego formatu TUN.
Zweryfikowano identyfikatory blobów wszystkich dziesięciu pobranych plików
względem przypiętego drzewa. Nie kopiowano kodu upstream do biblioteki.

## 2026-12-23: zgodna liczba wejść strukturalnych

RMX1 nadal nie zapisuje wiersza początkowego utworu. Ponowny odczyt
opisu na `dev` (`d5cef176`, 2026-10-29) potwierdza brak takiego pola.
Propozycja segmentu `TUN` opisuje układ drivera, ustawienia i jawne
tabele, ale sama zostawia otwarty wybór tekst albo zapis binarny i
oznacza, że nic jeszcze tego segmentu nie czyta ani nie zapisuje.
Sauti nie nadaje mu własnego układu. PLR pozostaje bez kontraktu obiektu.

`atari8_rmt_subsongs_recover` dla v2 z `SONGS` większym od 1 wykonuje
to samo przejście wejść co v1. Wynik jest mapą odtwarzania tylko wtedy,
gdy liczba wejść równa się `SONGS`. Wtedy `DEFSONG` wybiera pozycję na
tej liście, a odpowiadający rekord `TIME` wyznacza długość. Ścisłe
`atari8_rmt_subsongs` nadal nie zwraca tej listy. `rmt.subsong.lines=legacy`
oraz inna liczba wejść pozostają odrzuceniem przy otwarciu bez jawnej
mapy albo wiersza.

Własny wzorzec trzech pętli, mono i stereo, daje wiersze 0, 2 i 4.
Publiczny adapter bez mapy wybiera `DEFSONG` 2, czyli wiersz 4, i 223 ms.
Całe PCM tego wyboru zgadza się z jawną mapą `0,2,4` oraz z równoważnym
v1 odtworzonym od wiersza 4 przez ten sam czas. Zmiana deklaracji na
`SONGS 4` jest odrzucana i nie zmienia bufora wyniku. To jest zgodność
kolejności wejść na tym wzorcu, nie odbiór analogowego PCM, PLR/TUN ani
całego v2.

Dowody tego etapu: `build/rmt-v2-resource-audit/` oraz manifest źródeł
upstream w `build/rmt-v2-exporter-audit/verified-manifest.json`.
Nowa regresja zasobów uruchamia się wraz z powyższą bramką v2.

Odbiór: pełna bramka v2 przeszła na C i rzeczywistym NASM DAC z ASan/UBSan,
z identycznym wyjściem obu backendów i ponownym porównaniem 3072 wierszy
oryginalnego playera ASAP. Przeszło także siedem istniejących programów:
parser, voice, cycle, player, stream, adapter i publiczny host. Nowy test
skompilowany z rzeczywistym poprzednim źródłem strumienia z `0a9af77b`
kończy się oczekiwanym błędem otwarcia maksymalnego wejścia przy ograniczonym
alokatorze, bez błędu sanitizera. Źródła przypięto SHA-256 i sprawdzono ich
niezmienność po przebiegu. Nie powtarzano całych bramek pięciu rodzin;
nie zmieniano wspólnego POKEY, CPU, DAC ani pozostałych formatów.

## 2026-12-23: łańcuch ze wstępem i pętlą

Poprzedni wzorzec ma przy każdym utworze jedną linię i skok z powrotem
do niej. Ten wzorzec jest dłuższy. Linia 0 gra wstęp, linia 1 gra pętlę,
a linia 2 skacze do linii 1. Drugi utwór zajmuje linię 3 i skacze do niej
z linii 4. `SONGS 2` i `DEFSONG 0`. Pierwszy `TIME` trwa 200 ms, drugi
101 ms. Mono i stereo; w stereo druga kość dostaje inny track.

Odzyskanie daje linie 0 i 3. Linia 1 jest częścią pierwszego łańcucha
i nie wchodzi do listy. Ścisłe `atari8_rmt_subsongs` nadal odmawia przy
v2. Ten sam układ bez metadanych, czyli v1, wylicza te same dwie linie.
Zmiana deklaracji na `SONGS 3` jest odrzucana i nie zmienia bufora wyniku.

Publiczny adapter bez mapy wybiera utwór 0, linię 0 i 200 ms. Całe PCM
zgadza się z jawną mapą `0,3` oraz z v1 od linii 0 przez ten sam czas.
Ten przebieg różni się od v1 rozpoczętego w linii 1, więc wstęp jest
naprawdę odtwarzany. `rmt.subsong=1` wybiera linię 3 i 101 ms; PCM zgadza
się z v1 od linii 3. Biblioteka bez zmian: robi to istniejące przejście
v1, bramkowane liczbą `SONGS`.

To jest zgodność tego łańcucha z własnym v1, nie odbiór analogowego PCM,
PLR/TUN ani całego v2. Naturalny koniec playera pozostaje poza zadanym
`TIME`.

## 2026-12-23: ostatnia linia bez skoku

Player RMT4 nie ma osobnego końca sekwencji. Po wzorcu czyta następną
linię spod bieżącego wskaźnika. Gdy ta linia leży już poza załadowanym
segmentem, Sauti zwraca błąd i nie dopisuje bajtów.

Własny wzorzec ma trzy linie. Linia 0 gra track, linia 1 skacze do linii
0, a linia 2 jest ostatnimi bajtami modułu i skoku nie ma. `SONGS 2`,
`DEFSONG 1`. Pierwszy `TIME` trwa 200 ms, drugi 50 ms. Mono i stereo.

Odzyskanie daje linie 0 i 2. Ścisłe wyliczenie v2 nadal odmawia. v1
wylicza te same dwie linie. `SONGS 3` jest odrzucane bez zmiany bufora.

Sekwencer od linii 2 oddaje jeden wiersz z nutą, a następne wywołanie
zwraca błąd i zostawia stan sprzed tego wywołania. Cztery kolejne wiersze
od linii 0 zostają na linii 0: skok domyka pętlę.

Publiczny adapter bez mapy wybiera utwór 1, linię 2 i 50 ms. Całe PCM
zgadza się z jawną mapą `0,2` oraz z v1 od linii 2 przez ten sam czas.
Jawne 200 ms dla tej linii zgłasza uszkodzone dane po prefiksie dłuższym
niż 50 ms i krótszym niż 200 ms; początek prefiksu jest tym samym PCM.
Utwór 0 przez swoje 200 ms jest odczytywany w całości i różni się od
początku linii 2. Biblioteka bez zmian.

To jest koniec załadowanego segmentu na tym wzorcu, nie odbiór
analogowego PCM, PLR/TUN ani naturalnego zaniku dźwięku w playerze.

## 2026-12-23: wejście na linii skoku

Player zaczyna od linii podanej przy starcie i od razu wykonuje skok.
Lista wejść zapisuje tę linię startu. Nie przesuwa numeru na pierwszą
linię, która niesie track.

Własny wzorzec ma pięć linii. Linia 0 skacze do linii 3. Linia 1 gra
osobną pętlę, domkniętą skokiem w linii 2. Linia 3 gra drugi track,
a linia 4 wraca do linii 3. `SONGS 2` i `DEFSONG 0`. Pierwszy `TIME`
trwa 200 ms, drugi 101 ms. Mono i stereo.

Odzyskanie daje linie 0 i 1. Linia 3 jest celem skoku i nie jest osobnym
wejściem. Ścisłe wyliczenie v2 nadal odmawia. v1 wylicza te same dwie
linie. `SONGS 3` jest odrzucane bez zmiany bufora.

Sekwencer uruchomiony w linii 0 oddaje pierwszy wiersz już z linii 3,
z nutą tej linii. Start wprost w linii 3 daje ten sam wiersz. Start
w linii 1 daje jej własną nutę.

Publiczny adapter bez mapy wybiera utwór 0, linię 0 i 200 ms. Całe PCM
zgadza się z jawną mapą `0,1`, z v1 od linii 0 i z v1 od linii 3 przez
ten sam czas. Ten przebieg różni się od v1 rozpoczętego w linii 1.
Biblioteka bez zmian.

To jest kolejność wejść playera na tym wzorcu, nie mapa edytora,
odbiór analogowego PCM ani PLR/TUN.

## 2026-12-23: dwa wstępy, jedna pętla

Linia 0 gra pierwszy wstęp. Linia 1 gra pętlę, a linia 2 wraca do niej.
Linia 3 gra drugi wstęp, a linia 4 też wraca do linii 1. `SONGS 2` i
`DEFSONG 0`. Pierwszy `TIME` trwa 200 ms, drugi 101 ms. Mono i stereo;
druga kość dostaje inny track.

Odzyskanie daje linie 0 i 3. Linia 1 jest już pokryta przez pierwszy
łańcuch i nie jest wejściem. Ścisłe wyliczenie v2 nadal odmawia. v1
wylicza te same dwie linie. `SONGS 3` jest odrzucane bez zmiany bufora.

Sekwencer od linii 0 oddaje nutę wstępu, a następny wiersz jest już
nutą linii 1. Od linii 3 pierwszy wiersz ma inną nutę, a drugi wiersz
jest znowu linią 1 i tą samą nutą pętli.

Publiczny adapter bez mapy wybiera linię 0 i 200 ms. Całe PCM zgadza
się z jawną mapą `0,3` oraz z v1 od linii 0. Ten przebieg różni się od
v1 rozpoczętego w linii 3. `rmt.subsong=1` wybiera linię 3 i 101 ms;
PCM zgadza się z v1 od linii 3. Biblioteka bez zmian.

To jest współdzielenie jednej pętli na tym wzorcu, nie rozstrzygnięcie
znanych rozbieżności liczby wejść w rzeczywistych modułach, odbiór
analogowego PCM ani PLR/TUN.

## 2026-12-23: pusta pętla przed utworami

Dwie puste linie wracają skokiem w linii 2 do linii 0. Linia 3 gra
pierwszy utwór, a linia 4 wraca do niej. Linia 5 gra drugi utwór, a
linia 6 wraca do linii 5. `SONGS 2` i `DEFSONG 0`. Pierwszy `TIME`
trwa 200 ms, drugi 101 ms. Mono i stereo; druga kość dostaje inny track.

Odzyskanie daje linie 3 i 5. Pusta pętla nie jest wejściem. Ścisłe
wyliczenie v2 nadal odmawia. v1 wylicza te same dwie linie, a
`atari8_rmt_default_line` na tym v1 jest 3. Na module z metadanymi RMX1
ta sama funkcja zostaje przy linii 0. `SONGS 3` jest odrzucane bez zmiany
bufora.

Sekwencer od linii 0 oddaje trzy wiersze bez nuty, na liniach 0, 1 i
znowu 0. Od linii 3 pierwszy wiersz ma nutę 0 i następny wiersz zostaje
na tej linii. Od linii 5 pierwszy wiersz ma nutę 7.

Publiczny adapter bez mapy wybiera linię 3 i 200 ms. Całe PCM zgadza się
z jawną mapą `3,5` oraz z v1 od linii 3. Ten przebieg różni się od v1
rozpoczętego w linii 0. `rmt.subsong=1` wybiera linię 5 i 101 ms; PCM
zgadza się z v1 od linii 5. Biblioteka bez zmian.

To jest pominięcie pustej pętli na tym wzorcu, nie zmiana
`atari8_rmt_default_line` dla RMX1, odbiór analogowego PCM ani PLR/TUN.

## 2026-12-23: cicha linia wchodzi w brzmiącą pętlę

Linia 0 gra pętlę, a linia 1 wraca do niej. Linia 2 jest pusta, a linia 3
skacze do linii 0. `SONGS 2` i `DEFSONG 0`. Pierwszy `TIME` trwa 200 ms,
drugi 101 ms. Mono i stereo; druga kość dostaje inny track.

Odzyskanie daje linie 0 i 2. Pusta linia, która wchodzi w już brzmiącą
pętlę, zostaje wejściem. To nie jest samodzielna pusta pętla. Ścisłe
wyliczenie v2 nadal odmawia. v1 wylicza te same dwie linie.
`SONGS 3` jest odrzucane bez zmiany bufora.

Sekwencer od linii 0 oddaje nutę 0, a następny wiersz zostaje na linii 0.
Od linii 2 pierwszy wiersz nie ma nuty, a drugi jest już nutą linii 0.

Publiczny adapter bez mapy wybiera linię 0 i 200 ms. Całe PCM zgadza się
z jawną mapą `0,2` oraz z v1 od linii 0. Ten przebieg różni się od v1
rozpoczętego w linii 2. `rmt.subsong=1` wybiera linię 2 i 101 ms; PCM
zgadza się z v1 od linii 2. Biblioteka bez zmian.

To jest zachowanie wejścia, które dogania brzmiącą pętlę, na tym wzorcu,
nie odbiór analogowego PCM ani PLR/TUN.

## 2026-12-23: nuta i głośność na kanałach

Linia 0 gra nutę o głośności zero na kanale 0 i osobną głośność na
kanale 1. Linia 1 wraca do linii 0. Linia 2 gra tę nutę, linia 3 gra tę
głośność na tym samym kanale, a linia 4 wraca do linii 2. Linia 5 gra
nutę 15, a linia 6 wraca do niej. `SONGS 2` i `DEFSONG 0`. Pierwszy
`TIME` trwa 200 ms, drugi 101 ms. Mono i stereo; w stereo ta sama para
jest też na drugiej kości.

Odzyskanie daje linie 2 i 5. Para z różnych kanałów nie jest wejściem.
Para na jednym kanale, rozłożona na dwie linie, zostaje. Ścisłe
wyliczenie v2 nadal odmawia. v1 wylicza te same dwie linie, a
`atari8_rmt_default_line` na tym v1 jest 2. Na module z metadanymi RMX1
ta sama funkcja zostaje przy linii 0. `SONGS 3` jest odrzucane bez zmiany
bufora.

Sekwencer od linii 0 zostaje na tej linii: kanał 0 ma nutę bez głośności,
kanał 1 ma samą głośność. Od linii 2 pierwszy wiersz jest nutą bez
głośności, drugi wiersz jest głośnością kanału 0, a trzeci wraca do nuty.
Od linii 5 pierwszy wiersz ma nutę 15.

Publiczny adapter bez mapy wybiera linię 2 i 200 ms. Całe PCM zgadza się
z jawną mapą `2,5` oraz z v1 od linii 2. Ten przebieg różni się od v1
rozpoczętego w linii 0. `rmt.subsong=1` wybiera linię 5 i 101 ms; PCM
zgadza się z v1 od linii 5. Biblioteka bez zmian.

To jest związek nuty i głośności na tym wzorcu, nie odbiór analogowego
PCM ani PLR/TUN.

## 2026-12-23: placeholder o głośności zero

Linia 0 gra samo `$3d` o głośności zero, a linia 1 wraca do niej. Linia 2
gra to samo, a linia 3 wraca do linii 2. Linia 4 gra nutę 0, a linia 5
wraca do niej. Linia 6 gra nutę 7, a linia 7 wraca do niej. `SONGS 2` i
`DEFSONG 0`. Pierwszy `TIME` trwa 200 ms, drugi 101 ms. Mono i stereo;
w stereo druga kość dostaje drugi track brzmiącego utworu.

Odzyskanie daje linie 4 i 6. Oba obiegi głośności zero nie są wejściami.
Drugi z nich nie zasłania późniejszego utworu. Ścisłe wyliczenie v2 nadal
odmawia. v1 wylicza te same dwie linie, a `atari8_rmt_default_line` na tym
v1 jest 4. Na module z metadanymi RMX1 ta sama funkcja zostaje przy linii 0.
`SONGS 3` jest odrzucane bez zmiany bufora.

Sekwencer od linii 0 zostaje na tej linii, a kanał 0 ma głośność zero.
Od linii 2 pierwszy wiersz też ma głośność zero. Od linii 4 pierwszy wiersz
ma nutę 0. Od linii 6 pierwszy wiersz ma nutę 7.

Publiczny adapter bez mapy wybiera linię 4 i 200 ms. Całe PCM zgadza się
z jawną mapą `4,6` oraz z v1 od linii 4. Ten przebieg różni się od v1
rozpoczętego w linii 0. `rmt.subsong=1` wybiera linię 6 i 101 ms; PCM
zgadza się z v1 od linii 6. Biblioteka bez zmian.

To jest pominięcie placeholderów o głośności zero na tym wzorcu, nie
odbiór analogowego PCM ani PLR/TUN.

## 2026-12-23: długość ścieżki 256

Bajt długości 0 oznacza 256 wierszy. Klasyfikacja ciszy nie działa na
takiej długości, więc obieg zostaje wejściem. Linia 0 gra `$3d` o
głośności zero, a linia 1 wraca do niej. Linia 2 gra nutę 0, a linia 3
wraca do niej. Linia 4 gra nutę 7, a linia 5 wraca do niej. `SONGS 3` i
`DEFSONG 0`. Czasy to 200 ms, 101 ms i 50 ms. Mono i stereo; w stereo
druga kość brzmiącego utworu dostaje drugi track.

Odzyskanie daje linie 0, 2 i 4. Ścisłe wyliczenie v2 nadal odmawia. v1
wylicza te same trzy linie, a `atari8_rmt_default_line` jest 0. Ta sama
funkcja na module RMX1 też zostaje przy 0. Po zmianie długości na 1 v1
zostawia tylko linie 2 i 4, a `atari8_rmt_default_line` jest 2. Przy
długości 1 i `SONGS 3` odzyskanie odmawia bez zmiany bufora. Zmiana tej
deklaracji na `SONGS 2` daje linie 2 i 4. `SONGS 4` przy długości 256
jest odrzucane bez zmiany bufora.

Sekwencer od linii 0 oddaje głośność zero, a następny wiersz zostaje na
linii 0. Od linii 2 pierwszy wiersz ma nutę 0, a następny też zostaje na
linii 2. Od linii 4 pierwszy wiersz ma nutę 7.

Publiczny adapter bez mapy wybiera linię 0 i 200 ms. Całe PCM zgadza się
z jawną mapą `0,2,4` oraz z v1 od linii 0. Ten przebieg różni się od v1
rozpoczętego w linii 2. `rmt.subsong=1` wybiera linię 2 i 101 ms; PCM
zgadza się z v1 od linii 2. Ta sama treść z długością 1 i `SONGS 3` jest
przy otwarciu odrzucana. Biblioteka bez zmian.

To jest odmowa klasyfikacji ciszy przy 256 wierszach na tym wzorcu, nie
odbiór analogowego PCM ani PLR/TUN.

## Zegary zapisów i niezależne PCM dla map v2 (2026-12-26)

Własne wzorce z `tests/rmt_v2_song_fixture.h` mają trzy nuty i trzy
deklaracje TIME (37, 101, 223 ms). Pierwszy ma trzy prywatne pętle.
W drugim pierwszy wzorzec przechodzi do drugiej pętli, więc automatyczne
wykrywanie nie wystarcza do ustalenia trzech wejść. Dla każdego wariantu
sprawdzono linie 0,2,4 i 4,0,2, wszystkie trzy indeksy, mono i stereo
oraz PAL i NTSC. Każdy pomiar obejmuje cały przedział TIME w 48 kHz.

### Wzorzec i wyrównanie

ASAP dostaje pierwszy segment z wersją zmienioną z 2 na 1. Dla trzech
prywatnych pętli wybiera utwór po indeksie w kolejności strukturalnej.
Dla współdzielonej pętli narzędzie testowe przekazuje mu linię z mapy
przez pierwszą pozycję songPos. Wariant NTSC wymusza zegar przez
ASAPInfo_SetNtsc. Przebiegi z obserwacją zapisów i bez niej muszą dać
identyczne bajty PCM ASAP. ASAP nie interpretuje RMX1 w tym teście.

Sauti otrzymuje pełny obraz v2. Porównanie PLAY obejmuje kolejność, takt,
adres i wartość każdego zapisu od końca INIT do końca TIME, z wyłączeniem
prawej granicy. Sonda rejestrów dostaje linię i zegar jawnie. Publiczne API
MaktabaSauti i adapter odtwarzacza wybierają czas i zegar z metadanych,
z zerowymi czasami w mapie adaptera. Oba używają `staggered`, `skctl64`
i `init_frame=on`. Po impulsie SKCTL przyjmujemy jedną ramkę INIT,
35 568 taktów PAL lub 29 868 NTSC. Zewnętrzny C012294 dostaje zapisy
INIT i PLAY z ASAP. Próbki liczy osobny filtr z
[ustaloną tolerancją 7 jednostek S16](ATARI8_RMT_SKCTL_PCM.md).
Granice próbek NTSC zachowują 3 579 545 / 2 Hz. Brak dopasowania fazy
lub głośności do wyniku.

| Zegar | Przedziały | Zgodne zapisy PLAY | Ramki PCM | Maks. błąd S16 | Maks. RMS kanału |
| --- | ---: | ---: | ---: | ---: | ---: |
| PAL | 24 | 2 160 | 138 624 | 1 | 0,379663 |
| NTSC | 24 | 2 592 | 138 624 | 1 | 0,357513 |

Sprawdzono dokładne przejście S16 do float, EOF oraz ponowny odczyt
od ostatniej ramki, jednej trzeciej i początku. W 48 kontrolach
zmieniono linię jednocześnie w obu ścieżkach Sauti, pozostawiając
oryginalne TIME i wzorzec. Model zewnętrzny wykrył wszystkie podmiany.
Wersje C i NASM zwróciły identyczne rekordy, włącznie z wynikami kontroli.
ASan i UBSan obejmują kod C w obu kompilacjach. Ponowienie z LSan
dało identyczne raporty bez wykrytych wycieków. Zewnętrzne źródła
pozostają lokalnymi zależnościami testowymi.

### FASTPLAY i prędkość silnika

Do 48 przypadków bez FASTPLAY dodano cztery warianty po 48 przedziałów
TIME. Każdy obejmuje obie kolejności map, trzy utwory, obie struktury
pętli, oba zegary i oba układy kanałów. Podane okresy mają pierwszeństwo
przed dzieleniem ramki obrazu przez prędkość silnika. Test sprawdza
dokładnie 114 taktów na linię, także gdy okres nie dzieli ramki obrazu.

| Silnik | FASTPLAY w liniach | Zgodne zapisy PLAY | Ramki PCM | Maks. błąd S16 | Maks. RMS kanału |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 112 | 11 340 | 277 248 | 1 | 0,338917 |
| 2 | 131 | 9 612 | 277 248 | 1 | 0,351957 |
| 3 | 104 | 12 096 | 277 248 | 1 | 0,352756 |
| 4 | 78 | 15 984 | 277 248 | 1 | 0,347670 |

Analizator surowego RMT w przypiętej wersji ASAP odrzucił krótkie wzorce
z trzema prywatnymi pętlami dla silników 3 i 4 w mono i stereo. Te cztery
odrzucenia dotyczą otwarcia surowego v1. Dla całej grupy FASTPLAY skrypt
eksportuje lokalnie dwa tymczasowe pliki SAP z podstawowego wzorca
o prędkości 1. Sprawdza zgodność segmentu muzyki przed jego podmianą
i zachowuje sterownik z trzema wejściami 0, 2 i 4. Nagłówek SAP podaje
FASTPLAY i standard obrazu. Ponowne wymuszenie NTSC po otwarciu zmieniało
okres sterownika, więc ten wariant korzysta wyłącznie z nagłówka SAP.
Sauti odczytuje własny okres z RMX1. Rejestry i PCM porównujemy według
tych samych zasad co dla podstawowych 48 przypadków.

W pierwszej próbie z niską nutą opóźnienie zmiany głośności nie zawsze
zmieniało próbki ponad próg błędu. W grupie FASTPLAY użyto nut 42, 49, 56
i dwóch różnych poziomów obwiedni. Dodatkowa kontrola wydłuża okres
w RMX1 o jedną linię przy niezmienionym wzorcu SAP. Wszystkie 192 takie
podmiany wykryto w PCM. Osobno sprawdzono 240 błędnych linii startowych.
Raporty C i NASM z ASan, UBSan i LSan zawierały identyczne wyniki.
Raport zawiera pierwszą rozbieżną próbkę każdej kontroli oraz skróty
modułu, wejścia sterownika i śladu. Wyniki obejmują krótkie wzorce
o określonym TIME. Nie wyznaczają minimalnego bezpiecznego okresu PLAY
dla dowolnego kodu 6502.

### Powtórzenie

Ustaw `ASAP_SOURCE` na katalog z przypiętymi asap.c i asap.h,
a `RMT_POKEY_REFERENCE_DIR` na katalog z c012294.c i c012294.h według
[manifestu](../tests/atari8_pokey_reference_sources.json). Wskaż nowy
katalog wyników. Poza środowiskiem ptrace można włączyć kontrolę wycieków.

```bash
ASAN_OPTIONS=detect_leaks=1 bash tests/run_rmt_v2_pcm.sh build/rmt-v2-pcm
```

Porównanie dotyczy semantyki muzycznej zgodnej z v1 na syntetycznych
przykładach v2. Nie potwierdza interpretacji RMX1 przez niezależny
odtwarzacz v2, autorskich linii wejścia, fizycznej fazy sprzętu, PLR ani TUN.

## Pola typu B w RMX1 (2026-12-29)

[Przykład w projekcie RMT 1.36](https://github.com/raster-atari-org/RASTER-Music-Tracker/blob/78f89a9cdbbc021417ecbe2ba11312612ec02c8a/doc/rmt_format.md)
obejmuje `TYPE B`, `INIT 0F80` i `PLAYER 247F`. Ponowny odczyt
gałęzi 1.36 przez GitHub potwierdził blob
`a1016ed65b1963a9ef82291cea64c1b1abab3da3`. Poprzedni parser
odrzucał moduł już przy pierwszym z tych pól. Test odtworzył odmowę
przed zmianą.

Sauti akceptuje ten zestaw w dowolnej kolejności w segmencie tekstowym.
Każdy z trzech kluczy występuje raz. Oba adresy mają po cztery cyfry
szesnastkowe, dopuszczalne są małe i wielkie litery. To zakres zgodności
przyjęty na podstawie przykładu. Adresy pozostają w surowych metadanych.
Dekoder korzysta z pierwszego segmentu RMT i nie wykonuje procedur
INIT, PLAYER ani programu wyświetlającego. Nie zakłada, że niestandardowy
program Atari odtworzyłby moduł tak samo.

Niepełny zestaw, inny typ, powtórzenie pola, nieprawidłowy adres,
MUSIC i COVOX nadal powodują odmowę. Inspekcja PLR i TUN poprzedza
interpretację tekstu. Żaden z tych dwóch segmentów nie jest ignorowany
przy odtwarzaniu. W opisie 1.36 nadal brakuje binarnej specyfikacji
relokacji PLR i tablic TUN.

- `tests/test_rmt_player_v2_map.c` sprawdza poprawne i odrzucone nagłówki,
  mapę, przewijanie i pełny odczyt adaptera dla obu liczb kanałów i zegarów.
- `tests/run_atari8_rmt_v2_tests.sh` sprawdził w C i NASM po 144 konfiguracje
  SDK, w tym 72 z nowymi polami. PCM dla 578 160 ramek na ścieżkę był
  identyczny z odpowiednikiem v1. W zestawie z ASan, UBSan i LSan przeszły
  również testy zasobów i odmowy alokacji. Osobna próba ASAP objęła 3072
  zgodne wiersze z 12 wejść kontrolnych równoważnego v1.
- `tests/run_rmt_v2_pcm.sh` sprawdził także drugi odczyt każdego z 240
  okien z kompletem pól typu B. Wyniki porównania z C012294 były takie
  same z polami i bez nich. Na wariant przypadło 1 386 240 ramek przy
  48 kHz, maksymalny błąd 1 S16 i maksymalny RMS kanału 0,379664 po
  zaokrągleniu w górę. Sprawdzono 53 784 zapisy dla bazowych okien.
  Raporty C i NASM są identyczne. ASAP wykonuje odpowiednik v1,
  interpretację metadanych v2 sprawdzają własne oczekiwania testu.
