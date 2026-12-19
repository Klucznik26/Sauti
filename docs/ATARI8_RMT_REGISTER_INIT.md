# RMT — jawny INIT wzorca i jednoczesne rozłączenie pary POKEY

Stan: 2026-12-19. Odbiór dotyczy cyfrowego POKEY przy rzeczywistych
zapisach natywnego RMT. Naprawia konkretną zmianę routingu liczników,
nie kończy celu pięciu rodzin ani niezależnego odbioru analogowego PCM.

## Dlaczego zmieniono diagnostykę

Oryginalny `6502/rmt.asx` ASAP inicjalizuje instrumenty i wycisza POKEY,
ale jego `rmt_silence` nie resetuje generatorów przez STIMER. Samo
dopasowanie fazy do oryginalnego ASAP nie uzasadnia zmiany defaultu Sauti.
Poprzedni test cyfrowy miał ręczne `--align`, ustawiające dwa pola faz.
Ta opcja pozostaje historycznym narzędziem; nie użyto jej w nowym odbiorze.

`probe_atari8_rmt_pokey_reference --settled-init` wykonuje w obu modelach
wyłącznie zapisy i zegary: SKCTL=0, 64 zegary, SKCTL=3, STIMER, 4 zegary.
Sauti używa istniejącego modelu STIMER z opóźnieniem. To jawny początek
diagnostyczny, nie rzeczywisty INIT playera, fizyczny power-up ani nowy
domyślny profil SDK. Nie importuje faz, liczników lub zatrzasków z referencji.

Sonda przechwytuje rzeczywiste zapisy produkcyjnego playera i podaje je
niezależnemu C012294 w tym samym zegarze. Po każdym zegarze porównuje
cztery surowe przerzutniki, oba zatrzaski filtrów i ważony poziom cyfrowy
0–60. Obejmuje mono/stereo, oba natywne harmonogramy zapisów i jawny
`--start-line=N`. To niezależny model chipa na wspólnych wejściach,
nie niezależne obliczenie sekwencji/instrumentów przez oryginalny player.

## Ujawniony błąd i poprawka

W Fruity Pete Game Over pierwsza różnica pojawiała się dopiero po
1778524 zegarach. Po 1778493 zegarach RMT zmieniło AUDCTL $28→$00:
rozłączyło parę 3/4 i wyłączyło szybki zegar w jednym zapisie. Przed
zmianą liczniki Sauti wynosiły 183/954; faza wolnego dzielnika wskazywała
impuls już w propagacji. Stara ścieżka przeładowywała nowe niezależne
liczniki z bieżących AUDF zamiast zachować pozostały czas.

Nowa ścieżka rozdziela niekońcowy licznik pary na dwa wolne odliczania
także w tym oknie. Stary impuls należy do poprzedniego routingu, więc
nie może zmniejszyć żadnego z nowych liczników drugi raz. Wykorzystano
istniejące `borrow_skip_slow`. Jednoczesna zmiana samego wolnego dzielnika
pozostaje na wcześniejszej ścieżce; nie rozszerzono poprawki na terminalne
borrows lub inne niejednoznaczne stany. Nie ma warunków od nazwy utworu.

Brak nowych pól, alokacji, struktur ABI lub zmiany inicjalizacji SDK.
To logika propagacji zdarzeń, bez nowego jądra obliczeniowego NASM i bez
mechanicznej konwersji działającego C. Dotyczy wspólnego POKEY pięciu rodzin.

## Niezależne granice syntetyczne

Pełna macierz jednoczesnego fast-pair split/slow clock obejmuje obie pary,
oba wolne dzielniki, osiem dystorsji, sześć niskich AUDF, dwa wysokie
i 114 faz. Każdy z 43776 przypadków zachowuje cały prefiks i 1200 zegarów
po przełączeniu: razem 52531200 zegarów po zapisie na wersję rdzenia.

| Wynik | Przed | Po |
| --- | ---: | ---: |
| Niezgodny prefiks | 11478 | 11478 |
| Niezgodny przypadek łącznie | 13680 | 11726 |
| Całkowicie naprawione przypadki | — | 1954 |
| Nowe niezgodne przypadki / kategorie raw/filter/IRQ/level | — | 0 / 0 |

Macierz nadal **nie przechodzi `--strict`**. Pozostałe problemy prefiksu
i 248 dalszych niezgodności są zachowane, nie odfiltrowane z wyniku.
`--diagnostic` służy wyłącznie ich raportowaniu, nie oznacza zaliczenia.

Z naprawionych granic wybrano 231 profili regresji; odciski pochodzą
wyłącznie z C012294, a nie z nowego rdzenia. Obowiązkowy test sprawdza
je w PAL/NTSC: 462 przebiegi i 1045376 zegarów łącznie z prefiksami,
cztery wyjścia, oba filtry, cyfrowy poziom i wybrane bity IRQST.
Stary rdzeń kompiluje się i nie przechodzi pierwszego profilu.
Opcjonalna referencja sprawdza profile bez odcisków i odtwarza je przez
`--golden`; końcowe wygenerowanie z sanitizerami daje te same wartości.

## Rzeczywiste RMT i zakres dowodu

Macierz korzysta z poprzednio zweryfikowanej mapy INIT/TIME ASAP oraz
hashy 1534 obrazów. Dla 1533 dostępnych modułów sprawdza 1937 wejść,
każde w obu harmonogramach: 3874 okna do 5 s w PAL, skracane do TIME,
jeśli deklarowane okno jest krótsze. Połączony Dimos pozostaje osobnym
odrzuceniem ASAP. Nie użyto dodatkowego błędnego wpisu Koza w danych nazw.

