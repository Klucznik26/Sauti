# MD1/MD2: niezależna granica STOP i EOF strumienia

## MD2 NTSC: źródło różnicy Carry — 2026-12-22

Ponowny przegląd przypiętego ASAP i ślad końcowych instrukcji wyjaśniają
różnicę `$63/$62` z poniższej próby STOP 17. To różne operandy VCOUNT
przy `CPX $D40B` pod `$0D67`, a nie wykazany błąd implementacji CPX.
W obu silnikach X=`$82`; odejmowanie ustawia N, zeruje Z, lecz daje
różne Carry. Poniżej pozostają **surowe, niewyrównane czasy**:

| Obserwacja | Cykl odczytu | VCOUNT | P po CPX | P przed końcowym RTS |
| --- | ---: | ---: | ---: | ---: |
| Sauti, fizyczny slot magistrali | 567493 | `$00` | `$E1` | `$63` |
| Oryginalny ASAP, własny znacznik odczytu | 567492 | `$83` | `$E0` | `$62` |

W ASAP odczyt przypada na lokalny `cpu.cycle=29868`, dokładnie równy
`ASAP_GetFrameCycles`. `ASAP_PeekHardware` (`asap.c:2559–2566`)
zeruje VCOUNT dopiero dla `cycle > frame_cycles`, a przy równości zwraca
`cycle/228=131`. IRQ zachowuje ten wynik przez zapis/odtworzenie P;
końcowe `LDA` i `BNE` nie nadpisują Carry. Sauti odczytuje po resecie
fizycznego licznika. Podręcznik Altirra Hardware Reference, wydanie
2026-01-02, §4.10, dopuszcza `$83` tylko na h=111 ostatniej linii NTSC;
od h=112 ma być `$00`. Istniejący helper Sauti potwierdzono dodatkowo
na 18 punktach PAL/NTSC wokół końca ramki, w tym na jednocyklowej
anomalii. Nie zmieniono modelu sprzętu, aby naśladował granicę wrappera.

Kontrola przyczynowa zmienia **wyłącznie jeden odczyt w roboczej kopii
ASAP**: 131 na 0 przy cyklu 567492. Końcowy P staje się `$63`, podczas
gdy cykl końca 568842, pozostałe rejestry i całe PCM ASAP pozostają
identyczne. Kontrola nie jest niezależnym zaliczeniem zmodyfikowanego
wzorca. Zwykłe i obserwowane renderery obu silników zachowują własne
PCM; wszystkie przypięte źródła, biblioteka Sauti i zewnętrzny checkout
ASAP pozostają niezmienione. ASan/UBSan przeszły; dotychczasowe wyjątki
zewnętrznego ASAP i LSan pozostają takie jak w próbie poniżej.

**Wniosek:** przyczyna tej konkretnej różnicy Carry jest ustalona.
Ścisła sonda NTSC nadal zwraca 1, ponieważ porównuje niezmieniony ASAP;
nie usunięto P z porównania. Pełne czasowanie samplera, niezależne PCM
i konwersja surowych MD1/MD2 do NTSC nadal nie są tym wynikiem zaliczone.
Nie powtarzano pełnych bramek rodzin: etap nie zmienia kodu biblioteki.
Dowody lokalne: `build/md2-ntsc-carry-asap-audit/`, skrypty `probe.py`
i `counterfactual.py`, surowe ślady `native.stderr`/`asap.stderr`,
`counterfactual-verified.json`, kontrola `vcount-window` i hashe artefaktów.

## Początkowa pozycja STOP — osobna diagnoza 2026-12-22

Poniższy wcześniejszy odbiór STOP numer 17 **nie obejmuje** STOP przed
uruchomieniem samplera. Ponowny pomiar na bazie `da20b2fd` wykazał,
że są to różne przypadki. Nie zmieniono kodu dekodera ani polityki EOF.

Własne dane `active.md1/md2` zawierają STOP na pozycji sekwencji 1.
Sauti wybiera ją przez istniejące `start_position=1` w profilu framed.
Referencja ładuje ten sam moduł i bank, a po `ASAP_LoadFiles` dostaje
jawne `songPos[0]=1` przed `ASAP_PlaySong`. To diagnostyczny wybór
adresowanego wejścia oryginalnego drivera, **nie** podutwór odkryty lub
deklarowany przez skaner ASAP. Nie zmieniono instrukcji playera, CPU
ani jego schedulera. Pomiar pozostaje PAL/8 kHz native i pozycja 1.

