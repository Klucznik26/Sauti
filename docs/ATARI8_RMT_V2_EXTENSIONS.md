# RMT v2 • identyfikacja PLR i TUN

Stan na 2026-12-30. [Projekt formatu](https://github.com/raster-atari-org/RASTER-Music-Tracker/blob/166605b7ecd588a3aa1ead3aff6271b45c2beb2a/doc/rmt_format.md)
opisuje przeznaczenie PLR i TUN. [Plan autorów, sekcja Out of scope](https://github.com/raster-atari-org/RASTER-Music-Tracker/blob/166605b7ecd588a3aa1ead3aff6271b45c2beb2a/plans/36_MODULE_PROVENANCE_PLAN.md)
odkłada osadzanie sterownika i strojenia na przyszłość.
[ASAPInfo_ValidateRmt](https://github.com/pfusik/asap/blob/466f96690aefeb09e51706b793f62a16f87644f0/asap.c)
wymaga wersji 1 pod offsetem 0x0d. ASAP nie jest wzorcem interpretacji tych bloków.

W 17 155 zwykłych plikach .rmt w build, Sauti-tools i Sauti-fixtures
było 7257 unikatowych zawartości według SHA-256. Licząc ścieżki, 1718 miało
bajt wersji 0, 15 416 miało 1, a 21 przeszło inspekcję v2. Wszystkie v2
pochodziły z testów Sauti i nie miały dodatkowych segmentów. Osobno w 186
otwartych plikach ZIP znaleziono 44 wpisy .rmt z wersjami 0 i 1.
Dwa dalsze pliki ZIP nie dały się otworzyć. Wyszukiwanie tekstowe RMX1,
PLR1 i TUN1 w 22 repozytoriach związanych z RMT oraz w ASAP nie ujawniło
implementacji. Takie wyszukiwanie nie obejmuje wszystkich binariów.

## Sprawdzenie kolejnej kolekcji

```sh
cc -std=c11 -O2 tests/scan_atari8_rmt_v2.c src/decoders/retro/atari8/atari8_rmt.c -o /tmp/scan-rmt-v2
find "$CORPUS" -type f -iname '*.rmt' -exec /tmp/scan-rmt-v2 {} +
sh tests/test_scan_atari8_rmt_v2.sh
```

Skaner przyjmuje pliki do 8 MiB. Wiersz header-N podaje tylko bajt wersji.
v2-unverified-N oznacza wynik inspekcji Sauti wymagający sprawdzenia.
Po wierszu v2 każdy segment ma osobny wiersz z typem i cyfrą wersji,
offsetem danych od początku pliku, rozmiarem w bajtach i ścieżką.
Kolejność i powtórzenia pozostają widoczne. Test używa dowolnych bajtów
do sprawdzenia granic, bez interpretacji zawartości.

Odtwarzanie PLR i TUN pozostaje zablokowane do uzyskania opisu kodowania
lub eksportera i niezależnej weryfikacji. Nie uruchamiamy kodu z PLR,
nie podstawiamy domyślnego strojenia w miejsce TUN.

## Inspekcja przez MaktabaSauti

Nagłówek `maktabasauti/maktabasauti_rmt_v2.h` udostępnia
`maktabasauti_rmt_v2_visit_extensions(data, size, visitor, user)`.
Można go użyć przed otwarciem dekodera. Funkcja najpierw sprawdza
strukturę całego kontenera. Błąd w ostatnim segmencie oznacza, że
żadne wywołanie zwrotne nie nastąpi. Poprawny moduł v2 bez rozszerzeń
zwraca MAKTABASAUTI_OK bez wywołań.

Funkcja zwrotna otrzymuje kontekst użytkownika, cztery bajty nagłówka
(np. PLR i cyfrę ASCII), offset danych względem początku modułu, wskaźnik
na dane i ich rozmiar. Nagłówek nie ma terminatora NUL. Oba wskaźniki
odnoszą się do bufora użytkownika, który musi pozostać niezmienny.
Wynik inny niż MAKTABASAUTI_OK przerywa przegląd i trafia do wywołującego.
Testy C i NASM uruchamia `sh tests/run_atari8_rmt_v2_tests.sh`.

## Eksport do analizy

Po skompilowaniu skanera powyższym poleceniem można zapisać surowe
dane z jednego lokalnego modułu. Pierwszym argumentem musi być zaufany
program skanera. Ostatni argument wskazuje nowy katalog.

```sh
python3 tests/extract_atari8_rmt_v2.py /tmp/scan-rmt-v2 "$MODULE" "$OUT"
```

Pliki takie jak `0000-PLR1.bin` zawierają wyłącznie bajty po czterech
znakach typu i wersji. Numeracja od zera zachowuje kolejność, również
dla powtórzeń i nieznanych typów. `manifest.json` zawiera rozmiar i SHA-256
modułu oraz nazwę pliku, tag, offset, długość i SHA-256 każdego bloku.
Skanowanie i eksport używają tej samej kopii wejścia. Limit narzędzia
wynosi 8 MiB i 4096 segmentów. Moduły bez rozszerzeń, uszkodzone dane
i istniejący katalog wyjściowy powodują odmowę eksportu.

## Zamknięcie etapu 2026-12-30

RMT v2 zamknięto w zakresie opisanym w ATARI8_RMT_ACCEPTANCE.md
oraz sprawdzonej inspekcji i eksportu rozszerzeń. Odtwarzanie PLR
i interpretacja TUN pozostają przyszłymi rozszerzeniami. Powrót do nich
wymaga wiarygodnych danych o kodowaniu i niezależnej weryfikacji.
