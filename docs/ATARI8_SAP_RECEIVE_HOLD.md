# SAP/POKEY: wejście w blokadę timerów odbiornika

2026-12-21. Diagnoza otwartego ograniczenia wspólnego rdzenia, bez
implementacji nowego sterownika odbiornika. Dotyczy istniejącego profilu
SKCTL `$13` przy nieaktywnej, wysokiej linii SIO. Nie jest to odbiór
zewnętrznych danych szeregowych ani zgodności analogowego PCM.

## Co wykazano

Podczas kontroli [poprawki łączenia liczników](ATARI8_POKEY_SLOW_JOIN.md)
otrzymano różnicę kanału 4 i IRQST po zapisie SKCTL w trakcie impulsu.
Kontrola bez żadnego połączenia liczników daje tę samą pierwszą różnicę
w rdzeniu z `5088b5af` i w końcowym kandydacie poprawki: zapis w cyklu 551,
różnica w 552. To istniejące ograniczenie wejścia w receive hold.

Sauti obecnie resetuje i zatrzymuje liczniki 3/4 bezpośrednio przy ustawieniu
bitu 4 SKCTL. W niezależnym C012294 ten bit zezwala na zatrzaśnięcie blokady;
wejście zależy również od próbkowania odbiornika i przejścia przez jego
stopnie. Sam zapis rejestru nie oznacza natychmiastowej blokady timerów.

Dalsze **144 własne próby** obejmują AUDCTL `$06/$07/$26/$2E`, AUDF3
0/7, AUDF4 0/1/7, zapis SKCTL w 548/551/553 oraz powrót do `$03` po
8 lub 2000 cyklach. Przed zapisem SKCTL wszystkie obserwacje Sauti i C012
są zgodne we wszystkich 144 próbach. Cały pomiar obejmuje po
`enter + hold_length + 1200` cykli od wspólnego przygotowania, łącznie
396672 cykle na model.

| Obserwacja wewnętrznej blokady modelu referencyjnego | Przypadki |
| --- | ---: |
| Pierwsze ustawienie 6 cykli po zapisie | 140 |
| Pierwsze ustawienie 13 cykli po zapisie | 1 |
| Pierwsze ustawienie 20 cykli po zapisie | 1 |
| Brak ustawienia podczas badanego przebiegu | 2 |

Dwa dłuższe opóźnienia występują przy AUDCTL `$2E`, AUDF4=0 i zapisie
w 553: dla AUDF3=0 ustawienie następuje w 566, a dla AUDF3=7 w 573.
Przy tych samych parametrach i krótkim oknie 8 cykli referencja nie zdąża
wejść w blokadę. Zastąpienie natychmiastowego resetu stałą zwłoką nie
odwzorowałoby tych wyników.

W **88 ze 144 przypadków** występuje co najmniej jedna różnica
obserwowalna: czterech wyjść, obu filtrów, poziomu cyfrowego, trzech bitów
timerów IRQST lub pinu IRQ. Pozostałe 56 nie dowodzi jednakowej chwili
wejścia w blokadę: brak impulsu w tym oknie może ukrywać różnicę sterowania.
Nie należy utożsamiać samej rozbieżności wewnętrznej blokady z błędem PCM.

## Sposób pomiaru i dalsza praca

Oba modele dostają te same publiczne zapisy i zegary. Wspólne przygotowanie
to zapis Init, 64 cykle, zwolnienie Init, STIMER i cztery cykle. Nie ma
przesuwania faz, zasilania Sauti prywatnym stanem C012 ani pomijania
niezgodnego prefiksu. Wewnętrzny stan blokady C012 jest odczytywany
wyłącznie do raportu diagnostycznego i nie steruje modelem Sauti.

Referencja C012294 jest przypięta do
`be236d421a45cc205fc1c3786fe1cb7387c7c901`; piny C/H zawiera
`tests/atari8_pokey_reference_sources.json`. C jest zbudowane z ASan/UBSan,
LSan wyłączono. Kod referencji nie jest dołączany do biblioteki.

Następny krok wymaga odwzorowania przejścia próbkowania przy stale wysokiej
linii, zachowania rozpoczętych impulsów, bramek IRQ i zwolnienia blokady.
Trzeba następnie sprawdzić pełne programy SAP, ponowione zapisy SKCTL,
Init/STIMER i zmiany AUDCTL podczas przejścia. Te pomiary nie zamykają
tego zakresu i nie uzasadniają jeszcze zmiany zachowania rdzenia.

