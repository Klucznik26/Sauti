# SAP: wejście do handlera timera, stos i RTI

2026-12-22: dodano osobny odbiór dwóch zagnieżdżonych IRQ, opisany
poniżej. Wcześniejszy jednorazowy handler zachowuje własny zakres dowodu.

2026-12-21. Rozszerzenie [prób Init i układów POKEY](ATARI8_SAP_INIT_LAYOUT_IRQ.md)
o rzeczywiste wykonanie handlera z odmaskowanym IRQ. Kod dekodera, CPU,
POKEY, ABI i jądra NASM pozostają bez zmian.

## Własne programy

Generator `sap_irq_handler_fixture.py` tworzy 208 SAP-D bez PLAYER.
Program instaluje wektor `$FFFE/$FFFF`, wykonuje Init i STIMER aktywnych
chipów, ustawia A/X/Y na `$5A/$33/$CC`, wykonuje CLI, NOP i pętlę JMP.
W stereo z dwoma aktywnymi chipami najpierw konfiguruje drugi.

Handler pod `$2200` zachowuje A/X/Y, zapisuje do własnego RAM zastaną
ramkę IRQ i zachowane rejestry, czyta IRQST, wyłącza IRQ obu układów,
zwiększa licznik i ustawia volume-only `$1F` w AUDC1. Odtwarza rejestry
i kończy się RTI. Nie dodano takiego kodu do cudzych utworów lub dekodera.

| Zakres | Przypadki |
| --- | ---: |
| PAL/NTSC × mono, stereo podstawowy, stereo oba, stereo tylko drugi | 8 układów na profil |
| Timery 1/2/4, zegary 28/114, AUDF 0/7/31 | 18 profili |
| Obie połączone pary, oba zegary, dolny AUDF 0/7 | 8 profili |
| Łącznie | 208 programów: 156 z handlerem i 52 kontrole drugiego POKEY |

Natywny sprawdzian wymaga dokładnie jednego wejścia, jednego RTI i powrotu
do pętli z A/X/Y/P/SP=`5A/33/CC/20/FF`. Sprawdza zapisane P bez B i I,
adres powrotu oraz zachowane A/X/Y. W kontrolach drugiego POKEY wymaga
braku handlera i pustego obszaru wynikowego. IRQ chipa nie jest tożsame
z wejściem IRQ CPU.

## Trzy osobne źródła dowodu

| Wykonanie | Wynik i granice |
| --- | --- |
| Natywny SAP przez 100 ms / 48 kHz | Wszystkie 208 przeszło; po 4800 ramek, łącznie 998400 na każdą pełną ścieżkę porównania |
| Niezależny C012294, jedna ramka każdego SAP | Wszystkie zgodne: 2602044 obserwacje chipów i 2082784 granice wejścia IRQ CPU; status trzech timerów i piny, bez sterowania CPU z referencji |
| Oryginalny CPU/POKEY ASAP, 100 ms / 44,1 kHz | Wszystkie 208 przeszło: ramka IRQ, rejestry, stos, powrót i potwierdzenie źródła. Wygenerowano 917280 ramek własnego PCM, bez porównania jego bajtów lub czasów wejścia do Sauti |

Sauti porównuje całe natywne PCM z obserwatorem i bez niego oraz ze
strumieniem czytanym porcjami po 37 ramek. Przechodzą seek do początku
i końcówki, powrót przed wykonanie handlera, reset przez seek 0, odrzucenie
pozycji za końcem bez utraty stanu oraz stabilne EOF przy jawnym TIME
100 ms. Każdy z 156 aktywnych przypadków musi zawierać niezerowe PCM;
52 kontrole bez handlera muszą pozostać ciche. To dowód funkcjonalny
i porównanie ścieżek Sauti, nie niezależny odbiór analogowego brzmienia.

ASAP wykonuje niezmieniony przypięty `asap.c` z własnym ograniczonym
mostem dopisanym po źródle. Most czyta stan dopiero po normalnym końcu
100 ms. Nie zmienia pętli CPU, I/O ani momentu IRQ. SHA źródeł C/H
są sprawdzane przed kompilacją; kod obcego projektu pozostaje poza Git.
Piny są te same co w [wcześniejszym pomiarze MPT](ATARI8_MPT_DISPATCH_ADMISSIONS.md).

