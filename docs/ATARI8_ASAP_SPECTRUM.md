# Atari 8-bit: porównanie z ASAP na całych zbiorach

Stan: 24.12.2026. ASAP to niezależny odtwarzacz muzyki Atari. Służy tu tylko
jako punkt odniesienia; jego kodu Sauti nie zawiera. Zgodność z ASAP nie
dowodzi zgodności z prawdziwym Atari, bo nagrań ze sprzętu nadal brakuje.

## Czy nuty są te same

Dźwięk zależy od tego, co program wpisze do rejestrów POKEY.
`tests/probe_atari8_asap_registers.py` porównuje te wpisy na końcu każdej
z pierwszych 500 klatek obrazu (10 s).

| Zbiór | Pliki | Wszystkie klatki równe | Pozostałe |
|---|---|---|---|
| SAP C | 1755 | 1755 | 0 |
| RMT | 1534 | 1529 | 4 inne, 1 nie otwiera się w ASAP |
| SAP B | 3824 | 3798 | 8 z różnicą w 1–5 klatkach, 17 poniżej 99%, 1 nieporównany |

**Typ C i RMT:** bez różnic. Cztery pliki RMT (`Turbo_Snail`, `Scorch`,
`Toy_Swap`, `Time_Pilot`) wypadają źle tylko w narzędziu śledzącym, które
nie dobiera odmiany modułu tak jak zwykłe otwarcie. Zagrane przez publiczne
SDK mają widmo zgodne w 0,92–1,00.

**Typ B, pliki poniżej 99% równych klatek i nieporównany `Chromatics`:**

| Pliki | Przyczyna |
|---|---|
| `Unicum`, `Masters_of_Time`, `Hats`, `Pharaohs_Curse`, `BallSong_2`, `Lets_Frog_3D`, `Rainbow_Walker`, `Alternate_Reality_D_mus_1`, `X_Plorat` | program bierze wartości z generatora losowego POKEY (`$D20A`), więc każde uruchomienie gra trochę inaczej |
| `Mental_Age_Demo` | rejestry zapisują przerwania zegara; wynik zależy od pojedynczych taktów |
| `Decision_in_the_Desert` | niżej |
| `Chromatics` | narzędzie śledzące używa modelu `standard`; zwykłe otwarcie gra poprawnie ([opis](ATARI8_SAP_FORMAT_DEFAULT.md)) |
| `Crackmusic_Herbert_II`, `Piua_TarCZoWA`, `Sidewinder`, `Equinoxe_IV`, `Bionic_Commando_Stage_1`, `Frantic` | 6–18 pojedynczych klatek z 500, zwykle w równych odstępach; w pozostałych rejestry są równe. Wygląda to na moment pobrania stanu na granicy klatki, nie sprawdzono tego osobno |

`Decision_in_the_Desert`: co 11. wywołanie procedury PLAYER trwa około 2,6
klatki, bo wyciszanie dźwięku jest w niej zwykłą pętlą opóźniającą. ASAP
przerywa ją na granicy klatki i zaczyna od nowa. Sauti pozwala jej się
skończyć, więc słychać całe wyciszanie, ale utwór trwa dłużej. Bez nagrania
ze sprzętu nie wiadomo, co jest bliższe oryginałowi.

Typu D ta metoda nie obejmuje: programy zapisują tam rejestry przez całą
klatkę, więc stan na jej końcu niczego nie rozstrzyga.

## SAP — powtórzenie pomiaru 27.12.2026

Narzędzie `tests/trace_atari8_sapb.c` w trybie `format` używa fizycznego
STIMER i dobiera model tak jak SDK. Dla B wykonuje tę samą próbę PLAYER na
kopii stanu, dla D z PLAYER używa obsługi na stosie. Jawne tryby diagnostyczne
`standard` i `frame-restart` zachowują poprzednie działanie. Błąd wykonania
przerywa porównanie pliku, nawet jeśli narzędzie zdążyło wypisać część danych.

### Dokładne granice klatek

Opcja `--sap-writes` skryptu `tests/probe_atari8_asap_registers.py` włącza
`--video-frames` w narzędziu C. Obserwator pobiera stan POKEY przed pierwszym
zapisem po granicy klatki lub po zakończeniu interwału, jeżeli w tym czasie
nie było zapisu. Zapis dokładnie na granicy wchodzi do kończącej się klatki.
Pomiar zaczyna się po INIT dla B/C. Nie dobiera przesunięcia. Porównanie
wymaga wszystkich żądanych klatek po obu stronach. Zamiast historii zapisów
narzędzie wypisuje dziewięć rejestrów na układ i klatkę. W SAP S bez FASTPLAY
przyjmujemy okres 78 linii, zgodnie z odtwarzaczem.

| Próbka SAP B | Zgodne klatki z 500 |
|---|---:|
| `Chromatics` | 500 |
| `Crackmusic_Herbert_II`, `Sidewinder`, `Equinoxe_IV`, `Bionic_Commando_Stage_1`, `Frantic` | po 500 |
| `Piua_TarCZoWA` | 486 |
| `Decision_in_the_Desert` | 14 |

Lokalny zbiór `build/sap-fuzz-corpus` jest mniejszy od zbioru z 24.12.
W trybie porównania po wywołaniach PLAYER z dopasowaniem przesunięcia
porównano 1636 plików C i 3655 plików B. Wszystkie 1636 plików C miały
zgodne stany. Dla 3631 plików B wszystkie porównane stany były
zgodne. Pozostałe 24 zmierzono ponownie z `--sap-writes` przez 500 klatek.
Dwanaście osiągnęło 500/500, w tym pięć wymienionych w tabeli i siedem
z wcześniejszą różnicą w maksymalnie pięciu klatkach. Nie należy dodawać
wyników obu metod jako wyniku jednego pomiaru bez przesunięcia.

Otwarte pozostają dziewięć plików z odczytem RANDOM z tabeli powyżej
oraz `Mental_Age_Demo`, `Piua_TarCZoWA` i `Decision_in_the_Desert`.
W `Piua_TarCZoWA` różnice dotyczą AUDF1 drugiego
układu w klatkach 383–384, 437–439 i 480–483 oraz pierwszego w 496–500
(numeracja od 1). W `Decision_in_the_Desert` po jedenastym wywołaniu
PLAYER licznik pominiętych okresów wynosi 2. Pozostawiono zachowanie odtwarzacza.

Dla 7 lokalnych plików S zgodność wyniosła od 487 do 498 klatek na 500.
Pomiar końcowego stanu rejestrów nie sprawdza wszystkich zmian głośności
wewnątrz klatki, co ma szczególne znaczenie dla S i D.

Test syntetyczny `tests/test_atari8_sap_trace_format.py` jest częścią
`tests/run_atari8_sap_tests.sh`. Porównanie z zewnętrznym ASAP można powtórzyć
dla własnych plików poleceniem

```sh
python3 tests/probe_atari8_asap_registers.py --asapscan asapscan \
  --sap-trace build/sap-regression/sap-trace --sap-writes --frames 500 utwor.sap
```

### SAP B — izolacja odczytów RANDOM (27.12.2026)

W 10 z 12 rozbieżnych plików wystarczyło zastąpić zwracane CPU wartości
RANDOM kolejnymi wartościami odczytanymi przez ASAP, aby uzyskać 500/500
zgodnych stanów słyszalnych rejestrów na granicach klatek. Dwa pozostałe
programy nie czytały RANDOM. Wyniki dotyczą domyślnego podutworu.

| SAP B | Sauti bez podmiany | Po podmianie | Odczyty przed / po |
|---|---:|---:|---:|
| Unicum | 1 | 500 | 500 / 500 |
| Masters_of_Time | 6 | 500 | 175 / 583 |
| BallSong_2 | 10 | 500 | 977 / 973 |
| Lets_Frog_3D | 12 | 500 | 2 / 2 |
| Decision_in_the_Desert | 14 | 14 | 0 / 0 |
| Pharaohs_Curse | 28 | 500 | 145 / 252 |
| Hats | 128 | 500 | 63 / 63 |
| Mental_Age_Demo | 150 | 150 | 0 / 0 |
| Rainbow_Walker | 290 | 500 | 141 / 141 |
| Alternate_Reality_D_mus_1 | 446 | 500 | 4 / 2 |
| X_Plorat | 485 | 500 | 38 / 38 |
| Piua_TarCZoWA | 486 | 500 | 5 / 5 |

`tests/probe_atari8_sap_random.py` buduje dwa osobne programy w katalogu
tymczasowym. Wymaga lokalnych źródeł ASAP z plikami asapscan w wersji
sprawdzanej przez SHA-256 w skrypcie. Bez nazw plików wykonuje dwie próby
syntetyczne (stała i odczyt RANDOM od pierwszego wywołania PLAYER).

```sh
python3 tests/probe_atari8_sap_random.py "$SAP_ASAP_SOURCE_DIR" build/sap-fuzz-corpus/Piua_TarCZoWA.sap
```

Skrypt obejmuje typ B z powracającym PLAYER. Zapisuje odczyty z adresów
`$D20A` i `$D21A`, sprawdza kolejność adresów i pomija próbną maszynę
wybierającą tryb odtwarzania. Zegar POKEY nadal pracuje. Zmiana odczytu
może zmienić przebieg programu i liczbę kolejnych odczytów. Wartości
testowe nie trafiają do SDK. Eksperyment nie rozstrzyga, który model fazy
generatora lepiej odpowiada sprzętowi, ani czy próbki PCM są identyczne.

### SAP B — opóźnienia PLAYER w trybie auto (27.12.2026)

W próbce 3655 plików B sprawdzono do 64 wywołań PLAYER na domyślny
podutwór w trybie `standard` przy 48 kHz. W `Chromatics` pierwsze
wywołanie wyczerpało budżet. Tylko `Decision_in_the_Desert` wracał
z pominięciem terminów, pięciokrotnie po dwa. Próba nie obejmuje
późniejszych wywołań ani innych podutworów.

Jawne `sap.scheduler=auto` po takim powtarzającym się opóźnieniu
sprawdza drugi model od początku aż do TIME. Dla `Decision_in_the_Desert`
wybiera `frame-restart`. Dla wszystkich 1384 pełnych klatek PAL w 27,77 s
stan słyszalnych rejestrów zgadza się z ASAP bez przesunięcia. Domyślne
`format` przed poprawką z 29.12 wybierało `standard` (14/1384). Ten wynik dotyczy porównania
z ASAP. Wierność sprzętowi i zgodność całego PCM wymagają osobnego pomiaru.

```sh
python3 tests/probe_atari8_asap_registers.py --asapscan asapscan \
  --sap-trace build/sap-regression/sap-trace --sap-writes --sap-scheduler auto \
  --frames 1384 Decision_in_the_Desert.sap
```

Testy syntetyczne SDK sprawdzają mono i stereo, zgodność PCM i skoki
względem jawnego modelu. Pojedynczy długi postój, wielokrotne pomijanie
tylko jednego terminu i błąd JAM w dodatkowej próbie pozostawiają
sprawdzony tryb `standard`.

## SAP B — przerwania po powrocie z PLAYER (28.12.2026)

W trybie standardowym po RTS procesor obsługuje teraz przyjęte przerwania
timera POKEY jeszcze przed kolejnym wywołaniem PLAYER. Gdy RTI wypada po
terminie FASTPLAY, kolejne terminy pozostają na pierwotnej siatce czasowej.
Zawieszenie procedury przerwania zgłasza błąd wykonania i nie uruchamia
ponownej próby w trybie restartu klatki.

Dla `Mental_Age_Demo.sap` porównanie z lokalnym `asapscan` na granicach
pierwszych 500 klatek PAL w trybie `format` dało 269 zgodnych stanów
słyszalnych rejestrów zamiast 150 dla utworu 0. Utwór 1 zachował 500/500.
Pozostało 231 rozbieżnych klatek w utworze 0. Pomiar dotyczy rejestrów,
a zgodność przebiegu PCM wymaga osobnego sprawdzenia.

W próbie do 64 wywołań na domyślny utwór dla 3655 plików SAP B statusy
wykonania pozostały bez zmian. Tylko w `Mental_Age_Demo` zmieniła się liczba
interwałów zakończonych z przyjętym IRQ oczekującym na obsługę (z 49 do 0).

W trybie `frame-restart` po powrocie PLAYER obsługa IRQ wraca pod
adres znacznika $D203. Jeśli PLAYER nie wrócił, nadal obowiązuje restart
na granicy interwału. W tej samej próbie wynik utworu 0 wzrósł ze 147
do 269/500, a utwór 1 zachował 500/500.

W obu trybach względem standardowego skanera pierwsza rozbieżność wypada
w klatce 13 (licząc od 1). Wcześniej różni się już przebieg zapisów IRQEN.
W czwartym interwale odtwarzania `frame-restart` zapisuje zero do $D20E
w taktach 1920, 14137 i 25515 względem początku interwału. Lokalny ślad
ASAP pokazuje jeden taki zapis w takcie 1924. Przyczynę tej różnicy wyjaśnia
porównanie dwóch ścieżek wykonania w tej samej wersji ASAP.

### Wpływ końca klatki POKEY na pomiar IRQ

Standardowy skaner wywołuje `ASAP_Do6502Frame`. Po trzecim interwale
termin IRQ timera 4 zostaje przeliczony na czas następnej klatki, ale
`tickCycle` nadal wynosi 37474. Ponowne włączenie IRQ w takcie 1930
planuje zdarzenie poza końcem klatki PAL (35568 taktów).
Ścieżka `ASAP_DoFrame` wykonuje też `PokeyPair_EndFrame`, który aktualizuje
czas kanałów. Wtedy w czwartym interwale ASAP zeruje IRQEN w taktach
1920, 14135 i 25513. Liczba zdarzeń zgadza się z Sauti w `frame-restart`.

| Utwór | Tryb Sauti | Skaner CPU | Pełna klatka ASAP | Pierwsza różnica z pełną klatką (od 1) |
|---|---|---:|---:|---:|
| 0 | format | 269/500 | 447/500 | 25 |
| 0 | frame-restart | 269/500 | 448/500 | 97 |
| 1 | format | 500/500 | 500/500 | brak |
| 1 | frame-restart | 500/500 | 500/500 | brak |

Obie kolumny dotyczą tego samego dekodera Sauti w rewizji `2c627fd9`.
Wyniki mierzą zgodność stanów rejestrów z dwoma ścieżkami emulatora.
Do oceny zgodności ze sprzętem potrzebny jest odrębny pomiar.

Skrypt buduje obie wersje skanera w katalogu tymczasowym, sprawdzając
sumy plików źródłowych skanera i silnika. Wymaga lokalnych źródeł ASAP
i narzędzia z `tests/trace_atari8_sapb.c`.

```sh
for song in 0 1; do
  for mode in format frame-restart; do
    python3 tests/probe_atari8_sap_full_frame.py --source "$ASAP_SRC" \
      --sap-trace "$TRACE_SAPB" --song "$song" --scheduler "$mode" Mental_Age_Demo.sap
  done
done
```

## Czy brzmi podobnie

`tests/probe_atari8_asap_spectrum.py` porównuje pierwsze 15 s przy 44,1 kHz:
widmo w czasie, przebieg głośności co 20 ms i wysokość. Kanały stereo liczone
są osobno i decyduje gorszy.

| Zbiór | Porównane | Widmo, mediana | Widmo, najgorsze 5% | Głośność, mediana |
|---|---|---|---|---|
| SAP S | 7 z 7 | 0,994 | 0,993 | 0,995 |
| SAP D | 751 z 751 | 0,986 | 0,945 | 0,992 |
| SAP C | 1755 z 1755 | 0,977 | 0,948 | 0,993 |
| SAP B | 3823 z 3824 | 0,977 | 0,932 | 0,990 |
| RMT | 1533 z 1534 | 0,976 | 0,928 | 0,988 |
| CMC | 1315 z 1316 | 0,974 | 0,941 | 0,988 |

Nieporównane: `Alternate_Reality_City_Dan.sap` (cisza w obu programach),
`Dimos_Quest_Ingame` (moduł RMT, którego ASAP nie otwiera) i moduł CMC
utworu Prodigy (ASAP nie zna jego poleceń dodatkowych i milczy).

Pliki o niskiej zgodności widma mają w większości identyczne rejestry.
Najskrajniejszy przykład to `Panther`: widmo −0,05, a wszystkie klatki równe.
Zwykle kilka głosów gra tam tę samą lub prawie tę samą nutę. Dudnienie zależy
wtedy od ich wzajemnej fazy, przypadkowej także na prawdziwym Atari.
Z 94 wskazanych plików SAP typu B i C (widmo poniżej 0,90 albo inna
wysokość) 88 ma wszystkie klatki równe; pozostałe sześć jest w tabeli wyżej.

Inną wysokość wskazano w 18 plikach. W pięciu sprawdzonych dłuższym odcinkiem
(45 s: `Hugo_6`, `Stereo_Blaster_Pro_Demo_N` i trzy moduły CMC) różnica znika.
W pozostałych z typu B i RMT rejestry są równe, poza losowanym
`Pharaohs_Curse`.

`Nexuss` (typ D) różni się naprawdę. Sauti liczy okres przerwania 392 takty
(14 × 28), a ASAP zgłasza przerwania nawet co 103 takty, choć licznik zerowany
w każdym z nich potrzebuje co najmniej 364. Sauti zostaje przy swoim.

## Powtórzenie

Zbiór ASMA, `asapconv` i `asapscan` pozostają poza repozytorium.

```sh
python3 tests/probe_atari8_asap_spectrum.py --player build/probe_maktabasauti_pcm \
  --asapconv ASAPCONV PLIKI...
python3 tests/probe_atari8_asap_registers.py --asapscan ASAPSCAN \
  --sap-trace TRACE_SAPB --rmt-trace TRACE_RMT PLIKI...
```

