# POKEY — końcowy niski borrow przy najbliższym wolnym impulsie

Stan: 2026-12-19, **odbiór poprawki zakończony**, baza `a7891a06`.
Nie oznacza to ukończenia całego POKEY ani celu pięciu rodzin.

## Ujawniona granica

Cantaloopatari: AUDCTL $28→$00 w zegarze 711360, chip 1, liczniki
1/2052 i fazy 27/34. Surowe niskie wyjście ma zdarzenie za jeden zegar,
a najbliższy wolny impuls zbiega się z nim. Stara ścieżka przeładowywała
timery z AUDF zamiast zachować zawinięty niski licznik i wysoki bajt.

Poprawka rozszerza istniejącą ścieżkę końcowego borrow o tę granicę:
niski licznik zaczyna od 254 (nadchodzący impuls zużywa jeden krok),
wysoki zachowuje swoją fazę i nie liczy tego samego impulsu. Istniejące
`deferred_join_event` zachowuje zdarzenie wyjścia. Bez nowych pól stanu,
alokacji, ABI, profilu początku SDK i miksera. To propagacja zdarzeń
w istniejącym C; brak nowego jądra obliczeniowego do napisania w NASM.

Pierwszy prototyp obejmował także jednoczesną zmianę wolnego dzielnika.
Osobna kontrola ujawniła tam 185 nowych błędnych przypadków i 434 nowe
kategorie sygnałów. Odrzucono ten wariant. Nowa ścieżka distance=1 działa
przy niezmienionym dzielniku; wcześniejsze distance>7 zachowuje reguły.
Przy zmianie dzielnika nowy wariant daje identyczne logi jak stary rdzeń.
To nierozwiązana granica do dalszej pracy, nie zaliczenie wszystkich
przełączeń AUDCTL.

## Dowody zakończone

Szeroki sweep poprzedniego etapu obejmował 229824 konfiguracje. Prototyp
naprawił 48, bez nowych błędnych przypadków i kategorii; wynik 1541→1493
niezgodnych. Sweep nie zmienia dzielnika w zapisie rozłączającym parę;
końcowy dodatkowy warunek nie zmienia tej ścieżki.

Dodatkowa próba skanuje wyłącznie stany osiągalne przez zapisy i zegary:
obie pary/dzielniki, osiem dystorsji, osiem niskich AUDF
0/1/7/31/127/140/200/255 i sześć wysokich 0/1/7/47/143/255. Każda konfiguracja
ma 30000 zegarów prefiksu. Wybór granicy **obserwuje natywny predykat**
(końcowy niski licznik i fazę nadchodzącego impulsu), lecz nie wstrzykuje
stanu ani nie bierze wartości oczekiwanych z Sauti. Oryginalny C012294
dostaje te same zapisy; zestaw wybranych wejść przed/po jest identyczny.
Dla każdego trafienia sprawdza brak mutacji AUDF, mutację obu AUDF i tylko
wysokiego AUDF, po 1200 dalszych zegarów. Porównuje raw/filter/poziom
cyfrowy i wybrane IRQST, nie każdą krawędź fizycznego IRQ.

| Wynik | Przed | Po |
| --- | ---: | ---: |
| Wybrane przełączenia | 13056 | 13056 |
| Zegary skanowania | 46080000 | 46080000 |
| Dalsze zegary przełączeń | 15667200 | 15667200 |
| Niezgodny prefiks | 0 | 0 |
| Niezgodne przełączenie | 11387 | 0 |
| Nowe błędne przypadki / kategorie | — | 0 / 0 |

Analogiczna kontrola jednoczesnej zmiany dzielnika ma 13056 przełączeń,
46080000 zegarów skanowania i 15667200 po przełączeniach. Nowy wariant
ma log **byte-for-byte identyczny** ze starym: 12012 przypadków nadal
niezgodnych, żadnego nowego. Nie zaliczono ich poprawności. Logi
pierwszego odrzuconego prototypu pozostają osobno.

96 zamrożonych profili obejmuje wszystkie kombinacje para/dzielnik/
dystorsja/rodzaj mutacji AUDF. Wartości oczekiwane pochodzą wyłącznie
z C012294. Test PAL/NTSC ma 192 przebiegi i 1722176 zegarów z prefiksami.
Prototyp przechodzi wszystkie; skompilowany stary rdzeń odpada w pierwszym.
Nie zmieniono wcześniejszych złotych wartości.

## PCM i publiczne SDK

A/B z oryginalnym ASAP obejmuje Cantaloopatari i Code Name Chips Challenge,
po 5 s przy 48 kHz, osobno dla zapisów jednoczesnych i rozłożonych.
Każdy przebieg porównuje cztery kanały bez błędów. W obu harmonogramach
PCM przed/po jest **identyczny** dla wszystkich kanałów, delta obwiedni 0.
Użyto domyślnego początku natywnego renderera, bez kontrolowanego Init64/
STIMER, dopasowania fazy lub polaryzacji. Nie zaliczono ogólnej poprawy
brzmienia względem ASAP ani niezależnego PCM pełnych TIME. Uzasadnieniem
poprawki pozostaje dokładne porównanie cyfrowe przy identycznych zapisach.
Raporty `pcm-ab-{default,timed}.json` zachowują metryki niezależnego wzorca.

