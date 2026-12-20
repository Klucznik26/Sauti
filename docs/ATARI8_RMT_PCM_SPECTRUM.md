# RMT/SAP — widmo PCM i faza próbkowania poly4

Stan: 2026-12-20, kod produkcyjny `72041c33`. Etap diagnostyczny,
bez zmiany dekoderów, resetu, miksera, ABI i progów odbioru.
Nowa opcjonalna sonda NumPy analizuje istniejące nagrania.
Wyniki nie zaliczają niezależnej zgodności PCM ani całego celu Atari.

Późniejsze [porównanie rzeczywistych śladów z C012294](ATARI8_POKEY_REAL_TRACES.md)
nie wykazało różnic cyfrowych dla tych czterech RMT po wspólnym,
kontrolowanym początku obu modeli. Nie odtwarza ono wewnętrznego resetu
ASAP ani nie rozstrzyga opisanych poniżej różnic fazy oryginalnego PCM.

## Zakres pomiaru

Sprawdzono cztery rzeczywiste wejścia z raportów obserwowanego ASAP:
trzy stereo i jedno mono, po sekundzie / 48 kHz. Każde ma cztery
warianty Sauti: default, timed, przybliżony INIT i obserwowany INIT.
Wszystkie 16 plików PCM zachowuje hashe odebranego v26 i prototypu v32.

Sonda kontroluje hashe modułu, źródeł ASAP, śladu i PCM oraz potwierdzenie
identyczności hooked/plain/asapconv. Ponownie porównuje hooked/plain
i dotychczasowe korelacje próbek. Nie dopasowuje opóźnienia, polaryzacji,
zegara ani gain. Miary widmowe są niewrażliwe na skalę; osobno podano RMS.

STFT ma symetryczne okno Hann 4096, krok 1024 i usunięcie średniej
każdego okna. Porównanie mocy obejmuje pasmo od 50 Hz; odstęp prążków
wynosi 11,71875 Hz. Dla sekundy są 43 pełne okna, obejmujące 47104 ramki;
ostatnie 896 ramek nie wchodzi do STFT. Obwiednia ma 50 koszyków AC RMS
po 20 ms i obejmuje całą sekundę. Stała/zerowa obwiednia nie otrzymuje
pozornej korelacji; cisza nie ma dominującej częstotliwości.

Poniższy wariant to timed z obserwowanym INIT. Kosinus mocy PSD/STFT
jest miarą diagnostyczną, **nie procentem zgodności**. Dominujący prążek
miksu nie musi odpowiadać nucie pojedynczego instrumentu.

| Nagranie | Korelacja próbek L / R | Kosinus średniego PSD L / R | Kosinus mocy STFT L / R |
| --- | --- | --- | --- |
| Quite a sad song | −0,244917 / −0,296729 | 0,990236 / 0,993025 | 0,957 / 0,954 |
| Yo Falcons | 0,175447 / 0,056087 | 0,596834 / 0,561853 | 0,589 / 0,498 |
| Im sure | 0,145090 / 0,043026 | 0,995025 / 0,997285 | 0,951 / 0,973 |
| Giana Sisters, mono | −0,608 | 0,999957 | 0,999 |

Różnica RMS wynosi około −0,50..−0,67 dB dla tych siedmiu kanałów.
Niska korelacja próbek sama nie rozstrzyga więc różnic widma.

## Izolacja wyjść i odtworzenie zapisów

Sondy lokalne wybierają wkład wyjściowy kanałów bez zatrzymywania timerów,
przerzutników, filtrów lub CPU. W Sauti wybierają poziom przed istniejącą
krzywą DAC; w oddzielnej kopii ASAP wkład `PokeyChannel_AddDelta`.
Nie używają publicznego mute ASAP: `PokeyChannel_SetMute` zmienia też
`tickCycle`, co mogłoby zmienić historię timera lub źródło filtra.
Izolowany sygnał Sauti nadal przechodzi przez nieliniową krzywą DAC;
suma osobnych renderów nie jest wzorcem pełnego miksu.

Kontrole wszystkich czterech modułów dały bitowo identyczny pełny miks
przy zachowaniu wszystkich kanałów oraz ciszę przy pominięciu wszystkich.
Każda obserwacja ASAP zachowała kompletny ślad zapisów i wywołań CPU.
W Yo Falcons osobno zmierzono osiem wkładów; głosy 1 i 5 były nieme.

| Głos Yo Falcons | Kosinus średniego PSD | Dominujący prążek Sauti / ASAP, Hz |
| --- | ---: | ---: |
| 2 | 0,999922 | 527,344 / 527,344 |
| 3 | 0,880024 | 175,781 / 175,781 |
| 4 | 0,579684 | 128,906 / 70,313 |
| 6 | 0,999981 | 527,344 / 527,344 |
| 7 | 0,779130 | 164,063 / 199,219 |
| 8 | 0,522164 | 128,906 / 70,313 |

