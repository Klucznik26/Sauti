# SAP-D — model stosowy w automatycznym wyborze

Aktualizacja 27.12.2026. Dla B wprowadzono dodatkową próbę po powtarzających
się przekroczeniach terminów PLAYER. [Zasady wyboru](MAKTABASAUTI_API.md)
i [wyniki pomiarów](ATARI8_ASAP_SPECTRUM.md) uzupełniają poniższy opis
historyczny. Wybór dla D pozostał bez zmian.

Uwaga o późniejszym etapie: poniższy zapis odbioru auto zachowuje stan
commitu `5c6f9a6c`. [Domyślne format](ATARI8_SAP_FORMAT_DEFAULT.md) później
zastąpiło standard jako default SDK; jawne auto opisane tutaj nie zmienia się.

Stan: 2026-12-19. Etap rozszerza `sap.scheduler=auto` w publicznym SDK.
Domyślne `standard` i jawne tryby pozostają bez zmian. **Cały cel pięciu
rodzin i pełna niezależna zgodność brzmienia pozostają otwarte.**

<span style="color: #006A4E;">Ukończono: auto dla SAP-D z PLAYER wybiera
instrukcyjny service-stack po pełnym, ograniczonym preflight TIME,
z zachowaniem modelu w cache, seek/reset/repeat i poprawnym tagiem.</span>

## Zachowanie

Dotychczasowe auto potrafiło wybrać tylko standard lub legacy frame-restart.
Dla plików D z PLAYER wybiera teraz warstwę ABI usług zgodną z wcześniej
sprawdzonym modelem ASAP: rzeczywisty stos 6502, zachowane rejestry i flagi,
odziedziczony I i żywy stan niedokończonych wywołań. Nie włącza przy tym
eksperymentalnego czasu STIMER ani slow IRQ POKEY.

Wybór wynika z TYPE D i obecności PLAYER, a nie nazwy lub sumy konkretnego
utworu. Przed przyjęciem pliku wykonywany jest jeden pełny preflight
zadeklarowanego TIME. Błędu modelu nie ukrywa próba innego schedulera.
Nie zmienia się modelu w trakcie odtwarzania.

Pozostałe typy zachowują poprzednie reguły auto: B może przejść na legacy
frame-restart tylko po błędzie budżetu; C, S i D bez PLAYER pozostają przy
standard, a R pomija selekcję wykonawczą. Stare prywatne selektory zwracające
wyłącznie bool zachowują poprzednie zachowanie. Nowy selektor wewnętrzny
zwraca również flagę modelu. Prywatny cache zapamiętuje ją obok restart,
a jego trafienie zachowuje `info.stack_service` strumienia natywnego.
SDK otwierające auto odczytuje ten sam rodzaj informacji ze swojego
strumienia, a tag `sap.scheduler.selected` zwraca `service-stack`.
Publiczny SDK nie wprowadza globalnego cache decyzji. Publiczne struktury
i numer ABI MaktabaSauti nie zmieniły się.

Nadal wymagany jest poprawny TIME mieszczący się w `sap.preflight_limit_ms`
(domyślnie 600000). Brak, niepoprawny lub zbyt długi TIME oznacza odmowę
auto, a nie częściowy preflight. TIME 0 jest natychmiastowym EOF.
Jawne `service-stack` nadal pozwala odtwarzać bez TIME, z nieznaną długością.

## Odbiór

| Dowód | Faktyczny zakres |
| --- | --- |
| Pełna bramka SAP | ASan/UBSan/LeakSanitizer: CPU/IRQ/NMI, B/C/D/S/R, GTIA/COVOX, adaptery, 200 równoległych sesji, dotychczasowe wzorce ASAP i replay RMT/SAP |
| SDK jawne/auto | 52 konfiguracje, 1283200 ramek push-reference na pierwszy przebieg: PAL/NTSC, mono/stereo, 8/48/192 kHz, domyślny podutwór 1, odczyty po 37, własność wejścia, tagi, seek/reset, deklarowany EOF i repeat. Model auto daje dokładny PCM jawnego modelu stosowego |
| Końcowe kontrole auto | Osobny końcowy przebieg tych 52 konfiguracji z sanitizerami sprawdza ponadto limit TIME, zero/brak TIME, każdą wymaganą alokację oraz JAM w INIT, pierwszym PLAYER i dopiero późniejszym PLAYER. Wszystkie błędy pozostają błędami |
| Cache | Native auto D: cold/hit zachowują flagę service, pełny PCM, reset i seek. Izolowany mutant odrzucający flagę na hit jest wykrywany przez sam ten test |
| Rzeczywisty korpus | 657 plików D z PLAYER, wszystkie 707 jawnych wejść: pełny preflight i porównanie 37 początkowych ramek z jawnym modelem. Nie było błędów ani pominiętych wejść |

