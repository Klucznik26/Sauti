# SAP — domyślny model według typu

Stan: 2026-12-19. Publiczny adapter SAP w MaktabaSauti wybiera model
wykonania z nagłówka, bez uruchamiania całego utworu podczas otwierania.
Cały cel pięciu rodzin pozostaje otwarty, w szczególności niezależna
zgodność brzmienia, szczegóły POKEY i zakres MPD/MD1/MD2.

<span style="color: #006A4E;">Ukończono odbiór domyślnego wyboru format:
pełna bramka SAP, końcowa macierz SDK, 707 wejść korpusu oraz cztery
pełne rzeczywiste przebiegi SDK/push.</span>

## Zachowanie i zgodność

Brak `sap.scheduler` odpowiada nowej wartości `format`. Wartości tej opcji
nie rozróżniają wielkości liter. Wybór jest strukturalny, bez list nazw
lub sum plików:

| Wejście | Rzeczywisty model i tag `sap.scheduler.selected` |
| --- | --- |
| D z PLAYER | `service-stack` |
| B, którego PLAYER nie wraca (od 24.12.2026) | `frame-restart` |
| B z powtarzającymi się długimi wywołaniami i udaną próbą restartu | `frame-restart` |
| pozostałe B, C, S oraz D bez PLAYER | `standard` |
| R | odtwarzanie rejestrów, `none` |

Zmienia się domyślne wykonanie D z PLAYER, w tym PCM i możliwość ukończenia
przebiegu względem wcześniejszego defaultu. Jawne `standard`,
`frame-restart`, `service-stack` i `auto` zachowują dotychczasowe znaczenie.
Nie zmieniono struktur ani numeru ABI, prywatnych natywnych API bool,
backendu modelu stosowego, CPU, POKEY ani renderera PCM. Nowa logika jest
parsowaniem i wyborem modelu; nie wymaga nowego jądra asemblerowego.

### Typ B z procedurą, która nie wraca (24.12.2026)

W `Chromatics.sap` PLAYER jest pętlą główną programu i nigdy nie wraca.
Model `standard` kończył taki utwór błędem po 8 ramkach. Teraz przy otwarciu
pliku B pierwsze wywołanie jest próbowane na kopii stanu. Gdy nie wróci
w dozwolonym czasie (8 okresów, najwyżej 2 s), utwór od początku gra
w modelu `frame-restart`. Dla powracających procedur obowiązuje też
poniższa próba opóźnień. Przełączenie dopiero po przekroczeniu czasu nie wystarcza: program
jest już wtedy rozjechany i gra co innego (widmo względem ASAP 0,45 zamiast
0,99).

W zbiorze ASMA dotyczy to jednego z 3824 plików typu B; sprawdzono wszystkie
ich podutwory. Pełne 235,6 s jest identyczne z jawnym `frame-restart`.
Test: `main_loop_player` w `tests/test_maktabasauti_sap.c`.

### Typ B z okresowymi opóźnieniami (29.12.2026)

Przy domyślnym otwieraniu i przy `sap.scheduler=format` prywatna kopia
sprawdza do 24 wywołań PLAYER. Do wyboru modelu liczą się wywołania
zakończone w pierwszych 600 ms emulowanego czasu. Trwające wywołanie
może przekroczyć ten próg i ma własny limit. Kopia nie generuje PCM.

Po pierwszym wywołaniu próba kończy się, gdy pozostały czas lub limit
wywołań wyklucza zmianę modelu. Najwcześniejszą możliwą granicę wyznacza
siatka FASTPLAY. Krótki powrót zajmuje co najmniej jeden okres, a każde
z dwóch długich wywołań co najmniej trzy. Przy PAL i FASTPLAY 312 siódmy
termin przypada między 140 a 141 ms. Test w
`tests/test_atari8_sap_trace_format.py` potwierdza wybór standardowy dla
TIME 140 ms i restart dla 141 ms przy takim przebiegu. Dla PLAYER
złożonego wyłącznie z RTS i TIME 100 ms pomiar przy 48 kHz wykazał
spadek z pięciu próbnych wywołań do jednego.

