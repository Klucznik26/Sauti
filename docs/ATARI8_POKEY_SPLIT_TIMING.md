# POKEY: rozłączanie pary przy zmianie dzielnika

## Odbiór v48 — 2026-12-20

Zachowano terminy próbek filtrów przy rozłączeniu szybkiej pary oraz
informację, że próbka została już pobrana lub anulowana. Zmiana routingu
nie pobiera jej drugi raz po resecie fali. Zatwierdzony wysoki borrow
przeżywa ponowne łączenie także przy aktywnym STIMER.

Bezczasowe odwrócenie zapisu łączenia używa istniejącej migawki stanu,
również przy przeplatanych zapisach filtrów. Świeży STIMER pozostaje
częścią tej migawki, a strob między zapisami jest odtwarzany po przywróceniu
reprezentacji licznika. Rzeczywisty zegar nadal unieważnia możliwość
cofnięcia zapisu. Nie dodano pól, alokacji, publicznego ABI ani interfejsu
asemblera. Prywatny nagłówek pozostaje identyczny z v39.

| Bramka v48 | Wynik |
| --- | --- |
| Pięć rodzin, MPT NASM | pełny ASan/UBSan, kod 0 |
| MPT portable | osobny pełny ASan/UBSan, kod 0 |
| Niezależny zegar | C012294, STIMER, rozszerzone powroty i długie ogony, ASan/UBSan, kod 0 |
| Rzeczywiste RMT po kontrolowanym Init | 3874/3874 dostępnych okien; jeden znany niedostępny wzorzec, zbiorczy kod 1 |
| Składowe Dimos | 6/6 okien, hash sondy zgodny z korpusem |
| Rzeczywiste RMT PCM | 16 wariantów identycznych bajtowo z v39 |
| Rzeczywiste SAP-D | cztery pełne okna, osiem przebiegów SDK/push, 7815760 ramek na wersję; PCM v39/v48 identyczny |
| Dalsze zapisy/routing/STIMER | 168480 sekwencji, zero rozbieżności |
| Rozłączenie przy zachowaniu szybkiego zegara | 229824 sekwencje: 588 → 0 rozbieżności |
| Ponowne łączenie i filtry | 2543616 profili: 737392 → 0 rozbieżności względem v39 |

Nowe stałe regresje obejmują PAL/NTSC, obie pary, zwykłe wykonanie
i IRQEN ACK. Fingerprinty pochodzą wyłącznie z zewnętrznego C012294;
bramka niezależna porównuje także sygnały krok po kroku.

| Regresja | Profile | Zegary wraz ze współdzielonymi prefiksami |
| --- | ---: | ---: |
| Próbki po rozłączeniu | 2352 | 13086312 |
| Historia włączania filtrów | 2543616 | 164481904 |
| Bezczasowe zapisy łączenia | 70656 | 158037728 |
| Przeplatane filtry | 49152 | 152609632 |
| STIMER przed i między zapisami | 98304 | 304808800 |
| Ponowne łączenie po zegarze | 184320 | 590575296 |

Dłuższe regresje mają co najmniej dwa pełne okresy najdłuższego timera.
Historia filtrów używa krótszych ogonów i stanów rozwidlanych wyłącznie
po legalnych prefiksach zapisów. Kontrole negatywne wykrywają wcześniejsze
warianty. Rozszerzony test v47 ujawnił osobny błąd wysokiego filtra;
zachowano jego niepowodzenie i powtórzono dokładnie ten sam test na v48,
bez zmiany danych ani skracania ogona. Szczegóły opisuje
[audyt ponownego łączenia](ATARI8_POKEY_RELINK_AUDIT.md).

Zestaw odebrano na zamrożonej migawce z 18 nakładkami względem
`d78a6e80`. Poprawka końca track0 jest osobnym etapem MPT; złożenie
obu zmian przeszło pełną rodzinę MPT NASM/portable oraz pełne PSH4_2
PAL/NTSC. Równoległe zmiany AAC/Opus nie dotyczą źródeł tych dekoderów.

