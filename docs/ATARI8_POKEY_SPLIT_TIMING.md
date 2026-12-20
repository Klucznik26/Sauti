# POKEY: rozłączanie pary przy zmianie dzielnika

Stan 2026-12-20: prototypy v20 i v23 **odrzucono po rozszerzeniu testów
filtrów**. Trwa weryfikacja poprawki v24. Kod produkcyjny
pozostaje na odebranym v14 (`884167ef`). Nie zaliczono całego celu Atari.

## Rozpoznane przyczyny i proponowana poprawka

Jednoczesne wyłączenie połączenia pary, przejście na wolny zegar i zmiana
dzielnika gubiły liczniki lub już rozpoczęte przeniesienie wysokiego bajtu.
Prototyp zachowuje rozdzielone liczniki, termin wyjścia i próbkowanie AUDF.
Uwzględnia rzeczywiście zakolejkowany stary impuls selektora oraz maskuje
stare i nowe impulsy pokrywające się z przeładowaniem wysokiego licznika.

Osobny przypadek dotyczy niskiego wyjścia, które już kończy pożyczkę, podczas
gdy wysokie ma jeszcze cztery zegary. Zachowano zawinięty niski licznik,
oba oczekujące wyjścia i pierwotny termin przeładowania. Próbka filtra
wysokiego źródła nadal przypada dwa zegary przed jego wyjściem.

Szerszy test ujawnił regresję prototypów v18/v19: zachowane wysokie
przeniesienie ustawiało IRQ w zegarze strobe STIMER. Powodowało to 36
nowych niezgodnych sekwencji i 108 nowych kategorii błędu względem v14,
mimo znacznego zmniejszenia całkowitej liczby błędów. V20 stosuje istniejącą
regułę anulowania IRQ także do zachowanego wysokiego zdarzenia; przebieg
nadal kończy się zgodnie z oczekującym terminem. Poprzednie warianty nie
zostały przeniesione do produkcji.

Nie dodano pól stanu, alokacji, formatu zapisu ani publicznego ABI.
Jest to logika czasowania zdarzeń rejestrowych, nie nowe obliczeniowe jądro.

## Dotychczas potwierdzone wyniki

Wzorzec cyfrowy: C012294 przypięty w
`tests/atari8_pokey_reference_sources.json`. Wszystkie wejścia uzyskuje się
zapisami i upływem zegarów; żaden test nie wstrzykuje liczników wzorca.

| Zakres | v14 | v20 |
| --- | ---: | ---: |
| Rozłączenie i zmiana dzielnika: 229824 próby, 275788800 zegarów po zmianie | 42742 niezgodne | 1905 niezgodnych; 40837 naprawionych, 0 nowych przypadków i kategorii |
| Dalsze zapisy/routing/STIMER: 168480 sekwencji, 202512960 zegarów po zapisach | 4122 niezgodne | 2886 niezgodnych; 1236 naprawionych, 0 nowych przypadków i kategorii |
| Długie ogony: 4224 próby PAL, 159634112 zegarów po zmianie | 1856 niezgodnych | 0 niezgodnych |
| Nowa regresja długich ogonów | negatywna kontrola: błąd hasha, indeks 1 | 8448 przebiegów PAL/NTSC, 336977536 zegarów z prefiksami; zgodne niezależne hashe, per-clock i ASan/UBSan |
| Regresja split/STIMER | v19: negatywna kontrola, indeks 0 | 216 przebiegów PAL/NTSC, 276480 zegarów; zgodność per-clock |
| Dotychczasowa regresja zmiany źródła/dzielnika | odebrana | 2206 przebiegów PAL/NTSC z ASan/UBSan zgodnych |

Długie ogony zależą od danych wejściowych, a nie od obserwowanej zgodności:
`(258 + 2 * (max(nowe_AUDF_low, nowe_AUDF_high) + 1)) * okres + 32`.
Zakres 7312–87812 zegarów obejmuje początkowe zawinięcie i dwa najdłuższe
nowe okresy. Nowa stała regresja ma niezależne hashe dla wszystkich 4224
konfiguracji, zamiast dobierania wyłącznie krótkich zgodnych prefiksów.

## Odbiór i pozostałe ograniczenia

