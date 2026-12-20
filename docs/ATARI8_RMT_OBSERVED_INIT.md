# RMT — odtwarzanie rzeczywiście obserwowanego INIT

Stan: 2026-12-20, baza `52a5d716`. Etap diagnostyczny, bez zmiany ABI,
domyślnego początku odtwarzania lub kodu dekoderów biblioteki.

## Dlaczego ten krok był potrzebny

Dotychczasowe `--init-trace` w testowym rendererze PCM to jawnie przybliżony
początek jednego przypadku mono: zapisane na stałe oszacowania wejść instrukcji.
Nie należy go przedstawiać jako odtworzenia rzeczywistego INIT stereo lub
konkretnego utworu. Dostępna już sonda oryginalnego ASAP zapisuje rzeczywiste
wywołania POKEY i granicę końca `PlaySong`, więc pozwala zastąpić hipotezę
wejściem obserwowanym bez dopasowania fazy według dźwięku.

Nowa opcja renderera testowego:

```sh
build/rmt-startup-events-audit/render INPUT.rmt OUTPUT.raw 1 \
  --timed-writes --init-events=/pełna/ścieżka/trace.tsv
```

Wczytuje zapisy `W` fazy 0, wykonuje je w kolejności z dokładnymi zegarami
bezwzględnymi oraz dosuwa kości do granicy `B`. Nie odtwarza zapisów fazy 1,
nie wstawia dodatkowego STIMER ani nie przesuwa zegara próbkowania PCM.
Mono obsługuje adresy lustrzane według istniejącego mapowania; stereo
zachowuje oddzielne zapisy obu kości. Błędne wejście nie publikuje częściowego
stanu ani wyjściowego pliku PCM.

Format ma jawne limity: 4096 zapisów, do 2 mln zegarów przed `B`, pełne
wiersze do 255 bajtów, okno rejestrów `$D200..$D2FF`, ośmiobitowe wartości,
niemalejące czasy. Liczby są sprawdzane przed zawężeniem, także przy
przepełnieniu. Wymagana jest granica `B`; ślad bez niej nie jest kompletnym
INIT. Nie można łączyć tej opcji z `--preroll` lub przybliżonym `--init-trace`.
Wywołujący musi dostarczyć ślad właściwego utworu, wejścia i systemu zegarowego;
sam plik TSV nie wiąże się automatycznie z modułem.

## Niezależny pomiar rzeczywistych RMT mono/stereo

Narzędzie `tests/probe_atari8_rmt_startup_events.py` korzysta z raportów
wcześniejszej sondy oryginalnego ASAP. Przed renderowaniem sprawdza hashe
modułu, źródeł ASAP, śladu i surowego PCM. Wymaga potwierdzenia identyczności
hook/plain/asapconv i ponownie kontroluje hook/plain. Zmiana wejść lub
renderera podczas próby przerywa pomiar. Nie nadpisuje katalogu wyników.

Porównanie obejmuje po sekundzie trzech stereo RMT przy 48 kHz: Quite a sad
song, Yo Falcons i Im sure. Każdy zachowuje 22 zapisy INIT, a granica `B`
przypada na 35568. Razem cztery warianty dają 576000 ramek PCM stereo.

| Moduł | Timed bez INIT: korelacja L / R | Dokładny obserwowany INIT: L / R | Dokładny i przybliżony INIT |
| --- | --- | --- | --- |
| Quite a sad song | −0,121311 / −0,106777 | −0,244917 / −0,296729 | PCM identyczne |
| Yo Falcons | 0,275747 / 0,271869 | 0,175447 / 0,056087 | PCM identyczne |
| Im sure | 0,159100 / 0,052497 | 0,145090 / 0,043026 | PCM identyczne |