Jeżeli przynajmniej jedno wywołanie wróciło na czas, a dwa kolejne długie
wywołania pominęły każde co najmniej dwa terminy, dekoder sprawdza
`frame-restart` od INIT do tej samej granicy FASTPLAY. Długie wywołania
mogą być rozdzielone krótszymi. Błąd ponownego INIT, błąd CPU lub utrata
terminu w tej próbie pozostawia `standard`. Test `auto_overrun` sprawdza
także pojedyncze i krótsze opóźnienia oraz JAM w próbie restartu.

Otwarcie B kosztuje więcej czasu niż próba jednego wywołania.
Późniejsze opóźnienia i błędy poza badanym początkiem mogą pozostać
niewykryte. Jawne `auto` nadal pozwala sprawdzić pełny zadeklarowany czas.
Jawne `standard` i `frame-restart` pomijają próbę.

### Bez pełnego sprawdzania

Poza powyższą próbą `format` nie wykonuje preflightu, nie wymaga TIME i nie korzysta z limitu
`sap.preflight_limit_ms`. Brak TIME daje nieznaną długość, poprawne TIME
ustawia deklarowany EOF, a TIME 0 kończy się natychmiast. Błąd CPU podczas
odtwarzania pozostaje błędem odczytu, bez przełączania na inny model.
`auto` nadal wymaga pełnego, ograniczonego sprawdzenia TIME; jego domyślny
limit 600000 ms nie zmienia się. Poprawność wartości opcji nadal jest
sprawdzana również wtedy, gdy wybrany model jej nie używa.

Uzasadnieniem wyboru D jest zachowanie oryginalnego playera: INIT biegnie
ciągle, a PLAYER jest usługą z zachowaniem kontekstu przez stos 6502.
Przejrzano ponownie zewnętrzny ASAP: `ASAP_Call6502Player` dla SAP_D
wywołuje `ASAP_Call6502PreservingRegisters` tylko przy obecności PLAYER.
Źródło ASAP ma SHA-256
`08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72`.
To istniejący model Sauti wcześniej odebrany osobnymi wzorcami, a nie
skopiowanie silnika ASAP ani deklaracja identycznego czasowania.

## Zakres odbioru

| Dowód | Zakres |
| --- | --- |
| Macierz publicznego SDK | 136 konfiguracji, 2622848 ramek natywnego wzorca pierwszego przebiegu: brak opcji, `format`, `auto`, jawny model; PAL/NTSC, mono/stereo, 8/44,1/48/192 kHz, repeat, podutwór domyślny 1, odziedziczony I i flagi, własność wejścia, tagi, seek/reset i deklarowany EOF |
| Kontrole default/format | Brak preflightu: pięć wymaganych alokacji, awaria każdej z nich bez wycieku; limit preflightu 0; TIME 0 i brak TIME; runtime JAM zgłaszany w read; jawne `standard` zachowuje pełny PCM starego modelu |
| Pozostałe typy | B/R mono/stereo przez SDK w default/format/auto; C/S/D bez PLAYER zachowują standard; dotychczasowe bramki GTIA/COVOX i błędów opcji |
| Rzeczywisty korpus SDK | 657 plików, wszystkie 707 wejść: default i `format`, poprawny tag i długość, po 37 początkowych ramek oraz reset, zawsze z limitem preflightu 0. Po 26159 ramek porównania na wybór; nie pełny PCM korpusu |
| Regresja testu | Mutant zmieniający domyślne `format=true` na false jest odrzucony przez kontrolę rzeczywiście wybranego modelu |

