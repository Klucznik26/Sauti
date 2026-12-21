# MD1: WSYNC i granica instrukcji przed PLAY

2026-12-21. Badanie [rozbieżności aktywnego MD1/D8](ATARI8_MPT_ACTIVE_SAMPLER_DISPATCH.md)
potwierdza granice natywnego wykonawcy także na ogólnym CPU Sauti.
Nie zmieniono dekodera, harmonogramu, ABI ani jąder NASM.

## Co sprawdzono

Nowy samodzielny test wykonuje własne fragmenty instrukcji zadeklarowanego
profilu samplera. D8 wykonuje dwa `STA WSYNC`, D15 trzy NOP i `STA WSYNC`;
oba kończą się `STA AUDC1,X`. Nie uruchamia pełnego INIT, playera ani IRQ.
Wersja D8 odpowiada dziewięciu bajtom oryginalnego zimnego rezydenta
MPT 2.4 pod `$0C99..$0CA1`; plik rezydenta pozostaje poza Git.

Wykonawca `atari8_mpt_md1_exec_step` oraz ogólny CPU/maszyna Sauti
zaczynają z tym samym jawnym stanem i czasem. Po każdej instrukcji
porównywane są PC/A/X/Y/P i czas, a przy końcowym zapisie także adres,
wartość i znacznik czasu rzeczywistej obserwacji I/O ogólnej maszyny.

| Zakres | Wynik |
| --- | --- |
| D8/D15 × PAL/NTSC × bez/z refresh × 114 faz × 4 kanały × 2 wartości | 7296 zgodnych przypadków na backend |
| Końcowe STA opóźnione przez WSYNC | 7264 z powyższych przypadków |
| Konkretna faza z rozbieżnego D8 | oba wykonania: STA `$0C9F` od 213403 do 213517, zapis `$D205=$14` przy 213517 |
| NASM oraz portable C dla zegara CPU | oba przebiegi kod 0, po 29187 porównań instrukcji wraz z dodatkową próbą konkretnej fazy |
| Trzy rzeczywiste mutacje izolowanego wykonawcy MD1 | wszystkie odrzucone kodem 1 przez porównanie z ogólnym CPU |

Mutacje przesuwają czas natychmiast przy WSYNC, usuwają jeden wolny cykl
po zapisie lub pomijają RDY. Są kompilowane i wykonywane; wynik nie wynika
wyłącznie ze zmiany metadanych. Logi wykazują błąd warunku testu, bez
błędu ASan/UBSan. Kod C testowano z oboma sanitizerami i wyłączonym LSan;
NASM nie jest instrumentowany przez sanitizery.

## Wniosek o znanej różnicy

[Altirra Hardware Reference, wydanie 2026-01-02, §4.9, s. 77](https://www.virtualdub.org/downloads/Altirra%20Hardware%20Reference%20Manual.pdf#page=77)
opisuje dodatkowy cykl po zapisie WSYNC, możliwość pobrania pierwszego
cyklu następnej instrukcji oraz jej dalsze zatrzymanie do końca linii.
Odpowiedź CPU na przerwanie jest związana z końcem instrukcji. W badanym
modelu bez DMA obrazu następne STA może więc rozpocząć się przed terminem
i dokończyć dopiero po nim. To interpretacja opisu i pomiaru emulatorów,
bez nowego pomiaru sprzętu.

W konkretnym D8 termin PLAY 213408 leży wewnątrz potwierdzonego STA.
Przy deklarowanym dopuszczaniu callbacka na granicy instrukcji kolejną
granicą jest 213517. Wcześniejszy ślad oryginalnego ASAP dopuszczał PLAY
przed pobraniem STA, po skoku czasu w obsłudze WSYNC. Nie jest to ta sama
granica wykonania. Nie należy zmieniać natywnego wykonawcy na natychmiastowy
skok czasu tylko po to, aby wyrównać ten globalny ślad do ASAP.

Pozostaje jednak różnica dwóch pełnych planerów: test nie wykonuje
callbacka PLAY, hostowej otoczki ani sprzętowego wejścia IRQ/NMI.
Nie zalicza globalnego przeplotu D8, całego dispatchera, PCM ani fizycznego
modelu dowolnego playera. Ogólny CPU i wykonawca samplera są dwiema
ścieżkami Sauti; ich zgodność nie jest niezależnym odbiorem całego silnika.
Poprzedni niezgodny ślad ASAP zachowano bez usuwania zdarzeń i wyrównywania.

## Odtworzenie

`tests/test_atari8_mpt_md1_wsync_admission.c` nie wymaga zewnętrznych
danych. Jest dołączony do `tests/run_atari8_mpt_md1_exec_tests.sh`,
z `PORTABLE=1` dla przenośnego zegara. Sprawdzono oba minimalne buildy,
kompilację i wykonanie z pełnymi listami źródeł/obiektów nowego kroku
bramki oraz składnię skryptu. Nie powtarzano pozostałych, niezmienionych
testów całej bramki MD1.

Dowody lokalne: `build/md1-wsync-admission-audit/`, `portable-final.log`,
`backend-report.json`, `integration.json`, `verified.json` i logi trzech
mutacji. Pierwszą eksploracyjną wersję z nadmiarową, algebraiczną kontrolą
terminu zachowano osobno; końcowy test wymaga rzeczywistych granic obu
wykonań i nie przedstawia tej kontroli jako wykonania schedulera.
Cel pięciu rodzin pozostaje otwarty.
