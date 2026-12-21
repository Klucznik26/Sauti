# MD1/MD2: niezależny pomiar wejść PLAY

2026-12-21. Dodano diagnostykę porównującą faktyczne wejścia PLAY
w oryginalnym ASAP i we własnym strumieniu Sauti z `framed_startup`.
Wcześniejszy obserwator ASAP potwierdzał osiem terminów; testy natywnego
samplera porównywały oryginalne instrukcje na CPU Sauti. Nie był to dowód
zgodności z niezależnym planerem ASAP. Nowy pomiar sprawdza obie strony
bez przesuwania czasu, dopasowywania faz lub zmiany dekodera.

## Wynik

Zakres: `barymag.md1`/D15 i `spirit1.md2`/D8 z przykładów ASAP,
PAL, podutwór 0, zimny start, player MPT 2.4 pod $0500,
64 dopuszczenia PLAY na wejście. Natywny strumień ma 8 kHz.

| Sprawdzenie | MD1/D15 | MD2/D8 |
| --- | --- | --- |
| Terminy względem początku odtwarzania: n × 35568 cykli | 64/64 zgodne | 64/64 zgodne |
| Pełny stan przy dopuszczeniu: PC/A/X/Y/P/SP, tryb, termin i cykl | 1/64 zgodny | 1/64 zgodny |
| Pierwsza różnica | drugie PLAY, indeks 1 | drugie PLAY, indeks 1 |
| Cykl drugiego dopuszczenia: Sauti / ASAP | 35571 / 35579 | 35568 / 35580 |
| PC drugiego dopuszczenia: Sauti / ASAP | $0D02 / $0CFF | $0D43 / $0D41 |
| Wpływ obserwatora na własny PCM silnika | brak, oba silniki | brak, oba silniki |

Pierwsze wejście zgadza się również co do rejestru X, którego starszy
obserwator nie wypisywał. Dalszych 63 stanów w żadnym z przykładów
nie zaliczono jako zgodnych. Pełne surowe wartości są w `report.json`;
nie stosowano korekty dziewięciu cykli ani innego wyrównania wyników.

Kod źródłowy przypiętego ASAP w `ASAP_HandleEvent` obsługuje odświeżanie
przy zdarzeniu linii: dla opóźnienia mniejszego niż 50 cykli dodaje 9,
a następnie sprawdza `nextPlayerCycle`. Własna ścieżka Sauti sprawdza
termin po zakończeniu bieżącej instrukcji; postoje magistrali uwzględnia
przy wykonywaniu instrukcji i prologu zachowującego rejestry. To konkretna
różnica modeli zgodna z obserwowaną rozbieżnością. Sam pomiar wejść nie
dowodzi jednak, że jest jej jedyną przyczyną, ani który model dokładniej
odtwarza fizyczny sprzęt. Nie zmieniono produkcji, aby dopasować ją do ASAP.

## Powtarzanie pomiaru

Dane i kod ASAP trzeba uzyskać niezależnie. Przyjmowany jest wyłącznie
`asap.c` o SHA-256
`08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72`.
Player XEX musi mieścić się w jawnym rezydencie od $0500; narzędzie nie
wybiera automatycznie profilu lub innego playera.

```sh
python3 tests/probe_atari8_mpt_dispatch_admissions.py \
  /katalog/asap /katalog/mpt.obx \
  /katalog/barymag.md1 /katalog/barymag.d15 \
  /katalog/spirit1.md2 /katalog/spirit1.d8 \
  build/nowy-pomiar-wejsc
```

Wymagane są kompilator C i NASM x86-64. Domyślne `--calls 64` można
zmniejszyć do 8; nie rozszerza to zakresu potwierdzenia. Katalog wyników
musi być nowy. Moduły i banki kopiowane są do osobnych katalogów, żeby
ASAP wczytał dokładnie bank wskazany natywnemu strumieniowi. Kod Sauti
jest kopiowany do lokalnego snapshotu. Raport przypina wejścia, polecenia,
kody zakończenia i hashe artefaktów; błędy kompilacji/wykonania zachowują logi.

Obserwator Sauti dodaje tylko wypisanie stanu w kopiach dwóch plików
strumieni. Obserwator ASAP odczytuje stan przed istniejącym wywołaniem
zachowującym rejestry i prowadzi licznik początku klatki. Oryginalny CPU,
player i planowanie zdarzeń ASAP pozostają w wykonaniu. Osobne kompilacje
bez obserwatorów muszą dać identyczne PCM z odpowiednią wersją obserwowaną.
Kontrola ASAP obejmuje pełne dwie sekundy, 88200 mono ramek; natywna
obejmuje całe okno ograniczone 64 PLAY. Nie porównujemy PCM obu różnych
rendererów jako bitowo zgodnego.

Natywne C i ASAP wykonano z ASan/UBSan, bez LSan. Tylko dla zewnętrznego
ASAP wyłączono `shift-base`, jak w dotychczasowym obserwatorze, ze względu
na jego inicjalizację sinc. Sześć istniejących jąder MPT/CPU jest w NASM;
asembler nie jest instrumentowany sanitizerami. Wspólny POKEY/DAC zachowuje
konfigurację używaną przez dotychczasową bramkę rozruchu.

## Granice wniosku i następny krok

Rozbieżność jest **otwarta**, a `equivalence_accepted` pozostaje `false`.
Kod 0 narzędzia oznacza kompletny pomiar i przejście kontroli obserwatorów,
nie zgodność planerów. Narzędzie odrzuca niekompletny zapis, zmianę terminów
lub rozbieżność zimnego pierwszego wejścia. Starszy obserwator ośmiu wejść
oraz dotychczasowe testy dekodera zachowały interfejs i zachowanie.

Następny krok to lokalizacja pierwszej rozbieżności w instrukcjach i zapisach
POKEY, z rozdzieleniem zdarzeń linii ASAP od fizycznych postojów Sauti.
Sama zgodność terminu PLAY nie wystarcza do odbioru całego planera.
Potrzebne jest niezależne uzasadnienie modelu przed ewentualną zmianą
produkcji. Ten pomiar nie zamyka PCM, pełnych utworów, NTSC, innych
podutworów, końców, wszystkich banków ani zgodności ze sprzętem.

Weryfikator ponownie odczytał hashe wszystkich artefaktów i wejść oraz
porównał surowe ślady z raportem. Dwanaście kontroli negatywnych odrzuciło
ucięcie śladów obu silników, dryf terminu, zmianę flag pierwszego wejścia,
brak pola X i zduplikowany wpis — osobno dla MD1 oraz MD2. Kod produkcji
pozostał identyczny. Niezmienionych pełnych bramek audio nie powtarzano
dla tego narzędzia diagnostycznego.

Lokalne artefakty: `build/mpt-dispatch-admission-audit/final/`,
`report.json` i osobne `verified.json`.
Wstępne błędy budowy pomocniczego skryptu (utrata argumentu `-o`, potem
rozbicie ścieżki obiektów na spacji) zachowano w katalogu nadrzędnym.
Wystąpiły przed uruchomieniem testów; nie są wynikami dekodera.
