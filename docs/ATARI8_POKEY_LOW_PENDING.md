# POKEY — niski borrow w toku przy najbliższym wolnym impulsie

Stan: 2026-12-19, baza `a7b34bf0`.
<span style="color: #006A4E;">Odbiór tego etapu zakończony: wszystkie
3874 okna cyfrowe i pełne bramki pięciu rodzin przeszły. Cały cel nadal
pozostaje otwarty.</span>

## Ujawniona granica

Quite a sad song: AUDCTL $28→$00 na chipie 1 w zegarze 8180640 ma
liczniki 2/1797 i fazy 27/34. Niskie zdarzenie już trwa, ale ścieżka
jego zachowania wykluczała najbliższy wolny impuls (distance=1).
Restart tracił to zdarzenie i pozostałe odliczanie wysokiego bajtu.

Rdzeń zachowuje niski borrow z 2..4 zegarami do wyjścia także
na granicy distance=1, jeśli wolny dzielnik się nie zmienia. Wysoki bajt
jest rozdzielany z agregatu, a impuls starego routingu nie może go
zmniejszyć drugi raz. Istniejące `fast_borrow` nadal pobiera AUDF na
przedostatnim zegarze przed niskim wyjściem. Jednoczesna zmiana dzielnika
zachowuje poprzednią ścieżkę; nie uznano jej za rozwiązaną.

Bez nowych pól stanu, alokacji, ABI, profilu początku SDK i miksera.
Jest to propagacja zdarzeń w istniejącym C; brak nowego jądra obliczeniowego
lub mechanicznej konwersji C do NASM.

## Dowody zakończone

Pełny sweep 229824 konfiguracji split/clock ma zgodne prefiksy; po
przełączeniu porównuje 275788800 zegarów. Wynik zmienia się 1493→1411
niezgodnych przypadków: 82 naprawione, zero nowych błędnych przypadków
i kategorii sygnałów. Macierz nadal **nie przechodzi strict**.

Osobna próba skanuje wyłącznie stany osiągalne przez zapisy i zegary:
obie pary/dzielniki, osiem dystorsji, osiem niskich AUDF
0/1/7/31/127/140/200/255 i sześć wysokich 0/1/7/47/143/255. Każda konfiguracja
ma 30000 zegarów prefiksu. Wybór granicy **obserwuje natywny predykat**
(licznik niski 2..4, spójny agregat pary i fazę nadchodzącego impulsu),
lecz nie wstrzykuje stanu i nie bierze wartości oczekiwanych z Sauti.
C012294 dostaje identyczne zapisy. Zestaw wybranych wejść przed/po jest
identyczny. Dla każdej granicy sprawdza brak mutacji AUDF, mutację obu AUDF
i tylko wysokiego AUDF, po 1200 dalszych zegarów.

| Wynik | Przed | Po zmianie |
| --- | ---: | ---: |
| Wybrane przełączenia | 51072 | 51072 |
| Zegary skanowania | 46080000 | 46080000 |
| Zegary po przełączeniach | 61286400 | 61286400 |
| Niezgodny prefiks | 0 | 0 |
| Niezgodny przypadek | 43732 | 0 |
| Nowe błędne przypadki / kategorie | — | 0 / 0 |

Porównanie obejmuje raw/filter/poziom cyfrowy i wybrane IRQST, nie każdą
krawędź fizycznego IRQ ani analogowy PCM. Ten skan nie jest pełnym
iloczynem wszystkich zapisów AUDCTL, STIMER i podwójnych przełączeń.

96 zamrożonych profili obejmuje wszystkie kombinacje para/dzielnik/
dystorsja/rodzaj mutacji AUDF. Wartości oczekiwane pochodzą wyłącznie
z C012294. Test PAL/NTSC ma 192 przebiegi i 1028840 zegarów z prefiksami.
Rdzeń po zmianie przechodzi wszystkie; skompilowany stary rdzeń odpada w pierwszym.
Test i referencja przeszły ASan/UBSan/LeakSanitizer, ponowne generowanie
wyłącznie z C012294 daje identyczne wartości. Nie zmieniono wcześniejszych
wzorców.

## PCM i publiczne SDK

