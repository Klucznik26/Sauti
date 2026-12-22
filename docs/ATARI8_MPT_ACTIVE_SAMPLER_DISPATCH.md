# MD1/MD2: aktywne próbki wobec oryginalnego CPU ASAP

2026-12-22: dodano osobny pomiar NTSC, opisany na końcu. Nie zastępuje
on poniższych wyników PAL ani nie zalicza niezgodnego planowania.

2026-12-21. Poprzedni niezależny pomiar obejmował bezczynny MD1 i melodię
MD2. Nowy pomiar na własnych danych obejmuje MD1/D8, MD1/D15 oraz melodię
i perkusję MD2/D8. To świadectwo działania aktywnych ścieżek, z zachowaną
różnicą czasów i kolejności D8. Nie stanowi odbioru całego planera lub PCM.

## Dane i narzędzia

`tests/export_atari8_mpt_dispatch_fixture.c` eksportuje istniejące własne
dane z `mpt_startup_fixture.h` i bank z `mpt_md1_fixture.h`. Powstają dwa
moduły po 640 bajtów oraz dwa banki po 6176 bajtów. Bank zawiera 16 próbek,
po jednej lub dwie strony; na każdej stronie występują wszystkie wartości
bajtu. Oba warianty banku mają identyczne bajty, a interpretacja D8/D15
jest jawna. Nie dodano oryginalnej muzyki ani kodu zewnętrznego playera.

Po rozruchu zwykłe nuty przechodzą w próbki; osiem PLAY poprzedza STOP.
MD1 uruchamia zapisy na dwóch kanałach, a MD2 zarówno melodię, jak
perkusję. W MD2 instrument 31 wybiera slot banku 15 (`instrument & 15`),
który jest obecny. Nie wnioskujemy o aktywności tylko z liczby instrukcji.

Obserwator otrzymał `--md1-bank d8|d15`, domyślnie D15. Native helper
zachowuje dotychczasowe sześć argumentów, a siódmy opcjonalnie wybiera
bank MD1. Osobne katalogi wejściowe zapewniają, że ASAP ładuje dokładnie
wskazany wariant. Strumienie i kodeki produkcyjne nie zmieniły się.

## Wynik ośmiu klatek PAL

Oryginalny CPU i planer ASAP są przypięte jak w
[raporcie wejść](ATARI8_MPT_DISPATCH_ADMISSIONS.md). Sauti odtwarza osiem
PLAY przy 8 kHz, z rozruchem `framed`; zapis instrukcji i POKEY obejmuje
osiem klatek oraz zapisy INIT. Nie przesuwano czasu ani faz śladów.

| Profil | Granice samplera Sauti / ASAP | Wszystkie zapisy POKEY | W tym zapisy samplera | Zgodność całej kolejności adresów/wartości |
| --- | --- | --- | --- | --- |
| MD1/D15 | 43680 / 43679 | 1206 / 1206 | 1114 / 1114 | tak, w tym oknie |
| MD1/D8 | 26335 / 26334 | 906 / 906 | 814 / 814 | **nie**, pierwsza różnica przy indeksie 342 |
| MD2/D8 | 75710 / 75713 | 2334 / 2334 | 2246 / 2246 | tak, w tym oknie |

Czasy zapisów różnią się we wszystkich profilach. Przy porównaniu
kolejnych instrukcji samplera MD1 rejestry PC/A/X/Y/P/SP zgadzają się
w całym wspólnym prefiksie, bez porównywania czasu. Nierówne ogony
zachowano. MD2 nadal ma pierwszą różnicę POT7/RAM wrappera przy indeksie 8
oraz dalsze różnice; nie zaliczono całej zgodności jego stanów.

Każdy z profili ma 1283 natywne ramki PCM. Kontrola przez dwusekundowe
odtwarzanie ASAP daje 88200 ramek mono. Obserwowane i nieobserwowane
wersje **każdego silnika osobno** mają identyczne PCM. Nie porównujemy
bitowo PCM pomiędzy silnikami. MD2 powtórzono jako kontrolę w obu
uruchomieniach narzędzia; wyniki są bajtowo identyczne i liczone raz.
Łącznie trzy unikalne profile mają 4446 zapisów, w tym 4174 samplera.

## Rozbieżność MD1/D8 pozostaje w wyniku

Przy terminie PLAY o indeksie 3:

| Obserwacja | Sauti | ASAP |
| --- | --- | --- |
| Surowy termin absolutny | 213408 | 213408 |
| Przerwany PC przy dopuszczeniu | $0CA2 | $0C9F |
| Absolutny cykl dopuszczenia | 213517 | 213514 |
| Zapis, który pierwszy rozchodzi się w globalnym śladzie | 213517: $D205 = $14 | 214736: $D20F = $03 |

Natywne STA zaczyna się przed terminem (213403) i czeka na odczyt
magistrali po WSYNC. Kończy zapis próbki w 213517, po czym dopuszcza
PLAY. ASAP przesuwa licznik od razu przy zapisie WSYNC, a przy następnym
zdarzeniu wpuszcza PLAY przed pobraniem STA $0C9F. Odpowiada to różnicy
sposobu wykonywania WSYNC i sprawdzania terminu; nie jest stałym
przesunięciem, które można usunąć wyrównaniem całego sygnału.

