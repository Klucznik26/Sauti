# TwinVQ AOT 7 — fMP4 i zgodność kontenerowa MKV/FLV

Data: 2026-12-06. Gałąź feature/twinvq-memory, pakiet 3.
**Status: PASS na Fedorze, po poprawce testu 5f86fc3. Sesja odbioru 3/3 zaliczona.**

## 1. Fragmentowany MP4

- Istniejący indeks ISO BMFF i silnik 103/0x17 obsługują AOT 7 bez dodatkowej ścieżki dekodowania.
- Parser ASC w ISO BMFF normalizuje jawnie zapisane standardowe częstotliwości do indeksów; odrzuca zastrzeżone indeksy, kanały inne niż 1/2, zależność od kodera bazowego oraz extensionFlag. Zakres zgodny z dotychczasowym bazowym LATM; nie jest to pełna obsługa rozszerzeń ASC.
- Niezależny generator testowy Python tworzy init segment z pustymi tablicami próbek, mvex/trex, moof/traf/tfhd/tfdt/trun oraz mdat. Grupy 1/4/7 AU, rozmiary w trun, tfhd albo trex, ciągłe znaczniki czasu, konfiguracja z częstotliwością indeksowaną lub jawną.
- Plan odbioru: 84 poprawne przypadki (7 fixture × 2 ASC × 3 warianty fragmentu × 2 rodzaje wejścia) i 28 odmów ASC.

## 2. Matroska — zgodność techniczna, nie nowe mapowanie standardu

Oficjalne mapowanie A_AAC opisuje ramki AAC i AudioSpecificConfig, nie osobny profil TwinVQ:
https://www.matroska.org/technical/codec_specs.html#a-aac

Sauti już przekazywało ASC AOT 7 do wspólnego silnika przez A_AAC. Zachowujemy tę zgodność; nie deklarujemy oficjalnego mapowania TwinVQ, nie wymyślamy CodecID i nie rozszerzamy WebM. Stare identyfikatory profili AAC z ASC AOT 7 są teraz odrzucane. Pusta ramka w lacingu TwinVQ nie może zniknąć bez błędu. Wielkość lacingu EBML jest sprawdzana względem bloku przed kolejną różnicą długości, co ogranicza również ryzyko przepełnienia.
- Plan odbioru: 56 poprawnych przypadków (7 fixture × 4 rodzaje lacingu × SimpleBlock/BlockGroup), rozmiary znane i nieznane, ASC indeksowane i jawne; 28 odmów (stary CodecID, ContentEncodings, pusta ramka, nieobsługiwane ASC).

## 3. FLV — zgodność techniczna

Adobe Flash Video File Format 10.1, E.4.2.1–2: SoundFormat=10, nagłówki AAC i dane AAC; specyfikacja nie definiuje osobnego mapowania TwinVQ:
https://ossrs.io/lts/en-us/assets/files/flv_v10_1-5244d3059e5425eb03a15eb24537bd59.pdf

Zachowana dotychczasowa ścieżka przyjmująca AOT 7 w ASC tagów AAC. Nie twierdzimy, że pliki te są zgodnymi ze standardem strumieniami TwinVQ w FLV. Testy powtarzanych nagłówków, timestampów od zera i blisko zawinięcia uint32, trybu domyślnego i strict, luki tolerowanej tylko w trybie domyślnym, odrzucenia zmienionej ASC, błędnego PreviousTagSize, ucięcia i nieobsługiwanej flagi.
- Plan odbioru: 63 poprawne przypadki, 35 odmów.

## Odbiór pakietu 3

```sh
git pull --ff-only
make test-aac-twinvq
make test-twinvq-containers
make test-aac-containers
make test-aac-latm
make test-bsac-latm
make test-maktabasauti-aac-stream
make test-aac-er-twinvq-config
git diff --check main...HEAD
```

Generator scripts/test_twinvq_containers.py nie wymaga zewnętrznych próbek ani ffmpeg. Przygotowuje 294 przypadki (203 poprawne + 91 odmów nieprawidłowych lub nieobsługiwanych konfiguracji/transportów). C probe używa zapisanej referencji ISO PCM s16 (tolerancja 0,502 kroku), sprawdza skończoność PCM, metadane, EOF, seek w kilku pozycjach i reset, odmowę seek/reset na wejściu live fMP4, krótkie odczyty, własność alokacji. Próby live mają krótkie odczyty i opcjonalne chwilowe blokowanie po open; nie gwarantują wystąpienia WOULD_BLOCK przy krótkich plikach.

## Ograniczenia

Nie jest to kompletna obsługa wszystkich wariantów fMP4 (np. edycje czasowe, nietypowe flagi fragmentów, wiele ścieżek, błędne tablice i chronione strumienie nie są przedmiotem tego pakietu). MKV/FLV są nadal indeksowane/buforowane w pamięci, nie streaming live. Wektory zawierają istniejące AU, ale kontenery są generowane w testach; brak niezależnie pozyskanych plików TwinVQ w tych kontenerach. Nie zmieniano rdzenia dekodowania, BSAC/EP ani ER TwinVQ. Przed scaleniem konieczny rzeczywisty wynik wszystkich testów i kontrola diff. To będzie trzecia sesja odbioru od poprzedniego scalenia.

## Wynik odbioru (2026-12-06)

Na Fedorze 60fa395: dotychczasowe TwinVQ, AAC containers, AAC LATM, BSAC LATM, AAC streaming i ER TwinVQ ASC PASS; nowy test kontenerowy zatrzymał się na błędnym oczekiwanym indeksie częstotliwości. Poprawka 5f86fc3 uzupełniła brakujące 22050 Hz wyłącznie w teście. Po ponownej kompilacji: fMP4 84+28, Matroska 56+28, FLV 63+35, razem 294 przypadki PASS; ASan/UBSan i wykrywanie wycieków bez zgłoszonych błędów, git diff --check main...HEAD bez komunikatów. Źródło: logi terminala użytkownika. Nie zmieniano kodu produkcyjnego po pierwszej sesji testowej pakietu 3. Kryteria odbioru tego pakietu spełnione, ograniczenia opisane powyżej nadal obowiązują.
