# SAP — kandydat fizycznego STIMER w zwykłym odtwarzaniu

Stan: 2026-12-21. To odbiór odizolowanego kandydata na bazie `deef9b3c`,
a nie wdrożona zmiana dekodera. Publiczny SDK nadal używa dotychczasowego
profilu. Cały cel pięciu rodzin pozostaje nieukończony.

## Uzasadnienie i zakres

[Niezależna diagnoza IRQ](ATARI8_SAP_IRQ_CHRONOLOGY.md) wykazała różnice
między domyślnym STIMER a C012294 w rzeczywistym Digital Trash. Jawny
fizyczny profil przeszedł pełne TIME tego utworu. Kontrolowane próby
rozdzielają to od nieokreślonych faz zimnego początku; nie dobiera się
przesunięcia, wzmocnienia ani fazy dla poszczególnych plików.

Kandydat zmienia trzy wywołania w dwóch plikach SAP, wyłącznie w kopii
`build/sap-physical-default-candidate/root/`:

| Miejsce | Zmiana kandydata |
| --- | --- |
| `atari8_sapb_open_mode` | Zwykłe otwarcie push dodaje `ATARI8_TIMING_STIMER` |
| `new_state` strumienia SAP-B/C/D/S | Każdy świeży stan, także przy reset/seek, dodaje ten sam profil |
| Preflight `atari8_sapb_select_model_alloc` | Pełna próbna egzekucja używa tego samego profilu co docelowe odtwarzanie |

Bezpośrednie diagnostyczne `atari8_sapb_open_model` zachowuje jawny wybór
legacy/physical przez dotychczasowe flagi. Nie zmieniono ABI, dozwolonych
flag publicznych strumieni, schedulera, resetu ani kodu POKEY. SAP-R oraz
RMT, LZSS POKEY, VGM POKEY i MPT pozostają poza zmianą kandydata.
Nie skopiowano jej do produkcyjnego drzewa źródeł.

## Pełne próby przez publiczny SDK

Pierwsza wersja sondy porównawczej ustawia fizyczny STIMER tylko w natywnym
push. SDK otwiera plik zwykłymi opcjami, bez dostępu do stanu wzorca.
Osiem przebiegów O2 kandydata przeszło porównanie całego deklarowanego
TIME, dokładnego PCM/tell, długości, własności wejścia, tagów, seek wokół
checkpointu i od początku, błędnego seek bez utraty pozycji, reset i EOF:

| Źródło / wejście | Hz | Wybór SDK | Ramki na przebieg | Przebiegi |
| --- | ---: | --- | ---: | ---: |
| Digital Trash / 0 | 48000 | default, format, service-stack, auto | 2577600 | 4 |
| Vaxeen Photographic / 0 | 48000 | default | 7338240 | 1 |
| Microx / 3 | 8000 | format, service-stack | 110640 | 2 |
| Microx / 4 | 8000 | default | 256240 | 1 |

Razem: 18126160 ramek pierwszego odczytu. Seek/reset wykonują dodatkowe
odczyty, niewliczane ponownie do tej liczby. Wynik jest zgodnością dwóch
ścieżek Sauti; nie stanowi niezależnego odbioru analogowego PCM ani
naturalnego końca utworów oznaczonych LOOP.

Kontrolne skompilowanie tej samej sondy z niezmienionym backendem
produkcyjnym daje oczekiwany błąd porównania PCM Digital Trash. Pierwotny
sterownik następnie zakończył się własnym błędem sprawdzenia numeru wiersza
komunikatu (`15` zamiast `14`). Zachowano ten przebieg jako niepowodzenie
sterownika. Osobna weryfikacja rzeczywistego wyrażenia w logu potwierdziła
osiem dodatnich wyników i prawidłowy negatywny wynik dekodera; nie
przepisano historycznego wyniku sterownika na sukces.

## Trwałe narzędzie odbioru

`tests/probe_maktabasauti_sap_service.c` przyjmuje dodatkową, opcjonalną
końcową flagę `--physical-stimer`. Zmienia ona **wyłącznie natywny wzorzec**,
nie konfigurację publicznego SDK. Dotychczasowe wywołania i ich wyjście
pozostają bez zmian:

