# SAP — aktywne przerwania timerów w rzeczywistych śladach

Stan: 2026-12-20, produkcyjny rdzeń POKEY v48, baza `aa358f34`.
Rozszerzono opcjonalną sondę porównawczą; kod dekoderów pozostaje bez zmian.

Późniejsza [diagnoza rzeczywistego CPU i STIMER](ATARI8_SAP_IRQ_CHRONOLOGY.md)
zawiera niezależną obserwację IRQ w działającym SAP-D. W Digital Trash
ujawniła różnice domyślnego legacy oraz zgodność jawnego fizycznego STIMER
w badanym oknie. Poniższe odtwarzanie śladów nadal ma własny, kontrolowany
początek; nie jest zamiennikiem tamtego testu CPU.

## Co sprawdzono

Poprzednie siedem śladów RMT/SAP-D miało wyłączone IRQEN. Zgodność ich
IRQST nie potwierdzała aktywnego IRQ. Nowe przechwyty z przypiętego ASAP
obejmują trzy rzeczywiste utwory PAL, wejście 0, po żądanej sekundzie
mono/48 kHz. W każdym PCM observed/plain/asapconv jest identyczne.
ASAP kończy pełną klatkę, więc ślady zawierają też końcowy nadmiar zegarów.

| Utwór | Typ SAP | Timer | Zapisy POKEY | Zegary śladu | Asercje IRQ | Zegary aktywnego IRQ |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Mental Age Demo | B | 4 | 1018 | 1813968 | 141 | 1764 |
| Digital Trash | D | 1 | 36299 | 1778402 | 9073 | 483111 |
| Cool Emotion — Intro | D | 2 | 21123 | 1778401 | 5576 | 132936 |

W sumie: 58440 zapisów, 5370771 zegarów i 14790 asercji. Wszystkie
obserwacje Sauti/C012294 są zgodne. Liczniki dotyczą rzeczywistego stanu
pinu wzorca po każdym zegarze, a nie samego niezerowego IRQEN.

Sonda zachowuje osiem poprzednich sygnałów: cztery wyjścia, dwa filtry,
IRQST timerów oraz cyfrową sumę głośności. Dziewiąty bit (`256`) oznacza
różnicę fizycznej linii IRQ. Dodatkowo po każdym zapisie, przed następnym
zegarem, osobno sprawdza IRQST i pin IRQ. Jest to istotne przy IRQEN:
potwierdzenie statusu jest natychmiastowe, a opuszczenie pinu opóźnione.
JSON zawiera dziewięć liczników zegarowych, liczniki błędów na krawędzi
zapisu, aktywności IRQ, włączeń timerów i ich zaobserwowaną maskę.

Powtórzone cztery RMT i trzy wcześniejsze SAP-D również przeszły nową
sondę: 16312 zapisów i 18032979 kroków pojedynczego układu. Ich liczniki
aktywności IRQ nadal są zerowe. Łącznie dziesięć śladów daje 74752 zapisy
i 23403750 kroków układu. To poszerzenie poprzedniego odbioru cyfrowego.

## Czułość kontroli

Kopia rdzenia celowo opuszczająca IRQ natychmiast po IRQEN została
odrzucona dla wszystkich trzech aktywnych śladów: odpowiednio 141,
9073 i 5576 błędnych obserwacji pinu na krawędzi zapisu. Status IRQST
i wszystkie sygnały po zegarach nadal były zgodne. Dawne porównanie
wyłącznie po zegarach nie wykrywało tej różnicy.

Osobna kopia sondy wprowadziła pojedynczą różnicę pinu w zegarze 100001
własnego syntetycznego śladu bez włączonych IRQ. Wynik: bit `256`, jeden
błędny zegar i niezmienione osiem pozostałych sygnałów. Dwanaście
niepoprawnych wejść nadal kończy się kodem 2. Próby pozytywne i negatywne
przeszły ASan/UBSan; LeakSanitizer był wyłączony. Nie powtarzano bramek
pięciu dekoderów, ponieważ zmieniono wyłącznie sondę i dokumentację.

## Zakres i odtwarzanie

Obowiązuje ten sam [kontrolowany początek](ATARI8_POKEY_REAL_TRACES.md):
SKCTL=0 przez 64 zegary, AUDF=7/AUDC=0, SKCTL=3 i STIMER z czterema
zegarami. Fizyczny STIMER w Sauti jest jawnie włączony tylko w sondzie.
C012294 pochodzi z istniejącego przypięcia w
`tests/atari8_pokey_reference_sources.json`; obcy kod pozostaje zewnętrzny.

Ślady obejmują oryginalne zapisy CPU ASAP, zachowując kolejność i czas.
Test nie wykonuje CPU/schedulera Sauti ani obsługi jego IRQ. Zgodność
przerwań na wejściu natywnego CPU, NTSC, inne podutwory, pełne utwory,
oryginalny początek i analogowe PCM pozostają osobnymi wymaganiami.
Przechwyt Ghostbusters/NTSC pozostaje diagnostyczny: zawiera również
IRQEN `$C0`, poza trzema źródłami timerów obsługiwanymi przez tę sondę.
Wstępny wykaz 80 kandydatów był skanem bajtów, a nie korpusem wykonania.

```sh
python3 tests/probe_atari8_pokey_trace_reference.py \
  /captures/mental-age/report.json /captures/digital-trash/report.json \
  /captures/cool-emotion/report.json --clock pal --sanitize \
  --reference-dir /external/pinned-c012294 --output build/new-active-irq
```

Dowody: `build/sap-active-irq-audit/`: `capture-*/report.json`,
`timers-sanitized/`, `previous-seven-sanitized/`, `negative-early-ack/`,
`negative-clock-pin/`, `invalid-inputs-verified.json` i `verified.json`.
Weryfikator ponownie odczytał źródła, ślady, PCM, wyniki, liczniki,
zamrożone pliki i ich hashe. Przechwyty muzyki, PCM i obce źródła pozostają
poza Git. Niezależne brzmienie i pełny cel pięciu rodzin są otwarte.
