# Mapy podutworów RMT w Sauti

W Sauti na Linuksie naciśnij Ctrl+O i otwórz obsługiwany moduł RMT. Przeciągnij odpowiedni plik
`.rmtmap` na główne okno SDL. Odtwarzacz przejdzie na początek pierwszego
podutworu, zachowując pauzę lub zatrzymanie. PgUp i PgDn wybierają
podutwór. F8 przełącza profil POKEY widoczny w tytule okna i uruchamia
wybrany podutwór od początku. Ponowne zatwierdzenie tego samego pliku RMT
usuwa mapę i przywraca profil domyślny. Zamknięcie przeglądarki klawiszem
Esc pozostawia dotychczasowe ustawienia.

Pierwszy wiersz może wskazywać profil POKEY. Na przykład początek mapy
Crownland wygląda tak

```text
profile=staggered-41
1600-2AFF:0:53910
1600-2AFF:29:38640
```

Dostępne są `default` i `staggered`. Dla v1 można też wybrać
`staggered-40`, dla v1 mono również `staggered-41`, a dla v1 stereo
`staggered-sk`. Ten ostatni wariant zapisuje dodatkowo SKCTL obu układów
POKEY. F8 uwzględnia go w cyklu po wskazaniu go w mapie. Nagłówek jest
opcjonalny. Bez niego pozostaje bieżący profil, a przy pierwszym otwarciu
modułu wymagającego mapy obowiązuje `default`. Błędna nazwa, powtórzony
nagłówek lub profil nieobsługiwany przez moduł powodują odrzucenie mapy.
Po jej wczytaniu nadal można zmieniać profil klawiszem F8.

Każdy wiersz danych oznacza jeden podutwór w kolejności odtwarzania. Na przykład
`1600-2AFF:29:38640` oznacza adresy Atari od $1600 do $2AFF włącznie,
linię sekwencji 29 (numeracja od zera) i czas 38 640 ms. Adresy mają
po cztery cyfry szesnastkowe. Linia (0–255) i czas w ms są dziesiętne.
Czas 0 pozostawia standardowy sposób obliczenia długości. Plik zawiera
1–256 takich wierszy ASCII bez spacji, z końcami linii LF lub CRLF.

Dla v0 podaj pełny zakres pierwszego segmentu muzycznego. To samo działa
dla v1. Jeśli za nim znajduje się segment z nazwami, pozostaje dostępny
w metadanych. W pliku v1 złożonym z jednego segmentu możesz też wskazać
zakres wewnętrznego modułu. Liczba kanałów musi pozostać taka sama. Sauti
sprawdza składnię całego pliku, a zawartość wskazanego modułu przy
wyborze wpisu. Jeśli wybór się nie powiedzie, poprzedni strumień pozostaje
aktywny. Mapa nie zmienia pliku muzycznego. Sauti nie wyszukuje map
automatycznie i nie sprawdza tożsamości utworu na podstawie nazwy.

W obsługiwanym podzbiorze v2 podaj w każdym wierszu ten sam pełny zakres
segmentu muzycznego. Sauti sprawdza wszystkie linie przy wczytaniu mapy.
Liczba wpisów musi odpowiadać deklaracji `SONGS` z RMX1. Czas 0 zachowuje
`TIME` przypisany do numeru wpisu, nawet po zmianie linii startowej.
Dodatni czas zastępuje go dla danego wpisu.

Gdy moduł v2 deklaruje kilka podutworów i Sauti nie może ustalić ich
linii startowych, w tytule pojawi się `[Drop .rmtmap]`. Przeciągnij mapę
na główne okno. Po komunikacie `[Map failed. Drop .rmtmap]` możesz ponowić
próbę bez wybierania modułu od nowa. Sauti przechowuje w pamięci wersję
modułu z chwili wyboru. Po zmianie samego modułu na dysku otwórz go
ponownie. Poprawna mapa ustawia pierwszy wpis. Naciśnij spację, aby
rozpocząć odtwarzanie.

Poniższe przykłady odpowiadają dokładnie obrazom RMT z
[manifestu SHA-256](../../tests/rmt_original_drivers.json). Adresy i czasy
pochodzą z porównań z oryginalnymi programami SAP. Nagłówek każdej mapy wybiera profil użyty w teście.

