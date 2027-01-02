# FLAC w Sauti

Cel długoterminowy: własny dekoder według RFC 9639 w odtwarzaczu i MaktabaSauti.
Implementacja samodzielna, bez kopiowania kodu z innych projektów. Przy dystrybucji
freeware sprawdzić zależności i noty licencyjne. Preferować NASM x86-64 dla obliczeń
z przenośnym odpowiednikiem C i porównaniem wyników.

## Kryteria ukończenia

- [x] Pierwsze testy podramek i predykcji NASM/C (make test-flac-subframe).
- [x] Nagłówki, CRC-8/16, rekonstrukcja kanałów i pełne ramki z kontrolą zakresów.
- [x] Porównanie całkowitego PCM z niezależnym wzorcem dla pełnych plików.
- [x] Zastąpienie dr_flac w odtwarzaczu i MaktabaSauti, w tym w regułach budowania.
- [x] Odczyt przyrostowy, WOULD_BLOCK, nieznana długość, przewijanie i reset.
- [x] Testy uszkodzeń, obcięć, alokacji, sanitizerów oraz zgodności NASM/C.
- [x] Weryfikacja integracji odtwarzacza i aktualizacja dokumentacji zależności.

## Implementacja i weryfikacja

Źródłem opisu formatu jest [RFC 9639](https://www.rfc-editor.org/rfc/rfc9639.html).
Kod w `src/decoders/modern/flac` implementuje natywny strumień `fLaC`. Wariant
NASM dla System V AMD64 wykonuje predykcję stałą i LPC, CRC-8, CRC-16 oraz
rekonstrukcję stereo. Parser bitów i sterowanie przepływem są w C.
Implementacja przenośna znajduje się w `src/portable/sauti_flac_predict_portable.c`.

- `make test-flac-subframe test-flac-frame` sprawdza podramki, ucięcia, CRC,
  osiem plików względem FFmpeg i 319 generowanych kombinacji szerokości
  próbki 4–32 bity oraz układu kanałów. Wzorce generowane zawierają
  podramki verbatim. Test porównuje liczby całkowite przed konwersją do F32.
- `make test-maktabasauti-flac-stream` obejmuje odczyt, przewijanie, blokady,
  uszkodzenia i limit pamięci dla długiego źródła.
- Przewijanie (od 2027-01-02) szuka ramki połówkowo po numerach ramek albo próbek i
  sprawdza ją sumami CRC; wynik jest identyczny z dekodowaniem od początku. Strumień,
  którego numery nie zaczynają się od zera (wycięty z dłuższego), jest jak dotąd
  dekodowany od początku. `make test-flac-seek` sprawdza oba przypadki, zmienną długość
  bloku, uszkodzenia, blokady wejścia i ilość przeczytanych danych.
- `make PORTABLE=1 OBJDIR=build_portable test-flac-subframe test-flac-frame test-maktabasauti-flac-stream`
  powtarza testy z przenośnym rdzeniem.
- `make build/maktabasauti_cli` i `python3 -I tools/flac_sweep.py 70` porównują
  PCM biblioteki z danymi wejściowymi sprzed kompresji. Potrzebne są NumPy i FFmpeg.
- `make test-flac-player` używa wirtualnego urządzenia SDL dla mono i stereo.

## Wyniki weryfikacji

Oba warianty przeszły testy pełnych plików i 319 kombinacji syntetycznych.
W 70 plikach wygenerowanych dla MaktabaSauti nie wykryto rozbieżności PCM.
Test strumieniowy w obu wariantach przeszedł z ASan i UBSan dla kodu C,
również przy wymuszaniu błędów kolejnych alokacji. Źródło o nieznanej
długości dało 17 400 000 ramek PCM przy limicie 256 KiB na alokacje hosta.
LeakSanitizer był wyłączony w tym środowisku. Test kontrolował zwolnienie
pamięci licznikami hosta.

## Zakres dystrybucji

Obie ścieżki FLAC budują się z kodu Sauti. Archiwalny nagłówek
`third_party/dr_libs/dr_flac.h` i jego nota pozostają w drzewie źródeł.
FFmpeg w testach generuje dane i dostarcza niezależnego wzorca PCM.
Pozostałe formaty i opcje kompilacji odtwarzacza mają własne zależności.
Wersja freeware wymaga uwzględnienia licencji tych składników przy pakowaniu.

## Ograniczenia

Publiczne wyjście F32 może zaokrąglać najniższe bity 32-bitowych próbek.
Układ kanałów pochodzi z komentarza `WAVEFORMATEXTENSIBLE_CHANNEL_MASK`, a gdy go
nie ma lub jest błędny, ze standardowej kolejności FLAC. Maska z mniejszą liczbą
głośników niż kanałów daje układ nieokreślony. Pozostałe metadane są pomijane.
Oprócz CRC ramek porównywana jest suma MD5 całego nagrania: niezgodność daje
`E_CORRUPT_DATA` po ostatniej ramce. Przewinięcie wyłącza tę kontrolę do chwili
powrotu na początek, a plik bez sumy (same zera) nie jest sprawdzany.
Przewijanie strumieniowe wymaga znanej długości i dekoduje od początku.
Bufor skompresowanej ramki ma limit zależny od rozmiaru bloku.
