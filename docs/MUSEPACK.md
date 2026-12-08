# Musepack SV7 i SV8 — MaktabaSauti

<span style="color: #006A4E;">wykonane 2026-12-08</span> — **dekoder ukończony** w zakresie SV7 i SV8, mono i stereo (odbiór na polecenie właściciela). Koder nie wchodzi w zakres. Dowody i granice: sekcja „Zamknięcie dekodera”.

Dekoder jest oryginalny. Tablice Huffmana, współczynniki requantyzacji, okno syntezy, generator pasma −1 i liczby kombinatoryczne SV8 są z libmpcdec r475 (zespół Musepack). To jest opis formatu, na który jest zgoda. Ciała funkcji z libmpcdec i z FFmpeg nie są wklejone.

Wzorzec próbek to float z libmpcdec r475, nie synteza stałoprzecinkowa i nie dekoder `mpc7` ani `mpc8` z FFmpeg. Pliki SV7 zakodował mppenc 1.16. Pliki SV8 zakodował mpcenc z tego samego r475 (magia `MPCK`). `tests/data/mpc/*.f32` to surowe float32 z libmpcdec. `make test-mpc` porównuje je bitowo i nie potrzebuje ani kodera, ani libmpcdec. Na pięciu plikach SV7 i pięciu SV8 maksymalny moduł różnicy wyniósł 0.

## SV7

Strumień `MP+`, wersja w dolnym półbajcie równa 7. SV7 jest tylko stereo. mppenc plik mono zapisuje jako dwa kanały. Górny półbajt magii (PNS) jest w nagłówku i ścieżka SV7 go nie używa. Bit intensity stereo jest czytany i pomijany: referencja nie ma dla niego osobnego wzoru.

Bity po czterech bajtach magii to słowa little-endian czytane od najwyższego bitu. Nagłówek ma 168 bitów. Dalej, bez wyrównania do bajtu, każda ramka ma 20-bitową długość, ciało i — tylko gdy demukser libmpcdec dolicza je z góry — 11 bitów liczby próbek ostatniej ramki. Długość 20-bitowa tych 11 bitów nie zawiera. Niezgodność liczby zużytych bitów z zapisaną długością to `E_CORRUPT_DATA`.

## SV8

Kontener `MPCK`. Po magii są pakiety: dwa bajty klucza `A`–`Z` i rozmiar w kawałkach po 7 bitów. Rozmiar obejmuje klucz i własne bajty. `SH` jest obowiązkowe. CRC-32 jest takie jak w PNG i liczone z ładunku `SH` bez czterech bajtów samej sumy. Zła suma to `E_CORRUPT_DATA`. Wersja w `SH` musi być 8. Częstotliwość to 44100, 48000, 37800 albo 32000. Najwyższe pasmo jest z zakresu 1..31. `block_pwr` to trzy bity razy dwa, a pakiet `AP` niesie `1 << block_pwr` ramek. Pierwsza ramka pakietu jest ramką kluczową.

`RG`, `EI`, `SO`, `ST` i każdy inny klucz `A`–`Z` są przeskakiwane po rozmiarze. Wartości ReplayGain nie są stosowane. Tablica seek nie jest potrzebna, bo seek dekoduje od początku z pamięci podręcznej. `SE` kończy strumień. `AP` jest czytany ponownie przy pierwszej ramce, tak jak w demukserze libmpcdec.

Ciało ramki czyta bity od najwyższego w bajcie. Rozdzielczości idą od najwyższego użytego pasma w dół, osobno lewy i prawy, także gdy wyjście jest mono: strumień i tak ma oba kanały, a synteza mono pisze tylko lewy ze skokiem 1. Mid-side jest przed obcięciem, tą samą funkcją co SV7. Współczynniki skali SV8 są inne niż drabina SV7 i trzymają się w poprzedniej ramce. Pasmo −1 używa tego samego generatora co SV7.