LSan wyłączono. RMT cyfrowe nadal używa jawnego Init64/STIMER4 i krótkich
okien, a SDK/push SAP ma wspólny renderer. Nie zaliczono niezależnego
analogowego PCM, pełnych TIME całego nowego korpusu MD1/MD2 ani całego celu.
Dodatkowy rzeczywisty [VGM/VGZ na v48](ATARI8_VGM_REAL_CORPUS.md) przeszedł
pełne 42 konfiguracje; [osobny odbiór sześciu wejść LZSS](ATARI8_LZSS_V48_CORPUS.md)
również zakończono: 96 strumieni i 240 przebiegów adapterów na rdzeń.
Model C012294 nie rozstrzyga wszystkich sprzętowych
chwil próbkowania filtrów i analogowego toru POKEY.

Dowody w `build/pokey-followup-recovery-audit/`:
`final-v48-accepted.json`, `v48-snapshot.json`, `final-v48-*-exit.json`,
`v48-family-verified.json`, `v48-portable-verified.json`,
`v48-rmt-verified.json` i `real-pcm-comparison-v48.json`.
Rzeczywiste SAP: `build/sap-v48-real-audit/verified-evidence.json`.

## Odbiór v39 — 2026-12-20

Przejście na szybką parę zachowuje także zakończony borrow wysokiego
timera. Jego dostarczenie przeżywa STIMER i powrót do wolnej połączonej
pary. Osobno zachowano fazę surowego niskiego licznika, gdy stary wolny
borrow kończy się już na szybkim zegarze: brakujące impulsy wynikają
z rzeczywistej odległości do starego zdarzenia i są uwzględniane przy
zawinięciu, a nie jako stała korekta wszystkich liczników.

Dwa prywatne bajty mieszczą się w dotychczasowym wyrównaniu struktury:
rozmiar pozostaje 508 bajtów, prefiks undo 245 przy pojemności 256.
Zmieniają się prywatne offsety; źródło i nagłówek wymagają wspólnej
przebudowy. Publiczne ABI, alokacje i domyślny start SDK są bez zmian.
To poprawki kolejności zdarzeń; nie dodano nowego jądra DSP.

Nowe stałe regresje sprawdzają 2304 profile resetu połączonej pary
(1396340544 zegary) oraz 1728 profili fazy zawinięcia (4734144 zegary).
Obejmują PAL/NTSC, zwykłe wykonanie i okresowe potwierdzanie IRQEN oraz
dwa pełne najdłuższe okresy timera. Przeszły porównania per-clock
z C012294, fingerprinty wyłącznie zewnętrznego modelu oraz ASan/UBSan.
Kontrole negatywne odrzucają odpowiednio v34 i v38.

| Bramka v39 | Wynik |
| --- | --- |
| Pięć rodzin, MPT NASM x86-64 | pełny ASan/UBSan, kod 0 |
| MPT portable | osobny pełny ASan/UBSan, kod 0 |
| Niezależny zegar | STIMER reference i długie powroty, kod 0 |
| Rzeczywiste RMT po kontrolowanym Init | 3874/3874 dostępnych okien; jeden znany niedostępny wzorzec, zbiorczy kod 1 |
| Składowe Dimos | 6/6 okien, hash sondy zgodny z korpusem |
| Rzeczywisty PCM czterech RMT | 16 wariantów identycznych z v34 |
| Dalsze zapisy/routing/STIMER | 168480 sekwencji: 1008 → 0 rozbieżności, zero nowych |
| Rozłączenie przy zachowaniu szybkiego zegara | 229824 sekwencje: nadal 588 rozbieżności; wynik diagnostyczny, nie zaliczona bramka |

LSan wyłączono. Korpus cyfrowy zachowuje jawny Init64/STIMER4 i krótkie
okna; nie dowodzi pełnych TIME ani niezależnego analogowego PCM.
Rekonstrukcję szerokiej macierzy sprawdzono względem całego historycznego
wyniku v34 z uwzględnieniem zamienionej numeracji masek IRQ/level
i numeracji pierwszego zegara od zera zamiast od jednego.

Dowody: `build/pokey-followup-recovery-audit/v39-snapshot.json`,
`final-v39-accepted.json`, `final-v39-*-exit.json`,
`real-pcm-comparison-v39.json`, `dimos-components-v39/report.json`
i `reconstruction-validation.json`. Przyjęto dziewięć nakładek względem
`912c66fc`; późniejsza poprawka budżetu sondy MD1 jest osobnym etapem.
Roboczy v41 poprawiający filtry nie należy do tego odbioru.
Pełny cel pięciu rodzin pozostaje otwarty.

