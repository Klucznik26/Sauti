# SAP — chronologia CPU i rozdzielenie modeli IRQ/STIMER

Stan: 2026-12-21, baza produkcyjna `291bf9fe`. Diagnoza zachowuje
rozbieżności; kod dekoderów i domyślne tryby odtwarzania pozostają bez zmian.

## Rzeczywisty CPU: czego porównanie chipa jeszcze nie dowodzi

[Aktywne ślady timerów](ATARI8_SAP_ACTIVE_TIMER_IRQ.md) potwierdzają zgodność
POKEY po kontrolowanym początku. Osobno uruchomiono natywny CPU Sauti
na tych samych trzech SAP, wejściu 0, przez 50 interwałów PAL. Świeżo
skompilowany tracer zapisuje rzeczywiste próby zapisu, po cyklu magistrali,
przed maskowaniem I/O. Wszystkie przebiegi kończą się kodem 0 bez limitu
liczby zdarzeń; nie oznacza to zgodności z ASAP.

| Utwór | Model natywny | Zapisy Sauti / ASAP | Wspólny prefiks adresów/wartości | Wspólny prefiks z dokładnym czasem |
| --- | --- | ---: | ---: | ---: |
| Mental Age Demo, B | standard | 727 / 1007 | 33 | 0 |
| Digital Trash, D | frame-restart + service-stack | 36295 / 36299 | 36295 | 7 |
| Cool Emotion — Intro, D | frame-restart + service-stack | 21037 / 21123 | 3471 | 2 |

Porównanie zaczyna się od jawnego początku odtwarzania każdego modelu;
nie wyszukuje dopasowanego przesunięcia. B wyklucza INIT, D je obejmuje.
ASAP może kończyć pełną klatkę za żądaną sekundą. Podane prefiksy nie są
liczbą zgodnych zdarzeń całego utworu ani miarą brzmienia.

Mental Age ma natywny początek po 1466 zegarach INIT, podczas gdy
ASAP otwiera odtwarzanie przy 35568. Natywny frame-restart uzgadnia
pierwsze trzy czasy, lecz nadal rozchodzi się po 33 adresach/wartościach.
W Digital Trash pierwsze siedem zapisów, do STIMER w zegarze 115,
jest zgodne; kolejny występuje w Sauti przy 334, w ASAP przy 145.
Są to czasy zapisów programu, nie bezpośrednio zbocza IRQ.

Zbadano również pięć wariantów istniejących trybów: B standard/frame-restart
z fizycznym STIMER oraz D service-stack z fizycznym STIMER. Żaden nie
uzgodnił pełnego strumienia adresów/wartości. To osiem przebiegów O2,
bez sanitizerów; źródła i programy zamrożono oraz sprawdzono po hashach.

Dodatkowa obserwacja zewnętrznego ASAP potwierdziła dla Digital Trash:
w STIMER przy 115 `tickCycle1` wynosi już 311, lecz `timerCycle1` nadal
112, IRQST=`FF`, I=0. Obsługa zdarzenia przy 124 zgłasza właśnie ten stary
termin 112. Odczytowa instrumentacja zachowała bitowo całe PCM i ślad
zapisów względem wcześniejszego przechwycenia. To dowód zachowania
ASAP w tym miejscu, nie dowód prawidłowej reakcji CPU Sauti lub sprzętu;
liczą się też faza początkowa i moment próbkowania IRQ przez CPU.

## Kontrolowana próba trzech modeli

Niezależna mała próba rozdziela powyższą diagnozę od nieznanej fazy
rzeczywistego początku. Korzysta wyłącznie z inicjalizacji modeli i legalnych
zapisów rejestrów; wewnętrzny stan ASAP jest tylko odczytywany do raportu.
Nie wykonuje CPU, schedulera ani muzyki.

Oś czasu w zegarach POKEY:

- 0: SKCTL=0; przez 64 zegary trwa inicjalizacja.
- 64: AUDCTL=0, wszystkie AUDF=7/AUDC=0, SKCTL=3, STIMER.
- 100: AUDCTL=`40`, `50` lub `28`; AUDF1/3=31, AUDF2/4=0,
  wszystkie AUDC=`AF`, STIMER.