To nie są wyniki zaliczające zgodność brzmienia. Bez dopasowania opóźnienia,
polaryzacji lub zegara dokładniejsza lista zerujących zapisów nie poprawiła
niezależnego PCM i nie zmieniła go względem wcześniejszej hipotezy dla tych
trzech wejść. Nie uzasadnia to zmiany resetu w SDK. Nadal trzeba rozdzielić
wewnętrzny reset/przebiegi POKEY i renderer analogowy od sekwencji zapisów.
Sonda nie serializuje wewnętrznego resetu modelu ASAP; odtworzenie jego zapisów
w Sauti nie oznacza odtworzenia całego stanu ASAP. Nie zaliczono całych TIME,
wszystkich podutworów, wszystkich INIT ani niezależnego brzmienia pięciu rodzin.

Dodatkowo odtworzono świeżą obserwację mono Giana Sisters przez oryginalny
ASAP, z ponowną kontrolą hook/plain/asapconv: 11 zapisów INIT, 450 zapisów
odtwarzania i 50 wywołań playera. Cztery jednosekundowe warianty mono dały
192000 dodatkowych ramek. Dokładny INIT i przybliżenie również mają identyczne
PCM; wynik zapisano osobno w `verified-mono/report.json`. To dodatkowa próba
mono, nie rozszerzenie wyniku na cały korpus lub pełny utwór.

## Odtwarzanie i testy

```sh
python3 tests/probe_atari8_rmt_startup_events.py \
  --renderer build/rmt-startup-events-audit/render \
  --capture-report build/rmt-asap-write-audit/reproducible-v2/0-rmt/report.json \
  --capture-report build/rmt-asap-write-audit/reproducible-v2/1-rmt/report.json \
  --capture-report build/rmt-asap-write-audit/reproducible-v2/2-rmt/report.json \
  --output build/rmt-startup-events-audit/new-report
```

Zewnętrzne źródła, moduły i PCM pozostają w lokalnych artefaktach; nie są
częścią biblioteki ani commitu. Sonda bazuje na przypiętej wersji ASAP opisanej
w [raporcie obserwacji zapisów](ATARI8_ASAP_WRITE_TRACE.md).

Test samowystarczalny sprawdza 74 przypadki PAL/NTSC, mono/stereo, rzeczywiste
adresy obu kości, dokładny stan na `B`, pominięcie odtwarzania po `B`, granicę
4096 zapisów, błędne/niekompletne wejścia i transakcyjność. Kontrola renderera
sprawdza mono/stereo, deterministyczne PCM oraz odrzucanie konfliktów
opcji przed utworzeniem wyjścia. Testy są częścią `make test-atari8-rmt`.
To kod kontroli i diagnostyki, nie nowe jądro DSP wymagające asemblera.

Artefakty tego kroku: `build/rmt-startup-events-audit/`, szczególnie
`verified-report/report.json`, `measurement.json`, `family-gates.log`
oraz końcowy `verified-final/report.json` (cztery wejścia, jawny wybór podutworu),
`final-manifest.json` i testy `startup-final-test`. Cały cel Atari pozostaje nieukończony.


## Odbiór tego etapu

Przeszły pełne samowystarczalne bramki RMT, SAP, LZSS POKEY i VGM POKEY
z ASan/UBSan (`family-gates.log`) oraz osobna pełna bramka MPT w wariancie
portable (`mpt-portable.log`, kod zakończenia 0). Wspólny przebieg zakończył
się kodem 143 podczas części MPT, po testach wykonawcy MD1; nie zaliczono
tego przebiegu jako pełnego odbioru MPT NASM. Nie stwierdzono w nim błędu
sanitizera, ale przerwanie nie dowodzi zaliczenia pozostałych kontroli.
W tych bramkach wyłączono LeakSanitizer ze względu na ograniczenia środowiska.
Osobny nowy test 74 przypadków przeszedł również z wykrywaniem wycieków
poza ograniczeniem ptrace (`startup-leaks.log`, kod 0).

Potwierdzono niezmienność 157 plików produkcyjnych ze snapshotu tego etapu.
Trzy kontrole negatywne sondy odrzuciły zmieniony hash modułu, brak
potwierdzenia niezależnego PCM oraz istniejący katalog wyjściowy.
Ten commit zamyka narzędzie i pomiar hipotezy INIT; nie zamyka zgodności
brzmienia ani całego celu Atari.