## Odbiór v34 — 2026-12-20

Przy powrocie z wolnego zegara do szybkiej pary zakończony już borrow
niskiego timera zachowuje oczekującą zmianę fali przez STIMER. Jeżeli
zachowane zdarzenie i rzeczywisty wolny impuls opisują ten sam borrow,
wyjście zmienia się tylko raz. Poprawka korzysta z istniejącego stanu;
nie zmienia publicznego ABI, jego układu, alokacji, miksera ani startu SDK.
Nie wymaga nowego jądra DSP ani przepisywania działającego C na asembler.

Stała regresja obejmuje 1476 profili wejściowych, plain/IRQEN ACK oraz
PAL/NTSC: 5904 przebiegi i 296623776 zegarów z prefiksami, bez osobnego
Init64. Ogon obejmuje osiem zegarów resetu i dwa pełne najdłuższe okresy
nowego timera. Przeszło porównanie per-clock z zewnętrznym C012294 oraz
niezależne fingerprinty i ASan/UBSan; kontrola negatywna odrzuca v32.
Wzorce nie pochodzą z Sauti. Szeroki STIMER ma po 328320 przypadków
na kierunek i 336199680 zegarów, bez różnic raw/filter/wybranych IRQ.

| Bramka v34 | Wynik |
| --- | --- |
| Pięć rodzin, MPT NASM x86-64 | pełny przebieg ASan/UBSan, kod 0 |
| MPT portable | osobny pełny przebieg ASan/UBSan, kod 0 |
| Niezależny zegar | STIMER reference i długie powroty, kod 0 |
| Rzeczywiste RMT po kontrolowanym Init | 3874/3874 dostępnych okien; jeden znany niedostępny wzorzec, zbiorczy kod 1 |
| Trzy składowe Dimos | 6/6 okien, ten sam hash sondy co główny korpus |
| Cztery rzeczywiste mono/stereo RMT | 16 wariantów po 48000 ramek, PCM identyczne z v32 |
| Dalsze zapisy/routing/STIMER | 168480 sekwencji: 2484 → 1008 niezgodnych; 1476 poprawionych, zero nowych przypadków/kategorii |

LSan wyłączono. Pozostaje również 588 niezgodnych prób roboczej macierzy
rozłączenia z zachowaniem szybkiego zegara. Wyniki cyfrowego korpusu nadal
obejmują jawny Init64/STIMER4 i krótkie okna do 5 s; nie potwierdzają
pełnych TIME, domyślnego startu SDK ani niezależnego analogowego PCM.
Odebrano zamrożoną migawkę 242 plików, z pięcioma nakładkami względem
`da13db4f`. Zachowano wcześniejsze regresje i oddzielną diagnozę widma.

Dowody w `build/pokey-origin-return-audit/`: `final-v34-accepted.json`,
`v34-snapshot.json`, `report-v34.json`, `final-v34-*-exit.json`,
`final-v34-corpus/report.json`, `dimos-components-v34/report.json`,
`real-pcm-comparison-v34.json` i `followup-stimer-v34/`.
Pełny cel pięciu rodzin pozostaje otwarty. Poniżej historyczny odbiór v32.

## Odbiór v32 — 2026-12-20

Wariant zachowuje rzeczywistą kolejkę impulsów przy rozłączeniu szybkiej
pary na dwa wolne timery, również bez zmiany dzielnika. Niski licznik
zawija się z właściwą fazą; stare dostarczenie nakładające się na jego
przeładowanie nie pomniejsza świeżego stanu. Wysoki filtr zachowuje
pierwotny termin próbki także przy niezmienionym dzielniku. Oczekujący
niski borrow kończy się również przy nominalnym zboczu nowego dzielnika,
które faktycznie zostało pominięte przez selektor. Wysoki timer nie
zachowuje wtedy kredytu maskowania dla nieistniejącego dostarczenia.

Nie zmieniono publicznego ABI, układu stanu, alokacji, miksera ani
początku SDK. To logika zdarzeń rejestrowych, bez nowego jądra DSP.
Odebrano dokładną migawkę 239 plików i 14 nakładek bazy `d0dcfa4d`;
przeniesiono tylko różnice względem odebranego v26. Oddzielny etap
diagnozy PCM `91d994f8` pozostaje zachowany.

