# CMC (Chaos Music Composer): opis formatu i odtwarzania

Stan: 2026-12-24. **Dekoder jest gotowy, opis stanu na końcu.** Opis powstał z analizy zachowania oryginalnego odtwarzacza „cmc player v 2.1” i 1755 utworów SAP `TYPE C`. Układ modułu sprawdzono na wszystkich. Zasady odtwarzania sprawdzono modelem napisanym z tego opisu: rejestry POKEY w kanałach słyszalnych zgadzają się z oryginalnym odtwarzaczem przez 1500 klatek (30 s) we **wszystkich 1668 utworach mono** ze standardowym odtwarzaczem. Na próbce 226 utworów porównanie trwało 14 000 klatek (4 min 40 s), też bez różnic. Stereo: 85 z 86 utworów, oba układy POKEY. Dwa wyjątki to `Lotus The Ultimate Challen` i `Prodigy`, opisane na końcu.

Zasady: żadnego kodu ASAP ani oryginalnego odtwarzacza w Sauti. ASAP i oryginał służą tylko jako zewnętrzny wzorzec wyniku. Tablice częstotliwości wymagają osobnego wpisu o pochodzeniu, zanim trafią do kodu.

## Układ modułu
Przesunięcia względem początku modułu. Adresy wzorców w pliku są bezwzględne.

| Przesunięcie | Długość | Zawartość |
|---|---|---|
| `$013` | 1 | tempo początkowe: liczba klatek na wiersz |
| `$014`, `$054` | 64 + 64 | młodsze i starsze bajty adresów wzorców; starszy `$FF` = wzorca nie ma |
| `$094` | 26 × 6 | instrumenty |
| `$130` | 26 × 8 | obwiednie głośności: 16 półbajtów, najpierw młodszy |
| `$200` | 3 × 85 | lista utworu: osobna kolumna dla każdego z trzech kanałów |
| od `$300` | | wzorce |

W kolekcji tempo ma wartości 1–12, najczęściej 6. Moduł ma od 768 do 8221 bajtów.

## Lista utworu
Wiersz to trzy bajty `a`, `b`, `c`. Gdy `a` jest mniejsze od `$80` albo równe `$FF`, są to numery wzorców; wartość od `$40` w górę oznacza kanał bez wzorca. `$FE` w dowolnej kolumnie to pusty wiersz: przejście do następnego.

| `a` | Działanie | Parametry |
|---|---|---|
| `$8x` | koniec | |
| `$9x` | skok do wiersza `b` | `b` od `$80`: koniec |
| `$Ax` | skok o `b` wierszy wstecz | jak wyżej |
| `$Bx` | skok o `b` wierszy naprzód | jak wyżej |
| `$Cx` | tempo `b` | jak wyżej |
| `$Dx` | powtórzenie następnych `b` wierszy, licznik `c` | `b` albo `c` od `$80`: koniec |
| `$Ex` | powrót na początek bieżącego utworu | |

Utwory w jednym module rozdziela bajt `$8F` albo `$EF` w pierwszej kolumnie. Polecenia wykonują się bez upływu czasu. Skok poza 85 wierszy albo powrót do wiersza, od którego zaczęło się przetwarzanie, kończy utwór.

## Wzorzec
Wzorzec ma 64 wiersze, a w odmianie na trzy (znanej jako CM3) 48. Tej liczby nie ma w module: wynika z odtwarzacza, a przy samym pliku z rozszerzenia. Każdy kanał czyta wzorzec niezależnie:

| Bajt | Znaczenie |
|---|---|
| `$00`–`$3F` | wybór instrumentu, bez upływu czasu |
| `$40`–`$7F` | nuta 0–63, zajmuje wiersz |
| `$80`–`$BF` | pauza: tyle wierszy, ile w sześciu młodszych bitach, poza bieżącym |
| `$C0`–`$FF` | koniec danych; kanał nie czyta dalej do końca wzorca |

Położenie we wzorcu ma 8 bitów. Po wyborze instrumentu czytanie trwa w tym samym wierszu tylko wtedy, gdy nowe położenie jest mniejsze od 128; dalej każdy wybór instrumentu kończy wiersz. Ma to znaczenie dla wzorców bez znacznika końca, które wybiegają poza moduł.

