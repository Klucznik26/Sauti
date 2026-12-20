# POKEY: jednoczesne przełączanie źródła i dzielnika

Odbiór v14, 2026-12-20, na bazie `6627d9b1`. Zakończono ten etap;
pełna obsługa pięciu rodzin Atari i niezależna zgodność brzmienia nadal
pozostają nieukończone.

## Zmiana zachowania

Połączona para zachowuje liczniki podczas jednoczesnego wyboru źródła
zegara i dzielnika w obu kierunkach, również przy oczekującym końcowym
przeniesieniu. Konwersja uwzględnia rzeczywiście zakolejkowany impuls
selektora. Krótki powrót na szybki zegar zachowuje informację o wcześniej
zamaskowanym impulsie, aby nie odjąć go od licznika drugi raz.

Termin próbki filtra kanału 3 pozostaje oddzielony od późniejszej zmiany
przebiegu. Znacznik w istniejącym prywatnym bajcie zapobiega powtórnemu
próbkowaniu po wyłączeniu i ponownym włączeniu filtra; obejmuje również
zdarzenia, których próbka została już pobrana 1–2 zegary przed wyjściem.
Znacznik jest sprzątany wraz ze zdarzeniem i podczas resetowania kanału.

Dokładne odwrócenie AUDCTL bez upływu zegara obejmuje teraz także wybór
dzielnika (`0x41`/`0x21`, obok wcześniejszych `0x40`/`0x20`). Mechanizm
pozostaje ograniczony do już połączonej pary w ustalonym stanie pracy,
bez oczekującego STIMER, początkowego opóźnienia wielomianów i eksperymentalnych
slow IRQ. Wymaga działającego SKCTL z wyzerowanymi bitami `0xf8`.
Nie jest ogólną implementacją odwracania dowolnych zapisów AUDCTL.

Nie zmieniono publicznego ABI, układu stanu ani alokacji: w sprawdzonym
buildzie stan ma 508 bajtów, kopiowany prefiks 245, pojemność kopii 256.
Jest to logika zdarzeń rejestrowych; nie dodano nowego jądra obliczeniowego
ani mechanicznego przepisywania C do NASM.

## Wyniki odbioru

Cyfrowym wzorcem jest zewnętrzny C012294 przypięty w
`tests/atari8_pokey_reference_sources.json`. Stany testowe osiągane są
zapisami i upływem zegarów, bez wstrzykiwania prywatnych liczników.

| Sprawdzenie końcowego v14 | Zakres | Wynik |
| --- | --- | --- |
| Stała regresja, niezależne hashe C012294 | 1103 profile, 2206 przebiegów PAL/NTSC, 32923774 zegary wraz z prefiksami | zgodne; ASan/UBSan |
| Pojedyncza zmiana źródła i dzielnika | 145920 prób, 175104000 zegarów po zmianie | 0 niezgodnych |
| Powrót z odstępem 1–8 zegarów | 33408 prób | 0 niezgodnych |
| Wyłączenie/ponowne włączenie filtra | 4800 prób PAL, oba dzielniki, wiek 0–4 i przerwa 1–3 zegary | 0 niezgodnych |
| VGM: odwrócenie AUDCTL bez wait | 9216 konfiguracji, 10068672 ramki PCM | zgodne PCM, seek/reset i EOF |
| Rzeczywisty korpus RMT po jawnym Init64/STIMER4 | 3874 dostępne okna, oba harmonogramy, do 5 s na wejście | 3874 zgodne; jeden wzorzec niedostępny |
| Rzeczywiste RMT mono/stereo, cztery warianty INIT | 4 moduły × 4 warianty × 48000 ramek | PCM bez zmian względem wcześniejszego v13 |
| Pełne bramki RMT, SAP, LZSS POKEY, VGM POKEY, MPT/MPD/MD1/MD2 | ASan/UBSan, MPT NASM x86-64; dodatkowo MPT portable | zakończone kodem 0 |
| Niezależne granice zegara | STIMER reference oraz rozszerzone powroty, ASan/UBSan | zakończone kodem 0 |

Detekcja wycieków była wyłączona (`ASAN_OPTIONS=detect_leaks=0`);
wyniki nie stanowią odbioru LSan. Zachowano wszystkie 452 profile i hashe
z poprzedniego commitu oraz wszystkie 975 z wariantu pośredniego. Dodane
128 profili chroni wyłączanie filtra. Kontrola negatywna na v13 kończy się
niezgodnością hasha w przypadku 991, a nie błędem sanitizera.