| Nowa stała regresja v32 | Przebiegi PAL/NTSC | Zegary z prefiksami |
| --- | ---: | ---: |
| Zawinięcie niskiego bajtu i impulsy selektora | 2204 | 68781724 |
| Zachowany wysoki filtr przy rozłączeniu | 1092 | 37348724 |
| Kredyt maskowania wysokiego timera | 616 | 17883112 |
| Razem | 3912 | 124013560 |

Każde wejście ma zwykły przebieg i okresowe kasowanie/ponowne włączenie
IRQEN. Stany powstają tylko przez zapisy i zegary. Wzorce generuje wyłącznie
zewnętrzny C012294; przeszły porównania per-clock, niezależne fingerprinty
oraz ASan/UBSan. Wstępny Init64 jest wykonywany oddzielnie. Kontrole
negatywne odrzucają v27 dla długiego zawinięcia, v28 dla wysokiego filtra
i v31 dla kredytu maskowania. Zachowano też wcześniejsze 4456 prób selektora
oraz wszystkie regresje v24 i starsze.

| Bramka v32 | Wynik |
| --- | --- |
| Pięć rodzin, MPT NASM x86-64 | pełny przebieg, ASan/UBSan, kod 0 |
| MPT portable | osobny pełny przebieg, ASan/UBSan, kod 0 |
| Niezależny zegar | STIMER reference i długie powroty, ASan/UBSan, kod 0 |
| Rzeczywiste RMT po kontrolowanym Init | 3874/3874 dostępnych okien zgodnych; jeden znany niedostępny wzorzec, zbiorczy kod 1 |
| Trzy składowe Dimos | dodatkowe 6/6 okien cyfrowych; ten sam hash sondy co główny korpus |
| Cztery rzeczywiste mono/stereo RMT | 16 wariantów po 48000 ramek, identyczne PCM z v26/v24/v14 |

LSan był wyłączony. Profil kontrolowanego Init64/STIMER4, oba harmonogramy,
PAL i okna do 5 s przycięte do TIME mają te same ograniczenia co poprzednio:
nie zaliczają domyślnego początku SDK, niezależnego trackera, pełnych TIME
ani analogowego brzmienia.

| Szersza macierz O2 | v26 | v32 |
| --- | ---: | ---: |
| Szybka para → niezależne wolne, zmiana dzielnika: 229824 przypadki | 531 niezgodnych | 0 |
| Szybka para → niezależne wolne, ten sam dzielnik: 229824 przypadki | 447 niezgodnych | 0 |
| Dalsze zapisy/routing/STIMER: 168480 sekwencji | 2484 niezgodne | 2484; te same maski |
| Długie ogony: 4224 próby PAL, 159634112 zegarów po zmianie | 0 | 0 |

Zero w dwóch pierwszych macierzach dotyczy dokładnie rozłączenia
fast→slow. Dodatkowa robocza macierz rozłączeń z zachowaniem szybkiego
niskiego zegara ma 588 niezgodnych na 229824 przypadki. Nie zaliczono
więc wszystkich możliwych rozłączeń ani całego POKEY. Ta macierz jest
osobną diagnozą, nie zieloną bramką; jej tryb diagnostyczny zwraca 0
również przy wykazanych różnicach.

Dowody: `final-v32-accepted.json`, `v32-snapshot.json`,
`v32-worktree-transfer.json`, `final-v32-{family,clock,mpt-portable}.log`,
`*-exit.json`, `final-v32-corpus/report.json`, `dimos-components-v32/report.json`,
`real-pcm-comparison-v32.json`, `report-v32.json`, `fast-unjoin-v32.log`.
Znaczenie różnic rzeczywistego PCM opisuje oddzielna
[diagnoza widma i poly4](ATARI8_RMT_PCM_SPECTRUM.md). Odbiór późniejszego v34 opisano powyżej.


Historyczny odbiór v26 zakończony 2026-12-20, baza `d0dcfa4d`. Zachowano poprawki
v24, a maskowanie przeładowań i przeniesień powiązano z rzeczywistymi
impulsami selektora zamiast pominiętych zboczy nominalnego nowego dzielnika.
Pełny cel pięciu rodzin pozostaje aktywny; nowszy odbiór v32 opisano powyżej.

## Odbiór v26