Dwie rzeczywiste mutacje izolowanego CPU — ustawienie B przy zapisie
ramki IRQ oraz pozostawienie I po RTI — są odrzucane kodem 1 we
wszystkich 156 przypadkach z handlerem. Pozostałe 52 są kontrolami
i przechodzą; nie liczy się ich jako przypadków wykrywających te mutacje.
Odrzucenia wynikają z warunków funkcjonalnych, bez błędów sanitizerów.

## Uruchomienie i ograniczenia

Nowa ścieżka w `tests/run_atari8_sap_tests.sh` kompiluje natywną sondę
i wykonuje 208 prób także bez zewnętrznych zależności. Przy
`RMT_POKEY_REFERENCE_DIR` dodaje niezależną kwalifikację IRQ istniejącą
sondą C012294. `SAP_ASAP_SOURCE_DIR` uruchamia osobno
`tests/probe_atari8_sap_handler_asap.py`. Każdy pomiar wymaga nowego
katalogu i zachowuje programy, kody wyjścia, stdout/stderr oraz SHA-256.

Wykonano C z ASan/UBSan i wyłączonym LSan. Wyłącznie zewnętrzny ASAP
ma znany wyjątek `shift-base` dla konstruktora sinc. Sprawdzono składnię
bramki, nowy domyślny krok z jej pełną listą źródeł i opcjonalne próby;
pozostałych niezmienionych testów całej bramki SAP nie powtarzano.

Artefakty: `build/sap-handler-irq-audit/`, `audible/`, `integration/`,
`asap-final/`, `integration-v2/` (końcowy most z jawnym NTSC), raporty
mutacji i `verified.json`. Zachowano wcześniejsze
ciche, jednoklatkowe próby. Pierwszy stały sprawdzian niesłusznie odrzucał
pojedyncze IRQEN=0 do nieaktywnego drugiego chipa; poprawiono walidację,
nie model. Pierwsza kompilacja ASAP wymagała dodania deklaracji POSIX
dla strdup; zachowano błąd kompilacji, bez zmiany kodu zewnętrznego.

Wyniki dotyczą własnych jednorazowych handlerów po kontrolowanym Init.
Nie zaliczają dowolnego zimnego startu, zagnieżdżonych IRQ/NMI, całego
CPU, wszystkich programów SAP ani zgodności analogowego PCM.
Pełny cel pięciu rodzin pozostaje otwarty.

## Dwa poziomy zagnieżdżenia — 2026-12-22

Nowy `sap_nested_irq_fixture.py` tworzy **48 własnych programów SAP-D**:
PAL/NTSC × mono/stereo × sześć uporządkowanych par różnych timerów
1/2/4 × dzielniki 28/114. W stereo aktywny jest podstawowy POKEY;
nie rozszerza to wcześniejszych kontroli IRQ drugiego chipa. Każdy
program ma jawne TIME 100 ms i wykonuje rzeczywiste Init/STIMER.
Zewnętrzne źródło ma AUDF=7, wewnętrzne AUDF=3; połączenia liczników
pozostają wyłączone.

Pierwszy handler zachowuje A/X/Y i ustawia wektor drugiego. Wyłącza
pierwsze źródło, uruchamia inny timer, czeka przy ustawionym I i wykonuje
CLI. Drugi handler wchodzi **przed powrotem pierwszego**, potwierdza
przerwanie, ustawia słyszalny volume-only i wykonuje RTI. Pierwszy zapisuje
zastane rejestry po powrocie wewnętrznego handlera, po czym też wykonuje RTI.
Końcowe liczniki, zapisane P, dwa poziomy SP i rejestry są sprawdzane;
nie wstrzykuje się linii IRQ ani stanów referencji do CPU Sauti.

| Obserwacja | Oczekiwany i uzyskany wynik |
| --- | --- |
| Liczniki handlera zewnętrznego/wewnętrznego oraz jego powrotu | 1 / 1 / 1 w każdym programie |
| SP na wejściu CPU do handlerów | `$FC` / `$F6` |
| SP po zapisaniu A/X/Y na obu poziomach | `$F9` / `$F3` |
| Zapisane P obu ramek IRQ | `$20` / `$A0`, bez B i bez I |
| A/X/Y po wewnętrznym RTI | `$A5/$69/$96` |
| A/X/Y/P/SP po obu RTI | `$5A/$33/$CC/$20/$FF`, powrót do pętli głównej |