Dodatkowe próby publicznego SDK przez pełne deklarowane TIME obu modułów
przeszły w O2 bez sanitizerów: Cantaloopatari 95124 ms / 760992 ramki
i Code Name Chips Challenge 154028 ms / 1232224 ramki przy 8 kHz, oba
stereo. Razem 1993216 ramek pierwszego przebiegu na każdej z trzech ścieżek
(default/jawna linia/auto). Sprawdzono PCM przy porcjach 37/4096, tagi,
reset, seek w obie strony i do końca, odrzucony seek bez utraty pozycji,
późny odczyt z checkpointami i EOF jawnej długości. Nie jest to niezależny
wzorzec PCM ani dowód naturalnego końca. `public-real/report.json` wiąże
hash sondy i muzyki, osobne logi oraz kody wyjścia 0.

## Kolejna osobna granica

W Sadeness (timed) zapis AUDCTL $01→$40 w zegarze 4268253 jednocześnie
zmienia wolny dzielnik i wybiera szybki zegar niezależnego kanału 1.
Stara odległość do wolnego impulsu wynosi 101 zegarów, nowa 4. Wybranie
nowej odległości traktuje nowy impuls jak już rozpoczęty i skraca pierwszy
szybki okres o zegar; pierwsza różnica jest w 4268369.

Osobny prototyp zawsze bierze poprzedni dzielnik przy tym konkretnym
slow→fast zapisie. W pięciosekundowym oknie przesuwa pierwszą różnicę
na 8749824; pozostaje 97 niezgodnych zegarów wyjścia i poziomu. **Nie
przechodzi całego okna** i nie jest kodem biblioteki ani wynikiem zaliczonym.
Wcześniejszy stan miał 1198553 różne zegary surowego wyjścia i 457155 poziomu.
Źródło `frontier-divider-prototype.c`, binarium `frontier-divider-probe`,
log `frontier-divider-sadeness.log`; osobno od bieżącego odbioru.

## Odbiór końcowy i odtwarzanie

Zakończono pełne 3874 okna RMT: 3870 zgodnych / 4 niezgodne wobec
poprzednich 3867 / 7. Naprawiono Cantaloopatari (default), Code Name Chips
Challenge (default) i Slob ur ass on mi shiti di (timed), wszystkie wejście 0.
Nie ma nowych niezgodnych przypadków ani kategorii sygnałów; sprawdzono
identyczne źródła, wejścia, parametry i liczby zapisów rejestrów w każdej
próbie. Połączony Dimos pozostaje osobno niedostępny, kod korpusu nadal 1.
Pełne bramki RMT, SAP, LZSS POKEY, VGM POKEY i MPT/MPD/MD1/MD2 przeszły
ASan/UBSan/LeakSanitizer, MPT osobno NASM/portable.

Pozostałe cztery okna (wejście 0) to Quite a sad song (default), Yo Falcons
(timed), Sadeness (timed) i Im sure (timed). Nie uznano ich za zgodne.
Referencja wybranych profili, test PAL/NTSC i ponowne generowanie złotych
wartości przeszły ASan/UBSan/LeakSanitizer; wartości są identyczne. Dwa wcześniejsze pięciosekundowe porównania
Cantaloopatari i Code Name Chips Challenge przechodzą cyfrowo;
nie są niezależnym PCM, pełnymi TIME ani odbiorem publicznego seek/reset.

Testy: `tests/test_atari8_pokey_wrap_edge.c`,
`tests/atari8_pokey_wrap_edge_cases.h`,
`tests/probe_atari8_pokey_wrap_edge_reference.c --regression/--golden`.
Test samowystarczalny dołączono do obowiązkowej bramki zegara; zewnętrzna
referencja jest opcjonalna. Źródło przypina
`tests/atari8_pokey_reference_sources.json`. Żaden obcy kod ani muzyka
nie trafia do repozytorium.

Artefakty są w `build/pokey-wrap-edge-audit/`: zamrożony stary rdzeń,
prototypy, `reachable*.log`, `reachable-comparison.json`, `divider*.log`,
`divider-comparison.json`, `goldens*.txt`, `unit-*.log`, `corpus/`
i logi rodzin. Cały cel pozostaje aktywny: błędy zmiany dzielnika,
pozostałe okna RMT, niezależne brzmienie i ograniczenia pozostałych rodzin.

Manifest zakończonego etapu: `build/pokey-wrap-edge-audit/accepted-evidence.json`,
SHA-256 `bcb5dcd0d7639e26483f5789033966ef15a8eed1f3397a026f85c2d87913003d`.
Nie zalicza eksploracyjnego prototypu dzielnika ani niezależnego brzmienia.