Kończący się selektor może pominąć nominalne zbocze nowego dzielnika.
Nie wolno zachować dla niego kredytu maskowania, który pochłonąłby następny
prawidłowy impuls. Przeładowanie maskuje też całe nakładające się okno
rzeczywistych dostarczeń. Przy rozłączeniu w trakcie niskiego borrow
konwersja wysokiego licznika korzysta z kolejki selektora.
Nie zmieniono ABI, układu stanu ani alokacji; domyślny profil SDK pozostał
bez zmian. Jest to logika zdarzeń rejestrowych, bez nowego jądra DSP.

| Bramka v26 | Wynik |
| --- | --- |
| Pięć rodzin, MPT NASM x86-64 | pełny przebieg ASan/UBSan, kod 0 |
| MPT portable | osobny pełny przebieg ASan/UBSan, kod 0 |
| Niezależne granice zegara | STIMER reference i długie powroty, kod 0 |
| Nowa stała regresja selektora | 4456 PAL/NTSC, 141245472 zegary z prefiksami, plain/IRQEN ACK, per-clock C012294 i ASan/UBSan |
| Krótki split ze zmianą dzielnika | 229824 przypadki, 1905 → 531 niezgodnych; 1374 poprawione, bez nowych przypadków i kategorii |
| Dalsze zapisy/routing/STIMER | 168480 sekwencji, 2886 → 2484 niezgodne; 402 poprawione, bez nowych przypadków i kategorii |
| Split bez zmiany dzielnika | 229824 przypadki, 447 niezgodnych; identyczne maski i pierwsze zegary jak wcześniejsza baza |
| Rzeczywiste RMT po kontrolowanym Init | 3874/3874 dostępnych okien zgodnych; jeden znany niedostępny wzorzec, zbiorczy kod 1 |
| Trzy składowe Dimos | dodatkowe 6/6 okien cyfrowych; ten sam hash sondy co główny korpus |
| Cztery rzeczywiste mono/stereo RMT | 16 wariantów po 48000 ramek; hashe PCM identyczne z v24/v14 |

Zachowano wszystkie regresje v24, oba rozbudowane testy filtrów i 4224
długie ogony z referencją. Nowe wejścia selektora pochodzą ze statycznej
listy zapisów rejestrowych; oczekiwane hashe generuje wyłącznie przypięty
C012294. Kontrola negatywna odrzuca v25 przy indeksie 64.
Migawka v26 obejmuje 230 przypiętych plików i pięć nakładek.
Dowody: `final-v26-accepted.json`, `v26-snapshot.json`,
`v26-worktree-transfer.json`, `final-v26-{family,clock,mpt-portable}.log`,
potwierdzenia `*-exit.json`, `final-v26-corpus/report.json`,
`dimos-components-v26/report.json`, `real-pcm-comparison-v26.json`,
`report-v26.json`. LSan był wyłączony; pozostałe ograniczenia profilu
początkowego i niezależnego brzmienia opisano poniżej.

## Zmiana zachowania v24

Rozłączenie szybkiej pary i wybór wolnego zegara zachowują rozdzielone
liczniki oraz już rozpoczęte wysokie przeniesienie, także gdy jednocześnie
zmienia się dzielnik 28/114. Konwersja korzysta z rzeczywiście oczekującego
impulsu selektora. Okno przeładowania wysokiego kanału maskuje stare i nowe impulsy,
które nie powinny pomniejszyć świeżo pobranego licznika. Krótsza maska nie skraca
już wcześniej zachowanego dłuższego okna.

Gdy niski kanał kończy zawinięcie, zachowane zostają oba terminy wyjścia
oraz oryginalny termin pobrania AUDF wysokiego kanału. Zachowane wysokie
zdarzenie stosuje też dotychczasową regułę anulowania IRQ na strobe STIMER;
jego przebieg nadal może się zakończyć.

Próbka filtra wysokiego źródła przypada przed zmianą przebiegu. Zdarzenie,
które już przeszło termin próbki, nie tworzy nowej próbki po późniejszym
włączeniu filtra. Warunki dla zachowanego terminu korzystają z właściwej
jedno- lub dwuzegarowej historii włączenia. Chwilowe zapisy bez upływu
zegara nie zastępują tej historii bieżącą wartością rejestru.