Przed poprawką 3702 okna były zgodne, 172 niezgodne. Po poprawce wynik
wynosi 3850 zgodnych i 24 niezgodne: naprawiono 148 okien, bez nowych
niezgodnych przypadków. Zweryfikowano identyczne źródła, wejścia, parametry
i liczby zapisów w każdym z 3874 przebiegów, bez ponawiania tylko
wygodnych przypadków. Programy i źródła prototypu są zamrożone osobno;
wdrożony kod różni się od prototypu wyłącznie komentarzem i odstępami.
To porównania pinów cyfrowych, nie niezależny PCM wszystkich utworów.

Oddzielne A/B względem oryginalnego ASAP objęło po 5 s / 48 kHz czterech
utworów z domyślnym startem renderera i rozłożonymi zapisami. Sprawdzono
Fruity Pete Game Over, Ingame 1, My name is Andrea i Duck Tales The Moon.
PCM zmienił się w czterech z sześciu kanałów. Żaden wynik obwiedni nie
poprawił się o ponad 0,01, jeden pogorszył się o ponad 0,01; średnia zmiana
korelacji wyniosła −0,0013452. Nie dopasowywano przesunięcia ani polaryzacji.
Poprawkę uzasadnia zgodność cyfrowego modelu, nie wzrost tej oceny.
Nie zaliczono ogólnej poprawy brzmienia względem ASAP.

Pełne bramki RMT, SAP, LZSS POKEY, VGM POKEY i MPT z MD1/MD2
przeszły z ASan/UBSan/LeakSanitizerem; MPT osobno NASM/portable. Sam duży
korpus i szeroki sweep używają O2 bez sanitizerów. Nie powtarzano całych
historycznych TIME RMT ani 27 godzin SAP; nowa szeroka próba nie zastępuje
odbioru seek/reset, podutworów i końców przez publiczne SDK.

## Pozostałe rzeczywiste rozbieżności

Poniżej wszystkie 24 niezgodne okna z pełnego raportu po poprawce.
Numer podutworu jest zerowy, a default/timed oznaczają harmonogram
natywnego playera, nie zmianę domyślnego SDK. To lista do diagnozy,
bez przypisywania każdego wyniku jednemu, jeszcze nieustalonemu błędowi.

| Moduł | Podutwór | Harmonogram |
| --- | ---: | --- |
| Duck Tales The Moon | 0 | default |
| Pixel Kabum | 0 | default |
| Willy returns | 0 | timed |
| Giana Sisters x | 0 | default, timed |
| Perplexity | 5, 6 | default, timed dla obu |
| Cantaloopatari | 0 | default |
| Jest Sprawa | 0 | default, timed |
| Let Me See You Dance 2 | 1 | timed |
| NYD 2k17 Intro Hidden Part | 0 | timed |
| Quite a sad song | 0 | default |
| Yo Falcons | 0 | timed |
| Sadeness | 0 | timed |
| Something I See | 0 | default |
| Addicted | 0 | timed |
| Im sure | 0 | timed |
| Code Name Chips Challenge | 0 | default, timed |
| Brong | 0 | timed |
| Slob ur ass on mi shiti di | 0 | timed |

## Odtwarzanie i dowody

Źródło C012294 jest przypięte w `tests/atari8_pokey_reference_sources.json`.
Obcy kod i muzyka pozostają poza repozytorium. Nowe testy:

- `test_atari8_pokey_split_clock.c` — obowiązkowa samowystarczalna regresja;
- `probe_atari8_pokey_split_clock_reference.c` — `--regression`, `--golden`
  oraz pełne `--strict`/`--diagnostic`;
- `probe_atari8_rmt_register_init_corpus.py` — kompletna macierz z wejściami
  i TIME z wcześniejszego raportu oraz oba harmonogramy.

Skrypt korpusu wymaga wcześniejszego dowodu tożsamości modułów. Błędy
zapisu/parsowania wyników i niewykonane wejścia pozostają niezaliczone.
Kod wyjścia 1 zachowuje także niedostępny Dimos, nawet gdy część przebiegów
jest zgodna. `--settled-init` wyklucza ręczne `--align`; bez nowych opcji
sonda zachowuje wcześniejszy reset i dobór wejścia.

Lokalne artefakty: `build/rmt-register-init-audit/`, raporty `corpus/`
i `corpus-candidate/`, `before-source-snapshot.json`, `first-state.log`,
`candidate-fruity.log`, `corpus-comparison.json`,
`split-{before,candidate}.log`, `split-comparison.json`,
`split-goldens*.txt`, `split-selected-sanitized.log`, `pcm-ab.json`
oraz logi pełnych bramek. Poprzedni kod i wyniki nie są nadpisywane.
Cały cel pozostaje aktywny; szczególnie niezależny analogowy PCM,
pozostałe zmiany routingu, pełne okna i profile samplowanych modułów.

Manifest zakończonego etapu: `build/rmt-register-init-audit/accepted-evidence.json`,
SHA-256 `0e2ea417bfc3dc3f5539cac1d0b8282ca9f795cb3380c1c25940a89510d62990`.
Wiąże zamrożone programy, źródła, raporty i logi; oba szerokie raporty
korpusu zachowują kod wyjścia 1. Nie oznacza ukończenia całego celu.