Pierwszy PLAY przed INIT 5/6 wykonuje STOP. Natywna flaga
`bootstrap_stopped` kończy odczyt po opróżnieniu pierwszej kolejki PCM,
bez oczekiwania na zewnętrzny RTS samplera. Oryginał po powrocie
z pierwszego PLAY wykonuje jeszcze oczekujące INIT 5/6.

| Profil | Natywny cykl EOF | Ramki native | Wywołania PLAY ASAP w 2 s | Końcowy tryb samplera ASAP | Zaobserwowany zewnętrzny RTS przy trybie 0 |
| --- | ---: | ---: | ---: | ---: | --- |
| MD1/D15 | 108158 | 6 | 100 | 1 | nie |
| MD1/D8 | 108163 | 6 | 100 | 1 | nie |
| MD2/D8 | 108140 | 6 | 100 | 2 | nie |

Własny początek PCM nadal przypada na 106704. Wszystkie trzy natywne
prefiksy są zerowe. Oryginalny ASAP daje po 88200 mono ramek 44,1 kHz:
MD1 pozostaje cichy, lecz MD2 ma niezerowe PCM i 15603 zapisy POKEY
po `PlaySong`, w tym dalsze próbki `$D205=$18`. Oba MD1 mają w tym
oknie po dziewięć zerujących zapisów. Brak granicy w dwóch sekundach
nie dowodzi nieskończonego działania programu.

W każdej próbie obserwowany i zwykły ASAP mają identyczne pełne PCM
oraz końcowe PC/A/X/Y/P/SP i tryb; analogiczne dwa buildy Sauti mają
identyczne sześcioklatkowe PCM. C i zewnętrzny ASAP: ASan/UBSan,
LSan wyłączony; tylko oryginalny ASAP ma wcześniejszy wyjątek `shift-base`.
W istniejących ścieżkach MPT/CPU użyto jąder NASM.

**Wniosek:** początkowe EOF jest obecnie logiczną polityką STOP Sauti,
a nie niezależnie zaliczoną naturalną granicą wykonania oryginalnego
samplera. Nie należy przenosić wyniku PC/stosu dla późniejszego STOP
na ten przypadek ani traktować dalszego niezerowego sygnału MD2 jako
wzorca muzyki po logicznym końcu. Zmiana tej polityki wymaga osobnego
rozstrzygnięcia i odbioru; nie uzasadniono tym eksperymentem prostego
usunięcia `bootstrap_stopped` lub dopisania arbitralnej ciszy.

Dowody lokalne: `build/mpt-initial-stop-audit/pilot-source-v2/` oraz
`pilot-v2/verified.json`, surowe logi, PCM, snapshot źródeł i polecenia.
Wstępny `pilot-v1` zachowano: miał odziedziczony z wcześniejszej sondy
nieprawidłowy końcowy komunikat o trzech zgodnych granicach STOP.
Jego surowy raport już oznaczał próbę jako diagnostyczną i nie zawierał
żadnej zgodnej granicy. Wersja v2 usuwa błędny komunikat i dodaje
pasywny pomiar końcowego stanu oryginału; żaden z pilotów nie jest
zaliczeniem naturalnego końca lub całego dekodera.

## Późniejszy STOP: jawny NTSC — 2026-12-22

Sonda przyjmuje teraz `--clock pal|ntsc`, domyślnie PAL. Natywny helper
przyjmuje końcowe `--ntsc`, zachowując stare wywołania z sześcioma lub
siedmioma argumentami. NTSC wybiera jawnie `config.ntsc` i 262 linie.
Trzy klatki INIT kończą się w 89604 zamiast 106704; długość PCM wynika
z rzeczywistego cyklu końca i dokładnego zegara 1789772,5 Hz.
Nie zaokrąglamy zegara do 1789773 przy przeliczaniu liczby ramek.

ASAP dostaje wymuszone `ASAPInfo_SetNtsc` przed `PlaySong`.
Jak ustalono w [kontrakcie referencji](ATARI8_ASAP_REFERENCE_CONTRACT.md),
`CanSetNtsc` zwraca `false` dla surowych MD1/MD2. Jest to więc jawna
konfiguracja diagnostyczna oryginalnego CPU i playera, nie potwierdzenie
przez ASAP domyślnej konwersji tych plików. Nie zmieniono drivera ani
planera, nie dopasowywano faz lub czasów końca.