Nie zmieniono publicznego ABI, układu stanu ani alokacji. To logika
sterowania zdarzeniami rejestrowymi; nie dodano nowego jądra DSP.
Domyślny reset SDK pozostaje dotychczasowy.

## Historyczny odbiór v24

Nowe fingerprinty oblicza wyłącznie zewnętrzny C012294 przypięty w
`tests/atari8_pokey_reference_sources.json`. Po wyborze profilu testy
osiągają stany timerów przez zapisy i zegary, bez wstrzykiwania liczników.
Nowe szczegółowe próby używają SKCTL=$03 i opóźnionego modelu STIMER.

| Stała regresja v24 | Zakres PAL/NTSC | Wynik |
| --- | ---: | --- |
| Długie ogony rozłączenia | 8448 przebiegów, 336977536 zegarów z prefiksami | niezależne hashe, per-clock i ASan/UBSan zgodne |
| Split i STIMER | 216 przebiegów, 276480 zegarów | niezależne hashe, per-clock i ASan/UBSan zgodne |
| Jednoczesne przełączanie filtrów | 73728 przebiegów, 240611328 zegarów, 1024 grupy fingerprintów | niezależne hashe, per-clock i ASan/UBSan zgodne |
| Historia filtra przed/po split | 115200 przebiegów, 375955200 zegarów, 1600 grup fingerprintów | niezależne hashe, per-clock i ASan/UBSan zgodne |

Łącznie nowe stałe regresje obejmują 197592 przebiegi i 953820544 zegary
z prefiksami; wstępny Init64 jest wykonywany oddzielnie. Zachowano też
wcześniejsze 2206 prób przełączania źródła/dzielnika.

| Bramka końcowego v24 | Wynik |
| --- | --- |
| RMT, SAP, LZSS POKEY, VGM POKEY, MPT/MPD/MD1/MD2 | pełny przebieg, ASan/UBSan, MPT NASM x86-64, kod 0 |
| MPT portable | osobny pełny przebieg z ASan/UBSan, kod 0 |
| Niezależne granice zegara | STIMER reference i rozszerzone powroty, ASan/UBSan, kod 0 |
| Rzeczywiste RMT po kontrolowanym Init | 3874/3874 dostępnych okien zgodnych; jeden wzorzec niedostępny, zbiorczy kod 1 |
| Trzy składowe Dimos | dodatkowe 6/6 okien cyfrowych zgodnych |
| Cztery rzeczywiste mono/stereo RMT | 4 warianty po 48000 ramek na moduł; wszystkie hashe PCM zgodne z v14 |

LeakSanitizer był wyłączony (`ASAN_OPTIONS=detect_leaks=0`); odbiór nie
potwierdza wykrywania wycieków. Stary końcowy komunikat testu MPT zawiera
napis „public family decoder pending”; nie opisuje aktualnego zakresu
bramki, która obejmuje również publiczne adaptery i host.

## Szersze macierze i granice dowodu

| Pomiar O2 | v14 | v24 |
| --- | ---: | ---: |
| Rozłączenie i zmiana dzielnika: 229824 okna po 1200 zegarów | 42742 niezgodne | 1905 niezgodnych; 40837 poprawionych okien, 0 nowych przypadków i kategorii |
| Dalsze zapisy/routing/STIMER: 168480 sekwencji | 4122 niezgodne | 2886 niezgodnych; 1236 poprawionych, 0 nowych przypadków i kategorii |
| Długie ogony: 4224 próby PAL, 159634112 zegarów po zmianie | 1856 niezgodnych | 0 niezgodnych |
| Jednoczesne przełączanie filtrów: 36864 próby PAL | 18452 niezgodne | 0 niezgodnych |
| Filtr 0–4 zegary przed split: 23040 prób PAL | 12146 niezgodnych | 0 niezgodnych |
| Filtr wyłączony 0–4 zegary po split i włączony po 1–3: 34560 prób PAL | 18363 niezgodne | 0 niezgodnych |

Żaden prefiks tych macierzy nie był błędny. Ogon długich prób zależy od
danych: `(258 + 2 * (max(nowe_AUDF_low, nowe_AUDF_high) + 1)) * okres + 32`.
Zakres 7312–87812 zegarów obejmuje początkowe zawinięcie i dwa najdłuższe
nowe okresy. Krótkie i długie pomiary pozostają osobnymi zakresami dowodu.

