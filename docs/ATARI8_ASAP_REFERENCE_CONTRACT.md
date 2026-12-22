# ASAP jako wzorzec: co można wykorzystać

Ponowny przegląd: 2026-12-22, Sauti `e67f0c86`. Korzystamy z lokalnego,
przypiętego źródła `/home/marek/Sauti-tools/atari8/asap/asap.c`:
SHA-256 `08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72`.
Nagłówek `asap.h`:
`5fccbfba765bb309a7d090f2d77a868398fbee2efc120b27c6399ee0aa12116f`.
Nie skopiowano kodu ASAP do biblioteki ani nie zmieniono dekoderów.

| Rodzina | Najbardziej użyteczny wzorzec ASAP | Granica zastosowania |
| --- | --- | --- |
| RMT | `ASAPInfo_ParseRmt`, `ASAPInfo_ParseRmtSong`, oryginalny player i rzeczywiste zapisy POKEY | Logiczne wiersze, podutwory i czas zapisów sprawdzać oddzielnie; zgodność rejestrów nie dowodzi zgodnego PCM. |
| SAP | Oryginalny CPU, planer i wykonanie programów B/C/D/S; parser nagłówka | Rozbieżności WSYNC/refresh oraz fizycznego I/O zachować w wyniku. Nie zmieniać Sauti tylko po to, aby naśladował uproszczenie wrappera. |
| LZSS POKEY | Odtwarzanie rozpakowanego SAP R przez niezależny renderer | ASAP nie zastępuje oryginalnych dekompresorów dmsc; ich porównanie opisuje osobny odbiór LZSS. |
| VGM POKEY | Model POKEY może służyć do osobnej diagnostyki zapisów | Kontener, komendy i pętle weryfikujemy z libvgm/specyfikacją VGM, nie z parserem ASAP. |
| MPT/MPD/MD1/MD2 | `ASAPInfo_ParseMpt`, oryginalny MPT 2.4, ślady instrukcji i zapisów | Aktywny sampler nadal ma różnice planowania; jawne zasoby D8/D15 oraz niezależne PCM pozostają osobnymi wymaganiami. |

## Pułapka zmiany PAL/NTSC

W `asap.c:4630–4674` ładowanie rozpoczyna się od PAL i 312 linii.
Rozszerzenie MPD wybiera 156 linii. MPT, MD1 i MD2 zachowują 312.
`ASAPInfo_CanSetNtsc` (`4853`) dopuszcza zmianę tylko dla SAP B
z domyślną dla aktualnego systemu liczbą linii. `ASAPInfo_SetNtsc`
(`4858`) sam nie egzekwuje tego warunku: zawsze nadpisuje `fastplay`
wartością 262 lub 312 i przelicza dodatnie długości utworów.
Nagłówek opisuje setter jako zmianę systemu pliku SAP.

Krótka sonda publicznego API na niezmienionym ASAP potwierdziła:

| Wejście PAL | Linie przed | `CanSetNtsc` przed | Linie po wymuszonym NTSC | `CanSetNtsc` po |
| --- | ---: | ---: | ---: | ---: |
| MPT | 312 | false | 262 | false |
| MPD | 156 | false | 262 | false |
| MD1 | 312 | false | 262 | false |
| MD2 | 312 | false | 262 | false |
| RMT, badany profil engine1 | 312 | false | 262 | false |
| SAP B, domyślny | 312 | true | 262 | true |
| SAP B, FASTPLAY 156 | 156 | false | 262 | true |
| SAP D | 312 | false | 262 | false |

MPT/MPD używały tych samych własnych danych co MD1, z inną nazwą
przekazaną parserowi. SAP-y są własnymi minimalnymi kontenerami.
To pomiar metadanych, bez wykonania playera i bez odbioru PCM.
ASan/UBSan przeszły; tylko oryginalne zewnętrzne źródło ma wcześniejszy
wyjątek `shift-base`, LSan wyłączono z powodu ptrace.