Korpus miał 98890341 ms TIME, czyli około 27,47 godziny i 791122728
**policzonych ramek preflightu** przy 8 kHz. To nie pełny wyrenderowany PCM.
Łącznie porównano po 26159 początkowych ramek w każdej z dwóch ścieżek.
Korpus wykonano w O2 bez sanitizerów, z limitem jednej godziny na utwór.
Dwa pliki przekraczają domyślny limit 10 minut: Big_2 (635890 ms) oraz
Smoke_on_the_Water_2 (638710 ms). W auto wymagają podniesienia limitu;
nie rozszerzono go domyślnie.

Pełny rzeczywisty PCM i cykl życia odebrano dodatkowo przez SDK:

| Plik / wejście | Częstotliwość | Ramki | Tryb |
| --- | ---: | ---: | --- |
| Vaxeen Photographic / 0 | 48000 | 7338240 | auto |
| Microx / 3 | 8000 | 110640 | auto i kontrola jawnego service-stack |
| Microx / 4 | 8000 | 256240 | auto |

Każdy przebieg sprawdza tagi, własność wejścia po jego wyzerowaniu,
porównanie pełnego PCM z natywnym push, checkpoint/fresh seek, nieudany
seek bez utraty pozycji, reset i deklarowane EOF. To natywny Sauti kontra
SDK Sauti, nie niezależny wzorzec próbek. TIME LOOP nie jest naturalnym
końcem; powtórzenie całego utworu pozostaje osobną opcją.

## Odtwarzanie, wznowienie i ograniczenia

Pełną bramkę uruchamia `tests/run_atari8_sap_tests.sh`. Rozszerzony
`probe_maktabasauti_sap_service` przyjmuje opcjonalne `--auto` po
dotychczasowym `--declared-time`; stare wywołanie nadal oznacza jawny model.
Do całego zewnętrznego archiwum służy `probe_atari8_sap_auto_model` oraz:

```sh
python3 tests/probe_atari8_sap_auto_corpus.py /external/asma \
  /path/to/corpus-probe build/new-sap-auto-corpus --workers 8
```

Driver zapisuje osobne logi i JSON każdego wejścia. Opcja
`--resume-snapshot` weryfikuje tożsamość sondy/źródeł, wejść i logów przed
ponownym użyciem ukończonych wyników. Zachowuje także niepowodzenia;
przerwane zapisy nie są dowodem zaliczenia. Odbiór celowo wznowiono po
212 ukończonych wejściach, zwiększając liczbę procesów z 2 do 8. Żaden
zaakceptowany wynik nie został nadpisany; wszystkie 707 źródeł i snapshot
sondy zweryfikowano ponownie po zakończeniu.
Wznowienie przez snapshot wymaga zachowania godzinnego limitu tego odbioru.

Zmiana dotyczy selekcji i przenoszenia flagi, nie implementacji backendu
stosowego, CPU, POKEY ani PCM. Dopasowanie jego ABI do oryginalnego ASAP
ma wcześniejsze oddzielne testy. Nowa funkcja nie rozstrzyga niezależnej
zgodności brzmienia, wszystkich timingów sprzętowych ani braków innych rodzin.

Dowody lokalne: `build/sap-auto-service-audit/full.log`, `native.log`,
`service-final-v2.log`, `corpus/report.json`, logi `photographic-public`
i `microx-*`, `source-snapshot.json`, `restart-control.json` oraz
`mutant-cache.log`. Wcześniejszy błąd przygotowania testu usuwającego TIME
z LOOP pozostawiono w `service-final.log`; nie jest zaliczonym odbiorem.
Końcowy manifest to `build/sap-auto-service-audit/accepted-evidence.json`,
SHA-256 `be4dde5716a19d8e3a97f956017a3ba17a0d4d0ddae5574e39230fd4e7a68d3f`.
