# RMT v1 — weryfikacja rejestrów po PLAY

Próba z 29.12.2026 obejmuje lokalne moduły o znanych sumach SHA-256.
Wśród 1562 wejściowych plików jest 1073 RMT4 i 489 RMT8. Z oryginalnych
segmentów SAP w ASMA odtworzono 1559 obrazów zgodnych bajtowo z wcześniejszym
raportem. Trzy moduły samodzielne pochodzą z lokalnych katalogów ASMA i ASAP.

## Kryteria

Porównywarka wymaga stałej liczby rejestrów przez cały przebieg.
Podsumowanie odrzuca zbyt krótki ślad, brak SKCTL, pominięty lub powtórzony
indeks rejestru, nierówne wartości oraz sumę różną od liczby porównań.
Kontrola C i NASM sprawdza dodatkowo 10 rejestrów na RMT4 lub 20 na RMT8
według sygnatury właściwego segmentu. Weryfikuje liczbę wywołań z TIME
i FASTPLAY oraz sumy SHA-256 obrazów modułów. Dla każdej pozycji PAL
obejmuje PLAY w chwili zero i następne wywołania przed końcem TIME.

## Powtórzenie

Wymagane są lokalne moduły, archiwum ASMA i diagnostyczny ASAP z obsługą
SKCTL. Ścieżki do zrzutów C i NASM oraz narzędzi przyjmuje się jak w
[planie RMT](RMT_COMPLETENESS_PLAN.md). Pliki wynikowe należy zapisać
w lokalnym katalogu roboczym. Nie trzeba dodawać muzyki do repozytorium.

```sh
python3 tests/test_compare_atari8_rmt_registers.py
python3 tests/test_atari8_rmt_full_duration_probe.py
python3 tests/probe_atari8_rmt_all_subsongs.py "$RMT_DIR" "$ASAP_DIR/asapscan" \
  "$DUMP_C" "$LIST" --full-duration --include-single --strict-discovery \
  --recover-discovery --asap-entry-map --stepper "$STEPPER" --skctl --report-json "$FULL"
```

Ścisła kontrola odkrywania ma osobny wynik. Po sprawdzeniu jej przyczyn
należy wykonać drugą próbę i kontrolę kompletności.

```sh
python3 tests/probe_rmt_original_drivers.py "$RMT_DIR" "$ASMA_DIR" \
  "$DUMP_C" "$LIST" "$STEPPER" "$ORIGINAL"
python3 tests/summarize_rmt_play.py "$FULL" "$ORIGINAL"
python3 tests/compare_rmt_row_corpus.py "$RMT_DIR" "$DUMP_C" "$DUMP_NASM" \
  --play-reports "$FULL" "$ORIGINAL" --asma "$ASMA_DIR" --jobs 8
```

## Wynik

Ścisła próba odkrywania ma wynik negatywny. ASAP odrzuca konwersję
Enigma_part_2, Time_to_Turn, Dimos_Quest_Ingame i Crownland. W obu
modułach UnMEC wygenerowany INIT nachodzi na dane. W Koza_Fighter
konwersja wskazuje dwa wejścia, a oryginalny SAP i Sauti jedno.
Rozbieżności pozostają w raporcie. W 1556 porównanych modułach
(1965 wejść) nie wykryto błędu odtwarzania.

Do zestawienia końcowego wchodzi 1555 modułów z pełną zgodnością map
oraz siedem modułów sprawdzonych z oryginalnymi sterownikami SAP.
Dla tych siedmiu wykorzystano 16 pozycji i 52 011 wywołań. Wynik
Koza_Fighter z konwersji wyłączono, aby uniknąć dwukrotnego liczenia.

Łącznie sprawdzono 1979 pozycji, **13 599 355 wywołań PLAY**
i 187 736 840 wartości AUDF, AUDC, AUDCTL oraz SKCTL bez różnic.
Przenośne C i NASM x86-64 dały identyczne zrzuty na tych samych wejściach.
Są to stany po PLAY. Weryfikacja czasu wewnątrz wywołania, wyjść POKEY
i PCM wymaga osobnych prób. Wynik nie obejmuje wszystkich zmodyfikowanych
sterowników ani wariantów v0 i v2. Flaga EXPERIMENTAL pozostaje aktywna.

## Wybór podutworu i przewijanie w profilach odtwarzacza

Po obu porównaniach PLAY można wykorzystać te same raporty i obrazy
RMT v1 do sprawdzenia odtwarzacza Sauti, który wywołuje deskryptor
kodeka MaktabaSauti. Raport wyjściowy musi być nowym plikiem.