`probe_maktabasauti_pcm` powstaje z `tests/probe_maktabasauti_pcm.c`
i biblioteki, a narzędzia śledzące z `tests/trace_atari8_sapb.c`
i `tests/trace_atari8_rmt_writes.c`.

## Kolejne etapy weryfikacji SAP

1. Ustalić przyczynę powtarzalnej różnicy w `Mental_Age_Demo` i odtworzyć
   ją w syntetycznym teście IRQ. Porównywać oba tryby z pełną klatką ASAP
   i sprawdzać, czy utwór 1 zachowuje zgodność 500/500.
2. Sprawdzić pozostałe przypadki SAP na lokalnym zbiorze. Oddzielić
   rozbieżności CPU, IRQ, FASTPLAY i RANDOM od ograniczeń narzędzi odniesienia.
3. Dla każdej obsługiwanej odmiany sprawdzić PCM, koniec odtwarzania
   i przewijanie względem odtwarzania od początku. Powtórzyć testy
   PAL, NTSC, mono i stereo z kontrolą pamięci.

### Mental_Age_Demo, utwór 0

Opcja `--ranges` w powyższym poleceniu wypisuje wszystkie przedziały
rozbieżnych klatek, od 1 i z oboma końcami włącznie. W trybie
`frame-restart` w przedziale 97–128 i ponownie 289–320 układ różnic
jest identyczny po przesunięciu o 192 klatki. Pozostałe różnice występują
w klatkach 258, 262, 264, 267, 277, 285, 455 i 464.

W interwale 93 Sauti zeruje IRQEN w takcie 35557 i włącza je ponownie
w 35563. Zapisy do $D205, $D204 i $D206 kończą się już po granicy
35568. W kolejnym interwale pojawia się dodatkowe potwierdzenie IRQ
w takcie 30337. Próba przerwania procedury na granicy interwału
przesunęła pierwszą różnicę z klatki 97 na 99, lecz wciąż dała 52
rozbieżne klatki na 500. Dekoder zachował dotychczasowe zachowanie.
Następny pomiar powinien objąć ponowne uzbrojenie timera po wyłączeniu
IRQ w klatce 98 i porównać ten sam fragment 192 klatki później.

### Ponowne włączenie IRQ i przeładowanie timera 4

W interwałach 99 i 291 (indeksy 98 i 290 w śladzie) Sauti w trybie
`frame-restart` i pełna klatka ASAP włączają IRQEN w takcie 1785.
W obu interwałach Sauti zapisuje do AUDF4 kolejno $32 i $35, a ASAP
$35 i $32. Różnica jest widoczna już na wyjściu CPU przed przyjęciem
pierwszego zapisu przez POKEY. W pierwszym fragmencie poprzedza ją
zapis $10 w takcie 35595 interwału 93, po granicy FASTPLAY.
W drugim fragmencie różne wartości AUDF4 występują już w interwale 282.
Powtarzalny układ klatek nie dowodzi identycznego przebiegu IRQ.

Syntetyczny test `timer4_reload` w
`tests/probe_atari8_pokey_irq_pin_reference.c` porównuje Sauti z C012294
przy identycznych zapisach. Po pierwszym zboczu IRQ ustawia początek
pomiaru na 0. Dla AUDCTL=$28 i AUDF4:AUDF3=$001B następne zbocze
przypada na takt 34. Przy przejściu na $3566 każdy bajt zapisany do
taktu 32 włącznie wpływa na kolejny okres. Dla odstępu 6 taktów
i zapisu młodszego bajtu jako pierwszego otrzymano następujące wyniki.

| Takt zapisu AUDF4 | Wartość użyta do przeładowania | Następne zbocze po takcie 34 |
|---|---|---|
| 24–32 | $3566 | 13711 |
| 33–38 | $0066 | 143 |
| 39–44 | $001B | 68 |

Wszystkie 336 kombinacji PAL/NTSC, kolejności bajtów, odstępów 6–9
i terminów 24–44 przeszły porównanie IRQST i linii IRQ co takt.
Test uruchamia się w `tests/run_atari8_pokey_clock_tests.sh` po ustawieniu
`RMT_POKEY_REFERENCE_DIR` na katalog ze źródłami C012294 zgodnymi z
`tests/atari8_pokey_reference_sources.json`. Ten pomiar izoluje układ
POKEY. Pozostaje sprawdzić, kiedy CPU wybiera jedną z dwóch wartości
AUDF4 podczas przerwania przechodzącego przez granicę FASTPLAY.

### SAP B — zgłoszenie IRQ w ostatnim takcie RTS

Test `test_timer4_return_edge` w `tests/test_atari8_sapb.c` przesuwa zbocze
przerwania timera 4 przez koniec PLAYER. W wersji `83d524f2` dla PAL,
trybu standardowego i AUDF3=15 procesor kończył interwał z aktywnym
IRQ timera 4 bez wykonania procedury. Zbocze w ostatnim takcie RTS
przychodzi po sprawdzeniu IRQ przez 6502. Podczas oczekiwania na następny
PLAYER linia pozostaje aktywna i nie pojawia się kolejne zbocze.

Po powrocie do znacznika hosta SAP B sprawdza teraz również poziom
niemaskowanego IRQ po takcie oczekiwania. Reguły próbkowania podczas
instrukcji CPU pozostają bez zmian. Test sprawdza pojedynczą obsługę,
stos i termin FASTPLAY dla AUDF3 od 8 do 32, obu trybów, PAL mono
i NTSC stereo. Dla AUDF3=15 porównuje także 256 ramek PCM po przewinięciu
do ramki 73 z odtwarzaniem od początku przy 8 kHz.

Próba do 64 wywołań PLAYER na domyślny utwór w 3655 plikach SAP B
zachowała statusy wykonania. Dla `Mental_Age_Demo` wyniki pełnych klatek
ASAP pozostały bez zmian. W śladzie Sauti w interwale 93 instrukcja
pod $4226 rozgałęzia się w takcie 35566 na podstawie wartości 1
odczytanej z $0E. Zerowanie $0E pod $423D zaczyna się w takcie 35571,
już po granicy FASTPLAY. W następnym interwale CPU odczytuje 0
i wykonuje inkrementację pod $4228. To osobny przypadek przerwania
rozpoczętego przed granicą i kończonego po niej.

### Stan stosu przy kolejnym PLAYER i zakres pomiaru

W pełnej klatce ASAP po odczycie $0E pod $4224 w takcie 35561
interwału 93 procesor przechodzi do następnego wywołania z SP=$FB
i $0E=1. Pod $3D08 ma już SP=$F9 po JSR. Sauti w `frame-restart`
kończy obsługę IRQ, zeruje $0E i wchodzi pod $3D08 z SP=$FD.
Różnica czterech bajtów odpowiada ramce IRQ i zapisanemu akumulatorowi.
W bieżącym modelu Sauti nie porzucamy procedury przy tej granicy.
Sam eksperyment z przerwaniem IRQ nie zmniejszył liczby różnic.

`probe_atari8_sap_full_frame.py` wymaga teraz potwierdzenia
`# stimer=physical` w śladzie. Przy ręcznym uruchamianiu
`trace_atari8_sapb` tryby `format` i `auto` już wybierają ten model.
Do jawnego `standard` lub `frame-restart` należy dodać
`--experimental-stimer` na końcu polecenia, tak jak w narzędziu
renderującym. Bez tej opcji jawne tryby diagnostyczne zachowują
starszy model. Powtórzenie czterech pomiarów z tabeli na dekoderze
`cec6cd94` z fizycznym STIMER potwierdziło wszystkie wyniki.

Ślad obejmuje również ostatnią ukończoną klatkę. Zapis w takcie
35568 należy do pierwszej klatki PAL, a zapis w takcie 35569 do drugiej.
Liczbę interwałów FASTPLAY zaokrąglamy w górę raz dla całego pomiaru.
Przy FASTPLAY 208 na dwie klatki PAL wystarczą trzy wywołania.
Test syntetyczny kończy czwarte instrukcją JAM, aby wykryć wykonanie
poza żądanym zakresem.

## Zgodność PCM przy przewijaniu SAP B

Sonda `tests/probe_atari8_sap_service_stream.c` porównuje kolejne próbki
z wyjścia dekodera z odczytem buforowanym w porcjach po 257 ramek.
Obie ścieżki używają fizycznego STIMER od INIT. Dotyczy to też domyślnej
próby SAP D, w której wcześniej tylko odczyt buforowany włączał ten model.
Opcja `--standard` wybiera B lub C, a `--frame-restart` wybiera B.
Porównanie sprawdza spójność wewnętrzną Sauti. Nie rozstrzyga zgodności
brzmienia z ASAP ani z fizycznym Atari.

Pełne TIME dla `Mental_Age_Demo.sap` przy 48 kHz, bez powtarzania LOOP.
Pozycje okien to indeksy ramek PCM od zera na granicach FASTPLAY, które
procesor przekroczył w trakcie wykonywania procedury. Sonda wybiera do
dwóch takich granic oddalonych o ponad sekundę i zaczyna sprawdzanie
jedną ramkę PCM przed każdą z nich.

| Utwór | Tryb | Zgodne ramki PCM | Granice objęte skokiem | Punkt kontrolny |
|---|---|---:|---|---:|
| 0 | standard | 10 997 280 | 89 529, 248 371 | 220 s |
| 0 | frame-restart | 10 997 280 | 89 529, 628 630 | 220 s |
| 1 | standard | 4 435 680 | brak przekroczeń | 90 s |
| 1 | frame-restart | 4 435 680 | brak przekroczeń | 90 s |

Po powrocie do punktu kontrolnego sonda porównuje 2400 ramek PCM.
Sprawdza też ostatnią próbkę, powtórny odczyt EOF, skok na koniec,
odrzucenie skoku poza TIME bez zmiany pozycji i powrót na początek.

```sh
for song in 0 1; do
  for mode in standard frame-restart; do
    "$SERVICE_STREAM" Mental_Age_Demo.sap "$song" 48000 --declared-time "--$mode"
  done
done
```

W syntetycznym teście PAL przy 8 kHz i TIME 10,005 s ostatni interwał
zawiera punkt kontrolny przy 10 s i dodatkowe 40 ramek. Dawniej stan EOF
producenta wykluczał cały bufor z pamięci podręcznej. Teraz dekoder
zachowuje stan z nieodczytaną końcówką. Skok do ramki 80 001 wymaga
pominięcia jednej ramki zamiast odtworzenia 80 001 od początku.
Po powrocie do ramki 80 000 wszystkie 40 ramek pozostaje dostępnych,
a kolejny odczyt zwraca EOF. Stany błędów nadal nie są zapisywane.

## Rozdzielenie różnic planowania IRQ w Mental_Age_Demo

`tests/probe_atari8_sap_irq_timing.py` buduje tymczasowy wariant
`frame-restart` i porównuje go z pełną klatką ASAP. Wymaga SAP B
z jednym wywołaniem PLAYER na klatkę. Maska 0 zachowuje działanie
Sauti. Pozostałe maski sumują następujące eksperymenty.

- 1 przerywa obsługę IRQ po powrocie PLAYER na pierwszej granicy
  instrukcji osiągającej termin FASTPLAY. Stan stosu pozostaje w pamięci.
- 2 grupuje dziewięć taktów odświeżania na początku linii obrazu.
- 4 przy wejściu w instrukcję sprawdza aktualny poziom IRQ i flagę I,
  pomijając zwykłą regułę próbkowania NMOS 6502.

Wszystkie zmiany są lokalne dla tymczasowej kompilacji. Uproszczone
odświeżanie i próbkowanie IRQ służą do wyjaśnienia różnic między
emulatorami. Brak podstaw, by wprowadzić je do odtwarzacza jako
dokładniejszy model sprzętu.

### Utwór 0, liczba zgodnych stanów słyszalnych rejestrów na 500 klatek

| Maska | Granica wideo | Po zakończeniu interwału |
|---:|---:|---:|
| 0 | 448 | 447 |
| 1 | 448 | 448 |
| 2 | 450 | 449 |
| 3 | 478 | 478 |
| 4 | 448 | 447 |
| 5 | 472 | 472 |
| 6 | 450 | 449 |
| 7 | 499 | 500 |

Z zachowaniem natywnego INIT (`--native-init`) maska 7 daje 495 i 496.
W pełnym eksperymencie jedyna różnica na granicy wideo występuje
w klatce 258. Zapis $D205 przypada na takt 35571 w śladzie Sauti
z maską 7 i 35569 w lokalnej pełnej klatce ASAP. Oba zapisy następują
po 35568. Skaner ASAP uwzględnia zakończoną instrukcję, podczas gdy
ślad wideo Sauti zachowuje stan sprzed tego zapisu.

### Dłuższy pomiar

Liczbę klatek zaokrąglono w górę do końca interwału obejmującego TIME.
Dla utworu 0 natywny `frame-restart` uzyskał na granicach wideo
9289/11424. Maska 7 dała 11344/11424 na granicach i 11346/11424
po zakończeniu interwałów. W drugim pomiarze pierwsza różnica przypada
na klatkę 654. Po uwzględnieniu również wyciszonych rejestrów po
normalizacji wynik wynosi odpowiednio 11341 i 11343. Utwór 1 uzyskał
4608/4608 dla obu masek i obu sposobów próbkowania. Nie porównywano PCM.

```sh
python3 tests/probe_atari8_sap_irq_timing.py --source "$ASAP_SRC" --song 0 Mental_Age_Demo.sap
python3 tests/probe_atari8_sap_irq_timing.py --source "$ASAP_SRC" --song 0 --frames 11424 --mask 0 --mask 7 Mental_Age_Demo.sap
python3 tests/probe_atari8_sap_irq_timing.py --source "$ASAP_SRC" --song 1 --frames 4608 --mask 0 --mask 7 Mental_Age_Demo.sap
```

### Wywołanie PLAYER i IRQ podczas JSR

W trybie SAP B `frame-restart` host wykonuje teraz JSR pod adresem
$D200 przez magistralę emulowanego CPU. Instrukcja jest widoczna
wyłącznie przy pobieraniu wywołania hosta. Nie nadpisuje RAM i nie
zmienia zwykłych zapisów POKEY. Adres powrotu po RTS pozostaje $D203.
Tryb standardowy zachowuje dotychczasowe wywołanie hosta.

Wcześniej host wpisywał adres na stos i czekał sześć taktów. Tym samym
zgłoszenie w ostatnim takcie JSR mogło wyprzedzić pierwszą instrukcję
PLAYER. Test `test_restart_call_irq` ustawia szybki połączony timer 4
i zapisuje w procedurze przerwania głębokość stosu oraz przerwany PC.
W 32 wariantach PAL i NTSC obejmuje zbocza od taktu 0 do 7, z jednym
postojem odświeżania ANTIC i bez niego.

| Zgłoszenie IRQ | Przerwany PC w teście | Bajty zajęte na stosie |
|---|---|---:|
| Przyjęte przed JSR | $D200 | 3 |
| Do próbkowania w piątym cyklu CPU JSR włącznie | $2100 | 5 |
| Po próbkowaniu, po wykonaniu INC przez PLAYER | $2102 | 5 |

Przy postoju ANTIC piąty cykl CPU wypada w szóstym takcie zegara
głównego. Podczas testów na 11-sekundowych odcinkach przy 48 kHz
`Mental_Age_Demo` i `Decision_in_the_Desert` w trybie restartu oraz
`Microx` w SAP D zachowały zgodność bezpośredniego i buforowanego PCM
oraz przewijania. W pierwszych 500 klatkach utworu 0 `Mental_Age_Demo`
wynik natywnego restartu pozostał na poziomie 448/500 na granicach wideo.

Osobną różnicę w masce 7 widać przed klatką 654. Pod koniec interwału
653 pełna klatka ASAP uwzględnia zapis AUDF4 w takcie 35571. Wariant
diagnostyczny przerywa już procedurę i pomija ten zapis. W następnym
interwale ślad ASAP zawiera dwa potwierdzenia IRQ, a wariant diagnostyczny
trzy. Zmiana JSR nie usuwa tej różnicy w planowaniu końca interwału.

W porównaniu z rewizją `0b5f6b49` wymuszony `frame-restart` wykonał
po 64 interwały dla domyślnego utworu każdego z 3655 plików SAP B
bez nowych błędów. Próba porównywała status wykonania, bez oceny
równoważności PCM całego zbioru.

## SAP B — niezależna weryfikacja IRQ od INIT

Sonda `tests/probe_atari8_sap_irq_reference.c` może obserwować natywne
wykonanie SAP B od pierwszego taktu. W tej kompilacji GNU ld przechwytuje
inicjalizację maszyny i ustawianie wejścia IRQ CPU. Sonda podłącza
obserwatora zapisów przed INIT oraz sprawdza ciągłość zegara, również
podczas oczekiwania na następny PLAYER. Po zapisie POKEY sprawdza też
stan w tym samym takcie. Stąd więcej obserwacji niż unikatowych taktów.
Modele SAP D zachowują kwalifikację po pierwszym STIMER+4.

C012294 otrzymuje te same zapisy i odstępy czasu co POKEY w Sauti.
Na starcie referencja otrzymuje SKCTL=3 zgodnie z kontraktem odtwarzacza.
Nie synchronizujemy liczników i nie podajemy IRQ referencji do CPU.
`Mental_Age_Demo.sap` w badanym oknie nie zapisuje STIMER.
Porównanie obejmuje utwór 0, PAL, 48 kHz, od INIT przez 11 424 pełne
interwały, włącznie z końcówką ostatniego interwału po TIME.

