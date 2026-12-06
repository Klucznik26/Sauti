# TwinVQ AOT 7 — LOAS/LATM

Data: 2026-12-06. Baza: `ac6bfc4`. Gałąź robocza `feature/twinvq-memory`.
**Status: PASS na Fedorze (c977029): test-aac-twinvq, test-aac-latm, test-bsac-latm, git diff --check bez komunikatów.**

## Zakres

- Jeden program, jedna warstwa, allStreamsSameTimeFraming=1, audioMuxVersion 0/1, od 1 do 64 podramek.
- ASC AOT 7: mono/stereo, ramki 1024/960, 13 standardowych indeksowanych częstotliwości (również jawne częstotliwości odpowiadające tabeli). Bez zależności od kodera bazowego, PCE, extensionFlag i skalowalnych warstw.
- frameLengthType 0 (długość zmienna w PayloadLengthInfo, w tym 255 jako kontynuacja) oraz 1 (stała, 20–531 bajtów). Zob. ISO/IEC 14496-3:2009, 1.7.3.2, strony 74–75, https://csclub.uwaterloo.ca/~pbarfuss/ISO14496-3-2009.pdf#page=88 .
- Wewnętrzny nagłówek silnika 103/0x17, ten sam co dla TwinVQ w MP4. Konwerter do prawdziwego ADTS odmawia AOT 7.
- Powtarzany StreamMuxConfig i useSameStreamMux; nowa konfiguracja TwinVQ jest publikowana dopiero po poprawnym rozpakowaniu elementu, wraz z otherData i kontrolą maksymalnie 7 bitów wyrównania.
- Zmiana StreamMuxConfig podczas odtwarzania TwinVQ w LOAS jest odrzucana. Brak zmian algorytmu dekodowania PCM.

## Testy odbioru

```sh
git fetch origin
git switch feature/twinvq-memory
git pull --ff-only
make test-aac-twinvq
make test-aac-latm
make test-bsac-latm
git diff --check main...HEAD
```

Nowe testy: 432 poprawne wektory transportowe (416 konfiguracji częstotliwości/kanałów/ramki/wersji/typu/sygnalizacji częstotliwości, 14 długości, 2 przypadki 64 podramek), 8 odmów nieobsługiwanych konfiguracji i test pojemności. Ponadto 56 strumieni LOAS z 7 istniejących fixture TwinVQ: wersje 0/1, typy długości 0/1, 1/4 podramki, konfiguracja powtarzana i pomijana, jawne/indeksowane częstotliwości, otherData. Kontrola identycznych bajtów AU, wewnętrznego nagłówka, odmowy konwersji do prawdziwego ADTS, odrzucenia uciętego elementu i niedostatecznej pojemności bez publikacji konfiguracji, publicznego PCM względem zapisanej referencji, metadanych, EOF, seek i reset.

## Ograniczenia

Nie są to niezależnie pozyskane pliki LOAS TwinVQ: testy przepakowują istniejące AU, sprawdzając je wobec zapisanej referencji PCM. Nie zweryfikowano jeszcze MPEG-TS LATM (korzysta z tego samego konwertera), nieprzewijalnego wejścia, zmian konfiguracji, wszystkich kombinacji długości i przypadków uciętego końca strumienia. CRC konfiguracji jest odczytywane i pomijane jak w dotychczasowym parserze, nie sprawdzane. Warianty ER TwinVQ, skalowalne TwinVQ, EPMux i LATM wielowarstwowy pozostają poza zakresem.

## Wynik odbioru na Fedorze (2026-12-06)

432 poprawne wektory transportowe, 8 odmów, 56 strumieni LOAS i 680 elementów: PASS, w tym PCM/seek/reset. Regresje TwinVQ (7 fixture, 15000 losowych jednostek, alokator) oraz AAC LATM: PASS. BSAC LATM: 192 konfiguracje stałej długości i 624 pozostałe konfiguracje: PASS. ASan/UBSan bez zgłoszonych błędów; git diff --check main...HEAD bez komunikatów. Wyniki z terminala użytkownika. Sesja odbioru 1/3 przed kolejnym scaleniem; dalsze prace na feature/twinvq-memory.


