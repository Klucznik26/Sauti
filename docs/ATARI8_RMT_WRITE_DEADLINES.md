# RMT — zegar zapisu i zachowanie zdarzeń POKEY

2026-12-22: rozszerzono niezależny odbiór i trwały test o PAL v0/v1
przy szybkościach silnika 6/8 oraz NTSC v1 przy 1/2, mono/stereo.
Wszystkie 12 nowych konfiguracji ma identyczne czasy, kolejność, adresy
i wartości **648 zapisów w czterech wywołaniach PLAY**, względem
oryginalnego CPU/playera ASAP. Nie dopasowywano przesunięcia fazy;
czasy są liczone od faktycznej granicy zakończenia INIT.

Każdy własny moduł opakowano w SAP z właściwym oryginalnym playerem.
FASTPLAY wynosi dokładnie 312/speed w PAL i 262/speed w NTSC, bez
zaokrąglania. Nie rozszerzono tego dowodu na szybkości niedzielące liczby
linii klatki: stałe całkowite FASTPLAY nie odwzorowuje ich ułamkowej siatki.
NTSC v0 1/2 oraz PAL 1–4 zachowują wcześniejsze niezależne dowody.

Obserwowany i zwykły ASAP dają identyczne pełne 200 ms PCM przy 48 kHz
na każdym wejściu: po **115200 ramek** łącznie. Nie jest to porównanie
analogowego PCM ASAP/Sauti. Natywna sonda ma ASan/UBSan, LSan wyłączony;
zewnętrzne binaria ASAP są z wcześniejszego przypiętego builda O2.
Zweryfikowano źródła, binarium natywne, moduły, oryginalne profile/playera,
pełne ślady, PCM, stdout/stderr oraz rzeczywiste kody wykonania.

Trwały `tests/test_atari8_rmt_write_cycles.py`, uruchamiany przez bramkę
RMT, obejmuje teraz **32 konfiguracje i 864 zapisy w dwóch wywołaniach**.
Jego oczekiwane czasy/adresy są stałymi z osobnego pomiaru oryginalnego
playera; wartości rejestrów sprawdzono niezależnie w świeżym audycie.
Kontrola negatywna zmienia rzeczywisty harmonogram natywnego playera
wyłącznie przy engine 6/8, opóźniając zapisy o cykl. Stare 20 konfiguracji
przechodzi, nowe rozszerzenie odrzuca tę samą kopię przy PAL/mono/speed6
(39 zamiast 38 cykli pierwszego zapisu). Odrzucenie jest funkcjonalne,
bez błędu sanitizera. Kod produkcyjny nie został zmieniony.

Dowody lokalne: `build/rmt-write-grid-extension-audit/v1/` (`report.json`,
`verified.json`, `durable-tests.json`, pełne dane 12 konfiguracji i kontrola
mutanta). Nowy trwały test przeszedł bezpośrednio; pełnej kosztownej bramki
pięciu rodzin nie powtarzano dla rozszerzenia samej istniejącej sondy.
To odbiór początku czterech wywołań, nie długich utworów, naturalnego EOF,
pełnego INIT, innych driverów lub wszystkich szybkości NTSC.

Poniżej zachowano historyczny odbiór wcześniejszego etapu.

Stan: 2026-12-19, baza `b975c093`.
<span style="color: #006A4E;">Etap korekty zegara zapisów RMT i zachowania
zdarzeń POKEY przeszedł końcowy odbiór opisany poniżej.</span>
Nie oznacza to ukończenia całego celu Atari ani pełnego modelu POKEY.

## Uzgodnienie czasu z oryginalnym ASAP

Nowa obserwacja `PokeyPair_Poke` pozwala rozstrzygnąć wcześniejszą różnicę
jednego zegara. Pierwsza instrukcja zapisu w siedmiu własnych programach
SAP ma w ASAP koszt 4/5/6 zegarów, po odjęciu znanej sześciocyklowej
instrukcji JSR trampoliny. Pierwsze wywołanie nie przecina odświeżania DRAM.
Natywny test CPU/POKEY potwierdza tę samą konwencję zakończonego cyklu:
3192 przypadki, siedem form zapisu, obie kości, 114 faz, PAL/NTSC.
Opcjonalny test sondy ASAP dodatkowo sprawdza pierwszy indeksowany zapis
w PAL/mono i NTSC/stereo, z identycznym PCM hook/plain/asapconv.