## Instrument (6 bajtów)
Numer może przekraczać 25. Przesunięcia liczone są w 8 bitach: `(6 × numer + bajt) mod 256` od `$094` i `(8 × numer) mod 256` od `$130`. Instrument 41 gra więc z obwiednią numer 9.

| Bajt | Bity | Znaczenie |
|---|---|---|
| 0 | 7–4 | dźwięk zastępczy: przesunięcie w półtonach; `$D`, `$E`, `$F` to stałe pozycje 48, 55, 62 tablicy |
| 0 | 1–0 | zniekształcenie dźwięku zastępczego: `$80`, `$A0`, `$20`, `$40` |
| 1 | 7–5 | zniekształcenie dźwięku podstawowego |
| 1 | 4, 3 | przesuwanie wysokości co klatkę: bit 4 dodaje 1, bit 3 odejmuje 1 |
| 1 | 2–0 | rodzaj instrumentu, niżej |
| 2 | 7–4 | przesunięcie pierwszej częstotliwości względem nuty, w półtonach |
| 2 | 3–0 | przesunięcie drugiej częstotliwości względem **pierwszej**; gdy obie wychodzą równe, druga jest zmniejszana o 1 (nie dla rodzaju 5) |
| 3 | | co ile klatek głośność maleje o 1 po zakończeniu obwiedni; 0 = nie maleje |
| 4, 5 | | maska 16 kroków obwiedni, od najstarszego bitu: w których krokach gra dźwięk zastępczy |

| Rodzaj | Działanie |
|---|---|
| 0, 2 | jedna częstotliwość |
| 1 | przełączanie między dwiema: co klatkę, a gdy obie nuty są równe, co cztery klatki |
| 3 | druga tablica częstotliwości (bas) |
| 4 | czwarty kanał POKEY gra drugą częstotliwość |
| 5, 6 | `AUDCTL` = `$02`, zamienione dwa pierwsze kanały; czwarty kanał ma drugą częstotliwość zmniejszoną o 1, a słychać go tylko w rodzaju 6 |
| 7 | częstotliwość 16-bitowa z pary kanałów 3 i 4; `AUDCTL` = `$28` |

O `AUDCTL` i przypisaniu kanałów decyduje instrument pierwszego kanału. Gdy w danym kroku pierwszy kanał gra dźwięk zastępczy, `AUDCTL` = 0 i obowiązuje zwykłe przypisanie. Zanim pierwszy kanał zagra pierwszą nutę, obowiązuje rodzaj 0. Oryginał w pliku SAP bierze wtedy wartość, która została w jego zmiennych przy zapisie pliku (przesunięcie `$02E` odtwarzacza); w 19 utworach zmienia to początek. Sam moduł tej wartości nie zawiera.

### Przypisanie kanałów POKEY
Liczby to kanały utworu 1–3; „4” oznacza dodatkowy głos pierwszego kanału. Kanał w nawiasie dostaje częstotliwość, ale głośność 0.

| Rodzaj instrumentu pierwszego kanału | POKEY 1 | 2 | 3 | 4 |
|---|---|---|---|---|
| 0–3 albo dźwięk zastępczy | 1 | 2 | 3 | (4) |
| 4 | 1 | 2 | 3 | 4 |
| 5 | 2 | 1 | 3 | (4) |
| 6 | 2 | 1 | 3 | 4 |
| 7 | 2 | 3 | (1) | 4 |

## Odmiana stereo
Jeden wiersz listy ma sześć kolumn: trzy lewe jak wyżej (`$200`, `$255`, `$2AA`) i trzy prawe (`$300`, `$355`, `$3AA`). Wzorce zaczynają się od `$400`; reszta układu bez zmian. Polecenia stoją tylko w pierwszej kolumnie lewej, a `$FE` w dowolnej z sześciu oznacza pusty wiersz. Tempo i wiersz są wspólne. Każda strona ma własny układ POKEY, a o jego `AUDCTL` i przypisaniu kanałów decyduje pierwszy kanał tej strony.

