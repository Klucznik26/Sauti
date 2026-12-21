# SAP: IRQ po Init w NTSC i stereo

2026-12-21. Rozszerzenie [prób resetu i Init](ATARI8_SAP_RESET_CONTRACT.md)
na brakujące układy. Nie zmieniono dekodera, resetu, ABI ani jąder NASM.
Nowy sprawdzian korzysta z istniejącej sondy CPU/POKEY i przypiętego
C012294; nie dołącza kodu referencji do biblioteki Sauti.

## Własne programy i niezależny obserwator

Każdy SAP-D bez PLAYER zawiera rzeczywiste instrukcje gościa: SEI,
wyłączenie IRQ, SKCTL=0, oczekiwanie, SKCTL=3, konfigurację timerów,
STIMER i włączenie IRQ. Na końcu wykonuje pętlę JMP. Referencja dostaje
wyłącznie zapisy rejestrów i upływ czasu natywnej maszyny. Jej stan
i IRQ nie sterują CPU Sauti. Nie wstrzykuje się liczników ani faz.

Dłuższe Init wykorzystuje 37 istniejących programów: oryginalną sekwencję,
timery 1/2/4, zegary 28/114, AUDF 0/1/7/31 oraz obie połączone pary
z dolnym AUDF 0/1/7. W stereo przesunięcie adresów D200–D20F o 16
wybiera drugi POKEY; nie zmienia instrukcji ani wartości rejestrów.
Gdy grają oba układy, pełną konfigurację drugiego wykonuje się po pierwszym.
Nie zakłada się jednoczesnego Init ani STIMER obu układów.

| Zakres | Przypadki | Wynik |
| --- | ---: | --- |
| NTSC, podstawowy POKEY | 37 | zgodne IRQST, pin POKEY i wejście IRQ CPU |
| PAL/NTSC stereo, timery obu układów | 74 | zgodne obserwacje obu chipów; CPU otrzymuje IRQ podstawowego |
| PAL/NTSC stereo, timer wyłącznie drugiego układu | 74 | drugi POKEY zgłasza IRQ; podstawowy i wejście CPU pozostają nieaktywne |
| Wybrane krótkie Init: 0/1/2/4/8/15 NOP, PAL/NTSC, mono/stereo obu chipów | 24 | zgodne obserwacje przy oryginalnej konfiguracji timera 1 |

Razem **209 przypadków**, **2061926 granic instrukcji CPU** i
**2921246 obserwacji chipa**. Wszystkie przeszły. Porównanie każdego
aktywnego układu zaczyna się po jego własnym pierwszym STIMER+4.
Wymaga aktywnego timera, rzeczywistego IRQ w obu modelach i zgodnego
pierwszego obserwowanego zbocza. Status IRQST obejmuje trzy bity timerów.
Wejście CPU sprawdza się osobno; SEI nie ukrywa poziomu tego wejścia.

Zegary sprawdzane przez test to PAL 1773447 Hz i NTSC 1789773 Hz,
zgodnie z aktualnym modelem Sauti. Nie stroi się ich do wyniku wzorca.
Własne krótkie sekwencje nie dowodzą zgodności wszystkich krótkich Init
przy dowolnej wcześniejszej historii i każdym trybie POKEY.

## Kontrole i odtworzenie

Natywna sonda i C012294 są kompilacją C z ASan/UBSan, z wyłączonym LSan.
Użyto przypiętej sondy z poprzedniego etapu po sprawdzeniu identyczności
wszystkich jej źródeł z bieżącym kodem. Nie przypisano staremu programowi
nowej kompilacji. Początkowa macierz eksploracyjna i stały sprawdzian
zachowują identyczne programy oraz wyniki sondy.

Kontrola negatywna zmienia wyłącznie izolowaną kopię `atari8_core_irq`,
tak aby do CPU trafiało również IRQ drugiego chipa. Nowy sprawdzian
odrzuca ją kodem 1: **74 przypadki z timerem tylko drugiego POKEY**
wykazują błędne wejście IRQ CPU. Pozostałe 135 przypadków nie rozróżnia
tej mutacji; nie liczy się ich jako osobnych kontroli negatywnych.
Sprawdzono też odrzucanie zmienionego zegara, błędu CPU, braku aktywnego
IRQ oraz niepełnych lub błędnych obserwacji poszczególnych chipów.

```sh
ASAN_OPTIONS=detect_leaks=0 python3 tests/check_atari8_sap_init_layout_reference.py \
  /katalog/sap-irq-reference build/nowy-pomiar-init-layout
```

Sondę buduje się według [instrukcji chronologii IRQ](ATARI8_SAP_IRQ_CHRONOLOGY.md),
z `tests/atari8_pokey_reference_sources.json`. Nowy katalog jest wymagany;
programy, stdout, stderr, kody wyjścia i SHA-256 pozostają także po błędzie.
Sprawdzian przypina własny kod, generator i plik wykonywalny sondy.
Jest dołączony do opcjonalnej gałęzi `tests/run_atari8_sap_tests.sh`
z `RMT_POKEY_REFERENCE_DIR`, z nowym podkatalogiem na każde uruchomienie.
Sprawdzono składnię skryptu i dokładną nową ścieżkę wywołania: 209 prób
przeszło także przez nią. Pełnej niezmienionej bramki SAP nie powtarzano;
nowy sprawdzian nie zmienia działania istniejących wywołań sondy.

Pierwszy przebieg stałego sprawdzianu odrzucił NTSC przez błędnie wpisane
oczekiwane 1789790 Hz w samym sprawdzianie. Surowa sonda już wtedy
raportowała poprawne 1789773 Hz i zgodne IRQ. Zachowano ten wynik
w `permanent/`; poprawiono wyłącznie oczekiwaną stałą, bez zmiany modelu.

Dowody lokalne: `build/sap-init-layout-audit/`, `report.json`, `final/`,
`negative/`, `integration/`, `verified.json`, przypięcia źródeł i programów
oraz logi. Zewnętrzny wzorzec
i pliki wykonywalne pozostają poza Git.

Odbiór dotyczy jednej ramki własnych programów i obserwowanych granic IRQ
po Init. Nie dowodzi zimnego power-up, niezależnej realizacji całego CPU,
obsługi handlerów, serial, PCM ani zgodności dowolnych utworów SAP.
Pełny cel pięciu rodzin pozostaje otwarty.

Późniejsze [próby handlerów timerów](ATARI8_SAP_TIMER_HANDLERS.md)
obejmują 208 własnych programów z CLI, rzeczywistym wejściem IRQ,
ramką na stosie i RTI, a także PCM/seek/EOF oraz osobny oryginalny CPU
ASAP. Nie zastępują powyższej macierzy krótkiego Init.