Dla diagnozy rozdzielono zapisy według wykonywanej instrukcji: sampler
MD1 zapisuje pod PC $0C9F/$0CAC, MD2 pod $0D38/$0D61 (perkusja)
i $0D43/$0D6C (melodia). Native podaje stan przed krokiem samplera lub
znacznik PLAY, a ASAP rzeczywisty PC przed instrukcją zapisującą.
W każdej tak wyznaczonej klasie zachowano oryginalną kolejność, bez
przesuwania, szukania podobieństwa lub usuwania danych.

Oddzielne ciągi samplera oraz pozostałych zapisów mają te same adresy,
wartości i długości w każdym profilu. D8 zachowuje jednak niezgodność ich
**wzajemnego przeplotu**. Rozdzielenie klas służy wyjaśnieniu różnicy;
nie zmienia niezgodnego globalnego wyniku na zgodny i nie jest odbiorem
pełnego czasowania ani fizycznej poprawności któregokolwiek planera.

Późniejszy [test granic WSYNC](ATARI8_MPT_WSYNC_BOUNDARIES.md) potwierdza
7296 konfiguracji wykonawcy MD1 wobec ogólnego CPU Sauti i dokładny
przedział STA 213403–213517 z tej fazy D8. Wyjaśnia, dlaczego dopuszczenie
przed STA w ASAP nie jest tą samą granicą instrukcji. Nie zmienia powyższej
niezgodności globalnego śladu ani nie zalicza całego planera lub PCM.

## Kontrole i powtarzanie

Na obu adresach samplera każdego profilu występuje co najmniej 16 różnych
wartości. Trzy dodatkowe wykonania zmieniły wyłącznie bajty próbek banku
(XOR $FF, bez zmiany 32-bajtowego nagłówka). We wszystkich trzech zmieniły
się zarówno PCM, jak dane zapisów samplera na obu jego adresach względem
niezmienionego ASAP. To kontrola czułości na rzeczywiste dane banku,
a nie zaliczenie zmodyfikowanych danych wobec innego wzorca.

Sprawdzono także odmowę nadpisania istniejących danych eksportera,
zachowanie starego wywołania helpera i niezmienione hashe produkcyjnych
źródeł. Natywne C i ASAP: ASan/UBSan, bez LSan; tylko zewnętrzny ASAP
ma wcześniejszy wyjątek `shift-base`. Sześć istniejących jąder MPT/CPU
jest w NASM, bez instrumentowania asemblera. Całych niezmienionych
bramek audio nie powtarzano dla narzędzi diagnostycznych.

```sh
cc -std=c11 -Wall -Wextra -Werror -Itests \
  tests/export_atari8_mpt_dispatch_fixture.c -o build/export-mpt-dispatch
mkdir build/nowe-dane-mpt
build/export-mpt-dispatch build/nowe-dane-mpt

python3 tests/probe_atari8_mpt_dispatch_admissions.py \
  /katalog/asap /katalog/mpt.obx \
  build/nowe-dane-mpt/active.md1 build/nowe-dane-mpt/active.d15 \
  build/nowe-dane-mpt/active.md2 build/nowe-dane-mpt/active.d8 \
  build/nowy-pomiar-d15 --calls 8 --trace-frames 8
```

Dla D8 należy w czwartym argumencie wskazać `active.d8`, dodać
`--md1-bank d8` i wybrać nowy katalog wyników. Eksporter wymaga C11,
a obserwator dotychczasowego kompilatora C oraz NASM x86-64.

Artefakty lokalne: `build/mpt-active-sampler-dispatch-audit/`,
`final-d15/report.json`, `final-d8/report.json`, `verified.json`,
`mutant-bank/`. Wstępne `first/` i `d8/` zachowano oddzielnie;
końcowe przebiegi wykorzystują stały eksporter i końcową wersję narzędzia.

Pozostają naturalne zakończenia i dłuższe niezależne przebiegi, szersze
banki/utwory/podutwory, NTSC, niezależne PCM oraz rozstrzygnięcie fizycznego
modelu planowania. Obecny test nie zastępuje wcześniejszego odbioru
seek/reset na CPU Sauti i nie rozszerza go na niezależny renderer ASAP.

## Osobny pomiar NTSC — 2026-12-22

Obserwator przyjmuje teraz `--clock pal|ntsc`, domyślnie PAL.
NTSC ustawia rzeczywiste istniejące `config.ntsc` i 262 linie w natywnych
strumieniach; zewnętrzny ASAP dostaje publiczne `ASAPInfo_SetNtsc` przed
`PlaySong`. Nie zmieniono oryginalnego CPU ani schedulera. Okres PLAY
wynosi 29868 cykli, a koniec trzech klatek INIT 89604 zamiast 106704.
Te wartości wyznaczają także okno obserwacji i kontrolę terminów;
nie przeniesiono stałych PAL do porównania NTSC.

