# Odbiór Music ProTracker, 30.12.2026

**Ukończone w zakresie MPT 2.4 — MPT, MPD, MD1 i MD2.** Identyfikatory
`mpt-experimental`, `md1-experimental` i `md2-experimental` zachowano
dla zgodności z klientami. O statusie informują flagi. Dwa ostatnie
deskryptory są konstruowane z zasobów klienta poza domyślnym rejestrem.

## Warunki i wynik

Domyślny wybór po nazwie musi otworzyć każdy kompletny plik testowy.
MD1 i MD2 otrzymują dodatkowo ścieżkę banku przez `mpt.samples`.
Odczyt mono S16 przy 48 kHz musi dojść do EOF dokładnie po liczbie ramek
zgłoszonej przy otwarciu. Dla zapętlonych utworów obowiązuje domyślny
pojedynczy przebieg. Sprawdzono domyślny podutwór każdego wejścia.

| Wariant | Wejścia | Ramki do EOF |
|---|---:|---:|
| MPT | 457 | 2 337 315 508 |
| MPD | 1 | 20 100 818 |
| MD1 | 153 | 962 178 555 |
| MD2 | 30 | 211 064 941 |
| Razem | 641 | 3 530 659 822 |

Dwa osobne przebiegi otwarcia i odczytu dały identyczne listy ścieżek,
kodeków i długości. Test MPD potwierdził też SHA-256 całego PCM dla
POKEY_1999. Osobno sprawdzono odzyskany bank Artic_2 (5 175 373 ramki
MD1). Jogurt bez kompletnego banku D8 pozostaje odrzucony. Próba otwarcia
z nieistniejącym bankiem zwróciła błąd I/O. [Stan źródeł i odzyskanie
banku](ATARI8_MPT_SAMPLE_RECOVERY.md).

## Regresja MD2

Przed `c72f7efe` odczyt 0004.md2 przerywał się po 3 633 751 ramkach.
Wskaźnik wyciszonej perkusji dochodził do $D000. W profilu framed
odczyty po uwzględnieniu urządzeń i załadowanych obszarów korzystają
z wyzerowanej pamięci jak w sondzie oryginalnego odtwarzacza.
Zachowano kontrolę brakujących danych strony zerowej i stosu. Przypadek
syntetyczny w test_atari8_mpt_md2_stream.c zawodzi na starym kodzie
i przechodzi z poprawką. Test MD2 z ASan i UBSan oraz próby z oryginalnym
odtwarzaczem MPT i 19 konfiguracjami publicznego strumienia przeszły.
LSan był wyłączony z powodu ptrace.

## Pełny PCM, powtórki i niezależny pomiar

Dla siedmiu wejść (63 928 803 ramki) sprawdzono dokładne skoki do środka,
końcówki i EOF, reset i zgodność całego powtórnego odczytu w blokach
251 zamiast 997 ramek. Porównanie z ASAP mierzy cosinus kąta między
uśrednionymi widmami amplitudowymi (okno Hanna, 4096 próbek, bez DC).
Gdy czas ASAP był krótszy, wymuszono dalsze odtwarzanie do końca Sauti.

| Plik | Sauti, ramki | ASAP, domyślne ramki | Podobieństwo widm |
|---|---:|---:|---:|
| Kaszel_1 | 4 805 705 | 4 620 864 | 0,99856 |
| Igor_Side_A | 11 644 591 | 11 336 496 | 0,99828 |
| Mayhem_X | 7 085 334 | 6 592 416 | 0,99878 |
| POKEY_1999 | 20 100 818 | 20 100 768 | 0,99906 |
| 0087.md1 | 1 963 869 | 1 906 080 | 0,99889 |
| 0099.md1 | 6 931 304 | 6 684 816 | 0,99897 |
| 0004.md2 | 11 397 182 | 11 398 128 | 0,99934 |

Po granicy ASAP w Kaszel_1, Igor_Side_A i obu MD1 sygnał pozostaje aktywny
w obu odtwarzaczach (odchylenie standardowe ponad 3000 S16). Mayhem_X
ma bardzo cichy ogon (64,42 i 69,93). Pozostawiono reguły sterowania
opisane w [planie MPT](MPT_COMPLETENESS_PLAN.md). Wyniki nie dowodzą
identyczności fazy ani czasów wszystkich zapisów z ASAP. W szczególności
pozostaje [różnica przeplotu WSYNC i PLAY w D8](ATARI8_MPT_ACTIVE_SAMPLER_DISPATCH.md).
Wcześniejsze porównania z oryginalnym programem obejmują [pełne okna
MD1 i MD2](ATARI8_POKEY_DAC_WEIGHTS.md). MPD ma tylko jeden rzeczywisty
plik w tym przebiegu. Test nie obejmuje dowolnych modyfikacji drivera.

## Powtarzanie

```sh
export ASAN_OPTIONS=detect_leaks=0
make test-atari8-mpt test-atari8-mpd-file test-maktabasauti-mpt
MPT_REFERENCE_DIR="$ref" sh tests/run_atari8_mpt_md2_run_tests.sh
make -f tests/atari8_whole.mk whole-mpt test-atari8-release
probe=build/probe_atari8_mpt_whole
python3 tests/check_atari8_mpt_whole.py "$probe" open
python3 tests/check_atari8_mpt_whole.py "$probe" sweep --jobs 10
python3 tests/check_atari8_mpt_whole.py "$probe" full --asapconv "$ASAP_SRC/asapconv"
```

Katalog ref zawiera lokalne mpt.obx i mpt.labels. Opcje --mpt i --samples
wskazują katalogi z wyodrębnionymi plikami. Opcjonalne porównanie wymaga
NumPy. Skrypt nie zapisuje PCM ani nie pobiera muzyki.
