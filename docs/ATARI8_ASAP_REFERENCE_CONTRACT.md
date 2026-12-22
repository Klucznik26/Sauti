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

## Dowody lokalne

`build/asap-clock-contract-audit/`: `probe.c`, `probe`, `verify.py`,
`results.json`, `verified.json` z hashami wejść, źródeł i binariów.
Osiem uruchomień sondy zakończyło się kodem 0. Zachowano też
`failed-expectation-v1.json`: pierwsza kontrola miała błędne oczekiwanie,
że SAP B/FASTPLAY 156 zachowa `CanSetNtsc=false` po nadpisaniu na 262.
To błąd oczekiwania sondy, nie błąd dekodera ani ASAP.
Wcześniejszych wyników i raportów nie nadpisano; pełny cel pozostaje otwarty.
