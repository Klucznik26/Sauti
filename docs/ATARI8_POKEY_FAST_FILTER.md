# POKEY — filtr taktowany przez szybki niski kanał pary

Stan: 2026-12-19, **odbiór poprawki zakończony**, baza `9ee47e6b`.
Nie oznacza to ukończenia całego POKEY ani celu pięciu rodzin.

## Przyczyna

Giana Sisters x ustawia AUDCTL $7f. Pierwsza różnica cyfrowa w domyślnym
harmonogramie pojawia się w zegarze 139: zatrzask filtra 1 wynosi 1
w Sauti i 0 w niezależnym C012294, przy zgodnych dotąd surowych wyjściach.
Filtr 1 jest taktowany kanałem 3, niskim kanałem szybkiej pary 3/4.
Dotychczasowa ścieżka pobierała filtr późno, po zdarzeniu wyjściowym.
Wcześniejsza ścieżka szybkiej pary istniała tylko dla wysokiego kanału 4.

Prototyp nadaje niskiemu kanałowi osobny wcześniejszy termin próbki,
usuwając jego zdublowane późne pobranie. Próbka zdarzenia rozpoczętego
przed STIMER musi przetrwać reset: pierwszy wariant bez tego warunku
pozostawiał 712 błędnych przypadków macierzy STIMER. Poprawiony rdzeń
wykorzystuje istniejące `stimer_fast_pending[2]` i nie gubi tego terminu.

Nie dodaje pól, alokacji, ABI, profilu początku SDK ani zmiany miksera.
Jest to propagacja zdarzeń w istniejącym rdzeniu C, nie nowe jądro
obliczeniowe lub mechaniczna konwersja C do NASM.

C012294 opisuje pobranie filtra trzy zegary po surowym borrow i jeden
przed zmianą wyjścia. Źródło zaznacza brak pomiaru tej granicy na krzemie;
zgodność z tym modelem nie jest pomiarem fizycznego układu ani niezależnym
odbiorem analogowego PCM. Źródło jest przypięte przez
`tests/atari8_pokey_reference_sources.json`, tak samo jak wcześniejsze etapy.

## Zakończone porównania

Macierz split/clock z poprzedniego etapu: obie pary/dzielniki, osiem
dystorsji, siedem niskich i trzy wysokie AUDF, trzy rodzaje mutacji AUDF,
114 faz. Rejestrowy Init64/STIMER, bez wstrzykiwania faz i liczników.

| Wynik | Przed | Po |
| --- | ---: | ---: |
| Konfiguracje | 229824 | 229824 |
| Zegary po przełączeniu | 275788800 | 275788800 |
| Niezgodny prefiks | 59040 | 0 |
| Niezgodny przypadek łącznie | 59992 | 1541 |
| Naprawione przypadki | — | 58451 |
| Nowe niezgodne przypadki / kategorie sygnałów | — | 0 / 0 |

Macierz nadal **nie przechodzi strict**. Pozostałe 1541 przypadków
zachowano; wcześniejsze błędne prefiksy mogły przesłaniać ich znaczenie.
Nie oznacza to nowych niezgodnych kategorii ani zaliczenia całego POKEY.
Ta macierz obejmuje raw/filter/poziom cyfrowy i wybrane IRQST, nie każdą
krawędź fizycznego IRQ.

Osobna macierz STIMER obejmuje obie pary/dzielniki, osiem dystorsji,
AUDF low=0/1/7/31/255, high=0/1, 114 kolejnych faz i cztery przebiegi:
bez ponowienia albo z ponowieniem STIMER w zegarze 0/1/3. Każdy zachowuje
prefiks od Init, klonuje stan na granicy i porównuje 64 dalsze zegary.
145920 konfiguracji i 9338880 zegarów po strobach: przed 40024 niezgodne
(w tym 39944 z błędnym prefiksem), po **0**. Porównuje surowe wyjścia
i oba filtry w każdym zegarze, nie niezależny PCM lub IRQ timing.
Nowa sonda `tests/probe_atari8_pokey_fast_filter_reference.c --strict`
przeszła ASan/UBSan/LeakSanitizer. Pierwszy nieudany build miał ostrzeżenie
formatowania traktowane jako błąd; nie jest zaliczonym przebiegiem.

Istniejąca pełna bramka granic zegara przeszła z prototypem i sanitizerami.
Dwa wcześniejsze pięciosekundowe porównania Giana w default/timed są zgodne
cyfrowo; nie zastępują nowego pełnego korpusu ani testów publicznego SDK.

## Samowystarczalne wartości wzorcowe

Obowiązkowy `tests/test_atari8_pokey_fast_filter.c` sprawdza tę samą macierz
STIMER w PAL i NTSC: 640 grup, 291840 przebiegów ponowionych strobów,
19407360 zegarów z pełnymi prefiksami. Odcisk grupy obejmuje cztery
surowe wyjścia i oba filtry w każdym zegarze prefiksu i każdego przebiegu.
To te same master-clock protokoły w dwóch normach, nie nowe niezależne
analogowe próbki dla obu częstotliwości.

320 wartości w `tests/atari8_pokey_fast_filter_goldens.h` pochodzi wyłącznie
z referencji C012294 przez `--golden`, nie z Sauti. Sonda wykonuje modele
obok siebie, ale do odcisku używa tylko wyjść i zatrzasków referencji.
Ponowne generowanie z sanitizerami daje identyczne wartości. Skompilowany
stary rdzeń odpada w grupie 170, nowy przechodzi wszystkie grupy z
ASan/UBSan/LeakSanitizerem. Nie osłabiono żadnych wcześniejszych wzorców.

