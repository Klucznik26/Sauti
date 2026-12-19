# POKEY — potwierdzenie IRQST i propagacja linii IRQ

Stan: 2026-12-19. Korekta wspólnego POKEY dotyczy momentu opuszczenia
linii IRQ po potwierdzeniu przerwania przez IRQEN. Nie rozstrzyga
niezależnej zgodności brzmienia ani całego celu pięciu rodzin.

<span style="color: #006A4E;">Ukończono: osobny stan pinu IRQ,
niezależna macierz C012294, odbiór magistrali CPU oraz regresja rodzin.</span>

## Przyczyna i zachowanie

Sauti traktowało `IRQST bez aktywnych źródeł` jako równoważne nieaktywnej
linii IRQ już w chwili zapisu IRQEN. Niezależny C012294 rozdziela te
sygnały: wyzerowanie bitu IRQEN od razu potwierdza odpowiadający mu
status, ale wcześniej aktywna linia opuszcza się przy następnym zegarze.
Pilot dla timer 1 / AUDF=7 wykazał po zapisie IRQEN=0 status bez timerów
w obu modelach i różnicę linii Sauti/C012294 = 0/1; po zegarze oba miały 0.

Nowe wewnętrzne `irq_hold` przechowuje stan linii przez tę granicę.
`atari8_pokey_irq()` i przez nie wejście IRQ CPU widzą linię fizyczną,
a odczyt IRQST nadal widzi natychmiast wyczyszczone bity. `step(0)`
i odczyty bez zegara nie skracają podtrzymania. Wielokrotne zapisy
IRQEN w tym samym zegarze również go nie skracają. Pozostałe aktywne
źródło utrzymuje linię normalnie. Ponowne włączenie maski nie odtwarza
zdarzenia, które wystąpiło, gdy było wyłączone. Reset czyści podtrzymanie.

Zmiana dotyczy potwierdzenia przez IRQEN, nie dodatkowego opóźniania
wszystkich zdarzeń timera. Czasy ustawiania IRQST pozostają bez zmian.
Nie dodano serial/keyboard IRQ, nowych bitów IRQEN ani nowego profilu.
Stan jest częścią kopii POKEY, więc przechodzi przez istniejące snapshoty.
Nie zmieniono struktur ani numeru publicznego ABI MaktabaSauti. To jeden
bit logiki zdarzeń, bez nowego jądra NASM lub przepisywania działającego C.

Stary helper `check_irq` błędnie wymagał identyczności dwóch sygnałów
również zaraz po potwierdzeniu. Nadal sprawdza rejestr dwukrotnym odczytem;
relację do linii sprawdza teraz osobna macierz z właściwą granicą czasową.
Nie pominięto testów timera, IRQST ani ich wcześniejszych wartości.

## Niezależny wzorzec

