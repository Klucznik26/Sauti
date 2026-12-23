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