A/B z oryginalnym ASAP obejmuje Quite a sad song, Yo Falcons i Im sure,
po 5 s przy 48 kHz, osobno dla zapisów jednoczesnych i rozłożonych.
Każdy przebieg porównuje sześć kanałów bez błędów. W obu harmonogramach
PCM przed/po jest identyczny, delta korelacji obwiedni 0. Użyto domyślnego
początku natywnego renderera, bez kontrolowanego Init64/STIMER,
dopasowania fazy lub polaryzacji. Nie zaliczono ogólnej poprawy brzmienia
względem ASAP ani niezależnego PCM pełnych TIME. Uzasadnieniem poprawki
pozostaje porównanie cyfrowe przy identycznych zapisach. Metryki są w
`pcm-ab-{default,timed}.json`.

Dodatkowe próby publicznego SDK przeszły dla trzech pełnych deklarowanych
TIME przy 8 kHz, stereo: Quite a sad song 88346 ms / 706768 ramek,
Yo Falcons 82951 ms / 663608 ramek, Im sure 98995 ms / 791960 ramek.
Każdy moduł sprawdzono osobno w simultaneous i staggered, przez
ścieżki default/jawna linia/auto, z chunking/reset/seek/checkpointami/
odrzuconym seek i EOF jawnej długości. Nie jest to niezależny wzorzec
PCM ani dowód naturalnego końca. Sześć konfiguracji daje łącznie
4324672 ramki pierwszego przebiegu na każdą z trzech ścieżek SDK.
Proces zakończył się kodem 0; wynik jest w `public-real/report.json`.

## Rzeczywiste RMT i regresje rodzin

Osobne ponowienie trzech wcześniej niezgodnych okien (do 5 s, skracanych
do TIME) przechodzi cyfrowo dla Quite a sad song (default), Yo Falcons
(timed) i Im sure (timed), wszystkie wejście 0. To porównanie niezależnego
modelu chipa na rzeczywistych natywnych zapisach po rejestrowym Init64/
STIMER, nie niezależny player RMT ani analogowy PCM, całe TIME lub
publiczny seek/reset. Nie uznano całego celu za ukończony.

Pełne ponowienie obejmuje 3874/3874 zgodnych okien, wcześniej 3871/3874.
Weryfikator potwierdza identyczne moduły, mapy wejść, długości, zegary,
harmonogramy i liczby zapisów oraz zero nowych błędnych przypadków
lub kategorii sygnałów. Naprawiono dokładnie trzy powyższe okna.
Połączony Dimos pozostaje osobno niedostępny; zbiorczy proces zwraca
przez niego kod 1. Nie ukryto tego wyniku ani nie dodano błędnego
wejścia Koza. Raport porównania ma kod 0.

Pełne bramki RMT, SAP, LZSS POKEY, VGM POKEY oraz MPT/MPD/MD1/MD2
przeszły ASan/UBSan/LeakSanitizer, ostatnia rodzina osobno NASM/portable.
Zakończenie procesów potwierdzono; nie oparto odbioru na samym ostatnim
wierszu logu. Niezależne brzmienie i wcześniejsze ograniczenia pozostają
otwarte.

Testy: `tests/test_atari8_pokey_low_pending.c`,
`tests/atari8_pokey_low_pending_cases.h`,
`tests/probe_atari8_pokey_low_pending_reference.c --regression/--golden`.
Test samowystarczalny dołączono do obowiązkowej bramki zegara; zewnętrzna
referencja jest opcjonalna. Źródło przypina
`tests/atari8_pokey_reference_sources.json`. Żaden obcy kod ani muzyka
nie trafia do repozytorium.

Artefakty: `build/pokey-low-pending-audit/`, w szczególności
`split-{before,candidate}.log`, `split-comparison.json`,
`reachable-comparison.json`, `remaining/report.json`, `goldens*.txt`,
`unit-*.log`, `corpus/` i logi rodzin. Pełne źródła i logi osiągalnego
skanu są dodatkowo zamrożone w `build/pokey-fast-divider-audit/`
(`frontier-matrix-*.log`, `frontier-matrix-evidence.json`).


Manifest odbioru: `build/pokey-low-pending-audit/accepted-evidence.json`,
SHA-256 `76c7a27f2de51f13b81a5400df74ad0598a34534bf54220b0c4b11310b304a4f`.
Przypina 162 wejścia źródłowe i 7821 artefaktów, w tym pełne logi korpusu,
referencję, binaria sond, wcześniejszy skan osiągalnych stanów i kody
zakończenia. Źródła i skrypty pozostały niezmienione przez cały odbiór.
