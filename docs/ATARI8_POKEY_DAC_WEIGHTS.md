# POKEY — rozdzielenie wag DAC od cyfrowej sumy głośności

Stan: 2026-12-20. Pierwotna diagnoza dotyczy opublikowanego kodu
`540fc2e2`; opisaną poniżej implementację wag odebrano dla pięciu rodzin.
Nie oznacza to ukończenia ich całej obsługi ani odbioru pełnego toru analogowego.

## Źródło i pomiar statyczny

[Altirra Hardware Reference, wydanie 2026-01-02, E.2, s. 511–512](https://www.virtualdub.org/downloads/Altirra%20Hardware%20Reference%20Manual.pdf#page=512)
opisuje przybliżone spadki napięć bitów DAC: 0,12/0,26/0,56/1,12 V.
Wagi należy zsumować przed wspólną nieliniowością. Krzywa jest modelem
przybliżonym, a nie gwarancją identycznego wyjścia każdego egzemplarza.

W kodzie z pierwotnej diagnozy Sauti sumowało czterobitowe **liczby** głośności w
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


## Implementacja wag DAC — odbiór w toku

Nowa prywatna funkcja `atari8_pcm_pokey_dac` zachowuje osobne bramki
czterech kanałów: surowe wyjście, XOR zatrzasku filtra dla kanałów 1/2
oraz obejście bramki w volume-only. Jądro `sauti_pokey_dac_weight`
sumuje wagi bitów 6/13/28/56; wynik 0..412 indeksuje wspólną tablicę
413 poziomów. Krzywa jest wygenerowana jako `65535*f(w/412)/f(1)`,
z `f(x)=x` dla `x<=0,14`, a dalej
`f(x)=0,14+(1-exp(-2,85*(x-0,14)))/2,85`, po zaokrągleniu do U16.
Nie ustawia się fazy, polaryzacji ani gain na podstawie utworu.

Zachowano dodatnią skalę 0..65535 i dotychczasowe maksimum integratora.
Nie odwrócono znaku względem GTIA/COVOX ani nie skalibrowano ich amplitudy.
Ich dotychczasowe mieszanie po krzywej POKEY pozostaje osobnym etapem,
a podpisana ścieżka COVOX nadal pozwala na znoszenie przed obcięciem.
Cyfrowe `atari8_pokey_level`, stara tablica 61 poziomów oraz jawna liniowa
ścieżka PCM zachowują poprzednią semantykę. Nie zmieniono timerów,
rejestrów, publicznych struktur ani ABI.

SDK wybiera jądro NASM x86-64, a `PORTABLE=1` jego odpowiednik C.
Samodzielna kompilacja źródeł bez nowego obiektu używa tej samej małej
wersji C; makro `SAUTI_POKEY_DAC_EXTERNAL` wybiera obiekt zewnętrzny.
Oba warianty liczą tę samą funkcję. Interfejs przyjmuje cztery spakowane
bajty AUDC i maskę bramek; asembler nie zależy od offsetów struktur.
To nowe jądro obliczeniowe, bez przepisywania działającego sekwencera C.

Nowy tor jest podłączony do RMT, wykonywanego SAP, SAP-R/LZSS, obu
ścieżek VGM i PCM rodziny MPT. Odczyty wykonują go przed integracją
na istniejącej osi czasu. Zmiana barwy/amplitudy PCM jest zamierzona;
zachowanie starego hashu nie jest kryterium odbioru nowego DAC.

| Kontrola | Zweryfikowany wynik |
| --- | --- |
| Jądro NASM i portable z ASan/UBSan | po 16777216 profili; wszystkie czwórki głośności, volume-only i bramki; wyższe nieistotne bity nie zmieniają wyniku |
| Wrapper i krzywa względem niezależnego wzoru | 65536 czwórek oraz kombinacje XOR filtrów; rozdzielone wcześniej zlane poziomy |
| RMT/SAP/LZSS/VGM i zegar | ukończone standardowe regresje z ASan/UBSan; w samodzielnych sondach wymuszono zewnętrzny NASM DAC |
| Pełna rodzina MPT | osobno NASM i portable, oba kod 0, z ASan/UBSan |
| Rzeczywiste RMT | cztery źródła, po 47232 ramki pierwszego odczytu, dokładny seek do 15488 i 0; ASan/UBSan; to nie pełne TIME ani EOF |
| Rzeczywisty SAP-D | cztery pełne deklarowane TIME, 7815760 ramek, całe PCM SDK/push, własność wejścia, tagi, seek/reset i EOF |
| Rzeczywisty VGM/VGZ | 30 źródeł, 42 pełne konfiguracje, 84 przebiegi SDK, 23432760 ramek obu kontenerów; identyczne bajty VGM/VGZ, seek/reset/EOF i ponownie sprawdzone niezależne długości WAV libvgm |
| Rzeczywisty LZSS | 96 strumieni na sześciu wejściach, 240 przebiegów adapterów i 51554720 ramek; wszystkie warianty danego wejścia mają identyczne PCM, seek/reset/EOF i bilans alokacji |

Pierwsze łączne `make -j5 test-atari8-pokey-formats` zakończyło się
kodem 2 wyłącznie na starym hashu PCM MD2. Wynik pozostaje błędem tego
przebiegu. Oryginalny player 6502 wygenerował nowe wzorce: zmieniło się
siedem hashów PCM, a wszystkie pozostałe sześć pól każdej z dziesięciu
konfiguracji jest identyczne. Nie użyto natywnego wykonawcy do generacji.
Pełną rodzinę MPT powtórzono na poprawionych testach dla obu backendów.
Pozostałe cztery rodziny i zegar ukończyły poprzedni przebieg poprawnie;
zweryfikowano identyczność źródeł DSP między obiema migawkami.

Sonda statyczna wypisuje teraz zarówno starą kolumnę
`legacy_uniform_u16`, jak i `weighted_u16` oraz surowe ujemne S32 C012294.
Dla `[8,0,0,0]` otrzymano 19338, a dla `[3,3,1,1]` — 17266, zamiast
wspólnego 18970. Wszystkie 65536 wyników nowej ścieżki są zgodne
z niezależnie liczonym wzorem. Po jawnej normalizacji modułów największa
różnica względem C012294 to 4,565e-5: obejmuje jego odrębne stałe
wzmocnienie przybliżonej krzywej i kwantyzację. Nie jest to tolerancja
całego PCM ani dopasowanie skali do muzyki.

Standardowe bramki, nowe jądra i rzeczywiste RMT używały ASan/UBSan
bez LeakSanitizera. Pełne rzeczywiste SAP/VGM/LZSS to osobne zoptymalizowane
sondy O2 bez sanitizerów. Te porównania SDK z natywnym torem nadal mają
wspólny renderer. Nie zaliczają analogowego wyjścia sprzętu, rzeczywistego
początku, stopni wzmacniacza ani całych korpusów MD1/MD2 na nowym DAC.

Dowody: `build/pokey-dac-implementation/source-snapshot.json`,
`snapshot-v2.json`, `snapshot-portable.json`, `kernel-tests.json`,
`md2-golden-refresh.json`, `core-verified.json`, `weighted-reference.json`,
`weighted-reference.csv`, `real-rmt/`, `real-sap/`, `real-vgm/`,
`real-lzss/` i `real-verified.json`. `verify-real.py` ponownie odczytał
wszystkie wyniki, PCM, stare wzorce czasu oraz zamrożone źródła i programy.
Narzędzie izolacji głosów RMT dostosowano do nowego miejsca pobierania DAC;
cztery jego warianty kompilują się, a trzy testy routingu przechodzą.
Muzyka i obcy kod pozostają poza repozytorium.

## Pełne okna MD1/MD2 na ważonym DAC — 2026-12-21

Zakończono nowe, niekorzystające ze starych zaliczeń przebiegi na NASM DAC,
z dotychczasowymi pełnymi oknami TIME, limitem 100000 PLAY i 1800 s na
wejście. W MD1 działa też opublikowana obsługa zarezerwowanego ogona track0.
Każdy wynik, log, źródło, obraz banku i przypięte narzędzie zweryfikowano
ponownie po zakończeniu.

| Rodzina | Dostępne wejścia | Profile | Ramki pierwszego odczytu PCM | Granice |
| --- | ---: | --- | ---: | --- |
| MD1 | 177/177 przeszło | PAL, 48 kHz | 1152965538 | 145 pełnych okien TIME do limitu, 8 STOP, 23 track0, 1 track0-reserved |
| MD2 | 40/40 przeszło | 80 przebiegów PAL/NTSC, 48 kHz | 520478644 | 20 skończonych granic, 60 pełnych okien do limitu |

Dla NTSC zachowano ten sam zakres wywołań muzyki na dokładnej siatce
NTSC; nie jest to identyczna długość w sekundach jak w PAL. Próby
porównują całe PCM publicznego SDK z oryginalnym kodem 6502 wykonywanym
na CPU Sauti oraz sprawdzają własność wejścia, porcjowanie, seek/reset
i końcową granicę. To nie jest niezależny model analogowego brzmienia.

Oba sterowniki zachowały końcowy kod **1**, ponieważ raportują również
znane niekompletne konwersje referencji: MD1 `Artic_2.sap` i MD2
`Jogurt.sap`. Tych plików nie policzono jako zaliczonych wejść. Nie ma
błędu odtwarzania wśród dostępnych 177+40 wejść, ale nie jest to zielony
odbiór wszystkich źródeł. Pełny dispatcher, pozostałe warianty i niezależne
brzmienie nadal wymagają pracy.

Dowody: `build/md1-reserved-implementation/full-time-md1/`,
`full-time-md1-exit.json`, `full-time-verified.json` oraz
`build/md2-weighted-time-audit/full-time-md2/`, `exit.json`,
`full-time-verified.json`, `verify-full-time-both.py`. Logi, oryginalne
potwierdzenia kodu 1 i dwa błędy konwersji pozostają zachowane.

## LZSS: domknięty zestaw ośmiu wejść — 2026-12-21

[Uzupełnienie Dimos/Perplexity](ATARI8_LZSS_V48_CORPUS.md#uzupełnienie-dwóch-źródeł-na-ważonym-dac--2026-12-21)
dodało pełne TIME dwóch brakujących wejść na aktualnym NASM DAC:
32 strumienie, 80 adapterów i 1636520 ramek SDK, wszystkie zgodne
z kanonicznym SAP-R. C012294 dodatkowo uzgodnił pełne 9069840 zegarów
obu zrzutów po kontrolowanym początku. Z zachowanym przebiegiem sześciu
źródeł daje to 128 strumieni, 320 adapterów i 53191240 ramek ważonego PCM.
Nie zmieniono źródeł dekodera; nowe przebiegi są O2 bez sanitizerów.
Ograniczenia zrzutu raz na klatkę i niezależnej analogowej zgodności
pozostają otwarte.
