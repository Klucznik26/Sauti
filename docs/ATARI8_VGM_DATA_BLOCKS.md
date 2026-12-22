# VGM POKEY — pomijanie nieużywanych bloków danych

2026-12-22. Pomijanie nieużywanych bloków danych przeszło odbiór
na izolowanej kopii. Pełna bramka VGM zakończyła się kodem 0; wynik
nie oznacza obsługi DAC, banków innych układów ani ukończenia pięciu rodzin.

## Problem i zakres

Poprzedni dekoder odrzuca każdy opcode `$67`, również blok nieznanego
typu w pliku używającym wyłącznie POKEY. Specyfikacja opisuje obramowanie
`67 66 typ długość32 payload` oraz obowiązek pomijania nieznanych typów.
Bit 31 długości służy wyborowi drugiego chipa w zrzutach ROM/RAM.
Źródło: [specyfikacja VGM 1.71](https://github.com/vgmrips/vgmplay-legacy/blob/master/VGMPlay/vgmspec171.txt),
sekcje Data blocks oraz Dual Chip Support #3. Lokalną przypiętą kopię
oraz oryginalny libvgm zachowano w artefaktach audytu.

Kandydat sprawdza sześć pozostałych bajtów nagłówka, marker `$66` oraz
31-bitową długość względem końca wejścia. Pomija dokładnie cały payload,
bez interpretacji jego bajtów jako zapisów, czekania, EOF lub kolejnego
bloku. Nie alokuje banku, nie rozpakowuje zawartości i nie wykonuje DAC,
RAM ani innych chipów. Wewnętrzny format nieużywanego payloadu pozostaje
nieinterpretowany, także dla identyfikatorów znanych innym chipom.
Inne zegary chipów oraz polecenia korzystające z banków nadal są odrzucane.
To rozszerzenie istniejącej rodziny VGM POKEY, bez nowego formatu lub ABI.

Pomijanie działa w parserze, na wspólnym zegarze oraz w obu niezależnych
ścieżkach dual-POKEY. Blok nie wnosi czasu; powtórzenie przy pętli nie
resetuje układów. Pętla musi wskazywać granicę komendy, nigdy bajt nagłówka
lub payloadu. Limity rozmiaru wejścia i liczby komend pozostają aktywne.
Błędne obramowanie daje BAD_FORMAT / CORRUPT_DATA, zamiast dawnego
UNSUPPORTED; zaktualizowano dwa wcześniejsze testy celowo uszkodzonych danych.

## Zakończone kontrole kandydata

- 24576 konfiguracji parsera: VGM 1.61/1.70/1.71, wszystkie 256 typów,
  długości 0/1/7/256, oba stany bitu 31 i cztery granice komend. Payload
  zawiera wszystkie wartości bajtu; komendy z jego wnętrza nie są wykonywane.
- Odmowy atomowe: 262 wskaźniki pętli do wnętrza bloku, 263 obcięcia,
  błędny marker i długość większa niż dostępny obraz.
- 24 natywne profile wspólnego i osobnych zegarów, 8/44,1/48 kHz,
  cztery położenia bloku, pętle skończone/nieskończone, PCM/seek/reset/EOF.
- 54 okna SDK, 216 rzeczywistych wywołań: mono, dual ze wspólnym i osobnym
  zegarem, trzy położenia, zero/dwa dodatkowe obiegi, trzy częstotliwości.
  Wszystkie bajty PCM base/block oraz VGM/VGZ są identyczne; 594792 ramki
  pierwszego odczytu z uwzględnieniem czterech wersji pliku.
- Pełny niezależny libvgm: 36 wywołań, 18 par base/block. Każda para ma
  identyczne pełne PCM i długość. Nie porównano analogowego PCM między
  libvgm a Sauti jako zgodnego.
- Rzeczywisty poprzedni dekoder nie przechodzi nowego poprawnego wejścia;
  odrzucenie jest funkcjonalne, bez błędu sanitizera.

Nowy test C i SDK używają ASan/UBSan, LSan wyłączony. SDK tej kontroli
ma przenośne jądro rozpakowania VGZ; pełna bramka VGM sprawdza też istniejącą
ścieżkę rozpakowania NASM. Żadne nowe jądro obliczeniowe nie było potrzebne — zmienia
się wyłącznie rzadkie parsowanie obramowania.

Pierwszy własny test wstawiał blok do argumentu czekania, zamiast granicy
komendy. Zachowano błędne źródło i wynik; po korekcie granicy cały test
przechodzi. Nie zaliczono wcześniejszego pomiaru jako poprawnego pliku.

Dowody: `build/vgm-data-block-audit/targeted-v1/` (nieudany test),
`targeted-v2/`, `old-negative-v1/verified.json`, `sdk-build-v1/`,
`sdk-reference-v1/verified.json` i pełne wyniki. `gate-v1/verified.json` potwierdza pełną regresję VGM: kod 0 po 619,9 s,
2105 niezmienionych wejść. Przeszły m.in. 9216 profili odwrotnych AUDCTL,
2048 głośności, 300 profili dual z extra-header, 36 mono, nagłówki,
VGZ oraz własność wejścia/PCM/seek/reset/EOF/OOM publicznego adaptera.

Nowy trwały krok `tests/test_atari8_vgm_data_blocks.c` jest podłączony do
`make test-atari8-vgm`. Dokładną nową gałąź kompilacji/wykonania z tymi
samymi flagami i listą źródeł sprawdzono osobno (`hook-v1/terminal.json`);
pełnej niezmienionej części bramki nie powtarzano dla dodania tego kroku.
Zmiana komentarza zakresu w nagłówku daje identyczny preprocesowany kod
VGM (`header-doc-proof.json`). Kod dekodera i pozostałe wejścia producentów
PCM pozostały identyczne; starych binariów nie oznaczono jako nowych.

Weryfikacja dotyczy własnych danych, a nie nowych rzeczywistych paczek
muzycznych z blokami. Nie zalicza niezależnego brzmienia Sauti/libvgm.
Dekoder nadal odrzuca polecenia faktycznie korzystające z banków, DAC
oraz nagłówki innych chipów. Globalny cel pięciu rodzin pozostaje otwarty.