Wyjście mono to jedna próbka na ramkę. Maska kanału to środek. Stereo to lewy i prawy. Inna liczba kanałów (pole 4 bity plus jeden, inne niż 1 i 2) to `E_UNSUPPORTED_FEATURE`: libmpcdec taki strumień odrzuca, a mapy kanałów specyfikacja nie podaje.

## Długość i seek

Ramka ma 1152 próbek (36×32). Opóźnienie syntezy to 481 próbek, więc pierwsza wydana porcja ma 671, gdy `beg_silence` jest zerem. W SV8 `samples_to_skip` to 481 plus `beg_silence`. Cztery oryginalne pliki testowe mają `beg_silence` równe zero; od 2026-12-08 test przepisuje ich SH na niezerowe wartości i porównuje wynik z odpowiednio przesuniętym zapisanym PCM. `total_frames` to liczba próbek słyszalnych. Koniec jest wtedy, gdy przed kolejną ramką nie zostało już próbek. SV8 nie czyta 11-bitowego pola ostatniej ramki.

Wyjście to `F32` w skali libmpcdec, bez dodatkowego mnożenia przez 4. Flaga stratna, VBR, przycięcie gapless. `priming_frames` wynosi 481 plus `beg_silence`. Profil w informacji o strumieniu to `SV7` albo `SV8`, kontener `mpc`.

Seek SV7/SV8 korzysta z istniejącego stanu dekodera (2026-12-07): cel w aktualnym buforze PCM, także przed bieżącym kursorem odczytu, zmienia tylko pozycję w buforze. Cel za tym buforem dekoduje dalej od jego końca. Cel przed początkiem bufora przewija stan i dekoduje od początku z pamięci podręcznej pliku. Nie dodano punktów kontrolnych, alokacji ani odwołań do `seek` hosta. `frame == total_frames` jest dozwolone. Większy cel to `E_OUT_OF_RANGE` i stan zostaje.

Licznik `out_pos` zachowuje koniec wyprodukowanego PCM, również gdy seek wskazuje środek bufora. Dzięki temu kolejny skok i przycięcie końca nie traktują kursora odbiorcy jako końca syntezy. Po częściowo nieudanym dekodowaniu ponowne użycie stanu jest wyłączone: kolejny seek odtwarza stan od początku, także jeśli wcześniej wywołano `flush`. Reset również odtwarza stan początkowy.

`make test-mpc` porównuje dziesięć fixture bitowo z niezależnym zapisanym PCM libmpcdec. Rozszerzenie testu obejmuje 2016 gęstych skoków naprzód/wstecz z odczytem kontynuacji, skoki w okolice granic buforów i końca pliku z odczytem aż do EOF, reset oraz seek po błędzie i `flush`. Test przechodzi pod ASan/UBSan i z kontrolą wycieków.

Pomiar pomocniczy na tej maszynie, kompilacja `cc -O2 -std=c11` bez sanitizerów: 20 przejść po `sv7-noise.mpc` albo `sv8-noise.mpc`, cele co 7 próbek, po każdym seek odczyt jednej próbki, reset między przejściami. Każdy wariant wykonuje 15120 skoków. Czas CPU przed/po: SV7 1,467032 / 0,004028 s; SV8 2,519792 / 0,005806 s. Suma odczytanych wartości jest identyczna przed i po dla każdego formatu. To lokalny mikrobenchmark gęstych skoków na krótkich fixture, nie pomiar dowolnego seek ani ogólnej szybkości dekodowania. Skoki wstecz przed aktualny bufor nadal dekodują od początku.

Sonda zwraca 90 dla `MP+` z wersją 7 i dla `MPCK`. Prefiks ID3v2 jest przeskakiwany, gdy cały tag mieści się w buforze sondy, flagi mają dolny półbajt 0, a rozmiar jest syncsafe.

## Odkładam