Próba rzeczywistych Giana Sisters i Quite a sad song, każdej z prędkością
1..4, daje osiem konfiguracji i 140 wywołań / 1890 uporządkowanych zapisów.
Native staggered zapisywał o jeden zegar za wcześnie względem końca
`PlaySong`. Po korekcie adresy, wartości i czasy są identyczne, bez
przesunięcia dobieranego z PCM lub śladu. Surowe RMT z prędkościami 5..8
odrzuca parser tej wersji ASAP; tych ośmiu konfiguracji nie zaliczono.

Nowe offsety PAL względem początku odtwarzania:

| Układ | Zegary zakończonych zapisów |
| --- | --- |
| Mono | 38,42,54,58,70,74,86,90,94 |
| Stereo | 38,42,54,58,70,74,86,90,102,106,127,131,143,147,159,163,169,173 |

Test samowystarczalny sprawdza dwa pełne wywołania w ośmiu konfiguracjach
mono/stereo i prędkości 1..4: 216 dokładnych adresów i czasów. Stary binarny
tracer odpada na pierwszym zapisie 37 zamiast 38. Ograniczenie minimalnego
odstępu między wywołaniami uwzględnia ostatni zapis; sprawdzono odrzucenie
granicy i akceptację kolejnego zegara. Domyślne `simultaneous` zachowuje
swój harmonogram. Nie zmieniono publicznego ABI, miksera ani profilu
początku SDK. Prywatny stan POKEY uzupełniono zgodnie z opisem poniżej.
Nie dodano jądra DSP lub konwersji C do NASM.

## Dlaczego sama zmiana tabeli nie wystarczała

Pierwsze pełne powtórzenie przy poprawionym czasie, ze starym rdzeniem
POKEY, dało 3869/3874 zgodnych okien. Weryfikator potwierdził identyczne
moduły, wejścia, długości, liczby zapisów i pięć nowych niezgodnych okien.
Ten wynik zachowano w `corpus/` i `initial-corpus-comparison.json`.

| Moduł / wejście | Ujawniona granica |
| --- | --- |
| Fruity Pete Ingame 1 / 0 | Powstająca szybka para musi zachować osobny niski waveform i zawinięty licznik, zamiast zwykłego przeładowania |
| Hunt Picture / 0 | Ta sama rodzina propagacji niskiego borrow przy łączeniu |
| No Summer for Antipodes / 0 | Przy połączeniu wolnych timerów i zmianie dzielnika stary impuls liczy również niezależny wysoki bajt |
| Let Me See You Dance 2 / 1, linia 17 | Końcowy niski borrow i wysoki event w toku, rozłączenie przy impulsie starego routingu |
| Slob ur ass on mi shiti di / 0 | Faza zero oznacza następną pełną długość dzielnika; zachować zawinięty licznik i wysoki bajt |

Rdzeń zachowuje oddzielne terminy zdarzeń oraz pochodzenie niskiego borrow.
Przy ostatnim wysokim odliczeniu zachowuje dotychczasową ścieżkę;
nie stosuje do niej niekońcowego zawinięcia. Nowa selekcja starego impulsu
jest ograniczona do świeżej zmiany dzielnika. Przy rozłączeniu nie liczy
ponownie impulsu sprzed zapisu, maskuje impuls kolidujący z przeładowaniem
i zachowuje termin wysokiego filtra. Zakończony już niski impuls filtra
nie może być odtwarzany drugi raz wraz z opóźnionym waveformem.

Dwa pola `join_origin_high` przechowują fizyczne odliczenie wysokiego bajtu
do zakończenia starego niskiego borrow. Nie zakładają z góry przyjęcia carry:
decyduje o tym routing na zegarze przeładowania. Kolejna zmiana AUDCTL
przelicza ten stan bez ponownego pobrania AUDF. STIMER zachowuje już
zatwierdzony waveform, a po rozłączeniu niski timer pobiera AUDF na swoim
rzeczywistym przeładowaniu. Maskowane są także zbocza dzielnika nakładające
się na ten reload. Stan jest czyszczony wraz ze zdarzeniem, restartem
timerów lub asynchronicznym resetem pary 3+4.

W użytym buildzie x86-64 `sizeof(Atari8Pokey)` wzrosło z 504 do 508 bajtów
(dwa bajty danych i wyrównanie). Prefiks undo wzrósł z 241 do 245 bajtów,
mieści się w istniejących 256; warunek pojemności sprawdza kompilator.
Checkpointy kopiują aktualny stan, bez osobnej nowej alokacji. To prywatny
interfejs eksperymentalny, nie zmiana publicznego ABI MaktabaSauti.

## Macierze i regresje

