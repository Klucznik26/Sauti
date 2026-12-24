# MD1: odzyskanie kompletnego banku Artic_2

2026-12-21. Konwerter ASAP zapisuje moduł `Artic_2.md1`, lecz kończy się
kodem 1 bez D15. To nadal prawidłowo zachowany wynik starego korpusu.
Ponowna analiza źródłowego SAP wykazała, że bank jest kompletny: problemem
jest wymaganie kanonicznego końca segmentu w `ASAPWriter_WriteMptSamples`,
a nie brak bajtów próbek. Nie zmieniono ASAP ani dekodera Sauti.

## Dane i odtworzenie

Pierwszy segment SAP pod adresami A000–A702 jest identyczny z zapisanym
modułem MD1, wraz z nagłówkiem XEX. Drugi segment zajmuje 0FE0–30DF:
8448 bajtów. Jego tablica opisuje 12 kolejnych próbek od 1000 do 2FFF.
Wszystkie 8224 bajty nagłówka i opisanych próbek są obecne; pozostałe
224 bajty zachowano bez zmian. Nie dodano zer, nie skrócono próbek ani
nie zmieniono adresów lub zawartości.

Nowe narzędzie wymaga niezależnie rozpoznanego modułu i jawnego wariantu
banku; samo nie rozpoznaje kodeka ani wariantu D8/D15:

```sh
python3 tests/recover_atari8_mpt_bank.py SOURCE.sap CONVERTED.md1 NEW_DIRECTORY --bank d15
```

Sprawdza zgodność całego pierwszego segmentu z modułem, kompletność
nagłówków, brak nakładających się segmentów, adres banku, ciągłość tablicy
i obecność każdego bajtu wszystkich opisanych próbek. Zachowuje cały
segment banku, także końcowe bajty. Wyjściowy katalog musi być nowy.
Raport zawiera hashe źródeł i wyników oraz jawne `playback_accepted=false`:
sama ekstrakcja nie stanowi odbioru odtwarzania.

Jedenaście testów na własnych danych obejmuje poprawny niekanoniczny
koniec, końcowe bajty, wszystkie 16 próbek, każde ucięcie pliku, kompletny
segment ze zbyt krótkimi próbkami, błędny moduł, nakładanie segmentów,
dziury tablicy, wariant banku i zachowanie istniejących plików. Test jest
włączony do samodzielnej bramki MPT. Kod dekoderów i NASM nie zmienił się;
pełnych niezmienionych bramek audio nie powtarzano dla narzędzia Python.

## Osobny odbiór odzyskanej pary

Stałe narzędzie odtworzyło dokładnie ten sam bank co ręczna ekstrakcja:
SHA-256 `cf6e8018c8d5481117a63ea9dc5a43fcb8c827c8020b8b1b1935a3c6bab3582f`.
Źródłowe TIME wynosi 107880 ms; natywne metadane ASAP wskazują jedno
wejście i 107820 ms. Przyjęto dłuższe okno, z dotychczasowym zapasem
jednego wywołania. Publiczna sonda MD1 zakończyła się kodem **0**:

| Zakres | Wynik |
| --- | --- |
| PAL, 48 kHz, ważony NASM DAC | 5380 wywołań, 5179227 ramek publicznego PCM |
| Źródłowe pełne TIME | wymagane 5178240 ramek; zakres pokryty |
| Granica | jawny limit okna, nie naturalny STOP |
| Publiczne SDK | własność pamięci, zgodność PCM, reset i seek do końcówki |
| Wzorzec | oryginalny 6502 na CPU Sauti, bez niezależnej analogowej zgodności |

Nie zaliczono całego oryginalnego SAP ani jego własnego wrappera jako
niezależnego wzorca wykonania. To nowy przypadek MD1/D15, osobny od
wcześniejszych 177 wejść; dawnych raportów i kodu 1 konwertera nie zmieniono.

`Jogurt.sap` nadal jest odrzucony. Jego segment 8FE0–9DB5 ma tylko 3542
bajty, a tablica próbek wymaga danych do AFFF. Narzędzie wykrywa brak
bajtów i nie tworzy wyników; nie zastępuje braków dopełnianiem.

### Jogurt: które próbki naprawdę grają — 2026-12-24

Tablica banku opisuje pięć próbek: 9000–91FF, 9200–9AFF, 9B00–A3FF,
A400–ACFF i AD00–AFFF. Moduł leży pod A000–A562, więc dwie z nich
zachodzą na sam moduł. Każdy zakres zmieniono osobno i porównano
dwie minuty dźwięku z ASAP:

| Zmieniony zakres | Dźwięk |
| --- | --- |
| próbka 9000–91FF | zmienia się, próbka gra |
| próbki 9200–9AFF i 9B00–9DB5 | bez zmian, próbki nie grają |
| 9DB6–9FFF, AA00–AFFF (brak w pliku) | bez zmian |
| A563–A9FF (brak w pliku) | zmienia się na każdej stronie |

Utwór odtwarza więc także pamięć spoza pliku, zgodnie z położeniem
próbki A400–ACFF. W SAP są tam zera i dane modułu. Oryginalnych bajtów
nie da się odzyskać z tego pliku; potrzebny byłby program, z którego
utwór wyjęto. Wydzielenie pary MD1 z bankiem pozostaje odrzucone.

Nie jest to brak dekodera: sam `Jogurt.sap` gra w Sauti jako SAP typu D,
ze zgodnością widma z ASAP 0,988 (pierwsze 15 sekund).

Dowody lokalne: `build/md-missing-bank-diagnosis/`: `segment-inventory.json`,
`artic-pair.json`, `native-metadata.json`, `public-snapshot.json`,
`public.log`, `public-exit.json`, `permanent-recovery/report.json`,
`jogurt-negative.log` i `verified.json`. Muzyka, banki i kod referencji
pozostają poza Git. Cel pięciu rodzin jest nadal nieukończony.
