# RMT v0 — historyczne pliki i niezależny player

Stan: 2026-12-21, baza Sauti `abc5e117`. Etap pozyskania wzorca i pomiaru
rozbieżności, bez zmiany dekodera ani progów odbioru.

## Materiał i kontrola wzorca

[Oficjalny wykaz wersji RMT](https://github.com/raster-atari-org/RASTER-Music-Tracker/blob/78f89a9cdbbc021417ecbe2ba11312612ec02c8a/doc/rmt_versions.md)
wskazuje archiwa 1.00, 1.01 i 1.02 beta oraz źródła dawnego playera.
Pobrano pięć małych ZIP z podanych adresów autora. Wersje HTTPS odmawiały
połączenia; oryginalne odnośniki HTTP działały. URL, rozmiary i lokalne
SHA-256 zapisano w `tests/rmt_v0_historical_sources.json`.

Archiwa zawierają dziesięć różnych, autentycznych modułów z bajtem wersji
0: dziewięć RMT4 i jeden RMT8. Nie są konwersjami z v1. Trzy utwory mają
także gotowe historyczne eksporty SAP. Źródło `rmtplayr.a65` deklaruje
wersję `0.20030203` i obsługuje mono oraz stereo.

Niezmienione źródło złożono XASM 3.3.0 dla `STEREO8T=0` i `1`.
Wszystkie 2049 bajtów mono oraz 2302 bajty stereo zapisane w obiektach
są identyczne pod tymi samymi adresami z kodem gotowych SAP Delta i First.
Potwierdza to użyty player, bez zastępowania go nowym driverem ASAP.
Windowsowych plików EXE nie uruchamiano.

## Wynik porównania

Najpierw porównano trzy oryginalne moduły z ich niezmienionymi eksportami
SAP, po 300 wierszy. Każdy natywny przebieg zwrócił kod 0, ale ścisłe
porównanie rejestrów nie przeszło. Odczyt modułu wyjętego bezpośrednio
z eksportu SAP daje taki sam natywny strumień jak oryginalny plik RMT;
różnic nie wyjaśnia więc pomylenie wersji utworu z tego archiwum.

Następnie użyto złożonego starego playera i niezmienionego pierwszego
segmentu każdego modułu w diagnostycznych SAP. Własny krótki INIT wybiera
linię 0 i wywołuje oryginalne wejście playera. Dla trzech gotowych
eksportów pierwsze 301 wierszy takich opakowań jest identyczne z wynikiem
niezmienionych historycznych SAP. Wszystkie moduły mają instrument speed 1.

Każdy z dziesięciu modułów porównano przez 15000 wierszy przy granicach
ramek PAL: natywny tryb logiczny Sauti oraz oryginalny player uruchomiony
przez niezmieniony `asapscan`. Bez przesuwania wierszy i doboru fazy:

| Moduł | Kanały | Identyczne całe wiersze / 15000 | Ścisły odbiór |
| --- | ---: | ---: | --- |
| delta | 4 | 13740 | nie przeszedł |
| horror | 4 | 14156 | nie przeszedł |
| first | 8 | 13532 | nie przeszedł |
| audctl | 4 | 14994 | nie przeszedł |
| bassandnoise | 4 | 14992 | nie przeszedł |
| speedchanges | 4 | 14976 | nie przeszedł |
| likeac64 | 4 | 14745 | nie przeszedł |
| multiecho | 4 | 3702 | nie przeszedł |
| humblebee | 4 | 10334 | nie przeszedł |
| trackloops | 4 | 7382 | nie przeszedł |

To 150000 porównanych wierszy, bez błędów natywnego odczytu. Żaden moduł
nie spełnił warunku zerowych różnic. Liczba zgodnych wierszy nie jest
procentem ukończenia kodeka. Są to ograniczone okna, nie dowód naturalnego
EOF, wszystkich wejść ani zgodności PCM. Próby wykonano w O2 bez
sanitizerów. Referencję przerwano zamknięciem jej stdout po zebraniu
żądanego prefiksu; zapisany SIGPIPE nie oznacza błędu dekodowania SAP.

## Wniosek do dalszej implementacji

Dawny `rmt_play` najpierw wykonuje `SetPokey`, zapisując poprzednio
przygotowane wartości, a dopiero później aktualizuje tempo i instrumenty.
INIT wcześniej przygotowuje pierwszy wiersz oraz instrumenty. Pierwszy
zapis playera daje zerowe rejestry, podczas gdy natywny krok Sauti już
zwraca nutę. Trzeba odtworzyć pełną kolejność i semantykę v0, także dla
zmian wiersza, instrumentów i stereo.

Diagnostyczne porównanie po przesunięciu o jeden krok nie uzgadnia całych
przebiegów; nie przyjęto go jako poprawki ani zaliczenia. Dotychczasowa
zgodność sztucznie przepakowanych v1/v0 sprawdzała interpretację danych,
ale nie dowodzi zgodności z historycznym playerem. Obsługa v0 pozostaje
nieukończona i eksperymentalna. Tego wyniku nie przenosi się na v1/v2.

Dowody lokalne: `build/rmt-historical-v0-audit/` — `downloads.json`,
`inventory.json`, `extracted.json`, `original-player-bytecheck.json`,
`probe-build.json`, `pilot.json`, `captured-registers.json`,
`baseline-report.json`, kompletne strumienie w `baseline/` oraz logi.
Muzyka, ZIP, kod obcego playera i jego obiekty pozostają poza Git.