| Tryb | Takty główne | Obserwacje IRQ | Zapisy POKEY | Pierwsze IRQ w obu modelach |
|---|---:|---:|---:|---:|
| standard | 406 330 298 | 418 891 191 | 191 557 | 74 466 |
| frame-restart | 406 364 409 | 418 937 266 | 191 677 | 108 582 |

W obu przebiegach liczba różnic trzech bitów IRQST, stanu linii IRQ
i wejścia IRQ CPU wyniosła zero. W obu trybach kopia sondy z odwróconym
odczytem wejścia CPU w takcie 10 001 zwróciła kod 1 i wskazała dokładnie
jeden błąd CPU w tym takcie. Status i linia POKEY pozostały zgodne.

Wynik potwierdza zgodność z C012294 dla **każdego z dwóch osobnych
przebiegów zapisów**. Harmonogramy CPU już na wejściu różnią się liczbą
zapisów. Test nie rozstrzyga, który odpowiada sprzętowi, ani czy CPU
przyjmuje IRQ we właściwej instrukcji. Nie ocenia też PCM.
Kod 2 oznacza brak podstaw do porównania, m.in. dla okna bez aktywnego
timera. Pierwszych pięć interwałów utworu 1 nie włącza żadnego timera.

### Odtworzenie

Potrzebne są pliki C012294 przypięte w
`tests/atari8_pokey_reference_sources.json` i linker z obsługą `--wrap`.
Poniższe polecenia włączają dodatkowe testy PAL/NTSC w zestawie SAP,
a następnie uruchamiają pomiar na lokalnym pliku. Zwykła kompilacja
bez `SAP_B_IRQ_FROM_RESET` nie wymaga tych przechwyceń.

```sh
SAP_B_IRQ_FROM_RESET=1 RMT_POKEY_REFERENCE_DIR="$REF" sh tests/run_atari8_sap_tests.sh
for mode in b-standard-reset b-restart-reset; do
  build/sap-regression/irq-reference Mental_Age_Demo.sap 11424 "$mode" 0
done
```

### Przyjęcie IRQ i wejście do procedury obsługi

Te same polecenia w trybie `SAP_B_IRQ_FROM_RESET=1` sprawdzają teraz
także kroki CPU. Sonda zapisuje stan IRQ z C012294 po każdej ukończonej
operacji magistrali. Postój ANTIC lub WSYNC może wydłużyć operację,
więc liczba taktów głównych i liczba cykli CPU są rozliczane oddzielnie.

Oczekiwane zgłoszenie powstaje z odczytu IRQ w przedostatnim cyklu
instrukcji. Dla wykonanego skoku warunkowego w obrębie strony używamy
cyklu pobrania kodu operacji. Dla RTI sonda odczytuje flagę I z bajtu
statusu zdjętego ze stosu. Dla CLI, SEI i PLP obowiązuje poprzednia
wartość I. Osobno zliczamy zgłoszenia podczas bezczynności hosta.
Sonda rozpoznaje wejście do IRQ po siedmiu operacjach magistrali,
sprawdza adresy i wartości zapisane na stosie, flagę I, wektor
$FFFE/$FFFF oraz wynikowy PC. BRK nie jest liczony jako IRQ.

Utwór 0 `Mental_Age_Demo`, 11 424 interwały w każdej próbie.

| Tryb | Sprawdzone próbkowania | Przyjęte podczas instrukcji | Podczas bezczynności | Wejścia IRQ | Błędy próbkowania / wejścia |
|---|---:|---:|---:|---:|---:|
| standard | 12 346 280 | 4689 | 18 367 | 23 056 | 0 / 0 |
| frame-restart | 12 358 100 | 4784 | 18 296 | 23 080 | 0 / 0 |

W kopii testowej CPU przesunięcie zwykłego próbkowania na ostatni cykl
instrukcji w pierwszych 500 interwałach wywołało 38 błędów próbkowania
i 38 błędów wejścia w trybie standardowym. W trybie restartu było ich
odpowiednio 36 i 36. W obu próbach sam poziom IRQ, IRQST i pin POKEY
pozostały zgodne. Testy syntetyczne PAL i NTSC obejmują maskowanie IRQ,
wykonanie procedury podczas PLAYER oraz wybudzenie po RTS.

C012294 dostarcza niezależny sygnał timera. Sonda weryfikuje przyjęte
reguły próbkowania na operacjach magistrali wykonanych przez Sauti.
Nie emuluje drugiego procesora ani niezależnego harmonogramu ANTIC.
Różnica 24 wejść IRQ między trybami dotyczy dwóch różnych przebiegów
wywołań PLAYER i wymaga oddzielnej oceny harmonogramu.

### SAP C — przerwania między wywołaniami PLAYER+6

W teście syntetycznym timer 1 zgłasza IRQ po RTS. Przed poprawką licznik
wejść w procedurę pozostawał zerowy po pierwszym okresie. Teraz typ C
obsługuje IRQ podczas oczekiwania na następny termin FASTPLAY. Test
obejmuje PAL mono i NTSC stereo, maskowanie, powrót przez RTI po terminie,
zachowanie fazy i przerwanie zawieszonej procedury przez limit czasu.

Sonda `c-standard-reset` w teście `--b-reset` porównuje timer 4 z C012294
od inicjalizacji. W PAL i NTSC na cztery okresy przypadają cztery wejścia
IRQ podczas PLAYER albo cztery wybudzenia po RTS, zależnie od długości
pętli. Nie wykryto różnic IRQST, pinu IRQ, próbkowania ani wejść CPU.

Dla 1636 lokalnych plików typu C pierwsze 64 okresy domyślnego utworu
w trybie zliczania przy 48 kHz zakończyły się bez błędu przed i po zmianie.
Na końcach okresów nie zaobserwowano ustawionego `irq_accepted`. Ten pomiar
nie wykrywa przerwań obsłużonych wewnątrz okresu.

Osobno dla Hugo_1, Fatum i Fatum_Ingame porównano po 528 000 ramek PCM
przy 48 kHz z liniowym odtwarzaniem Sauti. Przewijanie od początku i od
punktu kontrolnego oraz reset przeszły test bez pominiętych terminów.
Porównanie obejmuje pierwsze 11 sekund i nie ocenia zgodności PCM z ASAP.

### Mental_Age_Demo — rozdzielenie fazy INIT i wywołania PLAYER

Sonda `probe_atari8_sap_b_schedule.py` krzyżuje cztery ustawienia
w tymczasowych kopiach źródeł. Bit 1 dodaje dziewięć cykli przed INIT,
2 wyrównuje początek odtwarzania do FASTPLAY z przesunięciem 9,
4 wybiera wywołanie przez JSR z trybu restartu, 8 ustawia SP i flagi
jak przy restarcie. Maska 0 odpowiada standardowi, 15 trybowi restartu.
Dla obu porównano po 500 surowych klatek rejestrów utworu 0 ze zwykłą
sondą bez modyfikacji. Wszystkie były identyczne.

| Maska | Start w cyklach | IRQ po INIT | Zgodne klatki rejestrów słyszalnych kanałów z 11 424 | Pierwsza różnica |
|---|---:|---:|---:|---:|
| 0, 8 | 1466 | 23 056 | 7441 | 25 |
| 1, 9 | 1475 | 23 054 | 11 140 | 25 |
| 2, 10 | 35577 | 23 054 | 10 711 | 25 |
| 3, 11 | 35577 | 23 054 | 10 713 | 97 |
| 4, 12 | 1466 | 23 058 | 7272 | 25 |
| 5, 13 | 1475 | 23 052 | 11 098 | 25 |
| 6, 14 | 35577 | 23 076 | 9457 | 25 |
| 7, 15 | 35577 | 23 080 | 9289 | 97 |

Dla przejścia 0 → 1 → 3 → 15 różnica 24 IRQ rozkłada się na −2, 0
i +26. Wpływ JSR zależy od fazy. Przy przejściu 0 → 4 przybywają tylko
dwa IRQ. Żadna próba nie pominęła terminu ani nie porzuciła PLAYER.
Dla utworu 1 wszystkie maski dały 4608/4608 i zero wejść IRQ.
Licznik sprawdza przyjęte IRQ przed krokiem CPU, bez NMI. Wyniki skrajnych
masek potwierdzają wcześniejsze zliczenie wejść na magistrali.

Porównanie z pełnym skanerem ASAP dotyczy granic wideo. Dziewięć cykli
przed INIT poprawia wynik standardu w tym pliku, lecz pierwsza różnica
pozostaje w klatce 25. Sam ten pomiar nie uzasadnia zmiany fazy dla
całego SAP B. Sonda pomija syntezę PCM.

```sh
python3 tests/probe_atari8_sap_b_schedule.py --source "$ASAP_SRC" --jobs 8 --song 0 --frames 11424 Mental_Age_Demo.sap
python3 tests/probe_atari8_sap_b_schedule.py --source "$ASAP_SRC" --jobs 8 --song 1 --frames 4608 Mental_Age_Demo.sap
```

### Mental_Age_Demo — PCM dla wariantów harmonogramu

Osobny przebieg z `--pcm-ms` porównuje Sauti z lokalnym `asapconv` 8.0.1
(PCM 16-bitowy, mono, 44 100 Hz). Oba sygnały zaczynają się od pierwszej
próbki wyjścia. Sonda wymaga pełnej zadanej długości. Nie przesuwa próbek
ani nie dostraja zegarów. Dla masek 0 i 15 porównano dodatkowo pierwsze
88 200 ramek utworu 0 z osobnym `render_atari8_sapb.c` skompilowanym
dla 44 100 Hz. W obu przypadkach wszystkie próbki Sauti były identyczne.

Kolumny po liczbie identycznych próbek podają korelację przebiegu, zmian
poziomu (RMS pierwszych różnic w oknach 20 ms) oraz widma w czasie
(okna Hann po 1024 próbki, po wyrównaniu wzmocnienia dla całego utworu).
Są to trzy różne miary. Wartości korelacji nie określają odsetka
poprawnych próbek.

| Utwór | Maska | Identyczne próbki z ASAP | Przebieg | Poziom | Widmo |
|---|---:|---:|---:|---:|---:|
| 0 | 0 | 47 119 / 10 103 751 | 0,045283 | 0,902008 | 0,940735 |
| 0 | 1 | 47 208 / 10 103 751 | −0,024017 | 0,900265 | 0,939277 |
| 0 | 3, 11 | 47 242 / 10 103 751 | 0,012168 | 0,900248 | 0,939958 |
| 0 | 5 | 47 182 / 10 103 751 | −0,021060 | 0,899830 | 0,939323 |
| 0 | 15 | 47 190 / 10 103 751 | 0,033935 | 0,901383 | 0,940066 |
| 1 | 0 | 1141 / 4 075 281 | 0,009025 | 0,974223 | 0,954165 |
| 1 | 1 | 1169 / 4 075 281 | 0,032541 | 0,974244 | 0,954134 |
| 1 | 15 | 1113 / 4 075 281 | 0,019402 | 0,974741 | 0,953391 |

Dziewięć cykli przed INIT poprawia wynik rejestrów utworu 0, ale przy
przejściu z maski 0 na 1 korelacje widma i poziomu lekko spadają.
Także w utworze 1 pełna zgodność klatek rejestrów współistnieje z niską
korelacją przebiegu. Oprócz fazy generatorów istotna jest precyzja zegara.
W lokalnym źródle ASAP funkcja `PokeyPair_GetSampleFactor` daje dla PAL
6519 jednostek na cykl przy skali 2^18. Dla 1 773 447 cykli na sekundę
odpowiada to 44 102,1003 próbki wobec 44 100 w Sauti. Po 229,11 s różnica
wynikająca z samego przelicznika wynosi około 481 próbek. To oszacowanie
arytmetyczne, nie pomiar rzeczywistego przesunięcia sygnału.

```sh
python3 tests/probe_atari8_sap_b_schedule.py --source "$ASAP_SRC" --song 0 --pcm-ms 229110 --mask 0 --mask 1 --mask 3 --mask 5 --mask 11 --mask 15 Mental_Age_Demo.sap
python3 tests/probe_atari8_sap_b_schedule.py --source "$ASAP_SRC" --song 1 --pcm-ms 92410 --mask 0 --mask 1 --mask 15 Mental_Age_Demo.sap
```

### Pomiar dryfu zegara na dwóch wersjach ASAP

Opcja `--clock-pair` buduje w katalogu tymczasowym dwie wersje
`asapconv` z tych samych lokalnych źródeł. Przed zmianami sprawdza SHA-256
pliku `asap.c`. W obu utworach pełny WAV ze zwykłej kompilacji był
identyczny bajtowo z wynikiem zainstalowanego ASAP 8.0.1. Wariant
`rational` wylicza pozycję zmian sygnału i koniec ramki w jednostkach
2⁻¹⁸ próbki, przenosząc resztę dzielenia przez częstotliwość zegara
między ramkami. Zachowuje tablicę sinc i częstotliwości zegara ASAP.
To eksperyment diagnostyczny. Pliki źródłowe ASAP i zegar Sauti
pozostają bez zmian.

Porównanie **dwóch wersji ASAP** w pięciu równomiernie rozmieszczonych
oknach po 8192 próbki wykazało następujące opóźnienie zwykłej wersji.
Sonda szuka maksimum korelacji w zakresie od −1024 do +1024 próbek,
bez podpowiedzi wynikającej ze stosunku częstotliwości.

| Utwór | Opóźnienie w kolejnych oknach w próbkach | Najniższa korelacja po przesunięciu |
|---|---|---:|
| 0 | 0, 120, 241, 361, 481 | 0,9695 |
| 1 | 0, 49, 97, 146, 194 | 0,9802 |

W osobnym porównaniu **Sauti z obiema wersjami ASAP** nie przesuwano
sygnału. Każda para liczb podaje najpierw wynik zwykłego ASAP, następnie
wariantu z przenoszeniem reszty. Wykorzystano pełne czasy TIME.

| Utwór | Maska | Przebieg | Poziom | Widmo |
|---|---:|---:|---:|---:|
| 0 | 0 | 0,045283 → 0,120833 | 0,902008 → 0,992767 | 0,940735 → 0,979903 |
| 0 | 1 | −0,024017 → 0,417592 | 0,900265 → 0,994376 | 0,939277 → 0,980782 |
| 0 | 15 | 0,033935 → 0,282790 | 0,901383 → 0,993475 | 0,940066 → 0,979881 |
| 1 | 0 | 0,009025 → 0,011793 | 0,974223 → 0,992038 | 0,954165 → 0,969644 |
| 1 | 15 | 0,019402 → 0,033675 | 0,974741 → 0,992257 | 0,953391 → 0,968989 |

Po wyeliminowaniu dryfu maska 1 ma najwyższe trzy korelacje w utworze 0
spośród badanych wariantów. Wynik zależy od precyzji zegara odniesienia.
Dla utworu 1 nadal trzeba zbadać fazy generatorów i tor PCM mimo zgodnych
klatek rejestrów. Te wyniki nie potwierdzają zgodności ze sprzętem.

```sh
python3 tests/test_atari8_sap_b_schedule.py
python3 tests/probe_atari8_sap_b_schedule.py --source "$ASAP_SRC" --clock-pair --song 0 --pcm-ms 229110 --mask 0 --mask 15 --mask 1 Mental_Age_Demo.sap
python3 tests/probe_atari8_sap_b_schedule.py --source "$ASAP_SRC" --clock-pair --song 1 --pcm-ms 92410 --mask 0 --mask 15 Mental_Age_Demo.sap
```

### SAP B/C — faza dzielników przed INIT

Wcześniejsze pomiary PCM opisują stan do `d681978d` włącznie. W SAP B/C
odtwarzacz przekazuje sterowanie do INIT z już zwolnionym SKCTL. Dotąd
oba dzielniki startowały z fazą zerową. Teraz przyjmują fazę taką jak
po ustabilizowanym Init POKEY, z opóźnieniem propagacji do wyjścia.
Pierwsze przełączenia czystego tonu przy AUDF=0 przypadają na cykle 25
i 84 dla dzielników 28 i 114. Test `test_prescaler_start` sprawdza te
granice na obu układach w typach B i C. Przed poprawką test zawodził.
Nie zmieniono wspólnego resetu POKEY, typów D/S ani modelu slow IRQ.

Sonda `probe_atari8_sap_gate_reference.c` przekazuje te same zapisy do
C012294 od początku INIT. Przed każdym odczytem miksera porównuje osobno
cztery wyjścia generatorów, stan po filtrze górnoprzepustowym i stan
kanałów z niezerową głośnością poza trybem volume-only. Pole `first`
dotyczy pierwszego błędu na takim aktywnym kanale. Kod zakończenia 1
obejmuje też różnice na kanałach wyciszonych. Model odniesienia nie
steruje procesorem Sauti. Sonda nie ocenia charakterystyki analogowej.

Przed poprawką w pierwszych 100 interwałach standardowych utworu 1
`Mental_Age_Demo` różnice na aktywnych kanałach wystąpiły w 2 625 237
cyklach, od cyklu 41 521. Dla utworu 0 było to 1 350 849 cykli od 37 601.

| Utwór | Tryb | Cykle z INIT po poprawce | Cykle z różnicą na dowolnym wyjściu |
|---|---|---:|---:|
| 0 | standard | 406 330 298 | 0 |
| 0 | restart | 406 364 409 | 0 |
| 1 | standard | 163 898 811 | 0 |
| 1 | restart | 163 932 921 | 0 |

Ponowny pomiar IRQ utworu 0 potwierdził 23 056 i 23 080 wejść bez
błędów. Wyniki porównania klatek rejestrów z ASAP nie zmieniły się.
W trybie standardowym po poprawce korelacja poziomu i widma z wariantem
`rational` wynosi 0,992817 i 0,980256 dla utworu 0 oraz 0,992246
i 0,969664 dla utworu 1. Korelacja przebiegu wynosi odpowiednio 0,134514
i −0,008020. Zgodność sygnałów cyfrowych dla tych samych zapisów
nie gwarantuje identycznego PCM z innym odtwarzaczem.