Odtwarzacz stereo i jeden odtwarzacz mono („Prodigy”) znają dodatkowe polecenia. Bit 3 rozstrzyga: `$x8`–`$xF` to polecenia z tabeli wyżej, `$x0`–`$x7` to polecenia dodatkowe:

| `a` | Działanie | Parametry |
|---|---|---|
| `$80`–`$87` | głośność stron: lewa `b`, prawa `c`, po cztery młodsze bity | `c` od `$80`: prawa jak lewa; `b` od `$80`: bez zmian |
| `$90`–`$97` | pauza `b` klatek i `c` razy 50 klatek; instrumenty grają dalej | `c` od `$80` liczy się jak 0; `b` od `$80`: bez pauzy |
| `$A0`–`$A7` | bit 0 `b`: instrumenty liczone dwa razy na klatkę, słychać drugi wynik | `b` od `$80`: bez zmian |

Głośność strony 15 niczego nie zmienia, 0 wycisza. Dla głośności strony `a` i kanału `v` wynik to `v × a / 15` zaokrąglone do najbliższej, poza ośmioma miejscami tablicy oryginału: (3,3)=0, (4,5)=2, (12,8)=7, (12,9)=8, (12,10)=9, (12,13)=11, (13,4)=4, (13,5)=5. Wynik zastępuje głośność kanału, więc dalsze opadanie liczy się od wartości stłumionej.

## Klatka
1. Na początku wiersza każdy kanał bez trwającej pauzy czyta wzorzec. Nuta zeruje obwiednię i ładuje instrument.
2. Obwiednia daje głośność przez pierwsze 15 kroków, potem działa opadanie z bajtu 3.
3. Wyznaczana jest częstotliwość, ewentualnie dźwięk zastępczy, na końcu przesunięcie wysokości.
4. Zapis czterech par `AUDF`/`AUDC` i `AUDCTL`. Kanał 4 bierze głośność i zniekształcenie z pierwszego.
5. Po tylu klatkach, ile wynosi tempo, następny wiersz; po 64 (albo 48) wierszach następny wiersz listy.

## Do sprawdzenia przy pisaniu dekodera
- odmiany odtwarzacza w kolekcji (dwie główne to 1347 z 1755 utworów; różnią się położeniem tablic); odmiana na trzy: 9 utworów, rozpoznawalna w kodzie po `CPX #$30` albo dopisanym zerowaniu licznika przy 48;
- 21 bajtów końca danych innych niż `$FF` oraz 378 adresów wzorców poza modułem (utwory wielokrotne albo resztki danych);
- utwory odtwarzane dwa razy na klatkę (`FASTPLAY 156`);
- `Lotus The Ultimate Challen`: odtwarzacz z prywatnym dodatkiem autora; gdy wszystkie sześć kanałów zacznie w jednym wierszu tę samą nutę tym samym instrumentem, utwór przechodzi do następnego wiersza listy. Sam moduł tego nie zdradza, więc dekoder tego nie obsłuży;
- `Prodigy`: odtwarzacz mono z poleceniami dodatkowymi, jedyny taki w kolekcji. Obsłużony 2026-12-24: moduł zdradza go bajtem polecenia z wyzerowanym bitem 3, którego nie ma w żadnym z pozostałych modułów mono; rejestry zgodne z oryginalnym odtwarzaczem przez 9000 klatek, czyli cały utwór z pętlą.

## Tablice częstotliwości: pochodzenie

`atari8_cmc_pitch.c` podaje wartości rejestrów, które oryginalne odtwarzacze
wpisują dla każdej nuty. Odczytano je z odtwarzaczy zapisanych w plikach SAP
i sprawdzono na 1754 plikach; nie pochodzą z ASAP. Tablice trzeba znać, bo
strojono je ręcznie:

- zwykła: strój równomierny z trzema odstępstwami w 48 pozycjach, dalej 15…0;
- basowa: pierwsza połowa to dzielniki podzielne przez 3, druga niepodzielne
  ani przez 3, ani przez 5; od tego zależy barwa szumu;
- 16-bitowa: strój równomierny z odstępstwami do około 20 centów.

