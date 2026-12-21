# POKEY: rozpoczęty impuls przy łączeniu wolnych liczników

2026-12-21. Zakończono odbiór poprawki połączeń liczników: niezależne
porównania cyfrowe, pełna regresja pięciu rodzin i ponowna macierz SDK RMT.
Wynik nie zamyka całych rodzin ani niezależnej zgodności analogowego PCM.

## Błąd i zachowanie po poprawce

Podczas badania różnic RMT v1 z ASAP odtworzono rzeczywiste czasy zapisów
oryginalnego playera w Sauti oraz w niezależnym C012294. W przypadku
single 182 surowy stan kanału 4 różnił się mimo jednakowych rejestrów
i rzeczywistych zapisów INIT. W tym module kanał 4 był wyciszony.

Minimalna próba po wspólnym, zadanym przez rejestry Init64/STIMER4:

| Cykl po przygotowaniu | Zapis |
| ---: | --- |
| 0 | AUDC4 = `$AF` |
| 526 | AUDF3 = `$BF` |
| 550 | AUDCTL = `$09` |

Stary rdzeń zmieniał wyjście kanału 4 w cyklu 555; C012 zmienia je w 552.
Trzy cykle rozbieżności obejmują również cyfrowy poziom dźwięku.
Wysoki licznik rozpoczął swój impuls jako niezależny jeszcze przed zapisem
AUDCTL. Ponowne zastosowanie opóźnienia przeniesienia nowo połączonej pary
przesuwało ten już rozpoczęty impuls.

Poprawka zachowuje jego pierwotny termin oraz pobranie obu AUDF na
poprzednim cyklu. Przy późniejszym rozłączeniu odtwarza fizyczny niezależny
licznik, zachowując przeniesienie, które zdążyło już przejść przez bramkę.
Zmiana źródła zegara uwzględnia stary impuls w kolejce selektora, również
po jednoczesnej zmianie dzielnika. Ostatni cykl łączenia zachowuje pobraną
wcześniej częstotliwość niskiego licznika. Nowy stan jest czyszczony wraz
z odpowiednimi istniejącymi resetami liczników.

Zmiana obejmuje wspólny rdzeń POKEY wszystkich pięciu rodzin. Sterowanie
zdarzeniami pozostaje w C; istniejące jądro DAC NASM nadal jest używane.
Dodatkowe pola należą do prywatnego stanu chipa, bez rozszerzenia publicznego
ABI i bez dodatkowych alokacji. Kompilacyjna kontrola pojemności snapshotu
`clock_undo` pozostaje aktywna.

## Zakończone porównania

C012294 pochodzi z lokalnego przypiętego źródła z commita
`be236d421a45cc205fc1c3786fe1cb7387c7c901`. Kod i muzyka referencji nie są
dołączane do biblioteki. Piny C/H są w
`tests/atari8_pokey_reference_sources.json`. C ma ASan/UBSan, LSan jest
wyłączony z powodu środowiska uruchomieniowego.

Nowy `tests/test_atari8_pokey_slow_join.c` przygotowuje stan wyłącznie
zapisami i zegarami, bez wstrzykiwania faz, liczników lub stanu referencji.
Sprawdza cały przebieg od cyklu 0, obejmujący prefiks przed przełączeniem.
Porównywane są cztery wyjścia, obie zapadki filtrów, poziom cyfrowy,
trzy bity timerów IRQST oraz fizyczny pin IRQ. Nie jest to analogowe PCM.

| Próba | Zakończony wynik |
| --- | --- |
| Zewnętrzny model, pełna macierz PAL/NTSC | 8192 przypadki, 98312192 cykle, zgodność w każdym cyklu |
| Rozszerzona macierz PAL/NTSC, w tym poprzednie 8192 | 32768 przypadków, 393248768 cykli; skrajne AUDF i licznik 256 |
| Stałe wzorce z tego modelu, bez zewnętrznej zależności | 512 przypadków, 6144512 cykli, zgodność całego przebiegu |
| Ten sam nowy test ze starym rdzeniem z `5088b5af` | Odrzucony przy pierwszym wzorcu, bez błędu sanitizera |
| Wcześniejsza macierz samych połączeń, oba zegary | 2016 przypadków; stary rdzeń 1668 zgodnych, kandydat 2016 |
| Wcześniejsza macierz dalszych zapisów, oba zegary | 3584 przypadki; stary rdzeń 1086 zgodnych, kandydat 3584 |
| Dwanaście istniejących niezależnych prób liczników/filtrów/STIMER | Stary rdzeń i kandydat kończą kodem 0 |

Pierwszy wiersz dotyczy końcowego źródła v9. Wcześniejsze macierze,
kontrola starego rdzenia i dwanaście istniejących prób zachowują własne
źródła kandydackie i piny; nie przypisano im końcowego buildu.

Pełna nowa macierz obejmuje obie pary, oba dzielniki początkowe i końcowe,
cztery sąsiednie fazy łączenia, cztery wartości wysokiego AUDF, opóźnienia
0/1/3/5 cykli oraz osiem dalszych działań: rozłączenie, zegar szybki,
STIMER, Init z powrotem do pracy, zapis niskiego lub wysokiego AUDF,
powtórzenie AUDCTL i brak dalszego zapisu. Częstotliwość niskiego licznika
jest zmieniana przed połączeniem, gdy stary impuls już zależy od historii.

