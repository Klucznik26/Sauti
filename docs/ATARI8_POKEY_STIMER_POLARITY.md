# POKEY — polaryzacja STIMER i sumowanie kanałów

Stan: 2026-12-18. Zakres dotyczy wspólnego POKEY pięciu rodzin, szczególnie
interpretacji różnic PCM VGM oraz programów SAP/RMT. **Nie zmieniono
implementacji POKEY, miksera, dekoderów ani ABI.** Cel pozostaje aktywny.

<span style="color: #006A4E;">Ukończono: wyjaśnienie przeciwnej fazy
trzech tonów VGM po STIMER, regresję sprzętowej reguły sumowania oraz
niezależną diagnozę pięciu programów SAP-B w oryginalnym ASAP.</span>

## Rozstrzygnięcie i źródła

Altirra Hardware Reference Manual, wydanie 2026-01-02, Avery Lee,
rozdział 5, strony 107–108, opisuje dwa powiązane mechanizmy:

- STIMER ustawia surowe przerzutniki wyjścia na 1.
- Przy wyłączonym high-pass kanały 1–2 przechodzą przez odwrócenie,
  a 3–4 nie. Po STIMER pierwsza para jest zatem wyciszona, a druga aktywna.
  Równe, zsynchronizowane tony 1+2 sumują się; 1+3 znoszą się.
  Volume-only działa za tą logiką i ją omija.

Lokalny PDF ma SHA-256
`1909927618a7f4a6771d2dc7ef1785ba9b13453edba57122165f57c1504d1c89`.
To dokumentacja sprzętu, nie własny pomiar napięcia na prawdziwym Atari.

Użyty wcześniej [rdzeń MAME w libvgm](https://github.com/ValleyBell/libvgm/blob/b27cbcd54955513c4a4d88b5f5ebd9e853acca0d/emu/cores/pokey.c#L1215)
w obsłudze STIMER ustawia `m_output=0`, z próbką filtra 1 dla kanałów 1–2.
Plik ma SHA-256
`f90898d3f8b774f7e7ffefafa47f61ffeea893599582f32bed08c83542757ef9`.
To konkretny model resetu przerzutników, wyjaśniający niemal przeciwną
fazę trzech [wcześniejszych tonów](ATARI8_VGM_PCM_AUDIT.md), a nie powód
do odwracania całego PCM Sauti. Nie oceniono tutaj wszystkich rdzeni MAME.

Oryginalny ASAP w lokalnym `asap.c` ma SHA-256
`08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72`.
`PokeyChannel_DoStimer` ustawia swoje `out` na 0 dla wszystkich kanałów.
Nie utożsamia się jego wewnętrznej reprezentacji z surowym stanem
sprzętowym: poniżej sprawdzono również faktycznie wyrenderowany dźwięk.

## Odbiór i ograniczenia

Nowa część `tests/test_atari8_pokey.c` przeszła 768 konfiguracji i
13741056 obserwowanych zegarów: PAL/NTSC, dzielniki 28/114, AUDF
35/71/143, wszystkie 16 masek kanałów, ton/volume-only, zwykły reset
STIMER i istniejący opóźniony profil eksperymentalny. Reset następuje
po niecałkowitej liczbie okresów. Test sprawdza poziom po resecie,
sumowanie/znoszenie i oba poziomy całego przebiegu, bez wstrzykiwania
stanów przerzutników. Przeszedł również cały dotychczasowy plik testów
POKEY, z ASan/UBSan/LeakSanitizer. Izolowany mutant STIMER ustawiający
wyjścia na 0 został odrzucony przez samą nową funkcję testową.

Pięć własnych programów SAP-B inicjalizuje identyczny AUDF=71, AUDCTL=0,
SKCTL=3, strobuje STIMER i pozostawia PLAYER jako RTS. Odtworzono pełną
sekundę przy 48 kHz przez świeżo zbudowany renderer SAP Sauti i oryginalny
ASAP. Mierzono AC RMS po pominięciu pierwszych 100 ms:

| Kanały / tryb | Sauti | ASAP |
| --- | ---: | ---: |
| 1, ton | 8269,260 | 8774,262 |
| 3, ton | 8269,260 | 8774,262 |
| 1+2, ton | 12878,800 | 13402,447 |
| 1+3, ton | 0 | 13402,447 |
| 1+3, volume-only | 0 | 0 |

Sauti zachowuje opisane sprzętowe znoszenie, ASAP w tej konkretnej próbie
sumuje 1+3 tak jak 1+2. Skrypt wymaga aktywnych pojedynczych tonów,
ich zgodnej amplitudy, zwiększenia amplitudy dla 1+2 i wygaśnięcia AC
dla 1+3. Wyniku ASAP nie używa jako progu sprzętowej zgodności.
Zerowy końcowy AC volume-only oznacza wygaśnięcie stałej składowej po
DC blockerze, nie zerowy poziom DAC; dodatni poziom cyfrowy sprawdza test C.

Odbiór SAP używa natywnego renderera z CPU Sauti, nie całego publicznego
SDK i nie korpusu muzyki. Sauti i ASAP mają różne modele filtracji i
transferu poziomów; nie wymaga się tu zgodnych amplitud między nimi.
Nie rozszerza się wniosku na włączony high-pass, szum, zmiany zegarów,
połączone timery, napięcie analogowe ani pełne PCM SAP/RMT. Nie promuje
się eksperymentalnego czasu STIMER do domyślnego odtwarzania.

## Odtwarzanie i dowody

Test C uruchamia istniejąca bramka RMT. Można również osobno skompilować
`tests/test_atari8_pokey.c` z `src/decoders/retro/atari8/atari8_pokey.c`.
Diagnoza SAP wymaga osobnego oryginalnego ASAP oraz renderera budowanego
przez bramkę SAP:

```sh
python3 tests/probe_atari8_sap_stimer_mix.py \
  --renderer /path/to/sap-render --asapconv /path/to/asapconv \
  --out build/new-sap-stimer-mix
```

Katalog musi być nowy. Skrypt zachowuje własne SAP, WAV, logi, sumy źródeł,
narzędzi i wyników. Sonda Sauti działała z ASan/UBSan/LeakSanitizer;
zewnętrzny ASAP jest oddzielnym zwykłym binarium. Nie powtarzano całych
bramek pięciu rodzin dla zmiany wyłącznie testów i dokumentacji.

Opcja `SAP_ASAPCONV` w bramce SAP uruchamia teraz tę diagnozę we własnym
nowym katalogu. Pełna bramka SAP z tą opcją przeszła ASan/UBSan/LeakSanitizer,
w tym CPU, B/C/D/S/R, GTIA/COVOX, adaptery, 200 równoległych sesji,
niezależne dotychczasowe próby aktywności/routingu ASAP i replay RMT/SAP.
Wyniki pięciu programów w pełnej bramce są identyczne z osobnym odbiorem.

Dowody lokalne: `build/pokey-stimer-polarity-audit/pokey.log`,
`asap-mix-accepted/report.json`, `asap-mix-accepted.log`, `mutant.log`
oraz `accepted-evidence.json` w tym samym katalogu. Świeże źródła i pliki
wykonywalne sond są związane sumami w manifeście; stare dowody VGM
pozostają niezmienione.
SHA-256 manifestu:
`71023b555725a890cc032cd7b40317f944fbb79f40209ef672bb2df61336fdd1`.
