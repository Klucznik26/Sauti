# MD1/MD2: niezależna granica STOP i EOF strumienia

2026-12-21. Nowa sonda porównuje granicę jawnego STOP w owning stream
Sauti z rzeczywistym wykonaniem oryginalnego CPU i playera MPT w ASAP.
Obejmuje własne aktywne dane MD1/D8, MD1/D15 i MD2/D8 z
[poprzedniego pomiaru](ATARI8_MPT_ACTIVE_SAMPLER_DISPATCH.md), PAL,
8 kHz, początkową pozycję 0. Nie zmieniono dekodera ani polityki końca.

## Obserwowana granica

W każdym profilu jawny STOP występuje przy PLAY numer 17, przed budżetem
64. Natywny strumień czeka na zakończenie wewnętrznych ścieżek samplera
i zatrzymuje się **przed zewnętrznym RTS**. Niezależny obserwator ASAP
zapisuje stan przed pobraniem tej samej instrukcji, przy TYPSMP=0.

| Profil | Końcowy PC | A/X/Y/P/SP w obu silnikach | Cykl Sauti | Cykl ASAP |
| --- | --- | --- | --- | --- |
| MD1/D15 | $0D07 | $00/$00/$2D/$23/$FF | 677138 | 677140 |
| MD1/D8 | $0D07 | $00/$00/$97/$23/$FF | 677162 | 677137 |
| MD2/D8 | $0D74 | $00/$9B/$00/$23/$FF | 677145 | 677143 |

Zgodne są PC, rejestry, SP, zerowy tryb samplera, liczba PLAY oraz adres
powrotu wynikający ze stosu. W Sauti powód końca to STOP, flaga
`music_stopped` jest ustawiona, a `sampler.returned` pozostaje fałszywa.
Wykonanie tego RTS prowadziłoby pod $0001, poza znaną ścieżkę playera.
Natywny strumień nie wykonuje tej instrukcji ani nie dopisuje sztucznego
adresu powrotnego. Nie wyrównywano czasów; ich różnica pozostaje jawna.

Niezależna obserwacja potwierdza tu granicę wykonania playera, a nie
sygnał EOF publicznego ASAP. Ten renderuje zadane dwie sekundy, również
po przekroczeniu granicy; ten późniejszy fragment służy wyłącznie kontroli
wpływu obserwatora i nie jest traktowany jako wzorzec dalszej muzyki.

## EOF, seek i reset

Każdy z trzech natywnych przebiegów daje 2573 pełne ramki PCM, łącznie
7719. Liczba odpowiada całemu przedziałowi od świeżego początku PCM po
trzech INIT (cykl 106704) do obserwowanego końca, z uwzględnieniem
częściowej ostatniej ramki, której nie dopełniamy zerami.

Sonda C sprawdza:

- trzy kolejne odczyty EOF bez nowych ramek i bez zmiany pozycji;
- seek dokładnie do EOF;
- odrzucenie seek o jedną ramkę poza EOF, zachowanie pozycji i dalszego EOF;
- seek do ostatniej ramki i jej zgodność z pełnym odtworzeniem;
- reset do pozycji 0 i dokładną zgodność pierwszych 37 ramek.

Wersje z obserwatorem i bez niego dają identyczne PCM osobno dla Sauti
oraz osobno dla ASAP. Kontrola ASAP obejmuje po 88200 ramek mono; nie
porównujemy bitowo PCM obu różnych rendererów. Wszystkie funkcjonalne
kontrole wykonano także w natywnej wersji bez obserwatora.

Istotny szczegół MD2: po zerowaniu POKEY przez STOP oryginalny sampler
wykonuje jeszcze zapis $D205=$1B. W Sauti występuje on w 677139, a w ASAP
w 677137, po czym oba dochodzą do zewnętrznego RTS. Natychmiastowe
ucięcie na samym PLAY ze STOP pominęłoby ten zapis. EOF nie oznacza
w tym przypadku, że fizyczny POKEY ma wszystkie rejestry głośności zerowe.

## Kontrole błędnych zakończeń

Dwie zmiany wykonano wyłącznie w odizolowanych kopiach modułów run:

| Zmiana | MD1/D15 | MD1/D8 | MD2/D8 |
| --- | --- | --- | --- |
| EOF natychmiast po STOP, bez dojścia do zewnętrznego RTS | odrzucona przez niezależną granicę | odrzucona | odrzucona |
| Wyłączenie zatrzymania przed zewnętrznym RTS | odrzucona przez kontrakt natywnego EOF | odrzucona | odrzucona |

Wczesne warianty nadal przechodzą własne kontrole EOF/seek/reset, lecz
mają niezgodną granicę PC/rejestrów wobec oryginalnego CPU. To konkretny
przypadek, w którym sama wewnętrzna spójność odczytu i seek nie wystarcza.
Późne warianty kończą się funkcjonalnym odrzuceniem, bez błędu sanitizera.
Zachowano ich logi. Dodatkowo odrzucono dziewięć wariantów metadanych:
brak lub powielenie niezależnej granicy oraz fałszywe wykonanie RTS.

## Powtarzanie

Dane tworzy wcześniejszy własny eksporter. Potrzebny jest niezależnie
uzyskany player `mpt.obx` pod $0500 i katalog ASAP z przypiętym `asap.c`:
SHA-256 `08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72`.
Kod zewnętrznego playera nie jest dodawany do repozytorium.

```sh
python3 tests/probe_atari8_mpt_stop.py \
  /katalog/asap /katalog/mpt.obx \
  build/nowe-dane-mpt build/nowy-pomiar-stop
```

Katalog danych zawiera `active.md1`, `active.md2`, `active.d8` i
`active.d15`; katalog wyjściowy musi być nowy. Narzędzie kopiuje źródła
Sauti do snapshotu, banki rozdziela według jawnego profilu, sprawdza hashe
wejść, zapisuje polecenia, wyniki i hashe artefaktów. `report.json` zachowuje
surowe cykle i jawne `timing_accepted=false`.

Natywne C i ASAP: ASan/UBSan, bez LSan; tylko zewnętrzny ASAP ma znany
wyjątek `shift-base` dla inicjalizacji sinc. Sześć istniejących jąder MPT/CPU
jest w NASM, bez instrumentowania asemblera. Pełnych niezmienionych
bramek audio nie powtarzano dla nowych sond.

Artefakty lokalne: `build/mpt-stop-independent-audit/final/`,
`report.json`, `verified.json` i `negative/`. Wstępny pomiar i wersję
`permanent/` zachowano oddzielnie. Końcowy przebieg dodaje natywną kontrolę
bez obserwatora i kontrolę EOF bezpośrednio po odrzuconym seek.

To odbiór granicy jawnego STOP trzech własnych profili, bez odbioru
sprzętowych faz, różnicy przeplotu MD1/D8, wszystkich utworów, NTSC,
innych podutworów, początkowego STOP, końca TRACK0 ani niezależnego
analogowego PCM. Cały cel pięciu rodzin pozostaje nieukończony.