Wniosek praktyczny: dotychczasowe próby MD1/MD2 NTSC pozostają prawdziwymi
eksperymentami z wymuszonym zegarem i siatką, lecz nie dowodzą deklarowanej
obsługi takiej konwersji przez ASAP. Nie uzasadniają zmiany domyślnych
312/156 linii w Sauti. Wywołanie settera na MPD usuwa podwójne tempo,
więc nie może być wzorcem NTSC double-play ani dowodem na 131 linii.

## Reset i brzmienie

`PokeyChannel_Initialize` (`7528`) zaczyna z wyjściem i deltą równymi zero
oraz odległymi terminami liczników. `Pokey_Initialize` (`7657`) ustawia
m.in. SKCTL=3, indeks wielomianów i własny stan renderera. `Pokey_AddDelta`
oraz `Pokey_AddExternalDelta` używają tabeli sum DAC i 32-tapowego sinc.
Lista zapisów INIT nie serializuje tych stanów. Nie wolno więc traktować
odtworzenia samych zapisów jako identycznego resetu lub zmieniać fazy
Sauti na podstawie samej korelacji PCM. Następne porównania powinny
oddzielać zdarzenia playera, stan cyfrowy POKEY i renderer analogowy.

## VCOUNT na granicy ramki

Przegląd na bazie `a904a02f` wyjaśnił Carry MD2 NTSC przy STOP 17.
Oryginalny `ASAP_PeekHardware` przy `cpu.cycle == frame_cycles` zwraca
jeszcze `cycle/228`: dla NTSC 131 (`$83`). Zerowanie ma warunek `>`.
Podręcznik ANTIC dopuszcza `$83` przez jeden slot h=111 ostatniej linii,
po czym licznik zeruje się od h=112. Nie jest to ten sam kontrakt co
uproszczony warunek na lokalnym liczniku CPU w ASAP.

Ślad oryginalnego CPU i kontrola pojedynczego odczytu dowodzą, że właśnie
operand VCOUNT powoduje końcowe `$62` zamiast `$63`. Zmodyfikowana kopia
ASAP służy wyłącznie kontroli przyczyny; nie zastępuje niezależnego wzorca.
Nie należy zmieniać CPX, usuwać Carry z testu ani przesuwać czasów Sauti,
aby otrzymać wynik oryginalnego wrappera. Szczegóły, surowe czasy i zakres
kontroli: [MD2 NTSC — źródło różnicy Carry](ATARI8_MPT_STOP_REFERENCE.md).
To wyjaśnia jedną rozbieżność; nie zalicza pozostałych różnic czasowania.

## Głośność zero i znak delty — 2026-12-22

Ponowny pomiar na bazie `6e9da240` zawęził jedną z 81 różnic obecności
sygnału SDK: własny profil RMT single/232. Przy 48 kHz, w pierwszych
500 ms, niezmieniony ASAP daje same zera. Świeże natywne rendery dają:

| Ścieżka Sauti | Niezerowe próbki w pierwszych 24000 ramkach | Minimum / maksimum |
| --- | ---: | ---: |
| RMT, domyślny początek i zapisy | 502 | −2 / 708 |
| RMT, obserwowany INIT i timed | 812 | −4 / 1407 |
| Wykonywalny SAP z tym samym oryginalnym playerem | 968 | −6 / 1246 |

Cała sekunda ASAP nie jest cicha: pierwszy niezerowy sample ma indeks
27580. Nie należy przenosić wyniku półsekundowego okna na cały utwór.
Natywne observed/timed PCM zachowuje wszystkie bajty wcześniejszego
odbioru. Obserwacja timera ASAP zachowuje całe oryginalne PCM i ślad zapisów.

W pierwszym włączeniu AUDC2=`$23` (`35626` w śladzie CPU, lokalnie 58
na osi audio po INIT) ASAP ma `out=1`, `delta=0`, `AUDCTL=0`.
`PokeyChannel_SetAudc` wybiera znak nowej delty na podstawie `delta>0`,
więc nadaje wartość −3 mimo wysokiego surowego wyjścia. Surowe wyjście
i znak delty są odrębnymi stanami modelu: wcześniejsze ticki przy
zerowej głośności zmieniają `out`, lecz nie zachowują znaku zera.