Poszerzenie testów o jednoczesne przełączenie bitów filtrów ujawniło
regresję v20: w 36864 próbach liczba błędów spadła z 18452 do 180, ale
40 wejść wcześniej było zgodnych, a 67 dostało nową kategorię błędu.
Wszystkie 180 pozostałych błędów to filtr/poziom cyfrowy, faza 3,
włączenie wcześniej wyłączonego filtra wysokiego źródła pary 3+4.
Wysoki borrow miał już tylko jeden zegar do wyjścia, więc jego próbka
filtra została rozstrzygnięta przed zapisem. V20 tworzył nową próbkę
przy późniejszym wyjściu po włączeniu filtra. V23 zachowuje informację
o przebytym terminie także dla takiego zdarzenia: wszystkie 36864 próby
są zgodne, bez błędnego prefiksu. Stała regresja całej macierzy przeszła
73728 konfiguracji PAL/NTSC, 240611328 zegarów z prefiksami, zarówno
ASan/UBSan, jak i porównanie per-clock z C012294. Zawiera 512 niezależnych
fingerprintów na standard, po 72 pełne konfiguracje każdy. Kontrola
negatywna odrzuca v20 w grupie 264. Dodatkowe szerokie rozłączenia
(1905 błędów) i dalsze sekwencje (2886) zachowały dokładnie maski i pierwsze
zegary różnic v20; 4224 długie ogony nadal są zgodne. Rozpoczęto pełny odbiór
tego wariantu, lecz dodatkowa kontrola historii filtra opisana poniżej
wykazała regresję i wykluczyła jego akceptację.
V20 nie zostanie przyjęty niezależnie od wyniku wcześniejszych bramek.
Dowody: `split-filter-toggle-*.log` i
`split-filter-toggle-comparison-v20.json` w katalogu audytu.


Dla v20 wszystkie 3874 dostępne krótkie okna rzeczywistych RMT po jawnym
Init zakończyły się zgodnie; Dimos pozostał niedostępnym wzorcem, stąd
zbiorczy kod 1. Cztery sekundowe nagrania mono/stereo przy 48 kHz,
w czterech wariantach INIT, zachowały PCM v14. Pełne bramki rodzin i zegara
v20 służą wyłącznie diagnozie odrzuconego wariantu. Bramka zegara
zakończyła się kodem 0; pełna bramka rodzin nadal trwa. Sukces bramki
nie unieważnia stwierdzonych błędów filtrów.

V23 ma osobną izolowaną migawkę bazowego commitu z dziewięcioma
nakładkami i 225 przypiętymi plikami. Uruchomiono od nowa pełną bramkę
pięciu rodzin, osobną niezależną bramkę zegara, świeży korpus rzeczywistych
okien RMT i cztery próby PCM. Te ostatnie zakończyły się kodem 0; wszystkie
16 wariantów po 48000 ramek zachowało hashe v14. Nie potwierdza to
niezależnej zgodności brzmienia. Po bramce rodzin uruchomi się także MPT
portable. Migawka nie zawiera równoległych zmian Opus. Odbiór korzysta
z ASan/UBSan z wyłączoną detekcją wycieków. Nie zaliczamy trwających
procesów na podstawie częściowych logów. Te pomiary v23 służą teraz
diagnozie odrzuconego wariantu; nie stanowią odbioru v24.

Pozostałe 1905 przypadków rozłączenia i 2886 dalszych zmian wymagają
osobnej diagnozy. Wyniki cyfrowe nie potwierdzają analogowego brzmienia,
rzeczywistego resetu SDK ani pełnych TIME. Wcześniejsza niedostępność
wzorca Dimos oraz luki niezależnego PCM pozostają otwarte.
[Stan pięciu rodzin](ATARI8_AUDIO_STATUS.md).

Lokalne artefakty: `build/pokey-origin-return-audit/`, w szczególności
`report-v20.json`, `v20-snapshot.json`, `negative-controls.json`,
`split-divider-v20.log`, `split-long-v20.log`, `followups-v20.log`,
`compound-split-reference-v20.log`, `compound-split-v20-asan.log`,
`split-stimer-reference-v20.log` i `final-v20-*.log`.
Nowe testy i hashe pozostają na razie w `final-tests/`; ich włączenie do
bramki jest sprawdzane w izolowanej migawce. Zewnętrzny kod, muzyka,
PCM i duże logi pozostają poza repozytorium.

## Dodatkowa kontrola szybkich zapisów filtra

Dodatkowe porównanie z v14 objęło zmiany filtra 0–4 zegary przed split
oraz wyłączenie 0–4 zegary po split z ponownym włączeniem po 1–3 zegarach.
Używa się wyłącznie zapisów i upływu zegarów, obu dzielników, wszystkich
ośmiu distortion, AUDF=0/255 oraz 0/7, trzech mutacji i faz 0–5.

| Macierz PAL | v14 | v23 | v24 |
| --- | ---: | ---: | ---: |
| Zmiana przed split: 23040 prób, 27648000 zegarów po zmianie | 12146 niezgodnych | 153 niezgodne; 12 nowych przypadków i 28 nowych kategorii | 0 niezgodnych |
| Wyłączenie/włączenie po split: 34560 prób, 41472000 zegarów po zmianie | 18363 niezgodne | 0 niezgodnych | 0 niezgodnych |