Sprawdzono również po 64 interwały Hugo_1, Fatum, Fatum_Ingame
i Decision_in_the_Desert bez różnic wyjść. Dla Hugo_1 i Mental_Age_Demo
standardowe odtwarzanie buforowane, skoki i reset zachowały zgodność
z liniowym PCM Sauti po 528 000 ramek przy 48 kHz.

```sh
core=src/decoders/retro/atari8
cc -O2 -std=c11 -I"$core" -I"$RMT_POKEY_REFERENCE_DIR" \
  -Wl,--wrap=atari8_machine_init,--wrap=atari8_pcm_pokey_dac,--wrap=atari8_cpu_step \
  tests/probe_atari8_sap_gate_reference.c "$RMT_POKEY_REFERENCE_DIR/c012294.c" \
  "$core"/atari8_{cpu,machine,core,pokey,pcm,sapb,sapb_stream,sap_stream,sapr}.c \
  -lm -o build/sap-gates
for mode in standard restart; do
  build/sap-gates Mental_Age_Demo.sap 11424 "$mode" 0
  build/sap-gates Mental_Age_Demo.sap 4608 "$mode" 1
done
```

### SAP B/C — synchronizacja dwutonowa i przegląd zbioru

W pierwszych 16 interwałach domyślnych utworów 5291 plików wykryto
siedem rozbieżności aktywnych wyjść względem C012294. Wszystkie używają
SKCTL $8B i niezależnego szybkiego timera 1 z wolnym timerem 2.
Obsługa SAP B/C uwzględnia teraz dwa zegary propagacji przeładowania,
zachowuje impuls timera 1 już w drodze i uwzględnia stan linii danych
w chwili włączenia wymuszonego zera. Pozostałe kanały zachowują zwykły
moment pobrania AUDF. Wcześniejsza próba z samym wydłużeniem okresu
o dwa cykle przeszła krótkie okno, ale po 500 interwałach trzy pliki
nadal miały rozbieżności. Nie zmieniono wspólnego modelu POKEY.

Po poprawce każdy z siedmiu plików przeszedł 4040 interwałów NTSC
FASTPLAY 262 w trybie standardowym, obejmujących całe TIME 01:07.40.
Na żadnym zegarze nie stwierdzono rozbieżności generatorów ani sygnałów
po filtrze. Dotyczy to Donkey_Kong_Country_Stick, EXO_Area2_Theme,
EXO_Area3_Theme, EXO_Area4_Theme, EXO_Area5_Theme, EXO_Title
i Super_Mario_World_Overworl. Dodatkowo po 528 000 ramek PCM na plik
przy 48 kHz przeszło porównanie odtwarzania buforowanego, skoków i resetu
z liniowym Sauti. To osobny pomiar 11 sekund bez porównania PCM z ASAP.

| Typ | Pliki .sap | Podutwory | Aktywne zgodne przez 16 interwałów | Bez aktywnych generatorów w tym oknie |
|---|---:|---:|---:|---:|
| B | 3655 | 4907 | 4757 | 150 |
| C | 1636 | 2250 | 2204 | 46 |

Wyniki dotyczą lokalnego katalogu sap-fuzz-corpus, plików z rozszerzeniem
.sap i nagłówkiem TYPE B lub C. Chromatics.sap, utwór 0, wymagał ponowienia
w trybie restartu. Dla 196 nieaktywnych podutworów wydłużono okno do 256
interwałów. Aktywność i zgodność potwierdzono dla kolejnych 173.
W pozostałych 23 ślad zapisów PLAYER nie wykazał niezerowego volume-only.
W 20 przypadkach potwierdzono następnie zgodność po 2048 interwałach
(dla Vox_Regis 864, 768 i 864 odpowiednio dla utworów 1, 2 i 3).
Greenmon, Hello i Ray mają dla utworu 1 TIME 00:00. Nie zaliczono ich
jako potwierdzonego aktywnego audio. Łącznie 7154 z 7157 podutworów
wykazały zgodność aktywnych wyjść w badanych oknach. Pozostałe części
utworów oraz inne tryby SKCTL wymagają osobnej weryfikacji.

Test syntetyczny obejmuje 512 kombinacji AUDF1 0..31, AUDF2 0/1/2/5,
dzielników 28/114 i obecności STIMER. Wymaga sondy z poprzedniej sekcji
zbudowanej ponownie po zmianach w maszynie. Skrypt zbiorczy zapisuje
oddzielnie każdą próbę, sumy SHA-256 i wyniki dla obu układów. Podana
liczba interwałów wyznacza pojedyncze okno dla każdego podutworu.

```sh
python3 tests/check_atari8_sap_two_tone.py build/sap-gates
python3 tests/probe_atari8_sap_gate_corpus.py build/sap-fuzz-corpus build/sap-gates build/gates.jsonl --all-songs --workers 10 --intervals 16
```

### Krótkie i zerowe TIME w odtwarzaniu strumieniowym

Sondy natywna i publicznego SDK przyjmują teraz również zadeklarowany czas
krótszy niż 10 sekund i 38 ramek. Długość okna odczytu jest ograniczona
do dostępnych ramek. Dla strumienia pustego sonda sprawdza ponowny EOF,
skok do pozycji zero, odrzucenie pozycji 1 i reset. Natywna sonda sprawdza
też brak wywołań PLAYER i brak postępu zegara po INIT. Zweryfikowano to
dla utworu 1 Greenmon, Hello i Ray przy 48 kHz w obu interfejsach.
Dotyczy to odtwarzania z włączonym końcem według TIME.

Domyślny zestaw syntetyczny obejmuje 48 prób SAP B (standard i restart),
C oraz D z PLAYER w obu interfejsach. Liczby ramek obejmują zero, 8, 32,
dokładnie 37, 40 i 1631. Testy przeszły z ASan, UBSan i kontrolą wycieków.
Osobno zweryfikowano czasy 10 000 i 10 005 ms przy 8 kHz, w tym powrót
do punktu kontrolnego na ramce 80 000 przy 40 pozostałych ramkach PCM.

W lokalnym zbiorze wybrano nagłówki TYPE B/C z jawnym TIME w formacie
minuty:sekundy do 10 sekund włącznie. Wszystkie 1058 podutworów z 419
plików przeszło porównanie natywnego strumienia z liniowym PCM Sauti
w trybie standardowym, wraz ze skokami, resetem i EOF. Porównano łącznie
218 610 793 ramki przy 44 100 Hz. Dla 1055 podutworów z dodatnim
czasem ASAP 8.0.1 bez wymuszania długości zwrócił liczbę ramek zgodną
z obcięciem iloczynu czasu i częstotliwości do pełnych ramek.
Sprawdzono zarówno nagłówek WAV, jak i rozmiar danych PCM. Publiczne SDK
przeszło także pełny pomiar 32 podutworów do 250 ms przy 44 100 Hz.

```sh
python3 tests/check_atari8_sap_short_time.py build/sap-regression/service-stream build/sap-regression/public-service-stream --checkpoint --archive build/sap-fuzz-corpus --jobs 12 --asapconv "$ASAP_SRC/asapconv"
```

Opcja `--public` wybiera SDK do pomiaru zbioru. Obie sondy porównują
próbki z liniowym odtwarzaniem Sauti. Pomiar ASAP dotyczy tylko długości
dla dodatniego TIME. Dane WAV pozostają w pamięci procesu.

### Pełne strumienie SAP S oraz krótkie SAP D

Opcja `--standard` obu sond strumieniowych obejmuje także SAP D bez
PLAYER i SAP S. W tych trybach CPU wykonuje program w sposób ciągły.
Sonda raportuje zero wywołań PLAYER, także gdy nagłówek S zawiera ten
adres. W SAP S cykliczna obsługa dotyczy liczników RAM $45 i $B07B.
Test krótkich TIME obejmuje teraz 72 syntetyczne próby B/C/D/S, w tym
ciągły D i S. Wszystkie przeszły z ASan, UBSan i kontrolą wycieków.

W lokalnym zbiorze doszło sześć krótkich podutworów D z PLAYER.
Fire_Cracker, Rondo_alla_Turca, Perestroyka_Left_Channel,
Perestroyka_Right_Channel, Perestroyka_Stereo i Sky_Computer_Network
przeszły pełne porównanie PCM przy 44 100 Hz z natywnym strumieniem
i domyślną konfiguracją SDK. Nie pominięto żadnego terminu PLAYER.
Dla D bez PLAYER sprawdzono w obu interfejsach Sinclair_Swing
(942 020 ramek). Długości potwierdził niezależnie ASAP 8.0.1.

Wszystkie siedem lokalnych plików S przeszło porównanie pełnego PCM
z liniowym Sauti przez publiczne SDK przy 44 100 Hz. Łącznie sprawdzono
69 522 768 ramek, skoki do punktów kontrolnych, odczyt na końcu,
odrzucenie skoku za TIME i reset. Długości WAV z ASAP były zgodne.
Natywny strumień sprawdzono dodatkowo dla pierwszych 11 sekund każdego
pliku przy 8 kHz oraz całego Aquanaut przy 44 100 Hz. Porównanie próbek
między interfejsami nie potwierdza zgodności przebiegu fali z ASAP.

Osobna próba rejestrów używa pełnego skanera ASAP i dwóch momentów
odczytu w Sauti. Pierwszy przypada dokładnie na granicę wideo, drugi
po zakończeniu instrukcji CPU obejmującej tę granicę. Opcja
`--completed-s` wymaga pełnych interwałów FASTPLAY dzielących okres
wideo oraz ciągłego śladu bez pominiętych terminów. Dla Aquanaut
w klatce 21 stan AUDC2 zmienia się z $18 na $19 w ciągu trzech cykli
po granicy. ASAP raportuje $19.

| Utwór S | Klatki do TIME zaokrąglonego w górę | Zgodne na granicy | Zgodne po instrukcji |
|---|---:|---:|---:|
| Aquanaut | 3450 | 3348 | 3450 |
| Do_You_Want_to_Dance_With | 11 420 | 11 298 | 11 420 |
| Kim_Wilde | 10 437 | 10 250 | 10 437 |
| Opanowanie_Swiata | 12 599 | 12 359 | 12 599 |
| Ucieczka_w_Nicosc | 15 354 | 15 154 | 15 354 |
| Wodospadem_Czasu | 14 150 | 13 812 | 14 150 |
| Wsrod_Gwiazd_Nadziei | 11 197 | 10 978 | 11 197 |
| Razem | 78 607 | 77 199 | 78 607 |

Wynik dotyczy rejestrów po normalizacji i uwzględnieniu słyszalności
kanałów. Nie oznacza identycznych czasów wszystkich zapisów wewnątrz
klatki. Pomiar nie zmienia emulacji ani chwil generowania PCM.

```sh
python3 tests/probe_atari8_sap_full_frame.py --source "$ASAP_SRC" --sap-trace build/sap-regression/sap-trace --completed-s --frames 3450 Aquanaut.sap
build/sap-regression/public-service-stream Aquanaut.sap 0 44100 --declared-time --standard
build/sap-regression/service-stream Sinclair_Swing.sap 0 44100 --declared-time --standard
```

### SAP D/S — start dzielników i przerwania timerów

Po pomiarach z `e85fdf69` rozszerzono fazę ustabilizowanego SKCTL
z B/C na D/S. Wyjątkiem pozostaje eksperymentalny model slow IRQ.
Pierwsze impulsy przy AUDF=0 sprawdzono na obu układach w typach B,
C, D z PLAYER i bez niego oraz S. Reset wspólnego rdzenia pozostaje
bez zmian. Jest to wybór stanu początkowego zgodny z modelem C012294,
bez twierdzenia o losowej fazie fizycznego układu po włączeniu.

Porównanie pierwszych 32 interwałów na tych samych 764 podutworach
z lokalnych plików .sap objęło stan generatorów i wyjścia po filtrze.
Przed zmianą 486 podutworów miało różnice na aktywnych kanałach,
w tym 482 z PLAYER i cztery bez PLAYER. Po zmianie na 835 423 132
obserwacje układu nie znaleziono różnic, również na kanałach wyciszonych.

| Profil | Aktywne generatory | Tylko niezerowa głośność bez generatora | Bez aktywności POKEY w oknie |
|---|---:|---:|---:|
| D z PLAYER, service-stack | 494 | 120 | 50 |
| D bez PLAYER | 4 | 2 | 87 |
| S | 0 | 7 | 0 |

Brak aktywności dotyczy sygnału badanego przez sondę. Nie wyklucza
późniejszego wejścia muzyki ani innych źródeł dźwięku. Sonda porównuje
wyjścia obu modeli po tych samych zapisach CPU. Liczba zapisów może się
zmienić między wersjami dekodera, gdy nowa faza wpływa na termin IRQ.

Dla czterech aktywnych D bez PLAYER dodatkowo porównano wyjścia do końca
interwału obejmującego TIME. Wszystkie przeszły bez różnic. Osobno
publiczne SDK odtworzyło pełny PCM zgodny z liniowym Sauti przy 44 100 Hz,
w tym okna po skokach, reset i EOF.

| Plik | Interwały | Ramki PCM |
|---|---:|---:|
| Demo_Collection_Texter_D | 2000 | 1 768 851 |
| Reharden | 6528 | 5 773 748 |
| Zone_X | 1329 | 1 174 824 |
| Silly_Venture_2k13_Invitro | 16 508 | 7 300 314 |

Sonda IRQ wymaga teraz zgodności po STIMER także w 38 próbach z odziedziczonym
SKCTL. Przeszły też 37 prób po jawnym Init, 209 prób wariantów Init,
208 prób obsługi przerwań i 48 prób zagnieżdżonych IRQ. Ścieżka D
sprawdza granice instrukcji od STIMER+4, bez weryfikacji wcześniejszego IRQ.

W dwóch utworach liczba zapisów zmieniła się w pierwszych 32 interwałach.
Dla Nexuss w 128 interwałach profil physical potwierdził zgodność IRQST,
pinu i wejścia CPU na 1 366 193 granicach. Halle_Project_XCIV_Top_Mag
zapisuje także $FB do IRQEN. Profil physical odrzuca takie zapisy.
Osobna opcja `timer-only` stosuje po stronie odniesienia maskę trzech
timerów używaną przez Sauti i kontroluje liczbę zamaskowanych zapisów.
W 128 interwałach stwierdzono 20 131 takich zapisów i zgodność na
1 340 619 granicach. Pozostałe źródła IRQ pozostają niezweryfikowane.

```sh
python3 tests/probe_atari8_sap_gate_corpus.py build/sap-fuzz-corpus build/sap-gates build/gates-ds.jsonl --types DS --intervals 32 --workers 10 --all-songs
build/sap-regression/irq-reference Nexuss.sap 128 physical 0
build/sap-regression/irq-reference Halle_Project_XCIV_Top_Mag.sap 128 timer-only 0
```

### Wpływ maskowania IRQEN na wyjście IRQ w SAP D/S

Sonda gate-reference odtwarza te same zapisy w dwóch instancjach C012294.
Pierwsza otrzymuje cały bajt IRQEN, druga tylko bity 0–2. Pole
`irq_mask_delta_clocks` liczy takty z różnym stanem wyjścia IRQ danego
układu, a `first_irq_mask_delta` podaje pierwszy taki takt od startu.
Wynik testu bramek audio pozostaje niezależny od tych liczników.

W pierwszych 32 interwałach 764 podutworów D/S tylko cztery użyły
górnych bitów IRQEN. Wszystkie cztery to utwory D, podutwór 0, bez
zapisów SEROUT w badanym oknie.

| Plik | Zapisy górnych bitów | Z bitem SEROC | Takty różnic IRQ | Pierwszy takt |
| --- | ---: | ---: | ---: | ---: |
| Bilinski.sap | 1547 | 1547 | 21010 | 35814 |
| Halle_Project_XCIV_Top_Mag.sap | 5012 | 5012 | 32559 | 5000 |
| Saturday_Demo.sap | 5408 | 5408 | 14736 | 2537 |
| Speed_Matter.sap | 2388 | 0 | 0 | — |

Dla Halle w 128 interwałach trybu service-stack różnica trwała łącznie
130 658 z 4 552 704 taktów. Test syntetyczny sprawdza sześciotaktowy
impuls po włączeniu samego SEROC oraz po zapisie $FB w lustrze mono
i na drugim POKEY stereo. Obie instancje śledzą wykonanie Sauti bez
sterowania CPU. Pomiar nie rozstrzyga, czy procesor przyjąłby przerwanie
ani czy zmieniłby się PCM. Następny krok to sprawdzenie próbkowania IRQ
przez CPU w trzech wskazanych utworach.

### SAP D/S — bezczynny nadajnik i wejście IRQ CPU

Powyższy pomiar maskowania opisuje wersję f63106e6. Po poprawce IRQST
pokazuje aktywne niskim poziomem SEROC także przy wyłączonej masce.
Zmiana bitu 3 IRQEN dociera do wejścia CPU po jednym takcie, tylko
z podstawowego POKEY. Pierwsza wersja wyłączała model bezczynności
po zapisie SEROUT. Poniżej opisano kolejne rozszerzenia nadajnika.
Licznik sap_non_timer_irq_requests nadal obejmuje wszystkie zapisy
z górnymi bitami, w tym obsługiwany SEROC.

