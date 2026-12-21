# SAP: wejście do handlera timera, stos i RTI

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
