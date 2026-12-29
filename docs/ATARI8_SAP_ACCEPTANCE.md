# SAP B/C/D/S/R w Sauti i MaktabaSauti

**Status 29.12.2026 — ukończony w opisanym zakresie.** Po pełnej
regresji SAP usunięto flagę EXPERIMENTAL i zmieniono opis kodeka.
Identyfikator `atari-sap-experimental` pozostaje dla zgodności z klientami.
Domyślny rejestr z nową flagą przeszedł test SDK w izolowanej kopii źródeł.
Oba zestawy zakończyły się bez błędów ASan i UBSan.

## Kryteria odbioru

- Domyślny wybór modelu musi działać dla B, C, D z PLAYER i bez niego,
  S oraz R. Sprawdzamy metadane, własność wejścia i długość.
- Dla skończonych przykładów wymagamy identycznego PCM z liniowym
  dekoderem natywnym do końca TIME lub danych R. Sprawdzamy też odczyt
  po seek, błędny seek bez zmiany pozycji, reset i powtarzalny EOF.
- Dla B/C/D/S niezależną kontrolą długości jest ASAP. Dla R czas wynika
  z liczby wierszy, FASTPLAY i zegara. Pole TIME jest informacyjne.
- Wymagamy regresji CPU, POKEY, błędnych wejść, awarii alokacji, testu
  domyślnego rejestru oraz kontroli ASan i UBSan.

## Pełne przebiegi przy 48 kHz

Sonda wybiera podutwór 0, pozostawia domyślny model SDK, nadpisuje
bufor źródłowy po otwarciu i czyta bloki do 257 ramek. Dla LOOP sprawdza
jeden deklarowany czas. Każdy kanał porównuje próbka po próbce.

| Źródło lokalne | Typ | Model SDK | Ramki PCM |
|---|---|---|---:|
| 07_zglos_sie_Ingame | B | standard | 6 931 296 |
| 12th_Warrior | C | standard | 7 180 320 |
| 1_bit_Synthetic | D | standard | 5 837 760 |
| Garfield_Part_2 | D | service-stack | 10 356 000 |
| Aquanaut | S | standard | 3 320 640 |
| face-reference.sapr | R | mono NTSC | 16 595 764 |
| bad_apple.sapr | R | stereo PAL | 1 444 021 |

Na bazie `0d2700f7` przeszło 51 665 801 ramek pierwszego odczytu.
Pięć czasów SAP zgadzało się z długością danych WAV z asapconv.
Osiem dodatkowych prób R przy 44,1 kHz przeszło dla PAL i NTSC, mono
i stereo, z TIME krótszym oraz dłuższym od danych. Dłuższy wariant
przekracza 10 sekund i sprawdza przewijanie wokół punktu kontrolnego.

## Powtarzanie

```sh
ASAN_OPTIONS=detect_leaks=0 make test-atari8-sap
make test-maktabasauti-sap
ASAN_OPTIONS=detect_leaks=0 python3 tests/check_atari8_sap_whole.py \
    build/sap-regression/public-service-stream "$ASAP_SRC/asapconv" --root build
```

Ostatnie polecenie wymaga lokalnych plików SAP w podkatalogu
`sap-fuzz-corpus` i obu plików SAP-R bezpośrednio w katalogu wejściowym.
Przebieg siedmiu źródeł używał sondy skompilowanej z `-O3`.
Próby syntetyczne R wchodzą do standardowej regresji. LSan wyłączono
ze względu na ograniczenie ptrace.

## Granice wyniku

Liniowy dekoder i SDK współdzielą emulację. Niezależny pomiar cyfrowy
C012294, zakres różnic z ASAP i wcześniejszy test początków 7921
podutworów opisuje [raport porównawczy](ATARI8_ASAP_SPECTRUM.md).
Pełne siedem przebiegów to próbka lokalnego zbioru. Wynik nie dowodzi
zgodności analogowego brzmienia ani zakończenia programów bez TIME.
