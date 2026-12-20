# POKEY: jednoczesna zmiana dzielnika i zegara pary

Odbiór v5, 2026-12-20. Korekta przeszła opisane niżej próby cyfrowe
i pełne samowystarczalne bramki pięciu rodzin. Nie jest to potwierdzenie niezależnego brzmienia
ani zakończenie celu Atari. Etap obserwowanego INIT jest osobnym commitem
`06f471bf`; nie poprawił zgodności PCM z ASAP.

## Rozpoznany błąd

Zmiana AUDCTL z szybkiej pary połączonej na wolną, równocześnie z wyborem
dzielnika 114 zamiast 28, trafiała do ścieżki restartującej liczniki.
Zachowanie surowych liczników wymaga też pominięcia starego impulsu dzielnika,
który przeszedł już przez selektor. Odległość 1–4 zegarów i odległość 5
mają tutaj różne znaczenie. Zliczenie starego impulsu ponownie przyspieszało
zdarzenie; pominięcie go na piątym zegarze opóźniało je o okres nowego źródła.

Robocza korekta rozszerza istniejącą konwersję liczników, zachowując ścieżki
oczekujących borrow i próbkowania AUDF. Kierunek 114→28 i zatwierdzone
końcowe przeniesienie wysokiego bajtu pozostają oddzielnymi, nierozwiązanymi
przypadkami. Nie zmieniono ABI, stanu publicznego ani resetu domyślnego.
To logika obsługi zapisu rejestru, nie nowe obliczeniowe jądro DSP.

## Dowody i ograniczenia

Punktem odniesienia jest lokalnie dostarczony C012294, przypięty w
`tests/atari8_pokey_reference_sources.json`; hash źródła:
`4d74730bdab1dddae9b870176051aac290df6d0528766bb5d8c26b659428dd5a`.
Stan obu modeli osiąga się zapisami rejestrów i upływem zegarów, bez
wstrzykiwania ich prywatnych liczników. Każdy zegar porównuje cztery surowe
wyjścia, obie zapadki filtrów, ważony poziom cyfrowy i wybrane bity IRQST.
Nie porównuje analogowego PCM ani fizycznego pinu IRQ.

| Pomiar | Przypadki | Niezgodne przed → po | Naprawione | Nowe błędne / nowe kategorie błędów |
| --- | ---: | ---: | ---: | ---: |
| Dalsze zmiany po zachowanym niskim borrow | 168480 | 5610 → 4986 | 624 | 0 / 0 |
| Ustalona szybka para, oba kierunki, ogon 1200 zegarów | 145920 | 71593 → 47449 | 24144 | 0 / 0 |
| Późne fazy i ogon 34000 zegarów | 1536 | 1158 → 140 | 1018 | 0 / 0 |
| Powrót po 0–8 zegarach, oba kierunki | 37584 | 36216 → 36204 | 12 | 0 / 0 |

Pozostałe niezgodne są nadal otwarte. Macierze mają różne i częściowo
nakładające się profile; ich liczby nie są liczbą niezależnych napraw muzyki.
Wersje prototypu dopuszczające oba kierunki lub niewłaściwy piąty impuls
wprowadzały regresje i zostały odrzucone pomimo niższej sumy niezgodnych.

Samowystarczalny test ma 452 jawne profile i 904 przebiegi PAL/NTSC,
30983696 zegarów wraz z prefiksami. Przeszedł ASan/UBSan i porównanie
z zewnętrznym modelem. Oczekiwane hashe generuje wyłącznie C012294;
nie aktualizuje się ich na podstawie wyjścia Sauti. To wybrane zgodne
profile, a nie deklaracja zgodności wszystkich przełączeń.

Cztery rzeczywiste mono/stereo RMT z poprzedniego pomiaru INIT zachowały
identyczne PCM we wszystkich czterech wariantach renderera. Nie wykazano
poprawy brzmienia tych modułów. Pełne bramki rodzin zaliczono osobno dla v5.

## Odtwarzanie

`tests/run_atari8_pokey_clock_tests.sh` uruchamia test hashy. Po ustawieniu
`RMT_POKEY_REFERENCE_DIR` wykonuje także porównanie zegar po zegarze.
Zewnętrzny model i materiały muzyczne nie są częścią commitu.

```sh
cc -O2 -std=c99 -I"$RMT_POKEY_REFERENCE_DIR" \
  tests/probe_atari8_pokey_linked_divider_matrix.c \
  "$RMT_POKEY_REFERENCE_DIR/c012294.c" \
  src/decoders/retro/atari8/atari8_pokey.c -lm -o /tmp/linked-divider-matrix
/tmp/linked-divider-matrix --steady
/tmp/linked-divider-matrix --long
```