Nowy test dołączono do obowiązkowej bramki zegara. Pierwsze uruchomienie
końcowego skryptu nie zawierało jeszcze nowego testu, bo kontrola miejsca
wstawienia odrzuciła niejednoznaczny fragment. Zostało błędnie uruchomione
mimo tego błędu, a późniejsza edycja czytanego skryptu zakończyła je kodem
127 (`-std=c99: command not found`). To błąd orkiestracji, nie zaliczony
wynik. Zachowano je jako `focused-final`; świeże sprawdzenie niezmienianego
skryptu z nowym testem jest w `focused-with-goldens` (kod 0, końcowa bramka przeszła). Pełne bramki rodzin rozpoczęto przed dodaniem
testu; końcowa bramka zegara oraz osobne wzorcowe testy uzupełniają ten
zakres przy niezmienionym rdzeniu biblioteki.

## PCM z niezależnym ASAP

Giana porównano po 5 s przy 48 kHz, osobno dla zapisów jednoczesnych
i rozłożonych. Obie wersje Sauti miały domyślny początek natywnego
renderera, bez diagnostycznego INIT, dopasowania fazy lub polaryzacji.
Oba przebiegi porównują jeden kanał, bez błędów; PCM zmienia się po
poprawce. Delta korelacji obwiedni wynosi −0,000317857 dla jednoczesnych
zapisów i −0,00000976403 dla rozłożonych, bez zmiany przekraczającej 0,01.
Nie zaliczono ogólnej poprawy brzmienia ani niezależnego PCM całego TIME.
Uzasadnieniem poprawki pozostaje dokładny model cyfrowy przy tych samych
zapisach. Logi i raporty `pcm-ab-{default,timed}.{log,json}`.

Dodatkowy test publicznego SDK przez całe deklarowane TIME Giana
97551 ms / 780408 ramek przy 8 kHz przeszedł w O2 bez sanitizerów:
porównuje istniejące ścieżki default/jawna linia/auto, porcje 37/4096,
tagi, reset, seek w obie strony i do końca, odrzucony seek bez utraty
pozycji oraz późny odczyt z checkpointem. To 780408 ramek pierwszego
przebiegu na każdej z trzech ścieżek, nie niezależny wzorzec PCM ani dowód
naturalnego końca. Kompilację i komendę odtwarzają
`public-recovery-build.txt` i `public-giana.log`; kod wyjścia 0 jest w
`public-giana-exit.txt`. Pełne bramki rodzin pozostają osobnym odbiorem.

## Kolejna osobna granica

W Cantaloopatari zapis AUDCTL $28→$00 w zegarze 711360 zastaje na chipie 1
liczniki 1/2052 i fazy 27/34. Pierwsza różnica dotyczy surowego kanału 3
na tym samym zegarze; nie jest to błąd filtra. Sonda zachowuje stan przed
zapisem i oba chipy w `frontier-cantaloop.log`. Ta granica nie jest
częścią bieżącej poprawki ani zaliczeniem kolejnego pliku.

Osobny prototyp zachowujący niski borrow przy najbliższym wolnym impulsie
przeszedł po 5 s Cantaloopatari i Code Name Chips Challenge w domyślnym
harmonogramie, przy kontrolowanym Init cyfrowej sondy. Nie jest kodem
biblioteki. Szeroki sweep 229824 konfiguracji zmniejszył liczbę błędnych
1541→1493, naprawił 48 bez nowych błędnych przypadków i kategorii;
pozostałe nadal nie przechodzą strict. Źródło `frontier-wrap-prototype.c`,
wyniki `frontier-wrap-results.json` i `frontier-wrap-comparison.json`
pozostają oddzielone od odbioru filtra.


## Odbiór końcowy

Zakończono ponowne porównanie wszystkich 3874 okien RMT: 3867 zgodnych,
7 niezgodnych wobec poprzednich 3865 / 9. Naprawiono oba harmonogramy
Giana, bez nowych niezgodnych przypadków i kategorii sygnałów. Sprawdzono
identyczne źródła, wejścia, parametry i liczby zapisów rejestrów w każdym
przebiegu. Połączony Dimos pozostaje osobno niedostępny; kod korpusu
nadal wynosi 1. Pełne bramki RMT, SAP, LZSS POKEY, VGM POKEY oraz
MPT/MPD/MD1/MD2 przeszły ASan/UBSan/LeakSanitizer, MPT osobno NASM/portable.
Nowy samowystarczalny test i końcowy skrypt bramki zegara przeszły osobno,
przy niezmienionym rdzeniu. Sonda STIMER jest opcjonalną częścią bramki
zegara po udostępnieniu przypiętego zewnętrznego źródła.

Artefakty: `build/pokey-fast-filter-audit/`: zamrożony stary rdzeń,
`candidate-{1,2}-pokey.c`, `stimer-*.log`, `split-comparison-2.json`,
`focused-candidate-2.log`, `stimer-reference-sanitized-final.log`,
`fast-filter-goldens*.txt`, `fast-filter-unit-*.log`,
`fast-filter-reference-final.log`, `final-source-snapshot.json`, `corpus/` i logi rodzin. Muzyka i obcy rdzeń pozostają poza repozytorium.
Cały cel pozostaje aktywny; szczególnie niezależna zgodność brzmienia,
pozostałe granice POKEY i ograniczenia pozostałych rodzin.

Manifest zakończonego etapu: `build/pokey-fast-filter-audit/accepted-evidence.json`,
SHA-256 `73d078b9b88ae1911418d23834e0c5bbf0d74f4df76c2834bdf04945430ef547`.
Nie obejmuje zaliczenia osobnego prototypu niskiego borrow ani analogowego PCM.
