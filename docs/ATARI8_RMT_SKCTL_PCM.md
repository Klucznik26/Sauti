# RMT, faza początkowa POKEY i pomiar PCM

## Co sprawdzamy

Punktem odniesienia dla cyfrowego POKEY jest zewnętrzny C012294
z [manifestu źródeł](../tests/atari8_pokey_reference_sources.json).
Do obu modeli trafiają te same zapisy wykonane przez Sauti, w tej samej
kolejności i przy tym samym zegarze PAL 1 773 447 Hz. Sonda przechwytuje
je w miejscu wywołania funkcji zapisu. Sprawdza po każdym zegarze cztery
wyjścia, dwa zatrzaski filtrów i sumę cyfrową każdej kości. Osobne porównanie
z ASAP obejmuje wartości rejestrów po PLAY. C012294 nie rozstrzyga, czy
oryginalny program Atari wykonał zapis dokładnie w chwili wybranej przez Sauti.

Domyślny reset modeli daje różne fazy początkowe. W pierwszej sekundzie
Flatfish przy rozłożonych zapisach pierwszy różny bit głosu przypadł na
indeks zegara 27. Na lewym wyjściu cyfrowym pierwszy różny poziom wystąpił
przy indeksie 58. Przy sprawdzaniu PCM pierwsze przekroczenie limitu to
ramka 6, lewy kanał, wartości 0 i −8. Indeksy zaczynają się od zera.

W osobnej próbie oba modele dostają SKCTL=0 na 64 zegary, potem SKCTL=3.
Nie wpisujemy wartości do liczników fazy ani STIMER. Początek PCM i pierwsze
PLAY wypadają po tej sekwencji. SDK udostępnia ją przez
`rmt.pokey_init=skctl64`. Pominięcie opcji lub `native` zachowuje
dotychczasowe brzmienie. Jest to powtarzalny stan do porównań. Nie wiemy,
jak długo oryginalny komputer wykonywał program przed odtwarzaniem.

## Wzorzec PCM i granica błędu

`tests/rmt_reference_pcm.h` pobiera poziom DAC C012294 po zapisach,
przed krokiem zegara. Ujemny poziom wzorca przelicza na dodatnią
amplitudę pełnej skali 32 767. Nie szuka przesunięcia, wzmocnienia,
polaryzacji ani zegara na podstawie muzyki. Odtwarza specyfikację filtru
Sauti niezależnie od kodu produkcyjnego. Liczy pola prostokątów do
bezwzględnych granic 384 kHz, generuje współczynniki okna Kaisera
(β = 6,8) i funkcji sinc, wykonuje symetryczny splot 256 próbek w double
oraz odejmuje średnią wykładniczą dla 20 Hz. Wynik przy 48 kHz jest
zaokrąglany do najbliższego S16 z nasyceniem. Oba filtry startują z zerami.

Przed porównaniem utworów przyjęto limit **7 jednostek S16 na każdą
próbkę**. Dotyczy tylko tej pary modeli w opisanych warunkach.

1. Próba [65 536 rozkładów głośności](ATARI8_POKEY_DAC_WEIGHTS.md)
   daje dla `weighted_u16 * 32767 / 65535 + reference_s32` zakres
   od −1,495644 do 0,378806. Każdy stan bramek odpowiada jednej z tych
   czwórek, bo wyciszenie głosu odpowiada głośności zero. Przyjmujemy 1,496.
2. Uśrednianie pola nie powiększa błędu. Suma modułów współczynników
   FIR to 1,936052, poniżej 1,937. Dla filtru usuwającego DC suma
   modułów odpowiedzi impulsowej to 2α < 2, gdzie
   α = 48000 / (48000 + 40π). Razem daje to poniżej 5,796 jednostki.
3. Dla float bez szybkiej arytmetyki zmiennoprzecinkowej uwzględniamy
   zaokrąglenie poziomu i współczynnika, iloczyn, 16 składników w torze
   oraz cztery poziomy redukcji. Z zapasem 24 zaokrągleń oszacowanie
   `2 × 1,937 × 32767 × 24u / (1 − 24u)`, gdzie u = 2⁻²⁴, daje
   poniżej 0,182. Obliczenia double i dokładność zapisu współczynników
   mieszczą się w pozostałym zapasie. Końcowe dwie kwantyzacje S16
   wnoszą najwyżej 1. Nasycenie nie zwiększa odległości.