```sh
probe-public INPUT SONG RATE --declared-time [--auto|--format|--default] --physical-stimer
```

Bez wskazania selektora SDK używa jawnego `service-stack`, jak wcześniej.
Ta flaga umożliwia zarówno dodatni odbiór kandydata, jak i celowo ujemny
odbiór obecnego SDK przy rzeczywistej różnicy PCM. Samo skompilowanie
sondy nie włącza nowego profilu w bibliotece.

Końcową wersję narzędzia z rzeczywistą flagą uruchomiono ponownie we
wszystkich ośmiu pełnych próbach z tabeli: każda przeszła. Na niezmienionym
backendzie Digital Trash przechodzi dotychczasowe wywołanie bez flagi,
a zgłasza oczekiwany błąd PCM z flagą. Siedem niepoprawnych kombinacji
argumentów zostało odrzuconych. Te próby wykonano w O2 bez sanitizerów.

## Bramka kandydata i odbiory nadal wymagane przed wdrożeniem

Pełna samowystarczalna bramka SAP przeszła na zamrożonym kandydacie
z niezmienionymi testami, z ASan/UBSan i wyłączonym LSan. Obejmuje
istniejące regresje PCM, podutworów, reset/seek/EOF, współbieżności
i odtwarzania śladów RMT/SAP. Opcjonalny zewnętrzny C012294 nie był
włączony w tym przebiegu; wcześniejsze niezależne wyniki pozostają
osobnymi dowodami. Bramka korzystała z wersji sondy rzeczywistego SDK
sprzed dodania opisanej flagi; końcowe narzędzie ma oddzielny odbiór O2.

Osobny, nowy korpus preflight obejmuje 657 plików SAP-D z PLAYER i wszystkie
707 wejść. Każde wykonuje pełne TIME z dotychczasowym sufitem jednej godziny
i limitem procesu 300 s; nie korzysta ze starych zaliczeń ani krótszego
prefiksu zamiast preflightu. Początkowa zgodność całego korpusu na starym
profilu nie zastępuje nowego przebiegu, ponieważ zmieniono reakcje timerów.

Nowy preflight zakończył się kodem **0**, wszystkie **707/707 wejść**
przeszło. Osobna weryfikacja sprawdziła kompletność, każdy log i wynik,
SHA-256 wszystkich 657 źródeł oraz niezmienioną migawkę i sondę.
Nie wznowiono żadnych wcześniejszych wyników. Łączna deklarowana oś
preflightu wynosi 791122728 ramek przy 8 kHz. W każdym wejściu preflight
wykonuje całe TIME; porównanie PCM adapterów obejmuje natomiast tylko
prefiks do 37 ramek. Nie należy tej liczby ramek raportować jako pełnego
porównania PCM całego korpusu. Pełne porównania ośmiu rzeczywistych prób
SDK opisano osobno powyżej.

Kandydat ma teraz zakończone wszystkie wymienione tu bramki. Zmiana
trzech wywołań w dwóch plikach SAP nadal pozostaje izolowana i oczekuje
końcowego przeglądu oraz stałego testu domyślnej ścieżki przed wdrożeniem.
Pełna niezależna zgodność CPU, analogowego PCM, innych faz początkowych
oraz pozostałych rodzin jest nadal osobnym, otwartym zakresem.

Dowody: `build/sap-physical-default-candidate/` — `snapshot.json`,
`sap-gate.log`, `public-progress.json`, `public-wrapper-failed.json`,
`public-results-verified.json`, `permanent-public-verified.json`,
`gate-verified.json`, źródła sondy, binaria i pełne logi;
`auto-snapshot.json`, `auto.log`, `auto-corpus/`, `auto-exit.json`,
`verify-auto-complete.py` i `auto-complete-verified.json` obejmują pełny
nowy preflight i jego końcową weryfikację.
Stały opis zakresu w pierwotnym sterowniku bramki błędnie wspomina
opcjonalny checker C012; `gate-verified.json` zachowuje hash pierwotnego
potwierdzenia i koryguje zakres według rzeczywistego środowiska oraz logu.
Wyniki są przypisane do konkretnych źródeł; muzyka i obcy kod pozostają
poza Git.
