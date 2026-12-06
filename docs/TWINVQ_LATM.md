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