Żaden prefiks nie był błędny. Regresje v23 dotyczą dodatniego odstępu
jednego zegara. Warunek zachowanej próbki wymagał jedynie ostatniego
bitu historii włączenia filtra; potrzebne są dwa. Osobno chwilowe
wyłączenie i włączenie bez upływu zegara nie powinno zastępować tej
historii bieżącą wartością rejestru. V24 używa istniejącej historii dla
obu terminów, bez dodawania pól stanu. Wszystkie próby obu macierzy
są zgodne, również zerowy odstęp. Przygotowano stałą regresję całego
zakresu: 800 grup niezależnych fingerprintów na standard; jej odbiór
nadal trwa. V24 wymaga także pełnego odbioru rodzin, korpusu i PCM.

Artefakty: `pre-filter-age-*`, `post-filter-age-*` oraz
`split-filter-history-*` w lokalnym katalogu audytu. Osobno śledzimy
błędne prefiksy oraz nowe przypadki i kategorie błędów; sam spadek liczby
niezgodności nie wystarcza do akceptacji wariantu.

## Odtworzenie szerokiej diagnozy

Przygotowano własne narzędzie
`tests/probe_atari8_pokey_compound_split_reference.c`. W trybie krótkim
odtwarza wszystkie 229824 konfiguracje, a `--long` wybiera 4224 próby
z ogonem zależnym od AUDF. Oba logi v20 są identyczne bajtowo z pierwotnymi
narzędziami audytu. Nie dołączono zewnętrznego C012294.

```sh
cc -O2 -std=c11 -Wall -Wextra -Werror -Isrc/decoders/retro/atari8 -I"$REFERENCE_DIR" tests/probe_atari8_pokey_compound_split_reference.c src/decoders/retro/atari8/atari8_pokey.c "$REFERENCE_DIR/c012294.c" -lm -o /tmp/sauti-compound-split
/tmp/sauti-compound-split --diagnostic
/tmp/sauti-compound-split --strict --long
```

`REFERENCE_DIR` powinien wskazywać źródła przypięte w katalogu referencji.
`--diagnostic` wypisuje wszystkie niezgodności i zwraca 0 niezależnie od
ich liczby: **nie jest bramką zgodności**. `--strict` zwraca 1, jeśli wystąpi
niezgodność, a błędne argumenty dają 2. Kolumny BAD opisują parę, stary
dzielnik, distortion, indeksy AUDF, mutację, fazę, maskę błędów i pierwszy
niezgodny zegar po zapisie. Maska rozdziela raw=1, filtry=2, IRQST=4,
poziom cyfrowy=8 i błędny prefiks=16. Oczekiwane liczby v20 dotyczą
prototypu; aktualny kod produkcyjny nadal pozostaje na v14.

## Dalsze prototypy — poza v20

V21 zastępuje fazę nowego źródła rzeczywiście zakolejkowanym impulsem
przy przeliczaniu wysokiego licznika, gdy niski borrow już się rozpoczął.
Dla AUDF=1/0, AUDCTL=$56→$07 i 21 zegarów po STIMER usuwa to
przedwczesne przełączenie wysokiego kanału w czwartym zegarze po zapisie.

Szersze wyniki v21 względem v20:

| Macierz | Wynik v21 | Zmiana względem v20 |
| --- | ---: | --- |
| 229824 krótkie rozłączenia | 791 niezgodnych | 1114 naprawionych, 0 nowych przypadków i kategorii |
| 168480 dalszych sekwencji | 2508 niezgodnych | 378 naprawionych, 0 nowych przypadków i kategorii |
| 4224 długie ogony | 0 niezgodnych | zachowana zgodność |

V21 wymaga własnej rozszerzonej stałej regresji i pełnego odbioru rodzin.
Nie zmieniono zamrożonej migawki v20. Dowody lokalne: `report-v21.json`,
`split-divider-v21.log`, `followups-v21.log` i `split-long-v21.log`.

Kolejny v22 bada pominięte zawinięcie niskiego bajtu, gdy pozostały
wysoki licznik nie jest jeszcze terminalny. AUDF=0/1 i 533 zegary po
STIMER ujawniają różnicę już w pierwszym zegarze po AUDCTL=$56→$07.
Osobny v22 usuwa ją przez 1300 zegarów tej próby. Szeroka macierz ma
531 niezgodnych zamiast 791: 260 naprawionych, 0 nowych przypadków
i kategorii. Dalsze sekwencje i długie ogony zachowały zgodność v21. Kontrola
rozłączania bez zmiany dzielnika zmniejszyła jednak 447 błędów do 400,
wprowadzając 2 nowe przypadki i 15 nowych kategorii. V22 odrzucono;
dziedziczy on też nienaprawione w nim błędy filtra v20.