* SV4, SV5 i SV6 — inna magia wersji, `E_UNSUPPORTED_FORMAT`. Ta ścieżka ich nie zgaduje. Poza zakresem ukończonego dekodera.
* Mapę kanałów poza mono i stereo.
* Wzmocnienie ReplayGain. Dekoder go nie stosuje (to rola odtwarzacza). Wartości z tagów APEv2 można odczytać; liczby z nagłówka strumienia nie są udostępniane.

## Granice pakietów SV8 (2026-12-08)

Odczyt ciała ramki jest ograniczony do końca bieżącego AP. Podgląd kodu
Huffmana może uzupełniać brakujące bity zerami, ale faktyczne zużycie bitów
poza AP daje E_CORRUPT_DATA. Następny pakiet nie służy jako dane audio.
Kontrola zużytej długości i dopełnienia następuje przed requantyzacją,
syntezą i publikacją PCM tej ramki. Po wykorzystaniu pełnej liczby ramek
pakietu pozostałe 0–7 bitów muszą być zerowe. Nie dodano buforów ani alokacji.

SE napotkane przed wydaniem zadeklarowanej liczby próbek daje E_TRUNCATED.
Gdy parser odczytuje SE, wymaga całkowitego rozmiaru 3 bajtów i jednobajtowego
pola rozmiaru; inne układy dają E_CORRUPT_DATA. Poprawne próbki sprzed błędu
są dostępne, a kolejne odczyty powtarzają błąd bez PCM. Kompletne nieznane
pakiety metadanych nadal są pomijane, a ucięte dają E_TRUNCATED.

Nie jest to pełna walidacja końca pliku: po wydaniu całej długości z SH
dekoder nadal kończy na podstawie liczby próbek i nie musi odczytać SE ani
końcowych tagów. Sprawdzenie dopełnienia dotyczy pakietu, którego pełna
liczba ramek z block_pwr została zużyta; nie wymusza odkodowania reszty
pakietu po przycięciu do długości SH.

