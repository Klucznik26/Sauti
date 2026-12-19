# ASAP — obserwacja rzeczywistych zapisów POKEY

Stan: 2026-12-19, baza Sauti `dd8d0725`.
<span style="color: #006A4E;">Gotowa opcjonalna sonda oryginalnego ASAP:
przechwytuje wywołania zapisu rejestrów POKEY, w tym indeksowane i pośrednie
zapisy CPU, STX/STY, oba zapisy RMW i adresy lustrzane. Kontrole potwierdzają,
że obserwacja zachowuje identyczny PCM.</span>

## Zakres narzędzia

`tests/probe_atari8_asap_writes.py` wymaga osobno dostarczonego źródła
ASAP. Akceptuje sprawdzony `asap.c` o SHA-256
`08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72`
(lokalna rewizja `466f96690aefeb09e51706b793f62a16f87644f0`).
Do świeżego katalogu artefaktów zapisuje kopię z trzema punktami obserwacji:

- `PokeyPair_Poke`: pełny adres, wartość i rzeczywisty argument zegara
  przekazany modelowi POKEY. Obejmuje także bezpośrednie wywołania hosta.
- `ASAP_Call6502Player`: identyfikator i czas wywołania schedulera.
- `ASAP_Do6502Cycles`: akumulowanie czasu przed przesunięciem początku
  kolejnej ramki sprzętowej.

Pozostają oryginalne CPU, scheduler i renderer ASAP. Wcześniejsza sonda
z tekstowego śladu instrukcji pomijała indeksowane/pośrednie zapisy i
szacowała koniec instrukcji. Nowa zapisuje czas faktycznego wywołania
modelu, bez dodawania nominalnych kosztów instrukcji lub dopasowania fazy.
Zegar modelu nadal wymaga uzgodnienia z konwencją cyklu Sauti i sprzętu.

Sonda tworzy też build bez punktów obserwacji i wymaga identycznego PCM.
Opcja `--asapconv` dodatkowo wymaga identyczności z osobnym konwerterem.
Przypina hashe wejść, wygenerowanych źródeł, binariów, poleceń, śladu i PCM;
odrzuca zmianę wejść podczas próby. Nie nadpisuje istniejącego katalogu.
Obcy kod, muzyka i PCM pozostają w artefaktach poza repozytorium.

Przykład (świeży katalog wyników):

```sh
python3 tests/probe_atari8_asap_writes.py INPUT.rmt \
  --asap-source /home/marek/Sauti-tools/atari8/asap \
  --asapconv /home/marek/Sauti-tools/atari8/asap/asapconv \
  --output build/asap-write-trace-new --milliseconds 1000 --song 0
```

`trace.tsv` rozdziela INIT (`phase=0`) i odtwarzanie (`phase=1`); `B`
oznacza koniec publicznego `PlaySong`, `P` wywołanie schedulera, `W` zapis,
a `E` zakończenie generowania. Bezwzględne czasy zachowują czas INIT.
Identyfikator wywołania oznacza ostatni dispatch; przy asynchronicznym SAP
nie dowodzi, że dany zapis powstał w jego procedurze. Bezpośredniego resetu
wewnętrznego stanu chipa nie serializuje się jako zapisów rejestrów.

Okno ma 1..2000 ms przy 48 kHz. ASAP może wykonać pełną ramkę sprzętową
wykraczającą poza żądane PCM; ślad zachowuje te rzeczywiście wykonane
zdarzenia. To narzędzie diagnostyczne, bez zmiany dekoderów i ich defaultów.

## Kontrole i pierwsza diagnoza RMT

`tests/test_atari8_asap_writes.py` przechodzi dwa testy, w tym kontrole
PAL/mono i NTSC/stereo: indeksowany STA, pośredni STA, STX/STY, RMW na
IRQEN/IRQST (stara i nowa wartość) oraz lustrzany adres `$D220`. Sprawdza
komplet zdarzeń, nie tylko dźwięk. Sprawdzono także odmowę nieznanego
źródła i nadpisania wyników. PCM obserwowany, zwykły i `asapconv` są równe.

```sh
python3 tests/test_atari8_asap_writes.py \
  --asap-source /home/marek/Sauti-tools/atari8/asap \
  --asapconv /home/marek/Sauti-tools/atari8/asap/asapconv
```

Rzeczywista diagnoza obejmuje wejście 0 trzech RMT, po sekundzie przy
48 kHz, stereo. Każdy porównano też z konwersją ASAP→SAP: sześć konfiguracji,
288000 ramek PCM na wariant renderowania. Dla każdej konfiguracji
obserwowany/zwykły/konwerter dają identyczne PCM, a RMT i SAP dają
identyczne **ślady odtwarzania** oraz PCM. Czasy zapisów INIT RMT i SAP
różnią się; nie zaliczono identycznego INIT.

| Moduł | Wywołania playera | Zapisy odtwarzania | Kolejność i wartości native staggered / ASAP |
| --- | ---: | ---: | --- |
| Quite a sad song | 200 | 3600 | zgodne |
| Yo Falcons | 200 | 3600 | zgodne |
| Im sure | 100 | 1800 | zgodne |

Łącznie sprawdzono 500 wywołań i 9000 uporządkowanych zapisów na ścieżkę
kontenera. Native simultaneous ma zgodny końcowy zestaw wartości rejestrów
we wszystkich 500 wywołaniach, lecz inną kolejność i czas zapisów.

Dla `staggered` różnica native−ASAP wynosi **+8 zegarów względem
dispatchu playera** i **−1 zegar względem końca PlaySong**. Obie liczby
używają jawnych, różnych początków czasu; żadnego przesunięcia nie dobierano
z dźwięku ani nie zastosowano korekty. Odbiór dokładności zegarowej pozostaje
otwarty do uzgodnienia konwencji cyklu i początku odtwarzania. Natywna sonda
nie serializuje INIT; jest to kolejna istotna część diagnozy.

## Ograniczenia i dowody

Trzy sekundowe wejścia nie dowodzą zgodności wszystkich oryginalnych
playerów, prędkości, podutworów ani pełnych TIME. Identyczność PCM służy
kontroli obserwacji ASAP. Niezależna zgodność PCM Sauti nadal pozostaje
otwarta, podobnie jak seek/reset i naturalne końce poza wcześniejszymi
odbiorami. Nie zmieniono biblioteki ani nie uruchamiano ponownie pełnych
bramek rodzin po dodaniu samych narzędzi.

Artefakty: `build/rmt-asap-write-audit/reproducible-v2/`,
`comparison-reproducible.json`, `compare-reproducible.py`, natywne ślady
`{0,1,2}/native-{default,timed}.{txt,log}` i `tool-tests-v2.log`.
Pierwsze robocze przechwyty pozostają oddzielnie; odbiór dotyczy wersji v2
z obserwacją `PokeyPair_Poke`.

Manifest: `build/rmt-asap-write-audit/accepted-trace-evidence.json`,
SHA-256 `18f436f7429736aea83ba054da4006c938b2a8f3962b1801130560b492dcba53`.
Przypina 13 źródeł i 85 artefaktów oraz wcześniejszy manifest wspólnego
POKEY. Wyniki cyfrowe i brzmienie pięciu rodzin nadal mają odrębne zakresy
dowodu; całego celu nie zaliczono.
