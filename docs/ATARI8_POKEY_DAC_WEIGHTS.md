# POKEY — rozdzielenie wag DAC od cyfrowej sumy głośności

Stan: 2026-12-20. Potwierdzono ograniczenie obecnego miksera; kod
produktu pozostaje bez zmian. To diagnoza kolejnego kroku, nie odbiór
niezależnego PCM ani ukończenie pięciu rodzin.

## Źródło i pomiar statyczny

[Altirra Hardware Reference, wydanie 2026-01-02, E.2, s. 511–512](https://www.virtualdub.org/downloads/Altirra%20Hardware%20Reference%20Manual.pdf#page=512)
opisuje przybliżone spadki napięć bitów DAC: 0,12/0,26/0,56/1,12 V.
Wagi należy zsumować przed wspólną nieliniowością. Krzywa jest modelem
przybliżonym, a nie gwarancją identycznego wyjścia każdego egzemplarza.

Sauti obecnie sumuje czterobitowe **liczby** głośności w
`atari8_pokey_level()`, a następnie indeksuje `atari8_pokey_curve[61]`.
Komentarz tablicy jawnie określa wagi jako jednolite. Traci się więc
rozkład bitów przed krzywą; nie da się go odzyskać z końcowej sumy.
Przypięty C012294 stosuje natomiast wagi bitów 6/13/28/56 w jednostkach
0,02 V i tablicę wspólnej krzywej dla sumy 0..412.

Nowa sonda `tests/probe_atari8_pokey_dac_weights_reference.c` wystawia
wszystkie 65536 czwórek głośności jako stałe kanały volume-only.
Sprawdza cyfrową sumę Sauti i zapisuje rzeczywiste poziomy obu modeli.
ASan/UBSan przeszły; LSan był wyłączony. Oddzielne obliczenie wzoru E.2
odtworzyło każdy poziom C012294 po jego zaokrągleniu.

| Czwórka głośności | Suma Sauti | Waga modelu E.2, jednostki 0,02 V |
| --- | ---: | ---: |
| 8, 0, 0, 0 | 8 | 56 |
| 3, 3, 1, 1 | 8 | 50 |

Obie czwórki mają w Sauti ten sam wpis 18970/65535. Spośród 61 możliwych
sum aż 57 łączy różne wagi modelu. Największa różnica znormalizowanej
amplitudy względem przybliżenia wyniosła 0,0290575 dla `[3,3,3,3]`:
Sauti 0,4236667, model 0,3946092. To różnica amplitudy statycznej,
nie procent poprawności, korelacja muzyki ani błąd pomiaru sprzętowego.
Podano oryginalne dodatnie U16 Sauti i ujemne S32 C012294; porównanie
dotyczy jawnie ich znormalizowanych modułów, bez dopasowania polaryzacji.

## Następny krok i ograniczenia

Przed filtrem analogowym trzeba zachować informację o aktywnych wagach
każdego kanału. Cyfrowa suma pozostaje przydatna do dotychczasowych
porównań, ale nie wystarcza do dokładniejszego DAC. Zmiana wspólnego
toru wymaga odbioru RMT, SAP, LZSS, VGM i całej rodziny MPT, w tym
samplera oraz mieszania GTIA/COVOX. Nadaje się tu niewielkie nowe jądro
obliczeniowe NASM z odpowiednikiem portable; nie wymaga przepisywania
istniejącego sekwencera ani CPU.

Nie należy utożsamiać tej poprawki z pełnym torem analogowym: fizyczny
znak wyjścia, stopnie wzmacniacza, faza początku i resampling wymagają
osobnego rozstrzygnięcia. Dotychczasowe niezależne wyniki cyfrowe nie
potwierdzały DAC i pozostają dowodami swojego zakresu.

Odtwarzanie statycznych danych, z zewnętrznym przypiętym C012294:

```sh
cc -std=c11 -O1 -g -fsanitize=address,undefined -no-pie \
  -Isrc/decoders/retro/atari8 -I/path/to/pinned-c012294 \
  tests/probe_atari8_pokey_dac_weights_reference.c \
  src/decoders/retro/atari8/atari8_pokey.c \
  src/decoders/retro/atari8/atari8_pcm.c \
  /path/to/pinned-c012294/c012294.c -lm -o /tmp/pokey-dac-probe
ASAN_OPTIONS=detect_leaks=0 /tmp/pokey-dac-probe > /tmp/pokey-dac-levels.csv
```

Sonda raportuje dane diagnostyczne, nie uznaje obecnego miksera za zgodny.
Dowody lokalne: `build/pokey-dac-weight-audit/source-snapshot.json`,
`levels.csv`, `stderr.log` i `report.json`. Zmrożono źródła i program;
obcy kod nie trafia do Git ani biblioteki Sauti.