Kontrola przyczynowa zmienia tylko to jedno przejście w roboczej kopii
ASAP: zachowuje dodatni znak i dodaje odpowiadającą deltę 3. Pierwsze
500 ms ma wtedy 1979 niezerowych próbek, przy identycznym pełnym śladzie
CPU/POKEY. To diagnostyczna zmiana renderera, **nie** niezależny wzorzec
PCM lub proponowana poprawka fazy Sauti. Nie tłumaczy wszystkich 81 okien.

Trwała opcjonalna sonda `tests/probe_atari8_asap_zero_volume.py` izoluje
zależność bez playera i CPU: stałe SKCTL=0 przez 64 zegary, cztery
AUDF=0/AUDC=`$A0`, SKCTL=3 i każda z opóźnień 1–56, osobno dla każdego
kanału. Następnie ustawia głośność 3. Nie wybiera chwili według stanu
wyjścia. W 224 profilach istnieją 112 kontroli `out=0` i 112 obserwacji
`out=1`. Mikser zaczyna od zera w obu grupach; dla wysokiego surowego
wyjścia różni się od iloczynu `out*volume`. Bez high-pass i volume-only
jest to konkretny brak zachowania znaku między surowym stanem a mikserem
tej referencji, a nie dowód właściwej fazy rzeczywistego sprzętu.

Sonda zapisuje kompletny raport i zwraca **1 przy tej rozbieżności**.
Nie należy włączać jej jako wymagania zgodności Sauti z tym wynikiem.
Mutacja zmieniająca tylko raportowany poziom jest odrzucana mimo kodów 0
obu procesów potomnych; niepoprawne dane nie stają się raportem zgodności.

```sh
python3 tests/probe_atari8_asap_zero_volume.py /ścieżka/asap NOWY_KATALOG
# Oczekiwany diagnostyczny kod 1: 112/224 różnic, pełny report.json.
```

Odtworzenie całego śladu single/232 w Sauti i C012294 po kontrolowanym
Init64/STIMER4 uzgadnia wszystkie raw4, filtry i poziom przez 922292 zegary
oryginalnej osi (55 niezerowych obserwacji poziomu na układ w oknie po INIT).
Zimne początki nadal różnią się: 17/27 niezerowych obserwacji i 38 różnic
poziomu. Ten prefiks nie jest resetem ASAP ani zmianą domyślnego SDK.
**Wniosek:** cisza ASAP nie może sama rozstrzygać poprawności tej próbki.
Pozostają rozbieżności początku i niezależna kwalifikacja analogowego PCM.

Wszystkie nowe C uruchomiono z ASan/UBSan, LSan wyłączonym; oryginalny
ASAP ma wcześniejszy wyjątek `shift-base`, natywne C i C012294 bez niego.
Kod bibliotek, NASM, ABI i zewnętrzne źródła pozostały bez zmian.
Nie powtarzano pełnych bramek rodzin dla sondy i dokumentacji.
Dowody lokalne: `build/rmt-232-cold-timer-audit/`, szczególnie
`sign-diagnostic-v2/`, `routes-v1/`, `durable-zero-volume-v1/`,
`negative-zero-volume-v1/`, surowe ślady i `accepted-evidence.json`.

## Dowody lokalne

`build/asap-clock-contract-audit/`: `probe.c`, `probe`, `verify.py`,
`results.json`, `verified.json` z hashami wejść, źródeł i binariów.
Osiem uruchomień sondy zakończyło się kodem 0. Zachowano też
`failed-expectation-v1.json`: pierwsza kontrola miała błędne oczekiwanie,
że SAP B/FASTPLAY 156 zachowa `CanSetNtsc=false` po nadpisaniu na 262.
To błąd oczekiwania sondy, nie błąd dekodera ani ASAP.
Wcześniejszych wyników i raportów nie nadpisano; pełny cel pozostaje otwarty.