| Mapa | Podutwory | Profil użyty w porównaniu |
| --- | ---: | --- |
| [Crownland](Crownland.rmtmap) | 8 | staggered-41 |
| [Dimos Quest Ingame](Dimos_Quest_Ingame.rmtmap) | 3 | staggered |
| [Enigma part 2](Enigma_part_2.rmtmap) | 1 | staggered-40 |
| [Time to Turn](Time_to_Turn.rmtmap) | 1 | staggered-40 |
| [Koza Fighter](Koza_Fighter.rmtmap) | 1 | staggered |
| [UnMEC Main](UnMEC_Main.rmtmap) | 1 | staggered |
| [UnMEC Outro](UnMEC_Outro.rmtmap) | 1 | staggered |

Dla plików z katalogu `rmt10b/beta10/songs` z [audytu v0](../ATARI8_RMT_HISTORICAL_V0.md)
mapy [Delta](Delta.rmtmap) i [First](First.rmtmap) udostępniają odpowiednio
6 i 5 pozycji startowych wzorców. Pomijają końcowy skok. To punkty wejścia
do tej samej sekwencji. Liczba wpisów nie określa liczby podutworów autora.
Obie mapy ustawiają profil `staggered` użyty w porównaniu.

## Strojenie sterownika

Po opcjonalnym wierszu `profile=` i przed pierwszym podutworem można
podać ustawienia sterownika. Każdy wiersz ma postać `klucz=wartość`.
Przykład składni dla syntetycznego modułu mono z pierwszym segmentem
$4000–$4032 i okresem PLAY wynoszącym 156 linii

```text
profile=default
rmt.fastplay=156
rmt.tuning.fastclock=00
4000-4032:0:0
```

Dostępne są tablice i maski `rmt.tuning.*`, a także `rmt.fastplay`,
`rmt.command7`, `rmt.linked_voice`, `rmt.linked_dac`, `rmt.linked_filter`
i `rmt.filter_voice`. Używają dokładnie tych samych wartości co
[opcje MaktabaSauti](../MAKTABASAUTI_API.md). Wartości tablic zapisuj
szesnastkowo bez separatorów. Nazwy kluczy zapisuj małymi literami.
Blok ustawień może zajmować do 10 240 bajtów łącznie z końcami linii.
Nieznany klucz, powtórzenie lub błędna wartość powodują odrzucenie mapy.

Ustawienia dotyczą wszystkich wpisów mapy. PgUp, PgDn, przewijanie i F8
zachowują strojenie. Wczytanie kolejnej mapy zastępuje cały blok ustawień,
więc mapa bez kluczy `rmt.*` przywraca standardowe strojenie. F8 zmienia
harmonogram zapisów POKEY i inicjalizację. Oddzielny parametr
`rmt.fastplay` określa odstęp między wywołaniami PLAY w liniach obrazu.

## Pomiar lokalnej pary SAP i RMT

Sonda mierzy zachowanie podanego przez użytkownika sterownika SAP.
Potrzebuje wzorca mono lub stereo zgodnego z układem kanałów i adresem
segmentu $4000, programu `asapscan` oraz sondy rejestrów Sauti. Wzorce
`mono.rmt`, `stereo.rmt` i program `registers` powstają podczas
`sh tests/run_atari8_rmt_tests.sh`. Poniższe parametry dotyczą testu
Strange Garden w PAL.

```sh
make build/probe_rmt_driver_map
python3 tests/probe_atari8_rmt_driver_tuning.py \
  build/rmt-regression/stereo.rmt "$SAP" "$RMT" "$ASAPSCAN" \
  build/rmt-regression/registers --frames 6912 --fastplay 312 \
  --map-check build/probe_rmt_driver_map --map-output build/Strange_Garden.rmtmap
```

`--map-output` wymaga nowego pliku i automatycznie włącza ścisłe
porównanie wszystkich badanych wierszy rejestrów. Zapisuje strojenie oraz
jeden wpis dla pełnego segmentu v0 lub v1, od linii 0 z czasem 0.
Pozostałe wejścia można dodać ręcznie. Opcjonalne `--map-check`
przed zapisem sprawdza PCM odtwarzacza względem publicznego SDK z tymi
samymi opcjami, do końca cyklu Sauti oraz po przewinięciu.
Żadna z tych prób nie ustala odstępów między zapisami wewnątrz PLAY.
Tablice zależą od konkretnego sterownika. Sonda nie odczytuje PLR ani TUN.