W czterech powyższych utworach po 128 interwałach service-stack
sonda gate-reference wykazała 0 różnic cpu_irq_delta_clocks względem
C012294 z pełnym IRQEN. Saturday_Demo używa wyłącznie regulacji
głośności w tym oknie, więc sonda zwraca 2 dla bramek. W timer-only
osobna instancja z pełnymi zapisami sprawdza wejście CPU, a rdzeń
timerów nadal porównujemy osobno. Profil odrzuca SEROUT na bazowym
układzie. Dla Halle potwierdzono zgodność na 1 340 619 granicach
instrukcji po STIMER. Pozostałe trzy nie wykonały STIMER w tym oknie.

Porównanie przed i po zmianie w 550 interwałach na utwór dało
identyczne 486 454 ramki PCM stereo 44,1 kHz w każdym przypadku.
Liczby przyjętych IRQ nie zmieniły się. Ślady zapisów były identyczne
poza Saturday_Demo, gdzie od taktu 2536 zmienił się bit 3 w 93 074
zapisach IRQEN ($FE na $F6 i $FD na $F5). Czasy zapisów pozostały
identyczne. Porównanie PCM dotyczy dwóch wersji Sauti.

### SEROUT bez zewnętrznego zegara w SAP D/S

Rozszerzenie modelu z f0329271 zachowuje aktywny SEROC po zapisach
SEROUT w trybach 000 i 001 przy odłączonym zegarze zewnętrznym.
Bajt oczekujący w buforze nie zajmuje rejestru przesuwnego. Init
usuwa oczekujący bajt i przywraca stan bezczynności osobno na każdym
POKEY. W tej wersji wybranie wewnętrznego zegara z oczekującym bajtem
wyłączało model SEROC do Init. Obsługę zegara 010 opisano poniżej.

Test check_atari8_sap_irq_mask.py wykrywa błąd w f0329271 po dwóch
zapisach SEROUT. Sprawdza odczyt IRQST przez program 6502 oraz stan
wejścia CPU co takt względem C012294 w mono i stereo. W 550 interwałach
Do_You_See_the_Light.sap (podutwór 0, service-stack) oba układy
otrzymały po jednym zapisie SEROUT. W 19 562 401 taktach na układ
nie było różnic bramek ani wejścia IRQ CPU. Program nie włączał
SEROC, więc sam utwór nie sprawdza jego obsługi po włączeniu IRQEN.
Osobny test push/pull porównał 485 100 ramek PCM przy 44,1 kHz
(11 sekund), przewijanie i reset. Wszystkie 549 wywołań PLAYER
zakończyło się w terminie. To porównanie ścieżek Sauti.

### Mental_Age_Demo — pełny TIME i przewijanie wstecz

Po zmianach SEROC sprawdzono niezależnie od śladów rejestrów oba
podutwory przy 44,1 kHz. Porównanie liniowego PCM Sauti z odczytem
buforowanym objęło wszystkie ramki do zadeklarowanego TIME, także dla
LOOP. Każdy punkt co 10 sekund odtworzono w kolejności malejącej,
bez ponownego generowania ramek przed celem. Z każdego odczytano
65 537 ramek, przekraczając maksymalną długość bufora w migawce.

| Podutwór | Tryby | Ramki na tryb | Wywołania PLAYER | Punkty na tryb |
|---|---|---:|---:|---:|
| 0 | standard, frame-restart | 10 103 751 | 11 424 | 22 |
| 1 | standard, frame-restart | 4 075 281 | 4 608 | 9 |

We wszystkich czterech przebiegach PCM po skokach zgadzał się z
odpowiednim przebiegiem liniowym. Nie odnotowano spóźnień PLAYER.
Porównanie nie rozstrzyga różnic przebiegu fali z ASAP. Dla dłuższych
plików sonda bada do 32 ostatnich pozycji zgodnie z pojemnością pamięci
punktów kontrolnych, pomijając pozycję równą końcowi strumienia.

```sh
for mode in standard frame-restart; do
  for song in 0 1; do
    build/sap-regression/service-stream Mental_Age_Demo.sap "$song" 44100 --declared-time "--$mode"
  done
done
python3 tests/check_atari8_sap_short_time.py build/sap-regression/service-stream build/sap-regression/public-service-stream --checkpoint
```

### Mental_Age_Demo — rozdzielenie filtrów, DAC i emulacji

Opcjonalna sonda dla mono PAL SAP B bez COVOX i aktywnego głośnika
przechwytuje poziom każdego taktu po INIT w standardowym Sauti.
Dwa wejścia lokalnego miksera ASAP z zegarem rational otrzymują
równolegle poziom DAC Sauti (zaokrąglony do zakresu 0..4092 przed
obliczeniem różnic) oraz sumę głośności z tych samych bramek Sauti
przetworzoną przez krzywą ASAP. Oddzielnie uruchamiamy pełny ASAP
rational. Źródła zewnętrzne pozostają poza repozytorium.

Porównanie pełnych TIME przy 44,1 kHz. W każdej kolumnie podano
korelację po usunięciu średniej bez przesunięcia, maksimum w oknie
±32 próbki i opóźnienie drugiego sygnału w próbkach.

| Para | Podutwór 0 | Podutwór 1 |
|---|---|---|
| Sauti i filtr ASAP z DAC Sauti | 0,872664 / 0,967638 / +1 | 0,875389 / 0,974999 / +1 |
| Dwie krzywe DAC w filtrze ASAP | 0,999809 / 0,999809 / 0 | 0,999814 / 0,999814 / 0 |
| Sauti i pełny mikser ASAP na tych samych bramkach | 0,872827 / 0,967562 / +1 | 0,875395 / 0,974903 / +1 |
| Mikser ASAP na bramkach Sauti i pełny ASAP | 0,140028 / 0,142345 / +1 | −0,007914 / 0,024452 / +26 |
| Sauti i pełny ASAP | 0,134514 / 0,143656 / +3 | −0,008020 / 0,024736 / +28 |

Zmiana samego toru PCM zachowuje wysoką korelację po wyrównaniu
o jedną próbkę. Główna różnica pozostaje przed mikserem. Kolejny
pomiar powinien rozdzielić czasy zapisów od stanów generatorów.
Maksimum bliskie zeru nie jest wiarygodnym pomiarem opóźnienia.
Test nie wyznacza charakterystyki analogowej sprzętu.

```sh
python3 tests/test_atari8_sap_pcm_paths.py
OPENBLAS_NUM_THREADS=1 python3 tests/probe_atari8_sap_pcm_paths.py "$ASAP_SRC" Mental_Age_Demo.sap 0 229110
OPENBLAS_NUM_THREADS=1 python3 tests/probe_atari8_sap_pcm_paths.py "$ASAP_SRC" Mental_Age_Demo.sap 1 92410
```

### Mental_Age_Demo — generatory na wspólnym śladzie zapisów

Rozszerzenie sondy pcm_paths przekazuje zapisy POKEY od początku INIT
do dwóch instancji generatorów ASAP. Obie korzystają z zegara rational,
tych samych danych i taktów magistrali Sauti. Sonda sprawdza pozycję
każdego zapisu po INIT względem taktów miksera. Jedna instancja pracuje
od początku, druga ma wyciszone kanały do końca INIT, co w ASAP
zatrzymuje ich liczniki. W obu przewijamy fazę wielomianu przez INIT
i rozpoczynamy całkowanie audio od początku odtwarzania Sauti.
Pełny ASAP podczas INIT wykonuje ramki CPU bez PokeyPair_EndFrame,
dlatego ostatnia para obejmuje także różnice inicjalizacji.

| Para przy 44,1 kHz, pełne TIME | Korelacja bez przesunięcia 0 | Korelacja bez przesunięcia 1 |
|---|---:|---:|
| generators — bramki Sauti i ciągłe generatory ASAP, wspólny DAC i filtr ASAP | 0,491617 | 0,014976 |
| init_mute — generatory ASAP ciągłe i wyciszone przez INIT | 0,753251 | 0,689503 |
| guest — ASAP na zapisach Sauti z wyciszeniem INIT i pełny ASAP | 0,330140 | 0,256640 |

Dla podutworu 1 nawet najlepsze przesunięcie w granicach ±32 próbek
dało w parze generators tylko 0,023834. Rozbieżność powstaje więc
także przy identycznym śladzie zapisów. Wynik nie wskazuje, który
generator lepiej odpowiada sprzętowi. Para guest nie izoluje samego
harmonogramu. W syntetycznej próbie volume-only obie pierwsze pary
osiągnęły korelację 1,000000 bez przesunięcia. Uruchomienie wymaga
ustawienia ASAP_SRC na lokalne źródła tej samej wersji ASAP.

```sh
ASAP_SRC="$ASAP_SRC" python3 tests/test_atari8_sap_pcm_paths.py
```

### Mental_Age_Demo — faza generatorów szumu na końcu INIT

Sonda pcm_paths kopiuje po INIT oba stany generatorów ASAP, w tym
liczniki, wyjścia i zawartość buforów. W kopiach zmienia wyłącznie
polyIndex, pomijając przyrosty z końców ramek podczas INIT i zachowując
ewentualne ponowne ustawienie fazy przez SKCTL. W obu utworach kopia
zaczyna z indeksem 60 948 015. Oryginały są dalej o 1466 i 1467 taktów
odpowiednio dla podutworów 0 i 1. Po INIT wszystkie warianty stosują
te same zapisy i zegar. Pole unequal liczy nierówne próbki bez przesunięcia.

| Podutwór | Stan podczas INIT | Korelacja oryginału z kopią | Różne próbki / wszystkie |
|---|---|---:|---:|
| 0 | wyciszony | 0,828122 | 4 227 977 / 10 103 751 |
| 0 | pracujący | 0,837011 | 4 085 927 / 10 103 751 |
| 1 | wyciszony | 0,511266 | 2 742 208 / 4 075 281 |
| 1 | pracujący | 0,497877 | 2 778 538 / 4 075 281 |

Przy wyciszeniu INIT korelacja z pełnym ASAP rational zmienia się
z 0,330140 na 0,320771 dla utworu 0 oraz z 0,256640 na 0,307175
dla utworu 1. Wpływ fazy zależy od utworu. Wyniki nie uzasadniają
korekty fazy sprzętowego modelu Sauti. Syntetyczny test volume-only
wymaga zerowej liczby różnic dla obu par, a wariant z szumem 17-bitowym
wymaga wykrycia różnic w obu parach. Polecenia jak w poprzednich sekcjach.

### SAP D/S — IRQST i wejście CPU niezależnie od aktywności audio

Sonda gate-reference porównuje co takt trzy bity timerów IRQST każdego
POKEY oraz wejście IRQ CPU z wyjściem podstawowego C012294. W raporcie
zbiorczym pole irq jest niezależne od statusu bramek. Wartość match
wymaga przynajmniej jednego taktu aktywnego IRQ. Wartość inactive
oznacza zgodność bez zaobserwowanego IRQ na CPU. Liczniki ref_irq_asserted
i cpu_irq_asserted mierzą takty aktywnego sygnału, nie wejścia do obsługi.
Przy różnicy sonda podaje pierwszy takt osobno dla IRQST i wejścia CPU.

W 32 interwałach wszystkich 764 podutworów D/S porównano 824 610 453
takty wejścia CPU i 835 423 132 takty IRQST łącznie dla obu układów.
Nie stwierdzono różnic. IRQ było aktywne przez 3 041 911 taktów w 21
podutworach D. Ponowienie dla tych 21 od początku przez 512 interwałów
dało 382 427 161 taktów, w tym 65 140 119 z IRQ, ponownie bez różnic.

W dłuższym oknie osiem podutworów miało aktywne bramki, cztery korzystały
z volume-only, a dziewięć pozostałych generowało od 153 734 do 189 035
zboczy CONSOL na podutwór. Osiem plików z prefiksem 1bit_ oraz
Flying_Microbits miało niezerowe ramki PCM przy 48 kHz pomimo statusu
inactive dla bramek. Liczniki pcm_nonzero i pcm_frames opisują wyjście
Sauti po INIT. Nie mierzą zgodności przebiegu ani głośności z Atari.
Test syntetyczny przełącza wyłącznie bit 3 CONSOL przy wyłączonych IRQ.

```sh
python3 tests/check_atari8_sap_irq_mask.py build/sap-gates
python3 tests/probe_atari8_sap_gate_corpus.py build/sap-fuzz-corpus build/sap-gates build/irq-ds.jsonl --types DS --intervals 32 --workers 12 --all-songs
```

### SAP B/C — IRQ i domyślny wybór trybu w SDK

W pierwszych 16 interwałach wszystkich 7157 podutworów B/C z lokalnego
zbioru porównano trzy bity timerów IRQST obu układów oraz wejście IRQ CPU
z C012294. Wyniki dotyczą ostatniej próby każdego podutworu.

| Typ | Podutwory | Takty CPU | Takty IRQST łącznie | Takty z aktywnym IRQ CPU |
|---|---:|---:|---:|---:|
| B | 4907 | 2 630 543 417 | 2 947 238 659 | 849 |
| C | 2250 | 1 273 481 981 | 1 328 778 060 | 0 |

Nie wykryto różnic. Tylko Mental_Age_Demo, podutwór 0, aktywował IRQ
w tym oknie. Dla innych podutworów wynik potwierdza wyłącznie zgodność
przy nieaktywnym wejściu. Astro_Chase i Voyage w tym oknie korzystały
z volume-only. Jedyny przypadek ponowienia to Chromatics, podutwór 0.

Osobna próba bez przekazywania sap.scheduler do publicznego SDK sprawdza
tag wybranego trybu, wszystkie ramki PCM do TIME przy 44,1 kHz, skoki,
reset i EOF względem jawnie wybranego trybu natywnego. Dla Chromatics
SDK wybrało frame-restart. Zgodne były wszystkie 10 390 401 ramek.
W 11 748 wywołaniach PLAYER nie powrócił przed granicą okresu, co
obsłużył restart bez pominięcia terminu. Dla Mental_Age_Demo, podutwór 1,
SDK wybrało standard i uzyskano zgodność 4 075 281 ramek przy 4608
wywołaniach PLAYER. Oba warianty wyboru obejmuje też krótka regresja
z syntetycznym PLAYER kończącym się RTS lub pozostającym w pętli.

```sh
python3 tests/probe_atari8_sap_gate_corpus.py build/sap-fuzz-corpus build/sap-gates build/irq-bc.jsonl --types BC --intervals 16 --workers 14 --all-songs
build/sap-regression/public-service-stream Chromatics.sap 0 44100 --declared-time --default-restart
build/sap-regression/public-service-stream Mental_Age_Demo.sap 1 44100 --declared-time --default-standard
```

### Długie interwały FASTPLAY i pamięć przewijania

Przy FASTPLAY 32767 w PAL i 192 kHz piąty interwał kończy się
na ramce 2 022 062. W punkcie 10 s pozostają 102 062 nieodczytane
ramki, więcej niż limit 65 536 na migawkę. Wcześniej punkt pomijano.
Teraz, gdy nominalna długość interwału zapowiada zbyt dużą końcówkę,
dekoder zapisuje w tym samym miejscu stan po opróżnieniu poprzedniego
bufora. Jeśli rzeczywista końcówka mieści się w limicie, dokładna
migawka zastępuje wcześniejszy stan. Nadal obowiązuje limit 32 miejsc.
Niespodziewane wydłużenie PLAYER lub IRQ może nadal wymagać odtwarzania
od starszego punktu. Pamięć punktów jest opcjonalna.

Syntetyczny SAP B z TIME 13 s wymaga ponownego wyliczenia 302 351
ramek od ramki 1 617 649 przy skoku do 10 s, zamiast 1 920 000 od
początku. Porównano wszystkie 2 496 000 ramek PCM, przewijanie, reset
i EOF z liniową ścieżką natywną w trybie buforowanym i przez SDK.
Przy TIME 10,1 s pozostaje 19 200 ramek i skok do 10 s nie wymaga
ponownego wyliczania. Obie próby natywne włącza opcja --checkpoint
skryptu check_atari8_sap_short_time.py.

### Przewijanie po przekroczeniu terminów PLAYER

Poprzednia prognoza na podstawie jednego okresu pomijała długie
wywołania. Teraz przed wygenerowaniem kolejnego bloku dekoder uwzględnia
do ośmiu okresów na PLAYER, jeden na wyrównanie i do ośmiu na końcowe
IRQ. Jeśli taki blok może przekroczyć granicę migawki o ponad 65 536
ramek, tymczasowo kopiuje stan bez bufora PCM. Kopia trafia do pamięci
punktów dopiero po udanym wygenerowaniu bloku z rzeczywiście zbyt dużą
końcówką. W razie braku pamięci nadal można przewinąć od starszego stanu.

W syntetycznym SAP B PAL, FASTPLAY 4800, przy 192 kHz każdy PLAYER
zajmuje cztery okresy. Dla TIME 12 s potwierdzono 10 wywołań i 30
pominiętych terminów. Skok do 10 s wymaga teraz ponownego wyliczenia
24 259 z 1 920 000 ramek. Przed zmianą test odtworzył brak migawki.
Dekoder buforowany i domyślny SDK przeszły porównanie 2 304 000 ramek
z liniowym PCM, skoki, reset oraz EOF. Obie próby dodano do --checkpoint.

### Długi PLAYER i IRQ po powrocie do hosta

Poprzedni limit miliona ramek PCM pomijał czas IRQ podczas oczekiwania
na następny PLAYER. W syntetycznym SAP B PAL z FASTPLAY 27500 procedura
PLAYER trwa nieco ponad okres i uruchamia połączony timer 4 przed RTS.
Podczas oczekiwania na termin procesor przyjmuje IRQ. Pierwszy blok
obejmuje 9 352 595 taktów po INIT, czyli 1 012 546 ramek przy 192 kHz.
Odtwarzanie liniowe działało, a buforowane kończyło się błędem.