Macierz jest sondą diagnostyczną: kod 0 oznacza zakończenie pomiaru, nie
zaliczenie wszystkich przypadków. Należy odczytać `TOTAL`, porównać dokładne
klucze `CASE` sprzed i po zmianie oraz maski nowych kategorii, nie tylko sumę.
Wersja repozytoryjna `--long` dała identyczny log jak prototyp v5.

Lokalne artefakty: `build/pokey-followup-divider-audit/`, w szczególności
`*-comparison-v5.json`, `new-golden-test.log`, `new-reference-regression.log`,
`candidate-clock-gate.log`, `family-gates.log` i `real-pcm-comparison.json`.


## Dalsza diagnoza poza kodem objętym odbiorem

Niezależne prototypy pozostają w lokalnym katalogu `build/`; nie podmieniono
nimi kodu v5 podczas uruchomionych bramek. Dokładniejszy ślad odróżnił
czterozegarową propagację od fazy fizycznego impulsu. Konwersja nie może
uwzględniać nowego impulsu, który jeszcze nie przeszedł selektora. Prototyp
v6 koryguje tę granicę i dopuszcza kierunek odwrotny: macierz 145920 prób
ma 14664 niezgodne, 56929 naprawionych i zero nowych błędów/kategorii.
Macierz dalszych zmian zachowuje 4986 niezgodnych i 624 naprawione;
3072 długie próby obu kierunków dają 244 niezgodne, 2106 naprawionych,
również bez nowych błędów/kategorii. Dotychczasowe 904 testy hashy przechodzą.

Samo dopuszczenie końcowego wysokiego przeniesienia (v7) obniżało sumę
błędów, lecz wprowadzało 192 nowe niezgodne próby i nowe kategorie; zostało
odrzucone. Powodem był ponowny błąd granicy selektora podczas próbkowania
AUDF przez oczekujące przeładowanie pary: maskowano impuls nowego źródła,
którego nie było w kolejce. Prototyp v8 sprawdza wtedy rzeczywistą kolejkę,
tak jak istniejąca obsługa STIMER. Macierz ustalonych par ma 128 niezgodnych
(z 71593), a dalszych zmian 4122 (z 5610), bez nowych błędów/kategorii.
Samowystarczalna bramka zegara z prototypem v8 przeszła w optymalizowanym
wariancie bez sanitizerów; to dodatkowa kontrola, nie pełny odbiór tego kodu.
Pozostałe 128 prób różni się zapadką filtra/poziomem, przy zgodnych surowych
przebiegach i wybranych IRQST. Dłuższy i szerszy odbiór v8 jest oddzielny.

`--long-both` sondy macierzy udostępnia długie próby obu kierunków.
Wyniki v6/v8 nie zastępują odbioru v5 ani nie dowodzą zgodności całych utworów.


Szerszy odbiór odrzucił v8 mimo zaliczenia wszystkich 3072 długich prób
(2350 naprawionych). Macierz powrotów po 0–8 zegarach ma 36 nowych błędnych
i 70 przypadków nowych kategorii: nie wolno uznać spadku sumy niezgodnych
z 36216 do 32706 za odbiór. Odtworzenie dokładnego stanu przy natychmiastowym
odwróceniu także złożonego zapisu (prototyp v9, istniejący mechanizm undo)
usunęło nowe błędne próby, ale nadal pozostawiło 46 przypadków nowych
kategorii przy 29783 niezgodnych. Ten wariant również nie jest dopuszczony.
Błędy próbek filtrów po krótkim przełączeniu wymagają dalszej diagnozy.
Wersja repozytoryjna `--long-both` dała identyczny log jak prototyp v8.

Nie podmieniono produkcyjnego v5. Ponownie sprawdzono jego snapshot wraz
z obowiązkowymi testami; zmieniła się jedynie opcjonalna sonda macierzy
(dodatkowy wybór obu kierunków). Pełne bramki rodzin zakończyły się poprawnie;
wynik odbioru v5 zebrano poniżej. Szczegóły prototypów i hashe
lokalnych dowodów zawiera `prototype-round2-evidence.json`.

## Kontrola wzorca przy zerowym odstępie zapisów

Nowa sonda `tests/probe_atari8_pokey_inverse_identity_reference.c` uruchamia
wyłącznie zewnętrzny C012294: porównuje jego kopię bez zapisów z kopią po
dwóch odwrotnych zapisach AUDCTL bez zegara pomiędzy zapisami. Następne 1200
zegarów porównuje surowe przebiegi, filtry, poziom i wybrane IRQST. W PAL,
dla obu par, obu dzielników, filtrów i ośmiu zniekształceń otrzymano:

| Zmieniane bity przy zapisie i odwróceniu | Próby | Różnice względem braku zapisów |
| --- | ---: | ---: |
| Tylko zegar szybkiej pary | 11136 | 0 |
| Zegar pary i wybór dzielnika | 11136 | 1272 |