## Pakiet 2 — MPEG-TS, wejście nieprzewijalne, uszkodzenia (PASS)

Trzy etapy na tej samej gałęzi, bez scalania z main:
1. `6fe8781`: niezależny generator opakowania MPEG-TS (PAT/PMT z CRC32 MPEG, PES o jawnej długości, adaptacja i podział na pakiety). 168 strumieni (56 wcześniej sprawdzonych LOAS × 188/192/204 B), kontrola PCM względem 7 fixture, metadanych, EOF, seek i reset. Używa dotychczasowego demultipleksera TS. Dla 204 B nie testuje korekcji zewnętrznego RS; dla M2TS nie testuje znaczenia znaczników czasu.
2. `c1786f1`: 56 strumieni LOAS bez seek/size, callback odczytu po najwyżej 5 B, PCM, EOF, odmowa seek/reset i bilans własności pamięci. Osobny strumień ponad 32 KiB, powtórzenie istniejących AU bez resetowania dekodera, okresowe WOULD_BLOCK po otwarciu, porównanie bitowe float PCM z bezpośrednim dekoderem i kontrola stałej liczby żywych alokacji. Nie jest to pomiar maksymalnej liczby bajtów RAM ani niezależna referencja dla powtarzanych AU.
3. `36f814f`, `c18ef80`, `2be6033`: po rozpoznaniu TwinVQ skan LOAS nie zatwierdza krótszej długości jako kompletnej przy ucięciu/uszkodzeniu lub zmianie konfiguracji. Błąd ma zostać zgłoszony przez read; brak automatycznego pomijania uszkodzonych elementów. W TS po pierwszym poprawnym elemencie TwinVQ niepoprawne elementy ES są odrzucane na etapie budowy indeksu, zamiast cichego usuwania. 294 przypadki: 7 uszkodzeń/zmian × 14 konfiguracji × 3 ścieżki (LOAS przewijalny/nieprzewijalny, TS). Kontrola poprawnego prefiksu, typu błędu i lepkiego błędu, resetu na wejściu przewijalnym oraz odmowy otwarcia TS.

### Odbiór pakietu 2

```sh
git pull --ff-only
make test-aac-twinvq
make test-aac-latm
make test-bsac-latm
make test-maktabasauti-aac-stream
git diff --check main...HEAD
```

Wyniki pakietu 1 pozostają zapisane powyżej. Pakiet 2 przeszedł testy na Fedorze (197cfe6). TS nadal indeksuje/buforuje cały strumień; test wejścia na żywo dotyczy LOAS, nie TS. Nie zmieniano wspólnej obsługi continuity_counter, uciętych pakietów TS, PES, resynchronizacji innych profili ani CRC StreamMuxConfig. Nie obiecuje się odzyskania PCM po uszkodzeniu lub zmianie konfiguracji. ER TwinVQ, warstwy skalowalne i niezależne pliki referencyjne LOAS/TS nadal otwarte.

Sesja odbioru 2/3 przed scaleniem zaliczona.

### Wynik odbioru pakietu 2 (2026-12-06)

Log terminala użytkownika, commit 197cfe6: test-aac-twinvq PASS, 168 strumieni MPEG-TS, 56 nieprzewijalnych LOAS, 294 przypadki uszkodzeń, długi strumień 36270 B / 360 AU / 663 WOULD_BLOCK, stała liczba żywych alokacji. Poprzednie testy 432 wektorów i 56 strumieni LOAS (680 elementów), 7 fixture oraz 15000 losowych jednostek również PASS. test-aac-latm PASS, test-bsac-latm 192+624 konfiguracji PASS, test-maktabasauti-aac-stream PASS (0 failures). ASan/UBSan bez zgłoszonych błędów. git diff --check wykazał wyłącznie końcową spację w dokumentacji, usuniętą w tym commicie; ponowna kontrola pozostaje do wykonania. Nie scalano z main.
