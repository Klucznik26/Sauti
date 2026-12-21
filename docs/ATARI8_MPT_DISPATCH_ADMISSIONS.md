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

## Pierwsze instrukcje i zapisy — 2026-12-21

Rozszerzenie `--trace-frames 2` zapisuje granice instrukcji samplera Sauti
(`S`), wszystkie instrukcje ASAP po INIT (`I`), odczyty I/O (`D`), zdarzenia
odświeżania ASAP (`R`) i faktycznie konsumowane zapisy POKEY (`W`). Czasy
pozostają absolutne od początku INIT. W kopiach Sauti zapis dodano przy
wykonywaniu kolejki audio, dzięki czemu nie liczymy roboczych kolejek,
które nie zostały odtworzone. Oryginalny planer i CPU ASAP nadal wykonują
cały program. Wersje bez obserwatorów ponownie dały identyczne PCM swoich
silników: po 10268 ramek Sauti i 88200 ASAP na każdy przykład. PCM tych
dwóch różnych silników nie jest ze sobą porównywany bitowo.

### Pierwsza różnica zapisu ma przyczynę w modelu odświeżania

W obu przykładach różnica występuje już podczas INIT 0, przed samplerem:

| Zdarzenie | Sauti | ASAP |
| --- | --- | --- |
| Pierwszy zapis $D208 = 0 | 1365 | 1365 |
| Zakończenie DEX + BPL, następny PC $0C39 | 1370 (rachunek 5 cykli) | 1370 (ślad R) |
| Dodatkowe zdarzenie linii przed następną instrukcją | brak w tej fazie | `R 1370 3129`, dodane 9 cykli |
| Następny zapis $D207 = 0 przez STA $D200,X | 1375 | 1384 |

Odczytany player ma pod $0C39 instrukcję `9D 00 D2`, czyli STA $D200,X
(5 cykli). ASAP dolicza dziewięć cykli przed tą instrukcją, mimo że
zakończenie poprzedniej nastąpiło dwa cykle po początku linii. Zgodnie
z jawnym modelem Sauti postoje odświeżania przypadają na fazy
25, 29, …, 57, więc w tym krótkim przedziale nie ma postoju. To lokalizuje
pierwszą rozbieżność czasu bez przesuwania śladów i bez zmiany ich danych.
Nie dowodzi to poprawności całej fizycznej fazy obu modeli.

### Pierwsza różnica rejestrów MD2 wynika z odczytu POT7

Nieaktywny tor perkusji MD2 zamienia STA $D207 na LDA $D207. Bezpośrednio
za tym odczytem, pod PC $0D3B, natywne A/P wynoszą $E4/$A0, a ASAP
$03/$20. Nowy obserwator odczytu potwierdza:

| Odczyt $D207 | Cykl surowy obserwatora | Wartość |
| --- | --- | --- |
| Sauti, ostatni cykl odczytu magistrali | 107589 | 228 |
| ASAP, licznik po doliczeniu cykli instrukcji | 107581 | 3 |

POKEY Sauti zwraca dla POT7 licznik niepodłączonego wejścia, tutaj 228.
ASAP nie obsługuje tego adresu w `ASAP_PeekHardware` i zwraca bajt RAM.
`ASAP_Call6502PreservingRegisters` przez `ASAP_StoreJsr` umieszcza w RAM
$D206 instrukcję JSR $0503; jej młodszy bajt pod $D207 wynosi właśnie 3.
To różne semantyki odczytu sprzętu, a nie odmienny bajt muzyki lub banku.
Odczyt nie nadpisuje fizycznego POT7.

Pierwsza różnica dotyczy instrukcji samplera o indeksie 8.
Po JSR i CLC, a następnie LDA stanu melodii, rejestry ponownie zgadzają się
przy indeksie 11, PC $0D78: A/X/Y/P/SP = $00/$03/$00/$22/$FD.
Ten dowód dotyczy pierwszego przejścia. Nie wyjaśnia automatycznie
wszystkich późniejszych różnic rejestrów i liczby wykonanych instrukcji.