VGM sprawdzono w mono/dual, dla obu par, kierunków i dzielników, filtrów,
zegarów PAL/NTSC oraz 44,1/48 kHz. Dotyczy to ustalonej pracy z SKCTL=$03,
a nie dowolnego profilu lub aktywnego STIMER.

## Granice niezależnego dowodu

W 4176 próbach powrotu bez odstępu występują 472 różnice z C012294.
Dokładnie te same wejścia, maski błędów i pierwsze zegary różnicy występują,
gdy sam model porównamy z jego kopią bez zapisów. Osobny audyt modelu ma
1272 różnice w 11136 złożonych odwróceniach oraz 0 w 11136 odwróceniach
samego źródła. Nie zaliczamy tych przypadków jako zgodności z C012294
ani rozstrzygnięcia zachowania sprzętu. Kontrakt VGM jest sprawdzany
oddzielnie; dwa zapisy bez wait nie modelują instrukcji CPU z pełnym
czasowaniem magistrali. [Poprzedni raport](ATARI8_POKEY_LINKED_DIVIDER.md).

Korpus RMT porównuje cyfrowe przebiegi czterech kanałów, dwa filtry i poziom
po jawnym Init; nie dowodzi niezależności trackera, resetu SDK, analogowego
PCM, IRQ ani pełnych TIME. ASAP odrzuca
`Composers__Theissen_Hilton__Dimos_Quest_Ingame.sap.rmt`; raport zachowuje
status `known-asap-rejection` i kod wyjścia 1 mimo zgodności wszystkich
3874 dostępnych okien. Nie zaliczono brakującego wzorca.

Cztery rzeczywiste próby PCM trwają tylko sekundę na wariant przy 48 kHz.
Domyślny, timed, przybliżony INIT i odtworzony INIT zachowują poprzednie
hashe, ale korelacje z ASAP nadal nie potwierdzają zgodności brzmienia.
[Diagnoza INIT](ATARI8_RMT_OBSERVED_INIT.md) pozostaje aktualna.

Szersze macierze nadal ujawniają 4122/168480 niezgodności dalszych zmian
routingu i 42742/229824 jednoczesnego rozłączenia pary oraz zmiany dzielnika.
Eksperymentalne poprawki tych przypadków nie wchodzą do v14. VGM nadal
odrzuca SKCTL=$23 na wejściu do wspólnego rdzenia; istniejące mapowanie
tego profilu przez maszynę SAP nie jest dostępne bezpośrednio w VGM.
Pozostałe ograniczenia rodzin opisuje [stan projektu](ATARI8_AUDIO_STATUS.md).

## Odtworzenie i artefakty

Odbiór wykonano w czystej migawce bazowego commitu z ośmioma nakładkami
źródeł i testów. Manifest `v14-snapshot.json` przypina 213 plików; hashe
końcowego worktree i migawki są identyczne. Nie włączono równoległych zmian
Opus. Pierwszy przebieg ujawnił zahardkodowaną ścieżkę fixture RMT.
Runner przekazuje teraz fixture z wybranego katalogu wyjściowego, a helper
obsługuje też plik obok narzędzia. Obie ścieżki sprawdzono bez domyślnego
fixture; następnie powtórzono pełną bramkę pięciu rodzin od początku.

Podstawowe polecenia z katalogu repozytorium:

```sh
ASAN_OPTIONS=detect_leaks=0 ATARI8_RMT_OUT=build/final-rmt-retry make test-atari8-pokey-formats
ASAN_OPTIONS=detect_leaks=0 RMT_POKEY_CLOCK_STIMER_REFERENCE=1 RMT_POKEY_LONG_RETURN=1 RMT_POKEY_REFERENCE_DIR=/sciezka/do/przypietego/c012294 sh tests/run_atari8_pokey_clock_tests.sh
```

Lokalne artefakty znajdują się w `build/pokey-compound-acceptance/`:
`final-v14-family-retry.log`, `final-v14-clock.log`,
`final-v14-mpt-portable.log`, odpowiadające im `*-exit.json`,
`final-reference.log`, `final-golden-v14.log`, `final-golden-v13.log`,
`final-focused-exits.json`, `v14-steady.log`, `v14-return.log`,
`filter-guards-v14.log`, `v14-zero-reference-identity.json`,
`final-v14-corpus/report.json`, `real-pcm-final-v14/report.json`,
`final-v14-pcm-comparison.json` i `final-v14-accepted.json`.
Manifest odbioru przypina źródła i hashe dowodów. Muzyka, zewnętrzny kod,
wygenerowane PCM i duże logi pozostają poza repozytorium.