W pamięci odtwarzacza tablice leżą jedna za drugą co 65 bajtów. Wysokie nuty
około stu utworów czytają dalej, w następną tablicę, i dekoder to odtwarza.
W 58 plikach występuje inna tablica basowa (odmiana CMR).

## Długość i liczba utworów

Utwór zaczyna się w wierszu 0 oraz po każdym `$8F` i `$EF`, jeśli stamtąd
lista prowadzi do wzorców. Pętla to powrót do wiersza z tym samym stanem
sterowania. Po poleceniu stop dźwięki wygasają i ten czas należy do utworu.

Porównanie z ASAP na 1474 gołych modułach: liczba utworów zgodna w 1463;
pozostałe 11 różni się tylko pustymi utworami, które ASAP podaje z czasem 0.
Kilkanaście pętli ma inną długość. W 8 z 9 sprawdzonych rejestry
oryginalnego odtwarzacza powtarzają się dokładnie po naszej pętli przez 3000
klatek; w dziewiątym jest 178 klatek różnicy.

## Stan dekodera

Kodek `atari-cmc-experimental` gra pliki CMC, CM3, CMS, CMR i DMC. Rejestry
POKEY są zgodne z oryginalnym odtwarzaczem w 1751 z 1755 plików SAP typu C
przez 3000 klatek z tablicami wbudowanymi. Wyjątki: Lotus (prywatny dodatek
odtwarzacza) i trzy utwory, które czytają
pamięć za tablicami.
Jądra głosu, nuty, wiersza i miksowania są w asemblerze x86-64, z wersją
przenośną w C i testem różnicowym.

Opcje: `cmc.variant` (`auto`, `cmc`, `cm3`, `cms`, `cmr`, `dmc`),
`cmc.subsong`, `cmc.loops`, `cmc.clock`, `cmc.fastplay` (linie między
wywołaniami), `cmc.seek_limit_seconds`, `sample_rate`, `loop`. Z samych danych
rozpoznawane jest tylko stereo.

Plik otwierany po nazwie nie potrzebuje opcji: kodeki `cmc`, `cm3`, `cms`,
`cmr` i `dmc` biorą odmianę z rozszerzenia, a `.cmc` sprawdza jeszcze, czy dane
nie są stereo. `cmc.variant` ma pierwszeństwo przed rozszerzeniem. Rozpoznają
też moduły, w których autor wpisał własny tekst w miejsce tytułu edytora
(72 z 1474 w zbiorze); bez rozszerzenia takich plików nie da się rozpoznać.
Otwierają się wszystkie 1474 moduły. Prodigy (`0998`) gra tu poprawnie, choć
ASAP podaje jego modułowi czas 0, bo nie zna poleceń dodatkowych w mono.

## Chwile zapisu rejestrów (2026-12-24)

Oryginalny odtwarzacz najpierw liczy, a potem zapisuje rejestry POKEY zawsze
w kolejności 6, 7, 4, 5, 2, 3, 0, 1, 8 i w prawie stałych odstępach (mono:
296 cykli od pierwszego do ostatniego, stereo: 695). Zmierzono to na emulowanym
procesorze w co trzecim utworze: 167100 klatek mono bez wyjątku i 8400 klatek
stereo. Dekoder odtwarza tę kolejność i odstępy, także drugi przebieg przy
podwójnej prędkości instrumentów.

Ma to znaczenie dla brzmienia, bo względna faza kanałów zależy od chwili
zapisu. Porównanie modułu z tym samym utworem SAP, granym przez emulację
procesora w tej samej bibliotece (253 utwory po 10 sekund):

| | zapis jednoczesny | oryginalne chwile |
| --- | ---: | ---: |
| mediana korelacji widma | 0,9719 | 0,9742 |
| 5% najgorszych poniżej | 0,8846 | 0,8920 |
| „Flum”: stosunek głośności | 3,888 | 1,002 |
| „D03”: korelacja widma | 0,770 | 0,967 |

Otwarte: początek serii zapisów przesuwa się z klatki na klatkę o kilkaset
cykli (około 0,2 ms), zależnie od ilości obliczeń; dekoder przyjmuje go za stały.
Najsłabsze widma dają utwory z szumem, którego przebieg zależy od tej chwili.