Wszystkie stany początkowe powstają przez zapisy rejestrów i zegary.
Skan osiągalnych stanów obserwuje natywny predykat, aby wybrać chwilę
przełączenia; nie wstrzykuje liczników i nie używa natywnych wyników jako
wzorca. Porównywane są raw4, oba filtry, poziom cyfrowy i wybrane IRQST.
Nie jest to pełny odbiór fizycznych zboczy IRQ ani analogowego PCM.

| Próba | Przypadki | Przed | Wariant końcowy | Nowe błędne / kategorie |
| --- | ---: | ---: | ---: | ---: |
| Niski borrow przy połączeniu szybkiej pary | 8928 | 5076 niezgodnych | 0 | 0 / 0 |
| Wolna para i zmiana dzielnika | 1280 | 1280 niezgodnych | 0 | 0 / 0 |
| Osiągalne końcowe rozłączenia, osobno terminalny i niekońcowy wysoki bajt | 13536 | 10640 niezgodnych | 0 | 0 / 0 |
| Szybki powrót po 0..4 zegarach do poprzedniego routingu | 44640 | 240 niezgodnych | 0 | 0 / 0 |
| Osiem trybów docelowych, trzy porządki STIMER, opóźnienia i mutacje AUDF | 168480 | 47784 niezgodne | 5610 | 0 / 0 |

Pierwsza macierz ma 7827200 zegarów skanowania i 10713600 dalszych zegarów.
Druga ma 285184 zegary prefiksów i 102400000 dalszych zegarów.
Trzecia skanuje 60480000 zegarów i porównuje 16243200 dalszych, wybierając
pierwszy stan każdego terminu i rodzaju na profil. Obejmuje także AUDF 119,
którego nie było w dotychczasowym szerokim sweepie. Nie jest pełnym
iloczynem wszystkich historii AUDCTL/STIMER i kolejnych przełączeń.

Szeroki sweep split/clock ma 229824 przypadki i 275788800 dalszych zegarów.
Liczba niezgodnych spadła z 1411 do 447. Pozostałe 5610 przypadków macierzy
kolejnych zmian także nie jest zaliczone. Nie zaliczono pełnego modelu POKEY.

Pierwsze 328 zamrożonych profili zawiera też 32 kontrole granicy ostatniego wysokiego
odliczenia i osiem kontroli zakończonego filtra. Te kontrole były poprawne
w bazie, a odrzucały wcześniejsze prototypy. Wartości oczekiwane pochodzą
wyłącznie z C012294; pierwsze 288 zachowano bitowo po dodaniu kontroli.
Dodano 336 profili dalszych przełączeń, w tym 48 kontroli, które odrzucały
prototyp przy przełączeniu dzielnika. Test i referencja przeszły łącznie
1328 przebiegów PAL/NTSC oraz 18274076 sprawdzanych zegarów z prefiksami,
poza oddzielnym inicjującym Init64. Pierwsze 328 wartości złotych pozostało
bitowo identycznych. Stary rdzeń odpada w pierwszym profilu; odrzucony
wariant bez pochodzenia borrow odpada również w osobnej próbie zaczynającej
się od nowych profili dalszych przełączeń.

Odrzucone warianty pozostają w artefaktach. W szczególności nieograniczone
zawinięcie wprowadzało 828 nowych przypadków, a pominięcie terminu filtra
pozostawiało nowe różnice mimo poprawnych surowych przebiegów.

## Odrzucony wariant i odtwarzanie odbioru

Wariant `candidate-filter-retired-pokey.c`, odpowiadający dotychczasowemu
roboczemu rdzeniowi, przeszedł 3874/3874 dostępnych okien korpusu RMT.
Zbiorczy proces kończy się kodem 1 przez osobno niedostępny Dimos.
Zakończyły się też bramki rodzin i publiczne SDK. Dodatkowa macierz
`join-return-matrix.c` ujawniła jednak utratę stanu przy powrocie z nowej
szybkiej pary do wolnych niezależnych timerów po 0..4 zegarach:
44640 przypadków, 240 niezgodnych w bazie, 20925 w tym wariancie,
w tym 20874 nowe niezgodne. Wynik `return-comparison.json` blokuje odbiór
mimo zielonego korpusu. Wariant nie został zatwierdzony ani wypchnięty.