Limit obejmuje teraz osobne budżety PLAYER i IRQ oraz wyrównanie do
siatki FASTPLAY. Każdy z tych trzech składników mieści się w czasie
maksymalnego okresu PAL (32767 linii po 114 taktów). Przy 192 kHz
daje to po zaokrągleniu w górę 1 213 238 ramek, do 4 852 952 bajtów
na bufor stereo S16. Bufor rośnie na żądanie. Limit migawek pozostaje
bez zmian.

Sonda z C012294 potwierdziła zgodność IRQST i wejścia CPU, w tym 14
taktów aktywnego IRQ. W osobnym pomiarze dla TIME 5,4 s dekoder
buforowany oraz SDK z domyślnym harmonogramem zgadzały się z liniowym
PCM przez 1 036 800 ramek. Dwa wywołania PLAYER pominęły łącznie
trzy terminy. Testy obejmują przewijanie, reset i EOF. Przypadek jest
w check_atari8_sap_irq_mask.py oraz check_atari8_sap_short_time.py
z opcją --checkpoint.

### Priorytet bufora PCM przed tymczasową migawką

Jeśli powiększenie bufora PCM nie powiedzie się przy istniejącej
tymczasowej kopii stanu sprzed interwału, dekoder zwalnia tę kopię
i jeden raz ponawia alokację. Zachowuje już wygenerowany początek
bloku i wcześniej zapisane punkty kontrolne. Ponowna odmowa zwraca
NO_MEMORY po wyczerpaniu dostępnego prefiksu.

Test checkpoint_pressure w test_maktabasauti_sap.c ogranicza liczbę
jednoczesnych alokacji podczas długiego PLAYER (SAP B, FASTPLAY 12000,
48 kHz). Próba skoku z ramki 444 314 do 514 314 kończy się dwoma
odmowami przydziału i pozostawia pozycję adaptera oraz parametr actual
bez zmian. Odczyt od starej pozycji po zwolnieniu tymczasowej migawki
daje 70 000 ramek identycznych z odczytem bez ograniczenia. Bilans
alokacji po zamknięciu wynosi zero. Test dotyczy bezpośrednio adaptera.
Wspólny dekoder SDK zapamiętuje błąd pamięci do udanego skoku lub resetu.

### FASTPLAY poza domyślną długością okresu

Opcja --nonstandard-fastplay wybiera okres różny od domyślnego dla
typu i regionu. --min-ms podnosi liczbę interwałów, zaokrąglając
w górę według zegara PAL lub NTSC. Pomiar obejmuje wykonanie bez
zatrzymania na TIME. Po każdym interwale sonda sprawdza następny
termin względem początku odtwarzania i liczby pominiętych okresów
oraz liczbę ramek PCM wyliczoną z upływu taktów. Skrypt dodatkowo
przelicza wynik końcowy z nagłówka. Pole timing jest niezależne od
zgodności bramek i IRQ. Licznik late mierzy zakończenie bloku po
terminie, a missed pominięte okresy.

W 624 podutworach PAL (548 B, 30 C, 46 D) zbadano 183 172 interwały,
co najmniej dwie sekundy na podutwór. Brak różnic harmonogramu,
liczby ramek i bramek POKEY. IRQ pozostawało nieaktywne. Nie pominięto
żadnego terminu. W D 11 792 bloki kończyły się do pięciu taktów po
terminie, przy zachowaniu siatki FASTPLAY. W 45 podutworach D wystąpiło
wyłącznie volume-only. Echoes, Fiasco i Rob_Hubbards_Thalamusik
rozpoczęły się ciszą. Po wydłużeniu do 2048 okresów potwierdzono
aktywne, zgodne bramki i niezerowy PCM w każdym z nich.

Oddzielny test przewijania i resetu dla skrajnych okresów w zbiorze
(Voyage 31 i Necromancer 3944) porównał po 528 000 ramek PCM z liniową
ścieżką Sauti przy 48 kHz. W 11 s wykonano odpowiednio 5521 i 44
wywołania PLAYER. Selekcję NTSC sprawdzono syntetycznie dla okresów
31, 131 i domyślnego 262. Te wyniki nie obejmują całego TIME.

```sh
python3 tests/probe_atari8_sap_gate_corpus.py build/sap-fuzz-corpus build/sap-gates build/fastplay.jsonl --types BCDS --intervals 16 --min-ms 2000 --nonstandard-fastplay --workers 14 --all-songs
```

### Pełne TIME przy skrajnych FASTPLAY

Sonda gate-reference przyjmuje argument declared zamiast liczby
interwałów. Dla dodatniego TIME do godziny mierzy generatory i IRQ
do końca ostatniego interwału. Pole generated_frames obejmuje cały
blok, a pcm_frames tylko ramki dostarczone odbiorcy do TIME. Kolejne
wywołanie po EOF musi ponownie zgłosić EOF bez przesuwania zegara.
Skrypt zbiorczy z --declared-max-ms wybiera dodatnie czasy do podanego
limitu. Odczytuje TIME z nagłówka niezależnie od dekodera.

| Plik | FASTPLAY | PLAYER | Wygenerowane 48 kHz | Oddane 48 kHz | Oddane 44,1 kHz |
|---|---:|---:|---:|---:|---:|
| Voyage | 31 | 141 013 | 13 488 036 | 13 488 000 | 12 392 100 |
| Necromancer | 3944 | 220 | 2 677 240 | 2 676 480 | 2 459 016 |

Dla obu plików do końca TIME nie stwierdzono rozbieżności bramek
z C012294, pominiętych terminów ani różnic zegara PCM. IRQ było
nieaktywne. Osobno przy 44,1 kHz porównano pełny przebieg liniowy
z odczytem buforowanym i domyślnym SDK. Sprawdzono skoki wstecz
(28 i 5 punktów), reset i EOF. ASAP bez wymuszenia długości zwrócił
takie same liczby ramek. Ten ostatni pomiar dotyczy długości sygnału.

```sh
build/sap-gates Voyage.sap declared standard 0
build/sap-gates Necromancer.sap declared standard 0
python3 tests/probe_atari8_sap_gate_corpus.py build/sap-fuzz-corpus build/sap-gates build/short-eof.jsonl --types BCDS --declared-max-ms 10000 --workers 12 --all-songs
```

W przebiegu zbiorczym przy 48 kHz sprawdzono 1061 podutworów z dodatnim
TIME do 10 s (774 B, 281 C, 6 D). Dostarczono 240 370 800 ramek,
w 1059 przypadkach skracając końcowy blok. Wszystkie czasy i liczby
ramek zgadzały się z nagłówkami. Nie pominięto terminów. Brak różnic
sygnałów cyfrowych względem C012294 w 1060 aktywnych przypadkach,
jeden D korzystał z volume-only. IRQ pozostawało nieaktywne. W tej
próbie zbiorczej nie było typu S.

### SAP S — SoftSynth do końca TIME przy 48 kHz

Próba z opcjami `--types S --declared-max-ms 360000 --all-songs` objęła
wszystkie 7 lokalnych plików S. Przed każdym okresem sonda zapamiętuje
czas i wylicza oczekiwane bajty RAM. Przed pierwszą instrukcją CPU
sprawdza dekrementację $45 i przyrost $B07B przy zejściu $45 do zera.
W 314 421 okresach oczekiwano 75 405 przyrostów. Wszystkie odczyty
i czasy były zgodne, bez pominiętych terminów ani wywołań PLAYER.
Test syntetyczny obejmuje przepełnienie $B07B i ponowny przyrost po
256 okresach. Kontrolna zmiana dekrementacji na postdekrementację
w kopii dekodera dała 3 błędy na 257 okresów.

Osobny przebieg `probe_atari8_sap_service_stream` z argumentami
`0 48000 --declared-time --standard` potwierdził zgodność 75 671 040
ramek PCM między odtwarzaniem ciągłym a buforowanym. Po przewinięciu
wstecz do każdego ze 153 punktów kontrolnych porównano po 65 537 ramek,
wychodząc poza bufor. Reset i granice EOF również przeszły test.
Wszystkie pliki używały volume-only przy nieaktywnym IRQ. Wynik dotyczy
spójności natywnych ścieżek PCM. Nie rozstrzyga zgodności amplitudy
z fizycznym POKEY ani przebiegu fali z ASAP.

### Wejścia IRQ w Mental_Age_Demo i SAP D do końca TIME

Sonda gate-reference raportuje osobno stan linii (`irq`) oraz przebieg
wejść zaakceptowanych przez CPU (`entry`). Dla każdego wejścia sprawdza
7 cykli CPU bez doliczania postojów ANTIC, PC względem wektora $FFFE,
SP, flagi i trzy bajty stosu przed wykonaniem kodu obsługi. Pierwsze
wejście ma znacznik w taktach zegara głównego. Licznik `cpu_irq_with_i`
obejmuje takty aktywnego IRQ przy ustawionej fladze I. Sam test ramki
nie wykrywa pominiętej decyzji CPU o przyjęciu przerwania.

| Próba | Takty zegara głównego | Takty z IRQ | Wejścia IRQ | Okresy FASTPLAY |
|---|---:|---:|---:|---:|
| Mental_Age_Demo, oba podutwory w trybie standard | 570 229 109 | 460 046 | 23 056 | 16 032 |
| 21 podutworów D z IRQ w pierwszych 32 okresach | 5 719 796 805 | 986 652 487 | 23 267 161 | 160 813 |

W Mental_Age_Demo wyłącznie podutwór 0 korzystał z IRQ. W grupie D
20 podutworów weszło do procedury. W Saturday_Demo powtórny pomiar
wykazał ustawioną flagę I przez wszystkie 12 732 629 taktów z IRQ.
W obu grupach bez rozbieżności ramek stosu, linii IRQ i bitów timerów
IRQST względem oczekiwań, bez pominiętych terminów ani niedokończonych
wywołań. Aktywne bramki były zgodne z C012294 w obu podutworach B
i dziewięciu D. Trzy D korzystały z volume-only, dziewięć z CONSOL.

Regresja z SP=0 sprawdza zapis pod $0100, $01FF i $01FE oraz wejście
w takcie 14 po STA i NOP. W kontrolnej kopii CPU wymuszenie bitu B
w zapisywanym statusie IRQ dało `entry=diff` przy `irq=match`.
Filtr raportu uwzględnia aktywność po dowolnej stronie porównania
i sprawdza SHA-256 wybranych plików. Punktem wyjścia jest raport
irq-ds.jsonl z próby 32 okresów opisanej wyżej.

```sh
python3 tests/probe_atari8_sap_gate_corpus.py build/sap-fuzz-corpus build/sap-gates build/irq-d-full.jsonl --types D --all-songs --irq-active-from build/irq-ds.jsonl --declared-max-ms 475000 --workers 12
for song in 0 1; do
  build/sap-gates build/sap-fuzz-corpus/Mental_Age_Demo.sap declared standard "$song"
done
```

Osobno dla tych 21 podutworów D przy 48 kHz sonda service-stream
porównała wszystkie 154 803 072 ramki PCM odtwarzania ciągłego
i buforowanego do TIME. Przewijanie wstecz dało zgodność w 297 punktach
(do 32 ostatnich na podutwór). W 294 punktach sprawdzono 65 537 ramek,
w trzech pozostałych cały krótszy odcinek do EOF. Test obejmował reset
i ponowny odczyt. Dotyczy zgodności ścieżek natywnych Sauti.

### SAP D/S — SEROUT z zegarem timera 4 i późne IRQ

Rozszerzenie okna z 32 do 256 okresów ujawniło w Energy_1_Loader
różnicę przez 5 617 589 taktów. W taktach 3 487 720, 3 487 726
i 3 487 732 program zapisał kolejno SKCTL=$23, IRQEN=$10 i SEROUT=$31.
Sauti pomijało IRQ gotowości nadajnika. W tym samym oknie C012294
odtwarzał zapisy programu, który w efekcie zatrzymał się na jednym
zapisie SEROUT. Samo porównanie bramek audio nie wykrywało tego błędu.

W trybie 010 para impulsów timera 4 wyznacza jeden bit. Od wybranego
impulsu do załadowania rejestru upływają dwa takty, po kolejnym takcie
może się zgłosić SEROR (bit 4). SEROC (bit 3) wskazuje bezczynność.
Każdy POKEY ma własny stan i maskę, do CPU podłączony jest pierwszy.
Zapis podczas ładowania zastępuje bajt, późniejszy czeka na koniec
dziesięciobitowej ramki. Zakres obejmuje czas i flagi nadajnika
w ciągłym SAP D/S. Zewnętrzny sprzęt SIO, odbiór danych i przebieg
bitów na wyjściu pozostają poza tym modelem.

Po zmianie Energy_1_Loader przez całe 86,90 s wykonał pięć zapisów
SEROUT i sześć wejść IRQ. Pierwsze zgłoszenie nastąpiło w takcie
3 487 820, wejście CPU w 3 487 825. Na 154 116 146 taktów linia była
aktywna przez 192. Zgodność z C012294 co takt dla linii, IRQST
(bitów 0–4) i bramek. Sonda porównuje układy na wspólnych zapisach.
Po ostatniej korekcie zastępowania bajtu powtórzono pełny pomiar
i 550 okresów stereo Do_You_See_the_Light, jedynego innego pliku D
z SEROUT w oknie zbiorczym. Oba bez rozbieżności.

W 256 okresach każdego z 757 podutworów D sprawdzono 6 580 935 445
taktów. Wszystkie okna miały zgodne IRQST, wejście CPU i FASTPLAY.
26 miało aktywne IRQ, 25 weszło do procedury. Późne zgłoszenia
obejmują Joyride_Intro i Sound_in_Stereo (2–4). W pełnym TIME również
podutwory 0 i 1 Sound_in_Stereo aktywowały IRQ po tym oknie.
W ośmiu podutworach wystąpiły niedokończone wywołania PLAYER
(Lemmings_Intro, Microx 3–4, Quadron i cztery Vaxeen). Zgodność
siatki FASTPLAY nie rozstrzyga poprawności ich obsługi.

Trzy podutwory D miały w tym oknie zerowy PCM. Przy 48 kHz pierwsza
niezerowa ramka (numeracja od 1) przypadła na 360 747 w Brandenburg_34,
316 451 w Brandenburg_5 i 276 852 w When_a_Felons. Dla tej trójki,
Energy_1_Loader, Joyride_Intro oraz pięciu podutworów Sound_in_Stereo
sprawdzono osobno pełny TIME. Odtwarzanie liniowe i buforowane dało
36 899 040 zgodnych ramek PCM. Przewijanie wstecz przeszło 72 kontrole,
w tym 70 z odczytem ponad bufor. Jest to test spójności PCM Sauti.

```sh
python3 tests/check_atari8_sap_irq_mask.py build/sap-gates
python3 tests/probe_atari8_sap_gate_corpus.py build/sap-fuzz-corpus build/sap-gates build/irq-d256.jsonl --types D --intervals 256 --all-songs --workers 12
build/sap-gates build/sap-fuzz-corpus/Energy_1_Loader.sap declared service-stack 0
build/sap-regression/service-stream build/sap-fuzz-corpus/Energy_1_Loader.sap 0 48000 --declared-time
```

### Kontrola z oryginalnym ASAP po poprawce nadajnika

Dla asap.c o SHA-256
`08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72`
test run_atari8_sap_service_reference.sh potwierdził 65 536 wywołań
z zachowaniem rejestrów i 32 768 przypadków na granicy zaakceptowanego
IRQ. Porównano rejestry, bajty stosu oraz cykle CPU przy wejściu
i powrocie. W SAP D funkcja ASAP_Call6502PreservingRegisters wyznacza
sposób wywołania PLAYER.

W tym wydaniu Pokey_Poke nie obsługuje zapisu $0D, a przy $0E planuje
tylko timery 4, 2 i 1. W lokalnej kopii diagnostycznej licznik
na wejściu Pokey_Poke przy (addr & 15) == 13 dla Energy_1_Loader,
podutwór 0, dał jeden zapis przez 86 900 ms (3 832 290 ramek mono
44,1 kHz). Końcowy IRQST wynosił $FF. Dlatego dla SEROR i SEROC
korzystamy z C012294. Zgodność z ASAP na poziomie wywołań CPU
nie oznacza zgodności PCM ani identycznej sekwencji zapisów tego pliku.

### SAP D — powroty z PLAYER w ośmiu podutworach

W trybie service-stack licznik abandoned_calls mierzy teraz okresy bez
wykonania końcowego RTI pod $D20E. Wcześniejsza kontrola szukała PC i SP
sprzed wywołania. Program może zmienić adres powrotu lub odtworzyć PC
i SP przez TXS i JMP. Oba przypadki obejmuje test_atari8_sap_service.
Zmiana dotyczy diagnostyki i nie steruje odtwarzaniem.

Sonda porównuje Sauti z oryginalnym ASAP (ten sam SHA-256 co wyżej).
Obserwuje PC i SP przed wstrzyknięciem procedury i zawartość stosu
przed RTI. Osobno porównuje ostatnie wartości zapisane do AUDF, AUDC
i AUDCTL na granicach klatek wideo. Wymaga jednego wywołania na klatkę.
Liczbę klatek zaokrąglono w górę do objęcia TIME.

| Plik | Podutwór | Klatki | Bez RTI w obu | Różne stany audio |
|---|---:|---:|---:|---:|
| Lemmings_Intro | 0 | 10 753 | 1457 | 0 |
| Microx | 3 | 690 | 53 | 0 |
| Microx | 4 | 1598 | 216 | 0 |
| Quadron | 0 | 7682 | 0 | 88 |
| Vaxeen_Cygnus_Lyrae | 0 | 10 201 | 1146 | 0 |
| Vaxeen_Poison | 0 | 19 374 | 1938 | 0 |
| Vaxeen_Star_Pawns | 0 | 6146 | 769 | 0 |
| Vaxeen_Vaxeen_4U | 0 | 15 263 | 2489 | 0 |

