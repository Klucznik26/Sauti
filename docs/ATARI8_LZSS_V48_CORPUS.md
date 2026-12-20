# LZSS POKEY — pełny odbiór sześciu wejść na v48

Stan: 2026-12-20. Zakończono porównanie opublikowanych rdzeni POKEY
v39 i v48: wszystkie 96 strumieni i 192 przebiegi hosta przeszły.
Nie zmieniono kodu dekodera ani ABI. Cały cel pięciu rodzin pozostaje otwarty.

## Korpus i adaptery

Odtworzono dokładnie sześć zachowanych wejść
`build/lzss-song-pcm/inputs.json`, sprawdzając hashe źródeł, surowych
zrzutów i ich postaci kanonicznej, zegar, wiersze oraz liczbę ramek.
Pięć źródeł SAP próbkowano przez przypięty `asapscan` raz na klatkę
wideo, przez zaokrąglone w górę deklarowane TIME. Ostatnie wejście jest
kompletnym, istniejącym SAP-R. Nie jest to ponowienie całego historycznego
zestawu ośmiu źródeł / 128 strumieni / 320 przebiegów adapterów.

| Źródło / podutwór | Zegar | Wiersze rejestrów | Ramki PCM na adapter, 8 kHz |
| --- | --- | ---: | ---: |
| Pharaohs Curse / 0 | NTSC | 256 | 34177 |
| Fruity Pete Ingame 4 / 0 | PAL | 135 | 21660 |
| Sky Computer Network / 0 | PAL | 145 | 23264 |
| Please Change This Title / 1 | PAL | 248 | 39790 |
| Bike / 1 | PAL | 192 | 30805 |
| test.sapr, cały plik | PAL | 7100 | 1139172 |

Każde wejście skompresowano niezależnym `lzss-sap`, rewizja
`64d3542163a52899c1f4d3a23185f3f5395b7e92`: presety 8/12/16 i układ
niestandardowy offset=10, length=6, minimum=3, w wersjach current/legacy,
z ogonem normal/exact. To 16 strumieni na źródło, łącznie 96.
Rdzeń NASM najpierw sprawdził dokładny rozpakowany strumień rejestrów.

Każdy preset przeszedł trzy adaptery SDK: niestandardowy, strumieniowy
i buforowany; profil niestandardowy przeszedł swój adapter. Łącznie to
240 przebiegów adapterów i 51554720 ramek na każdą wersję rdzenia.
Pełny PCM porównano próbka po próbce z nieskompresowanym SAP-R;
sprawdzono seek, reset, EOF i bilans alokacji. Sonda zachowała również
cały sprawdzony PCM jako S16LE. Ponowny odczyt potwierdził identyczność
bajtową v39/v48 i wszystkich 16 wariantów danego wejścia.

Przebieg O2 używał NASM, bez sanitizerów. Osobna, standardowa bramka
pięciu rodzin v48 wcześniej przeszła ASan/UBSan; jej wyniku nie
przypisuje się temu pełnemu korpusowi.

## Dodatkowe niezależne porównanie cyfrowe

Sześć pełnych kanonicznych zrzutów podano również do Sauti v48 i obcego
C012294, używając [kontrolowanego początku](ATARI8_POKEY_REAL_TRACES.md).
Na początku każdego wiersza zachowano kolejność SAP-R: AUDF 0/2/4/6,
AUDCTL 8, AUDC 1/3/5/7. Okres wiersza wynosi odpowiednio 262 lub 312
razy 114 zegarów; żaden wiersz nie został pominięty.

Wszystkie 72684 zapisy i 285787968 zegarów przeszły bez różnic surowych
wyjść, zatrzasków filtrów i poziomu cyfrowego. IRQEN pozostaje wyłączony,
więc porównanie IRQST nie dowodzi generacji aktywnych przerwań.
To osobny prototyp diagnostyczny O2 bez sanitizerów: kopia opublikowanej
sondy C ma jedynie zwiększony limit wejścia z 10 do 500 mln zegarów.
Zweryfikowano dokładnie tę różnicę źródła, pozostałe zamrożone pliki,
program, wszystkie wejścia znormalizowane i rzeczywiste pliki wynikowe.
Publiczna sonda zachowuje dotychczasowy limit.

## Granice wyniku i dowody

Kompresor upraszcza nieistotne bity AUDC; wzorcem jest zachowany
kanoniczny zrzut. Migawki raz na klatkę nie obejmują zmian wewnątrz niej
ani pierwotnego wykonania programu SAP. Wspólny renderer w porównaniu
SDK/SAP-R nie dowodzi niezależnego brzmienia. C012294 wzmacnia dowód
cyfrowy po wspólnym prefiksie, ale nie rozstrzyga rzeczywistego początku
sprzętu ani analogowego PCM. Profil i zegar LZSS nadal muszą być jawne;
niejednoznaczny ogon exact wymaga dokładnej liczby wierszy.

Dowody lokalne: `build/lzss-v48-real-audit/source-snapshot.json`,
`verified-inputs.json`, końcowy `report.json`, `verify-evidence.py`
i `verified-evidence.json`. Weryfikator odczytuje wszystkie 192 pliki
PCM, logi, skompresowane wejścia oraz hashe źródeł i programów.
Przebieg główny zakończył się kodem 0; nie skracano TIME ani danych.
Początkowy błąd przygotowania katalogu wystąpił przed testami i pozostaje
osobno w `preparation-initial-failure.json`.

Niezależna diagnoza: `build/pokey-real-clock-audit/lzss-sapr-full/`,
`source-snapshot.json`, `report.json`, `verified-evidence.json` oraz logi
sześciu wejść. Muzyka, obce źródła i PCM pozostają poza repozytorium.
