# RMT v2 — pełne okna wielu utworów przez publiczny SDK

2026-12-22, baza `f916ac0f`. Etap rozwija weryfikację v2 zgodnie z nowym
priorytetem. Nie zmienia biblioteki, POKEY, NASM ani ABI i nie zamyka
całej rodziny RMT. Dotyczy zdefiniowanego podzbioru v2 bez PLR/TUN.

## Dane i zakres

Nowy własny wzorzec ma trzy różne nuty, trzy ścieżki i trzy prywatne pętle
sekwencji zaczynające się w liniach 0/2/4. Stereo gra inną nutę na drugiej
kości. Pierwszy segment v2 jest bajtowo identyczny z wersją v1 poza numerem
formatu. RMX1 deklaruje `SONGS 3`, `DEFSONG 2` i trzy różne `TIME`:
37, 101 oraz 223 ms. NTSC i stereo są deklarowane w metadanych.
RUNAD wskazuje minimalny stub RTS, którego dekoder audio nie wykonuje;
wyświetlanie metadanych przez Atari DOS pozostaje poza tym wzorcem.

| Wymiar | Wartości |
| --- | --- |
| Wyjście | mono, stereo |
| Zegar | PAL, NTSC; v2 wybiera NTSC z RMX1, v1 przez jawną opcję |
| Częstotliwość PCM | 8000, 44100, 48000 Hz |
| Jawna mapa | `0,2,4`, `4,0,2` |
| Wybrany utwór | 0, 1, 2 oraz dodatkowo domyślne `DEFSONG 2` |

To **72 konfiguracje i 289080 ramek pełnego PCM na ścieżkę/backend**.
Nie dolicza się tu ponownych odczytów wykonywanych przez reset i seek.
Liczba ramek jest liczona niezależnie jako `floor(TIME_ms * rate / 1000)`;
przykład 37 ms przy 44,1 kHz wymaga 1631 ramek, nie zaokrąglenia w górę.
Wyniki C i rzeczywistego jądra NASM DAC są identyczne we wszystkich
przebiegach. C obu buildów ma ASan/UBSan, LSan wyłączono ze względu na ptrace.

Publiczny SDK otwiera pliki przez IO/registry i jawny kodek RMT. Sprawdzono:

- pełny PCM v2 w porcjach po 37 ramek względem v1 z jawną linią i długością,
  odczytywanego po 4096 ramek;
- zgodność tagów mapy, wyboru i domyślnego utworu z odpowiednim PCM;
- pełny domyślny utwór w porcjach po 257 ramek, także po zmianie kolejności mapy;
- dokładny seek do 0, 1, środka, ostatniej ramki i EOF, w tym częściowy odczyt ogona;
- odrzucenie seek za końcem bez nadpisania wyniku i bez zmiany następnego PCM;
- reset po EOF i ponowny pełny odczyt, stabilne EOF oraz nienaruszony bufor po EOF;
- niezerowe PCM i różne prefiksy wszystkich trzech utworów, niezależnie od długości.

## Niezależny oryginalny player

Opcjonalna sonda kompiluje przypięty ASAP i wykonuje oryginalny player
na równoważnym pierwszym segmencie v1. ASAP sam odkrywa trzy wejścia;
sonda wymaga mapy 0/2/4 i wybiera je publicznym `ASAP_PlaySong`.
Natywny dump dostaje pełne v2 i jawne linie. Wszystkie **12 porównań,
3072 logiczne wiersze rejestrów** zgadza się bajtowo, a wejścia są różne
również w tym niezależnym wykonaniu.

ASAP nie interpretuje tutaj RMX1. W NTSC jawnie wymuszamy jego konfigurację
dla równoważnego v1; nie jest to dowód deklarowanej przez ASAP konwersji
surowego formatu lub implementacji v2. Porównujemy logiczne wiersze,
nie czasy magistrali, analogowe PCM ani końce utworów. Rewizja i SHA-256
ASAP C/H są takie jak w [kontrakcie referencji](ATARI8_ASAP_REFERENCE_CONTRACT.md).
Tylko zewnętrzna jednostka ASAP ma wcześniejszy wyjątek `shift-base`.

## Kontrole i powtarzanie

Trzy rzeczywiste mutacje kopii dekodera są odrzucane: przypisanie wszystkim
utworom pierwszego TIME, wymuszenie domyślnego utworu 0 oraz aliasowanie
wszystkich linii odtwarzania na 0. Ostatnia zmienia jednocześnie v1 i v2,
więc wykrywa ją niezależny warunek różnych przebiegów, a nie samo ich
wzajemne porównanie. Niezależna sonda oryginalnego playera także odrzuca
aliasowanie: pierwszy utwór przechodzi, drugi ma inne rejestry.

Pierwszy pilot wzorca odrzucono: używał instrumentu z bezpośrednimi
częstotliwościami, więc różne nuty dawały ten sam początek sygnału.
Finalny wzorzec używa nut względnych. Zachowano pilot, źródło i błąd
warunku różności; nie wliczono go do odbioru.

```sh
sh tests/run_atari8_rmt_v2_tests.sh
# Opcjonalny niezależny oryginalny player:
RMT_V2_ASAP_DIR=/ścieżka/przypiętego/asap sh tests/run_atari8_rmt_v2_tests.sh
# Lub samo porównanie oryginału, z nowym katalogiem wynikowym:
python3 tests/probe_atari8_rmt_v2_map_reference.py /ścieżka/asap NOWY_KATALOG
```

Bramka v2 została dodana do zwykłej bramki RMT. Przeszedł jej samodzielny
przebieg z oboma backendami i włączonym porównaniem ASAP; nie powtarzano
całych kosztownych bramek pięciu rodzin dla zmiany samych testów.
Dowody lokalne: `build/rmt-v2-map-audit/final-v2/`, `gate-v2/`,
`reference-v1/`, `negative-v1/`, `reference-negative-v1/` i manifest odbioru.

Jawna mapa jest dostarczana przez aplikację. Wynik nie definiuje brakującej
automatycznej mapy RMX1 i nie rozszerza obsługi PLR/TUN. EOF dotyczy
zadanych TIME; nie dowodzi naturalnego zaniku dźwięku lub końca playera.
Niezależna kwalifikacja analogowego PCM i pełne v2 pozostają otwarte.