Dowody lokalne: `build/sap-receive-hold-audit/trace-v2.c`,
`build-v2.json`, `report-v2.json`, `verified-v2.json` oraz stdout/stderr
wszystkich 144 prób.
Wcześniejsza kontrola starego/nowego rdzenia bez połączenia liczników:
`build/pokey-slow-join-audit/receive-hold-unjoined-control/`.

## Oddzielny prototyp przejścia — bez wdrożenia do rdzenia

Prototyp przedstawia przejście jako dzielnik zegara odbiornika, historię
zbocza i dwufazową zapadkę żądania/blokady. Nie dodaje stałego opóźnienia
do zapisu SKCTL. Wersja przenośna i nowe jądro NASM przechodzą po
**1296 prób i 3570048 obserwacji** wobec C012. Obejmują dziewięć wariantów:
przebieg podstawowy, powtórzenie SKCTL, krótkie wyłączenie/włączenie,
Init, przełączenie przy ostatnim stopniu historii, STIMER, zmianę dzielnika,
Init po zwolnieniu i przygotowanie zegara przez SKCTL `$20`.

To test samego bloku: jego wejściem jest obserwowany przez publiczny IRQST
impuls timera 4 referencji, z potwierdzaniem IRQ. Prywatna blokada modelu
jest wyłącznie wynikiem oczekiwanym. Tego odbioru nie przypisano całemu
natywnemu POKEY. Jądro NASM dodatkowo zgadza się z wersją przenośną dla
8192 kombinacji stanu/wejścia i miliona kolejnych kroków. Mutacja
rzeczywistego kodu, wystawiająca blokadę o jedną fazę za wcześnie, jest
odrzucana w 1066 z 1296 prób. Asembler nie jest instrumentowany sanitizerem.

W pierwszej osobnej kopii chipa (v1) podłączono następnie ten blok do **własnych impulsów
natywnego timera 4**, bez sterowania danymi referencji. Dla wcześniejszych
144 prób chwila blokady jest zgodna w każdym cyklu. Pełne obserwacje są
zgodne w 74 przypadkach zamiast wcześniejszych 56: usunięto 18 różnic,
bez nowych. Pozostaje **70 rozbieżnych przypadków** szybkiego zegara,
obejmujących końcówki impulsów i filtry. Wersje NASM i przenośna dają
identyczne pliki wyników diagnostycznych; nie zaliczono całego PCM.

Przykład pozostałej różnicy: AUDCTL `$26`, AUDF3/4=0, SKCTL w 548,
blokada w 554; pierwsza różnica filtra jest w 555, a wyjścia kanału 3 w 556.
Kolejna kopia (v3) zachowuje końcówki impulsów audio i filtrów oddzielnie
od maskowania IRQ oraz odtwarza zwolnienie blokady po bieżącym takcie
licznika. Wszystkie 144 podstawowe próby są w niej zgodne w każdym cyklu.

Szerszy test pełnego chipa obejmuje ponownie 1296 przypadków, tym razem
z własnym sprzężeniem timera 4. **1008 jest zgodnych**, a **288 nadal się
różni**: wszystkie warianty z dwoma lub trzema cyklami Init. Wersje NASM
i przenośna mają identyczne wyniki, także w niezgodnych przypadkach.
Kontrola bez włączania odbiornika odtwarza 288 różnic zarówno w obecnym
rdzeniu produkcyjnym, jak i w prototypie, z identycznym wynikiem obu
programów. Potwierdza istniejący problem krótkiego Init; nie rozstrzyga
jeszcze całej jego interakcji z odbiornikiem. Niezgodnych prób nie usunięto.

Przed wdrożeniem pozostają krótkie Init, późny STIMER, zmiany połączeń
liczników podczas wejścia/wyjścia z blokady oraz pełne programy SAP
i PCM. Prototyp oraz nowe jądro NASM pozostają poza źródłami produkcyjnymi.

Dowody: `idle-block-v1/`, `idle-block-nasm-v1/`,
`idle-block-short-pipeline/`, `integrated-v1/`, `integrated-v2/`,
`integrated-v3/`, `short-init-control/` i `idle-prototype-verified.json` pod `build/sap-receive-hold-audit/`.