We wszystkich 71 707 klatkach liczba powrotów była identyczna.
W 8068 klatkach żaden silnik nie doszedł do RTI procedury. Sam brak
RTI nie dowodzi błędu ani narastającego zagnieżdżenia na stosie.
W Quadron oba silniki miały 479 powrotów ze zmienionym PC i zachowanym
SP. Stary licznik Sauti zgłaszał tu 336 niedokończonych wywołań.

W Quadron pierwsza różnica dotyczyła klatki 27 (licząc od 1).
Wszystkie 88 różnic ogranicza się do AUDC4. Oba silniki wykonały
688 598 zapisów w trybie volume-only. Liczba i 64-bitowa suma kontrolna
uporządkowanych wartości są zgodne. Położenie zapisów względem granic
klatek wymaga dalszego sprawdzenia. Kod wyjścia sondy sprawdza liczbę
powrotów oraz licznik Sauti, różnice rejestrów są raportowane osobno.

Niezależna próba service-stream przy 48 kHz potwierdziła zgodność
69 026 880 ramek PCM Sauti między odtwarzaniem liniowym i buforowanym
oraz 134 odczytów po przewinięciu wstecz wykraczających poza bufor.
Nie porównuje ona przebiegu PCM z ASAP.

```sh
sh tests/build_atari8_sap_nested.sh "$ASAP_SRC" build/sap-nested
build/sap-nested build/sap-fuzz-corpus/Quadron.sap 0 7682
build/sap-nested build/sap-fuzz-corpus/Microx.sap 3 690
```

### Quadron — czas zapisów AUDC4 i faza WSYNC

Sonda porównuje wartości w kolejności zapisu, zachowując pary przez
granicę klatek. Mierzy czas zakończenia zapisu od początku odtwarzania.
Wynik crossed liczy pary przypisane do różnych klatek wykonania.
Wynik residual porównuje czas po odjęciu postojów każdego silnika
(odświeżanie i WSYNC). Kolejki mają limit 65 536 niesparowanych
zapisów na silnik. Przepełnienie unieważnia porównanie.

W pełnych 7682 klatkach Quadron wszystkie 688 598 wartości AUDC4
były identyczne parami. W oryginalnym ASAP zapis WSYNC ustawia czas
na pozycję 106 bieżącej lub kolejnej linii. Sauti modeluje jeszcze
jeden dostępny cykl CPU i zwolnienie RDY w pozycji 105. W oddzielnej
kopii diagnostycznej ASAP zmieniono próg i pozycję wznowienia ze 106
na 104, zachowując pozostałe reguły, w tym grupowanie odświeżania.
W obu próbach ASAP wykonał 1 377 196 zapisów WSYNC.

| Wariant ASAP | Sauti wcześniej | Jednocześnie | Sauti później | Maks. różnica w taktach | crossed | Różne stany końcowe klatek |
|---|---:|---:|---:|---:|---:|---:|
| Oryginał | 688 390 | 37 | 171 | 999 | 399 | 88 |
| Diagnostyczny WSYNC 104 | 340 425 | 348 079 | 94 | 9 | 0 | 0 |

Zmiana samej fazy WSYNC wystarcza do usunięcia różnic stanów na
granicach klatek w tym utworze. Pozostają różnice wewnątrz klatki.
Eksperyment nie ustala prawidłowej fazy sprzętu ani zgodności PCM.
Kod odtwarzania Sauti pozostał bez zmian.

```sh
sh tests/build_atari8_sap_nested.sh "$ASAP_SRC" build/sap-nested
sh tests/build_atari8_sap_nested.sh "$ASAP_SRC" build/sap-nested-104 --wsync104
python3 tests/check_atari8_sap_nested.py build/sap-nested build/sap-nested-104
for probe in build/sap-nested build/sap-nested-104; do
  "$probe" build/sap-fuzz-corpus/Quadron.sap 0 7682
done
```

### Quadron — rozdzielenie WSYNC i odświeżania DRAM

Sonda może teraz zmienić wyłącznie tymczasową kopię maszyny Sauti.
Opcja `--group-refresh` nalicza dziewięć taktów na granicy instrukcji
na początku linii według reguły ASAP_HandleEvent. Opcja `--instant-wsync`
przesuwa zegar bezpośrednio przy zapisie do WSYNC, jak ASAP_PokeHardware.
Domyślną pozycją wznowienia w tym eksperymencie jest 106. Opcja
`--wsync104` zmienia ją na 104 po obu stronach, jeśli wybrano również
natychmiastowe WSYNC. Każdy przebieg używa jednej maszyny od taktu 0.

Względem oryginalnego ASAP porównano 688 598 par zapisów AUDC4
przez 7682 klatki. Wartości zawsze zgadzały się w kolejności zapisu.

| Odświeżanie Sauti | WSYNC Sauti | Jednocześnie | Maks. różnica w taktach | Pary w różnych klatkach |
|---|---|---:|---:|---:|
| Rozłożone | RDY | 37 | 999 | 399 |
| Grupowane | RDY | 144 | 999 | 399 |
| Rozłożone | Natychmiastowe | 3983 | 9 | 0 |
| Grupowane | Natychmiastowe | 688 598 | 0 | 0 |

Przy natychmiastowym WSYNC po odjęciu postojów oba warianty odświeżania
dają zgodność wszystkich czasów CPU. Przy grupowaniu także sumy postojów
są zgodne (15 348 258 taktów odświeżania i 131 902 028 taktów WSYNC).
W porównaniu z ASAP ustawionym na 104 samo grupowanie przy RDY zmniejsza
maksymalną różnicę z 9 do 2 taktów (143 późniejsze zapisy). Po dodaniu
natychmiastowego WSYNC wszystkie czasy znów są zgodne.

Weryfikacja niezależna od ASAP korzystała z zewnętrznych programów
AcidSAP antic_wsync, antic_vcount i cpu_timing. Produkcyjny model
przeszedł po 228 faz wejścia PAL/NTSC dla każdego programu (odpowiednio
6, 6 i 16 sprawdzeń na fazę). W kontrolnej kopii z samym natychmiastowym
WSYNC 106 już dla PAL w fazie 0 wynik antic_wsync wynosił
`95 4B D1 D0 1F 61` zamiast `95 4B 0D 44 E2 34`. Zachowano model RDY.
AcidSAP sprawdza konkretne przypadki czasowe. Nie jest to pomiar
wszystkich zapisów Quadron na fizycznym Atari ani porównanie PCM.

```sh
sh tests/build_atari8_sap_nested.sh "$ASAP_SRC" build/sap-nested-instant --instant-wsync --group-refresh
sh tests/build_atari8_sap_nested.sh "$ASAP_SRC" build/sap-nested-both --wsync104 --instant-wsync --group-refresh
python3 tests/check_atari8_sap_nested.py build/sap-nested build/sap-nested-104 build/sap-nested-instant build/sap-nested-both
build/sap-nested-instant build/sap-fuzz-corpus/Quadron.sap 0 7682
```

### SAP D — porównanie każdego okresu FASTPLAY i wejść TRIG

Sonda sap-nested obsługuje teraz całkowitą liczbę wywołań PLAYER
na klatkę wideo. Pole service_diff liczy okresy z różnymi ostatnimi
wartościami AUDF, AUDC lub AUDCTL na dowolnym układzie. Pole audio_diff
nadal mierzy stan na końcu klatki. Regresja zmienia AUDF1 w pierwszych
trzech okresach i zeruje w czwartym. Dla FASTPLAY 78 przez 32 klatki
sonda wykrywa 96 różnic okresowych i zero różnic na końcach klatek.

Porównano pierwsze 64 klatki wszystkich 664 lokalnych podutworów D
z PLAYER, bez ograniczenia przez TIME. Dla 619 z FASTPLAY 312 przypadało
jedno wywołanie na klatkę, dla 45 z FASTPLAY 78 cztery. Łącznie 51 136
wywołań na wariant. Liczba powrotów w każdym okresie zgadzała się z ASAP.

| Wariant Sauti względem ASAP | Podutwory z różnicą | Okresy z różnicą |
|---|---:|---:|
| Natywny | 69 | 1032 |
| Diagnostyczny z --instant-wsync --group-refresh | 46 | 1286 |

Wszystkie różnice dotyczyły FASTPLAY 312. W 24 podutworach zniknęły
po zmianie reguł czasowych, w 45 pozostały, a w Demko pojawiły się
tylko po zmianie. Wariant diagnostyczny nie daje ogólnej poprawy.
Porównanie stanów końcowych nie sprawdza każdej zmiany wewnątrz okresu.

W Crumbles_Crisis pierwsza rozbieżność rejestru A przy wyrównanych
regułach czasowych wystąpiła w klatce 19 po odczycie TRIG0 pod $D010.
Sauti zwraca 1 dla zwolnionego przycisku, ASAP odczytuje 0 z pamięci.
W ciągu 4687 klatek wystąpiło 575 odczytów TRIG0 i 268 różnic stanów
audio, pierwsza w klatce 35. Wymuszenie w sondzie wciśniętych przycisków
TRIG0–3 po rzeczywistym odczycie magistrali usunęło wszystkie różnice.
Pozostałe trzy przyciski nie były odczytywane. Domyślne wejścia
dekodera pozostały bez zmian. Niezależnie service-stream przy 48 kHz
potwierdził 4 512 000 zgodnych ramek PCM Sauti do TIME i 9 skoków
wstecz z odczytem ponad bufor.

```sh
build/sap-nested-instant build/sap-fuzz-corpus/Crumbles_Crisis.sap 0 4687
build/sap-nested-instant build/sap-fuzz-corpus/Crumbles_Crisis.sap 0 4687 --pressed
build/sap-nested build/sap-fuzz-corpus/Altenglischer_Tanz.sap 0 64
```

### SAP D — odczyt VCOUNT i dwa zapisy WSYNC przy DEC

W sondzie sap-nested dodano dwa niezależne przełączniki diagnostyczne.
Opcja `--asap-vcount` oblicza VCOUNT jak ASAP_PeekHardware z czasu
zakończenia odczytu względem początku klatki. Opcja `--single-wsync`
wymaga `--instant-wsync`. Zastępuje pierwszy zapis instrukcji
odczyt–modyfikacja–zapis pod WSYNC odczytem, zachowując czas cyklu CPU.
ASAP w Cpu6502_PeekReadModifyWrite wysyła zapis starej wartości tylko
do POKEY. Przy natychmiastowym WSYNC każda dodatkowa próba zapisu może
kosztować całą linię. Natywny model RDY przepuszcza oba zapisy przed
zatrzymaniem odczytu. Zmiany dotyczą tylko tymczasowych kopii do testu.

Punktem wyjścia było 46 podutworów z różnicami po włączeniu grupowania
odświeżania i natychmiastowego WSYNC. Dla pierwszych 64 klatek zgodność
stanów AUDF, AUDC i AUDCTL po każdym wywołaniu uzyskano w 23 przypadkach
po zmianie samego VCOUNT, w 15 innych po zmianie obsługi WSYNC przy RMW.
Po włączeniu obu opcji powtórzono wszystkie 664 podutwory. Nie pojawiły
się nowe rozbieżności. Pozostały 124 różnice na 51 136 okresów w ośmiu
podutworach (Bilinski, Cool_Emotion_Intro, Crumbles_Crisis, Das_Omen,
Digital_Trash, Impossible_But_Real_End, Nexuss, Saturday_Demo).
Dla Crumbles_Crisis wcześniej potwierdzono wpływ TRIG0. Wynik dotyczy
porównania diagnostycznego, produkcyjne reguły ANTIC pozostały bez zmian.

Pełny Blood_Fighter_1 (9078 klatek, opcja VCOUNT) dał 864 680 par
zapisów AUDC4 o zgodnej wartości i czasie. Deep (770 klatek, obie opcje)
dał 50 285 takich par. Niezależnie natywny service-stream przy 48 kHz
potwierdził zgodność liniowego i buforowanego PCM do TIME w 8 738 880
i 741 120 ramkach oraz 18 i 1 skokach wstecz. Nie porównano fal z ASAP.

```sh
for variant in base single vc both; do
  case "$variant" in
    base) set -- ;;
    single) set -- --single-wsync ;;
    vc) set -- --asap-vcount ;;
    both) set -- --single-wsync --asap-vcount ;;
  esac
  sh tests/build_atari8_sap_nested.sh "$ASAP_SRC" "build/d-$variant" --instant-wsync --group-refresh "$@"
done
python3 tests/check_atari8_sap_video_profiles.py build/d-base build/d-single build/d-vc build/d-both
build/d-vc build/sap-fuzz-corpus/Blood_Fighter_1.sap 0 9078
build/d-both build/sap-fuzz-corpus/Deep.sap 0 770
```

### SAP D — osobna kontrola IRQ i IRQST z ASAP

Sonda sap-nested uruchamia drugą parę POKEY z lokalnego źródła ASAP.
Zasilają ją wyłącznie zapisy z magistrali Sauti. Sonda inicjuje kanały
tak jak ASAP_RestartSong, łącznie z wyciszeniem i odblokowaniem zegarów.
Opcja `--mirror-irq` używa timerów tej pary do podejmowania decyzji IRQ
w kopii maszyny Sauti. Odtwarza też kontrolę po CLI, PLP i RTI oraz
pobranie pierwszej instrukcji procedury w iteracji obsługującej zdarzenie.
Opcja `--mirror-status` niezależnie podmienia odczyty IRQST przez gościa.
Referencyjny CPU nie dostarcza drugiej maszynie adresów, rejestrów ani
czasów przyjęcia przerwań.

W oknie 64 klatek, po wyrównaniu reguł wideo z poprzedniej sekcji,
samo przełączenie decyzji IRQ usunęło różnice stanów audio w Bilinski,
Cool_Emotion_Intro, Das_Omen, Digital_Trash, Impossible_But_Real_End
i Nexuss. Dla Saturday_Demo wystarczyły odczyty IRQST. W tym utworze
CPU nie przyjął IRQ. Ósmy przypadek, Crumbles_Crisis, zależał od TRIG0.

Z obiema opcjami i `--pressed` porównano 664 podutwory przez 64 klatki.
Wszystkie 140 459 wejść IRQ miały zgodne czasy. Dla 5 351 551 zapisów
AUDF, AUDC i AUDCTL zgadzały się układ, adres rejestru, wartość i takt
zakończenia zapisu. Sonda paruje zdarzenia w kolejności w ramach każdej
klatki. Dla siedmiu utworów zależnych od IRQ lub IRQST ponowiono pomiar
do pełnej klatki obejmującej TIME. Uzyskano zgodność 9 224 337 wejść
i 14 489 642 zapisów. Tryb `--strict-timing` odrzuca brakujące zdarzenia,
różnice wartości lub taktów, a także różnice stanów na granicach okresów.

To izoluje wpływ modeli ASAP. Nie potwierdza sprzętowej zgodności
podmienionych wejść ani zgodności PCM. Liczniki status_diff i timer_diff
nadal pokazują różnice odczytów przed podmianą i nie są warunkiem
powodzenia tego eksperymentu. Produkcyjny dekoder zachowuje własne
timery, aktywne niskim poziomem SEROC oraz próbkowanie IRQ procesora.

```sh
sh tests/build_atari8_sap_nested.sh "$ASAP_SRC" build/d-irq --group-refresh --instant-wsync --single-wsync --asap-vcount
python3 tests/check_atari8_sap_irq_profiles.py build/d-irq
build/d-irq build/sap-fuzz-corpus/Bilinski.sap 0 64 --mirror-irq --mirror-status --pressed --strict-timing
```

### SAP D bez PLAYER i głośnik GTIA

Sonda porównuje także każdy zapis bitu 3 CONSOL (łącznie z lustrami),
jego cykl i liczbę zboczy od stanu początkowego 8. Bez PLAYER wykonuje
wszystkie interwały FASTPLAY w ramce bez oczekiwania na powroty z procedury.

W 93 podutworach bez PLAYER po 64 ramki, przy wcześniejszym profilu IRQ,
wszystkie 4 997 809 zapisów CONSOL miały zgodny czas. W 21 przypadkach
różnił się bit głośnika (13 576 zapisów). Tylko te programy czytały RANDOM.
Opcja `--mirror-random` pobiera bajt z PokeyPair_Peek niezależnej pary
układów sterowanej przez Sauti. Pomija pobranie instrukcji z $D20A
w kodzie obsługi PLAYER. Po zmianie źródła RANDOM zgadzały się wszystkie
zapisy i 1 305 857 zboczy. To izoluje wpływ generatora, bez rozstrzygania
o fazie wielomianu na fizycznym Atari.

W Garfield_Part_2 z PLAYER wystąpiło 2432 dodatkowych zapisów.
Cpu6502_PeekReadModifyWrite w ASAP wykonuje zapis starej wartości tylko
na stronie POKEY. Opcja kompilacji `--asap-consol-rmw` dla CONSOL pobiera
operand z RAM i zachowuje cykl magistrali bez pierwszego zapisu.
Wtedy zgadzają się 2432 zapisy i jedno zbocze. Produkcyjny NMOS nadal
wykonuje oba zapisy.

Osobno 1_bit_Chase przeszedł natywny test seek/reset przy 48 kHz przez
całe TIME 54,990 s (2 639 520 ramek PCM, pięć przewinięć wstecz).
Test sprawdza powtarzalność PCM Sauti. Nie porównuje amplitudy z ASAP.