To wykazana różnica zachowania modelu, nie rozstrzygnięcie rzeczywistego
sprzętu ani dowód poprawności Sauti. Dwa zapisy w jednym zegarze są abstrakcją
API; nie są sekwencją dwóch instrukcji CPU z pełnym czasowaniem magistrali.
Nie należy utożsamiać zgodności ze wzorcem w tej klasie z tożsamością stanu
przed i po odwróceniu. Własny kontrakt zerowych odstępów i niezależną
zgodność zapisów z dodatnim odstępem trzeba sprawdzać oddzielnie.

```sh
cc -O2 -std=c99 -I"$RMT_POKEY_REFERENCE_DIR" \
  tests/probe_atari8_pokey_inverse_identity_reference.c \
  "$RMT_POKEY_REFERENCE_DIR/c012294.c" -lm -o /tmp/pokey-oracle-identity
/tmp/pokey-oracle-identity
```

Kod 0 oznacza zakończenie pomiaru; `CONTROL` i `TOTAL` zawierają liczniki,
a `CASE` różniące się wejścia. Artefakt `final-oracle-identity.log` potwierdza
wynik wersji repozytoryjnej. Ta kontrola nie jest zieloną bramką dekodera.

Prototyp v11 zaczął uwzględniać rzeczywistą kolejkę także przy powrocie na
szybki zegar. V12 zachowuje przy tym znacznik impulsu już zamaskowanego
przez wcześniejszą konwersję; jego skasowanie powodowało podwójny dekrement.
W macierzy powrotów v12 ma 503 niezgodne (z 36216), zero nowych błędnych
i 15 nowych kategorii. Wszystkie 15 nowych kategorii dotyczy zerowego
odstępu i wejść, dla których powyższa kontrola wykazuje zmianę samego wzorca.
Całe 472 niezgodne próby z odstępem zero odpowiadają dokładnie takim wejściom.
Pozostałe 31 niezgodnych z dodatnim odstępem dotyczą filtra/poziomu,
przy zgodnych surowych przebiegach i wybranych IRQST. Nadal są otwartą luką;
nie dopuszczono v12 do biblioteki ani nie zastąpiono nim trwającego odbioru.


## Zamknięcie odbioru v5

Wszystkie pięć samowystarczalnych bramek zakończyło się kodem 0 z ASan/UBSan:
RMT, SAP, LZSS POKEY, VGM POKEY i MPT. MPT używał jąder NASM x86-64;
nie jest to nowy odbiór portable. Niezależna bramka granic zegara v5,
łącznie z długimi powrotami i STIMER, również zakończyła się kodem 0
z ASan/UBSan. Wyłączono wykrywanie wycieków w ograniczonym środowisku.
Źródła produkcyjne i obowiązkowe nowe testy zachowały zamrożone hashe;
rozszerzono tylko opcjonalną sondę (`--long-both` i `--return`).
Dowody: `family-gates-exit.json`, `candidate-clock-exit.json`, logi i
`accepted-v5-manifest.json` w katalogu artefaktów. To odbiór zgodności
istniejących ścieżek i nowego przypadku v5, nie niezależnego brzmienia.

## Następny prototyp: zachowanie próbki niskiego filtra

Prototyp v13 zachowuje termin próbki filtra kanału 3, gdy jego borrow
przeszedł już do potoku przed przełączeniem. Zapobiega ponownemu próbkowaniu
na terminie późniejszego wyjścia przebiegu. Stan mieści się w istniejącym
prywatnym polu; w produkcyjnym v5 tej zmiany jeszcze nie ma.

V13 ma 0 niezgodnych w macierzy 145920 pojedynczych przełączeń i 0 we
wszystkich 33408 powrotach z dodatnim odstępem. Pozostaje 472 różnic przy
zerowym odstępie, dokładnie na wejściach z wykazaną zmianą samego C012294.
Macierz dalszych zmian ma 4122 niezgodne i 1488 naprawionych, bez nowych
błędów/kategorii. Cała samowystarczalna bramka zegara v13 przeszła ASan/UBSan.

Osobny własny kontrakt VGM porównuje strumień bez pary zapisów ze strumieniem
z odwrotnymi BB AUDCTL bez wait. Prototyp przeszedł 4608 konfiguracji,
5034336 ramek PCM, mono/dual, obie pary i kierunki, oba dzielniki,
PAL/NTSC, seek/reset i EOF. Ten pomiar był optymalizowany, bez sanitizerów.
Kontrola negatywna z v5 nie przeszła równości PCM, potwierdzając, że test
wykrywa brak tej funkcjonalności. Artefakt: `v13-focused-exits.json`.
Nie zaliczono jeszcze pełnych pięciu bramek ani niezależnego brzmienia v13.
