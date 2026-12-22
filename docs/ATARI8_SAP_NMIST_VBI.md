# SAP: pierwszy widoczny odczyt VBI w NMIST

Stan: 2026-12-22, baza `06b67158`, **pełna bramka SAP zaliczona**.
Zmiana dotyczy zatrzasku statusu ANTIC w maszynie wykonującej SAP.
Nie dodaje NMI, display list, DMA ekranu ani nowej funkcji ABI.

## Problem i źródło oczekiwania

Dotychczas `tick()` ustawiał `antic_nmist=$40` przy liczniku ukończonych
cykli równym `248*114`. Pierwszy odczyt w linii 248 zwracał więc `$5F`.
Było to jawne przybliżenie początku VBI, zbyt wczesne dla programu
odmierzającego czas przez NMIST zamiast VCOUNT lub WSYNC.

Lokalny **Altirra Hardware Reference Manual**, Avery Lee, edycja
2026-01-02, sekcje 1.2 i 4.8, określa cykle linii jako 0–113 i definiuje
zdarzenie rejestrowe przez pierwszy odczyt pokazujący zmianę.
Bit VBI staje się widoczny w cyklu 7 linii 248, niezależnie od NMIEN.
Opis rejestrów NMIST/NMIRES potwierdza zatrzask i jego jawne kasowanie.
To pierwotne źródło oczekiwania testu, nie wynik dopasowany do Sauti.

W maszynie Sauti odczyt wywołuje najpierw `tick`, a potem próbkuje
rejestr: fizyczny slot odczytu to `master_cycles-1`.
Dlatego status ustawia się przy ukończonym liczniku `248*114+8`, aby
odczyty slotów 0–6 zwracały `$1F`, a slotu 7 już `$5F`.
Stan pozostaje niezależny od NMIEN; profil SAP nadal nie dostarcza NMI
do CPU. Nie zmieniono istniejącego kodu zapisu NMIRES.

ASAP nie jest wzorcem tej dokładnej granicy: jego obsługa NMIST ma
własne stałe czasowe i model `NmiStatus`. Nie przenosimy tego uproszczenia
do fizycznych slotów maszyny Sauti. Nie wykonano jeszcze pomiaru na
niezależnym emulatorze całej maszyny lub sprzęcie.

## Test i ograniczenia

`tests/test_atari8_sap_nmist.c` wykonuje **4608 rzeczywistych odczytów
przez magistralę maszyny** w 64 profilach PAL/NTSC × 16 luster ANTIC ×
NMIEN wyłączone/włączone. Czas biegnie wyłącznie do przodu, przez sześć
ramek obrazu: testuje trzy okna slotów 0–20 linii 248, stan przed VBI,
kasowanie przed i po zdarzeniu, brak samoczynnego ponowienia po kasowaniu
oraz ponowne ustawienie w następnej ramce. Nie wstrzykuje stanu zatrzasku.
Sprawdza także, że CPU nie otrzymuje NMI mimo włączonego NMIEN.

Test przechodzi z ASan/UBSan i wyłączonym LSan. Rzeczywista poprzednia
implementacja jest odrzucana przy pierwszym odczycie slotu 0 (`$5F`
zamiast `$1F`), bez błędu sanitizera. Dotychczasowy ogólny test ANTIC
został przesunięty na nową poprawną granicę. Nowy test jest częścią
`make test-atari8-sap`.

Pełna samowystarczalna bramka SAP przeszła (kod 0, 593 s), z ASan/UBSan
i wyłączonym LSan. Potwierdzono niezmienność 2111 przypiętych plików
źródłowych. Obejmuje B/C/D/S/R, maszynę i CPU, GTIA/COVOX, publiczny
adapter, strumienie, podutwory, PCM push/pull, reset/seek/EOF oraz zwykłe
i zagnieżdżone IRQ timerów. Nie powtarzano pełnej bramki pozostałych
rodzin: źródła ich dekoderów i wspólny POKEY nie zmieniły się.
To odbiór regresji SAP oraz testu granicy opartego na dokumentacji,
nie porównanie całych utworów z niezależnym rendererem.

Odbiór dotyczy wyłącznie widocznej granicy ustawienia VBI przy wyłączonej
grafice. Jednoczesny zapis NMIRES w slocie ustawienia, DLI, RNMI,
dostarczanie przerwania i dokładny model analogowy PCM pozostają poza
tym dowodem. Dotychczasowej kolejności zapisu i ustawienia w takim
wyścigu nie uznano za zweryfikowaną. Nie wprowadza się trybu zegara
dopasowanego do konkretnego utworu.

## Dowody lokalne

`build/sap-nmist-vbi-audit/`: niezmieniony `machine-before.c`,
`before.stdout/stderr`, `after.stdout/stderr`, `negative-verified.json`,
`inputs.json` oraz zaliczony `gate-v1/`. Manifest przypina istniejący
tekst podręcznika `build/pokey-reference-recovery-audit/hardware.txt`
i jawnie odróżnia źródło dokumentacyjne od niezależnego pomiaru runtime.
Pełny cel pięciu rodzin pozostaje nieukończony.