V20 odrzucono mimo przejścia pełnych bramek rodzin i zegara: dodatkowa
macierz filtrów wykryła 40 nowych niezgodnych wejść i 67 nowych kategorii.
V23 przeszedł nową regresję jednoczesnych filtrów, lecz historia włączenia
na jeden zegar przed split ujawniła 12 nowych wejść i 28 nowych kategorii.
V24 usuwa oba problemy. Kontrole negatywne odrzucają odpowiednio v14
(długi ogon, indeks 1), v19 (STIMER, indeks 0), v20 (filtry, grupa 264)
i v23 (historia, grupa 48). Pozostałe kontynuacje odrzuconych wariantów
przerwano kodem 130; nie zaliczono ich jako pełnego odbioru.

W odbiorze v24 pozostało 1905 krótkich okien i 2886 dalszych sekwencji.
V26 zmniejszył te liczby do 531 i 2484; cały zakres nadal wymaga pracy.
Nowe próby nie rozstrzygają wszystkich SKCTL, aktywnego STIMER,
SIO ani analogowego brzmienia. Bezpośredni VGM nadal odrzuca SKCTL=$23;
mapowanie tego profilu przez istniejącą maszynę SAP jest osobnym mechanizmem.
[Stan pięciu rodzin](ATARI8_AUDIO_STATUS.md) opisuje również ograniczenia
korpusów, pełnych TIME, podutworów i niezależnego PCM.

## Rzeczywiste wejścia i profil początkowy

Sonda korpusu `--settled-init` jawnie ustawia `experimental_stimer=true`
i wykonuje Init64/STIMER4. Zwykły reset SDK pozostawia ten wewnętrzny
przełącznik wyłączony. Korpus sprawdza cztery wyjścia, dwa filtry i poziom
cyfrowy, oba harmonogramy, PAL i maksymalnie 5 s przycięte do TIME.
To porównanie POKEY na natywnych zapisach, nie niezależnego trackera,
domyślnego początku SDK, analogowego PCM ani pełnych TIME.

Połączony wyciąg Dimos nadal ma `known-asap-rejection`. Wcześniejszy audyt
już wydzielił trzy obrazy na podstawie jawnych adresów oryginalnego wrappera
SAP i porównał ramkowe rejestry z oryginalnym driverem przez pełne TIME.
V24 ponownie potwierdził hashe i identyczność bajtów trzech wycinków
z oryginalnym SAP, a następnie sześć dodatkowych okien cyfrowych POKEY.
To osobny dodatek; nie zastępuje odrzuconego obrazu w głównym korpusie.

Cztery rzeczywiste próby PCM trwają sekundę na wariant przy 48 kHz.
Domyślny harmonogram, timed, przybliżony INIT i odtworzony INIT zachowują
hashe v14, lecz nadal nie potwierdzają zgodności brzmienia z ASAP.
Osobny renderer z wymuszonym opóźnionym STIMER zachował wszystkie te
same hashe. Nie daje to podstaw do zmiany domyślnego profilu SDK.
[Diagnoza INIT](ATARI8_RMT_OBSERVED_INIT.md) pozostaje aktualna.

## Odtwarzanie i pochodzenie

Pełny odbiór korzystał z izolowanej migawki bazy `4096165a`, 11 nakładek
oraz 227 przypiętych plików. Po zakończeniu sprawdzono ich identyczność
z przeniesionym worktree. Równoległe zmiany Opus pozostają poza etapem.
Źródła referencji, muzyka, PCM i duże logi pozostają poza repozytorium.

```sh
ASAN_OPTIONS=detect_leaks=0 make test-atari8-pokey-formats
ASAN_OPTIONS=detect_leaks=0 PORTABLE=1 sh tests/run_atari8_mpt_tests.sh
ASAN_OPTIONS=detect_leaks=0 RMT_POKEY_CLOCK_STIMER_REFERENCE=1 RMT_POKEY_LONG_RETURN=1 RMT_POKEY_REFERENCE_DIR=/sciezka/do/przypietego/c012294 sh tests/run_atari8_pokey_clock_tests.sh
```

Samodzielna szeroka diagnoza, z osobno dostarczonymi źródłami C012294:

```sh
cc -O2 -std=c11 -Wall -Wextra -Werror -Isrc/decoders/retro/atari8 -I"$REFERENCE_DIR" tests/probe_atari8_pokey_compound_split_reference.c src/decoders/retro/atari8/atari8_pokey.c "$REFERENCE_DIR/c012294.c" -lm -o /tmp/sauti-compound-split
/tmp/sauti-compound-split --diagnostic
/tmp/sauti-compound-split --strict --long
```

`--diagnostic` wypisuje wszystkie niezgodności i zwraca 0 niezależnie od
ich liczby: **nie jest bramką zgodności**. `--strict` zwraca 1 przy różnicy;
błędne argumenty dają 2. Kolumny BAD opisują parę, stary dzielnik,
distortion, indeksy AUDF, mutację, fazę, maskę błędów i pierwszy niezgodny
zegar po zapisie. Maska: raw=1, filtry=2, IRQST=4, poziom=8, zły prefiks=16.

Lokalne artefakty: `build/pokey-origin-return-audit/`, szczególnie
`final-v24-accepted.json`, `report-v24.json`, `v24-snapshot.json`,
`v24-worktree-transfer.json`, `final-v24-{family,clock,mpt-portable}.log`,
odpowiadające im `*-exit.json`, `final-v24-corpus/report.json`,
`real-pcm-final-v24/report.json`, `real-pcm-comparison-v24.json`,
`dimos-components-v24/report.json`, `forced-stimer-comparison-v24.json`,
`split-filter-history-v24-asan.log` i kontrole negatywne.

## Droga do v26 i dalsze prototypy

V25 poprawił 1114 krótkich okien i 378 dalszych sekwencji względem v24,
lecz rozszerzenie tych wejść do dłuższych ogonów ujawniło opóźnienie
jednego okresu dzielnika. Kredyt maskowania dotyczył impulsu nowego źródła,
który nie przechodził przez kończące się okno selektora, i pochłaniał
następny prawidłowy impuls. Czysty ton i okresowe kasowanie IRQST ujawniły
błąd wcześniej niż bramkowany poly5 przebieg oryginalnego profilu.

V26 maskuje rzeczywiste dostarczenia oraz całe okno przeładowania.
Przeszedł 4456 długich przebiegów PAL/NTSC (141245472 zegary), plain/ACK,
z ASan/UBSan i porównaniem per-clock z C012294. Szerokie krótkie okna
mają 531 błędów, dalsze sekwencje 2484, bez nowych przypadków i kategorii
względem v24. Zachował oba nowe testy filtrów i 4224 długie ogony.
Pełny odbiór v26 zakończono; jego wyniki podano na początku dokumentu.
Dowody: `report-v25.json`, `report-v26.json`, `split-mux-*`,
`mux-long-trace-*`, `split-divider-v26.log`, `followups-v26.log`.


V27 zmniejszał liczbę krótkich rozbieżności, lecz nowy długi ogon wykazał
pominięcie okresu. V28 maskuje także dostarczenie do niskiego licznika.
V31 przenosi poprawny termin próbki wysokiego filtra na rozłączenie bez
zmiany dzielnika. V32 usuwa kredyt pominiętego nominalnego zbocza wysokiego
licznika. Te ostatnie poprawki pozostają poza odebranym v26.

V32 ma zero rozbieżności w dwóch osobnych macierzach po 229824 przypadki.
Nowe 3912 długich prób PAL/NTSC (124013560 zegarów) przeszło C012294 oraz
ASan/UBSan. Pełny odbiór v32 zakończono; dowody podano na początku.
Nadal pozostaje 2484 dalszych sekwencji i luka niezależnego PCM.
Wstępny V34 zmniejszył dalsze sekwencje do 1008 bez nowych przypadków
w krótkiej macierzy; 5904 długie próby oraz szeroki test zegar/STIMER są
zgodne. Pełny odbiór pozostaje otwarty. V33 odrzucono
za 240 nowych przypadków mimo mniejszej łącznej liczby rozbieżności.
Dowody prototypów: `report-v27.json`–`report-v34.json`, `v32-snapshot.json`,
`source-credit-v32/`, `pending-filter-v31/`, `wrap-v27/`,
`followup-stimer-v34/`. Wyniki dotyczą wskazanych profili cyfrowych,
nie całego celu, domyślnego początku SDK ani zgodności analogowego PCM.