- 300: IRQEN włącza odpowiednio timer 1, 2 lub 4.
- 301: wariant powtarza STIMER; kontrola pomija ten dodatkowy zapis.
- 0..450: odczyt IRQST po każdym zegarze i zapisie; Sauti używa jawnego
  fizycznego STIMER. Zebrano też pierwszą asercję pinów Sauti/C012294.

| Timer | Pierwsze IRQST/pin Sauti i C012294: kontrola / ponowny STIMER | Pierwsze IRQST ASAP: kontrola / ponowny STIMER |
| --- | --- | --- |
| 1 | 314 / 340 | 310 / 310 |
| 2 | 332 / 343 | 328 / 328 |
| 4 | 332 / 343 | 328 / 328 |

Wyniki są takie same w jednostkach zegarowych dla PAL i NTSC: 12
konfiguracji, bez różnic IRQST między Sauti i C012294. ASAP zachowuje
zaplanowane `timerCycle` przed/po ponownym STIMER: 310 dla timera 1
oraz 328 dla 2/4. Jego `PokeyChannel_DoStimer` zmienia `tickCycle`
i wyjście, a nie osobny termin IRQ w `timerCycle`.

To konkretny kontrprzykład dla traktowania ASAP jako wzorca tego
zachowania. Nie przypisuje wszystkich rozbieżności rzeczywistych SAP
jednej przyczynie: natywna próba CPU ma inne początki i także domyślny
profil STIMER. Potrzebne jest dalsze niezależne sprawdzenie CPU/schedulera,
magistrali, fazy INIT i odbioru IRQ. Nie dodano korekty fazy, gain ani zegara.
C012294 jest niezależnym modelem emulatora, nie nowym pomiarem sprzętu.

## Niezależna obserwacja IRQ w działającej maszynie

Nowa opcjonalna sonda `tests/probe_atari8_sap_irq_reference.c` uruchamia
natywny CPU/scheduler i równolegle podaje jego rzeczywiste zapisy do C012294.
Wzorzec jest tylko obserwatorem: nie steruje CPU Sauti ani jego stanem.
Porównanie zaczyna się na granicach instrukcji od pierwszego STIMER
wykonanego przez program plus cztery zegary. Wcześniejsza faza pozostaje
niezweryfikowana; nie dodano sztucznego prefiksu do utworu.

Digital Trash, wejście 0, mono PAL/48 kHz, service-stack, 50 interwałów:

| Profil Sauti | Punkty kontrolne | Różnice IRQST | Różnice pinu POKEY | Różnice wejścia IRQ CPU |
| --- | ---: | ---: | ---: | ---: |
| legacy, domyślny STIMER | 520128 | 11118 | 11118 | 11118 |
| jawny fizyczny STIMER | 520128 | 0 | 0 | 0 |

Każdy profil obejmuje 36295 zapisów; pierwszy STIMER przypada w zegarze 115.
Wartości `first_*_irq_boundary` w JSON są pierwszymi obserwacjami między
instrukcjami, nie dokładnymi zegarami asercji. Domyślne wykonanie kończy
sondę kodem 1 z powodu różnic, a fizyczne kodem 0; oba odtwarzają zadane
okno bez błędu dekodowania. Wynik potwierdzono ponownie w trwałej sondzie
z ASan/UBSan i jądrem DAC NASM.

Sonda w początkowym odbiorze obsługiwała mono SAP-D, wejście 0, istniejący model D z/bez
PLAYER i jawne profile `legacy`/`physical`. Odrzuca błędne argumenty,
inny typ SAP, żądania IRQ innych niż timery oraz puste dowody: brak STIMER
lub brak włączonego timera. Zasady raportowania nieaktywnego okna
i poprawkę inicjalizacji wzorca opisuje następna sekcja.
Kontrola zmieniająca tylko pierwsze porównanie wejścia IRQ CPU daje jeden
błąd CPU przy zerowych błędach IRQST/pinu, co sprawdza trzeci czujnik.

To nie jest drugi emulator CPU: nie dowodzi poprawności każdej instrukcji,
momentu próbkowania/latencji IRQ ani dowolnego stanu początkowego układu.
Próba 50 interwałów nie obejmuje pełnego TIME 53,70 s. Inne podutwory,
NTSC i zgodność PCM pozostają osobne.
Wskazuje konkretną lukę domyślnego profilu dla tego okna i zgodność
istniejącego profilu fizycznego z niezależnym urządzeniem. Przeniesienie
fizycznego STIMER do domyślnego odtwarzania wymaga szerszego odbioru.