**Kwalifikacja referencji po ponownym przeglądzie ASAP:** jest to wymuszona
konfiguracja diagnostyczna, a nie deklarowany przez ASAP tryb zmiany
systemu surowych MD1/MD2. `ASAPInfo_CanSetNtsc` zwraca dla obu `false`;
setter mimo tego wykonuje zmianę. Wyniki nadal opisują rzeczywiście
wykonany eksperyment, lecz nie potwierdzają domyślnego NTSC tych formatów.
[Przegląd kontraktu i pomiar metadanych](ATARI8_ASAP_REFERENCE_CONTRACT.md)
wyjaśnia też, dlaczego nie wolno przenosić tej operacji na MPD.

Na tych samych własnych modułach i bankach wykonano osiem PLAY:

| NTSC | Terminy PLAY | Identyczne stany dopuszczenia | Granice samplera Sauti / ASAP | Zapisy POKEY na silnik | Pierwsza różnica kolejności adresów/wartości |
| --- | --- | --- | --- | ---: | --- |
| MD1/D8 | 8/8 | 1/8 | 19248 / 19253 | 844 | indeks 292 |
| MD1/D15 | 8/8 | 1/8 | 35435 / 35441 | 1108 | brak w tym oknie |
| MD2/D8 | 8/8 | 1/8 | 63050 / 63053 | 1959 | brak w tym oknie |

We wszystkich profilach pełny stan zaczyna różnić się przy drugim PLAY.
MD1/D8 dopuszcza je w 29869 cyklu przy PC `$0CFF`, ASAP w 29879 przy
`$0C83`. Dla MD2 to odpowiednio 29868/`$0D6A` oraz 29878/`$0D67`.
Surowe czasy pozostają niezgodne we wszystkich profilach, już od drugiego
zapisu INIT: 1375 zamiast 1384. Nie korygowano ich stałym przesunięciem.

W MD1/D8 pierwszy globalny rozjazd to natywny zapis próbki
`179317: $D205=$1A` wobec `180536: $D20F=$03` w ASAP. Oddzielne ciągi
samplera i sterowania mają identyczne adresy/wartości, lecz **cały przeplot
nie jest zgodny**. W samym ciągu granic samplera MD1/D8 oraz D15 pojawia
się ponadto różnica A/P przy indeksie 5935, po kolejnym dopuszczeniu PLAY;
nie przeniesiono wcześniejszej zgodności prefiksu PAL na NTSC. MD2 zachowuje
znaną różnicę POT7/RAM wrappera przy indeksie 8. `equivalence_accepted`
pozostaje `false` dla wszystkich profili.

Trzy unikalne profile mają łącznie **3911 zapisów POKEY**, w tym 3639
samplera. Każdy zachowuje **1068 natywnych ramek PCM** (3204 łącznie).
Są to ramki natywnego bufora o dwóch polach, nie deklaracja stereo źródła.
Obserwowany i zwykły ASAP dają po 88200 mono ramek przez dwie sekundy.
PCM obserwowane/nieobserwowane jest identyczne **wewnątrz każdego silnika**;
PCM Sauti/ASAP nie jest uznane za zgodne. Powtórzenie MD2 w drugim
przebiegu jest bajtowo identyczne i liczone tylko raz.

Kontrola PAL nowego narzędzia przeszła, a stary helper zbudowany na tych
samych źródłach daje identyczne natywne PCM MD1 i MD2. Zachowano stare
sześcioparametrowe wywołanie MD1/D15. Powtórzony `--ntsc`, podwójny wybór
banku i obca opcja są odrzucane. Cztery trwałe testy porównywarki sprawdzają
obie siatki, odmowę niewłaściwego zegara, ucięcia/duplikaty i zachowanie
różnic stanu w raporcie; są podłączone do bramki MPT. Produkcja, ABI
i istniejące jądra NASM nie zostały zmienione. Nie powtarzano pełnej
bramki pięciu rodzin dla tego rozszerzenia samych narzędzi.

Przykład NTSC: do powyższego wywołania dodać `--clock ntsc`, dla D8
także `--md1-bank d8` i właściwy bank w czwartym argumencie. Native helper
przyjmuje dodatkową opcję `--ntsc`; dotychczasowe wywołania pozostają PAL.

Dowody lokalne: `build/mpt-ntsc-dispatch-audit/d8-v1/`, `d15-v1/`,
`pal-control-v1/`, ich pliki `*.terminal.json` oraz zbiorcze `verified.json`.
Ponownie sprawdzono hashe wszystkich wejść i artefaktów oraz surowe ślady.
`compatibility-v2/verified.json` potwierdza zgodność helpera. Nieudana
pierwsza kontrola kompatybilności miała błąd własnego skryptu przy szukaniu
komendy (`StopIteration`); zachowano ją osobno, nie zaliczono jako testu.
Pełny dispatcher, fizyczne rozstrzygnięcie WSYNC/refresh, naturalne końce
i niezależne brzmienie nadal są otwarte.