Wzorce w `tests/atari8_pokey_slow_join_golden.h` pochodzą z rzeczywistego
wykonania referencji. `--emit-golden` najpierw sprawdza każdą obserwację
natywną wobec C012; emisja obejmuje 256 wybranych konfiguracji, następnie
te same konfiguracje są jeszcze sprawdzane w NTSC. Nie aktualizuje plików
projektu automatycznie. Pełny tryb `--full` nie korzysta ze wzorców skrótu.

Rozszerzona macierz dodaje wysokie AUDF 7/127/254/255 oraz wcześniejsze
łączenie po pierwszym przeładowaniu, gdy niezależny licznik ma 256.
Każda próba nadal sprawdza cały prefiks 12001 cykli. To nie jest pomiar
pełnego najdłuższego okresu dla każdej kombinacji 16-bitowej.

Test bez referencji jest w standardowej bramce zegarów POKEY, wykonywanej
przez bramkę RMT. Przy `RMT_POKEY_REFERENCE_DIR` bramka buduje też nowy
program z `SAUTI_POKEY_EXTERNAL_REFERENCE` i uruchamia jego `--full`.

## Regresja SDK i granice wyniku

`make -j5 test-atari8-pokey-formats` na końcowym źródle przeszło,
włącznie z nowym testem 512 przypadków. Zweryfikowano 2188 pinów źródeł
i końcowe wyniki każdej rodziny. Pełne ponowienie
[SDK instrumentów RMT](ATARI8_RMT_INSTRUMENT_SDK.md) także przeszło:
1792 próby po 500 ms i 48 po 11000 ms przy 8 kHz, świeże programy NASM
i portable, 11392000 ramek na ścieżkę backendu/wyboru wejścia.

Sprawdzono rzeczywiste pliki, SHA-256 źródeł, binariów, wejść, stdout/stderr,
kody wyjścia i wszystkie 34000000 bajtów PCM na backend. NASM i portable
są identyczne; w tym korpusie nie zmienił się też żaden plik PCM względem
`5088b5af`. To kontrola regresji natywnych ścieżek, resetu, seek/rollback
i jawnego EOF. Starego odbioru nie przypisano nowej wersji: nowy build,
pełny przebieg, kody zakończenia i weryfikacja mają osobne receipts.
Niezależna obecność sygnału nadal różni się od ASAP w 81 przypadkach;
nie zaliczono analogowej zgodności PCM ani naturalnych końców.

Na 59 rzeczywistych śladach zapisów oryginalnego playera RMT końcowy
rdzeń uzgadnia z C012 58 przypadków; stary uzgadniał 45. Obejmuje to
13 usuniętych rozbieżności i brak nowych. Single 525 nadal różni się
na lewym chipie; prawy zgadza się. To cyfrowe odtworzenie tych samych
zapisów po zadanej prehistorii, bez odbioru analogowego PCM.

Odrębna kontrola bez żadnego łączenia liczników wykazała utratę
rozpoczętego impulsu kanału 4 oraz różnicę IRQST przy zapisie SKCTL `$13`
w cyklu 551. Pierwsza różnica jest w 552. Zarówno stary rdzeń z `5088b5af`,
jak i końcowy rdzeń mają identyczny wynik tej próby wobec C012. Znalezisko
pozostaje otwarte; to nie jest nowa regresja połączenia liczników.
[Dalsze 144 próby](ATARI8_SAP_RECEIVE_HOLD.md) wykazują zmienne wejście
w blokadę po próbkowaniu odbiornika.
Dowód: `receive-hold-unjoined-control/verified.json` i oba stderr; oba
programy zatrzymują się na pierwszej różnicy, więc nie zaliczono całego
planowanego zakresu tego dodatkowego eksperymentu.

Dodatkowa kontrola rozłączenia i jednoczesnego wyboru szybkiego źródła
w jednym zapisie (także ze zmianą dzielnika) pozostaje niezgodna z C012:
wszystkie 2048 konfiguracji starego i nowego rdzenia mają różnicę.
Test zachowuje pierwszą rozbieżność każdego przypadku; nie porównuje
jego dalszego przebiegu. Nie zaliczono tego złożonego przejścia jako
obsługiwanego dokładnie. Wyniki i źródła obu wersji są w
`compound-return-control/`. Ten zakres wymaga osobnego zachowania
liczników i rozpoczętych impulsów, bez zastępowania ich restartem.

Wspólne przygotowanie Init64/STIMER4 opisuje kontrolowane warunki tej
próby, a nie fizyczny zimny start dowolnego urządzenia. Nie zamknięto
niezależnego analogowego PCM RMT/SAP, różnic planowania MD1/MD2, wszystkich
kombinacji szeregowych ani pełnego celu pięciu rodzin.

Dowody lokalne: `build/pokey-slow-join-audit/`, w szczególności
`durable-v9/`, `durable-v8/`, `reference-terminals.json`,
`production-v9-sources.json`, `production-v9-verified.json`,
`production-v9-gate.log`, `sdk-v9-build/`, `sdk-v9-results/`,
`sdk-v9-verified.json` i `extended-counter-v9/verified.json`. Wcześniejsze minimalizacje i odrzucone kandydaty są
zachowane w `build/rmt-v1-sdk-lifecycle-audit/join-*` oraz `minimal-join/`.