### Początek wzorca i klasyfikacja wyniku — 2026-12-21

Surowy konstruktor C012294 ustawia SKCTL=0, podczas gdy deterministyczny
reset maszyny SAP Sauti ustawia SKCTL=3. Sonda teraz wykonuje legalny zapis
SKCTL=3 we wzorcu w zegarze 0. Nie kopiuje liczników, faz ani stanu IRQ;
nie przesuwa czasu utworu. Wspólny rejestr początkowy nie dowodzi zgodności
nieokreślonej fazy wolnych dzielników po zimnym starcie.

Wcześniejsza odmowa przy braku IRQ wzorca poprzedzała sprawdzenie różnic.
Mogła ukryć sytuację, w której tylko Sauti zgłasza IRQ. Obecnie różnica
IRQST, pinu lub wejścia CPU ma pierwszeństwo i daje kod 1. Poprawne
okno bez różnic i bez IRQ wzorca daje kod 2 **z podsumowaniem JSON**,
nie zaliczenie aktywnego IRQ. Pola `reference_irq_observed` oraz
`native_irq_observed` rozróżniają obie obserwacje. Błędne lub nieobsługiwane
wejście nadal daje kod 2 bez podsumowania; błąd zapisu stdout też daje 2.

`tests/check_atari8_sap_irq_reference.py` tworzy własne małe programy SAP:
aktywny timer po kontrolowanym INIT, nieaktywny timer w zadanym oknie,
timer dziedziczący OS-owe SKCTL=3 oraz niepoprawne wejścia. Dwanaście
przypadków zwykłej sondy i trzynasty z celowo błędnym porównaniem CPU
przeszły ASan/UBSan, z wyłączonym LSan. Osobne kontrole potwierdziły, że
przywrócenie starej kolejności odmowy albo pominięcie początkowego SKCTL=3
powoduje błąd testu. Przypadek OS-owy wymaga IRQ obu modeli, ale dopuszcza
wykrytą różnicę fazy; nie stanowi zaliczenia zgodności urządzeń.
Opcjonalny test dołącza do pełnej bramki SAP po ustawieniu istniejącego
`RMT_POKEY_REFERENCE_DIR`. Obcy kod nie wchodzi do biblioteki ani Git.
Pełna bramka SAP z końcową sondą przeszła ASan/UBSan na zamrożonych
źródłach (LSan wyłączony); obejmuje także istniejące testy PCM,
podutworów, reset/seek/EOF i zgodności odtwarzania śladów RMT/SAP.

Powtórzono te same 70 statycznych kandydatów SAP-D, wejście 0, po 50
interwałów w obu profilach, bez filtrowania zapisów IRQEN. To okna badawcze,
nie pełne TIME korpusu; kompilacja O2 bez sanitizerów:

| Profil | Kod 0: zgodne aktywne IRQ | Kod 1: wykryta różnica | Kod 2: brak wystarczającego dowodu / poza zakresem |
| --- | ---: | ---: | ---: |
| legacy | 0 | 11 | 59 |
| physical | 1 | 10 | 59 |

Digital Trash jest jedynym zgodnym aktywnym przypadkiem profilu physical.
Pozostałe dziesięć to Nexuss, osiem utworów `1bit_*` Trevina Hughesa
oraz Flying Microbits. Po poprawce SKCTL oba modele widzą w nich IRQ,
lecz pozostaje odpowiednio 4297, 88, 162, 299, 88, 164, 143, 115, 144
i 138 różnic w każdej z trzech kategorii. To otwarte rozbieżności;
nie przypisano ich automatycznie CPU ani fazie początkowej. Wśród 59
odmów jest 54 bez STIMER oraz pięć z nieobsługiwanymi źródłami IRQ.
Żadnej odmowy nie zaliczono jako sukcesu dekodera.

Zachowano również wcześniejsze przebiegi: pierwotny z przedwczesną odmową
i drugi z poprawioną klasyfikacją, ale jeszcze z surowym SKCTL=0 wzorca.
Ten drugi wykazywał w dziesięciu rozbieżnych przypadkach brak IRQ wzorca;
nie jest dowodem błędu dekodera. Nie podmieniono jego historycznych wyników.