| NTSC, STOP przy PLAY 17 | Cykl native / ASAP | PCM native, 8 kHz | A/X/Y/P/SP native | A/X/Y/P/SP ASAP | Pełna zgodność końcowych rejestrów |
| --- | --- | ---: | --- | --- | --- |
| MD1/D15, PC `$0D07` | 568859 / 568870 | 2142 | `$00/$00/$FC/$23/$FF` | `$00/$00/$FC/$23/$FF` | tak |
| MD1/D8, PC `$0D07` | 568853 / 568855 | 2142 | `$00/$00/$7E/$22/$FF` | `$00/$00/$7E/$22/$FF` | tak |
| MD2/D8, PC `$0D74` | 568844 / 568842 | 2142 | `$00/$82/$00/$63/$FF` | `$00/$82/$00/$62/$FF` | **nie — Carry** |

PC, SP, zerowy tryb samplera, liczba PLAY i hipotetyczny cel RTS `$0001`
są zgodne w tych trzech obserwacjach. MD2 pozostaje jednak niezaliczone:
flaga C ma wartość 1 natywnie i 0 w oryginalnym CPU. Nie usunięto Carry
z porównania i nie wyjaśniono tym pomiarem źródła różnicy. Cykl końca
również pozostaje różny we wszystkich profilach. `timing_accepted=false`.

Wszystkie natywne ścieżki przechodzą stabilne EOF, seek do końca,
odmowę seek poza koniec z zachowaniem EOF, ostatnią ramkę i reset.
Natywne observer/plain PCM są identyczne (6426 ramek łącznie).
Każdy observer/plain ASAP daje identyczne 88200 mono ramek 44,1 kHz
przez dwie sekundy. Nie jest to porównanie PCM różnych rendererów.

Nowa funkcja raportująca zachowuje kompletną niezgodną obserwację oraz
`different_fields`, zamiast tracić raport przy wyjątku. Kryterium odbioru
pozostaje ścisłe: końcowy kod narzędzia NTSC wynosi **1**, a
`all_boundary_registers_match=false`. To oczekiwana sygnalizacja wykrytej
rozbieżności, nie zaliczenie dekodera. Niekompletne/powielone granice i
niewłaściwe PC, SP, tryb, powód końca lub cel RTS nadal są odrzucane.

Kontrola PAL nowego narzędzia ma kod 0 i zachowuje wcześniejsze trzy
granice oraz 2573 ramki na profil. Stary helper skompilowany z tymi samymi
źródłami daje identyczne pełne PAL PCM w trzech profilach. Powtórzone
`--ntsc`, obca opcja i błędny bank są odrzucane. Cztery trwałe testy
`test_atari8_mpt_stop_evidence.py` obejmują ścisłą granicę, zachowanie
różnicy Carry, niezaliczanie surowych czasów, błędne/niekompletne dane
i dokładny półhercowy zegar. Są podłączone do bramki MPT.

C i zewnętrzny ASAP: ASan/UBSan, bez LSan; tylko oryginalny ASAP ma
wcześniejszy wyjątek `shift-base`. Istniejące sześć jąder MPT/CPU jest
w NASM. Kod bibliotek nie zmienił się; pełnej niezmienionej bramki MPT
ani pięciu rodzin nie powtarzano dla rozszerzenia samych sond.

Do dotychczasowego polecenia należy dopisać `--clock ntsc`.
Dowody lokalne: `build/mpt-stop-ntsc-audit/pal-final-v2/`,
`ntsc-final-v2/`, odpowiadające `*.terminal.json`, `compatibility-v1/`
i zbiorczy `verified.json`. Sprawdzono hashe wszystkich wejść i artefaktów,
po 707 przypięć na przebieg. Pierwsze NTSC przerwało się na różnicy
Carry; późniejsze robocze raporty zachowano. Odbiór dotyczy final-v2,
które wyklucza własny raport z mapy hashów i sprawdza poprawne PC także
przy raportowaniu niezgodnej granicy.

## Wcześniejszy odbiór późniejszego STOP PAL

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
