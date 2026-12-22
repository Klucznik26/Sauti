# RMT: podutwór z nieosiągalną nutą po END innego kanału

Stan: 2026-12-22, poprawka na bazie `6d35cd8f`. Dotyczy wykrywania
cichych wejść i domyślnego początku RMT, bez zmiany ABI, syntezy POKEY
lub odtwarzania jawnie wskazanej linii sekwencji.

## Błąd i wynik

Skaner ciszy analizował cały track kanału 0, potem cały track kanału 1
itd. Oryginalny player dekoduje kanały po kolei w każdym wierszu.
END dowolnego kanału porzuca pozostałą część patternu: późniejsze kanały
w tym wierszu oraz wszystkie dalsze wiersze nie są odczytywane.
Nuta znajdująca się w takich bajtach nie dowodzi słyszalności podutworu.

Reproduktor ma dwie pętle: wejście 0 z pomijaną nutą i wejście 3
z rzeczywistym dźwiękiem. Poprzedni kod wyliczał `2 0 3` i domyślnie
odtwarzał ciszę. Oryginalny player uruchomiony jawnie z wejścia 0
potwierdzał zerowe młodsze bity wszystkich AUDC przez 64 klatki.
Po poprawce lista wynosi `1 3`, a odtwarzanie domyślne wybiera wejście 3.
Jawne `rmt.start_line=0` nadal działa i odtwarza cichy początek.

`silent_sequence_loop` zachowuje teraz osobne kursory kanałów i czyta
je w kolejności wiersz/kanał. END przerywa analizę całego patternu.
Dowód ciszy wymaga również przynajmniej jednego ukończonego wiersza;
nie klasyfikujemy zablokowanego łańcucha samych END jako odtwarzalnej ciszy.
Nie dodano DSP ani nowego jądra obliczeniowego. Jest to ograniczona
analiza danych przed odtwarzaniem; pozostałe działające jądra NASM zachowano.

## Odbiór

Nowy test `tests/probe_atari8_rmt_early_end_discovery.py` jest podłączony
do domyślnej bramki RMT. Generuje własne moduły v1 PAL, engine speed 1,
cztery wiersze na pattern. Sprawdza wszystkie 34 pary, w których kanał
nuty leży po kanale END, w układach RMT4 i RMT8, także między kośćmi POKEY.
Siedem relacji wierszy daje **238 przypadków**:

- **170** cichych wejść jest pomijanych: END w tym samym lub wcześniejszym
  wierszu niż nuta; obejmuje także END przed pierwszym ukończonym wierszem
  i późniejszy pattern, który zapewnia postęp odtwarzania.
- **68** kontroli pozostaje dostępnych: nuta jest rzeczywiście dekodowana
  w poprzednim wierszu, przed późniejszym END.
- Każdy przypadek sprawdza listę wejść, domyślny wybór, jawne odtwarzanie
  wejścia 0 oraz zgodność wyboru automatycznego z właściwą jawną linią.

Opcja `--asapscan` dodatkowo używa oryginalnego playera we wrapperze
SAP ze sprawdzonym, jawnie zmienionym wejściem INIT. Nie opiera dowodu
ciszy na metadanych ASAP. **26112 wierszy rejestrów** zgadza się w całości
z natywnym playerem: 408 śladów po 64 klatki. Referencję zbudowano świeżo
z lokalnych źródeł ASAP, bez zmiany drivera/CPU. Sonda zamyka stdout
`asapscan` po 64 wierszach; zachowuje rzeczywisty wynik SIGPIPE lub 0.
To celowe ograniczenie śladu, nie zaliczenie pełnego utworu.

Opcja `--host` uruchamia istniejącą sondę publicznego SDK. Wszystkie
238 przypadków przeszły: 306 wybranych podutworów po 128 ramek przy 8 kHz,
mapa count/start_line, PCM zgodne z jawnym startem, porcjowanie,
reset/seek, odmowa seek poza zakresem oraz EOF jawnego czasu 16 ms.
To **39168 ramek na ścieżkę porównania**, bez zaliczenia naturalnego końca.
Osobny dłuższy przebieg tych samych 238 przypadków przeszedł przez
**500 ms każdego z 306 podutworów**: **1224000 ramek na ścieżkę** przy
8 kHz, z tymi samymi kontrolami mapy, PCM, porcjowania, resetu, seek,
odmowy seek i EOF jawnego czasu. Zachowano wszystkie 306 plików PCM;
każde wybrane wejście daje rzeczywiście niezerowe próbki. Ciche wejścia 0
pozostają osobno sprawdzone przez 64 klatki natywnego i oryginalnego playera.
Natywne sondy oraz świeżo zbudowane narzędzia ASAP używają ASan/UBSan;
LSan wyłączono z powodu ptrace. W zewnętrznym źródle ASAP pozostaje
wcześniejszy wyjątek `shift-base`, natywne źródła zachowują pełny UBSan.

Rzeczywista poprzednia implementacja jest odrzucana przez nowy test
już w pierwszym przypadku z powodu błędnej listy `2 0 3`; bez błędu
sanitizera. Istniejące testy parsera, odzyskiwania wejść i 80 par
skojarzenia nuty/głośności również przeszły.

Pełna samowystarczalna bramka RMT zakończyła się **kodem 0** (1518 s),
z ASan/UBSan i 2108 niezmienionymi przypiętymi plikami źródłowymi.
Obejmuje wspólne testy zegarów POKEY, parser/sekwencer, historyczne
wzorce v0, strumień i adapter, host SDK, renderowanie, seek/reset oraz
nową gałąź 238 przypadków. Opcjonalne zewnętrzne gałęzie całych korpusów
nie były częścią tego wywołania; niezależne 26112 wierszy sprawdzono
osobnym przebiegiem opisanym wyżej. W 11 dostępnych rzeczywistych
modułach kontrolnych stara i nowa lista wejść są identyczne.
Nie powtarzano pełnej bramki pozostałych czterech rodzin: zmiana jest
ograniczona do heurystyki RMT, bez zmiany wspólnego DSP lub ich źródeł.

## Powtórzenie i zakres

```sh
make test-atari8-rmt
# Opcjonalny niezależny wzorzec:
RMT_DISCOVERY_ASAPSCAN=/ścieżka/asapscan make test-atari8-rmt
```

Bezpośrednia sonda przyjmuje `LIST_SUBSONGS REGISTERS`, opcjonalnie
`--host RECOVERY_HOST`, `--asapscan ASAPSCAN`, `--output NOWY_KATALOG`.
Wersja bez katalogu usuwa własne pliki tymczasowe. Sterownik i cudza muzyka
nie są częścią repozytorium.

Dowody lokalne: `build/rmt-early-end-discovery-audit/`, szczególnie
`pilot-before.txt`, `pilot-reference.json`, `sdk-reference-v1/report.json`,
`sdk-500ms-v1/verified.json`, `negative-terminal.json` i `gate-v1/`.
Raport sondy zachowuje wejścia,
wyjścia, rzeczywiste kody procesów i hashe binariów. Zewnętrzne źródła
i polecenia kompilacji są przypięte w zbiorczym manifeście etapu.

Analiza pozostaje konserwatywna dla zdarzeń odczytanych **przed** END:
ich głośność może przejść do następnego patternu. Nie rozwiązano wszystkich
przypadków ciszy instrumentów, danych współdzielonych, zmodyfikowanych
playerów, podutworów v2, naturalnych końców ani niezależnego analogowego
PCM. Ten odbiór nie zamyka całej rodziny RMT lub celu pięciu rodzin.