Pełny profil diagnostyczny dla lokalnych 757 podutworów SAP D po 64 ramki
dał 757 zgodnych przebiegów, 5 455 089 zapisów AUDF/AUDC/AUDCTL,
6 419 435 zapisów bitu głośnika oraz 141 447 wejść IRQ. Brak różnic
czasu, wartości i liczby porównywanych zdarzeń w tym oknie.
Wynik wymaga jawnego wyrównania modeli i nie obejmuje pełnego TIME zbioru.

```sh
sh tests/build_atari8_sap_nested.sh "$ASAP_SRC" build/d-irq --group-refresh --instant-wsync --single-wsync --asap-vcount --asap-consol-rmw
python3 tests/check_atari8_sap_irq_profiles.py build/d-irq
build/d-irq build/sap-fuzz-corpus/1_bit_Chase.sap 0 64 --mirror-irq --mirror-status --mirror-random --pressed --strict-timing
```

### Natywne odczyty RANDOM z niezależnym modelem C012294

Sonda `probe_atari8_sap_gate_reference.c` porównuje bajty po ostatnim
takcie odczytu CPU, również po oczekiwaniu na RDY. Model C012294
(`c012294.c` SHA-256 `4d74730bdab1dddae9b870176051aac290df6d0528766bb5d8c26b659428dd5a`)
otrzymuje zapisy Sauti od inicjalizacji. Jego wyniki nie trafiają do CPU.
Test syntetyczny obejmuje stereo, zmianę AUDCTL, lustro $D2FA, WSYNC
i pomijanie pobrań kodu PLAYER spod $D20A.

Dla 757 lokalnych podutworów SAP D sprawdzono 64 ramki PAL na podutwór
(64, 128 lub 256 interwałów odpowiednio dla FASTPLAY 312, 156 lub 78).
W 25 podutworach wszystkie 72 389 odczytów zgadzały się z C012294.
W pozostałych 732 nie było odczytów. W żadnym przebiegu nie stwierdzono
błędów siatki FASTPLAY ani zegara PCM. Raport korpusu klasyfikuje
`random` niezależnie od wyjść POKEY, bo 21 z tych 25 programów
używało głośnika przy nieaktywnych głosach POKEY.

| SAP D do końca TIME | Odczyty RANDOM | Różnice | Ramki PCM 48 kHz |
| --- | ---: | ---: | ---: |
| Sinclair_Swing | 19 968 | 0 | 1 025 328 |
| File_Not_Found | 3 665 | 0 | 1 237 440 |
| Single_Jingle | 2 292 | 0 | 1 315 680 |

Odczyty policzono do końca ostatniego interwału. Osobny test
`probe_atari8_sap_service_stream.c` z `--declared-time --standard`
potwierdził identyczność PCM z liniowym odtwarzaniem Sauti przy resetach
i przewijaniu wstecz w każdym z trzech utworów. Porównanie z modelem
wspiera zachowanie natywnego RANDOM mimo różnic z ASAP. Nadal brakuje
bezpośredniego pomiaru na sprzęcie i porównania analogowego wyjścia GTIA.

### GTIA przy maksymalnym poziomie POKEY

Dwa programy SAP B ustawiają cztery głosy na $1F (stałe maksimum).
W jednym PLAYER zmienia bit 3 CONSOL, w drugim tylko bit 0.
Przed poprawką Sauti obcinał sumę do 65535 przed usunięciem składowej
stałej. Głośnik znikał całkowicie. W ASAP `Pokey_AddDelta` ogranicza
charakterystykę POKEY, a GTIA trafia osobno do `Pokey_AddExternalDelta`.
Domyślny mikser SAP B/C/D/S korzysta teraz od początku strumienia z tego
samego 32-bitowego wejścia co COVOX. Ograniczenie do zakresu S16 następuje
po integracji i filtracji. Diagnostyczny mikser liniowy zachowuje skalę 0–60.

Porównanie dwóch programów w obrębie każdego renderera przy 48 kHz,
od próbki 1200 do 3839 włącznie, po pominięciu rozruchu i pierwszej ramki PAL.

| Renderer | Zmienione próbki | Maksymalna różnica bezwzględna |
| --- | ---: | ---: |
| Sauti przed poprawką | 0 | 0 |
| Sauti po poprawce | 2640 | 4385 |
| ASAP | 2640 | 4221 |

Test stereo sprawdza oba zbocza po ustaleniu filtra. Przy pełnym poziomie
lewego POKEY i zerowym prawego różnica reakcji kanałów nie przekracza
jednej jednostki S16. Zachowano umowny poziom głośnika 8/60.
Wyniki nie wyznaczają fizycznego wzmocnienia GTIA.

W pierwszych 64 ramkach sześciu lokalnych podutworów SAP D z równoczesną
aktywnością CONSOL i POKEY wszystkie pola sondy C012294 poza liczbą
niezerowych ramek PCM zachowały wartości. W porównaniu pierwszych 3 s
przy 48 kHz zmieniły się próbki Bonanza_Digi i Sound_in_Stereo
(podutwory 2 i 3, numeracja od zera). Ataraxia, Garfield_Part_2
i Sound_in_Stereo 4 zachowały identyczne PCM w tym oknie.

Wszystkie trzy zmienione przebiegi zweryfikowano do końca TIME w trybie
service-stack przy 48 kHz. Porównanie buforowanego odtwarzania z liniowym
PCM, reset i przewijanie wstecz przeszły dla Bonanza_Digi (12 576 000 ramek)
oraz Sound_in_Stereo 2 (4 730 400) i 3 (805 440). Nie stwierdzono pominiętych
terminów ani niedokończonych wywołań PLAYER.

Kontrola regresji Mental_Age_Demo w trybie standardowym, również do końca
TIME przy 48 kHz, potwierdziła zgodność buforowanego i liniowego PCM
w obu podutworach (10 997 280 oraz 4 435 680 ramek). Wszystkie 16 032
wywołania PLAYER zakończyły się bez utraty terminu.

### SAP B — kontrola RANDOM w oknie 500 ramek obrazu

Opcja `--video-frames 500` w `tests/probe_atari8_sap_gate_corpus.py`
przelicza ramki PAL (312 linii) lub NTSC (262) na interwały FASTPLAY.
Sonda zaokrągla liczbę interwałów w górę. Przy niecałkowitym ilorazie
pomiar obejmuje również końcówkę ostatniego interwału. Raport zachowuje
liczbę żądanych ramek i liczbę interwałów osobno.

Dla 12 plików z tabeli izolacji RANDOM uruchomiono wszystkie 16 podutworów
w trybie standardowym. W każdym zgadzały się cyfrowe wyjścia POKEY
z C012294 i siatka czasowa. Dwanaście podutworów wykonało łącznie
2331 odczytów RANDOM bez różnic. Pozostałe cztery, w tym oba podutwory
Mental_Age_Demo, nie czytały RANDOM. Model C012294 otrzymywał zapisy
natywnego CPU. Pomiar nie ustala zgodności wykonania CPU z ASAP.

| Plik | FASTPLAY | Interwały na 500 ramek | Odczyty w 500 interwałach | Odczyty w 500 ramkach |
| --- | ---: | ---: | ---: | ---: |
| Lets_Frog_3D | 160 | 975 | 2 | 2 |
| Piua_TarCZoWA | 78 | 2000 | 0 | 5 |
| X_Plorat | 156 | 1000 | 16 | 38 |

Dla tych trzech plików osobny test PCM przy 48 kHz potwierdził dla
pierwszych 11 sekund każdego podutworu zgodność 528 000 ramek odtwarzania
buforowanego z liniowym Sauti, również po przewinięciu i resecie.

Ważny wyjątek stanowi Decision_in_the_Desert. W standardowym harmonogramie
500 wykonanych interwałów i 90 pominiętych terminów dało 590 ramek
(20 985 120 taktów). Żądana długość to minimum. Zgodność siatki uwzględnia
pominięcia i nie oznacza braku opóźnień PLAYER. W Mental_Age_Demo 0
sprawdzono 1155 wejść IRQ, bez pominiętych terminów. Powtórzenie całego
pomiaru dało identyczne dane po odczytaniu JSON.

### Decision_in_the_Desert — czas pomiaru i wybór harmonogramu

Sonda dla `--video-frames` wlicza teraz pominięte terminy do długości
okna. W trybie `grid:N` zatrzymuje się po pierwszym pełnym wywołaniu,
które osiągnęło lub przekroczyło N okresów od końca INIT. Ostatnie
wywołanie może nadal przekroczyć granicę okna. Liczbowe `--intervals`
zachowuje poprzednie znaczenie. W Decision_in_the_Desert pomiar 500 ramek
obejmuje 424 wywołania i 76 pominiętych terminów (17 784 000 taktów).
Wynik 90 pominięć dotyczył 500 wywołań. Pozostałe 15 przebiegów z tabeli
RANDOM zachowało identyczne dane sondy.

Publiczny dekoder przy 48 kHz sprawdzono do końca TIME, osobno z wybranym
przez SDK modelem i jawnym modelem natywnym jako wzorcem PCM. Sonda
`probe_maktabasauti_sap_service.c` przyjmuje teraz także `--auto-standard`
i `--auto-restart`. Oba ustawiają w SDK `sap.scheduler=auto`, a oczekiwany
model sprawdzają w tagach, przy odczycie PCM, przewijaniu i po resecie.

| Plik / podutwór | Opcja SDK | Wybrany model | Wywołania | Pominięcia | Przerwane wywołania | Ramki PCM |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| Decision_in_the_Desert 0 | domyślna | standard | 1173 | 212 | 0 | 1 332 960 |
| Decision_in_the_Desert 0 | auto | frame-restart | 1385 | 0 | 125 | 1 332 960 |
| Mental_Age_Demo 0 | auto | standard | 11 424 | 0 | 0 | 10 997 280 |
| Mental_Age_Demo 1 | auto | standard | 4608 | 0 | 0 | 4 435 680 |

Zgodność PCM odnosi się do każdego modelu z osobna. Dawna próba
pierwszego wywołania nie wykrywała okresowych opóźnień Decision_in_the_Desert.
Wybór auto wymaga poprawnego TIME i próbnego wykonania utworu.

### Decision_in_the_Desert — poprawiony wybór domyślny

Po rozszerzeniu [próby dla SAP B](ATARI8_SAP_FORMAT_DEFAULT.md)
otwarcie bez opcji wybiera `frame-restart` również w Decision_in_the_Desert.
Wśród 4907 lokalnych podutworów B tylko ten plik i Chromatics wybrały
restart. Sprawdzenie korpusu obejmowało wybór modelu i pierwszy interwał.

Dla Decision_in_the_Desert porównanie `format` z ASAP dało zgodność
słyszalnych rejestrów w 1384/1384 pełnych ramkach PAL. Osobno SDK
przy 48 kHz odtworzył pełne 1 332 960 ramek PCM zgodnie z jawnym
`frame-restart`, z przewijaniem, resetem i EOF. Poprzednio dekoder pominął 212
terminów. Teraz wywołał PLAYER 1385 razy bez pominięć, z czego 125 razy przerwał go
na granicy ramki. Porównanie rejestrów nie dowodzi identyczności PCM z ASAP.

Oba podutwory Mental_Age_Demo zachowały domyślny `standard`. Pełny test
SDK przy 48 kHz potwierdził zgodność z liniowym PCM Sauti, przewijanie,
reset i EOF dla 15 432 960 ramek łącznie, bez utraty terminów.

### SAP S — porównanie SoftSynth z ASAP

Sonda nested porównuje czas i wartości $45 oraz $B07B po każdej zmianie
przez odtwarzacz, przed następną instrukcją programu. Test syntetyczny
obejmuje przepełnienie i kolejny przyrost po 256 okresach.

W pierwszych 64 ramkach każdego z 7 plików natywne wartości wszystkich
394 520 zapisów audio zgadzały się z ASAP, a 172 774 czasy zapisów różniły
się. Grupowanie odświeżania jak w ASAP w kopii diagnostycznej usunęło te
różnice. Po rozszerzeniu do TIME zaokrąglonego w górę do pełnej ramki PAL
zgadzało się wszystkich 68 575 519 zapisów AUDF/AUDC/AUDCTL (czas i wartość)
oraz wartości 314 428 par liczników. Dwa czasy aktualizacji liczników
w Aquanaut różniły się. Powtórzenie tego pliku z dodatkową opcją
`--instant-wsync` dało 13 800 zgodnych aktualizacji i 3 014 084 zgodne
zapisy audio. Różnice czasowe wynikają z modelu ANTIC i WSYNC.
Zachowano produkcyjne reguły Sauti. Natywny test PCM do TIME opisano
w sekcji SoftSynth powyżej.

```sh
sh tests/build_atari8_sap_nested.sh "$ASAP_SRC" build/soft-wsync --group-refresh --instant-wsync
build/soft-wsync build/sap-fuzz-corpus/Aquanaut.sap 0 3450 --strict-timing
```

## Odbiór dekodera SAP w Sauti — 29.12.2026

Weryfikacja obejmuje publiczny dekoder Sauti, CPU, POKEY, IRQ, FASTPLAY
oraz przewijanie. Testy wykonano na lokalnych plikach i programach
syntetycznych. Nie wymagają kopiowania nagrań do repozytorium.

### Odtwarzanie i przewijanie przez SDK

Sonda `tests/probe_maktabasauti_sap_service.c` z opcją `--prefix`
porównuje odczyty SDK w blokach do 257 ramek z liniowym PCM natywnego
dekodera przy jawnie wybranym modelu. Po otwarciu nadpisuje dane wejściowe,
sprawdza tagi modelu i podutworu, długość, przesunięcia w obie strony i reset.
Dla utworów dłuższych niż 100 ms skacze do ramki 11, następnie 257 ramek
przed końcem badanego okna i do początku. Dla krótszych oraz równych 100 ms
sprawdza całe TIME i EOF. Ograniczenie do 100 ms dotyczy wyłącznie sondy.
Nieznana długość pozostaje nieznana w SDK.

| Typ | Podutwory przy 48 kHz | Błędy | Domyślny model |
| --- | ---: | ---: | --- |
| B | 4907 | 0 | standard, poza Chromatics i Decision_in_the_Desert |
| C | 2250 | 0 | standard |
| D | 757 | 0 | 664 service-stack, 93 standard |
| S | 7 | 0 | standard |

Sprawdzono komplet 7921 unikalnych par plik/podutwór z 6009 lokalnych
plików .sap, porównując również SHA-256 źródeł z listą wejść. Łącznie
37 998 720 ramek PCM przed powtórkami. Trzy wpisy TIME 00:00 zwróciły
EOF bez próbek. W zestawie nie było plików R. Test `test_atari8_sapr.c`
sprawdził 24 konfiguracje syntetycznego źródła rejestrów, w tym mono,
stereo, PAL i NTSC. Testy strumienia SAP B/C/D/S oraz R obejmowały
również odtwarzanie z punktów kontrolnych.

Przykłady wywołań sondy zbudowanej przez `tests/run_atari8_sap_tests.sh`

```sh
out=build/sap-regression
root=build/sap-fuzz-corpus
"$out/public-service-stream" "$root/Mental_Age_Demo.sap" 0 48000 --prefix --default-standard
"$out/public-service-stream" "$root/Decision_in_the_Desert.sap" 0 48000 --prefix --default-restart
"$out/public-service-stream" "$root/Garfield_Part_2.sap" 0 48000 --prefix --default --physical-stimer
```

### Niezależne kontrole i granice wyniku

* Oba podutwory Mental_Age_Demo porównano z C012294 do TIME.
  W 570 229 109 taktach nie stwierdzono różnic surowych wyjść, bramek
  ani aktywnych głosów POKEY. Sprawdzono 23 056 wejść IRQ w podutworze 0.
  Podutwór 1 nie wywołał IRQ. SDK i liniowe Sauti dały identyczne
  15 432 960 ramek PCM przy 48 kHz.
* Osobne pomiary IRQST i linii IRQ obejmowały początkowe 16 interwałów
  7157 podutworów B/C i 32 interwały 764 podutworów D/S. Dla 23 pełnych
  przebiegów z sekcji o wejściach IRQ sprawdzono 23 290 217 wejść bez
  błędów. Testy CPU obejmowały m.in. 1044 przypadki próbkowania IRQ,
  458 przypadków WSYNC i 48 programów z zagnieżdżonymi IRQ.
* Wyniki porównań z ASAP po zmianie profilu odświeżania, WSYNC, IRQ
  lub RANDOM odnoszą się do kopii diagnostycznej. Produkcyjny dekoder
  zachowuje opisane powyżej reguły sprzętowe. Nie ustalono zgodności
  amplitudy z analogowym wyjściem Atari. PCM Sauti różni się od ASAP
  także w Mental_Age_Demo, m.in. przez fazę generatorów i filtrację.
* Próba całego zbioru wykrywa problemy otwarcia, początku odtwarzania
  i krótkich skoków. Nie obejmuje wszystkich późniejszych instrukcji
  ani odsłuchu każdego nagrania. Dłuższe przebiegi opisano oddzielnie.

### Pełne przebiegi krótkich utworów

`tests/check_atari8_sap_short_time.py` z opcjami `--archive`, `--public`
i `--asapconv` sprawdził 1064 wpisy TIME w zapisie minuty:sekundy
do 10 sekund włącznie. Porównano 220 840 489 ramek PCM przy 44,1 kHz
z liniowym Sauti do EOF. Dla D z PLAYER użyto domyślnego modelu SDK,
w pozostałych przypadkach jawnego standard. Dla dodatnich TIME
porównano długość z ASAP. Przeszło też 76 syntetycznych przypadków
TIME, odtwarzania, przewijania i końca strumienia.

```sh
python3 tests/check_atari8_sap_short_time.py "$out/service-stream" "$out/public-service-stream" --archive "$root" --public --jobs 8 --asapconv "$ASAP_SRC/asapconv"
```