Następnie odtworzono **cały obserwowany INIT i zapisy odtwarzania**
w natywnym POKEY/PCM, bez trackera RMT. Cztery pełne miksy i dwa izolowane
wkłady Yo Falcons dały bitowo takie samo PCM jak natywny timed RMT
z obserwowanym INIT. Cztery wejścia obejmują 550 wywołań playera i 9450
zapisów fazy odtwarzania. Różnice tych nagrań można więc odtworzyć bez
trackera Sauti. To zawęża diagnozę do niższej warstwy i jej początku;
nie dowodzi poprawności wszystkich efektów, podutworów ani pełnych TIME.

## Potwierdzony przykład aliasowania poly4

W głosie 4 Yo Falcons wybrano stały fragment: zegary 600000..710000
po początku odtwarzania, `AUDCTL=0`, `AUDF4=191`, `AUDC4 & $F0 = $C0`.
Timer ma okres `28 * (191 + 1) = 5376` zegarów. Obserwacje raw dały:

| Model | Powtarzany pięciobitowy wzór | Moc pierwszej / drugiej harmonicznej, DFT wzoru |
| --- | --- | --- |
| Sauti | 0, 1, 1, 0, 1 | 0,381966 / 2,618034 |
| ASAP | 0, 0, 1, 1, 1 | 2,618034 / 0,381966 |

Poly4 ma okres 15 zegarów; `5376 mod 15 = 6` i `gcd(15,5376)=3`.
Próbkowanie odwiedza tylko pięć pozycji. Różne klasy fazy mogą zatem
zmienić proporcję harmonicznych przy tych samych końcowych rejestrach
i okresie timera. Okres wzoru odpowiada około 65,976 Hz, druga harmoniczna
131,953 Hz. Wyjaśnia to kierunek zmiany dominującego pasma; nie dowodzi
podwojenia częstotliwości timera.

Zapisano 20 kolejnych próbek, cztery powtórzenia każdego wzoru. ASAP
obserwowano tuż przed kolejnym tickiem, Sauti próbkowano co 5376 zegarów.
Cykliczne przesunięcie nie zmienia podanych mocy DFT. Sprawdzono stałość
rejestrów i odstępy 5376. Sonda ASAP ma osobny licznik ramowy audio:
licznik CPU jest już przesunięty podczas końcowego generowania POKEY.

Obie sondy zachowały bitowo PCM i ślad ASAP. Dodatkowy build produkcyjnego
v26 potwierdził identyczne PCM oraz wszystkie surowe próbki Sauti.
Nie rozstrzygnięto, który początek odpowiada konkretnej sesji rzeczywistego
sprzętu. Ślad zapisów nie serializuje wewnętrznego resetu modelu ASAP.
Ten przykład nie wyjaśnia jeszcze wszystkich różnic głosów 3 i 7
ani pozostałych nagrań, profilów i zmian rejestrów.

## Kontrole SAP i dalsza praca

Pięć własnych programów SAP-B pozostawia stałe rejestry: poly4 na
szybkiej parze 3+4 dla AUDF 8/7 i 2/7, ton na parze 8/7 oraz wolny
poly4 z AUDF4 191 i 7. Kanały 1..3 są nieme; PLAYER wykonuje RTS.
INIT trzyma SKCTL w inicjalizacji przez 40 NOP-ów. Porównano po 43200
ramek po stałym pominięciu 100 ms, bez dopasowania.

W pięciu parach dominujący prążek jest identyczny, a kosinus średniego
PSD wynosi 0,999403..0,999998. Stałe ustawienia odtwarzają się znacznie
podobniej niż zmienne wejście Yo Falcons. To nie jest ogólny odbiór SAP.
Dalsza praca powinna uwzględnić początek POKEY i fazę przy zmianach routingu.
Nie należy dobierać fazy do najlepszego PCM ani zastępować sprzętowych
reguł zgodnością z pojedynczym emulatorem. Nadal obowiązują ograniczenia
[pięciu rodzin](ATARI8_AUDIO_STATUS.md) i [diagnozy INIT](ATARI8_RMT_OBSERVED_INIT.md).

## Odtwarzanie i dowody

NumPy jest potrzebny tylko do opcjonalnej analizy na hoście:

```sh
OPENBLAS_NUM_THREADS=1 python3 tests/probe_atari8_pcm_spectrum.py --self-test
OPENBLAS_NUM_THREADS=1 python3 tests/probe_atari8_pcm_spectrum.py /path/to/startup/report.json build/new-pcm-spectrum
```

Kontrole syntetyczne rozdzielają przeciwną fazę tego samego tonu,
inny ton i ciszę. Kontrole negatywne odrzuciły istniejący katalog,
brak potwierdzenia niezależnego PCM, zmieniony bajt natywnego PCM
i pusty raport.
Wszystkie 16 wierszy numerycznych zgadza się z wcześniejszym lokalnym
obliczeniem. Dla zmiany wyłącznie sondy i dokumentacji nie powtarzano
pełnych bramek rodzin.

Artefakty są w `build/rmt-pcm-spectrum-audit/`: `published-final-v26/report.json`,
`isolation/report.json`, `replay/report.json`, `steady-sap/report.json`,
`raw-alias-v2/report.json`, `raw-alias-v2/production-crosscheck.json`
i `probe-negative-controls-final.json`. Manifest `accepted-diagnosis.json`
przypina raporty, własne sondy i wejścia. Obce źródła, muzyka i PCM
pozostają poza repozytorium.