### Wolne timery po kontrolowanym INIT — 2026-12-21

Rozszerzono istniejącą opcjonalną sondę
`tests/probe_atari8_pokey_irq_pin_reference.c`. Nowe 960 konfiguracji
obejmuje PAL/NTSC, timer 1 oraz wolno taktowane połączone pary timerów
2/4, źródła 64 kHz i 15 kHz, AUDF niskiego licznika 0/1/7/12/31,
osiem przesunięć konfiguracji i obie kolejności IRQEN/STIMER. Wysoki AUDF
pary wynosi 0. Sonda używa wyłącznie legalnych zapisów i kroków zegara.

Początek obu układów jest kontrolowany: SKCTL=0 przez 64 zegary,
AUDCTL=0, wszystkie AUDF=7/AUDC=0, SKCTL=3 i STIMER, następnie 4–11
zegarów przed właściwą konfiguracją. Po konfiguracji każdy przypadek
obserwuje 10000 zegarów; dodatkowy STIMER wypada przy 100+przesunięcie,
IRQEN=0 przy 5000/7000, a ponowne włączenie przy 5001/7000. Także
natychmiast po zapisach IRQEN porównuje IRQST i pin, przed zegarem
zwalniającym pin. Każdy przypadek musi rzeczywiście zobaczyć IRQ obu modeli.

Wynik: zero różnic w 9600000 obserwowanych zegarów i 9603840 obserwacjach
IRQST/pinu. Pełna sonda, łącznie z dotychczasowymi 1280 konfiguracjami
szybkich źródeł, przeszła ASan/UBSan przy wyłączonym LSan. Kontrola
negatywna wyłącza fizyczny STIMER wyłącznie w nowej części: stara część
nadal przechodzi, a nowa odrzuca tę zmianę przy setup=1296, faza=5004.
Sonda pozostaje w istniejącym opcjonalnym odbiorze bramki zegara POKEY.
Nie powtarzano całej bramki zegara; uruchomiono cały zmieniony program
porównawczy i jego kontrolę, bez zmian kodu dekodera.

Osobny, **wyłącznie diagnostyczny** wariant obserwatora SAP stosuje
powyższy 68-zegarowy prefiks do obu POKEY przed zegarem 0 CPU. Nie
wykonuje wtedy CPU ani nie zmienia czasu lub instrukcji gościa; zmienia
stan układów, od którego zacznie odtwarzanie. Nie kopiuje wnętrza wzorca
ani nie wyszukuje pasującej fazy. Te same 70 źródeł, wejście 0 i okna po
50 interwałów dają:

| Profil po kontrolowanym początku | Zgodne aktywne IRQ | Rozbieżne | Odmowy |
| --- | ---: | ---: | ---: |
| legacy | 8 | 3 | 59 |
| physical | 11 | 0 | 59 |

Te 140 przebiegów diagnostycznych wykonano w O2 bez sanitizerów.
W legacy pozostają Digital Trash (11177 różnic każdej kategorii), Nexuss
(48) i 1bit Pirate (35). W physical znika wszystkich dziesięć rozbieżności
zimnego początku. To wskazuje, że wspólny kontrolowany początek wystarcza
do uzgodnienia tych okien. Nie dowodzi zgodności dowolnych faz ani całego
CPU/PCM. Oryginalne zimne przebiegi pozostają rozbieżne, nie zastąpiono ich
nowymi zaliczeniami. Nie zmieniono produkcyjnego resetu, domyślnego STIMER
ani dodano prefiksu do publicznego odtwarzania SAP lub pozostałych rodzin.
Pełne TIME tych dziesięciu utworów pozostaje poza tym odbiorem.

Dowody: `build/sap-slow-irq-followup/` — `matrix.json`, `matrix.csv`,
`controlled-build.json`, `inventory-report.json`, `controlled-verified.json`,
`permanent-snapshot.json`, `permanent-verified.json` i odpowiadające logi.

### Kontrakt startu, stereo i podutwory — 2026-12-21