Macierz i bramka SAP używają ASan/UBSan/LeakSanitizera. Końcowy osobny
przebieg macierzy obejmuje dodatkowo test TIME 0 dodany po skompilowaniu
jej wersji w pełnej bramce. Korpus i poniższe pełne przebiegi rzeczywiste
używają O2 bez sanitizerów. Nie uruchamiano ponownie pełnych korpusów
pozostałych rodzin; bramka SAP zawiera krótkie wspólne replay RMT/SAP.

Pełne PCM przez publiczne SDK porównano z natywnym push Sauti:

| Plik / wejście | Hz | Ramki | Wybór |
| --- | ---: | ---: | --- |
| Vaxeen Photographic / 0 | 48000 | 7338240 | brak opcji |
| Microx / 3 | 8000 | 110640 | `format` i kontrola starego jawnego wywołania |
| Microx / 4 | 8000 | 256240 | brak opcji |

Każdy z czterech przebiegów sprawdza własność danych po wyzerowaniu źródła,
pełne porcjowane PCM, tagi, checkpoint/fresh seek, błąd seek bez utraty
pozycji, reset i deklarowane EOF. Photographic ma 7623 wywołania PLAYER,
0 pominiętych terminów i 629 niedokończonych usług według licznika modelu;
ich żywy stan jest częścią jego semantyki, nie dowodem pełnej zgodności
czasowej. TIME LOOP nie dowodzi naturalnego zakończenia utworu.

Poprzedni [odbiór auto](ATARI8_SAP_AUTO_SERVICE.md) wykonał pełny preflight
tych samych 707 wejść. Nowy raport potwierdza identyczny zestaw i hashe
wejść; 12 plików źródeł/nagłówków backendu ma nadal hashe z poprzedniego
snapshotu. Dlatego nie powtórzono całych 27,47 godzin emulowanego TIME
wyłącznie dla zmiany routingu SDK. Big_2 i Smoke_on_the_Water_2, dłuższe
niż 10 minut, przechodzą teraz domyślny wybór bez podnoszenia limitu auto.

## Odtwarzanie i dowody

Pełna bramka: `sh tests/run_atari8_sap_tests.sh`.
Sondy `probe_maktabasauti_sap_format.c` i `probe_maktabasauti_sap_service.c`
wymagają tych samych źródeł SDK i SAP co `service-host` w tym skrypcie.
Pierwsza przyjmuje `INPUT SONG` i sprawdza tylko początek/reset obu wyborów.
Druga przyjmuje `INPUT SONG RATE --declared-time` oraz opcjonalne `--auto`,
`--format` lub `--default`. Stare wywołanie bez dodatkowej opcji nadal
oznacza jawny `service-stack` i sprawdza cały deklarowany TIME.

```sh
python3 tests/probe_atari8_sap_auto_corpus.py /external/asma \
  /external/probe-public-format /fresh/report --public-format --workers 4
```

`--public-format` nie wykonuje preflightu, nie obsługuje wznowienia,
a błąd sondy nie jest akceptowany jako limit TIME. Pozostałe wywołania
drivera zachowują pełny odbiór auto. Pliki muzyczne pozostają zewnętrzne.

Lokalne artefakty: `build/sap-format-default-audit/`, w szczególności
`full-v2.log`, `service-final.log`, `corpus-final/report.json`,
`public-real.json`, logi `photographic-default`, `microx-*`,
`unchanged-backend.json` i `mutant-default-standard.log`.
Pierwszy `full.log` zakończył się ograniczeniem LeakSanitizera pod ptrace;
nie jest zaliczonym odbiorem. Zachowano także pierwszy raport korpusu
sprzed doprecyzowania klasyfikacji błędów drivera; końcowy jest osobny.
Końcowy manifest to `accepted-evidence.json`, SHA-256
`bdd977f3777e36ce8a198b95985e4bbeb55903f1b1d235b121b34de8e01cc475`.
Porównania natywnego Sauti i SDK nie są niezależnymi wzorcami brzmienia.