4. Próba syntetyczna wymusza błąd na drugim kanale. Wartość 7 przechodzi,
   8 powoduje odrzucenie. Odrzucane są też za wczesna i spóźniona ramka.
   Osobny test porównuje 96 000 ramek dla skoków, impulsów i sygnału
   pseudolosowego z obu implementacji.

Ten limit sprawdza model DAC i realizację zadanej filtracji. Nie wyznacza
tolerancji względem fizycznego toru analogowego Atari ani odrębnego
renderera ASAP.

## Porównanie dwóch harmonogramów z ASAP

Dla pięciu plików z `tests/rmt_v1_reported_cases.json` i 11 wejść
przy domyślnym resecie porównano 30 030 528 wspólnych ramek WAV.
Przy rozłożeniu zapisów wariant grupujący zegary dał identyczne
30 057 600 ramek jak wersja wykonująca pojedyncze zegary, aż do
granicy wybranej przez odtwarzacz. Inna liczba ramek wspólnych
wynika z odmiennych końców plików. Przy zapisie jednoczesnym nowy
odtwarzacz SDL z kodem NASM dla DAC, FIR i zegarów POKEY oraz wariant
przenośny zachowały wszystkie wcześniejsze próbki dla tych samych wejść.

| Miara względem ASAP, 13 kanałów | Jednocześnie | Rozłożone w czasie |
| --- | ---: | ---: |
| Korelacja próbek | −0,227…0,319 | −0,075…0,245 |
| Korelacja RMS 20 ms | 0,354…0,998 | 0,128…0,998 |
| Kosinus mocy STFT od 50 Hz | 0,540…0,994 | 0,820…0,993 |

W 8 kanałach wzrosła zgodność widm, w 6 korelacja próbek, a w 6
korelacja RMS. Dla całego lewego kanału Flatfish zgodność widma
wzrosła z 0,540 do 0,820 przy spadku korelacji RMS z 0,354 do 0,128.
Wyniki nie uzasadniają globalnej zmiany harmonogramu.

## Powtórzenie

Do skryptów przekazujemy raport wszystkich PLAY z opcjami `--stepper`
i `--skctl` oraz katalog wygenerowany przez `probe_rmt_player_pcm.py`.
Katalog modułów z pierwszej próby używa końcówki `.rmt`, a manifest
PCM używa `.sap.rmt`. Sprawdzana jest tożsamość zawartości przez SHA-256.
Pliki muzyki i programy odniesienia pozostają poza repozytorium.

```bash
make build/sauti_rmt_row.o build/sauti_pokey_dac.o
src=src/decoders/retro/atari8
common=("$src"/atari8_{rmt,rmt_voice,rmt_cycle,rmt_player,rmt_stream,pokey,pcm}.c)
cc -O3 -std=c99 -DSAUTI_RMT_ROW_EXTERNAL tests/render_atari8_rmt_pcm.c \
  "${common[@]}" "$src/atari8_core.c" build/sauti_rmt_row.o -lm -o build/rmt-render
python3 tests/probe_rmt_timed_pcm.py "$RMT_DIR" build/rmt-render "$PCM_DIR" build/rmt-timing.json
cc -O3 -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" -DSAUTI_RMT_ROW_EXTERNAL \
  -DSAUTI_POKEY_DAC_EXTERNAL tests/probe_atari8_rmt_pokey_reference.c \
  "$RMT_POKEY_REFERENCE_DIR/c012294.c" "${common[@]}" build/sauti_rmt_row.o \
  build/sauti_pokey_dac.o -lm -o build/rmt-compare
python3 tests/probe_rmt_digital_duration.py "$RMT_DIR" "$PLAY_REPORT" \
  build/rmt-compare build/rmt-compare.json --pcm
```
