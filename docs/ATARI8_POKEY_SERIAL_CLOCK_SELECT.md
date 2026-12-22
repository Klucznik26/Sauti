# POKEY: selektor zegara 010 bez urządzenia SIO

Stan: 2026-12-22, etap na bazie `99e0cf46`, **pełna bramka pięciu rodzin
zaliczona**. Nie zmieniono ABI, układu struktur ani istniejących jąder NASM.

## Zakres zmiany

Wspólny rdzeń przyjmował `SKCTL=$20`, a odrzucał `$21–$27`.
Maszyna SAP miała już osobną obsługę `$23`; bezpośrednia ścieżka używana
przez VGM nie mogła odtworzyć takiego zapisu. Rozszerzenie dopuszcza
siedem brakujących wartości selektora 010 przy wyłączonym two-tone.
Dolne bity zachowują dotychczasowe znaczenie Init i fast-pot.
Rzeczywista wartość SKCTL pozostaje w stanie chipa.

Osobny pomiar całej dziedziny SKCTL sprawdził 2048 wejść: PAL/NTSC,
dotychczasowy/fizyczny STIMER, zimny/ustalony początek i wszystkie
256 wartości zapisu. Dopuszczonych zostało dokładnie siedem zamierzonych
wartości. W 1992 pozostałych konfiguracjach pełny stan jest bajtowo
identyczny ze starym rdzeniem bezpośrednio po zapisie oraz po 128 cyklach;
odrzucone zapisy nadal pozostawiają stan bez zmian.

To profil audio bez podłączonego urządzenia SIO. Nie dodano transmisji,
zewnętrznych bitów wejściowych, pinów zegarowych ani przerwań szeregowych.
SEROUT pozostaje rejestrem zapisu dla takiego profilu; źródła IRQ poza
timerami nadal nie są obsługiwane. Pozostałe odrzucone selektory zachowują
dotychczasowe zachowanie. Istniejąca gałąź SAP dla `$23` pozostaje bez zmian.

Nie należy zastępować wartości `$23` bezstanowym aliasem `$03`:
historia zegara odbiornika może mieć znaczenie przy późniejszym przejściu
do trybu asynchronicznego. Zachowano działający blok odbiornika oraz
sprawdzono dalsze przejścia, zamiast usuwać bit selektora ze stanu.
Zmiana w kodzie to walidacja dozwolonych wartości, bez nowego DSP
wymagającego osobnego jądra asemblerowego.

## Niezależny wzorzec cyfrowy

`tests/test_atari8_pokey_serial_clock_select.c` sprawdza **4608 profili**:
PAL/NTSC × `$20–$27` oraz kontrola `$03` × wszystkie 256 AUDCTL.
Każdy program ma jawne Init przez 64 cykle, potem konfigurację czterech
tonów, istniejący fizyczny model STIMER oraz 1024 obserwowane cykle.
Kolejno wybiera badany selektor,
przechodzi do `$13`, a następnie do `$03`; zapisuje również dwa bajty SEROUT.
W sumie porównuje **4718592 cykle**, bez dopasowania faz lub zasilania
Sauti stanem referencji. Zimny początek bez Init nie jest tym odbiorem.

Przy włączonej referencji w każdym cyklu porównuje cztery surowe wyjścia,
dwie zapadki filtrów, liniowy poziom cyfrowy, RANDOM, trzy bity timerów
IRQST oraz pin IRQ. C012294 jest przypięte zgodnie z
`tests/atari8_pokey_reference_sources.json`, commit
`be236d421a45cc205fc1c3786fe1cb7387c7c901`. Kod referencji pozostaje poza Git.

Domyślna regresja korzysta z 18 niezależnych fingerprintów w
`tests/atari8_pokey_serial_clock_goldens.h`. `--golden` wykonuje wyłącznie
referencję. Osobny generator z funkcjami native zastąpionymi przez `abort()`
zakończył się kodem 0 i dał identyczne 18 wartości. Wzorce nie pochodzą
z wyjść natywnego rdzenia.

