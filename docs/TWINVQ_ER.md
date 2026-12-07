# TwinVQ AOT 21 — ramka bazowa

Data: 2026-12-07. Gałąź robocza: `main`.
**Status: PASS na tej maszynie: `make test-aac-er-twinvq`, `make test-aac-twinvq`.**

## Zakres

- `sauti_aac_twinvq_set_er` przed pierwszą ramką. Domyślna ścieżka AOT 7 nie zmienia kolejności pól.
- Po wspólnej części ramki (okno, M/S, LTP, TNS, ograniczenie pasma, wektor pitch) AOT 21 czyta wzmocnienie, LSP i obwiednię Bark, a wektory kształtu na końcu. Tak jest w `ntt_BitUnPack` referencji ISO/IEC 14496-5 dla `er_tvq`.
- epConfig 0: jeden bufor. epConfig 1: dwie klasy wyrównane do bajta. `sauti_aac_twinvq_frame_bytes_classes` zwraca długość scalonej ramki, dla której składnia się domyka.
- Jedna alokacja robocza na ramkę, ten sam alokator hosta co przy AOT 7. Odmowa, także za krótka jednostka, nie publikuje stanu ani PCM.
- Warstwa rozszerzająca: mono, do siedmiu, ogłaszana przez `sauti_aac_twinvq_add_layer`. Książki kodowe LSP i kształtu pochodzą z `tvqtab_20b19s48sc` i `tvqtab_scmdct_0..3`. Nieudane ogłoszenie nie zwiększa liczby warstw. LTP razem z warstwą jest odrzucane. Stereo warstw nie ma.
- FEC epConfig 2/3 nie jest nakładane. Wywołujący podaje bajty klas już po odzyskaniu.
- Publiczne kontenery odtwarzają epConfig 0 jako jedną jednostkę dostępu. Profil to „ER TwinVQ”. Wewnętrzny nagłówek ma obiekt 104 i znacznik zapełnienia bufora 0x19 (bajt `0x64`; dolne dwa bity to `raw_blocks` i zostają zerem). ASC bez rozszerzenia, bez zależności od kodera bazowego, mono albo stereo. MP4, LOAS/LATM, MPEG-TS, Matroska (`A_AAC`) i FLV (tag AAC, SoundFormat 10) idą tą samą ścieżką co AOT 7 i wołają `sauti_aac_twinvq_set_er`. To trasa zgodności, nie osobne mapowanie TwinVQ w Matrosce ani FLV.
- epConfig 1 jest publiczny jako MP4 z dokładnie dwoma ścieżkami `mp4a`, także pofragmentowane. Ścieżka bez `tref/dpnd` to klasa przed wektorami kształtu, ścieżka zależna to klasa kształtu. Obie mają to samo ASC, tyle samo próbek w `moov` (zero też jest zgodne) i brak listy edycji. Plik z `mvex` jest przyjmowany, gdy obie ścieżki mają `trex`; każdy `moof` dopisuje próbki do obu indeksów, a na końcu liczby próbek muszą być równe. Silnik składa je w jeden bufor: dwie długości big-endian i bajty klas. Pasmo bierze się z długości scalonej ramki, nie z długości jednej klasy. Wejście nieprzewijalne wymaga `moov` przed danymi i obu klas każdej jednostki przed klasami następnej jednostki. Klasy mogą leżeć fizycznie w kolejności 0/1 albo 1/0, również naprzemiennie między fragmentami; silnik zachowuje kolejność kodeka 0/1 w istniejącym buforze ramki, bez dodatkowej alokacji. Każda klasa musi mieścić się w całości w danych jednego `mdat`; klasy mogą znajdować się w osobnych `mdat`, także rozdzielonych pudełkami `free`. Odczyt wznawia się po `E_WOULD_BLOCK`; otwarcie nadal wymaga dostępnego segmentu inicjalizacyjnego. Układ wymagający cofania wejścia jest odrzucany. LATM, MPEG-TS, Matroska i FLV epConfig 1 odrzucają. Warstwy i FEC 2/3 zostają na parserze metadanych i dekoderze wewnętrznym. `sauti_aac_asc_info` nadal zwraca 0 dla epConfig 1, więc Matroska i FLV nie biorą jednej klasy za całą ramkę.

## Odbiór

Z katalogu repozytorium:

```sh
make test-aac-er-twinvq
make test-aac-twinvq
git diff --check
```

`test-aac-er-twinvq` nie potrzebuje plików spoza repozytorium. Przepisuje siedem fixture AOT 7 (`tests/data/twinvq/`) na kolejność AOT 21 i porównuje PCM z zapisaną referencją s16, próg 0,502 kroku. To samo dla dwóch klas. Sprawdza też odmowę krótkiej jednostki, odmowę warstwy stereo i krótkiej warstwy oraz ogłoszenie jednej warstwy mono. Dla epConfig 0 buduje w pamięci MP4, jeden AudioSyncStream LOAS, MPEG-TS 188 B, Matroskę z jednym SimpleBlock na jednostkę (bez lacingu) i FLV z nagłówkiem AAC oraz surowymi tagami. Odtwarza je przez `maktabasauti_io_from_memory` i sprawdza profil „ER TwinVQ”, nazwę kontenera, częstotliwość, kanały, liczbę próbek, PCM, EOF i seek. Odrzuca rozszerzenie, zależność od kodera bazowego i trzy kanały w `sauti_aac_asc_info`, a na pierwszym fixture także stary CodecID Matroski, pusty lace, FLV i Matroskę z epConfig 1. Osobno składa te same dwie klasy w dwuścieżkowe MP4 i odtwarza je tym samym progiem, raz jako jeden `mdat` i raz jako plik pofragmentowany: puste tablice próbek, `mvex`/`trex` na obu ścieżkach i dwa `moof`, gdy jednostek jest więcej niż jedna. Na pierwszym fixture odrzuca jedną ścieżkę epConfig 1, brak `dpnd`, `dpnd` na nieznany identyfikator, zależność na obu ścieżkach, różną liczbę próbek oraz fragment, który gubi klasę kształtu.