Oddzielne prototypy `origin-return-v1/` do `origin-return-v3/` sprawdziły
zachowanie pochodzenia borrow, reset waveformu i maskowanie impulsów przy
zmianie dzielnika. Ostateczny wariant włączono do biblioteki; wszystkie pięć
macierzy w tabeli powtórzono na rzeczywistym źródle produkcyjnym i wspólnym
nagłówku. Wczesny `origin-return-v1/followups-before.log` ma błędnie dobrany
nagłówek struktury i nie jest dowodem bazowym. Poprawną bazę zawiera
`origin-return-v1/baseline/followups.log`; oba poprawne przebiegi mają
identyczne 168480 wejść i zgodne prefiksy. Końcowe porównania zachowuje
`accepted-v2/matrix-comparison.json`.

Nowy test `tests/test_atari8_pokey_transition_deadlines.c` jest obowiązkową
częścią bramki zegara. Opcjonalny
`tests/probe_atari8_pokey_transition_deadlines_reference.c` obsługuje
`--regression` i `--golden`; wymaga przypiętego zewnętrznego C012294.
Test `tests/test_atari8_rmt_write_cycles.py` trafia do bramki RMT, a
`tests/test_atari8_pokey_write_cycle.c` do SAP. Zasoby pozostają poza repo.

Podstawowe odtworzenie bez zewnętrznych zasobów:

```sh
make test-atari8-pokey-formats
```

Niezależna kontrola nowych profili wymaga lokalnych źródeł C012294
wskazanych w `tests/atari8_pokey_reference_sources.json`:

```sh
cc -O2 -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" \
  tests/probe_atari8_pokey_transition_deadlines_reference.c \
  "$RMT_POKEY_REFERENCE_DIR/c012294.c" \
  src/decoders/retro/atari8/atari8_pokey.c -lm -o /tmp/sauti-transition-reference
/tmp/sauti-transition-reference --regression
```

Tryb `--golden` wypisuje wartości obliczane wyłącznie ze stanu referencji;
nie należy zastępować ich wynikiem biblioteki. Źródła C012294, oryginalnego
ASAP oraz moduły muzyczne nie są dostarczane w repozytorium.

Pełne bramki wszystkich pięciu rodzin przeszły ASan/UBSan/LeakSanitizer,
MPT osobno NASM i portable. Niezależna referencja przeszła nowe 1328
przebiegów także z sanitizerami; odtworzyła identycznie wszystkie 664 złote
wartości. Sonda ASAP zachowała PCM hook/plain/asapconv.

Końcowy korpus na zamrożonych źródłach: **3874/3874 zgodnych okien**,
te same wejścia, długości i liczby zapisów co w przyjętej bazie, bez nowych
niezgodnych przypadków i kategorii. Jest to zakres do 5 s po jawnym
Init64/STIMER4, nie pełne utwory ani domyślny początek SDK. Połączony Dimos
pozostaje osobno niedostępny i dlatego zbiorczy proces kończy się kodem 1.

Pięć zmienionych modułów, sześć wejść, przeszło pełne deklarowane TIME
przez publiczne SDK przy 8 kHz, osobno simultaneous i staggered:
7462672 ramki pierwszego przebiegu na każdą porównywaną ścieżkę.
Sprawdzono PCM/chunki, reset, seek/checkpoint, odrzucony seek i EOF jawnej
długości. Wzorzec SDK współdzieli renderer; niezależne brzmienie,
rzeczywisty INIT i naturalne końce poza tym odbiorem nadal są otwarte.

Artefakty: `build/rmt-write-origin-audit/`, szczególnie `real-matrix/`,
`real-after/`, `asap-store-cycles.json`, `golden-before.log`,
`initial-corpus-comparison.json`, `join-*.log`, `selector-*.log`,
`terminal-kinds-*.log`, `transition-*.txt`, `final-source-snapshot.json`,
`final-corpus/`, `final-public/` i logi rodzin. Wyniki poprzedniego wariantu
pozostają zamrożone. Ponowienie na końcowych źródłach trafia do `accepted-v2/`.
Korpus wznowiono z 2 do 8 wykonawców: zakończone logi weryfikowane są ponownie
przez ten sam parser, z kontrolą tożsamości binarium, wejścia i parametrów.
Nie zmieniono już działającego kontrolera ani źródeł. Przerwanego procesu
nie zaliczono jako zakończonego korpusu. Ostateczny raport znajduje się
w `accepted-v2/corpus-resumed/report.json`; pełne SDK w
`accepted-v2/final-public/report.json`. Manifest `accepted-v2/accepted-evidence.json`
wiąże źródła, referencje, raporty i artefakty sumami SHA-256; skrypt
`accepted-v2/freeze-evidence.py` sprawdza wyniki przed jego zamrożeniem.
Muzyka i obcy kod nie są częścią commitu. Na prośbę użytkownika po tym
etapie praca zostaje wstrzymana; pozostałych ograniczeń nie zamknięto.