Wszystkie 48 programów przeszło natywnie i na **niezmienionym przypiętym
CPU/POKEY ASAP**. Most ASAP odczytuje 16 bajtów wyników i stan końcowy
dopiero po pełnych 100 ms; nie zastępuje instrukcji lub obsługi przerwań.
Natywny obserwator potwierdza łącznie 96 wejść do handlerów oraz 96 RTI.
Natywne PCM z obserwatorem i bez niego jest identyczne, a każde wejście
jest słyszalne. Strumień czytany po 37 ramek ma te same pełne PCM;
przeszły seek do ramek 1/16/32/64/4763/0, odrzucenie seek za końcem
bez utraty stanu i stabilne EOF przy jawnym TIME. To **230400 ramek na
pełną natywną ścieżkę**, osobno **211680 ramek ASAP**, bez porównania
bajtowego pomiędzy silnikami.

Trzecia kontrola wykorzystuje C012294: jedna ramka wideo każdego
programu daje **483072 kwalifikowane obserwacje IRQST/pinu POKEY** oraz
tyle samo granic wejścia IRQ CPU, bez różnic. Kwalifikacja zaczyna się
dopiero po pierwszym STIMER+4; nie zaliczono fazy zimnej przed nim.
Referencja jest odbiorcą tych samych zapisów i czasu; jej IRQ nie steruje
natywnym CPU. Nie jest to niezależny dowód wszystkich fizycznych chwil
wejścia do handlerów lub pełnego CPU.

Kontrola negatywna zmienia faktyczny CPU w osobnej kopii: zezwala na IRQ
tylko przy SP=`$FF`. Dwa jednorazowe programy PAL/NTSC nadal przechodzą,
ale wszystkie **48 nowych programów jest odrzucanych** przez warunki
funkcjonalne zagnieżdżenia, bez błędów sanitizera. Nie usunięto żadnej
niezgodnej próby. Produkcyjne źródła dekodera, CPU, POKEY i ABI pozostały
bez zmian; dodano generator, sondę i krok bramki SAP.

### Powtarzanie

Domyślna bramka SAP kompiluje nową sondę i wykonuje 48 programów bez
zewnętrznych zależności. `SAP_ASAP_SOURCE_DIR` włącza również oryginalny
ASAP, a `RMT_POKEY_REFERENCE_DIR` istniejącą sondę C012294. Osobne
wywołanie na już zbudowanych programach:

```sh
ASAN_OPTIONS=detect_leaks=0 python3 tests/probe_atari8_sap_nested_irq.py \
  build/sap-regression/nested-irq build/nowy-pomiar-nested \
  --asap /katalog/przypietego/asap \
  --irq-reference build/sap-regression/irq-reference
```

Obie opcje referencji są niezależne i opcjonalne. Katalog wyników musi
być nowy. Natywne C ma ASan/UBSan i wyłączony LSan; tylko zewnętrzny ASAP
ma znany wyjątek `shift-base`. Nowe odpowiednie jądro obliczeniowe nie
było potrzebne: to sprawdzian sterowania CPU, a nie nowe DSP.

Końcowy pomiar obu referencji i dokładna nowa domyślna gałąź shell bramki
przeszły osobno; pozostałych niezmienionych testów pięciu rodzin nie
powtarzano. Dowody lokalne: `build/sap-nested-irq-audit/final-v1/`
(`verified.json`, `terminal.json`, `results/report.json`, pełne programy
i stdout/stderr), `negative-v1/verified.json`, `c012-v1/`,
`gate-integration-v1/` oraz wcześniejsze `v2/` i `durable-v1/`.
Pierwsza kompilacja `v1/` nie uruchomiła gościa: własna sonda została
odrzucona przez `-Werror=misleading-indentation`; kod i błąd zachowano.

Odbiór dotyczy dwóch poziomów IRQ różnych timerów przy podanych
AUDF i kontrolowanym Init. Nie zalicza jednoczesnego IRQ/NMI, dowolnej
głębokości, ponownego zagnieżdżenia tego samego źródła, fizycznego zimnego
startu, naturalnych końców utworów ani niezależnego analogowego PCM.