## Wynik

136 ramek w jednym buforze i 136 ramek w dwóch klasach. Największa różnica 0,5001 kroku 16-bit (m12k i m8k_960). Warstwa mono ogłasza się od 16 B; warstwa o złej długości nie zmienia stanu bazy. Publiczny epConfig 0: te same siedem fixture w MP4, LOAS, MPEG-TS, Matrosce i FLV, profil „ER TwinVQ”, próg 0,502 kroku. Publiczny epConfig 1: te same fixture jako przeszukiwalne MP4 z dwoma ścieżkami, w jednym `mdat` i w pliku pofragmentowanym, ten sam profil i próg, z seekiem. Test wejścia nieprzewijalnego obejmuje po jednej jednostce na fragment w kolejności klas 0/1, 1/0 i naprzemiennej. Dwie nowe kolejności dają 272 dodatkowe jednostki PCM; odczyty są ograniczone do 1 bajtu (1/0) albo 7 bajtów (naprzemiennie), z `E_WOULD_BLOCK` co siódme wywołanie po otwarciu. Ucięcie każdej z fizycznych klas daje `E_TRUNCATED` z poprawnym prefiksem PCM, a oba układy grupujące wiele jednostek według ścieżki są odrzucane na wejściu nieprzewijalnym. Dodatkowe 272 jednostki sprawdzają oba porządki klas w osobnych `mdat`, z `free` pomiędzy nimi, krótkimi odczytami i `E_WOULD_BLOCK`. Osiem przypadków zmienia wyłącznie metadane pudełek ostatniej jednostki: zamienia `mdat` na `free` albo skraca deklarowany koniec o jeden bajt, dla obu klas w obu porządkach. Wymagany wynik to `E_CORRUPT_DATA`, pełny poprawny prefiks wcześniejszych jednostek i powtórzenie błędu bez PCM przy kolejnym odczycie. ASan/UBSan i wykrywanie wycieków bez zgłoszeń. Regresja AOT 7 (siedem fixture, 15000 jednostek losowych, alokator, LOAS/LATM, MPEG-TS) PASS; profil zostaje „TwinVQ”.

## Wiele jednostek w jednym fragmencie (2026-12-07)

Indeksy epConfig 1 sprawdzają teraz cały `tfhd` i każdy `trun` swojej
ścieżki przed przyjęciem fragmentu: długości pól i tablic, wersje/flagi,
rozmiary klas oraz arytmetykę podstawy, przesunięcia ze znakiem i końca
próbki. Przy błędzie cofana jest liczba dopisanych próbek, również gdy
poprzednie przebiegi fragmentu były poprawne. Wcześniejsza lista próbek
pozostaje dostępna, a poprawny fragment można ponowić. Zmiana dotyczy
indeksów ER TwinVQ epConfig 1; inne profile zachowują dotychczasową ścieżkę.
Nie dodaje walidacji zegara `tfdt` ani zgodności czasu obu ścieżek.

Generator testowy układa wiele jednostek w jednym `moof`, po jednym
`trun` na klasę i jednostkę, a dane przeplata według jednostek w `mdat`.
Sprawdza cały utwór w jednym fragmencie oraz fragmenty do pięciu jednostek
z naprzemienną kolejnością klas wewnątrz fragmentu. Siedem fixture daje
272 kolejne jednostki PCM z krótkimi odczytami i `E_WOULD_BLOCK`.
Osobny test obu indeksów dopisuje poprawny fragment, odrzuca po dziewięć
mutacji, sprawdza zachowanie wcześniejszego wpisu i liczby próbek, po czym
ponawia poprawny fragment. Obejmuje brakujące pola, rozmiary, flagi,
wersję, ujemne przesunięcie poza początek oraz ucięcia struktury pudełek.

## Ograniczenia

Przepisanie fixture AOT 7 dowodzi kolejności pól i ścieżki syntezy bazy. Nie jest to odtworzenie strumieni zgodności `er_tv01` / `er_tv02`: tych plików nie ma w repozytorium. Widmo warstwy rozszerzającej nie było porównane z niezależnym PCM. Ramka z LTP i warstwą jest odrzucana, nie dekodowana. Publicznie otwarty jest epConfig 0, jeden bufor, w MP4, LOAS/LATM, MPEG-TS, Matrosce i FLV, oraz epConfig 1 jako MP4 z dwoma ścieżkami, w tym plik pofragmentowany (`mvex`, `trex`, `moof`) i wejście nieprzewijalne z opisanym wyżej układem jednostek. Sprawdzony układ Matroski to jeden SimpleBlock na jednostkę, bez lacingu, BlockGroup i rozmiaru nieznanego. FLV ma nagłówek sekwencji i surowe tagi; tryb `aac.flv.timestamps=strict` nie był w tym teście. LATM, MPEG-TS, Matroska i FLV nie niosą dwóch klas. MP4 na żywo nie buforuje całego strumienia, więc nie obsługuje układów wymagających powrotu do wcześniejszych danych. Warstwy i FEC 2/3 zostają wewnętrzne.