### Zakres porównania dwóch klatek

Przy wyborze instrukcji użyto jawnych zakresów oryginalnego MPT 2.4:
MD1 $0C63–$0D07 od pierwszego J7 $0C80, MD2 $0D2D–$0DA5 od K2 $0D2D.
Porównanie zachowuje kolejność instrukcji i surowe czasy; nie szuka
najlepszego przesunięcia, nie usuwa powtórzeń pętli ani nadmiarowego ogona.
Instrukcje playera, INIT i wrappera są dostępne w pełnym śladzie ASAP,
lecz nie należą do porównania natywnego samplera.

| Obserwacja | MD1/D15 | MD2/D8 |
| --- | --- | --- |
| Granice samplera Sauti / ASAP | 14049 / 14050 | 19360 / 19363 |
| Zgodność PC/A/X/Y/P/SP we wspólnym uporządkowanym prefiksie | 14049 zgodnych | pierwsza różnica przy indeksie 8 |
| Wszystkie zapisy POKEY, włącznie z INIT | 38 / 38 | 341 / 341 |
| Adresy i wartości tych zapisów w kolejności | identyczne | identyczne |
| Czas zapisów | różny | różny |

MD1 w tym krótkim prefiksie pozostaje bez aktywnej próbki: nie jest to
odbiór jego DAC. MD2 wykonuje aktywne zapisy melodii, w tym 307 zapisów
$D205 o zmiennych wartościach. Zgodność samych danych zapisów nie zamyka
ich czasowania, PCM, aktywnej perkusji ani reszty utworu. Nierówne liczby
instrukcji i późniejsze rozbieżności MD2 zachowano w raporcie.

Odtworzenie: do poprzedniego polecenia należy dopisać `--trace-frames 2`
i wskazać nowy katalog. Opcja przyjmuje 1–8 klatek; bez niej starszy pomiar
wejść pozostaje bez dodatkowych śladów. ASan/UBSan i wyjątki sanitizera
pozostają takie jak opisano wyżej. Cztery kontrole odrzuciły brak śladu
samplera, a dwie wykazały zmianę pierwszej wartości POKEY w raporcie.

Osobny przebieg bez `--trace-frames`, z ośmioma wejściami, zachował
bajtowo poprzednie źródła wygenerowanych strumieni, osiem wierszy wejść
obu silników oraz ich PCM. Ślady dodatkowe są nieobecne. Dowód:
`build/mpt-instruction-dispatch-audit/default-regression/verified.json`.
Niezmienionych pełnych bramek audio ponownie nie uruchamiano.

Artefakty: `build/mpt-instruction-dispatch-audit/final/`, `report.json`
i `verified.json`. Wstępny katalog `permanent/` zachowuje błąd nowej
instrumentacji: odczyt I/O MD2 znajduje się w module run, a nie stream;
odrzucenie niepasującej kotwicy nastąpiło przed wykonaniem silników.

Pierwsze lokalne różnice mają już wskazane przyczyny. Nie ma podstaw,
żeby w odpowiedzi podmieniać fizyczne odczyty na RAM wrappera lub
dopasowywać fazę Sauti do ASAP. Nadal otwarte są późniejsze różnice
wykonania i szerszy odbiór niezależny, zwłaszcza aktywnego MD1 oraz
perkusji MD2. Kod produkcyjny nie zmienił się.


## Uzupełnienie aktywnych torów

[Późniejszy pomiar własnych aktywnych próbek](ATARI8_MPT_ACTIVE_SAMPLER_DISPATCH.md)
obejmuje MD1/D8, MD1/D15 i perkusję MD2. Opcja `--md1-bank d8`
pozwala jawnie wybrać wariant banku MD1; domyślnie pozostaje D15.
Opisany wyżej zakres historycznych dwóch przykładów i jego ograniczenia
pozostają bez zmian. Nowy pomiar zachowuje globalną różnicę kolejności D8.