```sh
make build/probe_rmt_player_subsongs
python3 tests/probe_rmt_profile_seek.py "$RMT_DIR" "$FULL" "$ORIGINAL" \
  build/probe_rmt_player_subsongs build/rmt-profile-seek.json
```

Sonda wybiera każdy podutwór w każdym zwykłym profilu. Sprawdza
`default`, `staggered`, `staggered-40` oraz dla mono `staggered-41`.
Profil `staggered-sk` dostępny z mapy sterownika ma
[oddzielne porównanie](ATARI8_RMT_SKCTL_PCM.md).
Przy 48 kHz sonda porównuje maksymalnie 24 576 ramek na kombinację
z bezpośrednim otwarciem tej samej linii w strumieniu RMT. Dla mapy
wycina wskazany segment do osobnego obrazu XEX. Porównanie sprawdza
dokładnie każdy kanał po przeliczeniu S16 na float.

Po odczycie sekwencyjnym sonda przewija do ramki 511, następnie 73 ramki
przed końcem sprawdzanego okna i na początek. Dla bardzo krótkich okien
odpowiednio ogranicza pozycje. Porównuje bajtowo do 137 ramek po każdym
skoku. Pierwszy odczyt przecina granicę dwóch porcji po 512 ramek.
Jest to kontrola wyboru linii, konfiguracji i powtarzalności początku
PCM. Nie sprawdza punktów kontrolnych po 10 sekundach ani zgodności
z analogowym wyjściem sprzętu.

Domyślna kolejność w Crownland wynika z położenia linii w module.
Mapa SAP zachowuje kolejność oryginalnego programu. W Dimos Quest Ingame
domyślnie dostępny jest pierwszy segment, a przez mapę wszystkie trzy.
Dlatego raport podaje osobno liczbę wejść domyślnych i liczbę wejść PLAY.
Przy liczeniu pokrycia PLAY siedem map zastępuje domyślne listy tych
samych plików. Przy liczeniu operacji testowych uwzględniamy oba przebiegi.

Wynik z 29.12.2026 dla kompilacji z NASM obejmuje wszystkie 1979 wejść
z raportu PLAY. Nie wystąpiła żadna różnica.

| Wybór | Moduły | Wejścia | Kombinacje z profilem | Ramki sekwencyjne | Skoki |
|---|---:|---:|---:|---:|---:|
| Domyślny | 1562 | 1977 | 7373 | 181 007 864 | 22 119 |
| Jawna mapa SAP | 7 | 16 | 63 | 1 548 288 | 189 |

Najkrótszy sprawdzony przebieg miał 9626 ramek. Osobna kompilacja
z ASan, UBSan i kontrolą wycieków przeszła 63 kombinacje map oraz
42 kombinacje dla pięciu plików z `tests/rmt_v1_reported_cases.json`.
Sanitizery obejmują kod C. Status RMT pozostaje EXPERIMENTAL.

### Pierwszy punkt kontrolny przy 48 kHz

Do polecenia `probe_rmt_profile_seek.py` powyżej dodaj `--checkpoint`
i podaj nową ścieżkę raportu. Ten tryb używa profilu domyślnego.
Dla każdego wejścia sonda najpierw anuluje skok do ramki 1 przed
rozpoczęciem odtwarzania. Czyta porcjami po 509 ramek do końca lub
do 480 257 ramek, po czym wraca do zera. Jeżeli po 10 s pozostał
materiał, skacze dokładnie do ramki 480 000 z funkcją anulującą każdą
próbę ponownej syntezy. Odczyt musi się udać bez wywołania tej funkcji,
a próbki muszą być bitowo zgodne z sekwencyjnymi. Drugi skok sprawdza
zwykłą ścieżkę seek dla ostatnich 257 ramek okna. Dla krótszych utworów
sprawdzamy również EOF przed i po przewinięciu.

| Przebieg 29.12.2026 | Wejścia | Trafienia w punkt 10 s | Koniec do 10 s | Ramki sekwencyjne |
|---|---:|---:|---:|---:|
| Domyślna lista | 1977 | 1726 | 251 | 882 569 729 |
| Jawne mapy SAP | 16 | 11 | 5 | 6 640 205 |

Wszystkie odczyty były zgodne. Pozycje map częściowo powtarzają listę
domyślną. Osobna próba z ASan, UBSan i LSan przeszła dla 16 wejść map
i 11 wejść z pięciu plików regresyjnych. W kontrolnej kopii strumienia
wyłączenie zapisu punktów kontrolnych spowodowało oczekiwaną odmowę
skoku do ramki 480 000 w Flatfish. Próba nie obejmuje rotacji bufora
po zapełnieniu 16 miejsc ani pełnego PCM po oknie pomiarowym.