Podstawą reguł rozmiaru SE i zerowych niewykorzystanych bitów jest
[specyfikacja SV8 zespołu Musepack, zachowana w dokumentacji Mutagen](https://mutagen-specs.readthedocs.io/en/latest/mpc/sv8.html).
Implementacja pozostaje własna; nie przenoszono kodu dekodera wzorcowego.

Test używa generowanych w pamięci, jednokanałowych ramek bez aktywnych pasm
(zero PCM): poprawny strumień 3000 próbek, kompletne i ucięte metadane
pomiędzy AP, wszystkie 127 niezerowych dopełnień siedmiobitowych, SE po
pierwszych 671 próbkach, dwa błędne rozmiary SE oraz pusty AP z następnym
pakietem nadal obecnym w pliku. Zapisany wzorzec dziewięciu fixture SV7/SV8
nadal sprawdza PCM bitowo, w tym serię skoków i reset.

Walidacja: `make test-mpc` — PASS pod ASan/UBSan i z kontrolą wycieków;
`git diff --check` bez błędów. Przed poprawką nowa bramka wykazywała
przyjmowanie niezerowego dopełnienia i niewłaściwy status przedwczesnego
SE. Nie deklaruje to rozszerzenia obsługi na SV4–SV6.

## Niezerowy początek SV8 i szerokie liczniki (2026-12-08)

Poprawiono porównanie liczby próbek do pominięcia w pull_sv8. Parser
dopuszcza beg_silence do UINT32_MAX − 481, a licznik skip zawiera dodatkowo
481 próbek opóźnienia syntezy. Konwersja skip do int przed porównaniem
mogła tworzyć wartość ujemną i prowadzić do memmove ze źródłem poza buforem.
Test z największą dozwoloną wartością odtworzył ten odczyt pod ASan.
Teraz porównanie używa uint32_t; zawężenie w gałęzi kopiowania następuje
dopiero po ustaleniu, że skip jest mniejszy od nout (maksymalnie 1152).
Nie zmieniono zakresu przyjmowanego SH ani limitu długości strumienia.

Test buduje 43 odmiany istniejących czterech fixture SV8, zmieniając tylko
beg_silence i CRC nagłówka SH, zachowując audio. Wartości obejmują granice
671/672, 1151/1152/1153, 1632/1633, większe przycięcia i pozostawienie jednej
próbki. PCM mono/stereo, liczba próbek, EOF, priming, pięć celów seek i reset
są porównywane z właściwym wycinkiem zapisanego wzorca libmpcdec. Nie jest
to nowy zewnętrzny enkoder ani dodatkowy niezależny wzorzec przycięć.

Cztery syntetyczne nagłówki sprawdzają skip poniżej, na i powyżej INT32_MAX
oraz na UINT32_MAX. Zawierają tylko jedną ramkę ciszy, więc muszą skończyć
się E_TRUNCATED bez PCM, bez wielomilionowej pętli dekodowania. Trzy dalsze
przypadki odrzucają beg_silence równe liczbie próbek, większe od niej oraz
przekraczające dopuszczalny zakres licznika. Sprawdzane są zwolnienie
alokacji i brak uchwytu po nieudanym otwarciu.

Walidacja przycięć: `make test-mpc` — PASS pod ASan/UBSan i z kontrolą
wycieków, wraz z wcześniejszymi testami SV7/SV8, przewijania i pakietów.
`git diff --check` bez błędów.

## Zamknięcie dekodera (2026-12-08)

**Zakres.** Strumienie SV7 (`MP+`) i SV8 (`MPCK`), mono i stereo, także z prefiksem ID3v2; PCM `F32`; dokładne przewijanie, reset, długość i przycięcie gapless; tagi APEv2 i APEv1 (także przed ID3v1). Tagi ID3 nie są czytane.

**Naprawiony błąd SV7.** Brakujące bajty obciętego pliku były czytane jako zera, a ramka zdekodowana z zer trafiała na wyjście przed jakimkolwiek błędem. Teraz cała ramka musi być w pliku, inaczej `E_TRUNCATED`.

**Tagi.** `get_tag`: klucz bez rozróżniania wielkości liter, tylko pozycje tekstowe (z listy wartości pierwsza), bez alokacji. Uszkodzona stopka lub pozycja oznacza brak tagów; dźwięk gra normalnie.

**Dowody.**

| Sprawdzenie | Wynik |
|---|---|
| 10 plików testowych przeciw PCM `libmpcdec` r475 | bit w bit |
| nowy `sv8-pns` (`mpcenc --thumb --pns 4`, ok. 40% pasm to podstawiany szum) | bit w bit; zepsuty generator szumu jest wykrywany |
| 13 obcych plików (SV7 i SV8) z `samples.ffmpeg.org/A-codecs/musepack/` przeciw `libmpcdec` r475 zbudowanemu lokalnie | bit w bit; pliki nie są w repozytorium |
| obcięcie każdego pliku testowego w każdym miejscu | odmowa albo wierny początek i błąd; czysty koniec tylko po pełnej długości |
| tagi: poprawne, z ID3v1, siedem rodzajów uszkodzeń | PASS pod ASan/UBSan |
| libFuzzer (`make fuzz-mpc`) | ok. 483 tys. przebiegów, 0 awarii |
| `test-maktabasauti-core`, `-probe-audit`, `-hostile-io`, `-regression`, `-headers` | PASS |

**Granice, świadomie przyjęte.**

- Po wydaniu długości z nagłówka dekoder kończy, nie sprawdzając znacznika `SE` ani danych za dźwiękiem.
- `ffmpeg` daje inne próbki w pasmach z szumem (inny rozkład generatora); wzorcem jest `libmpcdec`.
- Skok wstecz przed bieżący bufor dekoduje od początku.
- Sprawdzono na x86-64.

**Odtworzenie wzorca.** Źródła `musepack_src_r475.tar.gz`; w `libmpcdec/requant.h` trzy deklaracje tablic wymagają `extern` (bez tego nowy GCC daje wzorzec zwracający błędne dane).