[Specyfikacja SAP autora ASAP](https://asap.sourceforge.net/sap-format.html)
wymaga przy początku utworu AUDF1–4, AUDC1–4, AUDCTL i IRQEN równych 0
oraz SKCTL=3. Nie określa faz ukrytych liczników. Reset Sauti spełnia ten
kontrakt rejestrów; wcześniejszy diagnostyczny prefiks z AUDF=7 nie jest
realizacją wymaganego stanu początkowego. Nie wprowadzono go do dekodera.
Sama zgodność po tym prefiksie nie uzasadnia zmiany produkcyjnego resetu.

Opcjonalna sonda `probe_atari8_sap_irq_reference.c` obsługuje teraz stereo
i wybór podutworu SAP-D. Zachowano wywołanie `INPUT INTERVALS PROFILE`,
które wybiera wejście 0. Opcjonalny czwarty argument to indeks podutworu
lub `-1`, oznaczające DEFSONG. Niepoprawny lub nieistniejący indeks daje
kod 2. Przykład:

```sh
/tmp/sap-irq-reference /external/stereo.sap 50 physical 1
/tmp/sap-irq-reference /external/stereo.sap 50 physical -1
```

Każdy POKEY ma osobny C012294, zapisy, liczniki i kwalifikację punktów od
własnego pierwszego STIMER+4. Bit 4 adresu wybiera układ w stereo,
a w mono wszystkie lustra nadal trafiają do pierwszego. Sonda sprawdza
pełny wymagany początkowy zestaw rejestrów każdego aktywnego układu.
Żądania IRQ innych niż timery nadal są odrzucane na każdym układzie.

Pole `chips` raportuje wyniki osobno. Top-level `checks` liczy granice
instrukcji z co najmniej jednym kwalifikowanym układem, a nie sumę jego
elementów; `status_bad` i `pad_bad` sumują błędy układów. Pierwsze zdarzenia
zbiorcze są najwcześniejszymi z układów. `cpu_checks` podaje oddzielną
liczbę porównań wejścia CPU. `song` potwierdza faktycznie wybrany podutwór.

Zgodnie z istniejącym modelem Sauti tylko pierwszy POKEY podaje IRQ do
CPU (`cpu_irq_source_chip=0`); tak samo działa `ASAP_IsIrq` przypiętej
wersji ASAP. Pin drugiego układu jest porównywany osobno, bez sztucznego
łączenia go z wejściem CPU. Przy aktywnej wyłącznie drugiej kości sonda
sprawdza, że CPU nadal nie dostaje IRQ. Nie jest to dowód okablowania
każdego możliwego rozszerzenia Atari.

Zaliczenie kodem 0 wymaga IRQ wzorca dla **każdego** układu z włączonymi
timerami. Jeżeli jeden aktywny timer jeszcze nie zgłosił IRQ, zgodne okno
zwraca 2 z JSON, nawet jeśli drugi już je zgłosił. Różnice nadal dają 1
przed odmową z powodu brakującego zbocza. Włączony układ bez własnego
STIMER lub punktów kontrolnych daje odmowę bez podsumowania.

Własne małe programy 6502 sprawdzają oba układy osobno i razem, lustra
mono/stereo, częściowo nieaktywne stereo, dwa różne podutwory i DEFSONG,
nieprawidłowe indeksy oraz nieobsługiwane IRQ drugiego POKEY. Kontrole
obejmują 30 przypadków zwykłej sondy i 31 z celowo błędnym porównaniem CPU.
ASan/UBSan przeszedł przy wyłączonym LSan. Dodatkowe mutanty kierujące
wszystkie zapisy do pierwszego układu, łączące drugie IRQ z CPU lub
zaliczające stereo po zboczu tylko jednej kości zostały odrzucone.
Pełna bramka SAP z końcową sondą przeszła ASan/UBSan na zamrożonych
źródłach (LSan wyłączony), wraz z istniejącymi regresjami PCM, reset/seek,
podutworów, EOF i odtwarzania śladów RMT/SAP.

Powtórzono poprzednie 140 okien mono: kody i wszystkie wcześniejsze pola
JSON są identyczne. Ponowiono również oba pełne TIME Digital Trash;
liczby i wyniki pozostały zgodne z wcześniejszym odbiorem. Następnie
uwzględniono wszystkie 19 lokalnych SAP-D oznaczonych jako stereo lub
wieloutworowe (w tym pięć stereo), wszystkie zadeklarowane podutwory
i wybór `-1`. Wraz z wcześniejszą próbką daje to 88 źródeł, 157 wyborów
wejścia i 314 okien po 50 interwałów:

| Profil | Kod 0 | Kod 1 | Kod 2 |
| --- | ---: | ---: | ---: |
| legacy | 0 | 14 | 143 |
| physical | 1 | 13 | 143 |

Nowe trzy rozbieżne wybory to wejścia 2/3/4 mono `Sound_in_Stereo.sap`
(nazwa pliku nie ustala konfiguracji sprzętu). Żaden nowy rzeczywisty
przypadek stereo nie dał dowodu aktywnego IRQ; jego działanie w sondzie
potwierdzają na tym etapie własne programy. Odmów nie zaliczono jako
sukcesów odtwarzania. Korpus i pełne TIME Digital Trash wykonano w O2
bez sanitizerów; nie są pełnym TIME/PCM pozostałych utworów.

Dowody: `build/sap-stereo-irq-audit/` — `snapshot.json`,
`startup-contract.json`, `controls-verified.json`, `partial-edge-verified.json`,
`real-candidates.json`, `real-snapshot.json`, `real-report.json`,
`full-time-*-exit.json` i odpowiadające źródła oraz logi. Kod produkcyjny
i domyślne profile pięciu rodzin pozostają bez zmian.
`sap-gate-exit.json` oraz `verified.json` potwierdzają pełną bramkę,
zgodność bieżących źródeł i hashów wyników.

### Pełne okno TIME Digital Trash

Osobny przebieg obu profili objął całe źródłowe TIME 53,70 s LOOP:
2679 interwałów PAL, po zaokrągleniu i dodaniu jednego interwału fazy.
Sonda raportuje rzeczywisty zegar, przebieg maszyny i liczbę wygenerowanych
ramek, zamiast wnioskować o czasie z samego kodu wyjścia.

| Profil | Punkty kontrolne IRQ | Zapisy | Różnice każdej z trzech kategorii |
| --- | ---: | ---: | ---: |
| legacy | 27870062 | 1944627 | 596795 |
| physical | 27870062 | 1944627 | 0 |

Każdy przebieg wykonał 95286672 zegary przy 1773447 Hz i wygenerował
2579022 ramki wewnętrznego PCM; wymagane minimum TIME wynosiło
95234104 zegary i 2577600 ramek. Nie eksportowano kolejnego dużego pliku
audio. To pełny odbiór wymienionych obserwacji IRQ w tym oknie, wykonany
w O2 bez sanitizerów. PCM nie był porównywany z niezależnym rendererem.
LOOP i osiągnięcie TIME nie oznaczają naturalnego EOF. Legacy pozostaje
niezgodne ze wzorcem urządzenia; wynik nie został zamieniony w zaliczenie.

Po poprawce początkowego SKCTL=3 wzorca ponowiono oba pełne przebiegi:
liczby punktów, zapisów, zegarów, ramek i różnic w tabeli pozostały takie
same. Ponowiono także oba krótkie okna po 50 interwałów z ASan/UBSan.
Poprawka wzorca nie unieważnia więc podanego wyniku Digital Trash,
ale starszego sposobu inicjalizacji nie należy uogólniać na inne utwory.

## Trwała regresja i odtwarzanie

`tests/test_atari8_pokey_stimer_irq.c` ma stałe terminy uzyskane z C012294
oraz 5412 dokładnych obserwacji IRQST/pinu w opisanych 12 konfiguracjach.
Jest włączony do samowystarczalnej bramki zegara POKEY, która zakończyła
się kodem 0 z ASan/UBSan na zamrożonych źródłach. Zmieniona kopia
rdzenia ignorująca STIMER przy uzbrojonym IRQ jest odrzucana przez ten test.

`tests/asap_stimer_irq_bridge.inc` jest własnym, opcjonalnym dodatkiem
do zewnętrznej kopii ASAP; nie wchodzi do biblioteki. Przykład przygotowania
programu porównawczego (ścieżki zewnętrzne należy podać jawnie):

```sh
cat /external/asap/asap.c tests/asap_stimer_irq_bridge.inc > /tmp/asap-stimer-models.c
cc -std=c11 -D_POSIX_C_SOURCE=200809L -O2 \
  -I/external/asap -I/external/c012294 -Isrc/decoders/retro/atari8 \
  /tmp/asap-stimer-models.c /external/c012294/c012294.c \
  src/decoders/retro/atari8/atari8_pokey.c -lm -o /tmp/asap-stimer-models
/tmp/asap-stimer-models
```

Sondę rzeczywistego CPU można zbudować bez zmiany biblioteki:

```sh
cc -std=c11 -O2 -I/external/c012294 \
  tests/probe_atari8_sap_irq_reference.c /external/c012294/c012294.c \
  src/decoders/retro/atari8/atari8_cpu.c \
  src/decoders/retro/atari8/atari8_machine.c \
  src/decoders/retro/atari8/atari8_core.c \
  src/decoders/retro/atari8/atari8_pokey.c \
  src/decoders/retro/atari8/atari8_pcm.c \
  src/decoders/retro/atari8/atari8_sapb.c \
  src/decoders/retro/atari8/atari8_sapb_stream.c \
  src/decoders/retro/atari8/atari8_sap_stream.c \
  src/decoders/retro/atari8/atari8_sapr.c -lm -o /tmp/sap-irq-reference
/tmp/sap-irq-reference /external/Digital_Trash.sap 50 physical
/tmp/sap-irq-reference /external/Digital_Trash.sap 2679 physical
```

ASAP ma SHA-256 `08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72`;
C012294 korzysta z istniejącego przypięcia
`tests/atari8_pokey_reference_sources.json`. W odbiorze początkowa
kompilacja ASAP bez wymaganego makra POSIX nie przeszła; poprawiono
konfigurację, zachowując obcy kod.

Pełna próba trzech modeli z UBSan zakończyła się błędem w niezmienionym
konstruktorze ASAP: przesunięcie ujemnej wartości `-32` w tablicy sinc.
Pozostaje niepowodzeniem tego przebiegu. Końcowy build używa dla obcego
ASAP i dodatku tylko ASan, a dla osobnych obiektów Sauti i C012294
ASan/UBSan; przeszedł bez zmiany obcego źródła. Trwały test Sauti i jego
kontrola negatywna także używają ASan/UBSan. LSan był wyłączony.
Nie jest to pełny odbiór UBSan zewnętrznego ASAP. Nie powtarzano bramek
pięciu rodzin, ponieważ zmiany obejmują testy i dokumentację.

Dowody: `build/sap-native-irq-chronology/` — zamrożone źródła, trzy
początkowe ślady, pięć wariantów i `verified-diagnostic.json`;
`build/sap-stimer-irq-model-audit/` — `pilot.json`, `models-v2-failed.json`,
`models-v3.json`, CSV, `unit.json`, `negative-unit.json`,
`digital-trash-readonly/verified.json`, `permanent-witness-v2.json`,
`witness-controls-v2/verified.json`, `witness-negative-v2-verified.json`,
`full-time-witness-snapshot.json`, `full-time-*-exit.json`,
`clock-exit.json`, `verified.json` oraz logi. Starsze potwierdzenia krótkiej
sondy zachowano osobno; końcowy v2 dodaje mierzalny zakres czasu do JSON.
Muzyka, jej ślady, PCM i obce źródła pozostają poza Git. Zgodność całego
CPU/PCM i pełny cel pięciu rodzin pozostają otwarte.

Uzupełnienie 2026-12-21: `build/sap-irq-classification-audit/` zachowuje
przejściową sondę bez poprawki SKCTL, jej pełną bramkę SAP oraz kontrole.
Końcowe źródła, przypięty C012294, kontrole negatywne, krótkie i pełne
okna Digital Trash oraz 140 wyników korpusu są oddzielnie w
`build/sap-irq-baseline-audit/`: `snapshot.json`, `controls-verified.json`,
`short-verified.json`, `full-time-*-exit.json`, `inventory-report.json`.
`sap-gate-exit.json` i `verified.json` potwierdzają końcową bramkę
oraz zgodność źródeł i hashów wyników.
Te odbiory dotyczą sondy i obserwacji IRQ, nie zgodności całego PCM.

### Niezależna obserwacja zwykłego push po wdrożeniu STIMER — 2026-12-21

Sonda przyjmuje dodatkowy jawny profil `normal-push`:

```text
probe INPUT INTERVALS normal-push [SONG]
```

Wywołuje `atari8_sapb_open_mode` bez ustawiania diagnostycznych flag
STIMER w sondzie. Dzięki temu obserwuje model wybrany przez zwykły
odtwarzacz. Dotychczasowe profile `legacy` i `physical` zachowują swoje
znaczenie. To niskopoziomowy push: dla D+PLAYER używa jawnego istniejącego
frame-restart, nie deklaruje wyboru publicznego SDK service-stack.

Dwanaście porównań własnych programów D bez PLAYER sprawdza cały wynik
IRQST, pinu, wejścia IRQ CPU, mapowania chipów i podutworów względem
jawnego profilu fizycznego oraz niezależnego C012294. Sonda nadal nie
przekazuje stanu referencji do CPU i nie wstrzykuje faz liczników.

| Wynik zwykłego push | Przypadki | Znaczenie |
| --- | ---: | --- |
| Kod 0 | 9 | zgodne obserwowane aktywne IRQ: mono/stereo, drugi chip, lustra, oba chipy i wybór podutworu |
| Kod 2 | 2 | zachowane odmowy: brak krawędzi oraz brak krawędzi jednego włączonego chipu |
| Kod 1 | 1 | zachowana różnica zimnego początku: pierwsze IRQ referencji przy 249, natywne przy 252 |

Kod 1 zimnego początku nie jest zaliczeniem zgodności faz. Nowy test
sprawdza dla niego wyłącznie, że zwykłe API i jawny profil fizyczny
raportują identyczną, nadal otwartą rozbieżność. Pierwsza wersja nowego
bloku błędnie wymagała tu kodu 0/2, mimo wcześniejszej jawnej diagnostyki
0/1; jej nieudany log i źródła pozostały zachowane. Nie zmieniono modelu
POKEY, aby uzyskać zaliczenie.

Kontrola z dawnym `atari8_sapb.c` i nową sondą wykrywa cofnięcie zwykłego
push do legacy: w aktywnym przypadku rozchodzą się IRQST, pin i IRQ CPU.
Pełny sprawdzian narzędzia obejmuje 54 wywołania, w tym dotychczasowe
próby błędnych i nieaktywnych wejść. Przeszedł z ASan/UBSan i wyłączonym
LSan; oczekiwana kontrola negatywna zakończyła się kodem 1 bez błędu
sanitizerów. To rozszerzenie narzędzi testowych, bez zmiany dekodera.

Sprawdzian `check_atari8_sap_irq_reference.py` ma opcjonalne
`--report-jsonl NEW_FILE`. Tworzy wyłącznie nowy plik i zapisuje po każdym
wywołaniu argumenty, oczekiwany i rzeczywisty kod, stdout oraz stderr,
przed asercją. Pozostawia więc również rzeczywiste odmowy i błędy,
zamiast zamieniać je w ogólne zaliczenie.

Dowody: `build/sap-normal-push-irq-audit/`: pierwsza porażka i jej migawka;
`v2/` — odbiór poprawionego zakresu; `v3/` — `snapshot.json`,
`positive.jsonl` (54 wiersze), `negative.jsonl`, pełne logi,
`verified.json` i `promotion.json`. Referencja oraz binaria są poza Git.
Nie jest to niezależny wzorzec PCM ani pełny model sprzętowego startu.


### Rozdzielenie początków bez Init i po Init — 2026-12-21

[Nowa diagnoza resetu](ATARI8_SAP_RESET_CONTRACT.md) zachowuje wynik
249/252 i ujawnia dwa różne początkowe kontrakty zegara. Własny program
z SKCTL=0/hold/SKCTL=3 uzgadnia 37 konfiguracji, 403018 granic IRQ.
Zimne 38 przypadków pozostaje diagnostyką (34 różnice), bez wstrzykiwania
faz lub zastępowania realnych utworów danymi z dodanym prefiksem.
Kontrola dawnego wyboru legacy w zwykłym SAP odrzuca jeden kwalifikowany
przypadek: 308/283. Nie zmieniono rdzenia; niezależny fizyczny power-up
oraz zgodność całego PCM nadal pozostają otwarte.