Odzyskano brakujące lokalnie C012294 z publicznego
[AAE, commit be236d421a45cc205fc1c3786fe1cb7387c7c901](https://github.com/tcottrill/AAE/tree/be236d421a45cc205fc1c3786fe1cb7387c7c901).
Są to dokładnie te same pliki, których hashe zapisano przy wcześniejszym
odbiorze `slow-filter-audit`, a nie nowa wersja podmieniona pod stare wyniki:

| Plik z `aae/aae/sndhrdwr` | SHA-256 |
| --- | --- |
| `c012294.c` | `4d74730bdab1dddae9b870176051aac290df6d0528766bb5d8c26b659428dd5a` |
| `c012294.h` | `03eb6b6c984eb8598fddb412b26b2a686be6d15d07caa876270c79cf97c0c32d` |

Pobranie potwierdziło również tożsamość blobów Git z drzewa wskazanego
przez commit. Metadane odtwarzania są w
`tests/atari8_pokey_reference_sources.json`. Oryginalny C012294
`W_IRQEN`, `irq_line_wanted`, `ad_pokey_irq_asserted` oraz komentarz D43
opisują osobno status i wyjście. To wzorzec emulatora odwołujący się do
pomiaru autora; ten etap nie zawiera własnego pomiaru sprzętu.
Nie wprowadzono jego kodu do biblioteki ani śledzonych źródeł projektu.

## Odbiór

| Próba | Zakres |
| --- | --- |
| Samowystarczalny test pinu | 160 konfiguracji: PAL/NTSC, oba ustawienia STIMER i slow IRQ, timery 1/2/4 i źródła łączone, pięć AUDF; potwierdzanie, zero zegarów, ponowne/rejected writes, kopia stanu, re-enable i reset |
| Niezależny C012294 | 1280 konfiguracji, 949184 zegary i 961984 obserwacje IRQST/IRQ; obie normy, pojedyncze i łączone źródła, osiem faz potwierdzania, cztery warianty zapisów. Bez ręcznego wstrzykiwania faz, liczników lub zatrzasków |
| Magistrala CPU | 12 prób PAL/NTSC mono/stereo: zwykła maszyna, SAP host i SAP continuous. Rzeczywisty zapis CPU do IRQEN, natychmiastowy status, zachowana linia CPU po zapisie i jej opuszczenie po jednym zegarze |
| Kontrola negatywna | Nowy test kompiluje się ze starym rdzeniem i odrzuca jego natychmiastowe opuszczenie linii |

Niezależna macierz, test CPU i bramki rodzin używają
ASan/UBSan/LeakSanitizera. Pełny odbiór obejmuje RMT, SAP, LZSS POKEY,
VGM POKEY oraz MPT/MPD/MD1/MD2 osobno dla NASM i portable. Końcowy test
CPU zawiera dodatkową macierz dodaną po skompilowaniu wersji w bramce SAP.
Pozostałe skupione porównania C012294 nie były ponownie uruchamiane:
nowy opcjonalny test porównuje właśnie linię, której stare wzorce IRQST
nie sprawdzały przy zapisie.

Pełny Photographic / wejście 0 / 48 kHz przez publiczny default dodatkowo
sprawdza 7338240 ramek z natywnym push, tagi, własność wejścia,
checkpoint/fresh seek, reset i deklarowane EOF. To dwie ścieżki Sauti,
nie niezależne próbki ASAP. TIME LOOP nie jest naturalnym końcem.

## Odtwarzanie i ograniczenia

`tests/run_atari8_pokey_clock_tests.sh` uruchamia test samowystarczalny.
Po ustawieniu `RMT_POKEY_REFERENCE_DIR` na katalog z przypiętymi plikami
uruchamia też `probe_atari8_pokey_irq_pin_reference` i dotychczasowe
opcjonalne testy. Do samej nowej macierzy wystarczy skompilować tę sondę
z zewnętrznym `c012294.c`, własnym `atari8_pokey.c`, C11 i `-lm`.
`tests/run_atari8_rmt_tests.sh` przyjmuje teraz `ATARI8_RMT_OUT`, aby
odbiór mógł zachować osobne artefakty; domyślna ścieżka pozostaje taka sama.

Dowody lokalne: `build/pokey-reference-recovery-audit/`, szczególnie
`source-origin.json`, `pinned-tree.json`, `irq-pin-{pilot,before,after}.log`,
`irq-pin-reference-sanitized.log`, `irq-pin-negative.log`, `machine-final.log`,
logi rodzin i `photographic-public.log`. Wcześniejszy wynik before jest
niepowodzeniem, nie zaliczonym odbiorem. Stare materiały nie są nadpisane.

RMT bez IRQ i zrzuty rejestrów LZSS/VGM nie uzyskują przez tę zmianę
potwierdzenia analogowej zgodności. Nadal otwarte są faza i brzmienie,
pełny zakres samplowanych modułów, inne szczegóły POKEY oraz wymagania
pozostałych rodzin. Nie dodano kolejnej rodziny formatów.

Manifest: `build/pokey-reference-recovery-audit/accepted-evidence.json`,
SHA-256 `e15282be9037d75d78e6464f5245e04f2ae68deb4d00be8cd1da73272bcb426a`.