Przeszły wersja przenośna i rzeczywiście podłączone jądra NASM; ta druga
również porównuje wszystkie cykle bezpośrednio z C012294. C zbudowano
z ASan/UBSan, LSan wyłączono z powodu ptrace. Asembler nie jest
instrumentowany sanitizerami. Poprzedni rdzeń jest funkcjonalnie
odrzucany przy zapisie nowej wartości, bez błędu sanitizera lub fingerprintu.
Osobny rzeczywisty mutant przyjmuje zapis, lecz usuwa selektor 010 ze
stanu SKCTL. Jest odrzucany zarówno przez fingerprint, jak i bezpośrednie
porównanie z C012294: PAL, `$20`, AUDCTL=0, obserwacja 816, już po
powrocie do `$03`. Potwierdza to czułość testu na historię odbiornika,
a nie tylko na odmowę zapisu lub bieżącą wartość rejestru.

## VGM przez adapter

Nowa gałąź `tests/test_maktabasauti_vgm_pokey.c` obejmuje **192 profile**:
mono/dual POKEY × zegary 1773447/1789773 Hz × 8/44,1/48 kHz × osiem
wartości `$20–$27` × brak dodatkowych powtórzeń/dwa dodatkowe powtórzenia.
W tym konkretnym programie PCM zgadza się w całości z wariantem używającym
dolnych trzech bitów SKCTL, bez późniejszego przejścia do `$13`.
Nie rozszerza to równoważności na dowolną przyszłą historię odbiornika.

Test sprawdza niezerowe PCM, własność danych po nadpisaniu źródła,
długość, skończone pętle, seek/reset, EOF i zachowanie pozycji po odmowie
seek za końcem. Niezależna kontrola jest cyfrowa; porównanie PCM dotyczy
dwóch strumieni tego samego renderera, nie analogowego brzmienia C012294.

## Kontrola SAP i dowody

Przed zmianą selektora ponowiono na bazie `99e0cf46` 14 dawnych okien
rzeczywistych SAP-D z aktywnym IRQ. Digital Trash pozostał zgodny;
13 wcześniejszych rozbieżności zachowało swoje liczniki. Nie zamknięto
ich ani nie zmieniono resetu na podstawie tego pomiaru.
Dowody: `build/sap-real-irq-current-audit/v1/`.

Dowody selektora: `build/pokey-serial-clock-select-audit/`, szczególnie
`durable-v1/`, `targeted-v1/`, `reference-only-v1/`, `negative-v1/`
oraz `alias-negative-v1/`, `compatibility-v1/`, nieudany `full-v1/`
i zaliczony `full-v2/`.
Pierwszy pilot sprawdzał surowe wyjścia i IRQ.
Pilot v2 miał błędny wzór poziomu: ponownie maskował zapadki filtrów
przez AUDCTL, mimo że wyłączony filtr ma własną wartość zapadki.
Zachowano jego kod 1 i log; v3 poprawia wyłącznie pomiar i potwierdza
również poziom oraz RANDOM. Nie był to błąd dekodera.

Pierwsza pełna bramka zakończyła się kodem make 2: dwa wcześniejsze
testy nadal wymagały odrzucenia właśnie dopuszczonych zapisów.
`test_atari8_pokey.c` miał dawną dziedzinę odrzuconych SKCTL, a
`test_atari8_sap_skctl.c` wymagał błędu zwykłej maszyny dla `$23`.
Uaktualniono dziedzinę oraz jawnie sprawdzono przyjęcie `$23` przez
zwykłą maszynę z zerowym licznikiem adaptacji SAP; profile SAP nadal
mają swoje wcześniejsze liczniki i lustra. Odmowa `$33` i nieobsługiwanych
IRQ pozostaje wymagana. Zachowano log, terminal i niezmienione piny
pierwszej bramki; nie zaliczono jej jako sukcesu. Drugi pełny przebieg
ma oddzielny katalog i obejmuje oba zaktualizowane testy.

Pełna bramka `make -j5 test-atari8-pokey-formats` zakończyła się kodem 0
w drugim przebiegu (1651 s), z ASan/UBSan i wyłączonym LSan.
Wszystkie 2110 przypiętych plików źródłowych pozostały niezmienione.
Zaliczone są RMT, SAP, LZSS, VGM, MPT/MPD/MD1/MD2 oraz bramka
istniejących jąder POKEY NASM/portable. W logu są także nowe próby
4608 profili selektora, 192 konfiguracji adaptera VGM oraz 72 pary
SAP `$23/$03` po aktualizacji oczekiwań. Nie jest to pełny niezależny
odbiór brzmienia lub wszystkich rzeczywistych utworów.
Domyślna bramka zegarów zawiera nowy test; po ustawieniu
`RMT_POKEY_REFERENCE_DIR` wykonuje go również z C012294.
Pełny cel pięciu rodzin pozostaje otwarty.
