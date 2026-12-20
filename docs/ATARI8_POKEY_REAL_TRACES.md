# POKEY — niezależne odtwarzanie rzeczywistych śladów RMT i SAP-D

Stan: 2026-12-20, produkcyjny rdzeń v48 (`4ce803b0`). Siedem śladów
przeszło porównanie cyfrowe z przypiętym C012294, zegar po zegarze,
również z ASan/UBSan. Nie zmieniono dekoderów, domyślnego STIMER ani ABI.
To nie jest odbiór analogowego PCM ani ukończenie pięciu rodzin.

Późniejsze [rozszerzenie aktywnych IRQ SAP](ATARI8_SAP_ACTIVE_TIMER_IRQ.md)
dodaje trzy ślady z timerami 1/2/4, dziewiąty sygnał pinu IRQ i obserwacje
natychmiast po zapisach. Powtórzono również poniższe siedem śladów;
ich IRQEN pozostaje wyłączone. Pierwotne wyniki zachowują swój zakres.

## Metoda i zakres dowodu

Nowa opcjonalna sonda `tests/probe_atari8_pokey_trace_reference.py`
przyjmuje raporty istniejącej sondy zapisów ASAP. Sprawdza hashe źródeł,
artefaktów i śladu oraz rzeczywistą identyczność PCM hooked/plain/asapconv.
Obcy model C012294 pozostaje poza repozytorium i biblioteką Sauti;
obowiązuje `tests/atari8_pokey_reference_sources.json`.

Oba modele zaczynają od jawnego prefiksu przed oryginalnym zegarem 0:
SKCTL=0 przez 64 zegary, AUDCTL=0, cztery AUDF=7/AUDC=0, SKCTL=3,
STIMER i cztery zegary. Sauti używa **eksperymentalnego fizycznego STIMER**.
Prefiks ma zgodne obserwacje po każdym z czterech zegarów STIMER.
Następnie wszystkie przechwycone zapisy INIT i odtwarzania są podawane
w oryginalnej kolejności i przy oryginalnych znacznikach czasu. Stan
C012294 nie zasila Sauti. Nie dobiera się fazy, opóźnienia, polaryzacji,
gain ani zegara do wyniku.

Po każdym zegarze porównuje się cztery surowe wyjścia, oba zatrzaski
filtrów, cyfrową sumę głośności oraz IRQST trzech timerów. Nie pomija się
niemych głosów. Żaden z tych śladów nie włącza jednak IRQEN: kontrola
IRQST nie stanowi tu odbioru generacji aktywnych przerwań. Oddzielne
bramki zegara nadal odpowiadają za aktywne IRQ.

| Ślad | Układy POKEY | Zapisy | Zegary śladu |
| --- | ---: | ---: | ---: |
| RMT Quite a sad song / 0 | 2 | 3622 | 1813968 |
| RMT Yo Falcons / 0 | 2 | 3622 | 1813968 |
| RMT Im sure / 0 | 2 | 1822 | 1813968 |
| RMT Giana Sisters / 0 | 1 | 461 | 1813968 |
| SAP-D Vaxeen Photographic / 0 | 1 | 200 | 1778401 |
| SAP-D Microx / 3 | 1 | 6204 | 1778402 |
| SAP-D Microx / 4 | 1 | 381 | 1778400 |

Wszystkie obserwacje są zgodne: 16312 zapisów, 12591075 zegarów śladów
oraz 18032979 kroków pojedynczego układu, bez prefiksów. Każdy ślad
pochodzi z żądania jednej sekundy PCM PAL/48 kHz; przechwytywanie ASAP
kończy pełną klatkę i dlatego obejmuje także końcowy nadmiar zegarów.
RMT wykorzystuje cztery zachowane obserwacje opisane w
[diagnozie widma](ATARI8_RMT_PCM_SPECTRUM.md). SAP-D ma trzy nowe
obserwacje z nienaruszonym PCM hooked/plain/asapconv; to te same źródła
i podutwory co w [odbiorze routingu SAP](ATARI8_SAP_FORMAT_DEFAULT.md).

To mocniejszy dowód ewolucji cyfrowej niż zgodność dwóch ścieżek Sauti.
Prefiks narzuca jednak początek inny niż wewnętrzny reset ASAP. Wynik
**nie rozstrzyga rzeczywistej fazy startowej**, nie odtwarza oryginalnego
PCM ASAP i nie uzasadnia awansu fizycznego STIMER na tryb domyślny.
Znaczniki czasu pochodzą z CPU ASAP, nie z pomiaru magistrali sprzętu.
Nie wykonuje się tutaj trackerów, CPU, obsługi IRQ ani schedulera Sauti.
Nie są to całe utwory, inne podutwory, NTSC ani cała macierz rejestrów.
Niezależna zgodność analogowa i [cały cel](ATARI8_AUDIO_STATUS.md) są otwarte.

## Odtwarzanie i kontrole

Wymagane są zewnętrzne, poprawne raporty
`tests/probe_atari8_asap_writes.py`, z kontrolą `--asapconv`:

```sh
python3 tests/probe_atari8_pokey_trace_reference.py \
  /path/to/capture/report.json /path/to/another-capture/report.json \
  --reference-dir /path/to/pinned-c012294 --clock pal \
  --output build/new-real-clock-audit --sanitize
```

Wybór zegara jest jawny; powyższy odbiór dotyczy PAL. Sonda zamraża
źródła przed kompilacją i sprawdza ich hashe ponownie po przebiegu.
Ślady i źródłowy PCM pozostają w zewnętrznych katalogach obserwacji. Nie generuje
nowego PCM z C012294. Kod wyjścia 0 oznacza zgodne przebiegi cyfrowe,
1 — różnicę, 2 — błąd danych lub wykonania; raport zachowuje liczniki
różnic także przy kodzie 1. Katalog wynikowy musi być nowy.

Kontrola negatywna zmienia tylko kopię sondy: w zegarze 100001 odwraca
surowe wyjście lewego układu i zatrzask filtra prawego. Sonda odrzuca
oba przypadki, wskazuje ten zegar i właściwe bity. Dwanaście uszkodzonych
wejść znormalizowanych odrzucono z kodem 2 pod ASan/UBSan; uszkodzony
przechwycony ślad odrzucono po hashu przed utworzeniem katalogu wyników.
LeakSanitizer był wyłączony z powodu wcześniejszego ograniczenia ptrace.
Nie powtarzano bramek dekoderów: zmiana obejmuje wyłącznie sondę i dokumentację.

Dowody lokalne: `build/pokey-real-clock-audit/public-sanitized/`
(`source-snapshot.json`, `report.json`, znormalizowane wejścia i logi),
`negative-controls/report.json` oraz trzy katalogi `capture-*`.
Wcześniejsze cztery przebiegi O2 zachowano w `first-four/`, a trzy SAP-D
w `sap-report.json`. Dane muzyczne, obce źródła i PCM pozostają poza Git.
